#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <limits>
#include <mutex>
#include "Environment.h"

#include "../Audio.h"

#include "Controllers.h"
#include "PositionalControllers.h"
#include "../Multimedia/Wave.h"
#include "../Multimedia/AudioStream.h"
    
#ifdef GORGON_AUDIO_PULSE
#	include "PulseAudio.inc.h"
#endif
#ifdef GORGON_AUDIO_WASAPI
#	include "WASAPI.inc.h"
#endif

namespace Gorgon { 
    extern bool exiting;

namespace Audio {
    
    Utils::Logger Log("Audio");
    unsigned Delay = 1;
    
    std::vector<Device> Device::devices;
    Device Current;
    
    Device Device::def;
    
    namespace internal {
        std::thread audiothread;
        
        float BufferDuration = 0.030f; //in seconds
        int   BufferSize     = 0; //if left 0, filled by audio loop
        
        float mastervolume = 1;
        std::vector<float> volume = {1.f, 1.f};

        std::recursive_mutex propertylock;
        std::recursive_mutex audiosync;

        // Destroyed before audiosync and propertylock during static teardown so global
        // Controller handles destroyed afterwards do not access destroyed mutexes or pools.
        struct AudioLifetimeGuard {
            ~AudioLifetimeGuard() {
                pools_alive.store(false, std::memory_order_release);
            }
        } lifetime_guard;

        void exitfn() {
            exiting = true;
            audiothread.join();
        }
    }
    
    void SetVolume(float volume) {
        std::lock_guard guard(internal::propertylock);

        internal::mastervolume = volume;
    }

    void SetVolume(Channel channel, float volume) {
        std::lock_guard guard(internal::propertylock);

        for(int i=0;i<Current.GetChannelCount(); i++) {
            if(Current.GetChannel(i) == channel) {
                internal::volume[i] = volume;
                return;
            }
        }
        
        if(channel == Channel::Mono) {
            for(int i=0;i<Current.GetChannelCount(); i++) {
                internal::volume[i] = volume;
            }
        }
    }
    
    float GetVolume() {
        std::lock_guard guard(internal::propertylock);
        return internal::mastervolume;
    }

    float GetVolume(Channel channel) {
        std::lock_guard guard(internal::propertylock);
        for(int i=0;i<Current.GetChannelCount(); i++) {
            if(Current.GetChannel(i) == channel)
                return internal::volume[i];
        }
        
        return 0;
    }
    
    namespace internal {
        class Loop {
        public:
            
            Loop() {
                if(internal::BufferSize == 0)
                    internal::BufferSize = int(freq * internal::BufferDuration);

                int datasize = channels * internal::BufferSize;
                
                data.resize(datasize);
                
                temp.resize(internal::BufferSize);

                channelvolume.assign(channels, 1.f);
            }
            
            bool operator()() {
                int maxsize;

                maxsize = (int)GetWritableSize(channels);
                size    = maxsize;
                size    = std::min(size, internal::BufferSize);

                if(!size)
                    return false;
                
                //zero out before starting
                std::memset(&data[0], 0, sizeof(float) * size * channels);

                double seconds = double(size) / double(freq);

                std::lock_guard syncguard(internal::audiosync);

                auto &pools = internal::Pools();
                std::size_t basic_count = 0;
                std::size_t pos_count   = 0;

                BasicController::Data      *basic_data = nullptr;
                PositionalController::Data *pos_data   = nullptr;

                // Phase 1 (brief, under propertylock): reclaim PendingDelete slots, advance listener &
                // kinematics, cache listener-space gains/lags, and snapshot frame state.
                {
                    std::lock_guard propguard(internal::propertylock);

                    frame_mastervolume = internal::mastervolume;
                    for(int c = 0; c < channels && c < (int)internal::volume.size(); c++)
                        channelvolume[c] = internal::volume[c];

                    reclaim(pools.basic);
                    reclaim(pools.positional);

                    auto &lis = Environment::Current.listener;
                    lis.progress(seconds);
                    auto lis_loc = lis.location;
                    auto lis_tfm = lis.transform;

                    bool is_headphones = Current.IsHeadphones();
                    bool is_surround   = !is_headphones && Current.FindChannel(Channel::BackLeft) != -1;

                    basic_count = pools.basic.data.size();
                    pos_count   = pools.positional.data.size();

                    basic_data = pools.basic.data.data();
                    pos_data   = pools.positional.data.data();

                    for(std::size_t i = 0; i < basic_count; i++) {
                        prepare_basic(basic_data[i]);
                    }

                    for(std::size_t i = 0; i < pos_count; i++) {
                        if(pos_data[i].state == SlotState::Active && pos_data[i].ismoving())
                            pos_data[i].progress(seconds);
                        prepare_basic(pos_data[i]);
                        if(pos_data[i].state == SlotState::Active) {
                            double start_pos = pos_data[i].frame_active ? pos_data[i].frame_position : 0.0;
                            double end_pos   = pos_data[i].frame_active ? pos_data[i].frame_position + seconds : 0.0;
                            pos_data[i].cache(lis_loc, lis_tfm, Environment::Current, is_headphones, is_surround, start_pos, end_pos);
                        }
                    }
                }

                // Phase 2 (under audiosync only): render 0 .. count-1 by index from snapshots.
                auto render_slot = [&](auto &slot) {
                    if(!slot.frame_active)
                        return;

                    auto wave   = dynamic_cast<const Multimedia::Wave*>(slot.wavedata);
                    auto stream = dynamic_cast<const Multimedia::AudioStream*>(slot.wavedata);

                    if(wave)
                        perform(slot, wave);
                    else if(stream)
                        perform(slot, stream);
                    else {
                        slot.frame_unknown_source = true;
                        Log << "Unknown source type";
                    }
                };

                for(std::size_t i = 0; i < basic_count; i++)
                    render_slot(basic_data[i]);

                for(std::size_t i = 0; i < pos_count; i++)
                    render_slot(pos_data[i]);

                // Phase 3 (brief, under propertylock): commit playback position and finished/autodestroy state.
                {
                    std::lock_guard propguard(internal::propertylock);

                    for(std::size_t i = 0; i < basic_count; i++)
                        commit_basic(basic_data[i]);

                    for(std::size_t i = 0; i < pos_count; i++)
                        commit_basic(pos_data[i]);
                }
                
                return true;
            }
            
