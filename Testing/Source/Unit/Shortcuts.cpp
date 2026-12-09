#define CATCH_CONFIG_MAIN

#define WINDOWS_LEAN_AND_MEAN

#include <catch2/catch_test_macros.hpp>

#undef TEST

#include <Gorgon/Main.h>
#include <Gorgon/Window.h>
#include <Gorgon/Scene.h>
#include <Gorgon/Input/Shortcuts.h>
#include <Gorgon/Input/Keyboard.h>
#ifdef GORGON_RGB_SUPPORT
#include <Gorgon/Devices/RGB.h>
#endif
#include <Gorgon/UI.h>

#include <cstdlib>

#if defined(LINUX)
#include <Gorgon/WindowManager/X11/X11.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
constexpr int X11_KeyPress = KeyPress;
constexpr int X11_KeyRelease = KeyRelease;
constexpr int X11_FocusIn = FocusIn;
constexpr int X11_MappingNotify = MappingNotify;
#undef KeyPress
#undef KeyRelease
#undef FocusIn
#undef FocusOut
static int suppressXError(Display *, XErrorEvent *) { return 0; }
#endif

using namespace Gorgon;
using namespace Gorgon::Input;

namespace Keycodes = Keyboard::Keycodes;

class ActionTarget {
public:
    int void_calls = 0;
    int key_calls = 0;
    Key last_key = 0;

    void OnSave() {
        void_calls++;
    }

    void OnKey(Key k) {
        key_calls++;
        last_key = k;
    }
};

TEST_CASE("Basic Registration and Invocation", "[Shortcuts]") {
    Shortcuts shortcuts;

    int no_arg_called = 0;
    int key_arg_called = 0;
    Key last_key = 0;
    int key_mod_called = 0;
    Keyboard::Modifier last_mod = Keyboard::Modifier::None;

    // Register lambda taking void
    shortcuts.Set(Keycodes::S, Keyboard::Modifier::Ctrl, [&]() {
        no_arg_called++;
    }, Graphics::RGBA(0, 255, 0, 255));

    // Register lambda taking Key
    shortcuts.Set(Keycodes::O, Keyboard::Modifier::Ctrl, [&](Key k) {
        key_arg_called++;
        last_key = k;
    });

    // Register lambda taking Key and Modifier
    shortcuts.Set(Keycodes::F, Keyboard::Modifier::ShiftCtrl, [&](Key k, Keyboard::Modifier m) {
        key_mod_called++;
        last_key = k;
        last_mod = m;
    });

    REQUIRE(shortcuts.Has(Keycodes::S, Keyboard::Modifier::Ctrl));
    REQUIRE(shortcuts.Has(Keycodes::O, Keyboard::Modifier::Ctrl));
    REQUIRE(shortcuts.Has(Keycodes::F, Keyboard::Modifier::ShiftCtrl));
    REQUIRE_FALSE(shortcuts.Has(Keycodes::S, Keyboard::Modifier::None));
    REQUIRE_FALSE(shortcuts.Has(Keycodes::A));

    // Simulate key press without modifiers -> should NOT fire
    Keyboard::CurrentModifier = Keyboard::Modifier::None;
    shortcuts.HandleKey(Keycodes::S, 1.0f);
    REQUIRE(no_arg_called == 0);

    // Simulate key release -> should NOT fire
    Keyboard::CurrentModifier = Keyboard::Modifier::Ctrl;
    shortcuts.HandleKey(Keycodes::S, 0.0f);
    REQUIRE(no_arg_called == 0);

    // Simulate key press with Ctrl -> should fire!
    Keyboard::CurrentModifier = Keyboard::Modifier::Ctrl;
    shortcuts.HandleKey(Keycodes::S, 1.0f);
    REQUIRE(no_arg_called == 1);

    // Simulate Keycodes::O with Ctrl
    shortcuts.HandleKey(Keycodes::O, 1.0f);
    REQUIRE(key_arg_called == 1);
    REQUIRE(last_key == Keycodes::O);

    // Simulate Keycodes::F with Ctrl -> should NOT fire (requires ShiftCtrl)
    shortcuts.HandleKey(Keycodes::F, 1.0f);
    REQUIRE(key_mod_called == 0);

    // Simulate Keycodes::F with ShiftCtrl -> should fire!
    Keyboard::CurrentModifier = Keyboard::Modifier::ShiftCtrl;
    shortcuts.HandleKey(Keycodes::F, 1.0f);
    REQUIRE(key_mod_called == 1);
    REQUIRE(last_key == Keycodes::F);
    REQUIRE((last_mod & Keyboard::Modifier::Ctrl));
    REQUIRE((last_mod & Keyboard::Modifier::Shift));

    // Reset single shortcut
    shortcuts.Reset(Keycodes::S, Keyboard::Modifier::Ctrl);
    REQUIRE_FALSE(shortcuts.Has(Keycodes::S, Keyboard::Modifier::Ctrl));
    Keyboard::CurrentModifier = Keyboard::Modifier::Ctrl;
    shortcuts.HandleKey(Keycodes::S, 1.0f);
    REQUIRE(no_arg_called == 1); // unchanged

    // Clear all
    shortcuts.Clear();
    REQUIRE_FALSE(shortcuts.Has(Keycodes::O, Keyboard::Modifier::Ctrl));
    REQUIRE_FALSE(shortcuts.Has(Keycodes::F, Keyboard::Modifier::ShiftCtrl));

    Keyboard::CurrentModifier = Keyboard::Modifier::None;
}

