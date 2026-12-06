#include "AudioStream.h"

#include "../Audio.h"

#ifdef GORGON_FLAC_SUPPORT
#include "../Encoding/FLAC.h"
#endif

#ifdef GORGON_VORBIS_SUPPORT
#include "../Encoding/Vorbis.h"
#endif

#include "Gorgon/IO/MemoryStream.h"
#include "Gorgon/IO/StreamSlice.h"
#include "Gorgon/Resource/Blob.h"
#include "Gorgon/Resource/Sound.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

namespace Gorgon { 
    
namespace Multimedia {
    
namespace internal {
    
    class WavStreamStreamer : public AudioStreamer {
    public:
        /// Creates a wave stream streamer. Stream location should be at the start of the data.
        WavStreamStreamer(std::istream &stream, bool ownstream) :
            stream(stream), ownstream(ownstream)
        { }
        
        ~WavStreamStreamer() {
            if(ownstream)
                delete &stream;
        }
        
        unsigned long Init(Containers::Wave &target) override {
            unsigned long size = 0;
            
            target.ImportWav(stream, false, size, samplesize, blocksize);
            startoffset = stream.tellg();
            channels = target.GetChannelCount();
            
            return size;
        }
        
        virtual unsigned long LoadData(unsigned long samplestart, Containers::Wave &target) override {
            stream.clear();
            stream.seekg(startoffset + samplestart * blocksize, std::ios::beg);
            
            for(auto sample : target) {
                for(int c=0; c<channels; c++) {
                    if(stream.eof()) {
                        sample[c] = 0;
                    }
                    else {
                        if(samplesize == 8) {
                            sample[c] = (IO::ReadUInt8(stream) / 255.f) * 2.f - 1.f;
                        }
                        else {
                            sample[c] = IO::ReadInt16(stream) / 32767.f;
                        }
                    }
                }
            }
            
            return target.GetSize();
        }
        
    private:
        std::istream &stream;
        bool ownstream;
        std::size_t startoffset;
        int samplesize, blocksize;
        int channels;
    };
    
    template<class D_>
    class DecoderStreamer : public AudioStreamer {
    public:
        /// Creates a wave stream streamer. Stream location should be at the start of the data.
        DecoderStreamer(std::istream &stream, bool ownstream) :
            stream(stream), ownstream(ownstream)
        { }
        
        ~DecoderStreamer() {
            if(ownstream)
                delete &stream;
        }
        
        unsigned long Init(Containers::Wave &target) override {
            auto info = decoder.DecodeStart(stream);
            target.SetSampleRate(info.SampleRate);
            target.SetChannels(info.Channels);
            
            return info.Samples;
        }
        
        virtual unsigned long LoadData(unsigned long samplestart, Containers::Wave &target) override {
            return decoder.DecodeSome(target, samplestart);
        }
        
    private:
        std::istream &stream;
        bool ownstream;
        D_ decoder;
    };
    
#ifdef GORGON_FLAC_SUPPORT
    using FLACStreamStreamer = DecoderStreamer<Encoding::FLACStream>;
#endif
#ifdef GORGON_VORBIS_SUPPORT
    using VorbisStreamStreamer = DecoderStreamer<Encoding::VorbisStream>;
#endif
}

    bool AudioStream::Stream(const std::string &filename) {
        auto dotpos = filename.find_last_of('.');

        if(dotpos != std::string::npos) {
            auto ext = filename.substr(dotpos+1);

            if(String::ToLower(ext) == "wav") {
                return StreamWav(filename);
            }
#ifdef GORGON_FLAC_SUPPORT
            else if(String::ToLower(ext) == "flac") {
                return StreamFLAC(filename);
            }
#endif
#ifdef GORGON_VORBIS_SUPPORT
            else if(String::ToLower(ext) == "ogg") {
                return StreamVorbis(filename);
            }
#endif
        }
        
        auto &file = *new std::ifstream(filename, std::ios::binary);
        
        if(file.is_open())
            return Stream(file, true);
        else {
            delete &file;
            
            return false;
        }
    }
    