            const std::vector<float> &GetData() const {
                return data;
            }
            
            int GetSize() const {
                return size;
            }
            
            int GetChannelCount() const {
                return channels;
            }
            
        private:
            template<class Data_>
            void reclaim(ControllerPool<Data_> &pool) {
                for(std::size_t i = 0; i < pool.data.size(); i++) {
                    if(pool.data[i].state == SlotState::PendingDelete) {
                        pool.data[i] = Data_{};
                        pool.data[i].state = SlotState::Free;
                        pool.freelist.push_back(static_cast<uint32_t>(i));
                    }
                }
            }

            void checkseek(BasicController::Data &basic) {
                auto source = basic.wavedata;
                if(source->IsSeeking() && source->IsSeekComplete()) {
                    basic.position = (double)source->SeekTarget()/source->GetSampleRate();
                    source->SeekingDone();
                }
            }

            void prepare_basic(BasicController::Data &d) {
                d.frame_active         = false;
                d.frame_finished       = false;
                d.frame_unknown_source = false;

                if(d.state != SlotState::Active || !d.playing || !d.wavedata)
                    return;

                checkseek(d);

                if(d.position == std::numeric_limits<double>::max())
                    return;

                d.frame_active   = true;
                d.frame_volume   = d.volume;
                d.frame_position = d.position;
                d.frame_looping  = d.looping;
                d.position_dirty = false;
            }

            void commit_basic(BasicController::Data &d) {
                if(!d.frame_active)
                    return;

                if(d.frame_unknown_source) {
                    d.wavedata = nullptr;
                    d.playing  = false;
                    if(d.autodestroy && d.state == SlotState::Active)
                        d.state = SlotState::PendingDelete;
                    return;
                }

                if(!d.position_dirty) {
                    d.position = d.frame_position;
                    if(d.frame_finished && !d.looping) {
                        d.playing = false;
                        if(d.autodestroy && d.state == SlotState::Active)
                            d.state = SlotState::PendingDelete;
                    }
                }
            }
            
            bool outofbounds(BasicController::Data &basic) {
                //reached to the end of the stream
                if(basic.frame_looping) {
                    basic.frame_position = basic.frame_position - basic.GetDuration();
                    
                    return true;
                }
                else {
                    basic.frame_position = basic.GetDuration();
                    basic.frame_finished = true;
                    
                    return false;
                }
            }
            
