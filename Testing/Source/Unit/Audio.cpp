#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <Gorgon/Audio.h>
#include <Gorgon/Audio/Controllers.h>
#include <Gorgon/Audio/PositionalControllers.h>
#include <Gorgon/Audio/Environment.h>
#include <Gorgon/Containers/Wave.h>
#include <Gorgon/Multimedia/Wave.h>
#include <Gorgon/Multimedia/AudioStream.h>

#include <atomic>
#include <cmath>
#include <memory>
#include <sstream>
#include <thread>
#include <vector>

using namespace Gorgon;
using Catch::Approx;

namespace {

    struct AudioTestFixture {
        AudioTestFixture() {
            ResetEnv();
            SetStereo(false);
        }

        ~AudioTestFixture() {
            ResetEnv();
        }

        void ResetEnv() {
            auto &env = Audio::Environment::Current;
            env.SetUnitsPerMeter(1.f);
            env.SetSpeedOfSound(340.29f);
            env.SetRecordingDistance(1.f);
            env.SetAttenuationFactor(0.1f);
            env.SetMaxDistance(200.f);
            env.SetHeadRadius(0.15f);
            env.SetHRTFDistance(0.666f);
            env.SetNonBlocked(0.2f);
            env.SetAuricleAngle(0.f);
            env.SetMicrostepDuration(0.002);
            env.SetSpeakerLocation(0, {-.1f,  .1f, 0.f});
            env.SetSpeakerLocation(1, { .1f,  .1f, 0.f});
            env.SetSpeakerLocation(2, {-.1f, -.3f, 0.f});
            env.SetSpeakerLocation(3, { .1f, -.3f, 0.f});

            auto &lis = env.GetListener();
            lis.Move(Geometry::Point3D{0.f, 0.f, 0.f});
            lis.Rotate(0.f);
            lis.SetOrientation({0.f, 0.f, 1.f}, {0.f, 1.f, 0.f});
        }

        void SetStereo(bool headphones, int rate = 44100) {
            Audio::Device dev("offline", "Offline Stereo", rate, Audio::Format::Float, headphones,
                              {Audio::Channel::FrontLeft, Audio::Channel::FrontRight});
            Audio::internal::ConfigureOfflineDevice(dev);
        }

        void SetSurround(int rate = 44100) {
            Audio::Device dev("offline", "Offline Surround", rate, Audio::Format::Float, false,
                              {Audio::Channel::FrontLeft, Audio::Channel::FrontRight,
                               Audio::Channel::BackLeft, Audio::Channel::BackRight});
            Audio::internal::ConfigureOfflineDevice(dev);
        }

        void SetMono(int rate = 44100) {
            Audio::Device dev("offline", "Offline Mono", rate, Audio::Format::Float, false,
                              {Audio::Channel::Mono});
            Audio::internal::ConfigureOfflineDevice(dev);
        }
    };

    Multimedia::Wave MakeSineWave(unsigned long samples, int rate, double freq, float amp = 1.f,
                                  std::vector<Audio::Channel> channels = {Audio::Channel::Mono}) {
        Containers::Wave cw(samples, rate, channels);
        for(unsigned long i = 0; i < samples; i++) {
            float val = amp * float(std::sin(2.0 * PI * freq * double(i) / double(rate)));
            for(unsigned c = 0; c < cw.GetChannelCount(); c++)
                cw(i, c) = val;
        }
        Multimedia::Wave w;
        w.Assume(std::move(cw));
        return w;
    }

    Multimedia::Wave MakeConstantWave(unsigned long samples, int rate, float value,
                                      std::vector<Audio::Channel> channels = {Audio::Channel::Mono}) {
        Containers::Wave cw(samples, rate, channels);
        for(unsigned long i = 0; i < samples; i++) {
            for(unsigned c = 0; c < cw.GetChannelCount(); c++)
                cw(i, c) = value;
        }
        Multimedia::Wave w;
        w.Assume(std::move(cw));
        return w;
    }

    double ChannelRMS(const std::vector<float> &buf, int frames, int channels, int ch,
                      int start_frame = 0, int end_frame = -1) {
        if(end_frame < 0 || end_frame > frames)
            end_frame = frames;
        double sum = 0.0;
        int count = 0;
        for(int i = start_frame; i < end_frame; i++) {
            double v = double(buf[i * channels + ch]);
            sum += v * v;
            count++;
        }
        return count > 0 ? std::sqrt(sum / double(count)) : 0.0;
    }

}