TEST_CASE("Member Function Registration", "[Shortcuts]") {
    Shortcuts shortcuts;
    ActionTarget target;

    shortcuts.Set(Keycodes::S, Keyboard::Modifier::Ctrl, &target, &ActionTarget::OnSave);
    shortcuts.Set(Keycodes::X, Keyboard::Modifier::Alt, target, &ActionTarget::OnKey);

    REQUIRE(shortcuts.Has(Keycodes::S, Keyboard::Modifier::Ctrl));
    REQUIRE(shortcuts.Has(Keycodes::X, Keyboard::Modifier::Alt));

    Keyboard::CurrentModifier = Keyboard::Modifier::Ctrl;
    shortcuts.HandleKey(Keycodes::S, 1.0f);
    REQUIRE(target.void_calls == 1);

    Keyboard::CurrentModifier = Keyboard::Modifier::Alt;
    shortcuts.HandleKey(Keycodes::X, 1.0f);
    REQUIRE(target.key_calls == 1);
    REQUIRE(target.last_key == Keycodes::X);

    Keyboard::CurrentModifier = Keyboard::Modifier::None;
}

TEST_CASE("Colors and Highlight Modes", "[Shortcuts]") {
    Shortcuts shortcuts;

    shortcuts.Set(Keycodes::W, Graphics::RGBA(255, 0, 0, 255));
    REQUIRE(shortcuts.Has(Keycodes::W));

    shortcuts.SetColor(Keycodes::W, Keyboard::Modifier::None, Graphics::RGBA(0, 0, 255, 255));

    shortcuts.SetModifierKeyColor(Graphics::RGBA(100, 200, 255, 255));
    REQUIRE(shortcuts.GetModifierKeyColor() == Graphics::RGBA(100, 200, 255, 255));

    shortcuts.SetHighlightMode(ModifierHighlightMode::RegularKeys);
    REQUIRE(shortcuts.GetHighlightMode() == ModifierHighlightMode::RegularKeys);

    shortcuts.SetHighlightMode(ModifierHighlightMode::Disabled);
    REQUIRE(shortcuts.GetHighlightMode() == ModifierHighlightMode::Disabled);
}

TEST_CASE("Enabled Toggle", "[Shortcuts]") {
    Shortcuts shortcuts;
    int count = 0;
    shortcuts.Set(Keycodes::Space, [&]() { count++; });

    REQUIRE(shortcuts.IsEnabled());
    shortcuts.HandleKey(Keycodes::Space, 1.0f);
    REQUIRE(count == 1);

    shortcuts.SetEnabled(false);
    REQUIRE_FALSE(shortcuts.IsEnabled());
    shortcuts.HandleKey(Keycodes::Space, 1.0f);
    REQUIRE(count == 1); // Not called

    shortcuts.SetEnabled(true);
    shortcuts.HandleKey(Keycodes::Space, 1.0f);
    REQUIRE(count == 2);
}

#ifdef GORGON_RGB_SUPPORT
TEST_CASE("RGB SetActionKeys and ClearActionKeys API", "[Shortcuts][RGB]") {
    std::vector<Devices::RGB::internal::ShortcutBinding> bindings;
    Devices::RGB::internal::ShortcutBinding b1;
    b1.key = Keycodes::S;
    b1.modifier = Keyboard::Modifier::Ctrl;
    b1.color = Graphics::RGBA(0, 255, 0, 255);
    bindings.push_back(b1);

    // Global layer action keys (safe even when disconnected)
    Devices::RGB::SetActionKeys(bindings, ModifierHighlightMode::ActiveModifiers);
    Devices::RGB::ClearActionKeys();

    // Context layer action keys
    Animation::Governor test_gov;
    test_gov.RGB.SetActionKeys(bindings, ModifierHighlightMode::RegularKeys);
    test_gov.RGB.ClearActionKeys();
}
#endif

class TestScene : public Gorgon::Scene {
public:
    int scene_action_count = 0;

    TestScene(Gorgon::SceneManager &parent, SceneID id) : Scene(parent, id) {
        Shortcuts.Set(Keycodes::P, [&]() {
            scene_action_count++;
        });
    }

    bool RequiresKeyInput() const override { return true; }
    void doframe(unsigned int) override { }
    void render() override { }
};

static void ensureGorgonInitialized() {
    static bool initialized = false;
    if(!initialized) {
#if defined(LINUX)
        XSetErrorHandler(&suppressXError);
#endif
        Initialize("ShortcutsWindowTest");
        UI::Initialize();
        initialized = true;
    }
}

