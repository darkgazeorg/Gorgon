/**
 * @file OpenRGBClient.cpp
 * @brief Standalone OpenRGB C++17 client implementation.
 */

#include "OpenRGBClient.h"

#include <cstring>
#include <chrono>
#include <algorithm>

#if defined(_WIN32) || defined(_WIN64)
#   ifndef WIN32_LEAN_AND_MEAN
#       define WIN32_LEAN_AND_MEAN
#   endif
#   include <winsock2.h>
#   include <ws2tcpip.h>
    using socket_t = SOCKET;
#   undef min
#   undef max
#   define INVALID_SOCKET_VALUE INVALID_SOCKET
#   define SOCKET_CLOSE(s) closesocket(s)
#   define LAST_SOCK_ERR() WSAGetLastError()
#else
#   include <sys/types.h>
#   include <sys/socket.h>
#   include <netinet/in.h>
#   include <netinet/tcp.h>
#   include <arpa/inet.h>
#   include <netdb.h>
#   include <unistd.h>
#   include <fcntl.h>
#   include <poll.h>
#   include <cerrno>
#   include <csignal>
    using socket_t = int;
#   define INVALID_SOCKET_VALUE (-1)
#   define SOCKET_CLOSE(s) ::close(s)
#   define LAST_SOCK_ERR() (errno)
#endif

#ifdef OPENRGB_CLIENT_STANDALONE
namespace openrgb {
#else
namespace Gorgon :: Devices :: RGB :: OpenRGB :: LowLevel {
#endif

namespace {

