#include "Gorgon/Graphics.h"
#include <Gorgon/Main.h>
#include <Gorgon/Scene.h>
#include <Gorgon/Scene/SimpleScene.h>
#include <Gorgon/Scene/UIScene.h>

#include <Gorgon/UI.h>
#include <Gorgon/UI/Organizers/Flow.h>
#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Checkbox.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Panel.h>
#include <Gorgon/Widgets/Registry.h>
#include <Gorgon/Widgets/Textbox.h>
#include <Gorgon/Input/Keyboard.h>

#include <cmath>
#include <sstream>
#include <string>

using namespace Gorgon;

enum Scenes : SceneID {
    SCENE_HUB,
    SCENE_FULL,
    SCENE_SIMPLE,
    SCENE_UI_CUSTOM,
    SCENE_OVERLAY,
    SCENE_CHAINED
};

class OverlayScene;

class HubScene : public UIScene {
public:
    explicit HubScene(SceneManager &manager, SceneID id, OverlayScene &overlay);

    virtual bool RequiresKeyInput() const override {
        return true;
    }

protected:
    virtual void activate() override {
        refreshStatus("Activated HubScene");
    }

    virtual void keyevent(Input::Key key, float state) override {
        std::ostringstream os;
        os << "Hub keyevent: " << Input::Keyboard::Keycodes::GetName(key) << " (" << state << ")";
        refreshStatus(os.str());

        if(key == Input::Keyboard::Keycodes::Escape && state > 0.f) {
            parent->Quit();
        }
    }

    virtual void resized(const Geometry::Size &newsize) override {
        std::ostringstream os;
        os << "Hub resized: " << newsize.Width << "x" << newsize.Height;
        refreshStatus(os.str());
    }

private:
    void refreshStatus(const std::string &event);

    OverlayScene &overlay;
    Widgets::Label guide;
    Widgets::Label status;
    std::string lastEvent = "Ready";
};

class FullScene : public Scene {
public:
    FullScene(SceneManager &manager, SceneID id, OverlayScene &overlay);

    virtual bool RequiresKeyInput() const override {
        return true;
    }

protected:
    virtual void activate() override {
        lastEvent = "FullScene activated";
    }

    virtual void doframe(unsigned int delta) override {
        phase += delta * 0.0025f;
        if(phase > 6.283185f)
            phase -= 6.283185f;
    }

    virtual void render() override {
        graphics.Clear();

        auto sz = graphics.GetCalculatedSize();
        if(sz.Width <= 0 || sz.Height <= 0)
            sz = parent->GetInteriorSize();

        // Dark blue backdrop below the top UI panel
        graphics.Draw({0.f, 0.f, (float)sz.Width, (float)sz.Height}, Graphics::RGBAf{0.08f, 0.12f, 0.20f, 1.f});

        // Animated block to make frozen vs. live overlay rendering obvious
        float trackW = std::max(100.f, (float)sz.Width - 160.f);
        float boxX = 40.f + (std::sin(phase) * 0.5f + 0.5f) * trackW;
        float boxY = std::max(280.f, (float)sz.Height * 0.58f);
        graphics.Draw({40.f, boxY + 20.f, (float)sz.Width - 40.f, boxY + 26.f}, Graphics::RGBAf{0.25f, 0.35f, 0.50f, 1.f});
        graphics.Draw({boxX, boxY, boxX + 80.f, boxY + 46.f}, Graphics::RGBAf{0.20f, 0.75f, 0.45f, 1.f});

        // Marker for last scene mouse click
        if(hasClick) {
            float cx = (float)lastClick.X;
            float cy = (float)lastClick.Y;
            graphics.Draw({cx - 10.f, cy - 10.f, cx + 10.f, cy + 10.f}, Graphics::RGBAf{0.95f, 0.35f, 0.25f, 0.9f});
        }

        auto font = Widgets::Registry::Active().Printer(Graphics::NamedFont::Normal);
        font.SetColor(Graphics::RGBAf{0.92f, 0.95f, 1.f, 1.f});
        std::ostringstream os;
        os << "FullScene (Scene : SceneBase) — Issue #50 Test Area\n"
           << "Click anywhere in this blue area (below the top panel) to test mouse pass-through.\n"
           << "UI clicks: " << uiClicks << " | Scene mouse clicks: " << mouseClicks
           << " (last: " << lastClick.X << ", " << lastClick.Y << ")\n"
           << "Keys: [H] Hub | [Esc] Pause Overlay | [F2] Shortcut | Box in inputbox tests key_preview\n"
           << "Last event: " << lastEvent;

        int textY = std::max(210, (int)(sz.Height * 0.40f));
        font.Print(graphics, os.str(), 24, textY, sz.Width - 48);
    }

