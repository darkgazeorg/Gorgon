#include "Controllers.h"
#include "PositionalControllers.h"
#include "Environment.h"
#include "../Audio.h"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <unordered_map>

namespace Gorgon :: Audio {

namespace internal {

    std::atomic<bool> pools_alive{true};
    std::atomic<bool> source_pins_alive{true};

    namespace {

        struct SourcePinRegistry {
            std::mutex                                  mutex;
            std::condition_variable                     cv;
            std::unordered_map<const Source *, size_t>  counts;

            ~SourcePinRegistry() {
                source_pins_alive.store(false, std::memory_order_release);
            }
        };

        SourcePinRegistry &SourcePins() {
            static SourcePinRegistry registry;
            return registry;
        }

        class SourcePinGuard {
        public:
            SourcePinGuard() = default;

            ~SourcePinGuard() {
                Reset();
            }

            SourcePinGuard(const SourcePinGuard &) = delete;
            SourcePinGuard &operator=(const SourcePinGuard &) = delete;

            void Pin(const Source *src) {
                Reset();
                if(!src || !pools_alive.load(std::memory_order_acquire) || !source_pins_alive.load(std::memory_order_acquire))
                    return;
                auto &pins = SourcePins();
                std::lock_guard<std::mutex> lock(pins.mutex);
                ++pins.counts[src];
                pinned = src;
            }

            void Reset() noexcept {
                if(!pinned)
                    return;
                const Source *src = pinned;
                pinned = nullptr;
                if(!pools_alive.load(std::memory_order_acquire) || !source_pins_alive.load(std::memory_order_acquire))
                    return;
                auto &pins = SourcePins();
                std::lock_guard<std::mutex> lock(pins.mutex);
                auto it = pins.counts.find(src);
                if(it != pins.counts.end()) {
                    if(it->second <= 1) {
                        pins.counts.erase(it);
                        pins.cv.notify_all();
                    }
                    else {
                        --it->second;
                    }
                }
            }

        private:
            const Source *pinned = nullptr;
        };

    }

    ControllerRegistry::~ControllerRegistry() {
        pools_alive.store(false, std::memory_order_release);
    }

    ControllerRegistry &Pools() {
        (void)SourcePins();
        static ControllerRegistry registry;
        return registry;
    }

    AudioSyncGuard::AudioSyncGuard() noexcept {
        if(pools_alive.load(std::memory_order_acquire)) {
            audiosync.lock();
            locked = true;
        }
    }

    AudioSyncGuard::~AudioSyncGuard() {
        if(locked) {
            audiosync.unlock();
        }
    }

    void DetachSource(const Source *source) {
        if(!source || !pools_alive.load(std::memory_order_acquire))
            return;

        AudioSyncGuard syncguard;
        if(!pools_alive.load(std::memory_order_acquire))
            return;
        std::lock_guard propguard(propertylock);

        auto detach_pool = [source](auto &pool) {
            for(auto &d : pool.data) {
                if(d.state == SlotState::Free || d.wavedata != source)
                    continue;
                d.wavedata            = nullptr;
                d.playing             = false;
                d.waiting_for_seek    = false;
                d.initial_seek_needed = false;
                d.finished            = false;
                d.frame_active        = false;
                if(d.autodestroy) {
                    d.state = SlotState::PendingDelete;
                }
            }
        };

        auto &pools = Pools();
        detach_pool(pools.basic);
        detach_pool(pools.positional);
    }

    void DrainSource(const Source *source) {
        if(!source || !pools_alive.load(std::memory_order_acquire) || !source_pins_alive.load(std::memory_order_acquire))
            return;

        DetachSource(source);

        if(!pools_alive.load(std::memory_order_acquire) || !source_pins_alive.load(std::memory_order_acquire))
            return;

        auto &pins = SourcePins();
        std::unique_lock<std::mutex> lock(pins.mutex);
        pins.cv.wait(lock, [&] {
            if(!pools_alive.load(std::memory_order_acquire) || !source_pins_alive.load(std::memory_order_acquire))
                return true;
            auto it = pins.counts.find(source);
            return it == pins.counts.end() || it->second == 0;
        });
    }

