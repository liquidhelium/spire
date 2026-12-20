#pragma once

#include "spire/session/GameSession.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace spire::net {

inline constexpr std::uint32_t protocolVersion = 4;
inline constexpr std::uint32_t maxMessageBytes = 1u << 20;

enum class MessageKind : std::uint8_t {
    Request = 1,
    Update = 2,
    Hello = 3,
    RoomCommand = 4,
    RoomState = 5,
    RoomError = 6,
    Ping = 7,
    Pong = 8,
};

enum class LanRoomPhase : std::uint8_t {
    Idle = 0,
    Hosting = 1,
    Connecting = 2,
    Lobby = 3,
    InBattle = 4,
    Result = 5,
};

struct LanSeatState {
    session::ActorId seatId = 0;
    bool occupied = false;
    bool connected = false;
    std::string playerName;
    std::optional<game::CharacterId> character;
    bool ready = false;
    bool returnConfirmed = false;
};

enum class LanRoomCommandKind : std::uint8_t {
    SelectCharacter = 1,
    SetReady = 2,
    StartBattle = 3,
    ConfirmReturnLobby = 4,
    LeaveRoom = 5,
};

struct LanRoomCommand {
    LanRoomCommandKind kind = LanRoomCommandKind::SelectCharacter;
    std::optional<game::CharacterId> character;
    bool ready = false;
};

struct LanRoomState {
    std::uint64_t roomRevision = 0;
    std::uint64_t matchNumber = 0;
    LanRoomPhase phase = LanRoomPhase::Idle;
    session::ActorId assignedSeatId = 0;
    std::string activeBattleId;
    std::uint64_t activeSeed = 0;
    std::array<LanSeatState, 2> seats;
    std::string statusNotice;
};

enum class LanRoomErrorCode : std::uint8_t {
    None = 0,
    VersionMismatch = 1,
    RoomFull = 2,
    NotAllowed = 3,
    InvalidState = 4,
    NotReady = 5,
    PeerLeft = 6,
};

struct LanRoomError {
    LanRoomErrorCode code = LanRoomErrorCode::None;
    std::uint32_t expectedVersion = protocolVersion;
    std::string message;
};

struct WireMessage {
    MessageKind kind = MessageKind::Request;
    std::uint64_t requestId = 0;
    std::uint64_t sequence = 0;
    session::RequestContext context;
    std::optional<session::Request> request;
    std::optional<session::Update> update;
    std::string hello;
    std::optional<LanRoomCommand> roomCommand;
    std::optional<LanRoomState> roomState;
    std::optional<LanRoomError> roomError;
};

class MessageCodec {
public:
    [[nodiscard]] static std::vector<std::uint8_t> encode(const WireMessage&);
    [[nodiscard]] static std::vector<std::uint8_t> encodeFrame(const WireMessage&);
    [[nodiscard]] static std::optional<WireMessage> decode(std::span<const std::uint8_t>);
    [[nodiscard]] static std::optional<std::uint32_t> peekVersion(std::span<const std::uint8_t>);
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
