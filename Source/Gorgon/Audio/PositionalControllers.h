#pragma once

#include "Controllers.h"

#include "../Geometry/Point3D.h"
#include "../Geometry/Transform3D.h"

#include <type_traits>

namespace Gorgon :: Audio {

    /**
    * Positional controller allows sounds to be played at a specific location. This helps user to identify to location 
    * of the sound source. However, in games, it would be a better idea to consider advanced positional controller as 
    * it enables sound lag due to distance and doppler shift. These would add to the realism of the sound. If there is 
    * mono channel in the audio data, this controller will exclusively use mono data and optionally low frequency data.
    * If mono channel does not exists, this controller will mix all channels except low frequency and playback the mixed 
    * data. If there is no low frequency speaker in the config, low frequency data will be mixed into the output data.
    */
    class PositionalController : public BasicController {
        friend class internal::Loop;
    public:
        struct Data : BasicController::Data {
            Geometry::Point3D location = {0, 0, 0};

            // Listener-relative location cached by the audio loop in Phase 1.
            Geometry::Point3D current_relative_location  = {0, 0, 0};
            Geometry::Point3D previous_relative_location = {0, 0, 0};
            bool              cached                     = false;

            void cache(const Geometry::Point3D &listenerlocation,
                       const Geometry::Transform3D &listenertransform) {
                auto v = location - listenerlocation;
                // Rotation part of the transform is orthonormal, so its inverse is its transpose.
                Geometry::Point3D new_loc(
                    v.X * listenertransform.Get(0, 0) + v.Y * listenertransform.Get(1, 0) + v.Z * listenertransform.Get(2, 0),
                    v.X * listenertransform.Get(0, 1) + v.Y * listenertransform.Get(1, 1) + v.Z * listenertransform.Get(2, 1),
                    v.X * listenertransform.Get(0, 2) + v.Y * listenertransform.Get(1, 2) + v.Z * listenertransform.Get(2, 2)
                );

                if(!cached) {
                    previous_relative_location = new_loc;
                    cached = true;
                }
                else {
                    previous_relative_location = current_relative_location;
                }

                current_relative_location = new_loc;
            }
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

        /// Changes the location of the sound source.
        void Move(const Geometry::Point3D &target);

        /// Changes the location of the sound source.
        void Move(const Geometry::Pointf &target);

        /// Returns the current location of the sound source.
        Geometry::Point3D GetLocation() const;

    protected:
        PositionalController(ControllerType type, uint32_t index) : BasicController(type, index) {}

        Data &getposdata();
        const Data &getposdata() const;
    };

    
    class AdvancedPositionalController : public PositionalController {
        friend class internal::Loop;
    public:
        struct Data : PositionalController::Data {
            Geometry::Point3D target_location     = {0, 0, 0};
            Geometry::Point3D current_velocity    = {0, 0, 0};
            Geometry::Point3D target_velocity     = {0, 0, 0};
            float             acceleration        = 0; // 0 means instant speed change. Otherwise this is the change in speed per second.
            bool              has_target_location = false;

            // Listener-relative values cached by the audio loop. Previous is from the loop before the
            // current one. Only the audio loop accesses these.
            Geometry::Point3D current_relative_velocity  = {0, 0, 0};
            Geometry::Point3D previous_relative_velocity = {0, 0, 0};

            /// Moves the current cached values to previous and caches the location and velocity of this
            /// source relative to the listener. Velocity is relative to the listener's velocity. Both
            /// are rotated into listener space (rotation only, so velocity is not translated) using the
            /// listener's transform, which maps from listener space to world space. Should be called by
            /// the audio loop once per loop while holding propertylock.
            void cache(const Geometry::Point3D &listenerlocation, const Geometry::Point3D &listenervelocity,
                       const Geometry::Transform3D &listenertransform) {
                auto tolistener = [&](const Geometry::Point3D &v) {
                    return Geometry::Point3D(
                        v.X * listenertransform.Get(0, 0) + v.Y * listenertransform.Get(1, 0) + v.Z * listenertransform.Get(2, 0),
                        v.X * listenertransform.Get(0, 1) + v.Y * listenertransform.Get(1, 1) + v.Z * listenertransform.Get(2, 1),
                        v.X * listenertransform.Get(0, 2) + v.Y * listenertransform.Get(1, 2) + v.Z * listenertransform.Get(2, 2)
                    );
                };

                auto new_loc = tolistener(location - listenerlocation);
                auto new_vel = tolistener(current_velocity - listenervelocity);

                if(!cached) {
                    previous_relative_location = new_loc;
                    previous_relative_velocity = new_vel;
                    cached = true;
                }
                else {
                    previous_relative_location = current_relative_location;
                    previous_relative_velocity = current_relative_velocity;
                }

                current_relative_location = new_loc;
                current_relative_velocity = new_vel;
            }

