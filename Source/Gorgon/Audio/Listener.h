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
            has_target_location = false;
        }

        void SetVelocity(const Geometry::Pointf &velocity) {
            SetVelocity({velocity, 0});
        }

        /// Returns the current velocity of the listener.
        Geometry::Point3D GetVelocity() const {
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
            target_velocity = distance > 0 ? direction * (maxspeed / distance) : Geometry::Point3D{};
            target_location = target;
            has_target_location = true;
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
        void Move(const Geometry::Point &target, float maxspeed, float accel) {
            Move({target, 0}, maxspeed, accel);
        }

        /// Sets the rotational speed of the listener in radians per second.
        void SetRotationalSpeed(float speed) {
            std::lock_guard guard(internal::propertylock);
            current_rotational_speed = speed;
            target_rotational_speed = speed;
            has_target_rotation = false;
        }

        /// Returns the rotational speed of the listener in radians per second.
        float GetRotationalSpeed() const {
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
            has_target_rotation = false;

            rotcalc();
        }

        /// Rotates the listener to the target angle constrained by the maximum rotational speed.
        /// Takes the shortest angular path.
        void Rotate(float target, float maxspeed) {
            std::lock_guard guard(internal::propertylock);

            auto diff = normalizeangle(target - rotation);
            target_rotational_speed = diff > 0 ? std::abs(maxspeed) : (diff < 0 ? -std::abs(maxspeed) : 0.f);
            target_rotation = normalizeangle(target);
            has_target_rotation = true;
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
            return rotation;
        }

        /// Changes the orientation of the listener. This function is not cheap and should not be
        /// used if it can be avoided. In the default orientation Z is up and the listener is facing +
        /// in the Y axis
        void SetOrientation(const Geometry::Point3D &up, const Geometry::Point3D &orientation) {
            std::lock_guard guard(internal::audiosync);

            this->up = up;
            this->up.Normalize();
            this->orientation = orientation;
            this->orientation.Normalize();

            orientcalc();
        }

        /// Changes the orientation of the listener. This function is not cheap and should not be
        /// used if it can be avoided. In the default orientation Z is up and the listener is facing +
        /// in the Y axis
        void SetOrientation(const Geometry::Point3D &orientation) {
            std::lock_guard guard(internal::audiosync);

            this->orientation = orientation;
            this->orientation.Normalize();

            orientcalc();
        }

        /// Returns the current location of the listener.
        Geometry::Point3D GetLocation() const {
            return location;
        }

        /// Returns the world forward orientation vector of the listener.
        Geometry::Point3D GetOrientation() const {
            return orientation;
        }

        /// Returns the world up vector of the listener.
        Geometry::Point3D GetUp() const {
            return up;
        }

        /// Returns the target location of the listener.
        Geometry::Point3D GetTargetLocation() const {
            return target_location;
        }

        /// Returns the target velocity of the listener.
        Geometry::Point3D GetTargetVelocity() const {
            return target_velocity;
        }

        /// Returns the acceleration of the listener in units per second squared.
        float GetAcceleration() const {
            return acceleration;
        }

        /// Returns whether the listener is moving toward a target location.
        bool HasTargetLocation() const {
            return has_target_location;
        }

        /// Returns whether the listener is currently moving.
        bool IsMoving() const {
            return has_target_location || current_velocity.Distance() > 0;
        }

        /// Returns the target 2D rotation of the listener in radians.
        float GetTargetRotation() const {
            return target_rotation;
        }

        /// Returns the target rotational speed of the listener in radians per second.
        float GetTargetRotationalSpeed() const {
            return target_rotational_speed;
        }

        /// Returns the rotational acceleration of the listener in radians per second squared.
        float GetRotationalAcceleration() const {
            return rotational_acceleration;
        }

        /// Returns whether the listener is rotating toward a target angle.
        bool HasTargetRotation() const {
            return has_target_rotation;
        }

        /// Returns whether the listener is currently rotating.
        bool IsRotating() const {
            return has_target_rotation || current_rotational_speed != 0;
        }

    private:
        static float normalizeangle(float angle) {
            angle = std::fmod(angle + PI, 2.f * PI);
            if(angle < 0)
                angle += 2.f * PI;
            return angle - PI;
        }

        /// Advances the listener by the given time in seconds.
        void progress(double seconds) {
            //update velocity
            auto velocity_delta = target_velocity - current_velocity;
            auto delta_length = velocity_delta.Distance();
            auto max_change = acceleration * float(seconds);
            if(acceleration <= 0 || delta_length <= max_change)
                current_velocity = target_velocity;
            else
                current_velocity += velocity_delta * (max_change / delta_length);

            //update position
            auto remaining = target_location - location;
            auto step = current_velocity * float(seconds);
            if(has_target_location && step.Distance() > 0 && remaining * step >= step * step) {
                Move(target_location);
                current_velocity = {};
                target_velocity = {};
                has_target_location = false;
            }
            else {
                location += step;
            }

            //update rotational acceleration
            auto rot_delta = target_rotational_speed - current_rotational_speed;
            auto rot_max_change = rotational_acceleration * float(seconds);
            if(rotational_acceleration <= 0 || std::abs(rot_delta) <= rot_max_change)
                current_rotational_speed = target_rotational_speed;
            else
                current_rotational_speed += rot_delta > 0 ? rot_max_change : -rot_max_change;

            //update rotation
            auto rot_remaining = normalizeangle(target_rotation - rotation);
            auto rot_step = current_rotational_speed * float(seconds);
            if(has_target_rotation && std::abs(rot_step) > 0 &&
               ((rot_remaining >= 0 && rot_step >= rot_remaining) || (rot_remaining <= 0 && rot_step <= rot_remaining))) {
                rotation = target_rotation;
                current_rotational_speed = 0;
                target_rotational_speed = 0;
                has_target_rotation = false;
                rotcalc();
            }
            else if(rot_step != 0) {
                rotation = normalizeangle(rotation + rot_step);
                rotcalc();
            }
        }

        void orientcalc();
        void rotcalc();

        Geometry::Point3D location    = {0, 0, 0};
        Geometry::Point3D orientation = {0, 1, 0};
        Geometry::Point3D up          = {0, 0, 1};

        Geometry::Point3D current_velocity = {0, 0, 0};
        float acceleration = 0; // 0 means instant speed change. Otherwise this is the change in speed per second.
        Geometry::Point3D target_velocity = {0, 0, 0};
        Geometry::Point3D target_location = {0, 0, 0};
        bool has_target_location = false;

        float rotation = 0;
        float current_rotational_speed = 0;
        float rotational_acceleration = 0; // 0 means instant speed change. Otherwise this is the change in speed per second.
        float target_rotational_speed = 0;
        float target_rotation = 0;
        bool has_target_rotation = false;

        Geometry::Transform3D world_transform;
        Geometry::Transform3D transform;

        Environment *env;
    };
}
