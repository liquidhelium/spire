#include "spire/net/Transport.hpp"

#include <uv.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace spire::net {
namespace {

struct SharedState;
struct ExtraClient {
    uv_tcp_t handle{};
    uv_write_t writeReq{};
    uv_shutdown_t shutdownReq{};
    std::vector<char> data;
    SharedState* state = nullptr;
    bool closing = false;
};

void closeExtraClient(ExtraClient* extra);

struct TcpConnection final : IConnection {
    explicit TcpConnection(const std::shared_ptr<SharedState>& state) : owner(state) {}
    void send(std::span<const std::uint8_t>) override;
    void close() override;
    bool connected() const override;
    std::weak_ptr<SharedState> owner;
};

struct SharedState : std::enable_shared_from_this<SharedState> {
    uv_loop_t loop{};
    uv_tcp_t server{};
    uv_tcp_t client{};
    bool serverInitialized = false;
    bool serverListening = false;
    bool clientInitialized = false;
    bool clientConnecting = false;
    bool clientConnected = false;
    bool closing = false;
    bool inPoll = false;
    std::shared_ptr<TcpConnection> connection;
    ITransport* transport = nullptr;
    FrameBuffer frames;
    std::vector<ExtraClient*> extraClients;

    SharedState() {
        if (uv_loop_init(&loop) != 0) throw std::runtime_error("Cannot initialize TCP loop");
    }
    ~SharedState() {
        closeAll();
        uv_run(&loop, UV_RUN_DEFAULT);
        uv_loop_close(&loop);
    }
    bool initClient() {
        if (uv_tcp_init(&loop, &client) != 0) return false;
        clientInitialized = true;
        client.data = this;
        return true;
    }
    void closeAll() {
        closing = true;
        serverListening = clientConnecting = clientConnected = false;
        const auto closeHandle = [](uv_tcp_t& tcp, bool initialized) {
            auto* handle = reinterpret_cast<uv_handle_t*>(&tcp);
            if (initialized && !uv_is_closing(handle)) uv_close(handle, nullptr);
        };
        closeHandle(server, serverInitialized);
        closeHandle(client, clientInitialized);
        const auto extras = extraClients;
        for (auto* extra : extras) {
            closeExtraClient(extra);
        }
    }
    void notify(bool connected) {
        if (!closing && transport && transport->onConnectionChanged) {
            auto callback = transport->onConnectionChanged;
            callback(connected);
        }
    }
    void fail() {
        if (closing) return;
        const bool wasOpen = clientConnected || clientConnecting || serverListening;
        clientConnected = clientConnecting = serverListening = false;
        if (wasOpen) notify(false);
        closeAll();
    }
    void startReading();
};

void TcpConnection::close() {
    if (auto state = owner.lock()) state->closeAll();
}
bool TcpConnection::connected() const {
    const auto state = owner.lock();
    return state && state->clientConnected && !state->closing;
}

struct WriteRequest {
    uv_write_t request{};
    SharedState* state = nullptr;
    std::vector<char> data;
};

void afterWrite(uv_write_t* request, int status) {
    const std::unique_ptr<WriteRequest> write(static_cast<WriteRequest*>(request->data));
    auto* state = write->state;
    const auto keepAlive = state->shared_from_this();
    if (status < 0) keepAlive->fail();
}

void TcpConnection::send(std::span<const std::uint8_t> bytes) {
    const auto state = owner.lock();
    if (!state || !state->clientConnected || bytes.empty()) return;
    if constexpr (sizeof(std::size_t) > sizeof(unsigned int)) {
        if (bytes.size() > (std::numeric_limits<unsigned int>::max)()) { state->fail(); return; }
    }
    auto write = std::make_unique<WriteRequest>();
    write->state = state.get();
    write->data.resize(bytes.size());
    std::memcpy(write->data.data(), bytes.data(), bytes.size());
    write->request.data = write.get();
    auto buffer = uv_buf_init(write->data.data(), static_cast<unsigned int>(bytes.size()));
    if (uv_write(&write->request, reinterpret_cast<uv_stream_t*>(&state->client), &buffer, 1, afterWrite) != 0) {
        state->fail();
        return;
    }
    (void)write.release(); // Completion owns both the request and the bytes.
}

void allocBuffer(uv_handle_t* handle, std::size_t, uv_buf_t* buffer) {
    const auto keepAlive = static_cast<SharedState*>(handle->data)->shared_from_this();
    if (keepAlive->closing) { *buffer = uv_buf_init(nullptr, 0); return; }
    *buffer = uv_buf_init(new char[16384], 16384);
}

void onRead(uv_stream_t* stream, ssize_t count, const uv_buf_t* buffer) {
    auto* state = static_cast<SharedState*>(stream->data);
    const auto keepAlive = state->shared_from_this();
    const std::unique_ptr<char[]> storage(buffer->base);
    if (keepAlive->closing) return;
    if (count < 0 && count != UV_EAGAIN) { state->fail(); return; }
    if (count <= 0) return;
    state->frames.append({reinterpret_cast<const std::uint8_t*>(buffer->base), static_cast<std::size_t>(count)});
    while (!state->closing && state->transport) {
        auto bytes = state->frames.next();
        if (!bytes) break;
        // The callback may destroy the transport, including its std::function.
        auto callback = state->transport->onMessage;
        if (callback) callback(*bytes);
    }
    if (state->frames.failed()) state->fail();
}

void SharedState::startReading() {
    connection = std::make_shared<TcpConnection>(shared_from_this());
    clientConnecting = false;
    clientConnected = true;
    if (uv_read_start(reinterpret_cast<uv_stream_t*>(&client), allocBuffer, onRead) != 0) {
        fail();
        return;
    }
    notify(true);
}

void onExtraClosed(uv_handle_t* handle) {
    auto* extra = static_cast<ExtraClient*>(handle->data);
    if (!extra) return;
    if (extra->state) {
        std::erase(extra->state->extraClients, extra);
    }
    delete extra;
}

void closeExtraClient(ExtraClient* extra) {
    if (!extra || extra->closing) return;
    auto* handle = reinterpret_cast<uv_handle_t*>(&extra->handle);
    if (!uv_is_closing(handle)) {
        extra->closing = true;
        uv_close(handle, onExtraClosed);
    }
}

void onExtraShutdown(uv_shutdown_t* request, int /*status*/) {
    auto* extra = static_cast<ExtraClient*>(request->data);
    if (!extra) return;
    closeExtraClient(extra);
}

void afterExtraWrite(uv_write_t* request, int status) {
    auto* extra = static_cast<ExtraClient*>(request->data);
    if (!extra || extra->closing) return;
    if (status < 0) {
        closeExtraClient(extra);
        return;
    }
    extra->shutdownReq.data = extra;
    if (uv_shutdown(&extra->shutdownReq, reinterpret_cast<uv_stream_t*>(&extra->handle), onExtraShutdown) != 0) {
        closeExtraClient(extra);
    }
}

void allocExtraBuffer(uv_handle_t*, std::size_t, uv_buf_t* buffer) {
    *buffer = uv_buf_init(new char[1024], 1024);
}

void onExtraRead(uv_stream_t* stream, ssize_t count, const uv_buf_t* buffer) {
    const std::unique_ptr<char[]> storage(buffer->base);
    if (count < 0) {
        auto* extra = static_cast<ExtraClient*>(stream->data);
        closeExtraClient(extra);
    }
}

void onConnection(uv_stream_t* server, int status) {
    auto* state = static_cast<SharedState*>(server->data);
    const auto keepAlive = state->shared_from_this();
    if (keepAlive->closing) return;
    if (state->clientInitialized) {
        if (status < 0) return;
        auto extra = std::make_unique<ExtraClient>();
        extra->state = state;
        if (uv_tcp_init(&state->loop, &extra->handle) != 0) return;
        extra->handle.data = extra.get();
        if (uv_accept(server, reinterpret_cast<uv_stream_t*>(&extra->handle)) != 0) {
            auto* raw = extra.release();
            state->extraClients.push_back(raw);
            closeExtraClient(raw);
            return;
        }
        auto* raw = extra.release();
        state->extraClients.push_back(raw);

        std::vector<std::uint8_t> rejectBytes;
        if (state->transport && state->transport->onRejectExtraConnection) {
            auto callback = state->transport->onRejectExtraConnection;
            rejectBytes = callback();
        }
        if (keepAlive->closing || raw->closing) {
            closeExtraClient(raw);
            return;
        }
        if (!rejectBytes.empty()) {
            if constexpr (sizeof(std::size_t) > sizeof(unsigned int)) {
                if (rejectBytes.size() > (std::numeric_limits<unsigned int>::max)()) {
                    closeExtraClient(raw);
                    return;
                }
            }
            raw->data.resize(rejectBytes.size());
            std::memcpy(raw->data.data(), rejectBytes.data(), rejectBytes.size());
            (void)uv_read_start(reinterpret_cast<uv_stream_t*>(&raw->handle), allocExtraBuffer, onExtraRead);
            raw->writeReq.data = raw;
            auto buffer = uv_buf_init(raw->data.data(), static_cast<unsigned int>(raw->data.size()));
            if (uv_write(&raw->writeReq, reinterpret_cast<uv_stream_t*>(&raw->handle), &buffer, 1, afterExtraWrite) != 0) {
                closeExtraClient(raw);
            }
            return;
        }
        closeExtraClient(raw);
        return;
    }
    if (status < 0 || !state->initClient() || uv_accept(server, reinterpret_cast<uv_stream_t*>(&state->client)) != 0) {
        state->fail();
        return;
    }
    state->startReading();
}

void onConnect(uv_connect_t* request, int status) {
    auto* state = static_cast<SharedState*>(request->data);
    const auto keepAlive = state->shared_from_this();
    delete request;
    if (keepAlive->closing) return;
    if (status < 0) { state->fail(); return; }
    state->startReading();
}

class TcpTransport final : public ITransport {
public:
    TcpTransport() : state_(std::make_shared<SharedState>()) { state_->transport = this; }
    ~TcpTransport() override {
        state_->closing = true;
        state_->transport = nullptr;
        state_->closeAll();
        // Drain cancellations while shared_from_this() is still valid. If destruction
        // happened inside a callback, the outer poll owns this responsibility.
        if (!state_->inPoll) uv_run(&state_->loop, UV_RUN_DEFAULT);
    }
    void poll() override {
        auto keepAlive = state_->shared_from_this();
        if (keepAlive->inPoll) return;
        keepAlive->inPoll = true;
        uv_run(&keepAlive->loop, UV_RUN_NOWAIT);
        if (keepAlive->closing) uv_run(&keepAlive->loop, UV_RUN_DEFAULT);
        keepAlive->inPoll = false;
    }
    void listen(std::uint16_t port) override {
        auto state = prepare();
        if (!state) return;
        sockaddr_in address{};
        if (uv_ip4_addr("0.0.0.0", port, &address) != 0) throw std::runtime_error("Invalid listen address");
        if (uv_tcp_init(&state->loop, &state->server) != 0) throw std::runtime_error("Cannot initialize server");
        state->serverInitialized = true;
        state->server.data = state.get();
        if (uv_tcp_bind(&state->server, reinterpret_cast<const sockaddr*>(&address), 0) != 0 ||
            uv_listen(reinterpret_cast<uv_stream_t*>(&state->server), 16, onConnection) != 0) {
            state->closeAll();
            throw std::runtime_error("Cannot listen on port");
        }
        state->serverListening = true;
    }
    void connect(std::string_view host, std::uint16_t port) override {
        auto state = prepare();
        if (!state) return;
        sockaddr_in address{};
        if (uv_ip4_addr(std::string(host).c_str(), port, &address) != 0) throw std::runtime_error("Invalid host address");
        state->clientConnecting = true;
        if (!state->initClient()) { state->fail(); return; }
        auto request = std::make_unique<uv_connect_t>();
        request->data = state.get();
        if (uv_tcp_connect(request.get(), &state->client, reinterpret_cast<const sockaddr*>(&address), onConnect) != 0) {
            state->fail();
            return;
        }
        (void)request.release();
    }
    void close() override { state_->closeAll(); }
    std::shared_ptr<IConnection> connection() const override { return state_->connection; }
    std::uint16_t boundPort() const override {
        if (!state_->serverListening || !state_->serverInitialized || state_->closing) return 0;
        sockaddr_storage storage{};
        int namelen = static_cast<int>(sizeof(storage));
        if (uv_tcp_getsockname(&state_->server, reinterpret_cast<sockaddr*>(&storage), &namelen) != 0) {
            return 0;
        }
        if (storage.ss_family == AF_INET) {
            const auto* addr4 = reinterpret_cast<const sockaddr_in*>(&storage);
            return static_cast<std::uint16_t>(ntohs(addr4->sin_port));
        }
        if (storage.ss_family == AF_INET6) {
            const auto* addr6 = reinterpret_cast<const sockaddr_in6*>(&storage);
            return static_cast<std::uint16_t>(ntohs(addr6->sin6_port));
        }
        return 0;
    }
private:
    std::shared_ptr<SharedState> prepare() {
        if (state_->closing) {
            if (state_->inPoll) return {};
            uv_run(&state_->loop, UV_RUN_DEFAULT);
            state_->transport = nullptr;
            state_ = std::make_shared<SharedState>();
            state_->transport = this;
        }
        if (state_->clientInitialized || state_->serverInitialized) return {};
        return state_;
    }
    std::shared_ptr<SharedState> state_;
};

bool parseIPv4Octets(std::string_view host, std::array<std::uint8_t, 4>& octets) {
    if (host.empty()) return false;

    std::size_t pos = 0;
    for (std::size_t part = 0; part < 4; ++part) {
        if (part > 0) {
            if (pos >= host.size() || host[pos] != '.') return false;
            ++pos;
        }
        if (pos >= host.size()) return false;
        const std::size_t start = pos;
        int value = 0;
        while (pos < host.size() && host[pos] >= '0' && host[pos] <= '9') {
            value = value * 10 + (host[pos] - '0');
            if (value > 255) return false;
            ++pos;
        }
        const std::size_t len = pos - start;
        if (len == 0 || len > 3) return false;
        if (len > 1 && host[start] == '0') return false;
        octets[part] = static_cast<std::uint8_t>(value);
    }
    return pos == host.size();
}

std::string toLowerAscii(std::string_view text) {
    std::string out(text);
    for (char& ch : out) {
        const auto uch = static_cast<unsigned char>(ch);
        if (uch >= 'A' && uch <= 'Z') {
            ch = static_cast<char>(uch + ('a' - 'A'));
        }
    }
    return out;
}

bool containsAnyKeyword(std::string_view haystack, std::span<const std::string_view> keywords) {
    for (const std::string_view kw : keywords) {
        if (haystack.find(kw) != std::string_view::npos) {
            return true;
        }
    }
    return false;
}

int computeInterfacePriorityTier(const LocalNetworkInterface& iface, const std::array<std::uint8_t, 4>& octets) {
    const std::uint8_t a = octets[0];
    const std::uint8_t b = octets[1];
    const bool is192 = (a == 192 && b == 168);
    const bool is10or172 = (a == 10) || (a == 172 && b >= 16 && b <= 31);
    const bool isPrivate = is192 || is10or172;

    if (!iface.isVirtual) {
        if (iface.isPhysicalLan && is192) return 0;
        if (iface.isPhysicalLan && is10or172) return 1;
        if (is192) return 2;
        if (is10or172) return 3;
        if (iface.isPhysicalLan) return 4;
        return 5;
    }
    return isPrivate ? 6 : 7;
}

} // namespace

