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
#include <atomic>
#include <cstring>
#include <thread>
#include <vector>

#if defined(GORGON_RGB_SUPPORT) && defined(GORGON_RGB_OPENRGB)
#if defined(_WIN32) || defined(_WIN64)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#undef min
#undef max
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif
#endif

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

    // Simulate key preview and key event on manager
    Keyboard::CurrentModifier = Keyboard::Modifier::Ctrl;
    manager.KeyPreviewEvent(Keycodes::S, 1.0f);
    manager.KeyEvent(Keycodes::S, 1.0f);
    REQUIRE(window_action_count == 1);
    REQUIRE(preview_broadcast_count == 1);

    // Register a scene
    manager.NewScene<TestScene>(1);
    auto &scene = dynamic_cast<TestScene&>(manager.GetScene(1));
    REQUIRE(scene.scene_action_count == 0);

    // Fire Key::P before scene is activated -> scene shortcut should NOT fire
    Keyboard::CurrentModifier = Keyboard::Modifier::None;
    manager.KeyEvent(Keycodes::P, 1.0f);
    REQUIRE(scene.scene_action_count == 0);

    // Activate the scene
    manager.SwitchScene(1);

    // Fire Key::P while scene is active -> scene shortcut SHOULD fire!
    manager.KeyEvent(Keycodes::P, 1.0f);
    REQUIRE(scene.scene_action_count == 1);

    // Window-level shortcut should also still fire while scene is active
    Keyboard::CurrentModifier = Keyboard::Modifier::Ctrl;
    manager.KeyEvent(Keycodes::S, 1.0f);
    REQUIRE(window_action_count == 2);

    // Deactivate the scene
    manager.SwitchScene(NoSceneID);

    // Fire Key::P after deactivation -> scene shortcut should NOT fire!
    Keyboard::CurrentModifier = Keyboard::Modifier::None;
    manager.KeyEvent(Keycodes::P, 1.0f);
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

#ifdef GORGON_RGB_OPENRGB
namespace {

class MockOpenRGBServer {
public:
    MockOpenRGBServer() {
#if defined(_WIN32) || defined(_WIN64)
        WSADATA wsa;
        wsa_ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
        if(!wsa_ok)
            return;
#endif
        listen_sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if(listen_sock == kInvalidSocket)
            return;

        int opt = 1;
        ::setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&opt), sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(0);

        if(::bind(listen_sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
            closeSocket(listen_sock);
            return;
        }

        sockaddr_in bound{};
#if defined(_WIN32) || defined(_WIN64)
        int bound_len = sizeof(bound);
#else
        socklen_t bound_len = sizeof(bound);
#endif
        if(::getsockname(listen_sock, reinterpret_cast<sockaddr *>(&bound), &bound_len) != 0) {
            closeSocket(listen_sock);
            return;
        }
        bound_port = ntohs(bound.sin_port);

        if(::listen(listen_sock, 4) != 0) {
            bound_port = 0;
            closeSocket(listen_sock);
            return;
        }

        running.store(true);
        server_thread = std::thread(&MockOpenRGBServer::run, this);
    }

    ~MockOpenRGBServer() {
        running.store(false);
        if(server_thread.joinable())
            server_thread.join();
        closeSocket(listen_sock);
#if defined(_WIN32) || defined(_WIN64)
        if(wsa_ok)
            WSACleanup();
#endif
    }

    MockOpenRGBServer(const MockOpenRGBServer &) = delete;
    MockOpenRGBServer &operator=(const MockOpenRGBServer &) = delete;

    uint16_t port() const { return bound_port; }
    int connection_attempts() const { return attempts.load(); }
    int disconnect_count() const { return disconnects.load(); }

private:
#if defined(_WIN32) || defined(_WIN64)
    using sock_t = SOCKET;
    static constexpr sock_t kInvalidSocket = INVALID_SOCKET;
    bool wsa_ok = false;
#else
    using sock_t = int;
    static constexpr sock_t kInvalidSocket = -1;
#endif

    sock_t listen_sock = kInvalidSocket;
    uint16_t bound_port = 0;
    std::atomic<bool> running{false};
    std::atomic<int> attempts{0};
    std::atomic<int> disconnects{0};
    std::thread server_thread;

