#pragma once

#include "Controllers.h"

#include "../Geometry/Point3D.h"
#include "../Geometry/Transform3D.h"

#include <algorithm>
#include <cmath>

namespace Gorgon :: Audio {

    class Environment;

    /**
    * Positional controller allows sounds to be played at a specific location in 3D space with optional
    * velocity, target-based movement, and acceleration. If there is a mono channel in the audio data,
    * this controller will exclusively use mono data and optionally low frequency data. If mono channel
    * does not exist, this controller will mix all channels except low frequency and playback the mixed
    * data. If there is no low frequency speaker in the config, low frequency data will be mixed into
    * the output data.
    */
    class PositionalController : public BasicController {
        friend class internal::Loop;
    public:
        struct Data : BasicController::Data {
            Geometry::Point3D location            = {0, 0, 0};
            Geometry::Point3D target_location     = {0, 0, 0};
            Geometry::Point3D current_velocity    = {0, 0, 0};
            Geometry::Point3D target_velocity     = {0, 0, 0};
            float             max_speed           = 0;
            float             acceleration        = 0; // 0 means instant speed change. Otherwise this is the change in speed per second.
            bool              has_target_location = false;

            // Cached audio-loop rendering parameters (written in Phase 1 / microstep cache under
            // propertylock, read in Phase 2 under audiosync).
            float  prev_gain[4]  = {0.f, 0.f, 0.f, 0.f}; // Headphones/Stereo: [0]=FL, [1]=FR; Surround: FL, FR, BL, BR
            float  curr_gain[4]  = {0.f, 0.f, 0.f, 0.f};
            float  prev_lfe_gain = 0.f;
            float  curr_lfe_gain = 0.f;
            double prev_lag[2]   = {0.0, 0.0}; // seconds; Headphones: [0]=left ear, [1]=right ear; Speakers: [0]=[1]=listener center
            double curr_lag[2]   = {0.0, 0.0};
            double pos_start[2]  = {0.0, 0.0}; // retarded playback position at start of step (seconds)
            double pos_end[2]    = {0.0, 0.0}; // retarded playback position at end of step (seconds)
            Geometry::Point3D last_cached_location = {0, 0, 0};
            bool   cached          = false;
            bool   frame_microstep = false;

            bool ismoving() const {
                return has_target_location || current_velocity.Distance() > 0;
            }

            bool hasjumped() const {
                return cached && (location.X != last_cached_location.X ||
                                  location.Y != last_cached_location.Y ||
                                  location.Z != last_cached_location.Z);
            }

            /// Advances the sound source by the given time in seconds.
            void progress(double seconds) {
                auto remaining = target_location - location;
                if(has_target_location) {
                    auto dist = remaining.Distance();
                    float desired_speed = max_speed;
                    if(acceleration > 0 && dist > 0)
                        desired_speed = std::min(desired_speed, std::sqrt(2.f * acceleration * dist));
                    target_velocity = dist > 0 ? remaining * (desired_speed / dist) : Geometry::Point3D{};
                }

                auto velocity_delta = target_velocity - current_velocity;
                auto delta_length   = velocity_delta.Distance();
                auto max_change     = acceleration * float(seconds);
                if(acceleration <= 0 || delta_length <= max_change)
                    current_velocity = target_velocity;
                else
                    current_velocity += velocity_delta * (max_change / delta_length);

                auto step    = current_velocity * float(seconds);
                float rem_sq  = remaining * remaining;
                float step_sq = step * step;
                float dot     = remaining * step;
                if(has_target_location && (rem_sq <= 1e-10f || (dot >= rem_sq && dot * dot >= 0.98f * rem_sq * step_sq))) {
                    location            = target_location;
                    current_velocity    = {};
                    target_velocity     = {};
                    max_speed           = 0;
                    has_target_location = false;
                }
                else {
                    location += step;
                }
            }

            /// Shifts current cached gains/lags to previous, computes new listener-space speaker gains
            /// and acoustic lags, and updates retarded playback endpoints [pos_start, pos_end].
            void cache(const Geometry::Point3D &listenerlocation,
                       const Geometry::Transform3D &listenertransform,
                       const Environment &env,
                       bool is_headphones,
                       bool is_surround,
                       double step_start_pos,
                       double step_end_pos);
        };