    void RelocateSource(const Source *old_source, const Source *new_source) {
        if(!old_source || old_source == new_source || !pools_alive.load(std::memory_order_acquire))
            return;
        if(!new_source) {
            DetachSource(old_source);
            return;
        }

        AudioSyncGuard syncguard;
        if(!pools_alive.load(std::memory_order_acquire))
            return;
        std::lock_guard propguard(propertylock);

        auto relocate_pool = [old_source, new_source](auto &pool) {
            for(auto &d : pool.data) {
                if(d.state != SlotState::Free && d.wavedata == old_source) {
                    d.wavedata = new_source;
                }
            }
        };

        auto &pools = Pools();
        relocate_pool(pools.basic);
        relocate_pool(pools.positional);
    }

    namespace {

        template<class Data_, class InitFn>
        uint32_t AllocateSlot(ControllerPool<Data_> &pool, InitFn &&init) {
            {
                std::lock_guard guard(propertylock);
                if(pool.freelist.empty() && pool.data.size() < pool.data.capacity()) {
                    uint32_t idx = static_cast<uint32_t>(pool.data.size());
                    pool.data.emplace_back();
                    pool.data[idx].state = SlotState::Active;
                    init(pool.data[idx]);
                    return idx;
                }
            }

            // Reusing a free slot or growing capacity must hold audiosync before propertylock
            // so Phase 2 (which reads existing slots under audiosync) cannot race with slot reset or reallocation.
            std::lock_guard syncguard(audiosync);
            std::lock_guard propguard(propertylock);

            if(pool.freelist.empty()) {
                ReclaimPool(pool);
            }

            if(!pool.freelist.empty()) {
                uint32_t idx = pool.freelist.back();
                pool.freelist.pop_back();
                pool.data[idx] = Data_{};
                pool.data[idx].state = SlotState::Active;
                init(pool.data[idx]);
                return idx;
            }

            if(pool.data.size() == pool.data.capacity()) {
                auto cap = pool.data.capacity();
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
                         d.initial_seek_needed = true;
                     }))
    {}

    bool BasicController::HasData() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return false;
        return getdata().wavedata != nullptr;
    }

    BasicController &BasicController::ReleaseData() {
        std::lock_guard syncguard(internal::audiosync);
        std::lock_guard propguard(internal::propertylock);
        if(!IsValid())
            return *this;
        auto &d = getdata();
        d.wavedata            = nullptr;
        d.initial_seek_needed = false;
        d.waiting_for_seek    = false;
        d.finished            = false;
        return *this;
    }

    BasicController &BasicController::SetData(const Source &wavedata) {
        float target = 0.f;
        unsigned long target_sample = 0;
        {
            std::lock_guard syncguard(internal::audiosync);
            std::lock_guard propguard(internal::propertylock);
            if(!IsValid())
                return *this;
            auto &d = getdata();
            float len = wavedata.GetLength();
            if(d.looping && len > 0.f)
                target = float(std::fmod(std::max(0.0, d.position), double(len)));
            else
                target = (d.position < 0.0 || d.position >= len) ? 0.f : float(d.position);
            target_sample = static_cast<unsigned long>(std::max(0.f, target) * wavedata.GetSampleRate());
        }

        // StartSeeking must be called without holding propertylock or audiosync to avoid lock-order cycles with AudioStream::guard.
        auto ret = wavedata.StartSeeking(target_sample);

        std::lock_guard syncguard(internal::audiosync);
        std::lock_guard propguard(internal::propertylock);
        if(!IsValid())
            return *this;
        auto &d               = getdata();
        d.wavedata            = &wavedata;
        d.initial_seek_needed = false;
        d.finished            = false;
        if(ret == Source::Done) {
            d.position         = target;
            d.position_dirty   = true;
            d.waiting_for_seek = false;
        }
        else if(ret == Source::Pending) {
            d.position         = target;
            d.position_dirty   = true;
            d.waiting_for_seek = true;
        }
        else {
            d.waiting_for_seek = false;
            d.playing          = false;
            d.finished         = true;
        }
        return *this;
    }

