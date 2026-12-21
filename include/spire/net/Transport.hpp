#pragma once

#include "spire/net/Protocol.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace spire::net {

class IConnection {
public:
    virtual ~IConnection() = default;
    virtual void send(std::span<const std::uint8_t> bytes) = 0;
    virtual void close() = 0;
    [[nodiscard]] virtual bool connected() const = 0;
};

class ITransport {
public:
    virtual ~ITransport() = default;
    virtual void poll() = 0;
    virtual void listen(std::uint16_t port) = 0;
    virtual void connect(std::string_view host, std::uint16_t port) = 0;
    virtual void close() = 0;
    [[nodiscard]] virtual std::shared_ptr<IConnection> connection() const = 0;
    [[nodiscard]] virtual std::uint16_t boundPort() const { return 0; }
    std::function<void(std::span<const std::uint8_t>)> onMessage;
    std::function<void(bool)> onConnectionChanged;
    std::function<std::vector<std::uint8_t>()> onRejectExtraConnection;
};

struct LocalNetworkInterface {
    std::string name;
    std::string ipv4;
    bool isVirtual = false;
    bool isPhysicalLan = false;

    bool operator==(const LocalNetworkInterface&) const = default;
};

[[nodiscard]] std::unique_ptr<ITransport> createTcpTransport();
[[nodiscard]] std::vector<LocalNetworkInterface> rankLocalNetworkInterfaces(
    std::vector<LocalNetworkInterface> raw);
[[nodiscard]] std::vector<LocalNetworkInterface> detectLocalNetworkInterfaces();
[[nodiscard]] std::vector<std::string> detectLocalIPv4Addresses();
[[nodiscard]] bool isValidConnectIPv4(std::string_view host, bool allowLoopback = true);

} // namespace spire::net
