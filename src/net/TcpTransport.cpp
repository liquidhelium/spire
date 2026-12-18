#include "spire/net/Transport.hpp"

#include <uv.h>

#include <cstring>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace spire::net {
namespace {

struct SharedState;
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

void onConnection(uv_stream_t* server, int status) {
    auto* state = static_cast<SharedState*>(server->data);
    const auto keepAlive = state->shared_from_this();
    if (keepAlive->closing || state->clientInitialized) return;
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

} // namespace

std::unique_ptr<ITransport> createTcpTransport() { return std::make_unique<TcpTransport>(); }
} // namespace spire::net
