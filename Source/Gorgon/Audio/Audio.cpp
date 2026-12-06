#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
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
    extern std::atomic<bool> exiting;

namespace Audio {

    void AudioLoop();
    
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
            if(audiothread.joinable())
                audiothread.join();
        }

        void StartAudioThread() {
            (void)Pools();
            static std::once_flag flag;
            std::call_once(flag, [] {
                std::atexit(&internal::exitfn);
            });
            audiothread = std::thread(&AudioLoop);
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
            
            explicit Loop(int max_frames = 0) {
                if(max_frames > 0) {
                    max_buffer_frames = max_frames;
                }
                else {
                    if(internal::BufferSize == 0)
                        internal::BufferSize = int(freq * internal::BufferDuration);
                    max_buffer_frames = internal::BufferSize;
                }

                int datasize = channels * max_buffer_frames;
                
                data.resize(datasize);

                channelvolume.assign(channels, 1.f);
            }
            
            bool operator()() {
                if(channels <= 0)
                    return false;
                return Render((int)GetWritableSize(channels));
            }

            bool Render(int requested_frames) {
                if(channels <= 0 || freq <= 0 || max_buffer_frames <= 0)
                    return false;

                size = std::min(requested_frames, max_buffer_frames);

                if(size <= 0)
                    return false;
                
                //zero out before starting
                std::memset(&data[0], 0, sizeof(float) * size * channels);

                double seconds = double(size) / double(freq);

                std::lock_guard syncguard(internal::audiosync);

                bool is_headphones = Current.IsHeadphones();
                bool is_surround   = !is_headphones &&
                                     Current.FindChannel(Channel::FrontLeft)  != -1 &&
                                     Current.FindChannel(Channel::FrontRight) != -1 &&
                                     Current.FindChannel(Channel::BackLeft)   != -1 &&
                                     Current.FindChannel(Channel::BackRight)  != -1;
                double microstep_sec = Environment::Current.microstepduration;
                int step_samples = microstep_sec > 0.0 ? std::clamp(int(std::round(microstep_sec * freq)), 1, size) : size;

                auto &pools = internal::Pools();
                std::size_t basic_count = 0;
                std::size_t pos_count   = 0;

                BasicController::Data      *basic_data = nullptr;
                PositionalController::Data *pos_data   = nullptr;

                bool lis_dynamic       = false;
                bool any_pos_microstep = false;

                // Phase 1 (brief, under propertylock): reclaim PendingDelete slots, snapshot state,
                // determine static vs microstepped positional sources, and cache static sources once.
                {
                    std::lock_guard propguard(internal::propertylock);

                    frame_mastervolume = internal::mastervolume;
                    for(int c = 0; c < channels && c < (int)internal::volume.size(); c++)
                        channelvolume[c] = internal::volume[c];

                    reclaim(pools.basic);
                    reclaim(pools.positional);

                    basic_count = pools.basic.data.size();
                    pos_count   = pools.positional.data.size();

                    basic_data = pools.basic.data.data();
                    pos_data   = pools.positional.data.data();

                    for(std::size_t i = 0; i < basic_count; i++) {
                        prepare_basic(basic_data[i]);
                    }

                    auto &lis = Environment::Current.listener;
                    lis_dynamic = lis.isdynamic();

                    for(std::size_t i = 0; i < pos_count; i++) {
                        auto &d = pos_data[i];
                        bool pos_was_dirty = d.position_dirty;
                        prepare_basic(d);
                        if(!d.frame_active || pos_was_dirty)
                            d.cached = false;
                        if(d.state == SlotState::Active) {
                            d.frame_microstep = (lis_dynamic || d.ismoving() || d.hasjumped());
                            if(d.frame_microstep && d.frame_active)
                                any_pos_microstep = true;
                        }
                        else {
                            d.frame_microstep = false;
                        }
                    }

                    if(!any_pos_microstep) {
                        for(int offset = 0; offset < size; offset += step_samples) {
                            int chunk       = std::min(step_samples, size - offset);
                            double chunk_dt = double(chunk) / double(freq);

                            lis.progress(chunk_dt);
                            for(std::size_t i = 0; i < pos_count; i++) {
                                auto &d = pos_data[i];
                                if(d.state == SlotState::Active && d.ismoving())
                                    d.progress(chunk_dt);
                            }
                        }

                        lis.cache();
                        auto lis_loc = lis.location;
                        auto lis_tfm = lis.transform;

                        for(std::size_t i = 0; i < pos_count; i++) {
                            auto &d = pos_data[i];
                            if(d.state == SlotState::Active && d.frame_active) {
                                d.cache(lis_loc, lis_tfm, Environment::Current, is_headphones, is_surround, d.frame_position, d.frame_position + seconds);
                            }
                        }
                    }
                    else if(!lis_dynamic) {
                        lis.cache();
                        auto lis_loc = lis.location;
                        auto lis_tfm = lis.transform;

                        for(std::size_t i = 0; i < pos_count; i++) {
                            auto &d = pos_data[i];
                            if(d.state == SlotState::Active && !d.frame_microstep && d.frame_active) {
                                d.cache(lis_loc, lis_tfm, Environment::Current, is_headphones, is_surround, d.frame_position, d.frame_position + seconds);
                            }
                        }
                    }
                }

                // Phase 2a (under audiosync only): render basic controllers (full frame, unmodified).
                for(std::size_t i = 0; i < basic_count; i++) {
                    auto &d = basic_data[i];
                    if(!d.frame_active)
                        continue;

                    auto wave   = dynamic_cast<const Multimedia::Wave*>(d.wavedata);
                    auto stream = dynamic_cast<const Multimedia::AudioStream*>(d.wavedata);

                    if(wave)
                        perform(d, wave);
                    else if(stream)
                        perform(d, stream);
                    else {
                        d.frame_unknown_source = true;
                        Log << "Unknown source type";
                    }
                }

                auto render_positional_chunk = [&](PositionalController::Data &d, int offset, int chunk) {
                    auto wave   = dynamic_cast<const Multimedia::Wave*>(d.wavedata);
                    auto stream = dynamic_cast<const Multimedia::AudioStream*>(d.wavedata);

                    if(wave)
                        perform_positional_chunk(d, wave, offset, chunk, is_headphones, is_surround);
                    else if(stream)
                        perform_positional_chunk(d, stream, offset, chunk, is_headphones, is_surround);
                    else {
                        d.frame_unknown_source = true;
                        Log << "Unknown source type";
                    }
                };

                // Phase 2b (under audiosync only): render static positional controllers in one full-frame pass.
                for(std::size_t i = 0; i < pos_count; i++) {
                    auto &d = pos_data[i];
                    if(!d.frame_active || d.frame_microstep)
                        continue;

                    render_positional_chunk(d, 0, size);
                }

                // Phase 2c: microstepped positional controllers (brief propertylock per chunk for physics + cache).
                if(any_pos_microstep) {
                    for(int offset = 0; offset < size; offset += step_samples) {
                        int chunk       = std::min(step_samples, size - offset);
                        double chunk_dt = double(chunk) / double(freq);

                        {
                            std::lock_guard propguard(internal::propertylock);

                            auto &lis = Environment::Current.listener;
                            lis.progress(chunk_dt);
                            lis.cache();
                            auto lis_loc = lis.location;
                            auto lis_tfm = lis.transform;

                            for(std::size_t i = 0; i < pos_count; i++) {
                                auto &d = pos_data[i];
                                if(!d.frame_microstep)
                                    continue;
                                if(d.state != SlotState::Active) {
                                    d.frame_active = false;
                                    continue;
                                }
                                if(d.ismoving())
                                    d.progress(chunk_dt);
                                if(d.frame_active && !d.frame_finished)
                                    d.cache(lis_loc, lis_tfm, Environment::Current, is_headphones, is_surround, d.frame_position, d.frame_position + chunk_dt);
                            }
                        }

                        for(std::size_t i = 0; i < pos_count; i++) {
                            auto &d = pos_data[i];
                            if(!d.frame_active || !d.frame_microstep || d.frame_finished || d.frame_unknown_source)
                                continue;

                            render_positional_chunk(d, offset, chunk);
                        }
                    }
                }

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
                ReclaimPool(pool);
            }

            void checkseek(BasicController::Data &basic) {
                auto source = basic.wavedata;
                if(source->IsSeeking() && source->IsSeekComplete()) {
                    basic.position = (double)source->SeekTarget()/source->GetSampleRate();
                    basic.waiting_for_seek = false;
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

                if(d.waiting_for_seek) {
                    if(!d.wavedata->IsSeeking()) {
                        d.waiting_for_seek = false;
                        d.playing = false;
                        if(d.autodestroy && d.state == SlotState::Active)
                            d.state = SlotState::PendingDelete;
                    }
                    return;
                }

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
                        d.playing  = false;
                        d.finished = true;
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
                if(wavedata->GetSize() == 0 || wavedata->GetChannelCount() == 0 || basic.GetDuration() <= 0.f) {
                    if(!basic.frame_looping)
                        outofbounds(basic);
                    return;
                }
                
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

                update_stream_anchor(src, basic.frame_position, basic.frame_looping, double(basic.GetDuration()));
            }
            
            template<class S_>
            void perform_positional_chunk(PositionalController::Data &positional, S_ *src,
                                          int offset, int chunk, bool is_headphones, bool is_surround) {
                double duration = double(positional.GetDuration());
                bool   looping  = positional.frame_looping;

                int mono_ind = src->FindChannel(Channel::Mono);
                int lfe_ind  = src->FindChannel(Channel::LowFreq);
                int dest_lfe = Current.FindChannel(Channel::LowFreq);

                int main_chs[16];
                int main_ch_count = 0;

                if(mono_ind != -1) {
                    main_chs[main_ch_count++] = mono_ind;
                }
                else {
                    for(int ch = 0; ch < (int)src->GetChannelCount() && main_ch_count < 16; ch++) {
                        if(src->GetChannelType(ch) != Channel::LowFreq)
                            main_chs[main_ch_count++] = ch;
                    }
                }

                bool fold_lfe = (lfe_ind != -1 && dest_lfe == -1);

                auto sample_main = [&](double t) -> float {
                    float val = 0.f;
                    if(main_ch_count == 1) {
                        val = sample_at(src, t, main_chs[0], looping, duration);
                    }
                    else if(main_ch_count > 1) {
                        float sum = 0.f;
                        for(int k = 0; k < main_ch_count; k++)
                            sum += sample_at(src, t, main_chs[k], looping, duration);
                        val = sum * (1.f / float(main_ch_count));
                    }
                    if(fold_lfe)
                        val += sample_at(src, t, lfe_ind, looping, duration);
                    return val;
                };

                float  base_vol  = frame_mastervolume * positional.frame_volume;
                double inv_chunk = 1.0 / double(chunk);

                bool any_gain = base_vol != 0.f && (
                    positional.prev_gain[0] != 0.f || positional.curr_gain[0] != 0.f ||
                    positional.prev_gain[1] != 0.f || positional.curr_gain[1] != 0.f ||
                    positional.prev_gain[2] != 0.f || positional.curr_gain[2] != 0.f ||
                    positional.prev_gain[3] != 0.f || positional.curr_gain[3] != 0.f ||
                    positional.prev_lfe_gain != 0.f || positional.curr_lfe_gain != 0.f
                );

                // Dedicated LFE output
                if(any_gain && lfe_ind != -1 && dest_lfe != -1) {
                    double p    = positional.pos_start[0];
                    double dp   = (positional.pos_end[0] - positional.pos_start[0]) * inv_chunk;
                    float  g    = positional.prev_lfe_gain * base_vol * channelvolume[dest_lfe];
                    float  dg   = (positional.curr_lfe_gain - positional.prev_lfe_gain) * base_vol * channelvolume[dest_lfe] * float(inv_chunk);

                    for(int s = 0; s < chunk; s++) {
                        data[(offset + s) * channels + dest_lfe] += g * sample_at(src, p, lfe_ind, looping, duration);
                        p += dp;
                        g += dg;
                    }
                }

                if(any_gain && (main_ch_count > 0 || fold_lfe)) {
                    auto render_mono_fallback = [&] {
                        int monoind = Current.FindChannel(Channel::Mono);
                        if(monoind == -1)
                            return;

                        double p  = positional.pos_start[0];
                        double dp = (positional.pos_end[0] - positional.pos_start[0]) * inv_chunk;
                        float  gm  = (positional.prev_gain[0] + positional.prev_gain[1]) * base_vol * channelvolume[monoind];
                        float  dgm = ((positional.curr_gain[0] + positional.curr_gain[1]) -
                                      (positional.prev_gain[0] + positional.prev_gain[1])) * base_vol * channelvolume[monoind] * float(inv_chunk);

                        for(int s = 0; s < chunk; s++) {
                            data[(offset + s) * channels + monoind] += gm * sample_main(p);
                            p  += dp;
                            gm += dgm;
                        }
                    };

                    if(is_headphones) {
                        int leftind  = Current.FindChannel(Channel::FrontLeft);
                        int rightind = Current.FindChannel(Channel::FrontRight);

                        if(leftind != -1 && rightind != -1) {
                            double pl  = positional.pos_start[0];
                            double pr  = positional.pos_start[1];
                            double dpl = (positional.pos_end[0] - positional.pos_start[0]) * inv_chunk;
                            double dpr = (positional.pos_end[1] - positional.pos_start[1]) * inv_chunk;

                            float gl  = positional.prev_gain[0] * base_vol * channelvolume[leftind];
                            float gr  = positional.prev_gain[1] * base_vol * channelvolume[rightind];
                            float dgl = (positional.curr_gain[0] - positional.prev_gain[0]) * base_vol * channelvolume[leftind]  * float(inv_chunk);
                            float dgr = (positional.curr_gain[1] - positional.prev_gain[1]) * base_vol * channelvolume[rightind] * float(inv_chunk);

                            for(int s = 0; s < chunk; s++) {
                                int base = (offset + s) * channels;
                                data[base + leftind]  += gl * sample_main(pl);
                                data[base + rightind] += gr * sample_main(pr);
                                pl += dpl;
                                pr += dpr;
                                gl += dgl;
                                gr += dgr;
                            }
                        }
                        else {
                            render_mono_fallback();
                        }
                    }
                    else if(!is_surround) {
                        int leftind  = Current.FindChannel(Channel::FrontLeft);
                        int rightind = Current.FindChannel(Channel::FrontRight);

                        if(leftind != -1 && rightind != -1) {
                            double p  = positional.pos_start[0];
                            double dp = (positional.pos_end[0] - positional.pos_start[0]) * inv_chunk;

                            float gl  = positional.prev_gain[0] * base_vol * channelvolume[leftind];
                            float gr  = positional.prev_gain[1] * base_vol * channelvolume[rightind];
                            float dgl = (positional.curr_gain[0] - positional.prev_gain[0]) * base_vol * channelvolume[leftind]  * float(inv_chunk);
                            float dgr = (positional.curr_gain[1] - positional.prev_gain[1]) * base_vol * channelvolume[rightind] * float(inv_chunk);

                            for(int s = 0; s < chunk; s++) {
                                float val = sample_main(p);
                                int base  = (offset + s) * channels;
                                data[base + leftind]  += gl * val;
                                data[base + rightind] += gr * val;
                                p  += dp;
                                gl += dgl;
                                gr += dgr;
                            }
                        }
                        else {
                            render_mono_fallback();
                        }
                    }
                    else {
                        int flind = Current.FindChannel(Channel::FrontLeft);
                        int frind = Current.FindChannel(Channel::FrontRight);
                        int blind = Current.FindChannel(Channel::BackLeft);
                        int brind = Current.FindChannel(Channel::BackRight);

                        if(flind != -1 && frind != -1 && blind != -1 && brind != -1) {
                            double p  = positional.pos_start[0];
                            double dp = (positional.pos_end[0] - positional.pos_start[0]) * inv_chunk;

                            float fl  = positional.prev_gain[0] * base_vol * channelvolume[flind];
                            float fr  = positional.prev_gain[1] * base_vol * channelvolume[frind];
                            float bl  = positional.prev_gain[2] * base_vol * channelvolume[blind];
                            float br  = positional.prev_gain[3] * base_vol * channelvolume[brind];
                            float dfl = (positional.curr_gain[0] - positional.prev_gain[0]) * base_vol * channelvolume[flind] * float(inv_chunk);
                            float dfr = (positional.curr_gain[1] - positional.prev_gain[1]) * base_vol * channelvolume[frind] * float(inv_chunk);
                            float dbl = (positional.curr_gain[2] - positional.prev_gain[2]) * base_vol * channelvolume[blind] * float(inv_chunk);
                            float dbr = (positional.curr_gain[3] - positional.prev_gain[3]) * base_vol * channelvolume[brind] * float(inv_chunk);

                            for(int s = 0; s < chunk; s++) {
                                float val = sample_main(p);
                                int base  = (offset + s) * channels;
                                data[base + flind] += fl * val;
                                data[base + frind] += fr * val;
                                data[base + blind] += bl * val;
                                data[base + brind] += br * val;
                                p  += dp;
                                fl += dfl;
                                fr += dfr;
                                bl += dbl;
                                br += dbr;
                            }
                        }
                    }
                }

                positional.frame_position += double(chunk) / double(freq);

                if(!looping) {
                    if(std::min(positional.pos_end[0], positional.pos_end[1]) >= duration) {
                        positional.frame_position = duration;
                        positional.frame_finished = true;
                    }
                }

                double anchor_t = std::min(positional.pos_end[0], positional.pos_end[1]);
                update_stream_anchor(src, anchor_t, looping, duration);
            }

            template<class S_>
            float sample_at(S_ *source, double time_sec, int ch, bool looping, double duration) {
                if(time_sec < 0.0)
                    return 0.f;

                auto src_size = source->GetSize();
                if(src_size == 0 || duration <= 0.0)
                    return 0.f;

                if(time_sec >= duration) {
                    if(!looping)
                        return 0.f;
                    time_sec = std::fmod(time_sec, duration);
                    if(time_sec < 0.0)
                        time_sec += duration;
                }

                double pos = time_sec * double(source->GetSampleRate());
                unsigned long x1 = static_cast<unsigned long>(pos);
                float x2r = float(pos - double(x1));
                float x1r = 1.f - x2r;
                if(x1 >= src_size) {
                    if(!looping)
                        return 0.f;
                    x1 %= src_size;
                }
                unsigned long x2 = x1 + 1;

                if(x2 >= src_size) {
                    return looping ? (x1r * get(source, x1, ch) + x2r * get(source, 0, ch))
                                   : (x1r * get(source, x1, ch));
                }

                return x1r * get(source, x1, ch) + x2r * get(source, x2, ch);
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
                    auto &cur = src->buffers[bufferind];
                    return cur.buffer.Get(sample-cur.beg, ch);
                }
            }

            void update_stream_anchor(const Multimedia::Wave *, double, bool, double) {}

            void update_stream_anchor(const Multimedia::AudioStream *stream, double time_sec, bool looping, double duration) {
                auto src_size = stream->GetSize();
                if(src_size == 0 || duration <= 0.0)
                    return;

                if(time_sec < 0.0) {
                    stream->lastsample.store(0, std::memory_order_relaxed);
                    return;
                }

                if(time_sec >= duration) {
                    if(!looping)
                        return;
                    time_sec = std::fmod(time_sec, duration);
                    if(time_sec < 0.0)
                        time_sec += duration;
                }

                unsigned long idx = static_cast<unsigned long>(time_sec * double(stream->GetSampleRate()));
                if(idx >= src_size) {
                    if(!looping)
                        return;
                    idx %= src_size;
                }

                stream->lastsample.store(idx, std::memory_order_relaxed);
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
                basic.frame_finished = false;
                for(int s=0; s<size; s++) {                            
                    float val = frame_mastervolume * basic.frame_volume * interpolate(basic, src, ch);

                    if(basic.frame_finished && !basic.frame_looping) break;
                    if(basic.frame_position >= basic.GetDuration() && !basic.frame_looping) {
                        outofbounds(basic);
                        break;
                    }
                    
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
                basic.frame_finished = false;
                
                for(int s=0; s<size; s++) {
                    float val = vol * frame_mastervolume * basic.frame_volume * channelvolume[dest_ch] * interpolate(basic, src, src_ch);

                    if(basic.frame_finished && !basic.frame_looping) return;
                    if(basic.frame_position >= basic.GetDuration() && !basic.frame_looping) {
                        outofbounds(basic);
                        return;
                    }

                    data[s*channels + dest_ch] += val;
                    
                    basic.frame_position += secpersample;
                }
            }
            
            int   size              = 0;
            int   max_buffer_frames = 0;
            int   freq              = Current.GetSampleRate();
            double secpersample     = freq > 0 ? 1.0 / double(freq) : 0.0;
            int   channels          = Current.GetChannelCount();
            float frame_mastervolume = 1.f;
            std::vector<float> channelvolume;
            std::vector<float> data;
        };

        void ConfigureOfflineDevice(const Device &device) {
            std::lock_guard syncguard(audiosync);
            std::lock_guard propguard(propertylock);
            Current = device;
            volume.assign(device.GetChannelCount(), 1.f);
        }

        OfflineRenderer::OfflineRenderer(int max_frames)
            : loop(std::make_unique<Loop>(max_frames))
        {}

        OfflineRenderer::~OfflineRenderer() = default;

        bool OfflineRenderer::Render(int frames) {
            return loop->Render(frames);
        }

        const std::vector<float> &OfflineRenderer::GetData() const {
            return loop->GetData();
        }

        int OfflineRenderer::GetSize() const {
            return loop->GetSize();
        }

        int OfflineRenderer::GetChannelCount() const {
            return loop->GetChannelCount();
        }
        
    }
    
    void AudioLoop() {
        Log << "Audio loop started";
        
        internal::Loop loop;

        while(!exiting) {
            auto iter_start = std::chrono::steady_clock::now();

            if(loop()) {
                PostData(&loop.GetData()[0], loop.GetSize(), loop.GetChannelCount());
            }
            else SkipFrame();

            if(Delay > 0) {
                auto elapsed = std::chrono::steady_clock::now() - iter_start;
                auto target  = std::chrono::milliseconds(Delay);
                if(elapsed >= target)
                    std::this_thread::yield();
                else
                    std::this_thread::sleep_for(target - elapsed);
            }
            else {
                std::this_thread::yield();
            }
        }
    }
    
    Environment Environment::Current;
} }
