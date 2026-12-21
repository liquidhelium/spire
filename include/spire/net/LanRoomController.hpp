#pragma once

#include "spire/net/Protocol.hpp"
#include "spire/net/RemoteGameSession.hpp"
#include "spire/net/Transport.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace spire::net {

inline constexpr std::uint16_t kDefaultLanPort = 24680;
inline constexpr session::ActorId kHostSeatId = 1;
inline constexpr session::ActorId kGuestSeatId = 2;

enum class LanRole : std::uint8_t {
    None = 0,
    Host = 1,
    Guest = 2,
};

struct LanLobbyView {
    LanRole role = LanRole::None;
    LanRoomPhase phase = LanRoomPhase::Idle;
    session::ActorId localSeatId = 0;
    std::uint16_t port = kDefaultLanPort;
    std::vector<LocalNetworkInterface> hostInterfaces;
    std::size_t selectedHostAddressIndex = 0;
    std::vector<std::string> hostLanAddresses;
    std::string primaryHostAddress;
    std::string connectedHostIp;
    std::array<LanSeatState, 2> seats;
    std::uint64_t roomRevision = 0;
    std::uint64_t matchNumber = 0;
    std::string activeBattleId;
    std::string statusText;
    std::string lastError;
    bool disconnected = false;
    std::string disconnectReason;

    // Action permissions computed for the local player (for UI bindings).
    bool canCreateRoom = false;
    bool canJoinRoom = false;
    bool canSelectCharacter = false;
    bool canToggleReady = false;
    bool canStartBattle = false;
    bool canConfirmReturn = false;
    bool canLeaveRoom = false;

    [[nodiscard]] bool shouldReturnToLobby() const noexcept {
        return !disconnected && (phase == LanRoomPhase::Lobby || phase == LanRoomPhase::Hosting);
    }
};

using TransportFactory = std::function<std::unique_ptr<ITransport>()>;
using InterfaceDetector = std::function<std::vector<LocalNetworkInterface>()>;
[[nodiscard]] std::size_t activeLanRoomCount() noexcept;

class LanRoomController {
public:
    explicit LanRoomController(TransportFactory transportFactory = createTcpTransport,
                               InterfaceDetector detectInterfaces = detectLocalNetworkInterfaces);
    ~LanRoomController();

    LanRoomController(const LanRoomController&) = delete;
    LanRoomController& operator=(const LanRoomController&) = delete;

    // Non-blocking frame tick. Must be called every frame regardless of scene or animations.
    void poll(float dtSeconds = 0.0f);

    // Room lifecycle & lobby actions (UI entry points).
    bool hostRoom(std::uint16_t port = kDefaultLanPort, std::string playerName = "房主");
    bool joinRoom(std::string_view hostIp, std::uint16_t port = kDefaultLanPort,
                  std::string playerName = "访客", bool allowLoopback = true);
    void selectCharacter(game::CharacterId character);
    void setReady(bool ready);
    void startBattle(std::optional<std::uint64_t> seedOverride = std::nullopt);
    void confirmReturnToLobby();
    // Returns true only when the host's advertised interface list changed.
    bool refreshHostInterfaces();
    void selectHostAddress(std::size_t index);
    [[nodiscard]] std::string formattedHostAddress(std::size_t index) const;
    void leaveRoom();
    void clearDisconnectNotice();

    // State queries for UI & tests.
    [[nodiscard]] LanLobbyView view() const;
    [[nodiscard]] LanRole role() const noexcept { return role_; }
    [[nodiscard]] LanRoomPhase phase() const noexcept { return roomState_.phase; }
    [[nodiscard]] session::ActorId localSeatId() const noexcept { return localSeatId_; }
    [[nodiscard]] std::uint16_t boundPort() const noexcept { return boundPort_; }
    [[nodiscard]] std::shared_ptr<session::IGameSession> activeSession() const;
    [[nodiscard]] bool hasReadyBattleSession() const;