    bool AudioStream::Stream(std::istream &file, bool ownstream) {
        static const uint32_t wavsig  = 0x46464952;
        static const uint32_t flacsig = 0x43614c66;
        static const uint32_t oggsig  = 0x5367674F;

        uint32_t sig = IO::ReadUInt32(file);
        file.seekg(0, std::ios::beg);

        if(sig == wavsig) {
            return StreamWav(file, ownstream);
        }
#ifdef GORGON_FLAC_SUPPORT
        else if(sig == flacsig) {
            return StreamFLAC(file, ownstream);
        }
#endif
#ifdef GORGON_VORBIS_SUPPORT
        else if(sig == oggsig) {
            return StreamVorbis(file, ownstream);
        }
#endif

        throw std::runtime_error("Unsupported file format");
    }

    bool AudioStream::Stream(Resource::Sound &source) {
      return Stream(*new IO::StreamSlice(source.GetDataStream()), true);
    }

    bool AudioStream::Stream(Resource::Blob &source) {
        if(source.GetCompression() == Resource::GID::None) {
            return Stream(*new IO::StreamSlice(source.GetDataStream()), true);
        }

        if(!source.Load())
            return false;

        auto &data = source.GetData();
        return Stream(*new IO::MemoryInputStream(
            reinterpret_cast<const char *>(data.data()),
            reinterpret_cast<const char *>(data.data() + data.size())
        ), true);
    }

    bool AudioStream::StreamWav(const std::string &filename) {
      auto &file = *new std::ifstream(filename, std::ios::binary);

      if (file.is_open())
        return StreamWav(file, true);
      else {
        delete &file;
        return false;
      }
    }

    bool AudioStream::initstream(internal::AudioStreamer *new_streamer) {
        std::unique_ptr<internal::AudioStreamer> prepared_streamer(new_streamer);
        std::array<bufferdata, 3> prepared_buffers;
        unsigned long prepared_totalsize = 0;
        bool ok = false;

        if(prepared_streamer) {
            prepared_totalsize = prepared_streamer->Init(prepared_buffers[0].buffer);

            for(std::size_t i = 1; i < prepared_buffers.size(); i++)
                prepared_buffers[i].buffer = prepared_buffers[0].buffer.Duplicate();

            if(prepared_totalsize > 0) {
                for(std::size_t i = 0; i < prepared_buffers.size(); i++)
                    prepared_buffers[i].buffer.Resize(buffersize);
                ok = true;
            }
        }

        std::unique_ptr<internal::AudioStreamer> old_streamer;
        std::array<bufferdata, 3> old_buffers;
        {
            std::lock_guard<std::mutex> g(guard);
#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::AudioSyncGuard syncguard;
            Audio::internal::DetachSource(this);
#endif

            old_streamer.reset(streamer);
            streamer = prepared_streamer.release();

            old_buffers = std::move(buffers);
            buffers     = std::move(prepared_buffers);

            totalsize     = prepared_totalsize;
            currentbuffer = 0;
            lastsample.store(0, std::memory_order_relaxed);
            seektarget.store(0, std::memory_order_relaxed);
            isseeking.store(false, std::memory_order_relaxed);
            seekcomplete.store(false, std::memory_order_relaxed);
        }

        return ok;
    }

    bool AudioStream::StreamWav(std::istream &file, bool ownstream) {
        internal::AudioStreamer *next = nullptr;
        try {
            next = new internal::WavStreamStreamer(file, ownstream);
        }
        catch(...) {
            if(ownstream)
                delete &file;
            throw;
        }

        return initstream(next);
    }
    
#ifdef GORGON_FLAC_SUPPORT
    bool AudioStream::StreamFLAC(const std::string &filename) {
        auto &file = *new std::ifstream(filename, std::ios::binary);
        
        if(file.is_open())
            return StreamFLAC(file, true);
        else {
            delete &file;
            return false;
        }
    }
    
    bool AudioStream::StreamFLAC(std::istream &file, bool ownstream) {
        internal::AudioStreamer *next = nullptr;
        try {
            next = new internal::FLACStreamStreamer(file, ownstream);
        }
        catch(...) {
            if(ownstream)
                delete &file;
            throw;
        }

        return initstream(next);
    }
#endif

    
#ifdef GORGON_VORBIS_SUPPORT
    bool AudioStream::StreamVorbis(const std::string &filename) {
        auto &file = *new std::ifstream(filename, std::ios::binary);
        
        if(file.is_open())
            return StreamVorbis(file, true);
        else {
            delete &file;
            return false;
        }
    }
    
    bool AudioStream::StreamVorbis(std::istream &file, bool ownstream) {
        internal::AudioStreamer *next = nullptr;
        try {
            next = new internal::VorbisStreamStreamer(file, ownstream);
        }
        catch(...) {
            if(ownstream)
                delete &file;
            throw;
        }

        return initstream(next);
    }
#endif