    // Little-Endian serialization helpers
    inline void WriteLE16(std::vector<uint8_t> &buf, uint16_t v) {
        buf.push_back(static_cast<uint8_t>(v & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    }

    inline void WriteLE32(std::vector<uint8_t> &buf, uint32_t v) {
        buf.push_back(static_cast<uint8_t>(v & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    }

    inline void WriteLE32(std::vector<uint8_t> &buf, int32_t v) {
        WriteLE32(buf, static_cast<uint32_t>(v));
    }

    inline void WriteString(std::vector<uint8_t> &buf, const std::string &str) {
        uint16_t len = static_cast<uint16_t>(str.size() + 1);
        WriteLE16(buf, len);
        buf.insert(buf.end(), str.begin(), str.end());
        buf.push_back(0); // Null terminator included on the wire
    }

    inline uint16_t ReadLE16(const uint8_t *p) {
        return static_cast<uint16_t>(p[0]) |
              (static_cast<uint16_t>(p[1]) << 8);
    }

    inline uint32_t ReadLE32(const uint8_t *p) {
        return static_cast<uint32_t>(p[0]) |
              (static_cast<uint32_t>(p[1]) << 8) |
              (static_cast<uint32_t>(p[2]) << 16) |
              (static_cast<uint32_t>(p[3]) << 24);
    }

    [[maybe_unused]] // reserved for future use
    inline int32_t ReadLE32Signed(const uint8_t *p) {
        return static_cast<int32_t>(ReadLE32(p));
    }

    /**
     * @brief Safe binary reader with bounds checking.
     */
    class BinaryReader {
        const uint8_t *data;
        size_t size;
        size_t offset = 0;
        bool ok = true;
    public:
        BinaryReader(const uint8_t *d, size_t s) : data(d), size(s) {}

        bool HasBytes(size_t n) const {
            return ok && (offset + n <= size);
        }

        bool IsOk() const { return ok; }
        void SetError() { ok = false; }
        size_t Remaining() const { return (offset <= size) ? (size - offset) : 0; }
        size_t GetOffset() const { return offset; }

        uint8_t ReadU8() {
            if (!HasBytes(1)) { ok = false; return 0; }
            return data[offset++];
        }

        uint16_t ReadU16() {
            if (!HasBytes(2)) { ok = false; return 0; }
            uint16_t v = ReadLE16(data + offset);
            offset += 2;
            return v;
        }

        uint32_t ReadU32() {
            if (!HasBytes(4)) { ok = false; return 0; }
            uint32_t v = ReadLE32(data + offset);
            offset += 4;
            return v;
        }

        int32_t ReadI32() {
            return static_cast<int32_t>(ReadU32());
        }

        std::string ReadString() {
            uint16_t len = ReadU16();
            if (!ok) return {};
            if (len == 0) return {};
            if (!HasBytes(len)) { ok = false; return {}; }
            size_t str_len = (len > 0 && data[offset + len - 1] == 0) ? (len - 1) : len;
            std::string str(reinterpret_cast<const char*>(data + offset), str_len);
            offset += len;
            return str;
        }
    };

    void SanitizeMode(Mode &mode) {
        // Clamp speed to [min, max] range (supporting both min <= max and min >= max)
        uint32_t s_min = std::min(mode.speed_min, mode.speed_max);
        uint32_t s_max = std::max(mode.speed_min, mode.speed_max);
        if (s_min == s_max) {
            mode.speed = s_min;
        } else {
            mode.speed = std::clamp(mode.speed, s_min, s_max);
        }

        // Clamp brightness to [min, max] range
        uint32_t b_min = std::min(mode.brightness_min, mode.brightness_max);
        uint32_t b_max = std::max(mode.brightness_min, mode.brightness_max);
        if (b_min == b_max) {
            mode.brightness = b_min;
        } else {
            mode.brightness = std::clamp(mode.brightness, b_min, b_max);
        }

        // Direction: must be 0 if no direction flags are present
        uint32_t dir_flags = ModeFlags::HasDirectionHV | ModeFlags::HasDirectionLR | ModeFlags::HasDirectionUD;
        if ((mode.flags & dir_flags) == 0) {
            mode.direction = 0;
        }

        // Color mode and colors size
        if (mode.color_mode == static_cast<uint32_t>(ModeColorMode::PerLed) && (mode.flags & ModeFlags::HasPerLedColor) != 0) {
            mode.colors.clear();
        } else if (mode.color_mode == static_cast<uint32_t>(ModeColorMode::Random) && (mode.flags & ModeFlags::HasRandomColor) != 0) {
            mode.colors.clear();
        } else if ((mode.flags & ModeFlags::HasModeSpecificColor) != 0) {
            mode.color_mode = static_cast<uint32_t>(ModeColorMode::ModeSpecific);
            if (mode.colors.size() < mode.colors_min) {
                mode.colors.resize(mode.colors_min, Color(255, 0, 0));
            }
            if (mode.colors_max > 0 && mode.colors.size() > mode.colors_max) {
                mode.colors.resize(mode.colors_max);
            }
            if (mode.colors.empty() && mode.colors_max > 0) {
                mode.colors.resize(1, Color(255, 0, 0));
            }
        } else if ((mode.flags & ModeFlags::HasPerLedColor) != 0) {
            mode.color_mode = static_cast<uint32_t>(ModeColorMode::PerLed);
            mode.colors.clear();
        } else if ((mode.flags & ModeFlags::HasRandomColor) != 0) {
            mode.color_mode = static_cast<uint32_t>(ModeColorMode::Random);
            mode.colors.clear();
        } else {
            mode.color_mode = static_cast<uint32_t>(ModeColorMode::None);
            mode.colors.clear();
        }
    }

    void WriteModeData(std::vector<uint8_t> &buf, const Mode &mode, uint32_t protocol_version) {
        Mode m = mode;
        SanitizeMode(m);

        WriteString(buf, m.name);
        WriteLE32(buf, m.value);
        WriteLE32(buf, m.flags);
        WriteLE32(buf, m.speed_min);
        WriteLE32(buf, m.speed_max);
        if (protocol_version >= 3) {
            WriteLE32(buf, m.brightness_min);
            WriteLE32(buf, m.brightness_max);
        }
        WriteLE32(buf, m.colors_min);
        WriteLE32(buf, m.colors_max);
        WriteLE32(buf, m.speed);
        if (protocol_version >= 3) {
            WriteLE32(buf, m.brightness);
        }
        WriteLE32(buf, m.direction);
        WriteLE32(buf, m.color_mode);
        WriteLE16(buf, static_cast<uint16_t>(m.colors.size()));
        for (const auto &c : m.colors) {
            WriteLE32(buf, c.ToWireRGB());
        }
    }

    bool ReadModeData(BinaryReader &r, Mode &mode, uint32_t protocol_version) {
        mode.name = r.ReadString();
        mode.value = r.ReadI32();
        mode.flags = r.ReadU32();
        mode.speed_min = r.ReadU32();
        mode.speed_max = r.ReadU32();
        if (protocol_version >= 3) {
            mode.brightness_min = r.ReadU32();
            mode.brightness_max = r.ReadU32();
        } else {
            mode.brightness_min = 0;
            mode.brightness_max = 100;
        }
        mode.colors_min = std::clamp(r.ReadU32(), 0u, 1000u);
        mode.colors_max = std::clamp(r.ReadU32(), mode.colors_min, 1000u);
        mode.speed = r.ReadU32();
        if (protocol_version >= 3) {
            mode.brightness = r.ReadU32();
        } else {
            mode.brightness = 100;
        }
        mode.direction = r.ReadU32();
        mode.color_mode = r.ReadU32();
        uint16_t num_colors = r.ReadU16();
        mode.colors.resize(num_colors);
        for (uint16_t i = 0; i < num_colors; ++i) {
            mode.colors[i] = Color(r.ReadU32());
        }
        if (r.IsOk()) {
            SanitizeMode(mode);
        }
        return r.IsOk();
    }

    bool ReadZoneData(BinaryReader &r, Zone &zone, uint32_t protocol_version) {
        zone.name = r.ReadString();
        zone.type = static_cast<ZoneType>(r.ReadI32());
        zone.leds_min = std::clamp(r.ReadU32(), 0u, 10000u);
        zone.leds_max = std::clamp(r.ReadU32(), zone.leds_min, 10000u);
        zone.leds_count = std::clamp(r.ReadU32(), zone.leds_min, zone.leds_max);

        uint16_t zone_matrix_len = r.ReadU16();
        if (zone_matrix_len > 0) {
            zone.matrix_map.height = r.ReadU32();
            zone.matrix_map.width = r.ReadU32();
            uint64_t total = static_cast<uint64_t>(zone.matrix_map.height) * static_cast<uint64_t>(zone.matrix_map.width);
            if (!r.IsOk() || total > (r.Remaining() / sizeof(uint32_t))) {
                r.SetError();
                return false;
            }
            uint32_t matrix_size = static_cast<uint32_t>(total);
            zone.matrix_map.matrix.resize(matrix_size);
            for (uint32_t i = 0; i < matrix_size; ++i) {
                zone.matrix_map.matrix[i] = r.ReadU32();
            }
        }

        if (protocol_version >= 4) {
            uint16_t num_segments = r.ReadU16();
            zone.segments.resize(num_segments);
            for (uint16_t s = 0; s < num_segments; ++s) {
                zone.segments[s].name = r.ReadString();
                zone.segments[s].type = r.ReadI32();
                zone.segments[s].start_idx = r.ReadU32();
                zone.segments[s].leds_count = std::clamp(r.ReadU32(), 0u, 1000u);
            }
        }

        if (protocol_version >= 5) {
            r.ReadU32(); // zone_flags
        }

        return r.IsOk();
    }

    bool ReadControllerData(BinaryReader &r, Controller &ctrl, uint32_t protocol_version) {
        r.ReadU32(); // data_size
        ctrl.type = static_cast<DeviceType>(r.ReadI32());
        ctrl.name = r.ReadString();
        if (protocol_version >= 1) {
            ctrl.vendor = r.ReadString();
        } else {
            ctrl.vendor.clear();
        }
        ctrl.description = r.ReadString();
        ctrl.version = r.ReadString();
        ctrl.serial = r.ReadString();
        ctrl.location = r.ReadString();

        uint16_t num_modes = std::clamp<uint16_t>(r.ReadU16(), 0, 1000);
        ctrl.active_mode = r.ReadI32();
        ctrl.modes.resize(num_modes);
        for (uint16_t m = 0; m < num_modes; ++m) {
            if (!ReadModeData(r, ctrl.modes[m], protocol_version)) return false;
        }

        uint16_t num_zones = std::clamp<uint16_t>(r.ReadU16(), 0, 1000);
        ctrl.zones.resize(num_zones);
        for (uint16_t z = 0; z < num_zones; ++z) {
            if (!ReadZoneData(r, ctrl.zones[z], protocol_version)) return false;
        }

        uint16_t num_leds = std::clamp<uint16_t>(r.ReadU16(), 0, 1000);
        ctrl.leds.resize(num_leds);
        for (uint16_t l = 0; l < num_leds; ++l) {
            ctrl.leds[l].name = r.ReadString();
            ctrl.leds[l].value = r.ReadU32();
        }

        uint16_t num_colors = std::clamp<uint16_t>(r.ReadU16(), 0, 1000);
        ctrl.colors.resize(num_colors);
        for (uint16_t c = 0; c < num_colors; ++c) {
            ctrl.colors[c] = Color(r.ReadU32());
        }

        if (protocol_version >= 5) {
            uint16_t num_led_display_names = r.ReadU16();
            for (uint16_t d = 0; d < num_led_display_names; ++d) {
                r.ReadString(); // led_display_name
            }
            r.ReadU32(); // flags
        }

        return r.IsOk();
    }

#if defined(_WIN32) || defined(_WIN64)
    struct WinsockInit {
        WinsockInit() {
            WSADATA wsa;
            WSAStartup(MAKEWORD(2, 2), &wsa);
        }
        ~WinsockInit() {
            WSACleanup();
        }
    };
    void EnsureSocketsInitialized() {
        static WinsockInit s_winsock;
    }
#else
    void EnsureSocketsInitialized() {
        static bool s_ignored = false;
        if (!s_ignored) {
            std::signal(SIGPIPE, SIG_IGN);
            s_ignored = true;
        }
    }
#endif

} // anonymous namespace

struct Client::Impl {
    socket_t sock = INVALID_SOCKET_VALUE;
    uint32_t protocol_version = 0;
    std::string last_error;

    Impl() {
        EnsureSocketsInitialized();
    }

    ~Impl() {
        Close();
    }

    void Close() {
        if (sock != INVALID_SOCKET_VALUE) {
            SOCKET_CLOSE(sock);
            sock = INVALID_SOCKET_VALUE;
        }
        protocol_version = 0;
    }

    bool WaitForWrite(int timeout_ms) {
        if (timeout_ms < 0) return false;
#if defined(_WIN32) || defined(_WIN64)
        fd_set wset;
        FD_ZERO(&wset);
        FD_SET(sock, &wset);
        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        int sel = select(static_cast<int>(sock + 1), nullptr, &wset, nullptr, &tv);
        return sel > 0;
#else
        struct pollfd pfd;
        pfd.fd = sock;
        pfd.events = POLLOUT;
        pfd.revents = 0;
        int p = poll(&pfd, 1, timeout_ms);
        return p > 0;
#endif
    }

    bool Send(const void *data, size_t len, int timeout_ms = 2000) {
        const char *ptr = reinterpret_cast<const char*>(data);
        size_t remaining = len;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
        while (remaining > 0) {
            auto now = std::chrono::steady_clock::now();
            if (now >= deadline) {
                last_error = "Socket send timed out";
                Close();
                return false;
            }
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
            if (!WaitForWrite(static_cast<int>(std::max<int64_t>(1, ms)))) {
                last_error = "Socket send timed out";
                Close();
                return false;
            }
#if defined(_WIN32) || defined(_WIN64)
            int sent = ::send(sock, ptr, static_cast<int>(remaining), 0);
#else
            ssize_t sent = ::send(sock, ptr, remaining, MSG_NOSIGNAL);
#endif
            if (sent <= 0) {
                last_error = "Socket send error: " + std::to_string(LAST_SOCK_ERR());
                Close();
                return false;
            }
            ptr += sent;
            remaining -= static_cast<size_t>(sent);
        }
        return true;
    }

    bool WaitForRead(int timeout_ms) {
        if (timeout_ms < 0) return false;
#if defined(_WIN32) || defined(_WIN64)
        fd_set rset;
        FD_ZERO(&rset);
        FD_SET(sock, &rset);
        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        int sel = select(static_cast<int>(sock + 1), &rset, nullptr, nullptr, &tv);
        return sel > 0;
#else
        struct pollfd pfd;
        pfd.fd = sock;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int p = poll(&pfd, 1, timeout_ms);
        return p > 0;
#endif
    }

    bool Recv(void *data, size_t len, const std::chrono::steady_clock::time_point *deadline = nullptr) {
        char *ptr = reinterpret_cast<char*>(data);
        size_t remaining = len;
        while (remaining > 0) {
            if (deadline) {
                auto now = std::chrono::steady_clock::now();
                if (now >= *deadline) {
                    last_error = "Socket recv timed out";
                    Close();
                    return false;
                }
                auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(*deadline - now).count();
                if (!WaitForRead(static_cast<int>(std::max<int64_t>(1, ms)))) {
                    last_error = "Socket recv timed out";
                    Close();
                    return false;
                }
            }
#if defined(_WIN32) || defined(_WIN64)
            int recvd = ::recv(sock, ptr, static_cast<int>(remaining), 0);
#else
            ssize_t recvd = ::recv(sock, ptr, remaining, 0);
#endif
            if (recvd <= 0) {
                last_error = "Socket recv error or remote disconnect: " + std::to_string(LAST_SOCK_ERR());
                Close();
                return false;
            }
            ptr += recvd;
            remaining -= static_cast<size_t>(recvd);
        }
        return true;
    }

    bool SendPacket(uint32_t dev_id, uint32_t pkt_id, const void *payload, uint32_t payload_size) {
        if (sock == INVALID_SOCKET_VALUE) {
            last_error = "Socket is not connected";
            return false;
        }

        uint8_t header[16];
        header[0] = 'O'; header[1] = 'R'; header[2] = 'G'; header[3] = 'B';
        header[4] = dev_id & 0xFF; header[5] = (dev_id >> 8) & 0xFF;
        header[6] = (dev_id >> 16) & 0xFF; header[7] = (dev_id >> 24) & 0xFF;
        header[8] = pkt_id & 0xFF; header[9] = (pkt_id >> 8) & 0xFF;
        header[10] = (pkt_id >> 16) & 0xFF; header[11] = (pkt_id >> 24) & 0xFF;
        header[12] = payload_size & 0xFF; header[13] = (payload_size >> 8) & 0xFF;
        header[14] = (payload_size >> 16) & 0xFF; header[15] = (payload_size >> 24) & 0xFF;

        if (!Send(header, sizeof(header))) return false;
        if (payload_size > 0 && payload != nullptr) {
            if (!Send(payload, payload_size)) return false;
        }
        return true;
    }

    bool ReadPacket(uint32_t &out_dev_id, uint32_t &out_pkt_id, std::vector<uint8_t> &out_payload, uint32_t timeout_ms) {
        if (sock == INVALID_SOCKET_VALUE) {
            last_error = "Socket is not connected";
            return false;
        }

        std::chrono::steady_clock::time_point deadline;
        const std::chrono::steady_clock::time_point *deadline_ptr = nullptr;
        if (timeout_ms > 0) {
            deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
            deadline_ptr = &deadline;
        }

        uint8_t header[16];
        if (!Recv(header, sizeof(header), deadline_ptr)) return false;

        if (header[0] != 'O' || header[1] != 'R' || header[2] != 'G' || header[3] != 'B') {
            last_error = "Invalid packet magic (expected 'ORGB')";
            Close();
            return false;
        }

        out_dev_id = ReadLE32(header + 4);
        out_pkt_id = ReadLE32(header + 8);
        uint32_t pkt_size = ReadLE32(header + 12);

        if(pkt_size > 1024 * 1024) {
            last_error = "Packet size too large: " + std::to_string(pkt_size);
            Close();
            return false;
        }

        out_payload.resize(pkt_size);
        if (pkt_size > 0) {
            if (!Recv(out_payload.data(), pkt_size, deadline_ptr)) {
                return false;
            }
        }
        return true;
    }
};

Client::Client() : impl(std::make_unique<Impl>()) {}
Client::~Client() = default;

Client::Client(Client &&) noexcept = default;
Client &Client::operator=(Client &&) noexcept = default;

bool Client::Connect(const std::string &host, uint16_t port, uint32_t timeout_ms) {
    Disconnect();

    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    struct addrinfo *result = nullptr;
    std::string port_str = std::to_string(port);
    int status = getaddrinfo(host.c_str(), port_str.c_str(), &hints, &result);
    if (status != 0 || result == nullptr) {
        impl->last_error = "Failed to resolve host: " + host;
        return false;
    }

    socket_t s = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (s == INVALID_SOCKET_VALUE) {
        impl->last_error = "Failed to create socket: " + std::to_string(LAST_SOCK_ERR());
        freeaddrinfo(result);
        return false;
    }

    // Set non-blocking for connect timeout
#if defined(_WIN32) || defined(_WIN64)
    u_long non_blocking = 1;
    ioctlsocket(s, FIONBIO, &non_blocking);
#else
    int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, flags | O_NONBLOCK);
#endif

    int conn_res = ::connect(s, result->ai_addr, static_cast<int>(result->ai_addrlen));
    freeaddrinfo(result);

    bool connected = false;
    if (conn_res == 0) {
        connected = true;
    } else {
#if defined(_WIN32) || defined(_WIN64)
        if (WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set wset, eset;
            FD_ZERO(&wset);
            FD_ZERO(&eset);
            FD_SET(s, &wset);
            FD_SET(s, &eset);
            struct timeval tv;
            tv.tv_sec = timeout_ms / 1000;
            tv.tv_usec = (timeout_ms % 1000) * 1000;
            int sel = select(static_cast<int>(s + 1), nullptr, &wset, &eset, &tv);
            if (sel > 0 && FD_ISSET(s, &wset) && !FD_ISSET(s, &eset)) {
                int err = 0;
                int errlen = sizeof(err);
                getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &errlen);
                if (err == 0) connected = true;
            }
        }
#else
        if (errno == EINPROGRESS) {
            struct pollfd pfd;
            pfd.fd = s;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            int p = poll(&pfd, 1, static_cast<int>(timeout_ms));
            if (p > 0 && !(pfd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                int err = 0;
                socklen_t errlen = sizeof(err);
                getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &errlen);
                if (err == 0) connected = true;
            }
        }
#endif
    }

    if (!connected) {
        impl->last_error = "Connection to OpenRGB server timed out or was refused (" + host + ":" + port_str + ")";
        SOCKET_CLOSE(s);
        return false;
    }

    // Restore blocking mode
#if defined(_WIN32) || defined(_WIN64)
    non_blocking = 0;
    ioctlsocket(s, FIONBIO, &non_blocking);
#else
    fcntl(s, F_SETFL, flags & ~O_NONBLOCK);
#endif

    // Disable Nagle's algorithm for immediate dispatch of lighting commands
    int nodelay = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay), sizeof(nodelay));