    virtual void keyevent(Input::Key key, float state) override {
        std::ostringstream os;
        os << "keyevent: " << Input::Keyboard::Keycodes::GetName(key) << " (" << state << ")";
        lastEvent = os.str();

        if(state > 0.f) {
            if(key == Input::Keyboard::Keycodes::H) {
                parent->SwitchScene(SCENE_HUB);
            }
            else if(key == Input::Keyboard::Keycodes::Escape) {
                openOverlay();
            }
        }
    }

    virtual void resized(const Geometry::Size &newsize) override {
        std::ostringstream os;
        os << "FullScene resized: " << newsize.Width << "x" << newsize.Height;
        lastEvent = os.str();
    }

private:
    void openOverlay();

    OverlayScene &overlay;
    Widgets::Panel toppanel{Widgets::Registry::Panel_Regular};
    Widgets::Textbox inputbox;
    Widgets::Label panelStatus;

    float phase = 0.f;
    int uiClicks = 0;
    int mouseClicks = 0;
    bool hasClick = false;
    Geometry::Point lastClick{0, 0};
    std::string lastEvent = "Ready";
};

class SimpleTestScene : public SimpleScene {
public:
    SimpleTestScene(SceneManager &manager, SceneID id, OverlayScene &overlay) :
        SimpleScene(manager, id, true),
        overlay(overlay)
    {
        mouse.SetClick([this](Geometry::Point pt, Input::Mouse::Button) {
            mouseClicks++;
            lastClick = pt;
            hasClick = true;

            std::ostringstream os;
            os << "SimpleScene mouse click at (" << pt.X << ", " << pt.Y << ")";
            lastEvent = os.str();
        });
    }

    virtual bool RequiresKeyInput() const override {
        return true;
    }

protected:
    virtual void activate() override {
        lastEvent = "SimpleScene activated (no UI, no Shortcuts)";
    }

    virtual void doframe(unsigned int delta) override {
        phase += delta * 0.003f;
        if(phase > 6.283185f)
            phase -= 6.283185f;
    }

    virtual void render() override {
        graphics.Clear();

        auto sz = graphics.GetCalculatedSize();
        if(sz.Width <= 0 || sz.Height <= 0)
            sz = parent->GetInteriorSize();

        graphics.Draw({0.f, 0.f, (float)sz.Width, (float)sz.Height}, Graphics::RGBAf{0.14f, 0.10f, 0.18f, 1.f});

        float trackW = std::max(100.f, (float)sz.Width - 160.f);
        float boxX = 40.f + (std::cos(phase) * 0.5f + 0.5f) * trackW;
        float boxY = std::max(240.f, (float)sz.Height * 0.55f);
        graphics.Draw({boxX, boxY, boxX + 80.f, boxY + 46.f}, Graphics::RGBAf{0.85f, 0.55f, 0.20f, 1.f});

        if(hasClick) {
            float cx = (float)lastClick.X;
            float cy = (float)lastClick.Y;
            graphics.Draw({cx - 10.f, cy - 10.f, cx + 10.f, cy + 10.f}, Graphics::RGBAf{0.35f, 0.90f, 0.95f, 0.9f});
        }

        auto font = Widgets::Registry::Active().Printer(Graphics::NamedFont::Normal);
        font.SetColor(Graphics::RGBAf{1.f, 0.94f, 0.88f, 1.f});
        std::ostringstream os;
        os << "SimpleTestScene (SimpleScene : SceneBase) — No UI\n"
           << "Click anywhere to test raw Input::Layer mouse handling.\n"
           << "Mouse clicks: " << mouseClicks << " (last: " << lastClick.X << ", " << lastClick.Y << ")\n"
           << "Keys: [O] Open Frozen Overlay | [H / Esc] Back to Hub\n"
           << "Last event: " << lastEvent;

        font.Print(graphics, os.str(), 28, 36, sz.Width - 56);
    }

