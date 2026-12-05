#include "Controllers.h"
#include "PositionalControllers.h"
#include "../Audio.h"

#include <algorithm>

namespace Gorgon :: Audio {

namespace internal {

    std::atomic<bool> pools_alive{true};

    ControllerRegistry::~ControllerRegistry() {
        pools_alive.store(false, std::memory_order_release);
    }

    ControllerRegistry &Pools() {
        static ControllerRegistry registry;
        return registry;
    }

    namespace {

        template<class Data_, class InitFn>
        uint32_t AllocateSlot(ControllerPool<Data_> &pool, InitFn &&init) {
            {
                std::lock_guard guard(propertylock);
                if(!pool.freelist.empty()) {
                    uint32_t idx = pool.freelist.back();
                    pool.freelist.pop_back();
                    pool.data[idx] = Data_{};
                    pool.data[idx].state = SlotState::Active;
                    init(pool.data[idx]);
                    return idx;
                }
                if(pool.data.size() < pool.data.capacity()) {
                    uint32_t idx = static_cast<uint32_t>(pool.data.size());
                    pool.data.emplace_back();
                    pool.data[idx].state = SlotState::Active;
                    init(pool.data[idx]);
                    return idx;
                }
            }

            // Slow path: free-list is empty and capacity is full; synchronize with audio loop before growing.
            std::lock_guard syncguard(audiosync);
            std::lock_guard propguard(propertylock);

            // A new slot may have been freed while we were waiting for the audio loop to finish.
            if(!pool.freelist.empty()) {
                uint32_t idx = pool.freelist.back();
                pool.freelist.pop_back();
                pool.data[idx] = Data_{};
                pool.data[idx].state = SlotState::Active;
                init(pool.data[idx]);
                return idx;
            }

            if(pool.data.size() == pool.data.capacity()) {
                auto cap = std::min<size_t>(pool.data.capacity(), 1024);
                pool.data.reserve(cap == 0 ? ControllerPool<Data_>::InitialCapacity : cap * 2);
            }

            uint32_t idx = static_cast<uint32_t>(pool.data.size());
            pool.data.emplace_back();
            pool.data[idx].state = SlotState::Active;
            init(pool.data[idx]);
            return idx;
        }

    }

}

    // ------------------------------------------------------------------ Controller

    Controller::~Controller() {
        release();
    }

    Controller &Controller::operator=(Controller &&other) noexcept {
        if(this != &other) {
            release();
            type        = other.type;
            index       = other.index;
            other.index = Invalid;
        }
        return *this;
    }

    void Controller::release() noexcept {
        if(index == Invalid)
            return;

        auto t = type;
        auto i = index;
        index  = Invalid;

        if(!internal::pools_alive.load(std::memory_order_acquire))
            return;

        std::lock_guard guard(internal::propertylock);
        if(!internal::pools_alive.load(std::memory_order_acquire))
            return;

        auto &pools = internal::Pools();
        switch(t) {
        case ControllerType::Basic:
            pools.basic.data[i].state = internal::SlotState::PendingDelete;
            break;
        case ControllerType::Positional:
            pools.positional.data[i].state = internal::SlotState::PendingDelete;
            break;
        case ControllerType::AdvancedPositional:
            pools.advanced.data[i].state = internal::SlotState::PendingDelete;
            break;
        }
    }

    // ------------------------------------------------------------------ BasicController

    BasicController::Data &BasicController::getdata() {
        auto &pools = internal::Pools();
        switch(type) {
        case ControllerType::Basic:
            return pools.basic.data[index];
        case ControllerType::Positional:
            return pools.positional.data[index];
        case ControllerType::AdvancedPositional:
            return pools.advanced.data[index];
        }
        return pools.basic.data[index];
    }

    const BasicController::Data &BasicController::getdata() const {
        const auto &pools = internal::Pools();
        switch(type) {
        case ControllerType::Basic:
            return pools.basic.data[index];
        case ControllerType::Positional:
            return pools.positional.data[index];
        case ControllerType::AdvancedPositional:
            return pools.advanced.data[index];
        }
        return pools.basic.data[index];
    }

    BasicController::BasicController()
        : Controller(ControllerType::Basic,
                     internal::AllocateSlot(internal::Pools().basic, [](Data &) {}))
    {}

    BasicController::BasicController(const Source &wavedata)
        : Controller(ControllerType::Basic,
                     internal::AllocateSlot(internal::Pools().basic, [&](Data &d) {
                         d.wavedata = &wavedata;
                     }))
    {}

