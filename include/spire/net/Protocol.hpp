#pragma once

#include "spire/session/GameSession.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace spire::net {

inline constexpr std::uint32_t protocolVersion = 2;
inline constexpr std::uint32_t maxMessageBytes = 1u << 20;
enum class MessageKind : std::uint8_t { Request = 1, Update = 2, Hello = 3 };

struct WireMessage {
    MessageKind kind = MessageKind::Request;
    std::uint64_t requestId = 0;
    std::uint64_t sequence = 0;
    session::RequestContext context;
    std::optional<session::Request> request;
    std::optional<session::Update> update;
    std::string hello;
};

class MessageCodec {
public:
    [[nodiscard]] static std::vector<std::uint8_t> encode(const WireMessage&);
    [[nodiscard]] static std::optional<WireMessage> decode(std::span<const std::uint8_t>);
};

// TCP framing: uint32 length, then a length-delimited encoded payload.
class FrameBuffer {
public:
    void append(std::span<const std::uint8_t>);
    [[nodiscard]] std::optional<std::vector<std::uint8_t>> next();
    [[nodiscard]] bool failed() const noexcept { return failed_; }
    void reset() { failed_ = false; data_.clear(); }
private:
    bool failed_ = false;
    std::vector<std::uint8_t> data_;
};

} // namespace spire::net