    virtual void keyevent(Input::Key key, float state) override {
        std::ostringstream os;
        os << "keyevent: " << Input::Keyboard::Keycodes::GetName(key) << " (" << state << ")";
        lastEvent = os.str();

        if(state > 0.f) {
            if(key == Input::Keyboard::Keycodes::H || key == Input::Keyboard::Keycodes::Escape) {
                parent->SwitchScene(SCENE_HUB);
            }
            else if(key == Input::Keyboard::Keycodes::O) {
                openOverlay();
            }
        }
    }

    virtual void resized(const Geometry::Size &newsize) override {
        std::ostringstream os;
        os << "SimpleScene resized: " << newsize.Width << "x" << newsize.Height;
        lastEvent = os.str();
    }

private:
    void openOverlay();

    OverlayScene &overlay;
    float phase = 0.f;
    int mouseClicks = 0;
    bool hasClick = false;
    Geometry::Point lastClick{0, 0};
    std::string lastEvent = "Ready";
};

class CustomUIScene : public UIScene {
public:
    CustomUIScene(SceneManager &manager, SceneID id) :
        UIScene(manager, id, Widgets::Registry::Panel_Regular)
    {
        // Override the default 100% size to verify UIScene panel sizing override
        ui.Resize(UI::Percent(64, 64));
        ui.Move(UI::Percent(18, 18));

        headerLabel.Text = "Custom UIScene (64% centered panel, AllowAll focus: Tab/Space works on buttons)";
        headerLabel.SetHeight(2);
        report.SetHeight(2);

        auto &org = ui.CreateOrganizer<UI::Organizers::Flow>();
        org << UI::Percentage(100) << headerLabel
            << UI::Organizers::Flow::Break
            << 9 << std::make_pair(std::string("Report UI Click"), [this]() {
                clicks++;
                std::ostringstream os;
                os << "Button clicked (total: " << clicks << ")";
                updateReport(os.str());
            })
            << 8 << checkbox
            << UI::Organizers::Flow::Break
            << 5 << "Input:" << 12 << textbox
            << UI::Organizers::Flow::Break
            << 9 << std::make_pair(std::string("Back to Hub"), [this]() {
                parent->SwitchScene(SCENE_HUB);
            })
            << UI::Organizers::Flow::Break
            << UI::Percentage(100) << report;

        checkbox.Text = "Toggle Check";
        checkbox.ChangedEvent.Register([this](bool checked) {
            updateReport(checked ? "Checkbox: ON" : "Checkbox: OFF");
        });

        textbox.ChangedEvent.Register([this](const std::string &val) {
            updateReport("Textbox changed: " + val);
        });

        Shortcuts.Set(Input::Keyboard::Keycodes::Escape, [this]() {
            parent->SwitchScene(SCENE_HUB);
        });

        updateReport("Ready (press Tab to focus buttons, Esc for Hub)");
    }

protected:
    virtual void render() override {
        background.Clear();
        auto sz = background.GetCalculatedSize();
        if(sz.Width <= 0 || sz.Height <= 0)
            sz = parent->GetInteriorSize();
        background.Draw({0.f, 0.f, (float)sz.Width, (float)sz.Height}, Graphics::RGBAf{0.07f, 0.16f, 0.14f, 1.f});
    }

private:
    void updateReport(const std::string &msg) {
        report.Text = "Event: " + msg;
    }