    // Test & diagnostic helpers.
    void setBaseSeed(std::uint64_t seed) noexcept { baseSeed_ = seed; }
    void setTimeouts(std::chrono::milliseconds handshakeTimeout,
                     std::chrono::milliseconds heartbeatInterval,
                     std::chrono::milliseconds heartbeatTimeout);
    void setHeartbeatEnabled(bool enabled) noexcept { heartbeatEnabled_ = enabled; }
    void setDetectedInterfacesForTest(std::vector<LocalNetworkInterface> interfaces);
    // Sends a raw wire message on the current connection (used by protocol/authority tests).
    bool sendRawFrameForTest(std::span<const std::uint8_t> framedBytes);

private:
    using Clock = std::chrono::steady_clock;

    void resetInternalState(bool keepNotice);
    void setPhase(LanRoomPhase phase);
    void teardownTransport();
    bool startHostListening(std::uint16_t port);
    void bindTransportCallbacks();

    void onTransportConnectionChanged(bool connected);
    void onTransportMessage(std::span<const std::uint8_t> bytes);

    void handleHostMessage(std::span<const std::uint8_t> bytes);
    void handleGuestMessage(std::span<const std::uint8_t> bytes);
    void handleHostRoomCommand(session::ActorId senderSeat, const LanRoomCommand& cmd);
    void handleHostStartBattle(session::ActorId senderSeat, std::optional<std::uint64_t> seedOverride);

    void sendWire(const WireMessage& message);
    void sendRoomStateToGuest();
    void sendRoomErrorToGuest(LanRoomErrorCode code, std::string message);
    void syncHostBattleCompletion();
    void handleGuestDisconnectedOnHost(std::string reason);
    void reopenHostAfterGuestDisconnect(std::string reason);
    void triggerFatalDisconnect(std::string reason);
    void updateHostAddressDisplay(std::vector<LocalNetworkInterface> interfaces);

    TransportFactory transportFactory_;
    InterfaceDetector detectInterfaces_;
    std::unique_ptr<ITransport> transport_;
    std::shared_ptr<HostGameSession> hostSession_;
    std::shared_ptr<session::IGameSession> localHostAdapter_;
    std::shared_ptr<RemoteGameSession> remoteSession_;

    LanRole role_ = LanRole::None;
    session::ActorId localSeatId_ = 0;
    std::uint16_t requestedPort_ = kDefaultLanPort;
    std::uint16_t boundPort_ = 0;
    std::string localPlayerName_;
    std::string connectedHostIp_;
    std::vector<LocalNetworkInterface> hostInterfaces_;
    std::size_t selectedHostAddressIndex_ = 0;
    std::vector<std::string> hostLanAddresses_;
    std::string primaryHostAddress_;

    LanRoomState roomState_;
    std::string statusText_;
    std::string lastError_;
    bool disconnected_ = false;
    std::string disconnectReason_;

    bool inPoll_ = false;
    std::optional<std::string> pendingReopenReason_;
    std::optional<std::string> pendingFatalDisconnectReason_;
    std::optional<std::string> pendingConnectError_;
    bool guestTcpConnected_ = false;
    bool handshakeCompleted_ = false;
    bool heartbeatEnabled_ = true;
    std::uint64_t baseSeed_ = 2026;
    std::uint64_t pingSequence_ = 0;

    Clock::time_point connectStartedAt_{};
    Clock::time_point lastTrafficAt_{};
    Clock::time_point lastPingSentAt_{};
    std::chrono::milliseconds handshakeTimeout_{5000};
    std::chrono::milliseconds heartbeatInterval_{2000};
    std::chrono::milliseconds heartbeatTimeout_{8000};
};

using LanControllerFactory = std::function<std::shared_ptr<LanRoomController>()>;
void setDefaultLanControllerFactory(LanControllerFactory factory);
[[nodiscard]] std::shared_ptr<LanRoomController> createDefaultLanController();

} // namespace spire::net