TEST_CASE_METHOD(AudioTestFixture, "BasicController state, Seek clamping, fluent API, and completion", "[Audio]") {
    auto wave = MakeConstantWave(44000, 44100, 0.5f); // 44000/44100 triggers float rounding < double
    Audio::BasicController ctrl(wave);

    // Unplayed state should not overflow float or report finished
    REQUIRE(ctrl.GetCurrentTime() == Approx(0.f));
    REQUIRE(ctrl.GetCurrentFraction() == Approx(0.f));
    REQUIRE_FALSE(ctrl.IsFinished());
    REQUIRE_FALSE(ctrl.IsPlaying());

    // Negative seek clamps cleanly to 0
    ctrl.Seek(-2.5f).SetVolume(0.8f);
    REQUIRE(ctrl.GetCurrentTime() == Approx(0.f));
    REQUIRE(ctrl.GetVolume() == Approx(0.8f));

    // Fluent PositionalController chaining
    Audio::PositionalController pos;
    pos.SetData(wave).Move(Geometry::Pointf{1.f, 2.f}).SetVolume(0.5f).Pause();
    REQUIRE(pos.HasData());
    REQUIRE(pos.GetLocation().X == Approx(1.f));
    REQUIRE(pos.GetLocation().Y == Approx(2.f));

    // Render BasicController through float-rounding end-of-stream boundary
    Audio::internal::OfflineRenderer renderer(4096);
    ctrl.Play();
    REQUIRE(ctrl.IsPlaying());

    int total_frames = 0;
    for(int iter = 0; iter < 30 && ctrl.IsPlaying(); iter++) {
        REQUIRE(renderer.Render(2048));
        total_frames += renderer.GetSize();
    }
    REQUIRE(total_frames >= 44000);
    REQUIRE_FALSE(ctrl.IsPlaying());
    REQUIRE(ctrl.IsFinished());

    // Empty 0-sample wave should finish immediately without OOB or infinite loop
    auto empty_wave = MakeConstantWave(0, 44100, 0.5f);
    Audio::BasicController empty_ctrl(empty_wave);
    empty_ctrl.Play();
    REQUIRE(renderer.Render(512));
    REQUIRE_FALSE(empty_ctrl.IsPlaying());
    REQUIRE(empty_ctrl.IsFinished());
}

TEST_CASE_METHOD(AudioTestFixture, "PlayOnce reclamation and slow-path PendingDelete cleanup", "[Audio]") {
    auto short_wave = MakeConstantWave(44000, 44100, 0.25f);
    Audio::internal::OfflineRenderer renderer(4096);

    for(int i = 0; i < 4; i++)
        Audio::PlayOnce(short_wave, 0.5f);

    // Run until all PlayOnce slots finish and are reclaimed
    for(int iter = 0; iter < 30; iter++)
        renderer.Render(2048);

    std::size_t active_slots = 0;
    for(const auto &s : Audio::internal::Pools().basic.data) {
        if(s.state != Audio::internal::SlotState::Free)
            active_slots++;
    }
    REQUIRE(active_slots == 0);

    // Slow-path reclamation when creating/destroying controllers without rendering
    std::size_t cap_before = Audio::internal::Pools().basic.data.capacity();
    for(std::size_t i = 0; i < cap_before + 10; i++) {
        Audio::BasicController tmp(short_wave);
    }
    // Reclaiming in slow path should prevent unbounded capacity growth
    REQUIRE(Audio::internal::Pools().basic.data.capacity() <= cap_before * 2);
}