TEST_CASE("Window and Scene Scoping", "[Shortcuts]") {
    ensureGorgonInitialized();

    SceneManager manager({200, 200}, "ShortcutsManager");

    int window_action_count = 0;
    int preview_broadcast_count = 0;

    // Window-level shortcut
    manager.Shortcuts.Set(Keycodes::S, Keyboard::Modifier::Ctrl, [&]() {
        window_action_count++;
    });

    // Preview event broadcast check (must be non-blocking)
    manager.KeyPreviewEvent.Register([&](Key k, float state) {
        if(k == Keycodes::S && state > 0.0f)
            preview_broadcast_count++;
    });

    // Simulate key preview on manager
    Keyboard::CurrentModifier = Keyboard::Modifier::Ctrl;
    manager.KeyPreviewEvent(Keycodes::S, 1.0f);
    REQUIRE(window_action_count == 1);
    REQUIRE(preview_broadcast_count == 1);

    // Register a scene
    manager.NewScene<TestScene>(1);
    auto &scene = dynamic_cast<TestScene&>(manager.GetScene(1));
    REQUIRE(scene.scene_action_count == 0);

    // Fire Key::P before scene is activated -> scene shortcut should NOT fire
    Keyboard::CurrentModifier = Keyboard::Modifier::None;
    manager.KeyPreviewEvent(Keycodes::P, 1.0f);
    REQUIRE(scene.scene_action_count == 0);

    // Activate the scene
    manager.SwitchScene(1);

    // Fire Key::P while scene is active -> scene shortcut SHOULD fire!
    manager.KeyPreviewEvent(Keycodes::P, 1.0f);
    REQUIRE(scene.scene_action_count == 1);

    // Window-level shortcut should also still fire while scene is active
    Keyboard::CurrentModifier = Keyboard::Modifier::Ctrl;
    manager.KeyPreviewEvent(Keycodes::S, 1.0f);
    REQUIRE(window_action_count == 2);

    // Deactivate the scene
    manager.SwitchScene(NoSceneID);

    // Fire Key::P after deactivation -> scene shortcut should NOT fire!
    Keyboard::CurrentModifier = Keyboard::Modifier::None;
    manager.KeyPreviewEvent(Keycodes::P, 1.0f);
    REQUIRE(scene.scene_action_count == 1); // Still 1

    Keyboard::CurrentModifier = Keyboard::Modifier::None;
}

#ifdef GORGON_RGB_SUPPORT
TEST_CASE("RGB Suspend, Resume and StateSnapshot APIs", "[RGB]") {
    // Test calling Suspend() before initialization (startup disabled mode)
    Devices::RGB::Shutdown(true);
    REQUIRE_FALSE(Devices::RGB::IsSuspended());

    Devices::RGB::Suspend();
    REQUIRE(Devices::RGB::IsSuspended());

    // Calls while suspended should work in memory without modifying physical hardware
    Devices::RGB::SetKeyColor(Keycodes::W, Graphics::RGBA(255, 0, 0, 255));
    auto prog = Devices::RGB::CreateProgressbar(Devices::RGB::KeyGroup::ProgressBarTargets::NumberRow);
    prog.SetProgressRatio(0.65f);
    REQUIRE(prog.GetProgressRatio() == 0.65f);
    REQUIRE(Devices::RGB::IsSuspended());

    if(auto kb = Devices::RGB::GetPrimaryKeyboard()) {
        REQUIRE(kb->GetKeyColor(Keycodes::W) == Graphics::RGBA(255, 0, 0, 255));
    }

    auto snapshot = Devices::RGB::CaptureState();
    Devices::RGB::RestoreState(snapshot);
    Devices::RGB::RestoreAll();

    Devices::RGB::Resume();
    REQUIRE_FALSE(Devices::RGB::IsSuspended());

    // Context methods
    auto ctx = Devices::RGB::GlobalContext();
    REQUIRE_FALSE(ctx.IsSuspended());
    ctx.Suspend();
    REQUIRE(ctx.IsSuspended());
    ctx.Resume();
    REQUIRE_FALSE(ctx.IsSuspended());
}

TEST_CASE("RGB Key Availability Queries", "[RGB]") {
    if(auto kb = Devices::RGB::GetPrimaryKeyboard()) {
        REQUIRE(Devices::RGB::HasKey(Keycodes::Space));
        REQUIRE(Devices::RGB::HasKey("Space"));
        REQUIRE(kb->HasKey(Keycodes::Space));
        REQUIRE(kb->HasKey("Space"));
        REQUIRE_FALSE(kb->GetKeys().empty());

        auto keys = Devices::RGB::GetKeys();
        REQUIRE_FALSE(keys.empty());

        // Context methods
        auto ctx = Devices::RGB::GlobalContext();
        REQUIRE(ctx.HasKey(Keycodes::Space));
        REQUIRE(ctx.HasKey("Space"));
        REQUIRE_FALSE(ctx.GetKeys().empty());

        // Non-existent key
        REQUIRE_FALSE(Devices::RGB::HasKey(0x7fffffff));
        REQUIRE_FALSE(Devices::RGB::HasKey("NonExistentKey_XYZ_123"));
    } else {
        REQUIRE_FALSE(Devices::RGB::HasKey(Keycodes::Space));
        REQUIRE_FALSE(Devices::RGB::HasKey("Space"));
        REQUIRE(Devices::RGB::GetKeys().empty());

        auto ctx = Devices::RGB::GlobalContext();
        REQUIRE_FALSE(ctx.HasKey(Keycodes::Space));
        REQUIRE_FALSE(ctx.HasKey("Space"));
        REQUIRE(ctx.GetKeys().empty());
    }
}