std::unique_ptr<ITransport> createTcpTransport() { return std::make_unique<TcpTransport>(); }

std::vector<LocalNetworkInterface> rankLocalNetworkInterfaces(std::vector<LocalNetworkInterface> raw) {
    static constexpr std::array<std::string_view, 29> kVirtualKeywords = {
        "vethernet",
        "wsl",
        "hyper-v",
        "vmware",
        "vmnet",
        "virtualbox",
        "vbox",
        "tailscale",
        "zerotier",
        "wireguard",
        "wintun",
        "clash",
        "mihomo",
        "sing-box",
        "tun",
        "tap",
        "openvpn",
        "radmin",
        "hamachi",
        "docker",
        "podman",
        "loopback",
        "npcap",
        "bluetooth",
        "蓝牙",
        "teredo",
        "isatap",
        "virtual",
        "vpn",
    };

    static constexpr std::array<std::string_view, 10> kPhysicalLanKeywords = {
        "wlan",
        "wi-fi",
        "wifi",
        "wireless",
        "无线",
        "ethernet",
        "以太网",
        "本地连接",
        "local area connection",
        "lan",
    };

    struct RankedEntry {
        LocalNetworkInterface iface;
        int tier = 7;
    };

    std::vector<RankedEntry> entries;
    entries.reserve(raw.size());

    for (auto& iface : raw) {
        std::array<std::uint8_t, 4> octets{};
        if (!parseIPv4Octets(iface.ipv4, octets)) continue;

        const std::uint8_t a = octets[0];
        const std::uint8_t b = octets[1];
        const std::uint8_t c = octets[2];
        const std::uint8_t d = octets[3];
        if (a == 0 && b == 0 && c == 0 && d == 0) continue;
        if (a == 127) continue;
        if (a == 169 && b == 254) continue;

        const std::string lowerName = toLowerAscii(iface.name);
        // 198.18.0.0/15 is reserved for benchmarking / proxy FakeIP; 100.64.0.0/10 (CGNAT) is used by both
        // real campus Wi-Fi (WLAN/Ethernet) and VPNs like Tailscale, so classify 100.64/10 by adapter name.
        const bool isFakeIpRange = (a == 198 && (b == 18 || b == 19));
        const bool hasVirtualHint = containsAnyKeyword(lowerName, kVirtualKeywords);
        const bool isVirtual = isFakeIpRange || hasVirtualHint;
        const bool hasPhysicalHint = !isVirtual && containsAnyKeyword(lowerName, kPhysicalLanKeywords);

        iface.isVirtual = isVirtual;
        iface.isPhysicalLan = hasPhysicalHint;

        const int tier = computeInterfacePriorityTier(iface, octets);
        entries.push_back(RankedEntry{std::move(iface), tier});
    }

    std::stable_sort(entries.begin(), entries.end(), [](const RankedEntry& lhs, const RankedEntry& rhs) {
        return lhs.tier < rhs.tier;
    });

    std::vector<LocalNetworkInterface> ranked;
    ranked.reserve(entries.size());
    std::unordered_set<std::string> seen;
    seen.reserve(entries.size());

    for (auto& entry : entries) {
        if (seen.insert(entry.iface.ipv4).second) {
            ranked.push_back(std::move(entry.iface));
        }
    }
    return ranked;
}