TEST_CASE_METHOD(AudioTestFixture, "Listener orientation, Pointf Move overload, zero-speed Move, and grazing arrival", "[Audio]") {
    auto &env = Audio::Environment::Current;
    auto &lis = env.GetListener();
    Audio::internal::OfflineRenderer renderer(2048);

    // Listener::Move(Pointf, speed, accel) compiles unambiguously and works
    lis.Move(Geometry::Pointf{1.5f, 2.5f}, 5.f, 2.f);
    REQUIRE(lis.HasTargetLocation());
    REQUIRE(lis.IsMoving());

    // Zero speed Move/Rotate should not lock into permanent microstepping
    lis.Move(Geometry::Point3D{10.f, 0.f, 0.f}, 0.f);
    lis.SetVelocity({0.f, 0.f, 0.f});
    lis.Rotate(1.f, 0.f);
    lis.SetRotationalSpeed(0.f);
    REQUIRE_FALSE(lis.HasTargetLocation());
    REQUIRE_FALSE(lis.IsMoving());
    REQUIRE_FALSE(lis.HasTargetRotation());
    REQUIRE_FALSE(lis.IsRotating());

    // Non-unit and collinear SetOrientation should still produce orthonormal transform (unit distance/lag)
    lis.Move(Geometry::Point3D{0.f, 0.f, 0.f});
    lis.SetOrientation({0.f, 0.f, 5.f}, {0.f, 10.f, 0.f});
    auto wave = MakeConstantWave(44100, 44100, 1.f);
    Audio::PositionalController pos(wave);
    pos.Move(Geometry::Point3D{-34.029f, 0.f, 0.f}); // 34.029 m -> 0.1 s lag directly left
    pos.Play();

    // First 0.09s should be silent due to 0.1s propagation delay (if transform scaled by 10, lag would be 1.0s!)
    REQUIRE(renderer.Render(2048));
    REQUIRE(ChannelRMS(renderer.GetData(), 2048, 2, 0) == Approx(0.0).margin(1e-6));

    // After 0.1s (4410 samples total), sound arrives strongly on Left channel
    REQUIRE(renderer.Render(2048));
    REQUIRE(renderer.Render(2048));
    double rms_l = ChannelRMS(renderer.GetData(), 2048, 2, 0);
    double rms_r = ChannelRMS(renderer.GetData(), 2048, 2, 1);
    REQUIRE(rms_l > 0.01);
    REQUIRE(rms_l > rms_r * 5.0);

    // Collinear orientation with up should not produce NaN
    lis.SetOrientation({0.f, 0.f, 1.f}, {0.f, 0.f, 2.f});
    REQUIRE(renderer.Render(512));
    for(int i = 0; i < 512 * 2; i++)
        REQUIRE(std::isfinite(renderer.GetData()[i]));
    pos.Pause();

    // Grazing flyby check: high perpendicular velocity passing near target should not snap sideways onto target
    Audio::PositionalController flyer;
    flyer.Move(Geometry::Point3D{0.f, -0.5f, 0.f});
    flyer.SetVelocity(Geometry::Point3D{0.f, 15.f, 0.f});
    flyer.Move(Geometry::Point3D{0.3f, 0.f, 0.f}, 15.f, 1.f);
    for(int i = 0; i < 30; i++)
        renderer.Render(1024);
    auto loc = flyer.GetLocation();
    // It should not have snapped instantly to X=0.3 while moving at Y=15 m/s with accel=1
    REQUIRE(loc.Y > 0.2f);
}