            template<class S_>
            void perform(BasicController::Data &basic, S_ *src) {
                auto wavedata = basic.wavedata;
                
                auto org = basic.frame_position;
                
                for(unsigned ch = 0; ch <wavedata->GetChannelCount(); ch++) {
                    auto channel = wavedata->GetChannelType(ch);

                    if(channel == Channel::Mono) { //* Mono is distributed to all channels
                        distributetoall(basic, src, org, ch);
                    }
                    else {
                        int ind = Current.FindChannel(wavedata->GetChannelType(ch));
                        
                        if(channel == Channel::FrontLeft) {
                            if(ind!=-1) sendto(basic, src, org, ch, ind);
                            
                            ind = Current.FindChannel(Channel::BackLeft);
                            
                            if(ind!=-1 && wavedata->FindChannel(Channel::BackLeft) == -1) sendto(basic, src, org, ch, ind);
                        }                            
                        else if(channel == Channel::FrontRight) {
                            if(ind!=-1) sendto(basic, src, org, ch, ind);
                            
                            ind = Current.FindChannel(Channel::BackRight);
                            
                            if(ind!=-1 && wavedata->FindChannel(Channel::BackRight) == -1) sendto(basic, src, org, ch, ind);
                        }
                        else if(channel == Channel::Center) {
                            if(ind!=-1) {
                                sendto(basic, src, org, ch, ind);
                            }
                            else {
                                ind = Current.FindChannel(Channel::FrontLeft);
                                
                                if(ind!=-1) sendto(basic, src, org, ch, ind);
                                
                                ind = Current.FindChannel(Channel::FrontRight);
                                
                                if(ind!=-1) sendto(basic, src, org, ch, ind);
                            }
                        }
                        else if(channel == Channel::BackLeft) {
                            if(ind!=-1) {
                                sendto(basic, src, org, ch, ind);
                            }
                            else {
                                ind = Current.FindChannel(Channel::FrontLeft);
                                
                                if(ind!=-1) sendto(basic, src, org, ch, ind);
                            }
                        }
                        else if(channel == Channel::BackRight) {
                            if(ind!=-1) {
                                sendto(basic, src, org, ch, ind);
                            }
                            else {
                                ind = Current.FindChannel(Channel::FrontRight);
                                
                                if(ind!=-1) sendto(basic, src, org, ch, ind);
                            }
                        }
                        else if(channel == Channel::LowFreq) {
                            if(ind!=-1) {
                                sendto(basic, src, org, ch, ind);
                            }
                            else {
                                distributetoall(basic, src, org, ch);
                            }
                        }
                        else {
                            Log << "Unknown channel type: " << String::From(channel);
                        }
                    }
                }
            }
            
            template<class S_>
            void perform(PositionalController::Data &positional, S_ *src) {
                auto org = positional.frame_position;

                std::memset(temp.data(), 0, sizeof(float) * size);
                
                //collect data
                if(src->FindChannel(Channel::Mono) != -1) { //preferred way, no additional cost
                    int ind = src->FindChannel(Channel::Mono);
                    
                    for(int s=0; s<size; s++) {                            
                        float val = frame_mastervolume * positional.frame_volume * interpolate(positional, src, ind);

                        if(positional.frame_position >= positional.GetDuration() && !positional.frame_looping)
                            break;
                        
                        temp[s] = val;
                        
                        positional.frame_position += secpersample;
                    }
                }
                else {
                    for(int s=0; s<size; s++) {
                        float val = 0;
                        
                        for(int ch =0; ch <(int)src->GetChannelCount(); ch++) {
                            if(src->GetChannelType(ch) != Channel::LowFreq) {
                                val += frame_mastervolume * positional.frame_volume * interpolate(positional, src, ch);
                            }
                        }

                        if(positional.frame_position >= positional.GetDuration() && !positional.frame_looping)
                            break;
                        
                        temp[s] = val;
                        
                        positional.frame_position += secpersample;
                    }
                }
                
                //handle low frequency if it exists
                if(src->FindChannel(Channel::LowFreq) != -1) {
                    //we have a low frequency target, simply copy data
                    if(Current.FindChannel(Channel::LowFreq) != -1) {
                        sendto(
                            positional, src, org,
                            src->FindChannel(Channel::LowFreq), Current.FindChannel(Channel::LowFreq),
                            positional.curr_lfe_gain
                        );
                    }
                    else { //otherwise add it to the rest of the channels
                        int ind = src->FindChannel(Channel::LowFreq);
                        positional.frame_position = org;
                        positional.frame_finished = false;
                        
                        for(int s=0; s<size; s++) {                            
                            float val = frame_mastervolume * positional.frame_volume * interpolate(positional, src, ind);

                            if(positional.frame_position >= positional.GetDuration() && !positional.frame_looping)
                                break;
                            
                            temp[s] += val;
                            
                            positional.frame_position += secpersample;
                        }
                    }
                }
                
                //Distribute collected data using cached listener-space gains
                if(Current.IsHeadphones() || Current.FindChannel(Channel::BackLeft) == -1) {
                    int leftind  = Current.FindChannel(Channel::FrontLeft);
                    int rightind = Current.FindChannel(Channel::FrontRight);
                    
                    if(leftind != -1 && rightind != -1) {
                        float leftvol  = positional.curr_gain[0];
                        float rightvol = positional.curr_gain[1];

                        for(int s=0; s<size; s++) {
                            data[s*channels+leftind]  += leftvol  * temp[s];
                            data[s*channels+rightind] += rightvol * temp[s];
                        }
                    }
                }
                else {
                    int flind = Current.FindChannel(Channel::FrontLeft);
                    int frind = Current.FindChannel(Channel::FrontRight);
                    int blind = Current.FindChannel(Channel::BackLeft);
                    int brind = Current.FindChannel(Channel::BackRight);
                
                    if(flind != -1 && frind != -1 && blind != -1 && brind != -1) {
                        float fl = positional.curr_gain[0];
                        float fr = positional.curr_gain[1];
                        float bl = positional.curr_gain[2];
                        float br = positional.curr_gain[3];

                        for(int s=0; s<size; s++) {
                            data[s*channels+flind] += fl * temp[s];
                            data[s*channels+frind] += fr * temp[s];
                            data[s*channels+blind] += bl * temp[s];
                            data[s*channels+brind] += br * temp[s];
                        }
                    }
                }
            }
                
