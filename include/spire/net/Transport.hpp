#pragma once

#include "spire/net/Protocol.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>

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
    std::function<void(std::span<const std::uint8_t>)> onMessage;
    std::function<void(bool)> onConnectionChanged;
};

[[nodiscard]] std::unique_ptr<ITransport> createTcpTransport();

} // namespace spire::net