TEST_CASE("RGB Multi-Zone and Mode Settings", "[RGB]") {
    if(Devices::RGB::GetDevices().empty()) {
        SUCCEED("No OpenRGB server or physical devices available; skipping hardware checks.");
        return;
    }

    auto all_zones = Devices::RGB::GetAllZones();
    auto strip_zones = Devices::RGB::GetStripZones();
    auto single_zones = Devices::RGB::GetSingleLEDZones();

    for(const auto &z : strip_zones) {
        REQUIRE(z.GetType() == Devices::RGB::ZoneType::Linear);
    }

    for(const auto &z : single_zones) {
        REQUIRE(z.GetType() == Devices::RGB::ZoneType::Single);
    }

    for(auto dev : Devices::RGB::GetDevices()) {
        auto dev_linear = dev.GetLinearZones();
        auto dev_single = dev.GetSingleZones();
        auto dev_matrix = dev.GetMatrixZones();

        for(const auto &z : dev_linear) {
            REQUIRE(z.GetType() == Devices::RGB::ZoneType::Linear);
        }
        for(const auto &z : dev_single) {
            REQUIRE(z.GetType() == Devices::RGB::ZoneType::Single);
        }
        for(const auto &z : dev_matrix) {
            REQUIRE(z.GetType() == Devices::RGB::ZoneType::Matrix);
        }

        REQUIRE(dev.HasZoneType(Devices::RGB::ZoneType::Linear) == !dev_linear.empty());
        REQUIRE(dev.HasZoneType(Devices::RGB::ZoneType::Single) == !dev_single.empty());
        REQUIRE(dev.HasZoneType(Devices::RGB::ZoneType::Matrix) == !dev_matrix.empty());

        // Mode speed tests
        if(dev.SupportsModeSpeed()) {
            unsigned orig_speed = dev.GetModeSpeed();
            unsigned s1 = dev.GetModeMinSpeed();
            unsigned s2 = dev.GetModeMaxSpeed();
            auto [low_s, high_s] = std::minmax(s1, s2);

            unsigned test_speed = (low_s + high_s) / 2;
            dev.SetModeSpeed(test_speed);
            REQUIRE(dev.GetModeSpeed() == test_speed);

            dev.SetModeSpeed(orig_speed);
            REQUIRE(dev.GetModeSpeed() == orig_speed);
        }

        // Mode brightness tests
        if(dev.SupportsModeBrightness()) {
            unsigned orig_b = dev.GetModeBrightness();
            unsigned b1 = dev.GetModeMinBrightness();
            unsigned b2 = dev.GetModeMaxBrightness();
            auto [low_b, high_b] = std::minmax(b1, b2);

            unsigned test_b = (low_b + high_b) / 2;
            dev.SetModeBrightness(test_b);
            REQUIRE(dev.GetModeBrightness() == test_b);

            dev.SetModeBrightness(orig_b);
            REQUIRE(dev.GetModeBrightness() == orig_b);
        }

        // Mode direction tests
        if(dev.SupportsModeDirection()) {
            auto orig_dir = dev.GetModeDirection();
            if(dev.SupportsModeDirectionLR()) {
                dev.SetModeDirection(Devices::RGB::ModeDirection::Right);
                REQUIRE(dev.GetModeDirection() == Devices::RGB::ModeDirection::Right);
            }
            dev.SetModeDirection(orig_dir);
            REQUIRE(dev.GetModeDirection() == orig_dir);
        }
    }

    // Full snapshot state capture and restore test
    auto snap = Devices::RGB::CaptureState();
    REQUIRE_FALSE(snap.devices.empty());

    // Restore snapshot
    Devices::RGB::RestoreState(snap);
    Devices::RGB::RestoreAll();
}