std::vector<LocalNetworkInterface> detectLocalNetworkInterfaces() {
    uv_interface_address_t* interfaces = nullptr;
    int count = 0;
    if (uv_interface_addresses(&interfaces, &count) != 0) {
        return {};
    }

    std::vector<LocalNetworkInterface> raw;
    if (count > 0) {
        raw.reserve(static_cast<std::size_t>(count));
    }

    for (int i = 0; i < count; ++i) {
        const auto& iface = interfaces[i];
        if (iface.is_internal) continue;
        if (iface.address.address4.sin_family != AF_INET) continue;

        char buf[INET_ADDRSTRLEN]{};
        if (uv_ip4_name(&iface.address.address4, buf, sizeof(buf)) != 0) continue;

        const std::uint32_t hostOrder = ntohl(iface.address.address4.sin_addr.s_addr);
        const std::uint8_t a = static_cast<std::uint8_t>((hostOrder >> 24) & 0xFFu);
        const std::uint8_t b = static_cast<std::uint8_t>((hostOrder >> 16) & 0xFFu);
        const std::uint8_t c = static_cast<std::uint8_t>((hostOrder >> 8) & 0xFFu);
        const std::uint8_t d = static_cast<std::uint8_t>(hostOrder & 0xFFu);

        if (a == 0 && b == 0 && c == 0 && d == 0) continue;
        if (a == 127) continue;
        if (a == 169 && b == 254) continue;

        LocalNetworkInterface entry;
        entry.name = iface.name ? std::string(iface.name) : std::string();
        entry.ipv4 = std::string(buf);
        raw.push_back(std::move(entry));
    }

    if (interfaces) {
        uv_free_interface_addresses(interfaces, count);
    }

    return rankLocalNetworkInterfaces(std::move(raw));
}

std::vector<std::string> detectLocalIPv4Addresses() {
    auto interfaces = detectLocalNetworkInterfaces();
    std::vector<std::string> addresses;
    addresses.reserve(interfaces.size());
    for (auto& iface : interfaces) {
        addresses.push_back(std::move(iface.ipv4));
    }
    return addresses;
}

bool isValidConnectIPv4(std::string_view host, bool allowLoopback) {
    std::array<std::uint8_t, 4> octets{};
    if (!parseIPv4Octets(host, octets)) return false;

    sockaddr_in addr{};
    if (uv_ip4_addr(std::string(host).c_str(), 0, &addr) != 0) return false;

    if (octets[0] == 0 && octets[1] == 0 && octets[2] == 0 && octets[3] == 0) return false;
    if (octets[0] >= 224) return false;
    if (!allowLoopback && octets[0] == 127) return false;
    return true;
}

} // namespace spire::net