    void AudioStream::FillBuffer() {
        std::lock_guard<std::mutex> g(guard);
        if(!streamer)
            return;
        
        auto lastsample = this->lastsample.load(std::memory_order_relaxed);//local copy
        bool seeking = isseeking.load(std::memory_order_acquire);
        unsigned long target = seektarget.load(std::memory_order_acquire);
        
        if(seeking && !seekcomplete.load(std::memory_order_acquire)) {
            Audio::Log << "Seek detected: " << target << " currently at " << lastsample;
            
            //find the last sample in the buffers
            for(std::size_t i=0; i<buffers.size(); i++) {
                if(target >= buffers[i].beg  && target < buffers[i].end) {
                    Audio::Log << "Seek done immediately";
                    this->lastsample.store(target, std::memory_order_relaxed);
                    seekcomplete.store(true, std::memory_order_release);
                    return;
                }
            }
            
        
            int sampleind = -1;
            
            //find the last sample in the buffers
            for(std::size_t i=0; i<buffers.size(); i++) {
                if(lastsample >= buffers[i].beg  && lastsample < buffers[i].end) {
                    sampleind = int(i);
                    break;
                }
            }
            
            int loadbuffer = 0;
            
            if(sampleind != -1) {
                loadbuffer = (sampleind + 2) % buffers.size();
            }
            
            
            auto &loading = buffers[loadbuffer];
            this->loadbuffer(loading, target);
            Audio::Log << "Stream buffer " << loadbuffer << " loaded from " << loading.beg << " to " << loading.end;
            Audio::Log << "Seek done";
            this->lastsample.store(target, std::memory_order_relaxed);
            seekcomplete.store(true, std::memory_order_release);
            
            return;
        }
        
        int sampleind = -1;
        int loadbuffer= -1;
        unsigned long startoff = lastsample;
        
        //find the last sample in the buffers
        for(std::size_t i=0; i<buffers.size(); i++) {
            if(lastsample >= buffers[i].beg  && lastsample < buffers[i].end)
                sampleind = int(i);
        }
        
        if(sampleind == -1) {
            loadbuffer = 0;
        }
        else {
            for(std::size_t i=1; i<buffers.size(); i++) {
                auto cur = int((sampleind + i)%buffers.size());
                auto prev = (cur + buffers.size() - 1) % buffers.size();
                auto p = buffers[prev].end;
                if(p == totalsize)
                    p = 0;
                
                //if the buffer does not continue where the last is left off
                if(p != buffers[cur].beg) {
                    
                    //and not used for seeking
                    if(seeking && target >= buffers[cur].beg && buffers[cur].end)
                        continue;
                    
                    startoff = p;
                    loadbuffer = cur;
                    
                    break;
                }
            }
        }
        
        if(loadbuffer == -1)
            return;
        
        auto &loading = buffers[loadbuffer];
        
        if(seeking && target >= loading.beg && target < loading.end)
            return;
        
        this->loadbuffer(loading, startoff);
        
        
        Audio::Log << "Stream buffer " << loadbuffer << " loaded from " << loading.beg << " to " << loading.end;
    }
    
    void AudioStream::loadbuffer(bufferdata &buffer, unsigned long startoff) {
        auto bufsize = buffer.buffer.GetSize();
        auto chcnt   = buffer.buffer.GetChannelCount();
        std::vector<Audio::Channel> channels;
        channels.reserve(chcnt);
        for(unsigned i = 0; i < chcnt; i++)
            channels.push_back(buffer.buffer.GetChannelType(i));

        Containers::Wave temp(bufsize, buffer.buffer.GetSampleRate(), std::move(channels));
        auto loaded = streamer->LoadData(startoff, temp);
        if(loaded == 0 && bufsize > 0 && chcnt > 0 && temp.RawData())
            temp.Clear();

#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard g;
#endif

        buffer.beg = startoff;

        if(loaded == 0) {
            buffer.end = std::min(totalsize, startoff + bufsize);
        }
        else {
            buffer.end = std::min(totalsize, startoff + loaded);
        }

        unsigned long copy_samples = loaded == 0 ? bufsize : std::min(loaded, bufsize);
        if(copy_samples > 0 && chcnt > 0 && buffer.buffer.RawData() && temp.RawData()) {
            std::memcpy(buffer.buffer.RawData(), temp.RawData(), copy_samples * chcnt * sizeof(float));
        }
    }