            /// Advances the sound source by the given time in seconds.
            void progress(double seconds) {
                auto velocity_delta = target_velocity - current_velocity;
                auto delta_length   = velocity_delta.Distance();
                auto max_change     = acceleration * float(seconds);
                if(acceleration <= 0 || delta_length <= max_change)
                    current_velocity = target_velocity;
                else
                    current_velocity += velocity_delta * (max_change / delta_length);

                auto remaining = target_location - location;
                auto step      = current_velocity * float(seconds);
                if(has_target_location && step.Distance() > 0 && remaining * step >= step * step) {
                    location            = target_location;
                    current_velocity    = {};
                    target_velocity     = {};
                    has_target_location = false;
                }
                else {
                    location += step;
                }
            }
        };

        /// Default constructor
        AdvancedPositionalController();

        /// Filling constructor
        AdvancedPositionalController(const Source &wavedata);

        AdvancedPositionalController(const AdvancedPositionalController &) = delete;
        AdvancedPositionalController &operator=(const AdvancedPositionalController &) = delete;

        AdvancedPositionalController(AdvancedPositionalController &&) noexcept = default;
        AdvancedPositionalController &operator=(AdvancedPositionalController &&) noexcept = default;

        ~AdvancedPositionalController() override = default;

        /// Changes the velocity of the sound source immediately.
        void SetVelocity(const Geometry::Point3D &target);

        /// Changes the velocity of the sound source immediately.
        void SetVelocity(const Geometry::Pointf &target);

        /// Returns the current velocity of the sound source.
        Geometry::Point3D GetVelocity() const;

        using PositionalController::Move;

        /// Moves the sound source to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        void Move(const Geometry::Point3D &target, float maxspeed);

        /// Moves the sound source to the target location constrained by the maximum speed.
        void Move(const Geometry::Pointf &target, float maxspeed);

        /// Moves the sound source to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        void Move(const Geometry::Point3D &target, float maxspeed, float accel);

        /// Moves the sound source to the target location constrained by the maximum speed.
        /// The sound source will accelerate to the target speed based on the acceleration value.
        /// Updates the acceleration value to the new value.
        void Move(const Geometry::Pointf &target, float maxspeed, float accel);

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
        Data &getadvdata();
        const Data &getadvdata() const;
    };

    /// Plays a positional sound source once at the given 3D location without returning a handle.
    /// The underlying slot is automatically reclaimed once playback finishes.
    void PlayOnce(const Source &wavedata, const Geometry::Point3D &location, float volume = 1.f, bool advanced = true);

    /// Overload accepting `advanced` before `volume` (prevents `bool` from implicitly converting to `float`).
    template<class Bool_, typename std::enable_if_t<std::is_same_v<Bool_, bool>, int> = 0>
    inline void PlayOnce(const Source &wavedata, const Geometry::Point3D &location, Bool_ advanced, float volume = 1.f) {
        PlayOnce(wavedata, location, volume, advanced);
    }

    /// Plays a positional sound source once at the given 2D location without returning a handle.
    inline void PlayOnce(const Source &wavedata, const Geometry::Pointf &location, float volume = 1.f, bool advanced = true) {
        PlayOnce(wavedata, Geometry::Point3D{location, 0}, volume, advanced);
    }

    /// Overload accepting `advanced` before `volume` (prevents `bool` from implicitly converting to `float`).
    template<class Bool_, typename std::enable_if_t<std::is_same_v<Bool_, bool>, int> = 0>
    inline void PlayOnce(const Source &wavedata, const Geometry::Pointf &location, Bool_ advanced, float volume = 1.f) {
        PlayOnce(wavedata, Geometry::Point3D{location, 0}, volume, advanced);
    }

namespace internal {

    struct ControllerRegistry {
        ControllerPool<BasicController::Data>              basic;
        ControllerPool<PositionalController::Data>         positional;
        ControllerPool<AdvancedPositionalController::Data> advanced;

        ~ControllerRegistry();
    };

    ControllerRegistry &Pools();

}

}