    Widgets::Checkbox checkbox;
    Widgets::Textbox textbox;
    Widgets::Label headerLabel;
    Widgets::Label report;
    int clicks = 0;
};

class OverlayScene : public UIScene {
public:
    OverlayScene(SceneManager &manager, SceneID id) :
        UIScene(manager, id, Widgets::Registry::Panel_Regular)
    {
        ui.Resize(UI::Percent(52, 54));
        ui.Move(UI::Percent(24, 23));

        instructionLabel.Text = "Click outside this panel: Mouse::Blocker should block underlying clicks.";
        instructionLabel.SetHeight(2);
        statusLabel.SetHeight(3);

        auto &org = ui.CreateOrganizer<UI::Organizers::Flow>();
        org << UI::Percentage(100) << "OverlayScene (UIScene) — Issue #53 Test"
            << UI::Organizers::Flow::Break
            << UI::Percentage(100) << instructionLabel
            << UI::Organizers::Flow::Break
            << 12 << std::make_pair(std::string("Toggle Underlying Render"), [this]() {
                if(!attached)
                    return;
                renderUnderlying = !renderUnderlying;
                RegisterUnderlyingScene(targetID, renderUnderlying, resizeUnderlying);
                refreshStatus("Toggled render");
            })
            << 12 << std::make_pair(std::string("Toggle Attach/Detach"), [this]() {
                if(attached) {
                    UnregisterUnderlyingScene(targetID);
                    attached = false;
                    refreshStatus("Detached underlying scene");
                }
                else {
                    RegisterUnderlyingScene(targetID, renderUnderlying, resizeUnderlying);
                    attached = true;
                    refreshStatus("Re-attached underlying scene");
                }
            })
            << UI::Organizers::Flow::Break
            << 12 << std::make_pair(std::string("Open Chained Overlay"), [this]() {
                parent->SwitchScene(SCENE_CHAINED);
            })
            << 12 << std::make_pair(std::string("Resume Underlying"), [this]() {
                parent->SwitchScene(targetID);
            })
            << UI::Organizers::Flow::Break
            << 10 << std::make_pair(std::string("Back to Hub"), [this]() {
                parent->SwitchScene(SCENE_HUB);
            })
            << UI::Organizers::Flow::Break
            << UI::Percentage(100) << statusLabel;

        Shortcuts.Set(Input::Keyboard::Keycodes::Escape, [this]() {
            parent->SwitchScene(targetID);
        });

        refreshStatus("Initialized");
    }

    void ConfigureUnderlying(SceneID target, bool render, bool resize) {
        if(targetID != NoSceneID && targetID != target) {
            UnregisterUnderlyingScene(targetID);
        }

        targetID = target;
        renderUnderlying = render;
        resizeUnderlying = resize;
        attached = true;
        RegisterUnderlyingScene(targetID, renderUnderlying, resizeUnderlying);
        refreshStatus("Configured underlying scene");
    }

protected:
    virtual void activate() override {
        refreshStatus("Overlay activated");
    }

    virtual void render() override {
        background.Clear();
        auto sz = background.GetCalculatedSize();
        if(sz.Width <= 0 || sz.Height <= 0)
            sz = parent->GetInteriorSize();
        // Semi-transparent tint so the underlying scene remains visible
        background.Draw({0.f, 0.f, (float)sz.Width, (float)sz.Height}, Graphics::RGBAf{0.f, 0.f, 0.f, 0.45f});
    }

    virtual void resized(const Geometry::Size &newsize) override {
        std::ostringstream os;
        os << "Overlay resized: " << newsize.Width << "x" << newsize.Height;
        refreshStatus(os.str());
    }

private:
    void refreshStatus(const std::string &action) {
        std::ostringstream os;
        os << "Target ID: " << targetID
           << " | Attached: " << (attached ? "YES" : "NO")
           << " | render=" << (renderUnderlying ? "true" : "false")
           << " | resize=" << (resizeUnderlying ? "true" : "false")
           << "\nLast: " << action;
        statusLabel.Text = os.str();
    }

