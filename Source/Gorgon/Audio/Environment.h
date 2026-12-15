#pragma once

#include "../Geometry/Point3D.h"
#include "Gorgon/Audio.h"
#include "Listener.h"


namespace Gorgon :: Audio {
namespace internal {
    class Loop;
}
    
    class Environment;
    class PositionalController;
    
    /**
     * The environment which the audio system works on. Default unit is meters. Current design of enviroment would change.
     * The final design should have replacable environment tied to playback buffers.
     */
    class Environment {
        friend void AudioLoop();
        friend class Listener;
        friend class PositionalController;
        friend class internal::Loop;
    public:
        Environment() : listener(*this) {
            update();
        }

        /// Sets the number of world units per meter.
        void SetUnitsPerMeter(float value) {
            std::lock_guard guard(internal::audiosync);

            unitspermeter = value;
        }

        /// Returns the number of world units per meter.
        float GetUnitsPerMeter() const {
            std::lock_guard guard(internal::audiosync);

            return unitspermeter;
        }

        /// Sets the speed of sound in world units per second.
        void SetSpeedOfSound(float value) {
            std::lock_guard guard(internal::audiosync);

            speedofsound = value;
        }

        /// Returns the speed of sound in world units per second.
        float GetSpeedOfSound() const {
            std::lock_guard guard(internal::audiosync);

            return speedofsound;
        }

        /// Sets the reference recording distance in world units.
        void SetRecordingDistance(float value) {
            std::lock_guard guard(internal::audiosync);

            recordingdistance = value;
        }

        /// Returns the reference recording distance in world units.
        float GetRecordingDistance() const {
            std::lock_guard guard(internal::audiosync);

            return recordingdistance;
        }
        
        /// Changes the attenuation factor, higher values will attenuate sound more, causing a faster fall off.
        void SetAttenuationFactor(float value) {
            SetAttuniationFactor(value);
        }

        /// Returns the attenuation factor.
        float GetAttenuationFactor() const {
            return GetAttuniationFactor();
        }

        /// Changes the attunation factor, higher values will attunate sound more, causing a faster fall off.
        void SetAttuniationFactor(float value) {
            std::lock_guard guard(internal::audiosync);

            attuniationfactor=value;
        }

        /// Returns the attenuation factor.
        float GetAttuniationFactor() const {
            std::lock_guard guard(internal::audiosync);

            return attuniationfactor;
        }

        /// Sets the maximum audible distance in world units.
        void SetMaxDistance(float value) {
            std::lock_guard guard(internal::audiosync);

            maxdistance = value;
        }

        /// Returns the maximum audible distance in world units.
        float GetMaxDistance() const {
            std::lock_guard guard(internal::audiosync);

            return maxdistance;
        }
        
        /// Changes the radius of the head of listener.
        void SetHeadRadius(float value) {
            std::lock_guard guard(internal::audiosync);

            headradius = value;
        }

        /// Returns the radius of the head of listener.
        float GetHeadRadius() const {
            std::lock_guard guard(internal::audiosync);

            return headradius;
        }

        /// Sets the HRTF perimeter distance used for cross-ear travel.
        void SetHRTFDistance(float value) {
            std::lock_guard guard(internal::audiosync);

            hrtfdistance = value;
        }

        /// Returns the HRTF perimeter distance used for cross-ear travel.
        float GetHRTFDistance() const {
            std::lock_guard guard(internal::audiosync);

            return hrtfdistance;
        }
        
        /// Changes the percent of sound not blocked by the head. This calculation might change in time.
        void SetNonBlocked(float value) {
            std::lock_guard guard(internal::audiosync);
            
            nonblocked = value;
        }

        /// Returns the percent of sound not blocked by the head.
        float GetNonBlocked() const {
            std::lock_guard guard(internal::audiosync);

            return nonblocked;
        }
        
        /// Changes the difference of hearing direction cause by the auricles.
        void SetAuricleAngle(float value) {
            std::lock_guard guard(internal::audiosync);
            
            auricleangle = value;
            
            update();
        }

        /// Returns the difference of hearing direction caused by the auricles in radians.
        float GetAuricleAngle() const {
            std::lock_guard guard(internal::audiosync);

            return auricleangle;
        }
        
        /// Sets the real world location of the speakers.
        void SetSpeakerLocation(int index, Geometry::Point3D value) {
            std::lock_guard guard(internal::audiosync);

            if(index<0 || index>=4)
                throw std::runtime_error("There are 4 speakers that can be configured");
            
            speaker_locations[index] = value;
            
            update();
        }

        /// Returns the real world location of the specified speaker.
        Geometry::Point3D GetSpeakerLocation(int index) const {
            std::lock_guard guard(internal::audiosync);

            if(index<0 || index>=4)
                throw std::runtime_error("There are 4 speakers that can be configured");

            return speaker_locations[index];
        }

        /// Sets the simulation microstep duration in seconds (default 0.002s = 2ms).
        void SetMicrostepDuration(double seconds) {
            std::lock_guard guard(internal::audiosync);

            microstepduration = seconds;
        }

        /// Returns the simulation microstep duration in seconds.
        double GetMicrostepDuration() const {
            std::lock_guard guard(internal::audiosync);

            return microstepduration;
        }
        
        /// Returns the current listener object
        Listener &GetListener() {
            return listener;
        }
        
        /// Currently active environment.
        static Environment Current;
        
    private:
        void update();
        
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
            {-.1f,  .1f, 0.f},
            { .1f,  .1f, 0.f},
            {-.1f, -.3f, 0.f},
            { .1f, -.3f, 0.f},
        };
        
        Geometry::Point3D speaker_vectors[4]; // ²
        float             speaker_boost[4];   // ²
        
        // ² calculated
        
        /// Currently active listener.
        Listener listener;
    };
    
}