        /// Default constructor
        PositionalController();

        /// Filling constructor
        PositionalController(const Source &wavedata);

        PositionalController(const PositionalController &) = delete;
        PositionalController &operator=(const PositionalController &) = delete;

        PositionalController(PositionalController &&) noexcept = default;
        PositionalController &operator=(PositionalController &&) noexcept = default;

        ~PositionalController() override = default;

        PositionalController &ReleaseData() { BasicController::ReleaseData(); return *this; }
        PositionalController &SetData(const Source &wavedata) { BasicController::SetData(wavedata); return *this; }
        PositionalController &Play() { BasicController::Play(); return *this; }
        PositionalController &Loop() { BasicController::Loop(); return *this; }
        PositionalController &Pause() { BasicController::Pause(); return *this; }
        PositionalController &Reset() { BasicController::Reset(); return *this; }
        PositionalController &Seek(float target) { BasicController::Seek(target); return *this; }
        PositionalController &SeekTo(float target) { BasicController::SeekTo(target); return *this; }
        PositionalController &SetVolume(float volume) { BasicController::SetVolume(volume); return *this; }

        /// Changes the location of the sound source immediately and stops active movement.
        /// @warning Jumping instantly while audio is playing can cause a brief backward or sped-up
        /// audio artifact over one microstep due to the sudden change in acoustic lag. Prefer
        /// velocity/target-based Move() during playback and reserve instant jumps for setup or
        /// scene switches.
        PositionalController &Move(const Geometry::Point3D &target);

        /// Changes the location of the sound source immediately and stops active movement.
        /// @warning Jumping instantly while audio is playing can cause a brief backward or sped-up
        /// audio artifact over one microstep due to the sudden change in acoustic lag. Prefer
        /// velocity/target-based Move() during playback and reserve instant jumps for setup or
        /// scene switches.
        PositionalController &Move(const Geometry::Pointf &target);

        /// Moves the sound source to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        PositionalController &Move(const Geometry::Point3D &target, float maxspeed);

        /// Moves the sound source to the target location constrained by the maximum speed.
        PositionalController &Move(const Geometry::Pointf &target, float maxspeed);

        /// Moves the sound source to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        PositionalController &Move(const Geometry::Point3D &target, float maxspeed, float accel);

        /// Moves the sound source to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        PositionalController &Move(const Geometry::Pointf &target, float maxspeed, float accel);

        /// Changes the velocity of the sound source immediately.
        PositionalController &SetVelocity(const Geometry::Point3D &target);

        /// Changes the velocity of the sound source immediately.
        PositionalController &SetVelocity(const Geometry::Pointf &target);

        /// Returns the current location of the sound source.
        Geometry::Point3D GetLocation() const;

        /// Returns the current velocity of the sound source.
        Geometry::Point3D GetVelocity() const;

        /// Returns the target location of the sound source.
        Geometry::Point3D GetTargetLocation() const;

        /// Returns the target velocity of the sound source.
        Geometry::Point3D GetTargetVelocity() const;

        /// Returns the acceleration of the sound source in units per second squared.
        float GetAcceleration() const;

        /// Returns whether the sound source is moving toward a target location.
        bool HasTargetLocation() const;

        /// Returns whether the sound source is currently moving.
        bool IsMoving() const;

    private:
        Data &getposdata();
        const Data &getposdata() const;
    };

    /// Plays a positional sound source once at the given 3D location without returning a handle.
    /// The underlying slot is automatically reclaimed once playback finishes.
    void PlayOnce(const Source &wavedata, const Geometry::Point3D &location, float volume = 1.f);

    /// Plays a positional sound source once at the given 2D location without returning a handle.
    inline void PlayOnce(const Source &wavedata, const Geometry::Pointf &location, float volume = 1.f) {
        PlayOnce(wavedata, Geometry::Point3D{location, 0}, volume);
    }

namespace internal {

    struct ControllerRegistry {
        ControllerPool<BasicController::Data>      basic;
        ControllerPool<PositionalController::Data> positional;

        ~ControllerRegistry();
    };

    ControllerRegistry &Pools();

}

}