    SceneID targetID = NoSceneID;
    bool renderUnderlying = false;
    bool resizeUnderlying = true;
    bool attached = false;
    Widgets::Label instructionLabel;
    Widgets::Label statusLabel;
};

class ChainedOverlayScene : public UIScene {
public:
    ChainedOverlayScene(SceneManager &manager, SceneID id) :
        UIScene(manager, id, Widgets::Registry::Panel_Regular)
    {
        RegisterUnderlyingScene(SCENE_OVERLAY, false, true);

        ui.Resize(UI::Percent(40, 32));
        ui.Move(UI::Percent(56, 62));

        auto &org = ui.CreateOrganizer<UI::Organizers::Flow>();
        org << UI::Percentage(100) << "ChainedOverlayScene (2-Deep)"
            << UI::Organizers::Flow::Break
            << UI::Percentage(100) << "Underlying: OverlayScene -> Full/Simple"
            << UI::Organizers::Flow::Break
            << 10 << std::make_pair(std::string("Close Top (Esc)"), [this]() {
                parent->SwitchScene(SCENE_OVERLAY);
            })
            << 9 << std::make_pair(std::string("Back to Hub"), [this]() {
                parent->SwitchScene(SCENE_HUB);
            });

        Shortcuts.Set(Input::Keyboard::Keycodes::Escape, [this]() {
            parent->SwitchScene(SCENE_OVERLAY);
        });
    }

protected:
    virtual void render() override {
        background.Clear();
        auto sz = background.GetCalculatedSize();
        if(sz.Width <= 0 || sz.Height <= 0)
            sz = parent->GetInteriorSize();
        background.Draw({0.f, 0.f, (float)sz.Width, (float)sz.Height}, Graphics::RGBAf{0.05f, 0.05f, 0.15f, 0.35f});
    }
};

HubScene::HubScene(SceneManager &manager, SceneID id, OverlayScene &overlay) :
    UIScene(manager, id, Widgets::Registry::Panel_Regular),
    overlay(overlay)
{
    guide.Text =
        "Scene System Manual Test Guide:\n"
        "1. Full Scene (#50): Click top panel vs. blue scene area below (mouse pass-through), type in inputbox (Strict focus + key_preview), press F2/Esc.\n"
        "2. SimpleScene: UI-less scene with graphics + mouse clicks + raw keyevent.\n"
        "3. UIScene (Custom): 64% panel override, AllowAll focus (Tab/Space), checkbox & textbox.\n"
        "4. Overlay Frozen / Live: Composites over FullScene; resize window or click outside panel to test Mouse::Blocker & dynamic attach/detach.\n"
        "5. Chained Overlay: 2-deep stack (Chained -> Overlay -> FullScene).";
    guide.SetHeight(6);
    status.SetHeight(2);
    auto &org = ui.CreateOrganizer<UI::Organizers::Flow>();
    org << UI::Percentage(100) << guide
        << UI::Organizers::Flow::Break
        << Graphics::TextAlignment::Center
        << 10 << std::make_pair(std::string("Full Scene (#50)"), [this]() {
            refreshStatus("Clicked: Full Scene");
            parent->SwitchScene(SCENE_FULL);
        })
        << 10 << std::make_pair(std::string("SimpleScene (No UI)"), [this]() {
            refreshStatus("Clicked: SimpleScene");
            parent->SwitchScene(SCENE_SIMPLE);
        })
        << 10 << std::make_pair(std::string("UIScene (Custom)"), [this]() {
            refreshStatus("Clicked: UIScene (Custom)");
            parent->SwitchScene(SCENE_UI_CUSTOM);
        })
        << 10 << std::make_pair(std::string("Overlay: Frozen"), [this]() {
            refreshStatus("Clicked: Overlay (Frozen)");
            this->overlay.ConfigureUnderlying(SCENE_FULL, false, true);
            parent->SwitchScene(SCENE_OVERLAY);
        })
        << 10 << std::make_pair(std::string("Overlay: Live Render"), [this]() {
            refreshStatus("Clicked: Overlay (Live Render)");
            this->overlay.ConfigureUnderlying(SCENE_FULL, true, true);
            parent->SwitchScene(SCENE_OVERLAY);
        })
        << 10 << std::make_pair(std::string("Chained Overlay"), [this]() {
            refreshStatus("Clicked: Chained Overlay");
            this->overlay.ConfigureUnderlying(SCENE_FULL, false, true);
            parent->SwitchScene(SCENE_CHAINED);
        })
        << UI::Organizers::Flow::Break
        << Graphics::TextAlignment::Center
        << 10 << std::make_pair(std::string("Quit (Esc)"), [this]() {
            parent->Quit();
        })
        << UI::Organizers::Flow::Break
        << UI::Percentage(100) << status;

    Shortcuts.Set(Input::Keyboard::Keycodes::F1, [this]() {
        refreshStatus("Shortcut F1 triggered in HubScene");
    });

    refreshStatus("Ready");
}

