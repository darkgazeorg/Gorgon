#include "Controllers.h"
#include "Gorgon/Audio.h"

namespace Gorgon :: Audio {
    
    Controller::Controller() {
        std::lock_guard<std::mutex> guard(internal::ControllerMtx);
        
        internal::Controllers.Add(this);
    }

    Controller::~Controller() {
        RemoveMe();
    }
    
    void Controller::RemoveMe() {
        std::lock_guard<std::mutex> guard(internal::ControllerMtx);
        
        internal::Controllers.Remove(this);
    }

    void BasicController::ReleaseData() {
        std::lock_guard<std::mutex> guard(internal::ControllerMtx);
        
        wavedata = nullptr;
        datachanged();
    }
    
    void BasicController::SetData(const Source &wavedata) {
        float target;
        {
            std::lock_guard<std::mutex> guard(internal::ControllerMtx);
            target = position >= wavedata.GetLength() ? 0 : (float)position;
        }
        
        auto ret = wavedata.StartSeeking(long(target * wavedata.GetSampleRate()));
        
        {
            std::lock_guard<std::mutex> guard(internal::ControllerMtx);
            this->wavedata = &wavedata;

            if(ret == Source::Done) {
                position = target;
            }

            datachanged();
        }
    }
    
    BasicController &BasicController::Play() {
        std::lock_guard guard(internal::propertylock);

        if(wavedata) {
            if(position >= wavedata->GetLength()) {
                Seek(0);
            }
        }
        else {
            Seek(0);
        }
        
        playing = true;
        looping = false;
        
        return *this;
    }

    BasicController &BasicController::Loop() {
        std::lock_guard guard(internal::propertylock);

        Play();
        looping = true;
        
        return *this;
    }
    
    BasicController &BasicController::Pause() {
        playing = false;
        
        return *this;
    }

    BasicController &BasicController::Reset() {
        position = 0;
        
        return *this;
    }
    
    BasicController &BasicController::Seek(float target) {
        std::lock_guard guard(internal::propertylock);
        
        if(wavedata) {
            auto ret = wavedata->StartSeeking(long(target * wavedata->GetSampleRate()));
            
            if(ret == Source::Done) {
                position = target;
            }
        }
        else
            position = target;
        
        return *this;
    }

    BasicController &BasicController::SeekTo(float target) {
        std::lock_guard guard(internal::propertylock);

        if(wavedata) {
            Seek(wavedata->GetLength() * target);
        }
        else {
            Seek(0);
        }
        
        return *this;
    }
    
    BasicController &BasicController::SetVolume(float volume) {
        std::lock_guard guard(internal::propertylock);

        this->volume = volume;
        
        return *this;
    }
        
    float BasicController::GetVolume() const {
        return volume;
    }

    float BasicController::GetDuration() const {
        if(wavedata)
            return wavedata->GetLength();
        else
            return 0;
    }

    float BasicController::GetCurrentTime() const {
        return (float)position;
    }

    float BasicController::GetCurrentFraction() const {
        if(wavedata)
            return float(position / wavedata->GetLength());
        else
            return 0;
    }

    bool BasicController::IsFinished() const {
        return !wavedata || (position >= wavedata->GetLength() && !playing);
    }

    bool BasicController::IsLooping() const {
        return looping;
    }

    bool BasicController::IsPlaying() const {
        return playing;
    }
    
    namespace internal {
        Containers::Collection<Controller> Controllers;
        std::mutex ControllerMtx;
    }
}
