#pragma once

#include "../Geometry/Point3D.h"
#include "../Geometry/Transform3D.h"
#include "Gorgon/Audio.h"
#include <mutex>


namespace Gorgon :: Audio {
namespace internal {
    class Loop;
}

    class Environment;

    /**
     * Listener class sets the properties for the audio listener. It is used for positional
     * audio. If enabled, listener position will cause audio lag and the speed will be used
     * to calculate doppler shift. The environment of the listener should not be destroyed
     * before listener. There are no checks performed.
     */
    class Listener {
        friend void AudioLoop();
        friend class Environment;
        friend class internal::Loop;
    public:

        Listener(Environment &env) : env(&env) {
            orientcalc();
        }

        /// Sets the velocity of the listener.
        void SetVelocity(const Geometry::Point3D &velocity) {
            std::lock_guard guard(internal::propertylock);
            this->current_velocity = velocity;
            target_velocity = velocity;
            max_speed = 0;
            has_target_location = false;
        }

        void SetVelocity(const Geometry::Pointf &velocity) {
            SetVelocity({velocity, 0});
        }

        /// Returns the current velocity of the listener.
        Geometry::Point3D GetVelocity() const {
            std::lock_guard guard(internal::propertylock);
            return current_velocity;
        }

        /// Changes the current location of the listener immediately and stops active movement.
        /// @warning Jumping instantly while positional audio is playing can cause a brief backward
        /// or sped-up audio artifact over one microstep due to the sudden change in acoustic lag.
        /// Prefer velocity/target-based Move() during playback and reserve instant jumps for setup
        /// or scene switches.
        void Move(const Geometry::Point3D &location) {
            std::lock_guard guard(internal::propertylock);
            
            this->location = location;

            target_location = location;
            current_velocity = {0, 0, 0};
            target_velocity = {0, 0, 0};
            max_speed = 0;
            has_target_location = false;
        }

        /// Changes the current location of the listener immediately and stops active movement.
        /// @warning Jumping instantly while positional audio is playing can cause a brief backward
        /// or sped-up audio artifact over one microstep due to the sudden change in acoustic lag.
        /// Prefer velocity/target-based Move() during playback and reserve instant jumps for setup
        /// or scene switches.
        void Move(const Geometry::Pointf &location) {
            Move({location, 0});
        }

        /// Moves the listener to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        void Move(const Geometry::Point3D &target, float maxspeed) {
            std::lock_guard guard(internal::propertylock);

            auto direction = target - GetLocation();
            auto distance = direction.Distance();
            max_speed = std::max(0.f, maxspeed);
            target_location = target;
            if(max_speed <= 0.f || (distance == 0.f && current_velocity.Distance() == 0.f)) {
                target_velocity = {};
                has_target_location = false;
            }
            else {
                target_velocity = distance > 0 ? direction * (max_speed / distance) : Geometry::Point3D{};
                has_target_location = true;
            }
        }

        /// Moves the sound source to the target location constrained by the maximum speed.
        void Move(const Geometry::Pointf &target, float maxspeed) {
            Move({target, 0}, maxspeed);
        }

        /// Moves the listener to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        void Move(const Geometry::Point3D &target, float maxspeed, float accel) {
            std::lock_guard guard(internal::propertylock);