TEST_CASE_METHOD(AudioTestFixture, "Positional setup/pause cache reset, loop clock, lag tail Pause+Play, and Environment params", "[Audio]") {
    auto &env = Audio::Environment::Current;
    env.SetRecordingDistance(1.f);
    env.SetMaxDistance(100.f);
    env.SetAttenuationFactor(0.1f);
    Audio::internal::OfflineRenderer renderer(4096);

    // 1. Setup Move + Play after an idle frame must not produce a lag chirp or pop
    auto sine = MakeSineWave(44100, 44100, 440.0, 0.5f);
    Audio::PositionalController pos(sine);
    renderer.Render(512); // tick while pos is still inactive at {0,0,0}
    pos.Move(Geometry::Point3D{0.f, 5.f, 0.f});
    pos.Play();
    // Lag at 5m is ~14.7ms (~648 samples), so first 512 samples should be pure silence (no backward/chirp from 0m!)
    REQUIRE(renderer.Render(512));
    REQUIRE(ChannelRMS(renderer.GetData(), 512, 2, 0) == Approx(0.0).margin(1e-6));
    REQUIRE(ChannelRMS(renderer.GetData(), 512, 2, 1) == Approx(0.0).margin(1e-6));
    pos.Pause();

    // 2. Looping source moving far away after multiple loop cycles should NOT mute to zero
    auto short_loop = MakeConstantWave(4410, 44100, 0.5f); // 0.1s loop
    Audio::PositionalController looper(short_loop);
    looper.Move(Geometry::Point3D{0.f, 1.f, 0.f});
    looper.Loop();
    for(int i = 0; i < 15; i++) // 1.5s elapsed (15 loops)
        renderer.Render(4410);
    REQUIRE(looper.GetCurrentTime() >= 0.f);
    REQUIRE(looper.GetCurrentTime() < 0.1f);
    REQUIRE(looper.GetCurrentFraction() >= 0.f);
    REQUIRE(looper.GetCurrentFraction() < 1.f);

    looper.Move(Geometry::Point3D{0.f, 68.058f, 0.f}); // 0.2s lag (> 0.1s duration)
    for(int i = 0; i < 5; i++)
        renderer.Render(2048);
    REQUIRE(ChannelRMS(renderer.GetData(), 2048, 2, 0) > 1e-4);
    looper.Pause();

    // 3. Pause + Play during non-looping lag tail [duration, duration + lag] resumes without rewinding to 0
    auto pulse = MakeConstantWave(4410, 44100, 0.5f); // 0.1s duration
    Audio::PositionalController tail(pulse);
    tail.Move(Geometry::Point3D{0.f, 34.029f, 0.f}); // 0.1s lag -> audible in [0.1s, 0.2s]
    tail.Play();
    for(int i = 0; i < 3; i++)
        renderer.Render(2048); // ~0.139s elapsed: emitter >= 0.1s, listener still receiving tail!
    REQUIRE(tail.IsPlaying());
    REQUIRE_FALSE(tail.IsFinished());
    tail.Pause();
    REQUIRE_FALSE(tail.IsFinished());
    tail.Play();
    // Should finish within ~0.1s without restarting from 0
    for(int i = 0; i < 5 && tail.IsPlaying(); i++)
        renderer.Render(2048);
    REQUIRE(tail.IsFinished());

    // 4. Environment: unitspermeter, maxdistance, recordingdistance, auricleangle
    env.SetUnitsPerMeter(10.f); // 10 units = 1 meter
    env.SetMaxDistance(5.f);    // 5 meters = 50 units
    auto c_far = MakeConstantWave(44100, 44100, 1.f);
    Audio::PositionalController far_ctrl(c_far);
    far_ctrl.Move(Geometry::Point3D{0.f, 60.f, 0.f}); // 6m >= 5m maxdistance -> silent
    far_ctrl.Play();
    renderer.Render(2048);
    REQUIRE(ChannelRMS(renderer.GetData(), 2048, 2, 0) == Approx(0.0).margin(1e-6));
    far_ctrl.Pause();

    // Positive auricleangle tilts ear axes forward (+Y), so right-ear pickup of a front-left
    // source exceeds right-ear pickup of an equidistant back-left source.
    SetStereo(true);
    env.SetUnitsPerMeter(1.f);
    env.SetMaxDistance(200.f);
    env.SetAuricleAngle(0.4f);
    Audio::PositionalController front(c_far);
    front.Move(Geometry::Point3D{-1.5f, 1.5f, 0.f}).Play();
    renderer.Render(1024);
    double front_right_rms = ChannelRMS(renderer.GetData(), 1024, 2, 1, 512, 1024);
    front.Pause();

    Audio::PositionalController back(c_far);
    back.Move(Geometry::Point3D{-1.5f, -1.5f, 0.f}).Play();
    renderer.Render(1024);
    double back_right_rms = ChannelRMS(renderer.GetData(), 1024, 2, 1, 512, 1024);
    REQUIRE(front_right_rms > back_right_rms);
}