TEST_CASE("RGB Capabilities and Backend Configuration", "[RGB]") {
    using Cap = Devices::RGB::Capability;

#ifdef GORGON_RGB_OPENRGB
    Devices::RGB::OpenRGB::SetServerSettings("127.0.0.1", 6742);
    Devices::RGB::OpenRGB::SetEnabled(true);
    REQUIRE(Devices::RGB::OpenRGB::IsEnabled());

    const Cap all_openrgb_caps[] = {
        Cap::DeviceEnumeration,
        Cap::DeviceRescan,
        Cap::PerLEDControl,
        Cap::PerKeyControl,
        Cap::Zones,
        Cap::Matrix2D,
        Cap::HardwareModes,
        Cap::ModeColor,
        Cap::ModeSpeed,
        Cap::ModeBrightness,
        Cap::ModeDirection,
        Cap::StateReadback,
        Cap::HardwareRestore,
        Cap::SuspendResume,
        Cap::RemoteConnection
    };

    for(Cap c : all_openrgb_caps) {
        REQUIRE(Devices::RGB::HasCapability(c));
        REQUIRE(Devices::RGB::GlobalContext().HasCapability(c));
        REQUIRE(Devices::RGB::OpenRGB::HasCapability(c));
    }

    Cap combined = Cap::PerLEDControl | Cap::Matrix2D | Cap::HardwareModes | Cap::RemoteConnection;
    REQUIRE(Devices::RGB::HasCapability(combined));
    REQUIRE(Devices::RGB::GlobalContext().HasCapability(combined));
    REQUIRE(Devices::RGB::OpenRGB::HasCapability(combined));
    REQUIRE(Devices::RGB::GetCapabilities() == Devices::RGB::OpenRGB::GetCapabilities());

    auto backends = Devices::RGB::GetActiveBackends();
    REQUIRE(backends.size() == 1);
    REQUIRE(backends[0] == "OpenRGB");
    REQUIRE(Devices::RGB::GlobalContext().GetActiveBackends() == backends);

    for(const auto &dev : Devices::RGB::GetDevices()) {
        REQUIRE(dev.GetBackendName() == "OpenRGB");
        REQUIRE(dev.HasCapability(Cap::PerLEDControl));
        REQUIRE(dev.GetCapabilities() == Devices::RGB::OpenRGB::GetCapabilities());
    }

    // Disabling the OpenRGB backend clears active backends and global capabilities
    Devices::RGB::OpenRGB::SetEnabled(false);
    REQUIRE_FALSE(Devices::RGB::OpenRGB::IsEnabled());
    REQUIRE(Devices::RGB::GetActiveBackends().empty());
    REQUIRE(Devices::RGB::GetCapabilities() == Cap::None);
    REQUIRE_FALSE(Devices::RGB::HasCapability(Cap::PerLEDControl));
    REQUIRE(Devices::RGB::OpenRGB::HasCapability(Cap::PerLEDControl));

    // Re-enable so subsequent tests are unaffected
    Devices::RGB::OpenRGB::SetEnabled(true);
    REQUIRE(Devices::RGB::OpenRGB::IsEnabled());
    REQUIRE(Devices::RGB::HasCapability(Cap::PerLEDControl));
#else
    REQUIRE(Devices::RGB::GetActiveBackends().empty());
    REQUIRE(Devices::RGB::GetCapabilities() == Cap::None);
    REQUIRE_FALSE(Devices::RGB::HasCapability(Cap::PerLEDControl));
#endif
}
#endif

TEST_CASE("Keyboard LayoutChangedEvent", "[Keyboard][Shortcuts]") {
    int count = 0;
    auto token = Keyboard::LayoutChangedEvent.Register([&]() {
        count++;
    });

    Keyboard::LayoutChangedEvent();
    REQUIRE(count == 1);

    Keyboard::LayoutChangedEvent.Unregister(token);
    Keyboard::LayoutChangedEvent();
    REQUIRE(count == 1);

#if defined(LINUX)
    if(const char *disp = std::getenv("DISPLAY"); disp && disp[0] != '\0') {
        ensureGorgonInitialized();
        Gorgon::Window win({100, 100}, "LayoutChangedTestWin", "LayoutChangedTestWin", false, false);

        if(WindowManager::display) {
            auto *wdata = WindowManager::internal::getdata(win);
            REQUIRE(wdata != nullptr);
            REQUIRE(wdata->handle != 0);

            int x11_count = 0;
            auto xtoken = Keyboard::LayoutChangedEvent.Register([&]() {
                x11_count++;
            });

            XEvent ev{};
            ev.xmapping.type = X11_MappingNotify;
            ev.xmapping.display = WindowManager::display;
            ev.xmapping.window = wdata->handle;
            ev.xmapping.request = MappingKeyboard;
            ev.xmapping.first_keycode = 8;
            ev.xmapping.count = 248;

            XSendEvent(WindowManager::display, wdata->handle, False, 0, &ev);
            XSync(WindowManager::display, False);

            win.processmessages();
            REQUIRE(x11_count == 1);

            Keyboard::LayoutChangedEvent.Unregister(xtoken);
        }
    }
#endif
}

#if defined(LINUX)
static void sendX11Keycode(::Window handle, int type, KeyCode kc, unsigned int state, ::Time t) {
    REQUIRE(kc != 0);
    XEvent ev{};
    ev.xkey.type = type;
    ev.xkey.display = WindowManager::display;
    ev.xkey.window = handle;
    ev.xkey.root = DefaultRootWindow(WindowManager::display);
    ev.xkey.time = t;
    ev.xkey.keycode = kc;
    ev.xkey.state = state;
    ev.xkey.same_screen = True;
    XSendEvent(WindowManager::display, handle, False,
               type == X11_KeyPress ? KeyPressMask : KeyReleaseMask, &ev);
}

static void sendX11Key(::Window handle, int type, KeySym sym, unsigned int state, ::Time t) {
    sendX11Keycode(handle, type, XKeysymToKeycode(WindowManager::display, sym), state, t);
}

struct ScopedXkbTwoGroupMap {
    static constexpr int FirstKC = 29;
    static constexpr int NumKC = 11; // keycodes 29..39
    static constexpr KeyCode KC_Y = 29;
    static constexpr KeyCode KC_LBracket = 34;
    static constexpr KeyCode KC_DeadCircumflex = 35;
    static constexpr KeyCode KC_A = 38;
    static constexpr KeyCode KC_S = 39;