    impl->sock = s;
    impl->last_error.clear();
    return true;
}

void Client::Disconnect() {
    impl->Close();
}

bool Client::IsConnected() const {
    return impl->sock != INVALID_SOCKET_VALUE;
}

const std::string &Client::GetLastError() const {
    return impl->last_error;
}

uint32_t Client::GetProtocolVersion() const {
    return impl->protocol_version;
}

uint32_t Client::RequestProtocolVersion(uint32_t client_version) {
    if (!IsConnected()) return 0;

    uint8_t payload[4];
    payload[0] = client_version & 0xFF;
    payload[1] = (client_version >> 8) & 0xFF;
    payload[2] = (client_version >> 16) & 0xFF;
    payload[3] = (client_version >> 24) & 0xFF;

    if (!impl->SendPacket(0, NET_PACKET_ID_REQUEST_PROTOCOL_VERSION, payload, sizeof(payload))) {
        return 0;
    }

    uint32_t resp_dev_id = 0, resp_pkt_id = 0;
    std::vector<uint8_t> resp_payload;
    if (!impl->ReadPacket(resp_dev_id, resp_pkt_id, resp_payload, 3000)) {
        impl->last_error = "Timeout waiting for protocol version negotiation response";
        return 0;
    }

    if (resp_pkt_id != NET_PACKET_ID_REQUEST_PROTOCOL_VERSION || resp_payload.size() < 4) {
        impl->last_error = "Invalid protocol version response";
        return 0;
    }

    uint32_t server_version = ReadLE32(resp_payload.data());
    impl->protocol_version = std::min(client_version, server_version);
    return impl->protocol_version;
}

bool Client::SetClientName(const std::string &name) {
    if (!IsConnected()) return false;
    std::vector<uint8_t> payload;
    WriteString(payload, name);
    return impl->SendPacket(0, NET_PACKET_ID_SET_CLIENT_NAME, payload.data(), static_cast<uint32_t>(payload.size()));
}

int32_t Client::RequestControllerCount() {
    if (!IsConnected()) return -1;

    if (!impl->SendPacket(0, NET_PACKET_ID_REQUEST_CONTROLLER_COUNT, nullptr, 0)) {
        return -1;
    }

    uint32_t resp_dev_id = 0, resp_pkt_id = 0;
    std::vector<uint8_t> resp_payload;
    if (!impl->ReadPacket(resp_dev_id, resp_pkt_id, resp_payload, 3000)) {
        impl->last_error = "Timeout waiting for controller count response";
        return -1;
    }

    if (resp_pkt_id != NET_PACKET_ID_REQUEST_CONTROLLER_COUNT || resp_payload.size() < 4) {
        impl->last_error = "Invalid controller count response";
        return -1;
    }

    return static_cast<int32_t>(ReadLE32(resp_payload.data()));
}

bool Client::RequestControllerData(uint32_t dev_id, Controller &out_controller) {
    if (!IsConnected()) return false;

    uint8_t payload[4];
    payload[0] = impl->protocol_version & 0xFF;
    payload[1] = (impl->protocol_version >> 8) & 0xFF;
    payload[2] = (impl->protocol_version >> 16) & 0xFF;
    payload[3] = (impl->protocol_version >> 24) & 0xFF;

    if (!impl->SendPacket(dev_id, NET_PACKET_ID_REQUEST_CONTROLLER_DATA, payload, sizeof(payload))) {
        return false;
    }

    uint32_t resp_dev_id = 0, resp_pkt_id = 0;
    std::vector<uint8_t> resp_payload;
    if (!impl->ReadPacket(resp_dev_id, resp_pkt_id, resp_payload, 5000)) {
        impl->last_error = "Timeout waiting for controller data response";
        return false;
    }

    if (resp_pkt_id != NET_PACKET_ID_REQUEST_CONTROLLER_DATA || resp_dev_id != dev_id) {
        impl->last_error = "Mismatched packet in controller data response";
        return false;
    }

    BinaryReader r(resp_payload.data(), resp_payload.size());
    if (!ReadControllerData(r, out_controller, impl->protocol_version)) {
        impl->last_error = "Failed to deserialize controller data (corrupted or incomplete response)";
        return false;
    }

    return true;
}

bool Client::RescanDevices() {
    if (!IsConnected()) return false;
    return impl->SendPacket(0, NET_PACKET_ID_REQUEST_RESCAN_DEVICES, nullptr, 0);
}

int32_t Client::PollEvent(uint32_t timeout_ms) {
    if (!IsConnected()) return -1;

#if defined(_WIN32) || defined(_WIN64)
    fd_set rset;
    FD_ZERO(&rset);
    FD_SET(impl->sock, &rset);
    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    int sel = select(static_cast<int>(impl->sock + 1), &rset, nullptr, nullptr, &tv);
    if (sel < 0) {
        impl->Close();
        return -1;
    }
    if (sel == 0) return 0;
#else
    struct pollfd pfd;
    pfd.fd = impl->sock;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int p = poll(&pfd, 1, static_cast<int>(timeout_ms));
    if (p < 0) {
        impl->Close();
        return -1;
    }
    if (p == 0) return 0;
    if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
        impl->Close();
        return -1;
    }
#endif