            float get(const Multimedia::Wave *src, unsigned long int sample, int ch) {
                return src->Get(sample, ch);
            }
                
            float get(const Multimedia::AudioStream *src, unsigned long int sample, int ch) {
                int bufferind = -1;
                for(std::size_t i=0; i<src->buffers.size(); i++) {
                    int j = int((src->currentbuffer+i)%src->buffers.size());
                    auto &cur = src->buffers[j];
                    
                    if(sample >= cur.beg && sample < cur.end) {
                        bufferind = j;
                        break;
                    }
                }
                
                if(bufferind == -1) {
                    return 0.f;
                }
                else {
                    src->lastsample = sample;
                    
                    auto &cur = src->buffers[bufferind];
                    return cur.buffer.Get(sample-cur.beg, ch);
                }
            }
            
            //using templates to avoid virtual function calls allowing functions to be inlined
            template<class S_> 
            float interpolate(BasicController::Data &basic, S_ *source, int ch) {
                double pos = basic.frame_position * source->GetSampleRate();
                
                if((unsigned long int)pos >= source->GetSize()) {
                    if(!outofbounds(basic)) 
                        return 0.f;
                    else
                        pos = basic.frame_position * source->GetSampleRate();
                }
                
                unsigned long x1 = (unsigned long)pos;
                unsigned long x2 = (unsigned long)(pos + 1);
                
                float x1r = float(x2 - pos);
                float x2r = 1.f - x1r;
                
                if(x2 >= source->GetSize()) {
                    return float(x1r * get(source, x1, ch) + basic.frame_looping * x2r * get(source, 0, ch));
                }
                else {
                    return float(x1r * get(source, x1, ch) + x2r * get(source, x2, ch));
                }
            }
            
            template<class S_>
            void distributetoall(BasicController::Data &basic, S_ *src, double org, int ch) {
                basic.frame_position = org;
                for(int s=0; s<size; s++) {                            
                    float val = frame_mastervolume * basic.frame_volume * interpolate(basic, src, ch);
            
                    if(basic.frame_position >= basic.GetDuration() && !basic.frame_looping) break;
                    
                    for(int c = 0; c<channels; c++) {
                        data[s*channels+c] += channelvolume[c] * val;
                    }
                    
                    basic.frame_position += secpersample;
                }
            }
                

            //optimization might be necessary, this function may cause cache misses for many to many mapping
            template<class S_>
            void sendto(BasicController::Data &basic, S_ *src, double org, int src_ch, int dest_ch, float vol = 1.f) {
                basic.frame_position = org;
                
                for(int s=0; s<size; s++) {
                    float val = vol * frame_mastervolume * basic.frame_volume * channelvolume[dest_ch] * interpolate(basic, src, src_ch);
                    
                    if(basic.frame_position >= basic.GetDuration() && !basic.frame_looping) return;

                    data[s*channels + dest_ch] += val;
                    
                    basic.frame_position += secpersample;
                }
            }
            
            int   size;
            int   freq         = Current.GetSampleRate();
            float secpersample = 1.0f / freq;
            int   channels     = Current.GetChannelCount();
            float frame_mastervolume = 1.f;
            std::vector<float> channelvolume;
            std::vector<float> data, temp;
        };
        
    }
    
    void AudioLoop() {
        Log << "Audio loop started";
        std::atexit(&internal::exitfn);
        
        internal::Loop loop;
        
        auto ctime=Time::GetTime();

        while(!exiting) {
            
            if(loop()) {
                PostData(&loop.GetData()[0], loop.GetSize(), loop.GetChannelCount());
            }
            else SkipFrame();
            
            auto currentdelta=ctime-Time::FrameStart();
            
            if(Delay > 0) {
                if(Delay < currentdelta)
                    std::this_thread::yield();
                else {
                    std::this_thread::sleep_for(std::chrono::duration<unsigned long, std::milli>(Delay - currentdelta));
                }
            }
            else std::this_thread::yield();
            
            ctime = Time::FrameStart();
        }
    }
    
    Environment Environment::Current;
} }