            acceleration = accel;
            Move(target, maxspeed);
        }

        /// Moves the listener to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        void Move(const Geometry::Pointf &target, float maxspeed, float accel) {
            Move({target, 0}, maxspeed, accel);
        }

        /// Sets the rotational speed of the listener in radians per second.
        void SetRotationalSpeed(float speed) {
            std::lock_guard guard(internal::propertylock);
            current_rotational_speed = speed;
            target_rotational_speed = speed;
            max_rotational_speed = 0;
            has_target_rotation = false;
        }

        /// Returns the rotational speed of the listener in radians per second.
        float GetRotationalSpeed() const {
            std::lock_guard guard(internal::propertylock);
            return current_rotational_speed;
        }

        /// Changes the current 2D rotation of the listener in radians immediately and stops active rotation.
        /// @warning Snapping rotation instantly while positional audio is playing can cause a brief
        /// backward or sped-up audio artifact over one microstep due to the sudden change in
        /// ear-to-source acoustic lag. Prefer target/speed-based Rotate() during playback and
        /// reserve instant snaps for setup or scene switches.
        void Rotate(float angle) {
            std::lock_guard guard(internal::propertylock);

            rotation = normalizeangle(angle);
            target_rotation = rotation;
            current_rotational_speed = 0;
            target_rotational_speed = 0;
            max_rotational_speed = 0;
            has_target_rotation = false;

            rotcalc();
        }

        /// Rotates the listener to the target angle constrained by the maximum rotational speed.
        /// Takes the shortest angular path.
        void Rotate(float target, float maxspeed) {
            std::lock_guard guard(internal::propertylock);

            auto diff = normalizeangle(target - rotation);
            max_rotational_speed = std::abs(maxspeed);
            target_rotation = normalizeangle(target);
            if(max_rotational_speed <= 0.f || (diff == 0.f && current_rotational_speed == 0.f)) {
                target_rotational_speed = 0.f;
                has_target_rotation = false;
            }
            else {
                target_rotational_speed = diff > 0 ? max_rotational_speed : (diff < 0 ? -max_rotational_speed : 0.f);
                has_target_rotation = true;
            }
        }

        /// Rotates the listener to the target angle constrained by the maximum rotational speed.
        /// The listener will accelerate to the target rotational speed based on the rotational acceleration value.
        /// Updates the rotational acceleration value to the new value.
        void Rotate(float target, float maxspeed, float accel) {
            std::lock_guard guard(internal::propertylock);

            rotational_acceleration = accel;
            Rotate(target, maxspeed);
        }

        /// Returns the current 2D rotation of the listener in radians.
        float GetRotation() const {
            std::lock_guard guard(internal::propertylock);
            return rotation;
        }

        /// Changes the orientation of the listener. This function is not cheap and should not be
        /// used if it can be avoided. In the default orientation Z is up and the listener is facing +
        /// in the Y axis
        void SetOrientation(const Geometry::Point3D &up, const Geometry::Point3D &orientation) {
            std::lock_guard syncguard(internal::audiosync);
            std::lock_guard propguard(internal::propertylock);

            if(up.Distance() > 1e-6f)
                this->up = up.Normalize();
            if(orientation.Distance() > 1e-6f)
                this->orientation = orientation.Normalize();

            orientcalc();
        }

        /// Changes the orientation of the listener. This function is not cheap and should not be
        /// used if it can be avoided. In the default orientation Z is up and the listener is facing +
        /// in the Y axis
        void SetOrientation(const Geometry::Point3D &orientation) {
            std::lock_guard syncguard(internal::audiosync);
            std::lock_guard propguard(internal::propertylock);

            if(orientation.Distance() > 1e-6f)
                this->orientation = orientation.Normalize();

            orientcalc();
        }

        /// Returns the current location of the listener.
        Geometry::Point3D GetLocation() const {
            std::lock_guard guard(internal::propertylock);
            return location;
        }

        /// Returns the world forward orientation vector of the listener.
        Geometry::Point3D GetOrientation() const {
            std::lock_guard guard(internal::propertylock);
            return orientation;
        }

        /// Returns the world up vector of the listener.
        Geometry::Point3D GetUp() const {
            std::lock_guard guard(internal::propertylock);
            return up;
        }

        /// Returns the target location of the listener.
        Geometry::Point3D GetTargetLocation() const {
            std::lock_guard guard(internal::propertylock);
            return target_location;
        }

        /// Returns the target velocity of the listener.
        Geometry::Point3D GetTargetVelocity() const {
            std::lock_guard guard(internal::propertylock);
            return target_velocity;
        }

        /// Returns the acceleration of the listener in units per second squared.
        float GetAcceleration() const {
            std::lock_guard guard(internal::propertylock);
            return acceleration;
        }

        /// Returns whether the listener is moving toward a target location.
        bool HasTargetLocation() const {
            std::lock_guard guard(internal::propertylock);
            return has_target_location;
        }

        /// Returns whether the listener is currently moving.
        bool IsMoving() const {
            std::lock_guard guard(internal::propertylock);
            return ismoving();
        }

        /// Returns the target 2D rotation of the listener in radians.
        float GetTargetRotation() const {
            std::lock_guard guard(internal::propertylock);
            return target_rotation;
        }

        /// Returns the target rotational speed of the listener in radians per second.
        float GetTargetRotationalSpeed() const {
            std::lock_guard guard(internal::propertylock);
            return target_rotational_speed;
        }

        /// Returns the rotational acceleration of the listener in radians per second squared.
        float GetRotationalAcceleration() const {
            std::lock_guard guard(internal::propertylock);
            return rotational_acceleration;
        }

        /// Returns whether the listener is rotating toward a target angle.
        bool HasTargetRotation() const {
            std::lock_guard guard(internal::propertylock);
            return has_target_rotation;
        }

        /// Returns whether the listener is currently rotating.
        bool IsRotating() const {
            std::lock_guard guard(internal::propertylock);
            return isrotating();
        }

    private:
        bool ismoving() const {
            return has_target_location || current_velocity.Distance() > 0;
        }

        bool isrotating() const {
            return has_target_rotation || current_rotational_speed != 0;
        }

        static float normalizeangle(float angle) {
            angle = std::fmod(angle + PI, 2.f * PI);
            if(angle < 0)
                angle += 2.f * PI;
            return angle - PI;
        }

        /// Advances the listener by the given time in seconds.
        void progress(double seconds) {
            if(!ismoving() && !isrotating())
                return;

            //update velocity with smooth braking envelope
            auto remaining = target_location - location;
            if(has_target_location) {
                auto dist = remaining.Distance();
                float desired_speed = max_speed;
                if(acceleration > 0 && dist > 0)
                    desired_speed = std::min(desired_speed, std::sqrt(2.f * acceleration * dist));
                target_velocity = dist > 0 ? remaining * (desired_speed / dist) : Geometry::Point3D{};
            }

            auto velocity_delta = target_velocity - current_velocity;
            auto delta_length = velocity_delta.Distance();
            auto max_change = acceleration * float(seconds);
            if(acceleration <= 0 || delta_length <= max_change)
                current_velocity = target_velocity;
            else
                current_velocity += velocity_delta * (max_change / delta_length);

            //update position
            auto step    = current_velocity * float(seconds);
            float rem_sq  = remaining * remaining;
            float step_sq = step * step;
            float dot     = remaining * step;
            if(has_target_location && (rem_sq <= 1e-10f || (dot >= rem_sq && dot * dot >= 0.98f * rem_sq * step_sq))) {
                location = target_location;
                current_velocity = {};
                target_velocity = {};
                max_speed = 0;
                has_target_location = false;
            }
            else {
                location += step;
            }

            //update rotational acceleration with smooth braking envelope
            auto rot_remaining = normalizeangle(target_rotation - rotation);
            if(has_target_rotation) {
                float desired_rot_speed = max_rotational_speed;
                if(rotational_acceleration > 0)
                    desired_rot_speed = std::min(desired_rot_speed, std::sqrt(2.f * rotational_acceleration * std::abs(rot_remaining)));
                target_rotational_speed = rot_remaining > 0 ? desired_rot_speed : (rot_remaining < 0 ? -desired_rot_speed : 0.f);
            }

            auto rot_delta = target_rotational_speed - current_rotational_speed;
            auto rot_max_change = rotational_acceleration * float(seconds);
            if(rotational_acceleration <= 0 || std::abs(rot_delta) <= rot_max_change)
                current_rotational_speed = target_rotational_speed;
            else
                current_rotational_speed += rot_delta > 0 ? rot_max_change : -rot_max_change;

            //update rotation
            auto rot_step = current_rotational_speed * float(seconds);
            if(has_target_rotation &&
               (rot_remaining == 0.f ||
                (rot_remaining > 0.f && rot_step >= rot_remaining) ||
                (rot_remaining < 0.f && rot_step <= rot_remaining))) {
                rotation = target_rotation;
                current_rotational_speed = 0;
                target_rotational_speed = 0;
                max_rotational_speed = 0;
                has_target_rotation = false;
                rotcalc();
            }
            else if(rot_step != 0) {
                rotation = normalizeangle(rotation + rot_step);
                rotcalc();
            }
        }

        bool haschanged() const {
            if(!cached)
                return false;
            return location.X != cached_location.X || location.Y != cached_location.Y || location.Z != cached_location.Z ||
                   orientation.X != cached_orientation.X || orientation.Y != cached_orientation.Y || orientation.Z != cached_orientation.Z ||
                   up.X != cached_up.X || up.Y != cached_up.Y || up.Z != cached_up.Z ||
                   rotation != cached_rotation;
        }

        bool isdynamic() const {
            return ismoving() || isrotating() || haschanged();
        }

        void cache() {
            cached_location    = location;
            cached_orientation = orientation;
            cached_up          = up;
            cached_rotation    = rotation;
            cached             = true;
        }

        void orientcalc();
        void rotcalc();

        Geometry::Point3D location    = {0, 0, 0};
        Geometry::Point3D orientation = {0, 1, 0};
        Geometry::Point3D up          = {0, 0, 1};

        Geometry::Point3D current_velocity = {0, 0, 0};
        float max_speed = 0;
        float acceleration = 0; // 0 means instant speed change. Otherwise this is the change in speed per second.
        Geometry::Point3D target_velocity = {0, 0, 0};
        Geometry::Point3D target_location = {0, 0, 0};
        bool has_target_location = false;

        float rotation = 0;
        float current_rotational_speed = 0;
        float max_rotational_speed = 0;
        float rotational_acceleration = 0; // 0 means instant speed change. Otherwise this is the change in speed per second.
        float target_rotational_speed = 0;
        float target_rotation = 0;
        bool has_target_rotation = false;

        Geometry::Point3D cached_location    = {0, 0, 0};
        Geometry::Point3D cached_orientation = {0, 1, 0};
        Geometry::Point3D cached_up          = {0, 0, 1};
        float             cached_rotation    = 0.f;
        bool              cached             = false;

        Geometry::Transform3D world_transform;
        Geometry::Transform3D transform;

        Environment *env;
    };
}