    AudioStream::SeekResult AudioStream::StartSeeking(long unsigned int target) const {
        std::lock_guard<std::mutex> g(guard);
#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::AudioSyncGuard syncguard;
#endif
        
        Audio::Log << "Seek to " << target;
        
        seektarget.store(target, std::memory_order_release);
        seekcomplete.store(false, std::memory_order_release);
        isseeking.store(true, std::memory_order_release);

        return Pending;
    }

    AudioStream::~AudioStream() {
        unregisterstream();
#ifdef GORGON_AUDIO_SUPPORT
        Audio::internal::DrainSource(this);
#endif

        internal::AudioStreamer *old_streamer = nullptr;
        {
            std::lock_guard<std::mutex> g(guard);
#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::AudioSyncGuard syncguard;
            Audio::internal::DetachSource(this);
#endif
            old_streamer  = streamer;
            streamer      = nullptr;
            totalsize     = 0;
            currentbuffer = 0;
            lastsample.store(0, std::memory_order_relaxed);
            seektarget.store(0, std::memory_order_relaxed);
            isseeking.store(false, std::memory_order_relaxed);
            seekcomplete.store(false, std::memory_order_relaxed);

            for(auto &b : buffers) {
                b.beg = 0;
                b.end = 0;
                b.buffer.Destroy();
            }
        }

        delete old_streamer;
    }

    AudioStream::AudioStream(Multimedia::AudioStream &&other) : Multimedia::Stream(false)
    {
        if(this != &other) {
            std::scoped_lock lock(guard, other.guard);
#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::AudioSyncGuard syncguard;
#endif

            streamer = other.streamer;
            other.streamer = nullptr;
            buffers  = std::move(other.buffers);

            for(auto &b : other.buffers) {
                b.beg = 0;
                b.end = 0;
                b.buffer.Destroy();
            }

            lastsample.store(other.lastsample.load(std::memory_order_relaxed), std::memory_order_relaxed);
            other.lastsample.store(0, std::memory_order_relaxed);

            seektarget.store(other.seektarget.load(std::memory_order_relaxed), std::memory_order_relaxed);
            other.seektarget.store(0, std::memory_order_relaxed);

            totalsize = other.totalsize;
            other.totalsize = 0;

            isseeking.store(other.isseeking.load(std::memory_order_relaxed), std::memory_order_relaxed);
            other.isseeking.store(false, std::memory_order_relaxed);

            seekcomplete.store(other.seekcomplete.load(std::memory_order_relaxed), std::memory_order_relaxed);
            other.seekcomplete.store(false, std::memory_order_relaxed);

            currentbuffer = other.currentbuffer;
            other.currentbuffer = 0;

            buffersize = other.buffersize;

#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::RelocateSource(&other, this);
#endif
        }

        registerstream();
    }

    AudioStream &AudioStream::operator=(AudioStream &&other) {
        if(this == &other)  return *this;

        internal::AudioStreamer *old_streamer = nullptr;
        {
            std::scoped_lock lock(guard, other.guard);
#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::AudioSyncGuard syncguard;
            Audio::internal::DetachSource(this);
#endif

            old_streamer = streamer;
            streamer = other.streamer;
            other.streamer = nullptr;
            buffers  = std::move(other.buffers);

            for(auto &b : other.buffers) {
                b.beg = 0;
                b.end = 0;
                b.buffer.Destroy();
            }

            lastsample.store(other.lastsample.load(std::memory_order_relaxed), std::memory_order_relaxed);
            other.lastsample.store(0, std::memory_order_relaxed);

            seektarget.store(other.seektarget.load(std::memory_order_relaxed), std::memory_order_relaxed);
            other.seektarget.store(0, std::memory_order_relaxed);

            totalsize = other.totalsize;
            other.totalsize = 0;

            isseeking.store(other.isseeking.load(std::memory_order_relaxed), std::memory_order_relaxed);
            other.isseeking.store(false, std::memory_order_relaxed);

            seekcomplete.store(other.seekcomplete.load(std::memory_order_relaxed), std::memory_order_relaxed);
            other.seekcomplete.store(false, std::memory_order_relaxed);

            currentbuffer = other.currentbuffer;
            other.currentbuffer = 0;

            buffersize = other.buffersize;

#ifdef GORGON_AUDIO_SUPPORT
            Audio::internal::RelocateSource(&other, this);
#endif
        }

        delete old_streamer;
        return *this;
    }

} }
