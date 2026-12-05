#include "Controllers.h"


#include "../Geometry/Point3D.h"
#include "../Geometry/Transform3D.h"
#include <mutex>

namespace Gorgon :: Audio {

	namespace internal {
        extern std::recursive_mutex propertylock;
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
            std::lock_guard guard(internal::propertylock);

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
            std::lock_guard guard(internal::propertylock);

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
            std::lock_guard guard(internal::propertylock);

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
            std::lock_guard guard(internal::propertylock);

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

        /// Returns the target location of the sound source.
        Geometry::Point3D GetTargetLocation() const {
            return target_location;
        }

        /// Returns the target velocity of the sound source.
        Geometry::Point3D GetTargetVelocity() const {
            return target_velocity;
        }

        /// Returns the acceleration of the sound source in units per second squared.
        float GetAcceleration() const {
            return acceleration;
        }

        /// Returns whether the sound source is moving toward a target location.
        bool HasTargetLocation() const {
            return has_target_location;
        }

        /// Returns whether the sound source is currently moving.
        bool IsMoving() const {
            return has_target_location || current_velocity.Distance() > 0;
        }

    private:
        /// Moves the current cached values to previous and caches the location and velocity of this
        /// source relative to the listener. Velocity is relative to the listener's velocity. Both
        /// are rotated into listener space (rotation only, so velocity is not translated) using the
        /// listener's transform, which maps from listener space to world space. Should be called by
        /// the audio loop once per loop while holding the position lock.
        void cache(const Geometry::Point3D &listenerlocation, const Geometry::Point3D &listenervelocity, 
                   const Geometry::Transform3D &listenertransform) {
            //rotation part of the transform is orthonormal, its inverse is its transpose.
            auto tolistener = [&](const Geometry::Point3D &v) {
                return Geometry::Point3D(
                    v.X * listenertransform.Get(0, 0) + v.Y * listenertransform.Get(1, 0) + v.Z * listenertransform.Get(2, 0),
                    v.X * listenertransform.Get(0, 1) + v.Y * listenertransform.Get(1, 1) + v.Z * listenertransform.Get(2, 1),
                    v.X * listenertransform.Get(0, 2) + v.Y * listenertransform.Get(1, 2) + v.Z * listenertransform.Get(2, 2)
                );
            };

            previous_relative_location = current_relative_location;
            previous_relative_velocity = current_relative_velocity;
            current_relative_location  = tolistener(GetLocation() - listenerlocation);
            current_relative_velocity  = tolistener(current_velocity - listenervelocity);
        }

        /// Advances the sound source by the given time in seconds.
        void progress(double seconds) override {
            auto velocity_delta = target_velocity - current_velocity;
            auto delta_length = velocity_delta.Distance();
            auto max_change = acceleration * float(seconds);
            if(acceleration <= 0 || delta_length <= max_change)
                current_velocity = target_velocity;
            else
                current_velocity += velocity_delta * (max_change / delta_length);

            auto location = GetLocation();
            auto remaining = target_location - location;
            auto step = current_velocity * float(seconds);
            if(has_target_location && step.Distance() > 0 && remaining * step >= step * step) {
                Move(target_location);
                current_velocity = {};
                target_velocity = {};
                has_target_location = false;
            }
            else
                Move(location + step);
        }

        Geometry::Point3D target_location = {0, 0, 0};
        Geometry::Point3D current_velocity = {0, 0, 0};
        Geometry::Point3D target_velocity = {0, 0, 0};
        float acceleration = 0; // 0 means instant speed change. Otherwise this is the change in speed per second. 
        bool has_target_location = false;

        // Listener relative values cached by the audio loop. Previous is from the loop before the 
        // current one. Only the audio loop accesses these.
        Geometry::Point3D current_relative_location  = {0, 0, 0};
        Geometry::Point3D current_relative_velocity  = {0, 0, 0};
        Geometry::Point3D previous_relative_location = {0, 0, 0};
        Geometry::Point3D previous_relative_velocity = {0, 0, 0};
    };
}