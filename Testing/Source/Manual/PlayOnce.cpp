#include <Gorgon/Main.h>
#include <Gorgon/Audio.h>
#include <Gorgon/Audio/Controllers.h>
#include <Gorgon/Audio/PositionalControllers.h>
#include <Gorgon/Audio/Environment.h>
#include <Gorgon/Containers/Wave.h>
#include <Gorgon/Multimedia/Wave.h>
#include <Gorgon/CGI.h>
#include <Gorgon/CGI/Circle.h>
#include <Gorgon/CGI/Line.h>
#include <Gorgon/Geometry/PointList.h>
#include <Gorgon/Graphics/Bitmap.h>
#include <Gorgon/Graphics/Layer.h>
#include <Gorgon/Input/Layer.h>
#include <Gorgon/Time.h>
#include <Gorgon/UI.h>
#include <Gorgon/UI/Organizers/Flow.h>
#include <Gorgon/UI/Window.h>
#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Layerbox.h>
#include <Gorgon/Widgets/Numberbox.h>
#include <Gorgon/Widgets/Panel.h>
#include <Gorgon/Widgets/Registry.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <vector>

using namespace Gorgon;
using namespace Gorgon::UI::literals;

namespace {

    struct VisualPulse {
        Geometry::Point3D loc;
        bool positional = true;
        float age = 0.f;
        float duration = 2.f;
    };

    void BuildSineWave(Multimedia::Wave &target, float frequency, unsigned rate) {
        constexpr float duration = 2.0f;
        constexpr float fade_sec = 0.01f;
        unsigned long samples = static_cast<unsigned long>(duration * rate);
        unsigned long fade_samples = static_cast<unsigned long>(fade_sec * rate);

        Containers::Wave cw(samples, rate, {Audio::Channel::Mono});
        for(unsigned long i = 0; i < samples; i++) {
            float env = 1.f;
            if(i < fade_samples)
                env = float(i) / float(fade_samples);
            else if(i + fade_samples > samples)
                env = float(samples - i) / float(fade_samples);

            double phase = 2.0 * PI * double(frequency) * double(i) / double(rate);
            cw(i, 0) = env * float(std::sin(phase));
        }
        target.Assume(std::move(cw));
    }

}