    Gorgon::Window &win;
    XkbDescPtr orig = nullptr;
    unsigned char orig_group = 0;
    bool active = false;

    explicit ScopedXkbTwoGroupMap(Gorgon::Window &w) : win(w) {
        if(!WindowManager::display || !WindowManager::xkb)
            return;

        XkbStateRec st{};
        if(XkbGetState(WindowManager::display, XkbUseCoreKbd, &st) != Success)
            return;
        orig_group = st.group;

        orig = XkbGetMap(WindowManager::display, XkbAllMapComponentsMask, XkbUseCoreKbd);
        XkbDescPtr mod = XkbGetMap(WindowManager::display, XkbAllMapComponentsMask, XkbUseCoreKbd);
        if(!orig || !mod) {
            if(mod) XkbFreeKeyboard(mod, XkbAllMapComponentsMask, True);
            if(orig) {
                XkbFreeKeyboard(orig, XkbAllMapComponentsMask, True);
                orig = nullptr;
            }
            return;
        }

        XkbMapChangesRec changes{};
        int types[2] = {XkbTwoLevelIndex, XkbTwoLevelIndex};
        auto setTwoGroup = [&](KeyCode kc, KeySym g0l, KeySym g0u, KeySym g1l, KeySym g1u) {
            XkbChangeTypesOfKey(mod, kc, 2, XkbGroup1Mask | XkbGroup2Mask, types, &changes);
            KeySym *s = XkbResizeKeySyms(mod, kc, 4);
            if(s) {
                s[0] = g0l; s[1] = g0u;
                s[2] = g1l; s[3] = g1u;
            }
        };

        setTwoGroup(KC_Y, XK_y, XK_Y, XK_z, XK_Z);
        setTwoGroup(KC_LBracket, XK_bracketleft, XK_braceleft, XK_gbreve, XK_Gbreve);
        setTwoGroup(KC_DeadCircumflex, XK_bracketright, XK_braceright, XK_dead_circumflex, XK_dead_circumflex);
        setTwoGroup(KC_A, XK_a, XK_A, XK_a, XK_A);
        setTwoGroup(KC_S, XK_s, XK_S, XK_s, XK_S);

        changes.changed = XkbKeyTypesMask | XkbKeySymsMask;
        changes.first_key_sym = FirstKC;
        changes.num_key_syms = NumKC;
        active = (XkbChangeMap(WindowManager::display, mod, &changes) != False);
        XkbFreeKeyboard(mod, XkbAllMapComponentsMask, True);

        if(active) {
            XkbLockGroup(WindowManager::display, XkbUseCoreKbd, 0);
            XSync(WindowManager::display, False);
            win.processmessages();
        }
    }

    ~ScopedXkbTwoGroupMap() {
        if(active && WindowManager::display && orig) {
            XkbMapChangesRec restore{};
            restore.changed = XkbKeyTypesMask | XkbKeySymsMask;
            restore.first_key_sym = FirstKC;
            restore.num_key_syms = NumKC;
            XkbChangeMap(WindowManager::display, orig, &restore);
            XkbLockGroup(WindowManager::display, XkbUseCoreKbd, orig_group);
            XSync(WindowManager::display, False);
            win.processmessages();
        }
        if(orig)
            XkbFreeKeyboard(orig, XkbAllMapComponentsMask, True);
    }

    ScopedXkbTwoGroupMap(const ScopedXkbTwoGroupMap &) = delete;
    ScopedXkbTwoGroupMap &operator=(const ScopedXkbTwoGroupMap &) = delete;
};

