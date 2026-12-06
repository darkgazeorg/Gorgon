#include "Wave.h"
#include "../Encoding/FLAC.h"
#ifdef GORGON_VORBIS_SUPPORT
#include "../Encoding/Vorbis.h"
#endif
#ifdef GORGON_AUDIO_SUPPORT
#include "../Audio.h"
#endif

namespace Gorgon :: Multimedia {
    
    Wave::Wave(Containers::Wave &data, bool own) {
        if(own)
            Assume(data);
        else
            Assign(data);
    }

    Wave::Wave(Wave &&other) {
        if(this == &other) return;

#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        data       = other.data;
        own        = other.own;
        other.data = nullptr;
        other.own  = true;

#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::RelocateSource(&other, this);
#endif
    }

    Wave::~Wave() {
        Destroy();
    }

    Wave &Wave::operator=(Wave &&other) {
        if(this == &other) return *this;

        Containers::Wave *old_data = nullptr;
        bool old_own = false;
        {
#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::AudioSyncGuard syncguard;
            Audio::internal::DetachSource(this);
#endif
            old_data   = data;
            old_own    = own;
            data       = other.data;
            own        = other.own;
            other.data = nullptr;
            other.own  = true;

#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::RelocateSource(&other, this);
#endif
        }

        if(old_own) {
            delete old_data;
        }

        return *this;
    }
    
    void Wave::Destroy() {
#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::DrainSource(this);
#endif
        Containers::Wave *old_data = nullptr;
        bool old_own = false;
        {
#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::AudioSyncGuard syncguard;
            Audio::internal::DetachSource(this);
#endif
            old_data = data;
            old_own  = own;
            data     = nullptr;
            own      = true;
        }

        if(old_own) {
            delete old_data;
        }
    }
   
    void Wave::Assign(Containers::Wave &wave) {
        if(data == &wave && !own)
            return;

        Containers::Wave *old_data = nullptr;
        bool old_own = false;
        {
#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::AudioSyncGuard syncguard;
#endif
            old_data = data;
            old_own  = own;
            data     = &wave;
            own      = false;
        }

        if(old_own) {
            delete old_data;
        }
    }
    
    void Wave::Assign(float *d, unsigned long size) {
#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        if(!data) {
            data = new Containers::Wave;
            own = true;
        }
        
