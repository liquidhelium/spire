#include "spire/net/LanRoomController.hpp"

#include "spire/game/run/Adventure.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <stdexcept>
#include <utility>

namespace spire::net {
namespace {
std::atomic_size_t activeRooms{0};

std::string trimCopy(std::string_view sv) {
    std::size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
    std::size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
    return std::string(sv.substr(start, end - start));
}

LanControllerFactory& defaultFactoryStorage() {
    static LanControllerFactory factory = [] {
        return std::make_shared<LanRoomController>(createTcpTransport);
    };
    return factory;
}

session::PlayerSetupView buildOfficialSeatSetup(session::ActorId seatId, game::CharacterId character) {
    session::PlayerSetupView setup;
    setup.id = seatId;
    setup.name = "P" + std::to_string(seatId) + " " + std::string(game::toDisplayName(character));
    setup.character = character;
    setup.maxHp = game::characterMaxHp(character);
    setup.maxEnergy = 3;
    setup.drawPerTurn = 5;
    setup.deckIds = game::starterDeck(character);
    return setup;
}

} // namespace

std::size_t activeLanRoomCount() noexcept {
    return activeRooms.load(std::memory_order_relaxed);
}

void LanRoomController::setPhase(LanRoomPhase phase) {
    const bool wasActive = roomState_.phase != LanRoomPhase::Idle;
    const bool active = phase != LanRoomPhase::Idle;
    if (wasActive != active) {
        if (active) activeRooms.fetch_add(1, std::memory_order_relaxed);
        else activeRooms.fetch_sub(1, std::memory_order_relaxed);
    }
    roomState_.phase = phase;
}

void setDefaultLanControllerFactory(LanControllerFactory factory) {
    if (factory) {
        defaultFactoryStorage() = std::move(factory);
    }
}

std::shared_ptr<LanRoomController> createDefaultLanController() {
    return defaultFactoryStorage()();
}

LanRoomController::LanRoomController(TransportFactory transportFactory, InterfaceDetector detectInterfaces)
    : transportFactory_(transportFactory ? std::move(transportFactory) : TransportFactory(createTcpTransport)),
      detectInterfaces_(detectInterfaces ? std::move(detectInterfaces)
                                         : InterfaceDetector(detectLocalNetworkInterfaces)) {
    resetInternalState(false);
}

LanRoomController::~LanRoomController() {
    leaveRoom();
}

void LanRoomController::setTimeouts(std::chrono::milliseconds handshakeTimeout,
                                    std::chrono::milliseconds heartbeatInterval,
                                    std::chrono::milliseconds heartbeatTimeout) {
    if (handshakeTimeout.count() > 0) handshakeTimeout_ = handshakeTimeout;
    if (heartbeatInterval.count() > 0) heartbeatInterval_ = heartbeatInterval;
    if (heartbeatTimeout.count() > 0) heartbeatTimeout_ = heartbeatTimeout;
}

void LanRoomController::resetInternalState(bool keepNotice) {
    const bool prevDisconnected = disconnected_;
    const std::string prevReason = disconnectReason_;
    const std::string prevError = lastError_;

    role_ = LanRole::None;
    localSeatId_ = 0;
    boundPort_ = 0;
    connectedHostIp_.clear();
    hostInterfaces_.clear();
    selectedHostAddressIndex_ = 0;
    hostLanAddresses_.clear();
    primaryHostAddress_.clear();

    setPhase(LanRoomPhase::Idle);
    roomState_ = {};
    roomState_.seats[0].seatId = kHostSeatId;
    roomState_.seats[1].seatId = kGuestSeatId;

    statusText_ = "请选择创建房间（房主）或加入房间（访客）";
    pendingReopenReason_.reset();
    pendingFatalDisconnectReason_.reset();
    pendingConnectError_.reset();
    guestTcpConnected_ = false;
    handshakeCompleted_ = false;
    pingSequence_ = 0;

    if (keepNotice) {
        disconnected_ = prevDisconnected;
        disconnectReason_ = prevReason;
        lastError_ = prevError;
    } else {
        disconnected_ = false;
        disconnectReason_.clear();
        lastError_.clear();
    }
}

void LanRoomController::teardownTransport() {
    if (transport_) {
        transport_->onMessage = nullptr;
        transport_->onConnectionChanged = nullptr;
        transport_->onRejectExtraConnection = nullptr;
        transport_->close();
        transport_->poll();
        transport_.reset();
    }
    if (localHostAdapter_) {
        localHostAdapter_->disconnect();
        localHostAdapter_.reset();
    }
    if (hostSession_) {
        hostSession_->clearBattle();
        hostSession_.reset();
    }
    if (remoteSession_) {
        remoteSession_->disconnect();
        remoteSession_.reset();
    }
}

bool LanRoomController::refreshHostInterfaces() {
    if (role_ != LanRole::Host ||
        (phase() != LanRoomPhase::Hosting && phase() != LanRoomPhase::Lobby)) return false;

    auto interfaces = detectInterfaces_();
    if (interfaces == hostInterfaces_) return false;
    updateHostAddressDisplay(std::move(interfaces));
    return true;
}

void LanRoomController::updateHostAddressDisplay(std::vector<LocalNetworkInterface> interfaces) {
    std::size_t selected = 0;
    if (selectedHostAddressIndex_ < hostInterfaces_.size()) {
        const auto& previousIp = hostInterfaces_[selectedHostAddressIndex_].ipv4;
        for (std::size_t i = 0; i < interfaces.size(); ++i) {
            if (interfaces[i].ipv4 == previousIp) {
                selected = i;
                break;
            }
        }
    }
    hostInterfaces_ = std::move(interfaces);
    selectedHostAddressIndex_ = selected;
    hostLanAddresses_.clear();
    hostLanAddresses_.reserve(hostInterfaces_.size());
    for (const auto& iface : hostInterfaces_) {
        hostLanAddresses_.push_back(iface.ipv4);
    }
    primaryHostAddress_ = hostInterfaces_.empty()
        ? "127.0.0.1:" + std::to_string(boundPort_ != 0 ? boundPort_ : requestedPort_)
        : formattedHostAddress(selected);
}

void LanRoomController::selectHostAddress(std::size_t index) {
    if (index >= hostInterfaces_.size()) return;
    selectedHostAddressIndex_ = index;
    primaryHostAddress_ = formattedHostAddress(index);
}

std::string LanRoomController::formattedHostAddress(std::size_t index) const {
    const std::uint16_t displayPort = boundPort_ != 0 ? boundPort_ : requestedPort_;
    if (index < hostInterfaces_.size()) {
        return hostInterfaces_[index].ipv4 + ":" + std::to_string(displayPort);
    }
    return primaryHostAddress_;
}

void LanRoomController::setDetectedInterfacesForTest(std::vector<LocalNetworkInterface> interfaces) {
    updateHostAddressDisplay(rankLocalNetworkInterfaces(std::move(interfaces)));
    selectHostAddress(0);
}

void LanRoomController::bindTransportCallbacks() {
    if (!transport_) return;
    transport_->onConnectionChanged = [this](bool connected) { onTransportConnectionChanged(connected); };
    transport_->onMessage = [this](std::span<const std::uint8_t> bytes) { onTransportMessage(bytes); };
    if (role_ == LanRole::Host) {
        transport_->onRejectExtraConnection = [] {
            return MessageCodec::encodeFrame(WireMessage{
                .kind = MessageKind::RoomError,
                .roomError = LanRoomError{
                    .code = LanRoomErrorCode::RoomFull,
                    .expectedVersion = protocolVersion,
                    .message = "房间已满（最多 2 名玩家）",
                },
            });
        };
    }
}

bool LanRoomController::startHostListening(std::uint16_t port) {
    if (transport_) {
        transport_->onMessage = nullptr;
        transport_->onConnectionChanged = nullptr;
        transport_->onRejectExtraConnection = nullptr;
        transport_->close();
        transport_->poll();
        transport_.reset();
    }
    try {
        transport_ = transportFactory_();
    } catch (const std::exception&) {
        lastError_ = "无法初始化网络传输模块";
        return false;
    }
    if (!transport_) {
        lastError_ = "无法初始化网络传输模块";
        return false;
    }
    bindTransportCallbacks();
    try {
        transport_->listen(port);
    } catch (const std::exception&) {
        transport_->onMessage = nullptr;
        transport_->onConnectionChanged = nullptr;
        transport_->onRejectExtraConnection = nullptr;
        transport_->close();
        transport_.reset();
        lastError_ = "端口 " + std::to_string(port) + " 已被占用或无法监听，请更换端口重试";
        return false;
    }
    const std::uint16_t actualPort = transport_->boundPort();
    boundPort_ = actualPort != 0 ? actualPort : port;
    requestedPort_ = boundPort_;
    updateHostAddressDisplay(detectInterfaces_());
    return true;
}

bool LanRoomController::hostRoom(std::uint16_t port, std::string playerName) {
    teardownTransport();
    resetInternalState(false);

    role_ = LanRole::Host;
    localSeatId_ = kHostSeatId;
    requestedPort_ = port;
    localPlayerName_ = playerName.empty() ? "房主" : std::move(playerName);

    if (!startHostListening(port)) {
        const std::string err = lastError_;
        resetInternalState(false);
        lastError_ = err;
        return false;
    }

    hostSession_ = std::make_shared<HostGameSession>();
    hostSession_->setBattleOnlyPolicy(true);
    localHostAdapter_ = HostGameSession::createLocalSession(hostSession_, kHostSeatId);

    roomState_ = {};
    roomState_.roomRevision = 1;
    setPhase(LanRoomPhase::Hosting);
    roomState_.assignedSeatId = kHostSeatId;
    roomState_.seats[0] = LanSeatState{
        .seatId = kHostSeatId,
        .occupied = true,
        .connected = true,
        .playerName = localPlayerName_,
        .character = std::nullopt,
        .ready = false,
        .returnConfirmed = false,
    };
    roomState_.seats[1] = LanSeatState{
        .seatId = kGuestSeatId,
        .occupied = false,
        .connected = false,
        .playerName = "",
        .character = std::nullopt,
        .ready = false,
        .returnConfirmed = false,
    };
    roomState_.statusNotice = "房间已创建，等待访客连接...";
    statusText_ = roomState_.statusNotice;
    return true;
}

bool LanRoomController::joinRoom(std::string_view hostIp, std::uint16_t port,
                                 std::string playerName, bool allowLoopback) {
    teardownTransport();
    resetInternalState(false);

    const std::string ip = trimCopy(hostIp);
    if (port == 0) {
        lastError_ = "端口号无效（请输入 1~65535）";
        return false;
    }
    if (!isValidConnectIPv4(ip, allowLoopback)) {
        if (ip == "0.0.0.0") {
            lastError_ = "不能连接 0.0.0.0，请输入房主的局域网 IPv4 地址";
        } else if (!allowLoopback && ip.rfind("127.", 0) == 0) {
            lastError_ = "双机联机不能填写 127.0.0.1，请输入房主的局域网 IPv4";
        } else {
            lastError_ = "地址格式无效，请输入正确的 IPv4（例如 192.168.1.23）";
        }
        return false;
    }

    role_ = LanRole::Guest;
    localSeatId_ = kGuestSeatId;
    requestedPort_ = port;
    connectedHostIp_ = ip;
    localPlayerName_ = playerName.empty() ? "访客" : std::move(playerName);

    transport_ = transportFactory_();
    if (!transport_) {
        resetInternalState(false);
        lastError_ = "无法初始化网络传输模块";
        return false;
    }
    bindTransportCallbacks();

    roomState_ = {};
    setPhase(LanRoomPhase::Connecting);
    roomState_.assignedSeatId = kGuestSeatId;
    roomState_.seats[0].seatId = kHostSeatId;
    roomState_.seats[1].seatId = kGuestSeatId;

    connectStartedAt_ = Clock::now();
    lastTrafficAt_ = connectStartedAt_;
    lastPingSentAt_ = connectStartedAt_;
    statusText_ = "正在连接 " + ip + ":" + std::to_string(port) + " ...";

    try {
        transport_->connect(ip, port);
    } catch (const std::exception&) {
        teardownTransport();
        resetInternalState(false);
        lastError_ = "无法发起连接到 " + ip + ":" + std::to_string(port);
        return false;
    }
    return true;
}

void LanRoomController::selectCharacter(game::CharacterId character) {
    lastError_.clear();
    if (role_ == LanRole::Host) {
        handleHostRoomCommand(kHostSeatId, LanRoomCommand{
            .kind = LanRoomCommandKind::SelectCharacter,
            .character = character,
            .ready = false,
        });
    } else if (role_ == LanRole::Guest) {
        if (roomState_.phase != LanRoomPhase::Lobby) {
            lastError_ = "当前阶段不能更换角色";
            return;
        }
        sendWire(WireMessage{
            .kind = MessageKind::RoomCommand,
            .roomCommand = LanRoomCommand{
                .kind = LanRoomCommandKind::SelectCharacter,
                .character = character,
                .ready = false,
            },
        });
    }
}

void LanRoomController::setReady(bool ready) {
    lastError_.clear();
    if (role_ == LanRole::Host) {
        handleHostRoomCommand(kHostSeatId, LanRoomCommand{
            .kind = LanRoomCommandKind::SetReady,
            .character = std::nullopt,
            .ready = ready,
        });
    } else if (role_ == LanRole::Guest) {
        if (roomState_.phase != LanRoomPhase::Lobby) {
            lastError_ = "当前阶段不能修改准备状态";
            return;
        }
        if (ready && !roomState_.seats[1].character.has_value()) {
            lastError_ = "请先选择角色后再准备";
            return;
        }
        sendWire(WireMessage{
            .kind = MessageKind::RoomCommand,
            .roomCommand = LanRoomCommand{
                .kind = LanRoomCommandKind::SetReady,
                .character = std::nullopt,
                .ready = ready,
            },
        });
    }
}

void LanRoomController::startBattle(std::optional<std::uint64_t> seedOverride) {
    lastError_.clear();
    if (role_ == LanRole::Host) {
        handleHostStartBattle(kHostSeatId, seedOverride);
    } else if (role_ == LanRole::Guest) {
        // Guests cannot start the battle; even if requested, send command so host rejects explicitly.
        lastError_ = "仅房主可以开始战斗";
        if (roomState_.phase == LanRoomPhase::Lobby) {
            sendWire(WireMessage{
                .kind = MessageKind::RoomCommand,
                .roomCommand = LanRoomCommand{.kind = LanRoomCommandKind::StartBattle},
            });
        }
    }
}

void LanRoomController::confirmReturnToLobby() {
    lastError_.clear();
    if (roomState_.phase != LanRoomPhase::Result) return;
    if (role_ == LanRole::Host) {
        handleHostRoomCommand(kHostSeatId, LanRoomCommand{.kind = LanRoomCommandKind::ConfirmReturnLobby});
    } else if (role_ == LanRole::Guest) {
        sendWire(WireMessage{
            .kind = MessageKind::RoomCommand,
            .roomCommand = LanRoomCommand{.kind = LanRoomCommandKind::ConfirmReturnLobby},
        });
    }
}

void LanRoomController::leaveRoom() {
    if (transport_ && transport_->connection() && transport_->connection()->connected()) {
        if (role_ == LanRole::Guest) {
            sendWire(WireMessage{
                .kind = MessageKind::RoomCommand,
                .roomCommand = LanRoomCommand{.kind = LanRoomCommandKind::LeaveRoom},
            });
            transport_->poll();
        } else if (role_ == LanRole::Host) {
            sendRoomErrorToGuest(LanRoomErrorCode::PeerLeft, "房主已关闭房间");
            transport_->poll();
        }
    }
    teardownTransport();
    resetInternalState(false);
}

void LanRoomController::clearDisconnectNotice() {
    disconnected_ = false;
    disconnectReason_.clear();
    lastError_.clear();
}

void LanRoomController::poll(float) {
    if (transport_) {
        inPoll_ = true;
        transport_->poll();
        inPoll_ = false;
    }
    if (pendingFatalDisconnectReason_) {
        auto reason = std::move(*pendingFatalDisconnectReason_);
        pendingFatalDisconnectReason_.reset();
        pendingConnectError_.reset();
        pendingReopenReason_.reset();
        triggerFatalDisconnect(std::move(reason));
        return;
    }
    if (pendingConnectError_) {
        auto err = std::move(*pendingConnectError_);
        pendingConnectError_.reset();
        pendingReopenReason_.reset();
        teardownTransport();
        resetInternalState(false);
        lastError_ = err;
        statusText_ = err;
        return;
    }
    if (pendingReopenReason_) {
        auto reason = std::move(*pendingReopenReason_);
        pendingReopenReason_.reset();
        reopenHostAfterGuestDisconnect(std::move(reason));
    }
    if (role_ == LanRole::Host) {
        syncHostBattleCompletion();
    }

    const auto now = Clock::now();

    // 1. Handshake timeout check.
    if (role_ == LanRole::Guest && roomState_.phase == LanRoomPhase::Connecting) {
        if (now - connectStartedAt_ >= handshakeTimeout_) {
            const std::string target = connectedHostIp_ + ":" + std::to_string(requestedPort_);
            teardownTransport();
            resetInternalState(false);
            lastError_ = "连接或握手超时（" + target + "），请检查房主是否在线及防火墙设置";
            statusText_ = lastError_;
            return;
        }
    }
    if (role_ == LanRole::Host && guestTcpConnected_ && !handshakeCompleted_) {
        if (now - connectStartedAt_ >= handshakeTimeout_) {
            handleGuestDisconnectedOnHost("访客握手超时，已断开并继续等待加入");
            return;
        }
    }

    // 2. Heartbeat ping & timeout while connected and handshake completed.
    if (heartbeatEnabled_ && handshakeCompleted_ && transport_ && transport_->connection()
        && transport_->connection()->connected()) {
        if (now - lastPingSentAt_ >= heartbeatInterval_) {
            lastPingSentAt_ = now;
            sendWire(WireMessage{
                .kind = MessageKind::Ping,
                .requestId = ++pingSequence_,
                .sequence = pingSequence_,
            });
        }
        if (now - lastTrafficAt_ >= heartbeatTimeout_) {
            if (role_ == LanRole::Host && (roomState_.phase == LanRoomPhase::Lobby || roomState_.phase == LanRoomPhase::Hosting)) {
                handleGuestDisconnectedOnHost("访客心跳超时，已恢复等待加入");
            } else {
                triggerFatalDisconnect("连接超时（心跳无响应）");
            }
            return;
        }
    }
}

void LanRoomController::onTransportConnectionChanged(bool connected) {
    const auto now = Clock::now();
    if (role_ == LanRole::Host) {
        if (connected) {
            guestTcpConnected_ = true;
            handshakeCompleted_ = false;
            connectStartedAt_ = now;
            lastTrafficAt_ = now;
            lastPingSentAt_ = now;
            statusText_ = "检测到访客接入，正在握手验证协议版本...";
        } else {
            if (guestTcpConnected_ || roomState_.seats[1].connected) {
                handleGuestDisconnectedOnHost("队友连接已断开");
            } else if (roomState_.phase == LanRoomPhase::Hosting && transport_ && transport_->boundPort() == 0
                       && !pendingReopenReason_) {
                // A failed first accept can close the listener before reporting a connected peer.
                pendingReopenReason_ = "访客接入失败";
            }
        }
        return;
    }

    if (role_ == LanRole::Guest) {
        if (connected) {
            lastTrafficAt_ = now;
            lastPingSentAt_ = now;
            remoteSession_ = std::make_shared<RemoteGameSession>(transport_->connection());
            statusText_ = "TCP 已连接，正在进行房间握手...";
            sendWire(WireMessage{
                .kind = MessageKind::Hello,
                .hello = localPlayerName_,
            });
        } else {
            if (pendingFatalDisconnectReason_) return;
            if (roomState_.phase == LanRoomPhase::Connecting && !disconnected_) {
                const std::string target = connectedHostIp_ + ":" + std::to_string(requestedPort_);
                const std::string err = lastError_.empty()
                    ? ("无法连接到 " + target + "（房主未开启、端口错误或被拒绝）")
                    : lastError_;
                if (inPoll_) {
                    pendingConnectError_ = err;
                } else {
                    teardownTransport();
                    resetInternalState(false);
                    lastError_ = err;
                    statusText_ = err;
                }
            } else if (!disconnected_) {
                triggerFatalDisconnect("与房主断开连接");
            }
        }
    }
}

void LanRoomController::onTransportMessage(std::span<const std::uint8_t> bytes) {
    lastTrafficAt_ = Clock::now();
    if (role_ == LanRole::Host) {
        handleHostMessage(bytes);
    } else if (role_ == LanRole::Guest) {
        handleGuestMessage(bytes);
    }
}

void LanRoomController::handleHostMessage(std::span<const std::uint8_t> bytes) {
    const auto decoded = MessageCodec::decode(bytes);
    if (!decoded) {
        if (const auto ver = MessageCodec::peekVersion(bytes); ver && *ver != protocolVersion) {
            const std::string msg = "协议版本不兼容（房主 v" + std::to_string(protocolVersion)
                + "，访客 v" + std::to_string(*ver) + "）";
            sendRoomErrorToGuest(LanRoomErrorCode::VersionMismatch, msg);
            if (transport_) transport_->poll();
            handleGuestDisconnectedOnHost(msg);
        }
        return;
    }

    switch (decoded->kind) {
    case MessageKind::Hello: {
        if (handshakeCompleted_) return;
        handshakeCompleted_ = true;
        lastTrafficAt_ = Clock::now();
        lastPingSentAt_ = lastTrafficAt_;
        roomState_.seats[1] = LanSeatState{
            .seatId = kGuestSeatId,
            .occupied = true,
            .connected = true,
            .playerName = decoded->hello.empty() ? "访客" : decoded->hello,
            .character = std::nullopt,
            .ready = false,
            .returnConfirmed = false,
        };
        setPhase(LanRoomPhase::Lobby);
        ++roomState_.roomRevision;
        roomState_.statusNotice = roomState_.seats[1].playerName + " 已加入房间，请选择角色并准备";
        statusText_ = roomState_.statusNotice;
        lastError_.clear();
        if (hostSession_ && transport_ && transport_->connection()) {
            hostSession_->attach(kGuestSeatId, transport_->connection());
        }
        sendRoomStateToGuest();
        break;
    }
    case MessageKind::RoomCommand: {
        if (!handshakeCompleted_ || !decoded->roomCommand) return;
        handleHostRoomCommand(kGuestSeatId, *decoded->roomCommand);
        break;
    }
    case MessageKind::Request: {
        if (!handshakeCompleted_) return;
        if (roomState_.phase != LanRoomPhase::InBattle) {
            sendRoomErrorToGuest(LanRoomErrorCode::InvalidState, "当前不在战斗阶段，拒绝战斗指令");
            return;
        }
        if (hostSession_) {
            hostSession_->receive(kGuestSeatId, bytes);
            syncHostBattleCompletion();
        }
        break;
    }
    case MessageKind::Ping: {
        sendWire(WireMessage{
            .kind = MessageKind::Pong,
            .requestId = decoded->requestId,
            .sequence = decoded->sequence,
        });
        break;
    }
    case MessageKind::Pong:
        break;
    default:
        break;
    }
}

void LanRoomController::handleGuestMessage(std::span<const std::uint8_t> bytes) {
    const auto decoded = MessageCodec::decode(bytes);
    if (!decoded) {
        if (const auto ver = MessageCodec::peekVersion(bytes); ver && *ver != protocolVersion) {
            triggerFatalDisconnect("协议版本不兼容（本地 v" + std::to_string(protocolVersion)
                + "，房主 v" + std::to_string(*ver) + "）");
        }
        return;
    }

    switch (decoded->kind) {
    case MessageKind::RoomState: {
        if (!decoded->roomState) return;
        const bool enteringLobby = (roomState_.phase != LanRoomPhase::Lobby
            && decoded->roomState->phase == LanRoomPhase::Lobby);
        handshakeCompleted_ = true;
        setPhase(decoded->roomState->phase);
        roomState_ = *decoded->roomState;
        roomState_.assignedSeatId = kGuestSeatId;
        localSeatId_ = kGuestSeatId;
        if (!roomState_.statusNotice.empty()) {
            statusText_ = roomState_.statusNotice;
        }
        if (enteringLobby) {
            lastError_.clear();
        }
        break;
    }
    case MessageKind::RoomError: {
        if (!decoded->roomError) return;
        const auto& err = *decoded->roomError;
        lastError_ = err.message;
        if (err.code == LanRoomErrorCode::RoomFull
            || err.code == LanRoomErrorCode::VersionMismatch
            || err.code == LanRoomErrorCode::PeerLeft) {
            triggerFatalDisconnect(err.message);
        }
        break;
    }
    case MessageKind::Update: {
        if (remoteSession_) {
            remoteSession_->receive(bytes);
        }
        break;
    }
    case MessageKind::Ping: {
        sendWire(WireMessage{
            .kind = MessageKind::Pong,
            .requestId = decoded->requestId,
            .sequence = decoded->sequence,
        });
        break;
    }
    case MessageKind::Pong:
        break;
    default:
        break;
    }
}

void LanRoomController::handleHostRoomCommand(session::ActorId senderSeat, const LanRoomCommand& cmd) {
    if (role_ != LanRole::Host) return;
    if (senderSeat != kHostSeatId && senderSeat != kGuestSeatId) return;
    auto& seat = roomState_.seats[senderSeat == kHostSeatId ? 0 : 1];
    const auto reject = [&](LanRoomErrorCode code, std::string msg) {
        if (senderSeat == kHostSeatId) {
            lastError_ = std::move(msg);
        } else {
            sendRoomErrorToGuest(code, std::move(msg));
        }
    };

    switch (cmd.kind) {
    case LanRoomCommandKind::SelectCharacter: {
        if (roomState_.phase != LanRoomPhase::Hosting && roomState_.phase != LanRoomPhase::Lobby) {
            reject(LanRoomErrorCode::InvalidState, "战斗中无法更换角色");
            return;
        }
        if (!cmd.character) {
            reject(LanRoomErrorCode::InvalidState, "请选择有效角色");
            return;
        }
        seat.character = *cmd.character;
        seat.ready = false; // Changing character clears own ready state.
        ++roomState_.roomRevision;
        roomState_.statusNotice = seat.playerName + " 选择了「" + std::string(game::toDisplayName(*cmd.character)) + "」";
        statusText_ = roomState_.statusNotice;
        sendRoomStateToGuest();
        break;
    }
    case LanRoomCommandKind::SetReady: {
        if (roomState_.phase != LanRoomPhase::Hosting && roomState_.phase != LanRoomPhase::Lobby) {
            reject(LanRoomErrorCode::InvalidState, "当前阶段无法切换准备状态");
            return;
        }
        if (cmd.ready && !seat.character.has_value()) {
            reject(LanRoomErrorCode::NotReady, "请先选择角色后再准备");
            return;
        }
        seat.ready = cmd.ready;
        ++roomState_.roomRevision;
        roomState_.statusNotice = seat.playerName + (cmd.ready ? " 已准备" : " 取消了准备");
        statusText_ = roomState_.statusNotice;
        sendRoomStateToGuest();
        break;
    }
    case LanRoomCommandKind::StartBattle: {
        handleHostStartBattle(senderSeat, std::nullopt);
        break;
    }
    case LanRoomCommandKind::ConfirmReturnLobby: {
        if (roomState_.phase != LanRoomPhase::Result) {
            reject(LanRoomErrorCode::InvalidState, "当前不在战斗结算阶段");
            return;
        }
        seat.returnConfirmed = true;
        ++roomState_.roomRevision;
        if (roomState_.seats[0].returnConfirmed && roomState_.seats[1].returnConfirmed) {
            roomState_.seats[0].ready = false;
            roomState_.seats[1].ready = false;
            roomState_.seats[0].returnConfirmed = false;
            roomState_.seats[1].returnConfirmed = false;
            roomState_.activeBattleId.clear();
            setPhase(LanRoomPhase::Lobby);
            roomState_.statusNotice = "双方已返回房间，准备状态已清空，可再次开战";
            statusText_ = roomState_.statusNotice;
            if (hostSession_) hostSession_->clearBattle();
        } else {
            roomState_.statusNotice = seat.playerName + " 已确认返回房间，等待队友确认...";
            statusText_ = roomState_.statusNotice;
        }
        sendRoomStateToGuest();
        break;
    }
    case LanRoomCommandKind::LeaveRoom: {
        if (senderSeat == kGuestSeatId) {
            handleGuestDisconnectedOnHost("访客已主动离开房间");
        } else {
            leaveRoom();
        }
        break;
    }
    }
}

void LanRoomController::handleHostStartBattle(session::ActorId senderSeat, std::optional<std::uint64_t> seedOverride) {
    const auto reject = [&](LanRoomErrorCode code, std::string msg) {
        if (senderSeat == kHostSeatId) {
            lastError_ = std::move(msg);
        } else {
            sendRoomErrorToGuest(code, std::move(msg));
        }
    };

    if (senderSeat != kHostSeatId) {
        reject(LanRoomErrorCode::NotAllowed, "仅房主可以开始战斗");
        return;
    }
    if (roomState_.phase != LanRoomPhase::Lobby) {
        reject(LanRoomErrorCode::InvalidState, "当前不在房间准备阶段，无法开战");
        return;
    }
    const auto& p1 = roomState_.seats[0];
    const auto& p2 = roomState_.seats[1];
    if (!p2.occupied || !p2.connected || !handshakeCompleted_) {
        reject(LanRoomErrorCode::NotReady, "等待 P2 访客加入后才可开战");
        return;
    }
    if (!p1.character || !p2.character) {
        reject(LanRoomErrorCode::NotReady, "双方均须先选择角色");
        return;
    }
    if (!p1.ready || !p2.ready) {
        reject(LanRoomErrorCode::NotReady, "双方均已准备后才可开战");
        return;
    }
    if (!hostSession_) {
        reject(LanRoomErrorCode::InvalidState, "主机会话未初始化");
        return;
    }

    const std::uint64_t nextMatch = roomState_.matchNumber + 1;
    const std::uint64_t seed = seedOverride.value_or(baseSeed_ + nextMatch);

    session::StartCoopBattle start;
    start.players[0] = buildOfficialSeatSetup(kHostSeatId, *p1.character);
    start.players[1] = buildOfficialSeatSetup(kGuestSeatId, *p2.character);
    start.seed = seed;

    const auto snap = hostSession_->startAuthoritativeBattle(start);
    if (snap.battlePlayers.size() == 2) {
        roomState_.seats[0].seatId = snap.battlePlayers[0].id;
        roomState_.seats[1].seatId = snap.battlePlayers[1].id;
    }
    roomState_.seats[0].returnConfirmed = false;
    roomState_.seats[1].returnConfirmed = false;
    roomState_.matchNumber = nextMatch;
    roomState_.activeSeed = seed;
    roomState_.activeBattleId = snap.battleId;
    setPhase(LanRoomPhase::InBattle);
    ++roomState_.roomRevision;
    roomState_.statusNotice = "合作战斗开始（" + snap.battleId + "）";
    statusText_ = roomState_.statusNotice;
    lastError_.clear();
    sendRoomStateToGuest();
}

void LanRoomController::syncHostBattleCompletion() {
    if (role_ != LanRole::Host || roomState_.phase != LanRoomPhase::InBattle || !hostSession_) return;
    const auto snap = hostSession_->snapshot();
    if (snap.battleId != roomState_.activeBattleId || snap.battleId.empty()) return;
    if (snap.battlePhase == game::BattlePhase::Victory || snap.battlePhase == game::BattlePhase::Defeat) {
        setPhase(LanRoomPhase::Result);
        roomState_.seats[0].returnConfirmed = false;
        roomState_.seats[1].returnConfirmed = false;
        ++roomState_.roomRevision;
        roomState_.statusNotice = snap.battlePhase == game::BattlePhase::Victory
            ? "战斗胜利！请双方确认返回房间"
            : "战斗失败！请双方确认返回房间";
        statusText_ = roomState_.statusNotice;
        sendRoomStateToGuest();
    }
}

void LanRoomController::handleGuestDisconnectedOnHost(std::string reason) {
    const LanRoomPhase prevPhase = roomState_.phase;
    guestTcpConnected_ = false;
    handshakeCompleted_ = false;
    if (hostSession_) {
        hostSession_->detach(kGuestSeatId);
    }

    if (prevPhase == LanRoomPhase::InBattle || prevPhase == LanRoomPhase::Result) {
        triggerFatalDisconnect(std::move(reason));
        return;
    }

    if (inPoll_) {
        pendingReopenReason_ = std::move(reason);
        return;
    }
    reopenHostAfterGuestDisconnect(std::move(reason));
}

void LanRoomController::reopenHostAfterGuestDisconnect(std::string reason) {
    // In Hosting/Lobby, reset seat 2 and reopen the listener on the same port so another guest can join.
    roomState_.seats[1] = LanSeatState{
        .seatId = kGuestSeatId,
        .occupied = false,
        .connected = false,
        .playerName = "",
        .character = std::nullopt,
        .ready = false,
        .returnConfirmed = false,
    };
    roomState_.seats[0].ready = false;
    setPhase(LanRoomPhase::Hosting);
    ++roomState_.roomRevision;
    roomState_.statusNotice = reason + "，房间已恢复等待加入";
    statusText_ = roomState_.statusNotice;
    lastError_ = std::move(reason);

    const std::uint16_t portToRebind = boundPort_ != 0 ? boundPort_ : requestedPort_;
    if (!startHostListening(portToRebind)) {
        triggerFatalDisconnect(lastError_);
    }
}

void LanRoomController::triggerFatalDisconnect(std::string reason) {
    if (inPoll_) {
        pendingFatalDisconnectReason_ = std::move(reason);
        return;
    }
    if (remoteSession_) {
        remoteSession_->markDisconnected(reason);
    }
    teardownTransport();
    disconnected_ = true;
    disconnectReason_ = reason;
    lastError_ = reason;
    resetInternalState(true);
    statusText_ = reason;
}

void LanRoomController::sendWire(const WireMessage& message) {
    if (!transport_) return;
    const auto conn = transport_->connection();
    if (!conn || !conn->connected()) return;
    conn->send(MessageCodec::encodeFrame(message));
}

void LanRoomController::sendRoomStateToGuest() {
    if (role_ != LanRole::Host || !handshakeCompleted_) return;
    LanRoomState guestCopy = roomState_;
    guestCopy.assignedSeatId = kGuestSeatId;
    sendWire(WireMessage{
        .kind = MessageKind::RoomState,
        .sequence = roomState_.roomRevision,
        .roomState = std::move(guestCopy),
    });
}

void LanRoomController::sendRoomErrorToGuest(LanRoomErrorCode code, std::string message) {
    if (role_ != LanRole::Host) return;
    sendWire(WireMessage{
        .kind = MessageKind::RoomError,
        .roomError = LanRoomError{
            .code = code,
            .expectedVersion = protocolVersion,
            .message = std::move(message),
        },
    });
}

bool LanRoomController::sendRawFrameForTest(std::span<const std::uint8_t> framedBytes) {
    if (!transport_) return false;
    const auto conn = transport_->connection();
    if (!conn || !conn->connected()) return false;
    conn->send(framedBytes);
    return true;
}

std::shared_ptr<session::IGameSession> LanRoomController::activeSession() const {
    if (role_ == LanRole::Host) return localHostAdapter_;
    if (role_ == LanRole::Guest) return remoteSession_;
    return {};
}

bool LanRoomController::hasReadyBattleSession() const {
    if (disconnected_) return false;
    if (roomState_.phase != LanRoomPhase::InBattle && roomState_.phase != LanRoomPhase::Result) return false;
    if (roomState_.activeBattleId.empty()) return false;
    const auto sess = activeSession();
    if (!sess) return false;
    const auto snap = sess->snapshot();
    return snap.mode == session::GameMode::StandaloneBattle
        && snap.phase == game::RunPhase::InBattle
        && !snap.battleId.empty()
        && snap.battleId == roomState_.activeBattleId;
}

LanLobbyView LanRoomController::view() const {
    LanLobbyView v;
    v.role = role_;
    v.phase = roomState_.phase;
    v.localSeatId = localSeatId_;
    v.port = boundPort_ != 0 ? boundPort_ : requestedPort_;
    v.hostInterfaces = hostInterfaces_;
    v.selectedHostAddressIndex = selectedHostAddressIndex_;
    v.hostLanAddresses = hostLanAddresses_;
    v.primaryHostAddress = primaryHostAddress_;
    v.connectedHostIp = connectedHostIp_;
    v.seats = roomState_.seats;
    v.roomRevision = roomState_.roomRevision;
    v.matchNumber = roomState_.matchNumber;
    v.activeBattleId = roomState_.activeBattleId;
    v.statusText = statusText_;
    v.lastError = lastError_;
    v.disconnected = disconnected_;
    v.disconnectReason = disconnectReason_;

    const bool idle = (roomState_.phase == LanRoomPhase::Idle);
    const bool inLobbyOrHosting = (roomState_.phase == LanRoomPhase::Hosting || roomState_.phase == LanRoomPhase::Lobby);
    const bool bothConnected = roomState_.seats[0].connected && roomState_.seats[1].connected;
    const bool bothPicked = roomState_.seats[0].character.has_value() && roomState_.seats[1].character.has_value();
    const bool bothReady = roomState_.seats[0].ready && roomState_.seats[1].ready;

    v.canCreateRoom = idle;
    v.canJoinRoom = idle;
    v.canSelectCharacter = (role_ == LanRole::Host && inLobbyOrHosting)
        || (role_ == LanRole::Guest && roomState_.phase == LanRoomPhase::Lobby);
    if (localSeatId_ == kHostSeatId) {
        v.canToggleReady = inLobbyOrHosting && roomState_.seats[0].character.has_value();
        v.canConfirmReturn = (roomState_.phase == LanRoomPhase::Result && !roomState_.seats[0].returnConfirmed);
    } else if (localSeatId_ == kGuestSeatId) {
        v.canToggleReady = (roomState_.phase == LanRoomPhase::Lobby) && roomState_.seats[1].character.has_value();
        v.canConfirmReturn = (roomState_.phase == LanRoomPhase::Result && !roomState_.seats[1].returnConfirmed);
    }
    v.canStartBattle = (role_ == LanRole::Host && roomState_.phase == LanRoomPhase::Lobby
        && bothConnected && bothPicked && bothReady);
    v.canLeaveRoom = !idle;
    return v;
}

} // namespace spire::net