TEST_CASE_METHOD(AudioTestFixture, "3D panning continuity, multichannel downmix unity gain, and Mono output device", "[Audio]") {
    auto &env = Audio::Environment::Current;
    auto c1 = MakeConstantWave(44100, 44100, 1.f);

    // Surround overhead continuity: (0,0,10) vs (-0.01,0.01,10) should be near 0.25 each, no jump to 1.0
    SetSurround();
    env.SetMaxDistance(200.f);
    Audio::internal::OfflineRenderer surr_renderer(2048);

    Audio::PositionalController ovh(c1);
    ovh.Move(Geometry::Point3D{-0.01f, 0.01f, 10.f}).Play();
    // Advance past 10m lag (~0.0294s = ~1296 samples)
    surr_renderer.Render(2048);
    surr_renderer.Render(2048);
    double fl = ChannelRMS(surr_renderer.GetData(), 2048, 4, 0);
    double fr = ChannelRMS(surr_renderer.GetData(), 2048, 4, 1);
    double bl = ChannelRMS(surr_renderer.GetData(), 2048, 4, 2);
    double br = ChannelRMS(surr_renderer.GetData(), 2048, 4, 3);
    REQUIRE(fl > 0.0);
    REQUIRE(fl / (fl + fr + bl + br) == Approx(0.25).margin(0.01));
    ovh.Pause();

    // Multichannel stereo wave downmix through PositionalController should match mono wave amplitude
    SetStereo(false);
    Audio::internal::OfflineRenderer st_renderer(2048);
    auto mono_w   = MakeConstantWave(44100, 44100, 0.4f, {Audio::Channel::Mono});
    auto stereo_w = MakeConstantWave(44100, 44100, 0.4f, {Audio::Channel::FrontLeft, Audio::Channel::FrontRight});

    Audio::PositionalController pm(mono_w);
    pm.Move(Geometry::Point3D{0.f, 1.f, 0.f}).Play();
    st_renderer.Render(1024);
    st_renderer.Render(1024);
    double mono_out = ChannelRMS(st_renderer.GetData(), 1024, 2, 0);
    pm.Pause();

    Audio::PositionalController ps(stereo_w);
    ps.Move(Geometry::Point3D{0.f, 1.f, 0.f}).Play();
    st_renderer.Render(1024);
    st_renderer.Render(1024);
    double stereo_out = ChannelRMS(st_renderer.GetData(), 1024, 2, 0);
    REQUIRE(stereo_out == Approx(mono_out).epsilon(1e-3));
    ps.Pause();

    // Mono output device should render non-silent positional audio
    SetMono();
    Audio::internal::OfflineRenderer mono_renderer(2048);
    Audio::PositionalController pmono(mono_w);
    pmono.Move(Geometry::Point3D{0.f, 1.f, 0.f}).Play();
    mono_renderer.Render(1024);
    mono_renderer.Render(1024);
    REQUIRE(ChannelRMS(mono_renderer.GetData(), 1024, 1, 0) > 0.1);
}

TEST_CASE_METHOD(AudioTestFixture, "AudioStream integration with PositionalController", "[Audio][Stream]") {
    SetStereo(false, 44100);
    Audio::internal::OfflineRenderer renderer(4096);

    // Synthesize 2.5s 440Hz sine wave and export to an in-memory WAV stream
    auto src_wave = MakeSineWave(44100 * 5 / 2, 44100, 440.0, 0.8f);
    auto *ss = new std::stringstream(std::ios::in | std::ios::out | std::ios::binary);
    REQUIRE(src_wave.GetData().ExportWav(*ss, 16));
    ss->seekg(0);

    // Use small 1024-sample ring buffers so playback exercises multiple buffer rotations
    Multimedia::AudioStream stream(1024);
    REQUIRE(stream.StreamWav(*ss, true));

    // Place source at 34.029 m left-front (-24.06m, 24.06m, 0) -> 0.1s acoustic lag
    Audio::PositionalController pos(stream);
    pos.Move(Geometry::Point3D{-24.062f, 24.062f, 0.f});
    pos.Play();

    // Before FillBuffer(), initial seek is Pending -> renders silence without premature finish
    REQUIRE(renderer.Render(1024));
    REQUIRE(ChannelRMS(renderer.GetData(), 1024, 2, 0) == Approx(0.0).margin(1e-6));
    REQUIRE(pos.IsPlaying());
    REQUIRE_FALSE(pos.IsFinished());

    // Complete initial seek
    stream.FillBuffer();

    // First ~0.1s (4410 samples) after seek completes is acoustic propagation silence
    for(int i = 0; i < 4; i++) {
        REQUIRE(renderer.Render(1024)); // 4096 samples < 4410
        REQUIRE(ChannelRMS(renderer.GetData(), 1024, 2, 0) == Approx(0.0).margin(1e-6));
        stream.FillBuffer();
    }

    // Advance past 0.1s lag and move across multiple 1024-sample ring-buffer refills
    pos.Move(Geometry::Point3D{24.062f, 24.062f, 0.f}, 20.f, 0.f); // move toward front-right
    int non_zero_chunks = 0;
    for(int i = 0; i < 30; i++) {
        REQUIRE(renderer.Render(1024));
        stream.FillBuffer();
        stream.FillBuffer();
        double rms = ChannelRMS(renderer.GetData(), 1024, 2, 0) + ChannelRMS(renderer.GetData(), 1024, 2, 1);
        if(rms > 0.005)
            non_zero_chunks++;
    }
    REQUIRE(non_zero_chunks >= 25);

    // Mid-playback Seek() on positional AudioStream
    pos.Seek(1.5f);
    for(int i = 0; i < 4; i++)
        stream.FillBuffer();
    REQUIRE(renderer.Render(2048));
    REQUIRE(pos.GetCurrentTime() >= 1.5f);

    // Looping wrap across EOF -> sample 0
    pos.Seek(2.4f);
    pos.Loop();
    for(int i = 0; i < 4; i++)
        stream.FillBuffer();
    for(int i = 0; i < 12; i++) {
        REQUIRE(renderer.Render(1024));
        stream.FillBuffer();
        stream.FillBuffer();
    }
    REQUIRE(pos.IsPlaying());
    REQUIRE_FALSE(pos.IsFinished());

    // Play to natural completion and verify replay works cleanly
    pos.Play();
    pos.Move(Geometry::Point3D{0.f, 1.f, 0.f});
    pos.Seek(2.45f);
    for(int i = 0; i < 4; i++)
        stream.FillBuffer();
    for(int i = 0; i < 20 && pos.IsPlaying(); i++) {
        renderer.Render(1024);
        stream.FillBuffer();
    }
    REQUIRE(pos.IsFinished());

    // Replay from finished state
    pos.Play();
    for(int i = 0; i < 4; i++)
        stream.FillBuffer();
    REQUIRE(renderer.Render(2048));
    REQUIRE(pos.IsPlaying());
}