int main() {
    Gorgon::Initialize("playonce");

    Audio::Log.InitializeConsole();

    UI::Window window({900, 700}, "PlayOnce Interactive Test");
    UI::Initialize();

    Widgets::Panel mainPanel(Widgets::Registry::Panel_Fullscreen);
    UI::Organizers::Flow org;
    mainPanel.AttachOrganizer(org);
    mainPanel.EnableScroll(false, false);

    Widgets::Numberbox freqbox;
    Widgets::Numberbox volbox;
    Widgets::Button    playnonpos("Play Without Position");
    Widgets::Label     statuslabel("Click anywhere on the map to play a 2s positional sine wave.");

    freqbox = 440.f;
    volbox  = 0.5f;

    Widgets::Layerbox maplayerbox{Widgets::Registry::Layerbox_Regular};
    Graphics::Layer   mapgfx;
    Input::Layer      mapinput;
    maplayerbox.GetLayer().Add(mapgfx);
    maplayerbox.GetLayer().Add(mapinput);
    maplayerbox.SetHeight(16_u);

    org << 2.5_u << "Freq (Hz)" << 3.5_u << freqbox
        << 2.5_u << "Volume"    << 3.0_u << volbox
        << 7.5_u << playnonpos
        << 9.0_u << "Click map for positional PlayOnce"
        << org.Break
        << 28 << maplayerbox
        << org.Break
        << 28 << statuslabel;

    window.Add(mainPanel);
    mainPanel.ResizeInterior({28, 18});
    window.Resize(mainPanel.GetCurrentSize());

    unsigned rate = (Audio::Current.IsValid() && Audio::Current.GetSampleRate() > 0)
        ? Audio::Current.GetSampleRate()
        : 44100;

    Multimedia::Wave sineWave;
    float currentFreq = 440.f;
    BuildSineWave(sineWave, currentFreq, rate);

    freqbox.ChangedEvent.Register([&] {
        float f = std::clamp((float)freqbox, 50.f, 4000.f);
        if(std::abs(f - currentFreq) > 0.5f) {
            currentFreq = f;
            BuildSineWave(sineWave, currentFreq, rate);
        }
    });

    std::vector<VisualPulse> pulses;
    constexpr float pixels_per_meter = 22.f;

    auto resize_map_bitmap = [&](Graphics::Bitmap &bmp) {
        auto sz = maplayerbox.GetLayer().GetSize();
        int bw = std::max(1, sz.Width);
        int bh = std::max(1, sz.Height);
        if(bmp.GetWidth() != bw || bmp.GetHeight() != bh)
            bmp.Resize(bw, bh, Graphics::ColorMode::RGBA);
    };

    Graphics::Bitmap mapbmp(1, 1, Graphics::ColorMode::RGBA);
    resize_map_bitmap(mapbmp);

    playnonpos.ClickEvent.Register([&] {
        float vol = std::clamp((float)volbox, 0.f, 2.f);
        Audio::PlayOnce(sineWave, vol);
        pulses.push_back({{0.f, 0.f, 0.f}, false, 0.f, 2.f});

        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2)
           << "Triggered non-positional PlayOnce (" << currentFreq << " Hz, vol " << vol << ")";
        statuslabel.Text = ss.str();
    });

    mapinput.SetClick(std::function<void(Geometry::Point)>([&](Geometry::Point pt) {
        auto sz = maplayerbox.GetLayer().GetSize();
        float wx = (float(pt.X) - sz.Width  * 0.5f) / pixels_per_meter;
        float wy = (sz.Height * 0.5f - float(pt.Y)) / pixels_per_meter;
        float vol = std::clamp((float)volbox, 0.f, 2.f);

        Geometry::Point3D loc{wx, wy, 0.f};
        Audio::PlayOnce(sineWave, loc, vol);
        pulses.push_back({loc, true, 0.f, 2.f});

        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2)
           << "Triggered positional PlayOnce at (" << wx << ", " << wy << ", 0.00) m ("
           << currentFreq << " Hz, vol " << vol << ")";
        statuslabel.Text = ss.str();
    }));

    BeforeFrameEvent.Register([&] {
        float dt = Time::DeltaTime() / 1000.f;
        for(auto &p : pulses)
            p.age += dt;
        pulses.erase(
            std::remove_if(pulses.begin(), pulses.end(), [](const VisualPulse &p) { return p.age >= p.duration; }),
            pulses.end()
        );

        resize_map_bitmap(mapbmp);
        int bw = mapbmp.GetWidth();
        int bh = mapbmp.GetHeight();

        Graphics::RGBA bg = Graphics::RGBAf(0.1f, 0.11f, 0.14f, 1.f);
        mapbmp.ForAllPixels([&](int x, int y) { mapbmp.SetRGBAAt(x, y, bg); });

        Geometry::Pointf center(bw * 0.5f, bh * 0.5f);

        // 5m distance rings
        for(int r = 5; r <= 25; r += 5) {
            CGI::Circle<2>(mapbmp, center, r * pixels_per_meter, 1.f,
                           CGI::SolidFill<>(Graphics::RGBAf(1.f, 1.f, 1.f, 0.12f)));
        }

        // Listener marker + forward (+Y) arrow
        CGI::Circle<2>(mapbmp, center, 6.f, CGI::SolidFill<>(Graphics::RGBAf(0.35f, 0.85f, 1.f, 1.f)));
        {
            Geometry::PointList<> pl;
            pl.Push(center);
            pl.Push(Geometry::Pointf(center.X, center.Y - 18.f));
            CGI::DrawLines<2>(mapbmp, pl, 2.f, CGI::SolidFill<>(Graphics::RGBAf(1.f, 1.f, 1.f, 0.9f)));
        }

        // Active PlayOnce markers
        for(const auto &p : pulses) {
            float alpha = std::clamp(1.f - p.age / p.duration, 0.f, 1.f);
            Geometry::Pointf pt(center.X + p.loc.X * pixels_per_meter, center.Y - p.loc.Y * pixels_per_meter);

            if(p.positional) {
                CGI::Circle<2>(mapbmp, pt, 5.f, CGI::SolidFill<>(Graphics::RGBAf(1.f, 0.7f, 0.25f, alpha)));
                CGI::Circle<2>(mapbmp, pt, 8.f + p.age * 30.f, 1.5f,
                               CGI::SolidFill<>(Graphics::RGBAf(1.f, 0.7f, 0.25f, alpha * 0.7f)));
            }
            else {
                CGI::Circle<2>(mapbmp, center, 10.f + p.age * 45.f, 2.f,
                               CGI::SolidFill<>(Graphics::RGBAf(0.4f, 1.f, 0.55f, alpha * 0.85f)));
            }
        }

        mapbmp.Prepare();
        mapgfx.Clear();
        mapbmp.Draw(mapgfx, 0, 0);
    });

    window.ClosingEvent.Register([&](bool &allow) {
        allow = true;
        window.Quit();
    });

    window.KeyEvent.Register([&](Input::Key key, bool state) {
        if(!state && key == Input::Keyboard::Keycodes::Escape) {
            window.Quit();
            return true;
        }
        return false;
    });

    window.Run();

    return 0;
}