    uint32_t dev_id = 0, pkt_id = 0;
    std::vector<uint8_t> payload;
    if (!impl->ReadPacket(dev_id, pkt_id, payload, 0)) {
        return -1;
    }

    return static_cast<int32_t>(pkt_id);
}

bool Client::UpdateLEDs(uint32_t dev_id, const Color *colors, uint16_t count) {
    if (!IsConnected() || colors == nullptr) return false;

    // OpenRGB server validates: if (header.pkt_size != data_size)
    // data_size includes sizeof(data_size) + sizeof(num_colors) + colors_bytes
    uint32_t data_size = 4 + 2 + static_cast<uint32_t>(count) * 4;
    uint32_t pkt_size = data_size;

    uint8_t combined_hdr[22];
    // 16-byte Packet Header
    combined_hdr[0] = 'O'; combined_hdr[1] = 'R'; combined_hdr[2] = 'G'; combined_hdr[3] = 'B';
    combined_hdr[4] = dev_id & 0xFF; combined_hdr[5] = (dev_id >> 8) & 0xFF;
    combined_hdr[6] = (dev_id >> 16) & 0xFF; combined_hdr[7] = (dev_id >> 24) & 0xFF;
    combined_hdr[8] = NET_PACKET_ID_RGBCONTROLLER_UPDATELEDS & 0xFF;
    combined_hdr[9] = (NET_PACKET_ID_RGBCONTROLLER_UPDATELEDS >> 8) & 0xFF;
    combined_hdr[10] = (NET_PACKET_ID_RGBCONTROLLER_UPDATELEDS >> 16) & 0xFF;
    combined_hdr[11] = (NET_PACKET_ID_RGBCONTROLLER_UPDATELEDS >> 24) & 0xFF;
    combined_hdr[12] = pkt_size & 0xFF;
    combined_hdr[13] = (pkt_size >> 8) & 0xFF;
    combined_hdr[14] = (pkt_size >> 16) & 0xFF;
    combined_hdr[15] = (pkt_size >> 24) & 0xFF;

    // data_size
    combined_hdr[16] = data_size & 0xFF;
    combined_hdr[17] = (data_size >> 8) & 0xFF;
    combined_hdr[18] = (data_size >> 16) & 0xFF;
    combined_hdr[19] = (data_size >> 24) & 0xFF;

    // num_colors
    combined_hdr[20] = count & 0xFF;
    combined_hdr[21] = (count >> 8) & 0xFF;

    if (!impl->Send(combined_hdr, sizeof(combined_hdr))) return false;
    if (count > 0) {
        if (!impl->Send(colors, count * sizeof(Color))) return false;
    }
    return true;
}

bool Client::UpdateLEDs(uint32_t dev_id, const std::vector<Color> &colors) {
    return UpdateLEDs(dev_id, colors.data(), static_cast<uint16_t>(colors.size()));
}

bool Client::UpdateZoneLEDs(uint32_t dev_id, uint32_t zone_id, const Color *colors, uint16_t count) {
    if (!IsConnected() || colors == nullptr) return false;

    // OpenRGB server validates: if (header.pkt_size != data_size)
    // data_size includes sizeof(data_size) + sizeof(zone_idx) + sizeof(num_colors) + colors_bytes
    uint32_t data_size = 4 + 4 + 2 + static_cast<uint32_t>(count) * 4;
    uint32_t pkt_size = data_size;

    uint8_t combined_hdr[26];
    // 16-byte Packet Header
    combined_hdr[0] = 'O'; combined_hdr[1] = 'R'; combined_hdr[2] = 'G'; combined_hdr[3] = 'B';
    combined_hdr[4] = dev_id & 0xFF; combined_hdr[5] = (dev_id >> 8) & 0xFF;
    combined_hdr[6] = (dev_id >> 16) & 0xFF; combined_hdr[7] = (dev_id >> 24) & 0xFF;
    combined_hdr[8] = NET_PACKET_ID_RGBCONTROLLER_UPDATEZONELEDS & 0xFF;
    combined_hdr[9] = (NET_PACKET_ID_RGBCONTROLLER_UPDATEZONELEDS >> 8) & 0xFF;
    combined_hdr[10] = (NET_PACKET_ID_RGBCONTROLLER_UPDATEZONELEDS >> 16) & 0xFF;
    combined_hdr[11] = (NET_PACKET_ID_RGBCONTROLLER_UPDATEZONELEDS >> 24) & 0xFF;
    combined_hdr[12] = pkt_size & 0xFF;
    combined_hdr[13] = (pkt_size >> 8) & 0xFF;
    combined_hdr[14] = (pkt_size >> 16) & 0xFF;
    combined_hdr[15] = (pkt_size >> 24) & 0xFF;

    // data_size
    combined_hdr[16] = data_size & 0xFF;
    combined_hdr[17] = (data_size >> 8) & 0xFF;
    combined_hdr[18] = (data_size >> 16) & 0xFF;
    combined_hdr[19] = (data_size >> 24) & 0xFF;

    // zone_idx
    combined_hdr[20] = zone_id & 0xFF;
    combined_hdr[21] = (zone_id >> 8) & 0xFF;
    combined_hdr[22] = (zone_id >> 16) & 0xFF;
    combined_hdr[23] = (zone_id >> 24) & 0xFF;

    // num_colors
    combined_hdr[24] = count & 0xFF;
    combined_hdr[25] = (count >> 8) & 0xFF;

    if (!impl->Send(combined_hdr, sizeof(combined_hdr))) return false;
    if (count > 0) {
        if (!impl->Send(colors, count * sizeof(Color))) return false;
    }
    return true;
}

bool Client::UpdateZoneLEDs(uint32_t dev_id, uint32_t zone_id, const std::vector<Color> &colors) {
    return UpdateZoneLEDs(dev_id, zone_id, colors.data(), static_cast<uint16_t>(colors.size()));
}

bool Client::UpdateSingleLED(uint32_t dev_id, int32_t led_id, Color color) {
    if (!IsConnected()) return false;

    uint8_t packet[24];
    // 16-byte Header
    packet[0] = 'O'; packet[1] = 'R'; packet[2] = 'G'; packet[3] = 'B';
    packet[4] = dev_id & 0xFF; packet[5] = (dev_id >> 8) & 0xFF;
    packet[6] = (dev_id >> 16) & 0xFF; packet[7] = (dev_id >> 24) & 0xFF;
    packet[8] = NET_PACKET_ID_RGBCONTROLLER_UPDATESINGLELED & 0xFF;
    packet[9] = (NET_PACKET_ID_RGBCONTROLLER_UPDATESINGLELED >> 8) & 0xFF;
    packet[10] = (NET_PACKET_ID_RGBCONTROLLER_UPDATESINGLELED >> 16) & 0xFF;
    packet[11] = (NET_PACKET_ID_RGBCONTROLLER_UPDATESINGLELED >> 24) & 0xFF;
    packet[12] = 8; packet[13] = 0; packet[14] = 0; packet[15] = 0;

    // Payload: led_idx (int32_t), color (uint32_t)
    uint32_t led_u = static_cast<uint32_t>(led_id);
    packet[16] = led_u & 0xFF; packet[17] = (led_u >> 8) & 0xFF;
    packet[18] = (led_u >> 16) & 0xFF; packet[19] = (led_u >> 24) & 0xFF;

    uint32_t wire_color = color.ToWireRGB();
    packet[20] = wire_color & 0xFF; packet[21] = (wire_color >> 8) & 0xFF;
    packet[22] = (wire_color >> 16) & 0xFF; packet[23] = (wire_color >> 24) & 0xFF;

    return impl->Send(packet, sizeof(packet));
}

bool Client::SetCustomMode(uint32_t dev_id) {
    if (!IsConnected()) return false;
    return impl->SendPacket(dev_id, NET_PACKET_ID_RGBCONTROLLER_SETCUSTOMMODE, nullptr, 0);
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfree-nonheap-object"
#endif

bool Client::UpdateMode(uint32_t dev_id, int32_t mode_idx, const Mode &mode) {
    if (!IsConnected()) return false;

    std::vector<uint8_t> mode_bytes;
    WriteModeData(mode_bytes, mode, impl->protocol_version);

    // OpenRGB server validates: if (header.pkt_size != data_size)
    // where data_size includes sizeof(data_size) + sizeof(mode_idx) + mode_bytes
    uint32_t data_size = 4 + 4 + static_cast<uint32_t>(mode_bytes.size());
    std::vector<uint8_t> payload;
    payload.reserve(data_size);

    WriteLE32(payload, data_size);
    WriteLE32(payload, mode_idx);
    payload.insert(payload.end(), mode_bytes.begin(), mode_bytes.end());

    return impl->SendPacket(dev_id, NET_PACKET_ID_RGBCONTROLLER_UPDATEMODE, payload.data(), static_cast<uint32_t>(payload.size()));
}

bool Client::SaveMode(uint32_t dev_id, int32_t mode_idx, const Mode &mode) {
    if (!IsConnected()) return false;

    std::vector<uint8_t> mode_bytes;
    WriteModeData(mode_bytes, mode, impl->protocol_version);

    uint32_t data_size = 4 + 4 + static_cast<uint32_t>(mode_bytes.size());
    std::vector<uint8_t> payload;
    payload.reserve(data_size);

    WriteLE32(payload, data_size);
    WriteLE32(payload, mode_idx);
    payload.insert(payload.end(), mode_bytes.begin(), mode_bytes.end());

    return impl->SendPacket(dev_id, NET_PACKET_ID_RGBCONTROLLER_SAVEMODE, payload.data(), static_cast<uint32_t>(payload.size()));
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

bool Client::SetClientFlags(uint32_t flags) {
    if (!IsConnected()) return false;

    uint8_t payload[4];
    payload[0] = flags & 0xFF;
    payload[1] = (flags >> 8) & 0xFF;
    payload[2] = (flags >> 16) & 0xFF;
    payload[3] = (flags >> 24) & 0xFF;

    return impl->SendPacket(0, NET_PACKET_ID_SET_CLIENT_FLAGS, payload, sizeof(payload));
}

bool Client::GetProfileList(std::vector<std::string> &out_profiles) {
    out_profiles.clear();
    if (!IsConnected()) return false;

    if (!impl->SendPacket(0, NET_PACKET_ID_PROFILEMANAGER_GET_PROFILE_LIST, nullptr, 0)) {
        return false;
    }

    uint32_t dev_id = 0, pkt_id = 0;
    std::vector<uint8_t> payload;
    if (!impl->ReadPacket(dev_id, pkt_id, payload, 3000)) {
        return false;
    }

    if (pkt_id != NET_PACKET_ID_PROFILEMANAGER_GET_PROFILE_LIST &&
        pkt_id != NET_PACKET_ID_PROFILEMANAGER_PROFILE_LIST_UPDATED) {
        impl->last_error = "Unexpected packet ID received for profile list: " + std::to_string(pkt_id);
        return false;
    }

    BinaryReader r(payload.data(), payload.size());
    r.ReadU32(); // total data_size
    uint16_t num_profiles = r.ReadU16();
    for (uint16_t i = 0; i < num_profiles && r.IsOk(); ++i) {
        out_profiles.push_back(r.ReadString());
    }

    return r.IsOk();
}

bool Client::SaveProfile(const std::string &name) {
    if (!IsConnected()) return false;
    // Protocol payload: null-terminated string (length = name.size() + 1)
    return impl->SendPacket(0, NET_PACKET_ID_PROFILEMANAGER_SAVE_PROFILE, name.c_str(), static_cast<uint32_t>(name.size() + 1));
}

bool Client::LoadProfile(const std::string &name) {
    if (!IsConnected()) return false;
    // Protocol payload: null-terminated string (length = name.size() + 1)
    return impl->SendPacket(0, NET_PACKET_ID_PROFILEMANAGER_LOAD_PROFILE, name.c_str(), static_cast<uint32_t>(name.size() + 1));
}

bool Client::DeleteProfile(const std::string &name) {
    if (!IsConnected()) return false;
    // Protocol payload: null-terminated string (length = name.size() + 1)
    return impl->SendPacket(0, NET_PACKET_ID_PROFILEMANAGER_DELETE_PROFILE, name.c_str(), static_cast<uint32_t>(name.size() + 1));
}

#ifdef OPENRGB_CLIENT_STANDALONE
} // namespace openrgb
#else
} // namespace Gorgon::Devices::RGB::OpenRGB::LowLevel
#endif