TEST_CASE_METHOD(AudioTestFixture, "Headphone AudioStream ring-buffer boundary continuity", "[Audio][Stream]") {
    SetStereo(true, 44100);
    Audio::internal::OfflineRenderer renderer(4096);

    auto const_wave = MakeConstantWave(44100 * 2, 44100, 1.0f);

    for(float sign : {1.f, -1.f}) {
        auto *ss = new std::stringstream(std::ios::in | std::ios::out | std::ios::binary);
        REQUIRE(const_wave.GetData().ExportWav(*ss, 16));
        ss->seekg(0);

        Multimedia::AudioStream hp_stream(1024);
        REQUIRE(hp_stream.StreamWav(*ss, true));

        Audio::PositionalController hp_pos(hp_stream);
        hp_pos.Move(Geometry::Point3D{5.f * sign, 0.f, 0.f});
        hp_pos.Play();

        for(int i = 0; i < 3; i++)
            hp_stream.FillBuffer();

        int rendered_frames = 0;
        for(int step = 0; step < 96; step++) {
            REQUIRE(renderer.Render(64));
            hp_stream.FillBuffer();
            hp_stream.FillBuffer();

            if(rendered_frames >= 2000) {
                const auto &buf = renderer.GetData();
                for(int f = 0; f < 64; f++) {
                    REQUIRE(buf[f * 2 + 0] > 0.05f);
                    REQUIRE(buf[f * 2 + 1] > 0.05f);
                }
            }
            rendered_frames += 64;
        }
    }
}