    bool BasicController::HasData() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return false;
        return getdata().wavedata != nullptr;
    }

    void BasicController::ReleaseData() {
        std::lock_guard syncguard(internal::audiosync);
        std::lock_guard propguard(internal::propertylock);
        if(!IsValid())
            return;
        getdata().wavedata = nullptr;
    }

    void BasicController::SetData(const Source &wavedata) {
        float target = 0.f;
        {
            std::lock_guard guard(internal::propertylock);
            if(!IsValid())
                return;
            auto &d = getdata();
            target = d.position >= wavedata.GetLength() ? 0.f : float(d.position);
        }

        // StartSeeking must be called without holding propertylock or audiosync to avoid lock-order cycles with AudioStream::guard.
        auto ret = wavedata.StartSeeking(static_cast<unsigned long>(std::max(0.f, target) * wavedata.GetSampleRate()));

        std::lock_guard syncguard(internal::audiosync);
        std::lock_guard propguard(internal::propertylock);
        if(!IsValid())
            return;
        auto &d    = getdata();
        d.wavedata = &wavedata;
        if(ret == Source::Done) {
            d.position       = target;
            d.position_dirty = true;
        }
    }

    BasicController &BasicController::play(bool loop) {
        const Source *src = nullptr;
        {
            std::lock_guard guard(internal::propertylock);
            if(!IsValid())
                return *this;
            auto &d = getdata();
            if(!d.wavedata) {
                d.position       = 0.0;
                d.position_dirty = true;
                d.playing        = true;
                d.looping        = loop;
                return *this;
            }
            if(d.position < d.wavedata->GetLength()) {
                d.playing = true;
                d.looping = loop;
                return *this;
            }
            src = d.wavedata;
        }

        auto ret = src->StartSeeking(0);

        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        auto &d = getdata();
        if(ret == Source::Done) {
            d.position       = 0.0;
            d.position_dirty = true;
        }
        d.playing = true;
        d.looping = loop;
        return *this;
    }

    BasicController &BasicController::Play() {
        return play(false);
    }

    BasicController &BasicController::Loop() {
        return play(true);
    }

    BasicController &BasicController::Pause() {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        getdata().playing = false;
        return *this;
    }

    BasicController &BasicController::Reset() {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        auto &d          = getdata();
        d.position       = 0.0;
        d.position_dirty = true;
        return *this;
    }

    BasicController &BasicController::Seek(float target) {
        const Source *src = nullptr;
        {
            std::lock_guard guard(internal::propertylock);
            if(!IsValid())
                return *this;
            auto &d = getdata();
            if(!d.wavedata) {
                d.position       = target;
                d.position_dirty = true;
                return *this;
            }
            src = d.wavedata;
        }

        auto ret = src->StartSeeking(static_cast<unsigned long>(std::max(0.f, target) * src->GetSampleRate()));

        if(ret == Source::Done) {
            std::lock_guard guard(internal::propertylock);
            if(!IsValid())
                return *this;
            auto &d          = getdata();
            d.position       = target;
            d.position_dirty = true;
        }
        return *this;
    }

    BasicController &BasicController::SeekTo(float target) {
        float sec = 0.f;
        {
            std::lock_guard guard(internal::propertylock);
            if(!IsValid())
                return *this;
            auto &d = getdata();
            sec     = d.wavedata ? d.wavedata->GetLength() * target : 0.f;
        }
        return Seek(sec);
    }

    BasicController &BasicController::SetVolume(float volume) {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        getdata().volume = volume;
        return *this;
    }

    float BasicController::GetVolume() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return 0.f;
        return getdata().volume;
    }

    float BasicController::GetDuration() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return 0.f;
        return getdata().GetDuration();
    }

    float BasicController::GetCurrentTime() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return 0.f;
        return float(getdata().position);
    }

    float BasicController::GetCurrentFraction() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return 0.f;
        const auto &d = getdata();
        if(d.wavedata && d.wavedata->GetLength() > 0.f)
            return float(d.position / d.wavedata->GetLength());
        return 0.f;
    }

    bool BasicController::IsFinished() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return true;
        const auto &d = getdata();
        return !d.wavedata || (d.position >= d.wavedata->GetLength() && !d.playing);
    }

    bool BasicController::IsLooping() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return false;
        return getdata().looping;
    }

    bool BasicController::IsPlaying() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return false;
        return getdata().playing;
    }

    // ------------------------------------------------------------------ PositionalController

    PositionalController::Data &PositionalController::getposdata() {
        auto &pools = internal::Pools();
        if(type == ControllerType::AdvancedPositional)
            return pools.advanced.data[index];
        return pools.positional.data[index];
    }

    const PositionalController::Data &PositionalController::getposdata() const {
        const auto &pools = internal::Pools();
        if(type == ControllerType::AdvancedPositional)
            return pools.advanced.data[index];
        return pools.positional.data[index];
    }

    PositionalController::PositionalController()
        : BasicController(ControllerType::Positional,
                          internal::AllocateSlot(internal::Pools().positional, [](Data &) {}))
    {}

    PositionalController::PositionalController(const Source &wavedata)
        : BasicController(ControllerType::Positional,
                          internal::AllocateSlot(internal::Pools().positional, [&](Data &d) {
                              d.wavedata = &wavedata;
                          }))
    {}

    void PositionalController::Move(const Geometry::Point3D &target) {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return;
        getposdata().location = target;
    }

    void PositionalController::Move(const Geometry::Pointf &target) {
        Move(Geometry::Point3D{target, 0});
    }

    Geometry::Point3D PositionalController::GetLocation() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return {};
        return getposdata().location;
    }

    // ------------------------------------------------------------------ AdvancedPositionalController

    AdvancedPositionalController::Data &AdvancedPositionalController::getadvdata() {
        return internal::Pools().advanced.data[index];
    }

    const AdvancedPositionalController::Data &AdvancedPositionalController::getadvdata() const {
        return internal::Pools().advanced.data[index];
    }

    AdvancedPositionalController::AdvancedPositionalController()
        : PositionalController(ControllerType::AdvancedPositional,
                               internal::AllocateSlot(internal::Pools().advanced, [](Data &) {}))
    {}

    AdvancedPositionalController::AdvancedPositionalController(const Source &wavedata)
        : PositionalController(ControllerType::AdvancedPositional,
                               internal::AllocateSlot(internal::Pools().advanced, [&](Data &d) {
                                   d.wavedata = &wavedata;
                               }))
    {}

    void AdvancedPositionalController::SetVelocity(const Geometry::Point3D &target) {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return;
        auto &d               = getadvdata();
        d.current_velocity    = target;
        d.target_velocity     = target;
        d.has_target_location = false;
    }

    void AdvancedPositionalController::SetVelocity(const Geometry::Pointf &target) {
        SetVelocity(Geometry::Point3D{target, 0});
    }

    Geometry::Point3D AdvancedPositionalController::GetVelocity() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return {};
        return getadvdata().current_velocity;
    }

    void AdvancedPositionalController::Move(const Geometry::Point3D &target, float maxspeed) {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return;
        auto &d               = getadvdata();
        auto  direction       = target - d.location;
        auto  distance        = direction.Distance();
        d.target_velocity     = distance > 0 ? direction * (maxspeed / distance) : Geometry::Point3D{};
        d.target_location     = target;
        d.has_target_location = true;
    }

    void AdvancedPositionalController::Move(const Geometry::Pointf &target, float maxspeed) {
        Move(Geometry::Point3D{target, 0}, maxspeed);
    }

    void AdvancedPositionalController::Move(const Geometry::Point3D &target, float maxspeed, float accel) {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return;
        getadvdata().acceleration = accel;
        Move(target, maxspeed);
    }

    void AdvancedPositionalController::Move(const Geometry::Pointf &target, float maxspeed, float accel) {
        Move(Geometry::Point3D{target, 0}, maxspeed, accel);
    }

    Geometry::Point3D AdvancedPositionalController::GetTargetLocation() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return {};
        return getadvdata().target_location;
    }

    Geometry::Point3D AdvancedPositionalController::GetTargetVelocity() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return {};
        return getadvdata().target_velocity;
    }

    float AdvancedPositionalController::GetAcceleration() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return 0.f;
        return getadvdata().acceleration;
    }

    bool AdvancedPositionalController::HasTargetLocation() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return false;
        return getadvdata().has_target_location;
    }

    bool AdvancedPositionalController::IsMoving() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return false;
        const auto &d = getadvdata();
        return d.has_target_location || d.current_velocity.Distance() > 0;
    }

    // ------------------------------------------------------------------ Fire-and-Forget Helpers

    void PlayOnce(const Source &wavedata, float volume) {
        auto ret = wavedata.StartSeeking(0);
        internal::AllocateSlot(internal::Pools().basic, [&](BasicController::Data &d) {
            d.wavedata    = &wavedata;
            d.volume      = volume;
            d.autodestroy = true;
            d.looping     = false;
            if(ret == Source::Done) {
                d.position       = 0.0;
                d.position_dirty = true;
            }
            d.playing = true;
        });
    }

    void PlayOnce(const Source &wavedata, const Geometry::Point3D &location, float volume, bool advanced) {
        auto ret  = wavedata.StartSeeking(0);
        auto init = [&](PositionalController::Data &d) {
            d.wavedata    = &wavedata;
            d.volume      = volume;
            d.location    = location;
            d.autodestroy = true;
            d.looping     = false;
            if(ret == Source::Done) {
                d.position       = 0.0;
                d.position_dirty = true;
            }
            d.playing = true;
        };

        if(advanced)
            internal::AllocateSlot(internal::Pools().advanced, init);
        else
            internal::AllocateSlot(internal::Pools().positional, init);
    }

}