    static void closeSocket(sock_t &s) {
        if(s != kInvalidSocket) {
#if defined(_WIN32) || defined(_WIN64)
            ::closesocket(s);
#else
            ::close(s);
#endif
            s = kInvalidSocket;
        }
    }

    static bool waitReadable(sock_t s, int timeout_ms) {
#if defined(_WIN32) || defined(_WIN64)
        fd_set rset;
        FD_ZERO(&rset);
        FD_SET(s, &rset);
        timeval tv{};
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        return ::select(static_cast<int>(s + 1), &rset, nullptr, nullptr, &tv) > 0;
#else
        pollfd pfd{};
        pfd.fd = s;
        pfd.events = POLLIN;
        int res = ::poll(&pfd, 1, timeout_ms);
        return res > 0 && (pfd.revents & (POLLIN | POLLHUP | POLLERR)) != 0;
#endif
    }

    static void writeLE16(std::vector<uint8_t> &buf, uint16_t v) {
        buf.push_back(static_cast<uint8_t>(v & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    }

    static void writeLE32(std::vector<uint8_t> &buf, uint32_t v) {
        buf.push_back(static_cast<uint8_t>(v & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    }

    static void writeString(std::vector<uint8_t> &buf, const std::string &str) {
        uint16_t len = static_cast<uint16_t>(str.size() + 1);
        writeLE16(buf, len);
        buf.insert(buf.end(), str.begin(), str.end());
        buf.push_back(0);
    }

    static uint32_t readLE32(const uint8_t *p) {
        return static_cast<uint32_t>(p[0]) |
               (static_cast<uint32_t>(p[1]) << 8) |
               (static_cast<uint32_t>(p[2]) << 16) |
               (static_cast<uint32_t>(p[3]) << 24);
    }

    static bool sendAll(sock_t s, const uint8_t *data, size_t len) {
        size_t sent_total = 0;
        while(sent_total < len) {
#if defined(_WIN32) || defined(_WIN64)
            int n = ::send(s, reinterpret_cast<const char *>(data + sent_total), static_cast<int>(len - sent_total), 0);
#else
            ssize_t n = ::send(s, data + sent_total, len - sent_total, MSG_NOSIGNAL);
#endif
            if(n <= 0)
                return false;
            sent_total += static_cast<size_t>(n);
        }
        return true;
    }

    bool recvAll(sock_t s, uint8_t *data, size_t len) {
        size_t recvd_total = 0;
        while(recvd_total < len) {
            if(!running.load())
                return false;
            if(!waitReadable(s, 50))
                continue;
#if defined(_WIN32) || defined(_WIN64)
            int n = ::recv(s, reinterpret_cast<char *>(data + recvd_total), static_cast<int>(len - recvd_total), 0);
#else
            ssize_t n = ::recv(s, data + recvd_total, len - recvd_total, 0);
#endif
            if(n <= 0)
                return false;
            recvd_total += static_cast<size_t>(n);
        }
        return true;
    }

    static bool sendPacket(sock_t s, uint32_t dev_id, uint32_t pkt_id, const std::vector<uint8_t> &payload) {
        std::vector<uint8_t> pkt;
        pkt.reserve(16 + payload.size());
        pkt.push_back('O');
        pkt.push_back('R');
        pkt.push_back('G');
        pkt.push_back('B');
        writeLE32(pkt, dev_id);
        writeLE32(pkt, pkt_id);
        writeLE32(pkt, static_cast<uint32_t>(payload.size()));
        pkt.insert(pkt.end(), payload.begin(), payload.end());
        return sendAll(s, pkt.data(), pkt.size());
    }

    static std::vector<uint8_t> buildMockControllerPayload(uint32_t proto_ver) {
        std::vector<uint8_t> buf;
        writeLE32(buf, 0); // data_size placeholder
        writeLE32(buf, 5); // DeviceType::Keyboard = 5
        writeString(buf, "Mock OpenRGB Keyboard");
        if(proto_ver >= 1)
            writeString(buf, "GorgonTestVendor");
        writeString(buf, "Mock RGB Device");
        writeString(buf, "1.0");
        writeString(buf, "MOCK-SERIAL-001");
        writeString(buf, "127.0.0.1");

        writeLE16(buf, 1); // num_modes = 1
        writeLE32(buf, 0); // active_mode = 0

        // Mode 0: "Direct" with HasPerLedColor (1 << 5) and ModeColorMode::PerLed (1)
        writeString(buf, "Direct");
        writeLE32(buf, 0);        // mode.value
        writeLE32(buf, 1u << 5);  // mode.flags = HasPerLedColor
        writeLE32(buf, 0);        // speed_min
        writeLE32(buf, 0);        // speed_max
        if(proto_ver >= 3) {
            writeLE32(buf, 0);    // brightness_min
            writeLE32(buf, 100);  // brightness_max
        }
        writeLE32(buf, 0);        // colors_min
        writeLE32(buf, 0);        // colors_max
        writeLE32(buf, 0);        // speed
        if(proto_ver >= 3) {
            writeLE32(buf, 100);  // brightness
        }
        writeLE32(buf, 0);        // direction
        writeLE32(buf, 1);        // color_mode = PerLed
        writeLE16(buf, 0);        // num_colors = 0

        // Zones: 1 Linear zone with 1 LED
        writeLE16(buf, 1);        // num_zones = 1
        writeString(buf, "Main");
        writeLE32(buf, 1);        // ZoneType::Linear = 1
        writeLE32(buf, 1);        // leds_min
        writeLE32(buf, 1);        // leds_max
        writeLE32(buf, 1);        // leds_count
        writeLE16(buf, 0);        // zone_matrix_len = 0
        if(proto_ver >= 4)
            writeLE16(buf, 0);    // num_segments = 0
        if(proto_ver >= 5)
            writeLE32(buf, 0);    // zone_flags = 0

        // LEDs: 1 LED ("Key: Space")
        writeLE16(buf, 1);
        writeString(buf, "Key: Space");
        writeLE32(buf, 0);

        // Colors: 1 Color (0x00FF8040)
        writeLE16(buf, 1);
        writeLE32(buf, 0x00FF8040u);

        if(proto_ver >= 5) {
            writeLE16(buf, 0);    // num_led_display_names = 0
            writeLE32(buf, 0);    // controller flags = 0
        }

        uint32_t total_size = static_cast<uint32_t>(buf.size());
        buf[0] = static_cast<uint8_t>(total_size & 0xFF);
        buf[1] = static_cast<uint8_t>((total_size >> 8) & 0xFF);
        buf[2] = static_cast<uint8_t>((total_size >> 16) & 0xFF);
        buf[3] = static_cast<uint8_t>((total_size >> 24) & 0xFF);
        return buf;
    }

    void handleClient(sock_t client_sock) {
        uint32_t negotiated_version = 5;
        while(running.load()) {
            if(!waitReadable(client_sock, 25))
                continue;

            uint8_t hdr[16];
            if(!recvAll(client_sock, hdr, sizeof(hdr)))
                break;

            if(hdr[0] != 'O' || hdr[1] != 'R' || hdr[2] != 'G' || hdr[3] != 'B')
                break;

            uint32_t dev_id = readLE32(hdr + 4);
            uint32_t pkt_id = readLE32(hdr + 8);
            uint32_t pkt_size = readLE32(hdr + 12);
            if(pkt_size > 1024 * 1024)
                break;

            std::vector<uint8_t> payload(pkt_size);
            if(pkt_size > 0 && !recvAll(client_sock, payload.data(), pkt_size))
                break;

            // Packet IDs per OpenRGB protocol:
            // 0 = REQUEST_CONTROLLER_COUNT, 1 = REQUEST_CONTROLLER_DATA,
            // 40 = REQUEST_PROTOCOL_VERSION, 50 = SET_CLIENT_NAME, 52 = SET_CLIENT_FLAGS
            if(pkt_id == 40) {
                uint32_t client_ver = (payload.size() >= 4) ? readLE32(payload.data()) : 5u;
                negotiated_version = client_ver < 5u ? client_ver : 5u;
                std::vector<uint8_t> resp;
                writeLE32(resp, 5u);
                if(!sendPacket(client_sock, dev_id, 40, resp))
                    break;
            }
            else if(pkt_id == 50 || pkt_id == 52) {
                // Fire-and-forget client name / client flags packets (no server response expected)
            }
            else if(pkt_id == 0) {
                std::vector<uint8_t> resp;
                writeLE32(resp, 1u); // 1 mock controller
                if(!sendPacket(client_sock, 0, 0, resp))
                    break;
            }
            else if(pkt_id == 1) {
                uint32_t req_ver = (payload.size() >= 4) ? readLE32(payload.data()) : negotiated_version;
                auto resp = buildMockControllerPayload(req_ver);
                if(!sendPacket(client_sock, dev_id, 1, resp))
                    break;
            }
        }
    }

    void run() {
        while(running.load()) {
            if(!waitReadable(listen_sock, 25))
                continue;

            sockaddr_in caddr{};
#if defined(_WIN32) || defined(_WIN64)
            int clen = sizeof(caddr);
#else
            socklen_t clen = sizeof(caddr);
#endif
            sock_t client_sock = ::accept(listen_sock, reinterpret_cast<sockaddr *>(&caddr), &clen);
            if(client_sock == kInvalidSocket)
                continue;

            attempts.fetch_add(1);
            handleClient(client_sock);
            closeSocket(client_sock);
            disconnects.fetch_add(1);
        }
    }
};

} // namespace
#endif

TEST_CASE("RGB Capabilities and Backend Configuration", "[RGB]") {
    using Cap = Devices::RGB::Capability;
    constexpr Cap unknown_bit = static_cast<Cap>(1u << 31);
    const Cap partial_mismatch = Cap::PerLEDControl | unknown_bit;

    // Default-constructed Device edge cases
    Devices::RGB::Device default_dev;
    REQUIRE(default_dev.GetBackendName().empty());
    REQUIRE(default_dev.GetCapabilities() == Cap::None);
    REQUIRE(default_dev.HasCapability(Cap::None));
    REQUIRE_FALSE(default_dev.HasCapability(Cap::PerLEDControl));
    REQUIRE_FALSE(default_dev.HasCapability(partial_mismatch));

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

    // Partial-bitmask mismatch must return false (catches != Cap::None bugs)
    REQUIRE_FALSE(Devices::RGB::HasCapability(partial_mismatch));
    REQUIRE_FALSE(Devices::RGB::GlobalContext().HasCapability(partial_mismatch));
    REQUIRE_FALSE(Devices::RGB::OpenRGB::HasCapability(partial_mismatch));

    auto backends = Devices::RGB::GetActiveBackends();
    REQUIRE(backends.size() == 1);
    REQUIRE(backends[0] == "OpenRGB");
    REQUIRE(Devices::RGB::GlobalContext().GetActiveBackends() == backends);

    for(const auto &dev : Devices::RGB::GetDevices()) {
        REQUIRE(dev.GetBackendName() == "OpenRGB");
        REQUIRE(dev.HasCapability(Cap::PerLEDControl));
        REQUIRE_FALSE(dev.HasCapability(partial_mismatch));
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
    REQUIRE_FALSE(Devices::RGB::HasCapability(partial_mismatch));
    REQUIRE_FALSE(Devices::RGB::GlobalContext().HasCapability(partial_mismatch));
#endif
}

#ifdef GORGON_RGB_OPENRGB
TEST_CASE("OpenRGB Loopback Mock Server Lifecycle, Enable Toggle, and Server Settings", "[RGB]") {
    using Cap = Devices::RGB::Capability;
    const Cap partial_mismatch = Cap::PerLEDControl | static_cast<Cap>(1u << 31);

    MockOpenRGBServer mock;
    REQUIRE(mock.port() > 0);

    // a) Ensure clean starting state
    Devices::RGB::Shutdown(true);

    // b) Point OpenRGB client to deterministic loopback mock server
    Devices::RGB::OpenRGB::SetServerSettings("127.0.0.1", mock.port());

    // c) Disabling OpenRGB before Initialize() must prevent connection attempts
    Devices::RGB::OpenRGB::SetEnabled(false);
    REQUIRE_FALSE(Devices::RGB::Initialize());
    REQUIRE_FALSE(Devices::RGB::IsAvailable());
    REQUIRE_FALSE(Devices::RGB::OpenRGB::IsAvailable());
    REQUIRE(mock.connection_attempts() == 0);

    // d) Enabling OpenRGB connects to mock server and enumerates the mock "OpenRGB" device
    Devices::RGB::OpenRGB::SetEnabled(true);
    REQUIRE(Devices::RGB::Initialize());
    REQUIRE(Devices::RGB::IsAvailable());
    REQUIRE(Devices::RGB::OpenRGB::IsAvailable());
    REQUIRE(mock.connection_attempts() == 1);

    auto devices = Devices::RGB::GetDevices();
    REQUIRE_FALSE(devices.empty());
    for(const auto &dev : devices) {
        REQUIRE(dev.GetBackendName() == "OpenRGB");
        REQUIRE(dev.GetCapabilities() == Devices::RGB::OpenRGB::GetCapabilities());
        REQUIRE(dev.HasCapability(Cap::PerLEDControl));
        REQUIRE_FALSE(dev.HasCapability(partial_mismatch));
    }

    // e) Disabling OpenRGB while connected/initialized must cleanly disconnect and shut down
    Devices::RGB::OpenRGB::SetEnabled(false);
    REQUIRE_FALSE(Devices::RGB::IsAvailable());
    REQUIRE_FALSE(Devices::RGB::OpenRGB::IsAvailable());
    REQUIRE(Devices::RGB::GetActiveBackends().empty());
    REQUIRE(Devices::RGB::GetCapabilities() == Cap::None);

    // Re-enabling and calling Initialize() must establish a fresh 2nd TCP connection
    // (proving SetEnabled(false) actually shut down and disconnected the active session)
    Devices::RGB::OpenRGB::SetEnabled(true);
    REQUIRE(Devices::RGB::Initialize());
    REQUIRE(mock.connection_attempts() == 2);
    REQUIRE(mock.disconnect_count() >= 1);

    // f) Restore clean default state at test end
    Devices::RGB::Shutdown(true);
    Devices::RGB::OpenRGB::SetServerSettings("127.0.0.1", 6742);
    Devices::RGB::OpenRGB::SetEnabled(true);
}
#endif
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
    bool remapped = false;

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

            unsigned int mods_rtrn = 0;
            KeySym sym = NoSymbol;
            if(XkbLookupKeySym(WindowManager::display, KC_LBracket, 0, &mods_rtrn, &sym) && sym == XK_bracketleft) {
                remapped = true;
            }
        }
    }

    ~ScopedXkbTwoGroupMap() {
        if(remapped && WindowManager::display && orig) {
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

static KeySym lookupXkbSym(KeyCode kc, unsigned int state) {
    unsigned int mods_rtrn = 0;
    KeySym sym = NoSymbol;
    if(XkbLookupKeySym(WindowManager::display, kc, state, &mods_rtrn, &sym))
        return sym;
    return NoSymbol;
}

static Key expectedKeyForXkbSym(KeySym sym, KeyCode kc) {
    if(sym >= 'a' && sym <= 'z')
        return Key(sym + ('A' - 'a'));
    if((sym >= 'A' && sym <= 'Z') || (sym >= '0' && sym <= '9'))
        return Key(sym);
    return Keycodes::OSTransport + kc;
}

static std::string expectedNameForXkbKeycode(KeyCode kc, int group) {
    unsigned int state = (static_cast<unsigned int>(group) & 0x3u) << 13;
    KeySym sym = lookupXkbSym(kc, state);
    if(sym == XK_bracketleft) return "[";
    if(sym == XK_gbreve || sym == XK_Gbreve) return "Ğ";
    if(sym == XK_udiaeresis || sym == XK_Udiaeresis) return "Ü";
    if(sym == XK_scedilla || sym == XK_Scedilla) return "Ş";
    if(sym == XK_odiaeresis || sym == XK_Odiaeresis) return "Ö";
    if(sym == XK_ccedilla || sym == XK_Ccedilla) return "Ç";
    if(sym >= 'a' && sym <= 'z')
        return std::string(1, static_cast<char>(sym - 'a' + 'A'));
    if(sym >= 'A' && sym <= 'Z')
        return std::string(1, static_cast<char>(sym));
    if(sym >= 0x21 && sym <= 0x7e)
        return std::string(1, static_cast<char>(sym));
    return Keycodes::GetName(Keycodes::OSTransport + kc);
}

static bool findXkbDeadKey(KeyCode &out_kc, unsigned int &out_state, Keyboard::Char &out_composed_a) {
    struct DeadCandidate {
        KeySym sym;
        Keyboard::Char composed_a;
    };
    static constexpr DeadCandidate candidates[] = {
        {XK_dead_circumflex, 0x00E2}, // â
        {XK_dead_diaeresis,  0x00E4}, // ä
        {XK_dead_acute,      0x00E1}, // á
        {XK_dead_grave,      0x00E0}, // à
        {XK_dead_tilde,      0x00E3}, // ã
    };
    static constexpr unsigned int states[] = {
        0u,
        ShiftMask,
        Mod5Mask,
        (1u << 13),
        (1u << 13) | ShiftMask,
        (1u << 13) | Mod5Mask,
    };

    for(const auto &cand : candidates) {
        for(unsigned int st : states) {
            for(int kc = 8; kc < 256; ++kc) {
                if(lookupXkbSym(static_cast<KeyCode>(kc), st) == cand.sym) {
                    out_kc = static_cast<KeyCode>(kc);
                    out_state = st;
                    out_composed_a = cand.composed_a;
                    return true;
                }
            }
        }
    }
    return false;
}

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

    XkbStateRec initial_state{};
    REQUIRE(XkbGetState(WindowManager::display, XkbUseCoreKbd, &initial_state) == Success);

    KeyCode kc_y = two_group.remapped ? ScopedXkbTwoGroupMap::KC_Y : XKeysymToKeycode(WindowManager::display, XK_y);
    KeyCode kc_s = two_group.remapped ? ScopedXkbTwoGroupMap::KC_S : XKeysymToKeycode(WindowManager::display, XK_s);
    REQUIRE(kc_y != 0);
    REQUIRE(kc_s != 0);

    REQUIRE(Keycodes::GetName(Keycodes::A) == "A");
    REQUIRE(Keycodes::GetName(Keycodes::Escape) == "Escape");
    REQUIRE(Keycodes::GetName(Keycodes::OSTransport + kc_y) == expectedNameForXkbKeycode(kc_y, initial_state.group));
    REQUIRE(Keycodes::GetName(Keycodes::OSTransport + ScopedXkbTwoGroupMap::KC_LBracket) ==
            expectedNameForXkbKeycode(ScopedXkbTwoGroupMap::KC_LBracket, initial_state.group));

    // Lock Group 1 and verify GetName() resolves the new group BEFORE processmessages(),
    // and does NOT suppress LayoutChangedEvent when XkbStateNotify arrives (when server supports switching groups).
    int layout_changed_count = 0;
    auto layout_tok = Keyboard::LayoutChangedEvent.Register([&]() {
        layout_changed_count++;
    });

    XkbLockGroup(WindowManager::display, XkbUseCoreKbd, 1);
    XSync(WindowManager::display, False);
    XkbStateRec after_lock_state{};
    if(XkbGetState(WindowManager::display, XkbUseCoreKbd, &after_lock_state) == Success && after_lock_state.group == 1) {
        REQUIRE(Keycodes::GetName(Keycodes::OSTransport + kc_y) == expectedNameForXkbKeycode(kc_y, 1));
        REQUIRE(Keycodes::GetName(Keycodes::OSTransport + ScopedXkbTwoGroupMap::KC_LBracket) ==
                expectedNameForXkbKeycode(ScopedXkbTwoGroupMap::KC_LBracket, 1));

        win.processmessages();
        REQUIRE(layout_changed_count == 1);
    }
    else {
        win.processmessages();
    }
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

    Key expected_y_g0 = expectedKeyForXkbSym(lookupXkbSym(kc_y, Group0State), kc_y);
    Key expected_y_g1 = expectedKeyForXkbSym(lookupXkbSym(kc_y, Group1State), kc_y);

    // 1. Keycode resolves according to the active XKB group in event state
    sendX11Keycode(wdata->handle, X11_KeyPress, kc_y, Group0State, 1000);
    sendX11Keycode(wdata->handle, X11_KeyRelease, kc_y, Group0State, 1001);
    sendX11Keycode(wdata->handle, X11_KeyPress, kc_y, Group1State, 1002);
    sendX11Keycode(wdata->handle, X11_KeyRelease, kc_y, Group1State, 1003);

    // 2. Holding keycode across a Group 0 -> Group 1 switch still releases the Group 0 key
    sendX11Keycode(wdata->handle, X11_KeyPress, kc_y, Group0State, 1004);
    sendX11Keycode(wdata->handle, X11_KeyRelease, kc_y, Group1State, 1005);

    // 3. Modifiers & Ctrl+S shortcut in Group 1
    sendX11Key(wdata->handle, X11_KeyPress, XK_Escape, Group1State, 1006);
    sendX11Key(wdata->handle, X11_KeyRelease, XK_Escape, Group1State, 1007);
    sendX11Key(wdata->handle, X11_KeyPress, XK_Shift_L, Group1State, 1008);
    sendX11Key(wdata->handle, X11_KeyRelease, XK_Shift_L, Group1State | ShiftMask, 1009);
    sendX11Key(wdata->handle, X11_KeyPress, XK_Control_L, Group1State, 1010);
    sendX11Keycode(wdata->handle, X11_KeyPress, kc_s, Group1State | ControlMask, 1011);
    sendX11Keycode(wdata->handle, X11_KeyRelease, kc_s, Group1State | ControlMask, 1012);
    sendX11Key(wdata->handle, X11_KeyRelease, XK_Control_L, Group1State | ControlMask, 1013);

    XSync(WindowManager::display, False);
    win.processmessages();

    REQUIRE(ctrl_s_count == 1);
    REQUIRE(Keyboard::CurrentModifier == Keyboard::Modifier::None);
    REQUIRE(preview_events.size() == 14);
    REQUIRE(preview_events[0] == std::pair<Key, float>{expected_y_g0, 1.0f});
    REQUIRE(preview_events[1] == std::pair<Key, float>{expected_y_g0, 0.0f});
    REQUIRE(preview_events[2] == std::pair<Key, float>{expected_y_g1, 1.0f});
    REQUIRE(preview_events[3] == std::pair<Key, float>{expected_y_g1, 0.0f});
    REQUIRE(preview_events[4] == std::pair<Key, float>{expected_y_g0, 1.0f});
    REQUIRE(preview_events[5] == std::pair<Key, float>{expected_y_g0, 0.0f});
    REQUIRE(preview_events[6] == std::pair<Key, float>{Keycodes::Escape, 1.0f});
    REQUIRE(preview_events[7] == std::pair<Key, float>{Keycodes::Escape, 0.0f});
    REQUIRE(preview_events[8] == std::pair<Key, float>{Keycodes::Shift, 1.0f});
    REQUIRE(preview_events[9] == std::pair<Key, float>{Keycodes::Shift, 0.0f});
    REQUIRE(preview_events[10] == std::pair<Key, float>{Keycodes::Control, 1.0f});
    REQUIRE(preview_events[11] == std::pair<Key, float>{Keycodes::S, 1.0f});
    REQUIRE(preview_events[12] == std::pair<Key, float>{Keycodes::S, 0.0f});
    REQUIRE(preview_events[13] == std::pair<Key, float>{Keycodes::Control, 0.0f});

    // 4. FocusIn reconciliation (assertkeys) after holding kc_y in Group 0
    preview_events.clear();
    key_events.clear();
    sendX11Keycode(wdata->handle, X11_KeyPress, kc_y, Group0State, 1014);
    XSync(WindowManager::display, False);
    win.processmessages();
    REQUIRE(preview_events.size() == 1);
    REQUIRE(preview_events[0] == std::pair<Key, float>{expected_y_g0, 1.0f});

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
    REQUIRE(preview_events[0] == std::pair<Key, float>{expected_y_g0, 1.0f});
    REQUIRE(preview_events[1] == std::pair<Key, float>{expected_y_g0, 0.0f});
    REQUIRE(key_events.size() == 2);
    REQUIRE(key_events[0] == std::pair<Key, float>{expected_y_g0, 1.0f});
    REQUIRE(key_events[1] == std::pair<Key, float>{expected_y_g0, 0.0f});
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

    KeyCode kc_a = two_group.remapped ? ScopedXkbTwoGroupMap::KC_A : XKeysymToKeycode(WindowManager::display, XK_a);
    KeyCode kc_s = two_group.remapped ? ScopedXkbTwoGroupMap::KC_S : XKeysymToKeycode(WindowManager::display, XK_s);
    REQUIRE(kc_a != 0);
    REQUIRE(kc_s != 0);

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
    sendX11Keycode(wdata->handle, X11_KeyPress, kc_a, 0, 2000);
    sendX11Keycode(wdata->handle, X11_KeyRelease, kc_a, 0, 2001);
    XSync(WindowManager::display, False);
    win.processmessages();
    REQUIRE(chars == std::vector<Keyboard::Char>{'a'});

    // 2. Consuming KeyEvent blocks CharacterEvent
    chars.clear();
    consume_key = true;
    allow_char = false;
    sendX11Keycode(wdata->handle, X11_KeyPress, kc_a, 0, 2002);
    sendX11Keycode(wdata->handle, X11_KeyRelease, kc_a, 0, 2003);
    XSync(WindowManager::display, False);
    win.processmessages();
    REQUIRE(chars.empty());

    // 3. Setting AllowCharEvent = true allows CharacterEvent even when KeyEvent returns true
    allow_char = true;
    sendX11Keycode(wdata->handle, X11_KeyPress, kc_a, 0, 2004);
    sendX11Keycode(wdata->handle, X11_KeyRelease, kc_a, 0, 2005);
    XSync(WindowManager::display, False);
    win.processmessages();
    REQUIRE(chars == std::vector<Keyboard::Char>{'a'});
    consume_key = false;
    allow_char = false;

    // 4. Ctrl + S fires Shortcut & KeyPreviewEvent, emits no 's' char, and clears modifier on release
    chars.clear();
    sendX11Key(wdata->handle, X11_KeyPress, XK_Control_L, 0, 2006);
    sendX11Keycode(wdata->handle, X11_KeyPress, kc_s, ControlMask, 2007);
    sendX11Keycode(wdata->handle, X11_KeyRelease, kc_s, ControlMask, 2008);
    sendX11Key(wdata->handle, X11_KeyRelease, XK_Control_L, ControlMask, 2009);
    XSync(WindowManager::display, False);
    win.processmessages();

    REQUIRE(ctrl_s_count == 1);
    REQUIRE(s_preview_press == 1);
    REQUIRE(chars.empty());
    REQUIRE(Keyboard::CurrentModifier == Keyboard::Modifier::None);

    // 5. Dead-key composition (e.g. dead_circumflex + 'a' -> 'â' or dead_diaeresis + 'a' -> 'ä'):
    // XFilterEvent must filter dead key BEFORE KeyPreviewEvent/KeyEvent fire
    // and must not emit unpaired release events for filtered keys.
    if(wdata->xic) {
        KeyCode dead_kc = ScopedXkbTwoGroupMap::KC_DeadCircumflex;
        unsigned int dead_state = (1u << 13);
        Keyboard::Char expected_composed = 0x00E2;
        bool has_dead_key = two_group.remapped || findXkbDeadKey(dead_kc, dead_state, expected_composed);

        if(has_dead_key) {
            chars.clear();
            preview_events.clear();
            key_events.clear();

            sendX11Keycode(wdata->handle, X11_KeyPress, dead_kc, dead_state, 2010);
            sendX11Keycode(wdata->handle, X11_KeyRelease, dead_kc, dead_state, 2011);
            XSync(WindowManager::display, False);
            win.processmessages();

            REQUIRE(preview_events.empty());
            REQUIRE(key_events.empty());
            REQUIRE(chars.empty());

            sendX11Keycode(wdata->handle, X11_KeyPress, kc_a, 0, 2012);
            sendX11Keycode(wdata->handle, X11_KeyRelease, kc_a, 0, 2013);
            XSync(WindowManager::display, False);
            win.processmessages();

            REQUIRE(chars == std::vector<Keyboard::Char>{expected_composed});
            REQUIRE(preview_events.empty());
            REQUIRE(key_events.empty());
        }
    }
}
#endif