TEST_CASE_METHOD(AudioTestFixture, "Source destruction, mutation, move, and multithreaded teardown safety", "[Audio][Source]") {
    SetStereo(false, 44100);
    Audio::internal::OfflineRenderer renderer(4096);

    // 1. Active Wave destruction detaches controllers and PlayOnce safely
    {
        Audio::BasicController basic;
        Audio::PositionalController pos;
        {
            auto wave = MakeConstantWave(44100, 44100, 0.5f);
            basic.SetData(wave).Play();
            pos.SetData(wave).Move(Geometry::Point3D{0.f, 1.f, 0.f}).Play();
            Audio::PlayOnce(wave, 0.5f);
            Audio::PlayOnce(wave, Geometry::Point3D{0.f, 1.f, 0.f}, 0.5f);

            REQUIRE(renderer.Render(512));
            REQUIRE(ChannelRMS(renderer.GetData(), 512, 2, 0) > 0.1f);
            REQUIRE(basic.HasData());
            REQUIRE(basic.IsPlaying());
            REQUIRE(pos.HasData());
            REQUIRE(pos.IsPlaying());
        }

        REQUIRE_FALSE(basic.HasData());
        REQUIRE_FALSE(basic.IsPlaying());
        REQUIRE_FALSE(pos.HasData());
        REQUIRE_FALSE(pos.IsPlaying());

        REQUIRE(renderer.Render(512));
        REQUIRE(ChannelRMS(renderer.GetData(), 512, 2, 0) == Approx(0.f).margin(1e-6f));
        REQUIRE(ChannelRMS(renderer.GetData(), 512, 2, 1) == Approx(0.f).margin(1e-6f));
    }

    // 2. Wave move relocation, in-place mutation (Assume / SetSampleRate), and ReleaseData
    {
        auto w1 = MakeConstantWave(44100, 44100, 0.4f);
        Audio::BasicController basic(w1);
        Audio::PositionalController pos(w1);
        pos.Move(Geometry::Point3D{0.f, 1.f, 0.f});
        basic.Play();
        pos.Play();

        REQUIRE(renderer.Render(256));
        REQUIRE(ChannelRMS(renderer.GetData(), 256, 2, 0) > 0.05f);

        Multimedia::Wave w2(std::move(w1));
        REQUIRE(basic.HasData());
        REQUIRE(basic.IsPlaying());
        REQUIRE(pos.HasData());
        REQUIRE(pos.IsPlaying());
        REQUIRE(w1.GetSize() == 0);
        REQUIRE(w1.GetChannelCount() == 0);
        REQUIRE(w1.GetLength() == Approx(0.f));

        Multimedia::Wave w3;
        w3 = std::move(w2);
        REQUIRE(basic.HasData());
        REQUIRE(basic.IsPlaying());
        REQUIRE(pos.HasData());
        REQUIRE(pos.IsPlaying());

        REQUIRE(renderer.Render(256));
        REQUIRE(ChannelRMS(renderer.GetData(), 256, 2, 0) > 0.05f);

        w3.Assume(MakeConstantWave(44100, 44100, 0.6f).ReleaseData());
        w3.SetSampleRate(44100);
        REQUIRE(renderer.Render(256));
        REQUIRE(ChannelRMS(renderer.GetData(), 256, 2, 0) > 0.05f);

        Containers::Wave &released = w3.ReleaseData();
        delete &released;
        REQUIRE_FALSE(basic.HasData());
        REQUIRE_FALSE(pos.HasData());
        REQUIRE(renderer.Render(256));
        REQUIRE(ChannelRMS(renderer.GetData(), 256, 2, 0) == Approx(0.f).margin(1e-6f));
    }

    // 3. Active AudioStream move relocation and destruction
    {
        auto src_wave = MakeConstantWave(44100 * 2, 44100, 0.5f);
        auto *ss = new std::stringstream(std::ios::in | std::ios::out | std::ios::binary);
        REQUIRE(src_wave.GetData().ExportWav(*ss, 16));
        ss->seekg(0);

        Audio::PositionalController pos;
        pos.Move(Geometry::Point3D{0.f, 1.f, 0.f});

        {
            auto s1 = std::make_unique<Multimedia::AudioStream>(1024);
            REQUIRE(s1->StreamWav(*ss, true));
            pos.SetData(*s1).Play();

            for(int i = 0; i < 4; i++)
                s1->FillBuffer();
            REQUIRE(renderer.Render(512));
            REQUIRE(ChannelRMS(renderer.GetData(), 512, 2, 0) > 0.05f);

            auto s2 = std::make_unique<Multimedia::AudioStream>(std::move(*s1));
            s1.reset();
            REQUIRE(pos.HasData());
            REQUIRE(pos.IsPlaying());

            auto s3 = std::make_unique<Multimedia::AudioStream>(1024);
            *s3 = std::move(*s2);
            s2.reset();
            REQUIRE(pos.HasData());
            REQUIRE(pos.IsPlaying());

            s3->FillBuffer();
            REQUIRE(renderer.Render(512));
            REQUIRE(ChannelRMS(renderer.GetData(), 512, 2, 0) > 0.05f);

            s3.reset();
        }

        // Fire-and-forget PlayOnce with an AudioStream destroyed mid-playback
        {
            auto *ss_once = new std::stringstream(std::ios::in | std::ios::out | std::ios::binary);
            REQUIRE(src_wave.GetData().ExportWav(*ss_once, 16));
            ss_once->seekg(0);

            auto s_once = std::make_unique<Multimedia::AudioStream>(1024);
            REQUIRE(s_once->StreamWav(*ss_once, true));
            Audio::PlayOnce(*s_once, 0.4f);
            for(int i = 0; i < 4; i++)
                s_once->FillBuffer();
            REQUIRE(renderer.Render(512));
            s_once.reset();
        }

        REQUIRE_FALSE(pos.HasData());
        REQUIRE_FALSE(pos.IsPlaying());
        REQUIRE(renderer.Render(512));
        REQUIRE(ChannelRMS(renderer.GetData(), 512, 2, 0) == Approx(0.f).margin(1e-6f));
    }

    // 4. Multithreaded render + stream churn + create/move/seek/mutate/destroy stress
    {
        auto base_wave = MakeSineWave(44100, 44100, 440.0, 0.5f);
        std::stringstream wav_template(std::ios::in | std::ios::out | std::ios::binary);
        REQUIRE(base_wave.GetData().ExportWav(wav_template, 16));
        const std::string wav_bytes = wav_template.str();

        std::atomic<bool> stop{false};
        std::thread render_thread;
        std::thread stream_churn_thread;

        struct ThreadCleanup {
            std::atomic<bool> &stop;
            std::thread &render_thread;
            std::thread &stream_churn_thread;

            ~ThreadCleanup() {
                stop.store(true, std::memory_order_release);
                if(stream_churn_thread.joinable())
                    stream_churn_thread.join();
                if(render_thread.joinable())
                    render_thread.join();
            }
        } thread_cleanup{stop, render_thread, stream_churn_thread};

        render_thread = std::thread([&] {
            while(!stop.load(std::memory_order_acquire)) {
                renderer.Render(128);
            }
        });

        stream_churn_thread = std::thread([&] {
            for(int i = 0; i < 80 && !stop.load(std::memory_order_acquire); i++) {
                Multimedia::AudioStream st1(512);
                auto *mem = new std::stringstream(wav_bytes, std::ios::in | std::ios::binary);
                st1.StreamWav(*mem, true);
                st1.FillBuffer();
                Multimedia::AudioStream st2(std::move(st1));
                Multimedia::AudioStream st3(512);
                st3 = std::move(st2);
                st3.FillBuffer();
            }
        });

        for(int iter = 0; iter < 80; iter++) {
            auto w1 = MakeSineWave(8192, 44100, 330.0, 0.5f);
            Audio::BasicController basic(w1);
            Audio::PositionalController pos(w1);
            pos.Move(Geometry::Point3D{1.f, 1.f, 0.f});
            basic.Play();
            pos.Play();
            Audio::PlayOnce(w1, 0.4f);

            auto w2 = std::move(w1);
            REQUIRE(basic.HasData());
            REQUIRE(pos.HasData());

            w2.SetSampleRate(44100);
            Containers::Wave cw(4096, 44100, {Audio::Channel::Mono});
            for(unsigned long s = 0; s < 4096; s++)
                cw(s, 0) = 0.25f;
            w2.Assume(std::move(cw));

            auto *ss = new std::stringstream(wav_bytes, std::ios::in | std::ios::binary);
            auto st = std::make_unique<Multimedia::AudioStream>(512);
            REQUIRE(st->StreamWav(*ss, true));
            Audio::PositionalController st_pos(*st);
            st_pos.Play();
            st_pos.Seek(0.1f);
            st->FillBuffer();
            auto st_moved = std::make_unique<Multimedia::AudioStream>(std::move(*st));
            st.reset();
            st_moved->FillBuffer();
            st_moved.reset();
            REQUIRE_FALSE(st_pos.HasData());
        }

        stream_churn_thread.join();
        stop.store(true, std::memory_order_release);
        render_thread.join();

        REQUIRE(renderer.Render(256));
        REQUIRE(ChannelRMS(renderer.GetData(), 256, 2, 0) == Approx(0.f).margin(1e-6f));
    }
}
