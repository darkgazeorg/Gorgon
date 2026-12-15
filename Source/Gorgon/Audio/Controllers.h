#pragma once

#include "Source.h"

#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace Gorgon :: Audio {

class Device;

namespace internal {

    class Loop;

    void ConfigureOfflineDevice(const Device &device);

    class OfflineRenderer {
    public:
        explicit OfflineRenderer(int max_frames = 4096);
        ~OfflineRenderer();

        bool Render(int frames);
        const std::vector<float> &GetData() const;
        int GetSize() const;
        int GetChannelCount() const;

    private:
        std::unique_ptr<Loop> loop;
    };

    enum class SlotState : uint8_t {
        Free,
        Active,
        PendingDelete
    };

    template<class Data_>
    struct ControllerPool {
        static constexpr std::size_t InitialCapacity = 64;

        ControllerPool() {
            data.reserve(InitialCapacity);
            freelist.reserve(InitialCapacity);
        }

        std::vector<Data_>    data;
        std::vector<uint32_t> freelist;
    };

    template<class Data_>
    inline void ReclaimPool(ControllerPool<Data_> &pool) {
        for(std::size_t i = 0; i < pool.data.size(); i++) {
            if(pool.data[i].state == SlotState::PendingDelete) {
                pool.data[i] = Data_{};
                pool.data[i].state = SlotState::Free;
                pool.freelist.push_back(static_cast<uint32_t>(i));
            }
        }
    }

    extern std::atomic<bool> pools_alive;

}

    /**
    * Identifies controller types. 
    */
    enum class ControllerType {
        Basic,
        Positional
    };
    
    /**
    * This is the base class for all controllers. All controllers are move-only handles into internal pools
    * and use fluent interface.
    */
    class Controller {
    public:
        static constexpr uint32_t Invalid = std::numeric_limits<uint32_t>::max();

        Controller(const Controller &) = delete;
        Controller &operator=(const Controller &) = delete;

        virtual ~Controller();

        /// Returns the type of the controller
        ControllerType Type() const { return type; }

        /// Returns whether this handle points to a live controller slot
        bool IsValid() const { return index != Invalid; }

    protected:
        Controller(ControllerType type, uint32_t index) : type(type), index(index) {}

        Controller(Controller &&other) noexcept : type(other.type), index(other.index) {
            other.index = Invalid;
        }

        Controller &operator=(Controller &&other) noexcept;

        void release() noexcept;

        ControllerType type  = ControllerType::Basic;
        uint32_t       index = Invalid;
    };
    
    /**
    * Basic controller, allows non-positional playback of data buffer. Timing is stored in seconds.
    */
    class BasicController : public Controller {
        friend class internal::Loop;
    public:
        struct Data {
            // Live state (protected by propertylock; wavedata writes also hold audiosync)
            internal::SlotState state          = internal::SlotState::Active;
            bool                autodestroy    = false;
            const Source       *wavedata       = nullptr;
            float               volume         = 1.f;
            double              position            = 0.0; // in seconds
            bool                playing             = false;
            bool                looping             = false;
            bool                position_dirty      = false;
            bool                initial_seek_needed = false;
            bool                waiting_for_seek    = false;
            bool                finished            = false;

            // Audio-loop frame snapshot (written in Phase 1 under propertylock, rendered in Phase 2 under audiosync)
            bool   frame_active         = false;
            float  frame_volume         = 1.f;
            double frame_position       = 0.0;
            bool   frame_looping        = false;
            bool   frame_finished       = false;
            bool   frame_unknown_source = false;

            float GetDuration() const { return wavedata ? wavedata->GetLength() : 0.f; }
        };

        /// Default constructor
        BasicController();

        /// Filling constructor
        BasicController(const Source &wavedata);

        BasicController(const BasicController &) = delete;
        BasicController &operator=(const BasicController &) = delete;

        BasicController(BasicController &&) noexcept = default;
        BasicController &operator=(BasicController &&) noexcept = default;

        ~BasicController() override = default;
        
        /// Returns whether this controller has data
        bool HasData() const;
        
        /// Releases the data being played by this controller
        BasicController &ReleaseData();
        
        /// Sets the data to be played by this controller. Timing might be percent based, thus,
        /// when an audio data is swapped with another, playback position can be moved. Additionally,
        /// if the timing is stored in seconds, swapping wavedata might cause playback to stop
        /// or loop to the start immediately.
        BasicController &SetData(const Source &wavedata);
        
        /// Plays this sound. When called, this function will unset looping flag. If there is no 
        /// wavedata associated with this controller, nothing happens until the data is set, after
        /// data is set, it starts playing immediately.
        BasicController &Play();
        
        /// Plays this sound. When called, this function will set looping flag. If there is no 
        /// wavedata associated with this controller, nothing happens until the data is set, after
        /// data is set, it starts playing immediately.
        BasicController &Loop();
        
        /// Pauses the playback. Next time when a play or loop is called, the playback will continue
        /// from where it left off. Use Reset to start over.
        BasicController &Pause();
        
        /// Resets the playback to the beginning of the buffer. This function will not stop the playback.
        BasicController &Reset();
        
        /// Changes the point of playback to the given time in seconds. This function will not start or
        /// stop the playback
        BasicController &Seek(float target);

        /// Changes the point of playback to the given time in fraction: 1 would be the end of buffer.
        /// This function will not start or stop the playback
        BasicController &SeekTo(float target);

        /// Changes the volume of the playback. 1 would mean the volume is not modified. While its possible
        /// to use higher values, it might cause distortion in the sound.
        BasicController &SetVolume(float volume);
        
        /// Returns the current volume of the playback
        float GetVolume() const;
        
        /// Returns the duration of the audio buffer in seconds. This function will return 0 if data is not set.
        float GetDuration() const;
        
        /// Returns the current playback time in seconds
        float GetCurrentTime() const;
        
        /// Returns the fraction of the audio that is played
        float GetCurrentFraction() const;
        
        /// Whether the audio is finished playing
        bool IsFinished() const;
        
        /// Whether the audio is being played right now
        bool IsPlaying() const;
        
        /// Whether the audio is being looped
        bool IsLooping() const;

    protected:
        BasicController(ControllerType type, uint32_t index) : Controller(type, index) {}

        Data &getdata();
        const Data &getdata() const;

    private:
        BasicController &play(bool loop);
    };

    /// Plays a sound source once without returning a controller handle.
    /// The underlying slot is automatically reclaimed once playback finishes.
    void PlayOnce(const Source &wavedata, float volume = 1.f);
    
}
