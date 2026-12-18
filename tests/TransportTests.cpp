#include "spire/net/Transport.hpp"

#include <array>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using namespace spire::net;
using Bytes = std::vector<std::uint8_t>;

void checkTransport(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Loopback {
    std::unique_ptr<ITransport> server = createTcpTransport();
    std::unique_ptr<ITransport> client = createTcpTransport();
    std::uint16_t port = 0;

    Loopback() {
        static unsigned offset = 0;
        for (unsigned attempt = 0; attempt < 64; ++attempt) {
            port = static_cast<std::uint16_t>(46100u + offset++ % 64u);
            try {
                server->listen(port);
                return;
            } catch (const std::runtime_error&) {
                server = createTcpTransport();
            }
        }
        throw std::runtime_error("No loopback test port available");
    }
    template<class Predicate> void until(Predicate done) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(6);
        while (!done()) {
            if (server) server->poll();
            if (client) client->poll();
            if (std::chrono::steady_clock::now() > deadline) throw std::runtime_error("TCP callback timed out");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    void connect() {
        client->connect("127.0.0.1", port);
        until([this] { return server->connection() && client->connection(); });
        checkTransport(server->connection()->connected() && client->connection()->connected(), "connection inactive");
    }
};

void loopbackRoundTrip() {
    Loopback pair;
    bool clientReady = false, serverReady = false;
    pair.client->onConnectionChanged = [&](bool up) {
        clientReady = up && pair.client->connection() && pair.client->connection()->connected();
        pair.client->poll();
    };
    pair.server->onConnectionChanged = [&](bool up) {
        serverReady = up && pair.server->connection() && pair.server->connection()->connected();
    };
    pair.connect();
    checkTransport(serverReady && clientReady, "connection not ready during callback");
    Bytes request, reply;
    pair.server->onMessage = [&](auto data) {
        request.assign(data.begin(), data.end());
        pair.server->connection()->send(Bytes{2, 0, 0, 0, 7, 8});
    };
    pair.client->onMessage = [&](auto data) { reply.assign(data.begin(), data.end()); };
    pair.client->connection()->send(Bytes{3, 0, 0, 0, 1, 2, 3});
    pair.until([&] { return !reply.empty(); });
    checkTransport(request == Bytes{1, 2, 3} && reply == Bytes{7, 8}, "incorrect TCP payload");
}

void refusedConnect() {
    Loopback pair;
    pair.server.reset();
    int failures = 0;
    pair.client->onConnectionChanged = [&](bool up) { if (!up) ++failures; };
    pair.client->connect("127.0.0.1", pair.port);
    pair.until([&] { return failures != 0; });
    pair.client->poll();
    checkTransport(failures == 1 && !pair.client->connection(), "refusal notification incorrect");
}

void cancelConnect() {
    Loopback pair;
    int callbacks = 0;
    pair.client->onConnectionChanged = [&](bool) { ++callbacks; };
    pair.client->connect("127.0.0.1", pair.port);
    pair.client.reset();
    checkTransport(callbacks == 0, "cancelled connect notified during destruction");
}

void peerDisconnect() {
    Loopback pair;
    pair.connect();
    int closed = 0;
    pair.server->onConnectionChanged = [&](bool up) { if (!up) ++closed; };
    auto client = pair.client->connection();
    client->close(); client->close(); pair.client->close(); pair.client.reset();
    pair.until([&] { return closed > 0; });
    pair.server->close(); pair.server->close(); pair.server->poll();
    checkTransport(!client->connected() && !pair.server->connection()->connected() && closed == 1, "disconnect count");
}

void destroyInMessage() {
    Loopback pair;
    pair.connect();
    int messages = 0;
    auto saved = pair.server->connection();
    pair.server->onMessage = [&](auto) {
        ++messages;
        pair.server->poll();
        saved->send(Bytes{1, 0, 0, 0, 8});
        pair.server.reset();
    };
    pair.client->connection()->send(Bytes{1, 0, 0, 0, 4, 1, 0, 0, 0, 5});
    pair.until([&] { return !pair.server; });
    checkTransport(messages == 1 && !saved->connected(), "message delivered after destruction");
}

void destroyInConnectionChanged() {
    Loopback pair;
    bool connected = false;
    pair.client->onConnectionChanged = [&](bool up) {
        connected = up && pair.client->connection() && pair.client->connection()->connected();
        pair.client.reset();
    };
    pair.client->connect("127.0.0.1", pair.port);
    pair.until([&] { return !pair.client; });
    checkTransport(connected, "client destroyed before successful connect");
}

void oversizedFrameDisconnect() {
    Loopback pair;
    pair.connect();
    int closed = 0, messages = 0;
    pair.server->onConnectionChanged = [&](bool up) { if (!up) ++closed; };
    pair.server->onMessage = [&](auto) { ++messages; };
    pair.client->connection()->send(Bytes{1, 0, 16, 0, 1, 0, 0, 0, 42});
    pair.until([&] { return closed != 0; });
    pair.server->poll();
    checkTransport(closed == 1 && messages == 0 && !pair.server->connection()->connected(), "invalid frame accepted");
}
} // namespace

int runTransportTests(int& registered) {
    struct Test { const char* name; void (*run)(); };
    const Test tests[]{
        {"loopbackRoundTrip", loopbackRoundTrip},
        {"refusedConnect", refusedConnect},
        {"cancelConnect", cancelConnect},
        {"peerDisconnect", peerDisconnect},
        {"destroyInMessage", destroyInMessage},
        {"destroyInConnectionChanged", destroyInConnectionChanged},
        {"oversizedFrameDisconnect", oversizedFrameDisconnect},
    };
    int passed = 0;
    for (const auto& test : tests) {
        ++registered;
        try {
            test.run();
            ++passed;
            std::cout << "[PASS] " << test.name << '\n';
        } catch (const std::exception& error) {
            std::cerr << "[FAIL] " << test.name << ": " << error.what() << '\n';
        }
    }
    return passed;
}