        data->Assign(d, size);
    }
    
    void Wave::Assign(float *d, unsigned long size, std::vector<Audio::Channel> channels) {
#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        if(!data) {
            data = new Containers::Wave;
            own = true;
        }
        
        data->Assign(d, size, std::move(channels));
    }
    
   
    void Wave::Assume(Containers::Wave &wave) {
        if(data == &wave && own)
            return;

        Containers::Wave *old_data = nullptr;
        bool old_own = false;
        {
#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::AudioSyncGuard syncguard;
#endif
            old_data = data;
            old_own  = own;
            data     = &wave;
            own      = true;
        }

        if(old_own) {
            delete old_data;
        }
    }
    
    void Wave::Assume(float *d, unsigned long size) {
#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        if(!data) {
            data = new Containers::Wave;
            own = true;
        }
        
        data->Assume(d, size);
    }
    
    void Wave::Assume(float *d, unsigned long size, std::vector<Audio::Channel> channels) {
#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        if(!data) {
            data = new Containers::Wave;
            own = true;
        }
        
        data->Assume(d, size, std::move(channels));
    }
    

    Containers::Wave &Wave::ReleaseData() {
#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
        Audio::internal::DetachSource(this);
#endif
        ASSERT(data, "Data is not set");

        own = false;
        auto
        d = data;
        data = nullptr;

        return *d;
    }

    void Wave::SetSampleRate(unsigned rate) {
        ASSERT(data, "Data is not set");

#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        data->SetSampleRate(rate);
    }


    Wave Wave::Duplicate()const {
        Multimedia::Wave n;
        
        if(data) {
            n.Assume(data->Duplicate());
        }
        
        return n;
    }
    
    bool Wave::Import(const std::string &filename) {
        auto dotpos = filename.find_last_of('.');

        if(dotpos != std::string::npos) {
            auto ext = filename.substr(dotpos+1);

            if(String::ToLower(ext) == "wav") {
                return ImportWav(filename);
            }
#ifdef GORGON_FLAC_SUPPORT
            else if(String::ToLower(ext) == "flac") {
                return ImportFLAC(filename);
            }
#endif
#ifdef GORGON_VORBIS_SUPPORT
            else if(String::ToLower(ext) == "ogg") {
                return ImportVorbis(filename);
            }
#endif
        }

        std::ifstream file(filename, std::ios::binary);

        if(file.is_open())
            return Import(file);
        else
            return false;
    }
    
    bool Wave::Import(std::istream &file) {
        static const uint32_t wavsig  = 0x46464952;
        static const uint32_t flacsig = 0x43614c66;
        static const uint32_t oggsig  = 0x5367674F;

        uint32_t sig = IO::ReadUInt32(file);
        if(!file) return false;
        file.seekg(-4, std::ios::cur);

        if(sig == wavsig) {
            return ImportWav(file);
        }
#ifdef GORGON_FLAC_SUPPORT
        else if(sig == flacsig) {
            return ImportFLAC(file);
        }
#endif
#ifdef GORGON_VORBIS_SUPPORT
        else if(sig == oggsig) {
            return ImportVorbis(file);
        }
#endif

        throw std::runtime_error("Unsupported file format");
    }
    
    bool Wave::ImportWav(const std::string &filename) {
        std::ifstream file(filename, std::ios::binary);
        
        if(!file.is_open())
            return false;
        
        return ImportWav(file);
    }
    
    bool Wave::ImportWav(std::istream &stream) {
        Containers::Wave tmp;
        if(!tmp.ImportWav(stream))
            return false;

#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        if(!data) {
            data = new Containers::Wave(std::move(tmp));
            own  = true;
        }
        else {
            *data = std::move(tmp);
        }

        return true;
    }
    
    bool Wave::Export(const std::string &filename) {
        auto dotpos = filename.find_last_of('.');

        if(dotpos != std::string::npos) {
            auto ext = filename.substr(dotpos+1);

            if(String::ToLower(ext) == "wav") {
                return ImportWav(filename);
            }
#ifdef GORGON_FLAC_SUPPORT
            else if(String::ToLower(ext) == "flac") {
                return ImportFLAC(filename);
            }
#endif
        }
        
        return false;
    }
    
    bool Wave::ExportWav(const std::string &filename) {
        ASSERT(data, "Data is not set");
        
        return data->ExportWav(filename);
    }
    
#ifdef GORGON_FLAC_SUPPORT
    bool Wave::ImportFLAC(const std::string &filename) {
        std::ifstream file(filename, std::ios::binary);
        
        if(!file.is_open())
            return false;
        
        return ImportFLAC(file);
    }
    
    bool Wave::ImportFLAC(std::istream &file) {
        Containers::Wave tmp;
        Encoding::Flac.Decode(file, tmp);

#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        if(!data) {
            data = new Containers::Wave(std::move(tmp));
            own  = true;
        }
        else {
            *data = std::move(tmp);
        }

        return true;
    }
    
    bool Wave::ExportFLAC(const std::string &filename, int bps) {
        ASSERT(data, "Data is not set");
        
        std::ofstream file(filename, std::ios::binary);
        
        if(!file.is_open())
            return false;
        
        Encoding::Flac.Encode(*data, file, bps);
        
        return true;
    }
#endif

#ifdef GORGON_VORBIS_SUPPORT
    bool Wave::ImportVorbis(const std::string &filename) {
        std::ifstream file(filename, std::ios::binary);
        
        if(!file.is_open())
            return false;
        
        return ImportVorbis(file);
    }
    
    bool Wave::ImportVorbis(std::istream &file) {
        Containers::Wave tmp;
        Encoding::VorbisStream streamer;
        auto info = streamer.DecodeStart(file);
        tmp.Resize(info.Samples, info.Channels);
        tmp.SetSampleRate(info.SampleRate);
        streamer.DecodeSome(tmp, 0);

#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        if(!data) {
            data = new Containers::Wave(std::move(tmp));
            own  = true;
        }
        else {
            *data = std::move(tmp);
        }

        return true;
    }
#endif
        

}