TEST_CASE("X11 XKB Group Key Resolution and Key Names", "[Keyboard][Shortcuts]") {
    if(const char *disp = std::getenv("DISPLAY"); !disp || disp[0] == '\0')
        return;

    ensureGorgonInitialized();
    Gorgon::Window win({100, 100}, "XKBGroupTestWin", "XKBGroupTestWin", false, false);
    REQUIRE(WindowManager::display != nullptr);

    auto *wdata = WindowManager::internal::getdata(win);
    REQUIRE(wdata != nullptr);
    REQUIRE(wdata->handle != 0);

    ScopedXkbTwoGroupMap two_group(win);
    REQUIRE(two_group.active);

    REQUIRE(Keycodes::GetName(Keycodes::A) == "A");
    REQUIRE(Keycodes::GetName(Keycodes::Escape) == "Escape");
    REQUIRE(Keycodes::GetName(Keycodes::OSTransport + ScopedXkbTwoGroupMap::KC_Y) == "Y");
    REQUIRE(Keycodes::GetName(Keycodes::OSTransport + ScopedXkbTwoGroupMap::KC_LBracket) == "[");

    // Lock Group 1 and verify GetName() resolves the new group BEFORE processmessages(),
    // and does NOT suppress LayoutChangedEvent when XkbStateNotify arrives.
    int layout_changed_count = 0;
    auto layout_tok = Keyboard::LayoutChangedEvent.Register([&]() {
        layout_changed_count++;
    });

    XkbLockGroup(WindowManager::display, XkbUseCoreKbd, 1);
    XSync(WindowManager::display, False);
    REQUIRE(Keycodes::GetName(Keycodes::OSTransport + ScopedXkbTwoGroupMap::KC_Y) == "Z");
    REQUIRE(Keycodes::GetName(Keycodes::OSTransport + ScopedXkbTwoGroupMap::KC_LBracket) == "Ğ");

    win.processmessages();
    REQUIRE(layout_changed_count == 1);
    Keyboard::LayoutChangedEvent.Unregister(layout_tok);

    Keyboard::CurrentModifier = Keyboard::Modifier::None;

    std::vector<std::pair<Key, float>> preview_events;
    std::vector<std::pair<Key, float>> key_events;
    win.KeyPreviewEvent.Register([&](Key k, float state) {
        preview_events.emplace_back(k, state);
    });
    win.KeyEvent.Register([&](Key k, float state) {
        key_events.emplace_back(k, state);
        return false;
    });

    int ctrl_s_count = 0;
    win.Shortcuts.Set(Keycodes::S, Keyboard::Modifier::Ctrl, [&]() {
        ctrl_s_count++;
    });

    constexpr unsigned int Group0State = 0u;
    constexpr unsigned int Group1State = (1u << 13);

    // 1. Keycode 29 resolves distinctly between Group 0 (Y) and Group 1 (Z)
    sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_Y, Group0State, 1000);
    sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_Y, Group0State, 1001);
    sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_Y, Group1State, 1002);
    sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_Y, Group1State, 1003);

    // 2. Holding keycode 29 across a Group 0 -> Group 1 switch still releases Y (not Z)
    sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_Y, Group0State, 1004);
    sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_Y, Group1State, 1005);

    // 3. Modifiers & Ctrl+S shortcut in Group 1
    sendX11Key(wdata->handle, X11_KeyPress, XK_Escape, Group1State, 1006);
    sendX11Key(wdata->handle, X11_KeyRelease, XK_Escape, Group1State, 1007);
    sendX11Key(wdata->handle, X11_KeyPress, XK_Shift_L, Group1State, 1008);
    sendX11Key(wdata->handle, X11_KeyRelease, XK_Shift_L, Group1State | ShiftMask, 1009);
    sendX11Key(wdata->handle, X11_KeyPress, XK_Control_L, Group1State, 1010);
    sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_S, Group1State | ControlMask, 1011);
    sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_S, Group1State | ControlMask, 1012);
    sendX11Key(wdata->handle, X11_KeyRelease, XK_Control_L, Group1State | ControlMask, 1013);

    XSync(WindowManager::display, False);
    win.processmessages();

    REQUIRE(ctrl_s_count == 1);
    REQUIRE(Keyboard::CurrentModifier == Keyboard::Modifier::None);
    REQUIRE(preview_events.size() == 14);
    REQUIRE(preview_events[0] == std::pair<Key, float>{Keycodes::Y, 1.0f});
    REQUIRE(preview_events[1] == std::pair<Key, float>{Keycodes::Y, 0.0f});
    REQUIRE(preview_events[2] == std::pair<Key, float>{Keycodes::Z, 1.0f});
    REQUIRE(preview_events[3] == std::pair<Key, float>{Keycodes::Z, 0.0f});
    REQUIRE(preview_events[4] == std::pair<Key, float>{Keycodes::Y, 1.0f});
    REQUIRE(preview_events[5] == std::pair<Key, float>{Keycodes::Y, 0.0f});
    REQUIRE(preview_events[6] == std::pair<Key, float>{Keycodes::Escape, 1.0f});
    REQUIRE(preview_events[7] == std::pair<Key, float>{Keycodes::Escape, 0.0f});
    REQUIRE(preview_events[8] == std::pair<Key, float>{Keycodes::Shift, 1.0f});
    REQUIRE(preview_events[9] == std::pair<Key, float>{Keycodes::Shift, 0.0f});
    REQUIRE(preview_events[10] == std::pair<Key, float>{Keycodes::Control, 1.0f});
    REQUIRE(preview_events[11] == std::pair<Key, float>{Keycodes::S, 1.0f});
    REQUIRE(preview_events[12] == std::pair<Key, float>{Keycodes::S, 0.0f});
    REQUIRE(preview_events[13] == std::pair<Key, float>{Keycodes::Control, 0.0f});

    // 4. FocusIn reconciliation (assertkeys) after holding KC_Y in Group 0 and switching to Group 1
    preview_events.clear();
    key_events.clear();
    sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_Y, Group0State, 1014);
    XSync(WindowManager::display, False);
    win.processmessages();
    REQUIRE(preview_events.size() == 1);
    REQUIRE(preview_events[0] == std::pair<Key, float>{Keycodes::Y, 1.0f});

    XEvent fev{};
    fev.xfocus.type = X11_FocusIn;
    fev.xfocus.display = WindowManager::display;
    fev.xfocus.window = wdata->handle;
    fev.xfocus.mode = NotifyNormal;
    fev.xfocus.detail = NotifyAncestor;
    XSendEvent(WindowManager::display, wdata->handle, False, FocusChangeMask, &fev);
    XSync(WindowManager::display, False);
    win.processmessages();
    REQUIRE(preview_events.size() == 2);
    REQUIRE(preview_events[0] == std::pair<Key, float>{Keycodes::Y, 1.0f});
    REQUIRE(preview_events[1] == std::pair<Key, float>{Keycodes::Y, 0.0f});
    REQUIRE(key_events.size() == 2);
    REQUIRE(key_events[0] == std::pair<Key, float>{Keycodes::Y, 1.0f});
    REQUIRE(key_events[1] == std::pair<Key, float>{Keycodes::Y, 0.0f});
}

