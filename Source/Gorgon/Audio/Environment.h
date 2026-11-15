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
            std::lock_guard guard(internal::positionlock);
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

        /// Changes the current location of the listener.
        void Move(const Geometry::Point3D &location) {
            this->location = location;

            target_location = location;
            current_velocity = {0, 0, 0};
            target_velocity = {0, 0, 0};
            
            poscalc();
        }

        /// Changes the current location of the listener.
        void Move(const Geometry::Pointf &location) {
            Move({location, 0});
        }

        /// Moves the listener to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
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

        /// Moves the listener to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        void Move(const Geometry::Point3D &target, float maxspeed, float accel) {
            std::lock_guard guard(internal::positionlock);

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
			std::lock_guard guard(internal::positionlock);
			current_rotational_speed = speed;
			target_rotational_speed = speed;
			has_target_rotation = false;
		}

		/// Returns the current rotational speed of the listener in radians per second.
		float GetRotationalSpeed() const {
			return current_rotational_speed;
		}

		/// Changes the current 2D rotation of the listener in radians.
		void Rotate(float angle) {
			std::lock_guard guard(internal::positionlock);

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
			std::lock_guard guard(internal::positionlock);

			auto diff = normalizeangle(target - rotation);
			target_rotational_speed = diff > 0 ? std::abs(maxspeed) : (diff < 0 ? -std::abs(maxspeed) : 0.f);
			target_rotation = normalizeangle(target);
			has_target_rotation = true;
		}

		/// Rotates the listener to the target angle constrained by the maximum rotational speed.
		/// The listener will accelerate to the target rotational speed based on the rotational acceleration value.
		/// Updates the rotational acceleration value to the new value.
		void Rotate(float target, float maxspeed, float accel) {
			std::lock_guard guard(internal::positionlock);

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
			this->up = up;
			this->orientation = location;
            
            orientcalc();
		}

		/// Changes the orientation of the listener. This function is not cheap and should not be
		/// used if it can be avoided. In the default orientation Z is up and the listener is facing +
		/// in the Y axis
		void SetOrientation(const Geometry::Point3D &location) {
            std::lock_guard guard(internal::positionlock);

			this->orientation = location;
            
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

            auto rot_delta = target_rotational_speed - current_rotational_speed;
            auto rot_max_change = rotational_acceleration * float(seconds);
            if(rotational_acceleration <= 0 || std::abs(rot_delta) <= rot_max_change)
                current_rotational_speed = target_rotational_speed;
            else
                current_rotational_speed += rot_delta > 0 ? rot_max_change : -rot_max_change;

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

        void poscalc();
        void orientcalc();
        void rotcalc();
        
        Geometry::Point3D location    = {0, 0, 0};
		Geometry::Point3D orientation = {0, 1, 0};
		Geometry::Point3D up		  = {0, 0, 1};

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
        Geometry::Transform3D invtransform;
        
        Geometry::Point3D leftpos, rightpos; //position of the left and right ear

        Environment *env;
    };

    
    /**
     * The environment which the audio system works on. Default unit is meters. Current design of enviroment would change.
     * The final design should have replacable environment tied to playback buffers.
     */
    class Environment {
        friend void AudioLoop();
        friend class Listener;
        friend class internal::Loop;
    public:
        Environment() : listener(*this) {
            init();
        }

        /// Sets the number of world units per meter.
        void SetUnitsPerMeter(float value) {
            unitspermeter = value;
        }

        /// Returns the number of world units per meter.
        float GetUnitsPerMeter() const {
            return unitspermeter;
        }

        /// Sets the speed of sound in world units per second.
        void SetSpeedOfSound(float value) {
            speedofsound = value;
        }

        /// Returns the speed of sound in world units per second.
        float GetSpeedOfSound() const {
            return speedofsound;
        }

        /// Sets the reference recording distance in world units.
        void SetRecordingDistance(float value) {
            recordingdistance = value;
        }

        /// Returns the reference recording distance in world units.
        float GetRecordingDistance() const {
            return recordingdistance;
        }
        
        /// Changes the attunation factor, higher values will attunate sound more, causing a faster fall off.
        void SetAttuniationFactor(float value) {
            attuniationfactor=value;
        }

        /// Returns the attenuation factor.
        float GetAttuniationFactor() const {
            return attuniationfactor;
        }

        /// Sets the maximum audible distance in world units.
        void SetMaxDistance(float value) {
            maxdistance = value;
        }

        /// Returns the maximum audible distance in world units.
        float GetMaxDistance() const {
            return maxdistance;
        }
        
        /// Changes the radius of the head of listener.
        void SetHeadRadius(float value) {
            headradius = value;
            
            listener.poscalc();
        }

        /// Returns the radius of the head of listener.
        float GetHeadRadius() const {
            return headradius;
        }

        /// Sets the HRTF perimeter distance used for cross-ear travel.
        void SetHRTFDistance(float value) {
            hrtfdistance = value;
        }

        /// Returns the HRTF perimeter distance used for cross-ear travel.
        float GetHRTFDistance() const {
            return hrtfdistance;
        }
        
        /// Changes the percent of sound not blocked by the head. This calculation might change in time.
        void SetNonBlocked(float value) {
            nonblocked = value;
        }

        /// Returns the percent of sound not blocked by the head.
        float GetNonBlocked() const {
            return nonblocked;
        }
        
        /// Changes the difference of hearing direction cause by the auricles.
        void SetAuricleAngle(float value) {
            auricleangle = value;
            
            left  = { std::cos(PI-auricleangle), -std::sin(PI-auricleangle), 0};
            right = { std::cos(   auricleangle), -std::sin(   auricleangle), 0};
        }

        /// Returns the difference of hearing direction caused by the auricles in radians.
        float GetAuricleAngle() const {
            return auricleangle;
        }
        
        /// Sets the real world location of the speakers.
        void SetSpeakerLocation(int index, Geometry::Point3D value) {
            if(index<0 || index>=4)
                throw std::runtime_error("There are 4 speakers that can be configured");
            
            speaker_locations[index] = value;
            
            init();
        }

        /// Returns the real world location of the specified speaker.
        Geometry::Point3D GetSpeakerLocation(int index) const {
            if(index<0 || index>=4)
                throw std::runtime_error("There are 4 speakers that can be configured");

            return speaker_locations[index];
        }

        /// Sets the simulation microstep duration in seconds (default 0.002s = 2ms).
        void SetMicrostepDuration(double seconds) {
            microstepduration = seconds;
        }

        /// Returns the simulation microstep duration in seconds.
        double GetMicrostepDuration() const {
            return microstepduration;
        }
        
        /// Returns the current listener object
        Listener &GetListener() {
            return listener;
        }
        
        /// Currently active environment.
        static Environment Current;
        
    private:
        void init();
        
        void updateorientation();
        
        float unitspermeter      = 1;
        
        float speedofsound       = 340.29f; //units/sec
        
        float recordingdistance  = 1.f;     //units
        
        float attuniationfactor  = 0.1f;    //Higher values will attenuation more
        
        float maxdistance        = 200.f;   //units

        double microstepduration = 0.002;   //seconds (2ms)
        
        float nonblocked         = 0.2f;    //amount of sound that is not blocked by head
        
        float headradius         = 0.15f;   //units, rough size of the head
        
        float hrtfdistance       = 0.666f;  //units, rough perimeter that the sound should travel to reach other ear ²  
        
        Geometry::Point3D left, right;      //vectors for left and right ear hearing ²
        
        float auricleangle       = 0.0f;   //this angle in radians covers the angle difference caused by auircle.
        
        Geometry::Point3D speaker_locations[4] = {
            { .1f,-.1f, 0.f},
            {-.1f,-.1f, 0.f},
            { .1f, .3f, 0.f},
            {-.1f, .3f, 0.f},
        };
        
        Geometry::Point3D speaker_vectors[4]; // ²
        float             speaker_boost[4];   // ²
        
        // ² calculated
        
        /// Currently active listener.
        Listener listener;
    };
    
    inline void Listener::poscalc() {
        leftpos = location - transform * Geometry::Point3D(env->headradius, 0, 0);
        rightpos= location + transform * Geometry::Point3D(env->headradius, 0, 0);
    }

}
