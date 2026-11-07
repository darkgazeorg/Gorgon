#include "Controllers.h"


#include "../Geometry/Point3D.h"
#include <mutex>

namespace Gorgon :: Audio {

	namespace internal {
        extern std::recursive_mutex positionlock;
    }

    /**
    * Positional controller allows sounds to be played at a specific location. This helps user to identify to location 
    * of the sound source. However, in games, it would be a better idea to consider advanced positional controller as 
    * it enables sound lag due to distance and doppler shift. These would add to the realism of the sound. If there is 
    * mono channel in the audio data, this controller will exclusively use mono data and optionally low frequency data.
    * If mono channel does not exists, this controller will mix all channels except low frequency and playback the mixed 
    * data. If there is no low frequency speaker in the config, low frequency data will be mixed into the output data.
    */
    class PositionalController : public BasicController {
        friend void AudioLoop();
        friend class internal::Loop;
    public:
        
        /// Default constructor
        PositionalController() = default;
        
        /// Filling constructor
        PositionalController(const Source &wavedata) : BasicController(wavedata) { }
        
        ~PositionalController() {
            RemoveMe();        
        }
        
        /// Changes the location of the sound source. 
        void Move(const Geometry::Point3D &target) {
            location = target;
        }
        
        /// Changes the location of the sound source.
        void Move(const Geometry::Pointf &target) {
            std::lock_guard guard(internal::positionlock);

            location = {target, 0};
        }
        
        /// Returns the current location of the sound source.
        Geometry::Point3D GetLocation() const {
            return location;
        }
        
        virtual ControllerType Type() const override { return ControllerType::Positional; }

    private:
        Geometry::Point3D location = {0, 0, 0};
    };

    
    class AdvancedPositionalController : public PositionalController {
        friend void AudioLoop();
        friend class internal::Loop;

    public:

        /// Changes the velocity of the sound source immediately.
        void SetVelocity(const Geometry::Point3D &target) {
            std::lock_guard guard(internal::positionlock);

            current_velocity = target;
            target_velocity = target;
            has_target_location = false;
        }
        
        /// Changes the velocity of the sound source immediately.
        void SetVelocity(const Geometry::Pointf &target) {
            SetVelocity({target, 0});
        }
        

        /// Returns the current velocity of the listener.
        Geometry::Point3D GetVelocity() const {
            return current_velocity;
        }

        using PositionalController::Move;

        /// Moves the sound source to the target location constrained by the maximum speed. 
        /// The sound source will accelerate to the target speed based on the acceleration value.
        void Move(const Geometry::Point3D &target, float maxspeed) {
            std::lock_guard guard(internal::positionlock);

            auto direction = target - GetLocation();
            auto distance = direction.Distance();
            target_velocity = distance > 0 ? direction * (maxspeed / distance) : Geometry::Point3D{};
            target_location = target;
            has_target_location = true;
        }

        /// Moves the sound source to the target location constrained by the maximum speed.
        void Move(const Geometry::Pointf &target, float maxspeed) {
            Move({target, 0}, maxspeed);
        }

        /// Moves the sound source to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        void Move(const Geometry::Point3D &target, float maxspeed, float accel) {
            std::lock_guard guard(internal::positionlock);

            acceleration = accel;
            Move(target, maxspeed);
        }

        /// Moves the sound source to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        void Move(const Geometry::Point &target, float maxspeed, float accel) {
            Move({target, 0}, maxspeed, accel);
        }

        virtual ControllerType Type() const override { return ControllerType::AdvancedPositional; }

        /// Returns the location of the sound source cached at the current audio loop.
        Geometry::Point3D GetCachedLocation() const {
            return cached_location;
        }

        /// Returns the velocity of the sound source cached at the current audio loop.
        Geometry::Point3D GetCachedVelocity() const {
            return cached_velocity;
        }

        /// Returns the location of the sound source cached at the previous audio loop.
        Geometry::Point3D GetPreviousLocation() const {
            return previous_location;
        }

        /// Returns the velocity of the sound source cached at the previous audio loop.
        Geometry::Point3D GetPreviousVelocity() const {
            return previous_velocity;
        }

    protected:
        /// Moves the current cached values to previous and caches the live location and velocity.
        /// Should be called by the audio loop once per loop while holding the position lock.
        void cache() {
            previous_location = cached_location;
            previous_velocity = cached_velocity;
            cached_location   = GetLocation();
            cached_velocity   = current_velocity;
        }

        void progress(unsigned timepassed) override {
            auto velocity_delta = target_velocity - current_velocity;
            auto delta_length = velocity_delta.Distance();
            auto max_change = acceleration * float(timepassed) / 1000;
            if(acceleration <= 0 || delta_length <= max_change)
                current_velocity = target_velocity;
            else
                current_velocity += velocity_delta * (max_change / delta_length);

            auto location = GetLocation();
            auto remaining = target_location - location;
            auto step = current_velocity * float(timepassed) / 1000;
            if(has_target_location && step.Distance() > 0 && remaining * step >= step * step) {
                Move(target_location);
                current_velocity = {};
                target_velocity = {};
                has_target_location = false;
            }
            else
                Move(location + step);
        }

    private:
        Geometry::Point3D target_location = {0, 0, 0};
        Geometry::Point3D current_velocity = {0, 0, 0};
        Geometry::Point3D target_velocity = {0, 0, 0};
        float acceleration = 0; // 0 means instant speed change. Otherwise this is the change in speed per second. 
        bool has_target_location = false;

        // Snapshots taken by the audio loop; previous is from the loop before the current one.
        Geometry::Point3D cached_location   = {0, 0, 0};
        Geometry::Point3D cached_velocity   = {0, 0, 0};
        Geometry::Point3D previous_location = {0, 0, 0};
        Geometry::Point3D previous_velocity = {0, 0, 0};
    };
}