TEST_CASE("X11 XIM/XIC CharacterEvent, AllowCharEvent, and Shortcuts Integration", "[Keyboard][Shortcuts]") {
    if(const char *disp = std::getenv("DISPLAY"); !disp || disp[0] == '\0')
        return;

    ensureGorgonInitialized();
    Gorgon::Window win({100, 100}, "XICTestWin", "XICTestWin", false, false);
    REQUIRE(WindowManager::display != nullptr);

    auto *wdata = WindowManager::internal::getdata(win);
    REQUIRE(wdata != nullptr);
    REQUIRE(wdata->handle != 0);

    ScopedXkbTwoGroupMap two_group(win);
    REQUIRE(two_group.active);

    Keyboard::CurrentModifier = Keyboard::Modifier::None;

    std::vector<Keyboard::Char> chars;
    win.CharacterEvent.Register([&](Keyboard::Char c) {
        chars.push_back(c);
        return true;
    });

    bool consume_key = false;
    bool allow_char = false;
    std::vector<std::pair<Key, float>> preview_events;
    std::vector<std::pair<Key, float>> key_events;
    win.KeyEvent.Register([&](Key k, float state) {
        key_events.emplace_back(k, state);
        if(state > 0.0f && k == Keycodes::A && consume_key) {
            AllowCharEvent = allow_char;
            return true;
        }
        return false;
    });

    int ctrl_s_count = 0;
    int s_preview_press = 0;
    win.KeyPreviewEvent.Register([&](Key k, float state) {
        preview_events.emplace_back(k, state);
        if(k == Keycodes::S && state > 0.0f)
            s_preview_press++;
    });
    win.Shortcuts.Set(Keycodes::S, Keyboard::Modifier::Ctrl, [&]() {
        ctrl_s_count++;
    });

    // 1. Plain printable 'a' emits CharacterEvent('a') via XIC / Xutf8LookupString
    sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_A, 0, 2000);
    sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_A, 0, 2001);
    XSync(WindowManager::display, False);
    win.processmessages();
    REQUIRE(chars == std::vector<Keyboard::Char>{'a'});

    // 2. Consuming KeyEvent blocks CharacterEvent
    chars.clear();
    consume_key = true;
    allow_char = false;
    sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_A, 0, 2002);
    sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_A, 0, 2003);
    XSync(WindowManager::display, False);
    win.processmessages();
    REQUIRE(chars.empty());

    // 3. Setting AllowCharEvent = true allows CharacterEvent even when KeyEvent returns true
    allow_char = true;
    sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_A, 0, 2004);
    sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_A, 0, 2005);
    XSync(WindowManager::display, False);
    win.processmessages();
    REQUIRE(chars == std::vector<Keyboard::Char>{'a'});
    consume_key = false;
    allow_char = false;

    // 4. Ctrl + S fires Shortcut & KeyPreviewEvent, emits no 's' char, and clears modifier on release
    chars.clear();
    sendX11Key(wdata->handle, X11_KeyPress, XK_Control_L, 0, 2006);
    sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_S, ControlMask, 2007);
    sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_S, ControlMask, 2008);
    sendX11Key(wdata->handle, X11_KeyRelease, XK_Control_L, ControlMask, 2009);
    XSync(WindowManager::display, False);
    win.processmessages();

    REQUIRE(ctrl_s_count == 1);
    REQUIRE(s_preview_press == 1);
    REQUIRE(chars.empty());
    REQUIRE(Keyboard::CurrentModifier == Keyboard::Modifier::None);

    // 5. Dead-key composition (dead_circumflex + 'a' -> U+00E2 'â'):
    // XFilterEvent must filter dead_circumflex BEFORE KeyPreviewEvent/KeyEvent fire
    // and must not emit unpaired release events for filtered keys.
    if(wdata->xic) {
        chars.clear();
        preview_events.clear();
        key_events.clear();

        constexpr unsigned int Group1State = (1u << 13);
        sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_DeadCircumflex, Group1State, 2010);
        sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_DeadCircumflex, Group1State, 2011);
        XSync(WindowManager::display, False);
        win.processmessages();

        REQUIRE(preview_events.empty());
        REQUIRE(key_events.empty());
        REQUIRE(chars.empty());

        sendX11Keycode(wdata->handle, X11_KeyPress, ScopedXkbTwoGroupMap::KC_A, 0, 2012);
        sendX11Keycode(wdata->handle, X11_KeyRelease, ScopedXkbTwoGroupMap::KC_A, 0, 2013);
        XSync(WindowManager::display, False);
        win.processmessages();

        REQUIRE(chars == std::vector<Keyboard::Char>{0x00E2});
        REQUIRE(preview_events.empty());
        REQUIRE(key_events.empty());
    }
}
#endif