void HubScene::refreshStatus(const std::string &event) {
    lastEvent = event;
    status.Text = "Status: " + lastEvent + " | Press [F1] to test Shortcuts, [Esc] to quit.";
}

FullScene::FullScene(SceneManager &manager, SceneID id, OverlayScene &overlay) :
    Scene(manager, id),
    overlay(overlay)
{
    toppanel.Resize(UI::Percent(100, 32));
    toppanel.EnableScroll(false, false);
    ui.Add(toppanel);

    auto &org = toppanel.CreateOrganizer<UI::Organizers::Flow>();
    org << 9 << std::make_pair(std::string("UI Click Test"), [this]() {
            uiClicks++;
            lastEvent = "UI button clicked";
            panelStatus.Text = "UI clicks: " + std::to_string(uiClicks) + " (did not reach scene mouse)";
        })
        << 10 << inputbox
        << 9 << std::make_pair(std::string("Pause Overlay"), [this]() {
            lastEvent = "Opened Pause Overlay";
            openOverlay();
        })
        << 8 << std::make_pair(std::string("Back to Hub"), [this]() {
            parent->SwitchScene(SCENE_HUB);
        })
        << UI::Organizers::Flow::Break
        << UI::Percentage(100) << panelStatus;

    panelStatus.Text = "Top UI Panel (Strict focus: Tab does not focus buttons; inputbox captures keys)";
    panelStatus.SetHeight(2);

    mouse.SetClick([this](Geometry::Point pt, Input::Mouse::Button) {
        mouseClicks++;
        lastClick = pt;
        hasClick = true;

        std::ostringstream os;
        os << "Scene mouse click #" << mouseClicks << " at (" << pt.X << ", " << pt.Y << ")";
        lastEvent = os.str();
    });

    Shortcuts.Set(Input::Keyboard::Keycodes::F2, [this]() {
        lastEvent = "Shortcut F2 triggered in FullScene";
    });
}

void FullScene::openOverlay() {
    overlay.ConfigureUnderlying(SCENE_FULL, false, true);
    parent->SwitchScene(SCENE_OVERLAY);
}

void SimpleTestScene::openOverlay() {
    overlay.ConfigureUnderlying(SCENE_SIMPLE, false, true);
    parent->SwitchScene(SCENE_OVERLAY);
}

int main() {
    Gorgon::Initialize("scenetest");

    SceneManager wind({960, 680}, "Scene System Manual Test", true);
    UI::Initialize();

    auto &overlay = wind.NewScene<OverlayScene>(SCENE_OVERLAY);
    wind.NewScene<ChainedOverlayScene>(SCENE_CHAINED);
    wind.NewScene<HubScene>(SCENE_HUB, overlay);
    wind.NewScene<FullScene>(SCENE_FULL, overlay);
    wind.NewScene<SimpleTestScene>(SCENE_SIMPLE, overlay);
    wind.NewScene<CustomUIScene>(SCENE_UI_CUSTOM);

    wind.SwitchScene(SCENE_HUB);
    wind.Run();

    return 0;
}