    BasicController &BasicController::play(bool loop) {
        const Source *src = nullptr;
        internal::SourcePinGuard pin;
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
                d.finished       = false;
                return *this;
            }
            if(!d.initial_seek_needed && !d.finished) {
                d.playing = true;
                d.looping = loop;
                return *this;
            }
            src = d.wavedata;
            pin.Pin(src);
        }

        auto ret = src->StartSeeking(0);

        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        auto &d = getdata();
        if(d.wavedata != src)
            return *this;
        d.initial_seek_needed = false;
        if(ret == Source::Done) {
            d.position         = 0.0;
            d.position_dirty   = true;
            d.waiting_for_seek = false;
            d.playing          = true;
            d.looping          = loop;
            d.finished         = false;
        }
        else if(ret == Source::Pending) {
            d.position         = 0.0;
            d.position_dirty   = true;
            d.waiting_for_seek = true;
            d.playing          = true;
            d.looping          = loop;
            d.finished         = false;
        }
        else {
            d.waiting_for_seek = false;
            d.playing          = false;
            d.finished         = true;
        }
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
        return Seek(0.f);
    }

    BasicController &BasicController::Seek(float target) {
        const Source *src = nullptr;
        float clamped = std::max(0.f, target);
        size_t target_sample = 0;
        internal::SourcePinGuard pin;
        {
            std::lock_guard syncguard(internal::audiosync);
            std::lock_guard propguard(internal::propertylock);
            if(!IsValid())
                return *this;
            auto &d = getdata();
            if(!d.wavedata) {
                d.position       = clamped;
                d.position_dirty = true;
                return *this;
            }
            clamped = std::min(clamped, d.wavedata->GetLength());
            target_sample = static_cast<size_t>(clamped * double(d.wavedata->GetSampleRate()));
            if(target_sample > d.wavedata->GetSize()) {
                target_sample = d.wavedata->GetSize();
            }
            src = d.wavedata;
            pin.Pin(src);
        }

        auto ret = src->StartSeeking(target_sample);

        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        auto &d = getdata();
        if(d.wavedata != src)
            return *this;
        d.initial_seek_needed = false;
        if(ret == Source::Done) {
            d.position         = clamped;
            d.position_dirty   = true;
            d.waiting_for_seek = false;
            d.finished         = false;
        }
        else if(ret == Source::Pending) {
            d.position         = clamped;
            d.position_dirty   = true;
            d.waiting_for_seek = true;
            d.finished         = false;
        }
        return *this;
    }

    BasicController &BasicController::SeekTo(float target) {
        float sec = 0.f;
        {
            std::lock_guard syncguard(internal::audiosync);
            std::lock_guard propguard(internal::propertylock);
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
        std::lock_guard syncguard(internal::audiosync);
        std::lock_guard propguard(internal::propertylock);
        if(!IsValid())
            return 0.f;
        return getdata().GetDuration();
    }

    float BasicController::GetCurrentTime() const {
        std::lock_guard syncguard(internal::audiosync);
        std::lock_guard propguard(internal::propertylock);
        if(!IsValid())
            return 0.f;
        const auto &d = getdata();
        double pos = std::max(0.0, d.position);
        if(d.wavedata) {
            float len = d.wavedata->GetLength();
            if(len > 0.f) {
                if(d.looping)
                    return float(std::fmod(pos, double(len)));
                return std::clamp(float(pos), 0.f, len);
            }
        }
        return float(pos);
    }

    float BasicController::GetCurrentFraction() const {
        std::lock_guard syncguard(internal::audiosync);
        std::lock_guard propguard(internal::propertylock);
        if(!IsValid())
            return 0.f;
        const auto &d = getdata();
        if(d.wavedata) {
            double len = d.wavedata->GetLength();
            if(len > 0.0) {
                double pos = std::max(0.0, d.position);
                if(d.looping)
                    return float(std::fmod(pos, len) / len);
                return std::clamp(float(pos / len), 0.f, 1.f);
            }
        }
        return 0.f;
    }

    bool BasicController::IsFinished() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return true;
        const auto &d = getdata();
        return !d.wavedata || (d.finished && !d.playing);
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

    // ------------------------------------------------------------------ PositionalController::Data

    void PositionalController::Data::cache(const Geometry::Point3D &listenerlocation,
                                           const Geometry::Transform3D &listenertransform,
                                           const Environment &env,
                                           bool is_headphones,
                                           bool is_surround,
                                           double step_start_pos,
                                           double step_end_pos) {
        float upm = env.unitspermeter > 0.f ? env.unitspermeter : 1.f;
        auto  v   = (location - listenerlocation) / upm;
        // Rotation part of the transform is orthonormal, so its inverse is its transpose.
        Geometry::Point3D rel_loc(
            v.X * listenertransform.Get(0, 0) + v.Y * listenertransform.Get(1, 0) + v.Z * listenertransform.Get(2, 0),
            v.X * listenertransform.Get(0, 1) + v.Y * listenertransform.Get(1, 1) + v.Z * listenertransform.Get(2, 1),
            v.X * listenertransform.Get(0, 2) + v.Y * listenertransform.Get(1, 2) + v.Z * listenertransform.Get(2, 2)
        );

        auto  center_dist = rel_loc.Distance();
        bool  beyond_max  = env.maxdistance > 0.f && center_dist >= env.maxdistance;
        float rec_dist    = std::max(0.f, env.recordingdistance);
        auto  attenuate   = [&](float dist_m) -> float {
            return std::exp(-env.attuniationfactor * std::max(0.f, dist_m - rec_dist));
        };

        float  new_gain[4]  = {0.f, 0.f, 0.f, 0.f};
        float  new_lfe_gain = beyond_max ? 0.f : attenuate(center_dist);
        double new_lag[2]   = {0.0, 0.0};
        double inv_c        = env.speedofsound > 0.f ? 1.0 / double(env.speedofsound) : 0.0;

        if(is_headphones) {
            auto leftvec   = rel_loc - Geometry::Point3D(-env.headradius, 0.f, 0.f);
            auto rightvec  = rel_loc - Geometry::Point3D( env.headradius, 0.f, 0.f);
            auto leftdist  = leftvec.Distance();
            auto rightdist = rightvec.Distance();

            auto  w           = center_dist > 0.f ? rel_loc / center_dist : Geometry::Point3D{0, 0, 0};
            if(!beyond_max) {
                float radial_t = env.headradius > 1e-5f
                    ? std::min(1.f, center_dist / env.headradius)
                    : (center_dist > 0.f ? 1.f : 0.f);

                float raw_l = (w * env.left  + 1.f) * 0.5f;
                float raw_r = (w * env.right + 1.f) * 0.5f;
                float total = raw_l + raw_r;
                float leftvol  = total > 0.f ? raw_l / total : 0.5f;
                leftvol        = 0.5f + radial_t * (leftvol - 0.5f);
                float rightvol = 1.f - leftvol;

                float nb = std::clamp(env.nonblocked, 0.f, 1.f);
                new_gain[0] = (leftvol  * (1.f - nb) + 0.5f * nb) * attenuate(leftdist);
                new_gain[1] = (rightvol * (1.f - nb) + 0.5f * nb) * attenuate(rightdist);
            }

            Geometry::Point3D left_out{-1.f, 0.f, 0.f};
            Geometry::Point3D right_out{1.f, 0.f, 0.f};
            float  wrap_extra = std::max(0.f, env.hrtfdistance - 2.f * env.headradius);
            double left_path  = double(leftdist)  + double(std::max(0.f, -float(w * left_out))  * wrap_extra);
            double right_path = double(rightdist) + double(std::max(0.f, -float(w * right_out)) * wrap_extra);
            new_lag[0] = left_path  * inv_c;
            new_lag[1] = right_path * inv_c;
        }
        else if(!is_surround) {
            if(!beyond_max) {
                auto w = center_dist > 0 ? rel_loc / center_dist : Geometry::Point3D{0, 0, 0};

                auto  diff_sv = env.speaker_vectors[0] - env.speaker_vectors[1];
                float span    = diff_sv.Distance();
                float leftvol = 0.5f;
                if(span > 1e-5f) {
                    auto  axis      = diff_sv / span;
                    float half_span = std::max(0.25f, 0.5f * span);
                    leftvol = std::clamp(0.5f + 0.5f * float(w * axis) / half_span, 0.f, 1.f);
                }
                float rightvol = 1.f - leftvol;

                new_gain[0] = leftvol  * attenuate(center_dist - env.speaker_boost[0]);
                new_gain[1] = rightvol * attenuate(center_dist - env.speaker_boost[1]);
            }
            new_lag[0] = double(center_dist) * inv_c;
            new_lag[1] = new_lag[0];
        }
        else {
            if(!beyond_max) {
                auto  w     = center_dist > 0 ? rel_loc / center_dist : Geometry::Point3D{0, 0, 0};
                float horiz = std::hypot(w.X, w.Y);

                float fl = 0.25f, fr = 0.25f, bl = 0.25f, br = 0.25f;
                if(horiz > 1e-6f) {
                    Geometry::Point3D w_xy{w.X / horiz, w.Y / horiz, 0.f};
                    fl = std::max(0.f, float(w_xy * env.speaker_vectors[0]));
                    fr = std::max(0.f, float(w_xy * env.speaker_vectors[1]));
                    bl = std::max(0.f, float(w_xy * env.speaker_vectors[2]));
                    br = std::max(0.f, float(w_xy * env.speaker_vectors[3]));

                    auto total = fl + fr + bl + br;
                    if(total > 0.f) {
                        fl /= total;
                        fr /= total;
                        bl /= total;
                        br /= total;
                    }
                    else {
                        fl = fr = bl = br = 0.25f;
                    }

                    fl = (1.f - horiz) * 0.25f + horiz * fl;
                    fr = (1.f - horiz) * 0.25f + horiz * fr;
                    bl = (1.f - horiz) * 0.25f + horiz * bl;
                    br = (1.f - horiz) * 0.25f + horiz * br;
                }

                new_gain[0] = fl * attenuate(center_dist - env.speaker_boost[0]);
                new_gain[1] = fr * attenuate(center_dist - env.speaker_boost[1]);
                new_gain[2] = bl * attenuate(center_dist - env.speaker_boost[2]);
                new_gain[3] = br * attenuate(center_dist - env.speaker_boost[3]);
            }
            new_lag[0] = double(center_dist) * inv_c;
            new_lag[1] = new_lag[0];
        }

        if(!cached) {
            for(int i = 0; i < 4; i++)
                prev_gain[i] = new_gain[i];
            prev_lfe_gain = new_lfe_gain;
            prev_lag[0]   = new_lag[0];
            prev_lag[1]   = new_lag[1];
            cached        = true;
        }
        else {
            for(int i = 0; i < 4; i++)
                prev_gain[i] = curr_gain[i];
            prev_lfe_gain = curr_lfe_gain;
            prev_lag[0]   = curr_lag[0];
            prev_lag[1]   = curr_lag[1];
        }

        for(int i = 0; i < 4; i++)
            curr_gain[i] = new_gain[i];
        curr_lfe_gain = new_lfe_gain;
        curr_lag[0]   = new_lag[0];
        curr_lag[1]   = new_lag[1];

        pos_start[0] = step_start_pos - prev_lag[0];
        pos_start[1] = step_start_pos - prev_lag[1];
        pos_end[0]   = step_end_pos   - curr_lag[0];
        pos_end[1]   = step_end_pos   - curr_lag[1];

        last_cached_location = location;
    }

    // ------------------------------------------------------------------ PositionalController

    PositionalController::Data &PositionalController::getposdata() {
        return internal::Pools().positional.data[index];
    }

    const PositionalController::Data &PositionalController::getposdata() const {
        return internal::Pools().positional.data[index];
    }

    PositionalController::PositionalController()
        : BasicController(ControllerType::Positional,
                          internal::AllocateSlot(internal::Pools().positional, [](Data &) {}))
    {}

    PositionalController::PositionalController(const Source &wavedata)
        : BasicController(ControllerType::Positional,
                          internal::AllocateSlot(internal::Pools().positional, [&](Data &d) {
                              d.wavedata = &wavedata;
                              d.initial_seek_needed = true;
                          }))
    {}

    PositionalController &PositionalController::Move(const Geometry::Point3D &target) {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        auto &d               = getposdata();
        d.location            = target;
        d.target_location     = target;
        d.current_velocity    = {0, 0, 0};
        d.target_velocity     = {0, 0, 0};
        d.max_speed           = 0;
        d.has_target_location = false;
        return *this;
    }

    PositionalController &PositionalController::Move(const Geometry::Pointf &target) {
        return Move(Geometry::Point3D{target, 0});
    }

    PositionalController &PositionalController::Move(const Geometry::Point3D &target, float maxspeed) {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        auto &d               = getposdata();
        auto  direction       = target - d.location;
        auto  distance        = direction.Distance();
        d.max_speed           = std::max(0.f, maxspeed);
        d.target_location     = target;
        if(d.max_speed <= 0.f || (distance == 0.f && d.current_velocity.Distance() == 0.f)) {
            d.target_velocity     = {};
            d.has_target_location = false;
        }
        else {
            d.target_velocity     = distance > 0 ? direction * (d.max_speed / distance) : Geometry::Point3D{};
            d.has_target_location = true;
        }
        return *this;
    }

    PositionalController &PositionalController::Move(const Geometry::Pointf &target, float maxspeed) {
        return Move(Geometry::Point3D{target, 0}, maxspeed);
    }

    PositionalController &PositionalController::Move(const Geometry::Point3D &target, float maxspeed, float accel) {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        getposdata().acceleration = accel;
        return Move(target, maxspeed);
    }

    PositionalController &PositionalController::Move(const Geometry::Pointf &target, float maxspeed, float accel) {
        return Move(Geometry::Point3D{target, 0}, maxspeed, accel);
    }

    PositionalController &PositionalController::SetVelocity(const Geometry::Point3D &target) {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return *this;
        auto &d               = getposdata();
        d.current_velocity    = target;
        d.target_velocity     = target;
        d.max_speed           = 0;
        d.has_target_location = false;
        return *this;
    }

    PositionalController &PositionalController::SetVelocity(const Geometry::Pointf &target) {
        return SetVelocity(Geometry::Point3D{target, 0});
    }

    Geometry::Point3D PositionalController::GetLocation() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return {};
        return getposdata().location;
    }

    Geometry::Point3D PositionalController::GetVelocity() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return {};
        return getposdata().current_velocity;
    }

    Geometry::Point3D PositionalController::GetTargetLocation() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return {};
        return getposdata().target_location;
    }

    Geometry::Point3D PositionalController::GetTargetVelocity() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return {};
        return getposdata().target_velocity;
    }

    float PositionalController::GetAcceleration() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return 0.f;
        return getposdata().acceleration;
    }

    bool PositionalController::HasTargetLocation() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return false;
        return getposdata().has_target_location;
    }

    bool PositionalController::IsMoving() const {
        std::lock_guard guard(internal::propertylock);
        if(!IsValid())
            return false;
        return getposdata().ismoving();
    }

    // ------------------------------------------------------------------ Fire-and-Forget Helpers

    void PlayOnce(const Source &wavedata, float volume) {
        if(!IsAvailable() && !Current.IsValid())
            return;
        auto ret = wavedata.StartSeeking(0);
        if(ret == Source::Failed)
            return;
        internal::AllocateSlot(internal::Pools().basic, [&](BasicController::Data &d) {
            d.wavedata    = &wavedata;
            d.volume      = volume;
            d.autodestroy = true;
            d.looping     = false;
            d.position       = 0.0;
            d.position_dirty = true;
            if(ret == Source::Pending)
                d.waiting_for_seek = true;
            d.playing = true;
        });
    }

    void PlayOnce(const Source &wavedata, const Geometry::Point3D &location, float volume) {
        if(!IsAvailable() && !Current.IsValid())
            return;
        auto ret = wavedata.StartSeeking(0);
        if(ret == Source::Failed)
            return;
        internal::AllocateSlot(internal::Pools().positional, [&](PositionalController::Data &d) {
            d.wavedata    = &wavedata;
            d.volume      = volume;
            d.location    = location;
            d.autodestroy = true;
            d.looping     = false;
            d.position       = 0.0;
            d.position_dirty = true;
            if(ret == Source::Pending)
                d.waiting_for_seek = true;
            d.playing = true;
        });
    }

    Source::~Source() {
        internal::DrainSource(this);
    }

}
