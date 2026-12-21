#include "spire/net/LanRoomController.hpp"
#include "spire/net/Protocol.hpp"
#include "spire/net/RemoteGameSession.hpp"
#include "spire/net/Transport.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace {

using namespace spire;
using namespace spire::net;
using namespace spire::session;
using namespace spire::game;
using namespace std::chrono_literals;

void checkStage(bool condition, std::string_view stage, std::string_view detail = {}) {
    if (!condition) {
        std::ostringstream oss;
        oss << "[" << stage << "]";
        if (!detail.empty()) {
            oss << " " << detail;
        }
        throw std::runtime_error(oss.str());
    }
}

struct RoomCleanupGuard {
    std::vector<LanRoomController*> controllers;
    std::vector<std::unique_ptr<ITransport>*> transports;

    ~RoomCleanupGuard() {
        for (auto* ctrl : controllers) {
            if (ctrl) {
                ctrl->leaveRoom();
            }
        }
        for (auto* tr : transports) {
            if (tr && *tr) {
                (*tr)->onMessage = nullptr;
                (*tr)->onConnectionChanged = nullptr;
                (*tr)->onRejectExtraConnection = nullptr;
                (*tr)->close();
                tr->reset();
            }
        }
    }
};

template<class Predicate>
void pollUntil(std::chrono::milliseconds timeout,
               std::string_view stage,
               Predicate&& done,
               std::initializer_list<LanRoomController*> controllers = {},
               std::initializer_list<ITransport*> transports = {}) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!done()) {
        for (auto* ctrl : controllers) {
            if (ctrl) {
                ctrl->poll(1.0f / 60.0f);
            }
        }
        for (auto* tr : transports) {
            if (tr) {
                tr->poll();
            }
        }
        if (std::chrono::steady_clock::now() > deadline) {
            throw std::runtime_error("Timeout at stage: " + std::string(stage));
        }
        std::this_thread::sleep_for(1ms);
    }
}

void pollFor(std::chrono::milliseconds duration,
             std::initializer_list<LanRoomController*> controllers = {},
             std::initializer_list<ITransport*> transports = {}) {
    const auto deadline = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < deadline) {
        for (auto* ctrl : controllers) {
            if (ctrl) {
                ctrl->poll(1.0f / 60.0f);
            }
        }
        for (auto* tr : transports) {
            if (tr) {
                tr->poll();
            }
        }
        std::this_thread::sleep_for(1ms);
    }
}

void overwriteVersionU32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t version) {
    for (std::size_t i = 0; i < 4; ++i) {
        bytes[offset + i] = static_cast<std::uint8_t>((version >> (i * 8)) & 0xFFu);
    }
}

bool isCanonicalDrawPileOrder(const std::vector<CardView>& pile) {
    for (std::size_t i = 1; i < pile.size(); ++i) {
        const auto& a = pile[i - 1];
        const auto& b = pile[i];
        const auto lhs = std::tie(a.ownerId, a.definitionId, a.name, a.cost, a.uid);
        const auto rhs = std::tie(b.ownerId, b.definitionId, b.name, b.cost, b.uid);
        if (rhs < lhs) {
            return false;
        }
    }
    return true;
}

const CardView* findPlayableCard(const GameSnapshot& snap, ActorId seatId, bool preferAttack = true) {
    const std::size_t seatIdx = seatId == 1 ? 0 : 1;
    if (seatIdx >= snap.energy.size()) {
        return nullptr;
    }
    const int energy = snap.energy[seatIdx];
    const CardView* fallback = nullptr;
    for (const auto& card : snap.hand) {
        if (card.ownerId != seatId) {
            continue;
        }
        if (card.type == CardType::Status || card.type == CardType::Curse) {
            continue;
        }
        if (card.cost > energy && !card.isXCost) {
            continue;
        }
        if (preferAttack && card.type == CardType::Attack) {
            return &card;
        }
        if (!fallback) {
            fallback = &card;
        }
    }
    return fallback;
}

const EnemyView* firstAliveEnemy(const GameSnapshot& snap) {
    for (const auto& enemy : snap.enemies) {
        if (enemy.alive()) {
            return &enemy;
        }
    }
    return nullptr;
}

void setupLobbyAndReady(LanRoomController& host,
                        LanRoomController& guest,
                        CharacterId hostChar,
                        CharacterId guestChar,
                        std::string_view stagePrefix) {
    checkStage(host.hostRoom(0, "房主"), stagePrefix, "hostRoom failed");
    const std::uint16_t port = host.boundPort();
    checkStage(port != 0, stagePrefix, "boundPort is 0");
    checkStage(guest.joinRoom("127.0.0.1", port, "访客"), stagePrefix, "joinRoom failed");

    pollUntil(5000ms, std::string(stagePrefix) + " handshake", [&] {
        return host.phase() == LanRoomPhase::Lobby && guest.phase() == LanRoomPhase::Lobby;
    }, {&host, &guest});

    host.selectCharacter(hostChar);
    guest.selectCharacter(guestChar);
    pollUntil(5000ms, std::string(stagePrefix) + " character select", [&] {
        const auto hv = host.view();
        const auto gv = guest.view();
        return hv.seats[0].character == hostChar && hv.seats[1].character == guestChar
            && gv.seats[0].character == hostChar && gv.seats[1].character == guestChar;
    }, {&host, &guest});

    host.setReady(true);
    guest.setReady(true);
    pollUntil(5000ms, std::string(stagePrefix) + " ready sync", [&] {
        const auto hv = host.view();
        const auto gv = guest.view();
        return hv.seats[0].ready && hv.seats[1].ready && gv.seats[0].ready && gv.seats[1].ready;
    }, {&host, &guest});
}

// 1. Protocol v4 round-trip, version peeking, old version rejection, and invalid enum/payload rejection.
void lanProtocolV4RoomMessagesAndOldVersionRejection() {
    // Round-trip RoomCommand
    {
        WireMessage msg;
        msg.kind = MessageKind::RoomCommand;
        msg.requestId = 11;
        msg.sequence = 22;
        msg.roomCommand = LanRoomCommand{
            .kind = LanRoomCommandKind::SelectCharacter,
            .character = CharacterId::SmallFatFish,
            .ready = true,
        };
        const auto encoded = MessageCodec::encode(msg);
        checkStage(MessageCodec::peekVersion(encoded) == std::optional<std::uint32_t>{4},
                   "v4 peekVersion RoomCommand");
        const auto decoded = MessageCodec::decode(encoded);
        checkStage(decoded.has_value(), "decode RoomCommand");
        checkStage(decoded->kind == MessageKind::RoomCommand && decoded->roomCommand.has_value(),
                   "RoomCommand payload");
        checkStage(decoded->roomCommand->kind == LanRoomCommandKind::SelectCharacter
                       && decoded->roomCommand->character == CharacterId::SmallFatFish
                       && decoded->roomCommand->ready == true,
                   "RoomCommand fields");
    }

    // Round-trip RoomState
    {
        WireMessage msg;
        msg.kind = MessageKind::RoomState;
        msg.sequence = 3;
        LanRoomState state;
        state.roomRevision = 5;
        state.matchNumber = 2;
        state.phase = LanRoomPhase::Lobby;
        state.assignedSeatId = 2;
        state.activeBattleId = "battle-42";
        state.activeSeed = 987654ULL;
        state.seats[0] = LanSeatState{1, true, true, "房主", CharacterId::BigFatFish, true, false};
        state.seats[1] = LanSeatState{2, true, true, "访客", CharacterId::SmallFatFish, false, true};
        state.statusNotice = "准备中";
        msg.roomState = state;

        const auto encoded = MessageCodec::encode(msg);
        checkStage(MessageCodec::peekVersion(encoded) == std::optional<std::uint32_t>{4},
                   "v4 peekVersion RoomState");
        const auto decoded = MessageCodec::decode(encoded);
        checkStage(decoded.has_value() && decoded->roomState.has_value(), "decode RoomState");
        const auto& rs = *decoded->roomState;
        checkStage(rs.roomRevision == 5 && rs.matchNumber == 2 && rs.phase == LanRoomPhase::Lobby
                       && rs.assignedSeatId == 2 && rs.activeBattleId == "battle-42"
                       && rs.activeSeed == 987654ULL && rs.statusNotice == "准备中",
                   "RoomState header fields");
        checkStage(rs.seats[0].character == CharacterId::BigFatFish && rs.seats[0].ready
                       && rs.seats[1].character == CharacterId::SmallFatFish && !rs.seats[1].ready
                       && rs.seats[1].returnConfirmed,
                   "RoomState seat fields");
    }

    // Round-trip RoomError
    {
        WireMessage msg;
        msg.kind = MessageKind::RoomError;
        msg.roomError = LanRoomError{
            .code = LanRoomErrorCode::RoomFull,
            .expectedVersion = protocolVersion,
            .message = "房间已满",
        };
        const auto encoded = MessageCodec::encode(msg);
        const auto decoded = MessageCodec::decode(encoded);
        checkStage(decoded.has_value() && decoded->roomError.has_value(), "decode RoomError");
        checkStage(decoded->roomError->code == LanRoomErrorCode::RoomFull
                       && decoded->roomError->expectedVersion == protocolVersion
                       && decoded->roomError->message == "房间已满",
                   "RoomError fields");
    }

    // Round-trip Ping & Pong
    {
        for (const auto kind : {MessageKind::Ping, MessageKind::Pong}) {
            WireMessage msg;
            msg.kind = kind;
            msg.requestId = 77;
            msg.sequence = 88;
            const auto encoded = MessageCodec::encode(msg);
            const auto decoded = MessageCodec::decode(encoded);
            checkStage(decoded.has_value() && decoded->kind == kind
                           && decoded->requestId == 77 && decoded->sequence == 88,
                       "decode Ping/Pong");
        }
    }

    // Round-trip GameSnapshot::drawPile inside Update
    {
        CardView c1;
        c1.uid = 101;
        c1.ownerId = 1;
        c1.definitionId = "defend";
        c1.name = "防御";
        c1.description = "获得5点格挡";
        c1.type = CardType::Skill;
        c1.target = TargetType::Self;
        c1.cost = 1;
        c1.affordable = true;

        CardView c2;
        c2.uid = 102;
        c2.ownerId = 1;
        c2.definitionId = "strike";
        c2.name = "打击";
        c2.description = "造成6点伤害";
        c2.type = CardType::Attack;
        c2.target = TargetType::SingleEnemy;
        c2.cost = 1;
        c2.affordable = true;

        WireMessage msg;
        msg.kind = MessageKind::Update;
        msg.sequence = 9;
        Update upd;
        upd.accepted = true;
        upd.snapshot.battleId = "b-draw";
        upd.snapshot.drawPile = {c1, c2};
        msg.update = upd;

        const auto encoded = MessageCodec::encode(msg);
        const auto decoded = MessageCodec::decode(encoded);
        checkStage(decoded.has_value() && decoded->update.has_value(), "decode Update with drawPile");
        const auto& pile = decoded->update->snapshot.drawPile;
        checkStage(pile.size() == 2 && pile[0].uid == 101 && pile[0].definitionId == "defend"
                       && pile[1].uid == 102 && pile[1].definitionId == "strike",
                   "drawPile round-trip");
    }

    // Reject v2 and v3 packets while peekVersion extracts 2 and 3
    {
        WireMessage msg;
        msg.kind = MessageKind::Hello;
        msg.hello = "tester";
        auto bytesV4 = MessageCodec::encode(msg);
        checkStage(MessageCodec::peekVersion(bytesV4) == std::optional<std::uint32_t>{4}, "peek v4");

        auto bytesV2 = bytesV4;
        overwriteVersionU32(bytesV2, 0, 2);
        checkStage(MessageCodec::peekVersion(bytesV2) == std::optional<std::uint32_t>{2}, "peek v2");
        checkStage(!MessageCodec::decode(bytesV2).has_value(), "reject v2");

        auto bytesV3 = bytesV4;
        overwriteVersionU32(bytesV3, 0, 3);
        checkStage(MessageCodec::peekVersion(bytesV3) == std::optional<std::uint32_t>{3}, "peek v3");
        checkStage(!MessageCodec::decode(bytesV3).has_value(), "reject v3");
    }

    // Reject missing payloads and invalid enums for RoomCommand / RoomState / RoomError
    {
        WireMessage base;
        base.kind = MessageKind::Ping;
        const auto pingBytes = MessageCodec::encode(base);

        for (const auto targetKind : {MessageKind::RoomCommand, MessageKind::RoomState, MessageKind::RoomError}) {
            // Missing has_value / payload
            auto missing = pingBytes;
            missing[4] = static_cast<std::uint8_t>(targetKind);
            checkStage(!MessageCodec::decode(missing).has_value(), "reject truncated room message");

            // Explicit has_value = false (0)
            auto emptyPayload = missing;
            emptyPayload.push_back(0);
            checkStage(!MessageCodec::decode(emptyPayload).has_value(), "reject false-payload room message");
        }

        // Invalid MessageKind enum
        auto badKind = pingBytes;
        badKind[4] = 99;
        checkStage(!MessageCodec::decode(badKind).has_value(), "reject invalid MessageKind");

        // Invalid LanRoomCommandKind enum
        WireMessage cmdMsg;
        cmdMsg.kind = MessageKind::RoomCommand;
        cmdMsg.roomCommand = LanRoomCommand{.kind = LanRoomCommandKind::SetReady, .ready = true};
        auto badCmd = MessageCodec::encode(cmdMsg);
        // Last 3 bytes of RoomCommand: kind(1), has_char(1), ready(1)
        badCmd[badCmd.size() - 3] = 99;
        checkStage(!MessageCodec::decode(badCmd).has_value(), "reject invalid LanRoomCommandKind");

        // Invalid LanRoomErrorCode enum
        WireMessage errMsg;
        errMsg.kind = MessageKind::RoomError;
        errMsg.roomError = LanRoomError{.code = LanRoomErrorCode::NotAllowed, .expectedVersion = 4, .message = ""};
        auto badErr = MessageCodec::encode(errMsg);
        // Layout: ... has_err(1), code(1), expectedVersion(4), msgLen(4)
        badErr[badErr.size() - 9] = 99;
        checkStage(!MessageCodec::decode(badErr).has_value(), "reject invalid LanRoomErrorCode");

        // Invalid LanRoomPhase enum inside RoomState
        WireMessage stateMsg;
        stateMsg.kind = MessageKind::RoomState;
        stateMsg.roomState = LanRoomState{.phase = LanRoomPhase::Lobby};
        auto badState = MessageCodec::encode(stateMsg);
        // Find phase byte right after revision(8) + matchNumber(8) following has_state(1).
        // Encode a Ping to know exact header size before payload.
        const std::size_t headerLen = pingBytes.size();
        badState[headerLen + 1 + 8 + 8] = 99;
        checkStage(!MessageCodec::decode(badState).has_value(), "reject invalid LanRoomPhase");
    }
}

// 2. Room handshake, invalid IPs, port conflict, character/ready rules, authority, and 3rd client RoomFull.
void lanRoomHandshakeCharacterReadyAndAuthority() {
    LanRoomController host;
    LanRoomController guest;
    LanRoomController third;
    LanRoomController conflictHost;
    RoomCleanupGuard guard{{&host, &guest, &third, &conflictHost}, {}};

    checkStage(host.hostRoom(0, "房主"), "hostRoom ephemeral");
    const std::uint16_t port = host.boundPort();
    checkStage(port != 0 && host.phase() == LanRoomPhase::Hosting, "host listening state");

    // Invalid IPs and disallowed loopback
    {
        LanRoomController probe;
        RoomCleanupGuard probeGuard{{&probe}, {}};
        checkStage(!probe.joinRoom("0.0.0.0", port, "访客"), "reject 0.0.0.0");
        checkStage(!probe.view().lastError.empty() && probe.phase() == LanRoomPhase::Idle, "0.0.0.0 error");

        checkStage(!probe.joinRoom("999.1.1.1", port, "访客"), "reject 999.1.1.1");
        checkStage(!probe.view().lastError.empty(), "999.1.1.1 error");

        checkStage(!probe.joinRoom("abc", port, "访客"), "reject abc");
        checkStage(!probe.view().lastError.empty(), "abc error");

        checkStage(!probe.joinRoom("127.0.0.1", port, "访客", false), "reject loopback when disallowed");
        checkStage(!probe.view().lastError.empty(), "loopback disallowed error");
    }

    // Port already in use
    checkStage(!conflictHost.hostRoom(port, "冲突房主"), "port-in-use returns false");
    checkStage(!conflictHost.view().lastError.empty(), "port-in-use Chinese error");

    // Guest joins
    checkStage(guest.joinRoom("127.0.0.1", port, "访客"), "guest joinRoom");
    pollUntil(5000ms, "guest join handshake", [&] {
        return host.phase() == LanRoomPhase::Lobby && guest.phase() == LanRoomPhase::Lobby;
    }, {&host, &guest});

    // Ready before character selection rejected on both Host and Guest
    checkStage(!host.view().canToggleReady, "host cannot toggle ready before char");
    host.setReady(true);
    checkStage(!host.view().seats[0].ready, "host ready remains false without char");

    checkStage(!guest.view().canToggleReady, "guest cannot toggle ready before char");
    guest.setReady(true);
    pollFor(30ms, {&host, &guest});
    checkStage(!guest.view().seats[1].ready && !host.view().seats[1].ready,
               "guest ready remains false without char");

    // Both pick SAME character (BigFatFish) and ready up
    host.selectCharacter(CharacterId::BigFatFish);
    guest.selectCharacter(CharacterId::BigFatFish);
    pollUntil(5000ms, "both pick BigFatFish", [&] {
        const auto hv = host.view();
        const auto gv = guest.view();
        return hv.seats[0].character == CharacterId::BigFatFish
            && hv.seats[1].character == CharacterId::BigFatFish
            && gv.seats[0].character == CharacterId::BigFatFish
            && gv.seats[1].character == CharacterId::BigFatFish;
    }, {&host, &guest});

    host.setReady(true);
    guest.setReady(true);
    pollUntil(5000ms, "both ready", [&] {
        const auto hv = host.view();
        const auto gv = guest.view();
        return hv.seats[0].ready && hv.seats[1].ready && gv.seats[0].ready && gv.seats[1].ready;
    }, {&host, &guest});

    // Changing Guest character clears ONLY Guest's ready state
    guest.selectCharacter(CharacterId::SmallFatFish);
    pollUntil(5000ms, "guest change character clears only guest ready", [&] {
        const auto hv = host.view();
        const auto gv = guest.view();
        return hv.seats[1].character == CharacterId::SmallFatFish
            && !hv.seats[1].ready && hv.seats[0].ready
            && gv.seats[1].character == CharacterId::SmallFatFish
            && !gv.seats[1].ready && gv.seats[0].ready;
    }, {&host, &guest});

    // Host startBattle before both are ready is rejected
    host.startBattle();
    checkStage(host.phase() == LanRoomPhase::Lobby && !host.view().lastError.empty(),
               "host startBattle rejected when guest not ready");

    // Guest readies up, then Guest tries startBattle -> rejected by Host
    guest.setReady(true);
    pollUntil(5000ms, "guest re-ready", [&] {
        return host.view().seats[1].ready && guest.view().seats[1].ready;
    }, {&host, &guest});

    guest.startBattle();
    pollUntil(5000ms, "guest startBattle rejected", [&] {
        return !guest.view().lastError.empty();
    }, {&host, &guest});
    checkStage(host.phase() == LanRoomPhase::Lobby && guest.phase() == LanRoomPhase::Lobby,
               "stay in Lobby after guest startBattle");

    // 3rd client connecting to full room receives RoomFull without disturbing P2
    checkStage(third.joinRoom("127.0.0.1", port, "第三人"), "third joinRoom");
    pollUntil(5000ms, "third client rejected with RoomFull", [&] {
        return third.view().disconnected;
    }, {&host, &guest, &third});
    checkStage(!third.view().lastError.empty() || !third.view().disconnectReason.empty(),
               "third client has error/disconnectReason");

    pollFor(30ms, {&host, &guest});
    checkStage(host.phase() == LanRoomPhase::Lobby && guest.phase() == LanRoomPhase::Lobby
                   && !host.view().disconnected && !guest.view().disconnected
                   && host.view().seats[1].connected,
               "P2 undisturbed after 3rd client rejected");
}

// 3. Version mismatch visible without hang (both Host vs v3 Guest and Guest vs v3 Server).
void lanVersionMismatchVisibleWithoutHang() {
    // Part A: Host vs raw v3 client, then Host recovers for valid v4 Guest
    {
        LanRoomController host;
        LanRoomController validGuest;
        std::unique_ptr<ITransport> badClient = createTcpTransport();
        RoomCleanupGuard guard{{&host, &validGuest}, {&badClient}};

        checkStage(host.hostRoom(0, "房主"), "Part A hostRoom");
        const std::uint16_t port = host.boundPort();

        bool badConnected = false;
        bool badDisconnected = false;
        std::optional<LanRoomErrorCode> receivedErrCode;
        badClient->onConnectionChanged = [&](bool up) {
            if (up) {
                badConnected = true;
                auto frame = MessageCodec::encodeFrame(WireMessage{
                    .kind = MessageKind::Hello,
                    .hello = "旧版访客",
                });
                // Frame has 4-byte length prefix, then 4-byte protocolVersion.
                overwriteVersionU32(frame, 4, 3);
                badClient->connection()->send(frame);
            } else {
                badDisconnected = true;
            }
        };
        badClient->onMessage = [&](std::span<const std::uint8_t> bytes) {
            const auto msg = MessageCodec::decode(bytes);
            if (msg && msg->kind == MessageKind::RoomError && msg->roomError) {
                receivedErrCode = msg->roomError->code;
            }
        };
        badClient->connect("127.0.0.1", port);

        pollUntil(5000ms, "Host detects v3 client and recovers", [&] {
            return badConnected && badDisconnected && host.phase() == LanRoomPhase::Hosting
                && !host.view().disconnected && !host.view().lastError.empty();
        }, {&host}, {badClient.get()});

        checkStage(receivedErrCode == std::optional<LanRoomErrorCode>{LanRoomErrorCode::VersionMismatch},
                   "badClient received VersionMismatch");

        // Valid v4 Guest can subsequently join
        checkStage(validGuest.joinRoom("127.0.0.1", port, "新版访客"), "validGuest joinRoom");
        pollUntil(5000ms, "valid v4 guest joins after mismatch recovery", [&] {
            return host.phase() == LanRoomPhase::Lobby && validGuest.phase() == LanRoomPhase::Lobby;
        }, {&host, &validGuest});
    }

    // Part B: Guest vs raw v3 server -> Guest fails immediately without hanging
    {
        std::unique_ptr<ITransport> badServer = createTcpTransport();
        LanRoomController guest;
        RoomCleanupGuard guard{{&guest}, {&badServer}};

        badServer->listen(0);
        const std::uint16_t port = badServer->boundPort();
        checkStage(port != 0, "Part B badServer boundPort");

        bool sentV3 = false;
        badServer->onConnectionChanged = [&](bool up) {
            if (up && !sentV3 && badServer->connection()) {
                sentV3 = true;
                auto frame = MessageCodec::encodeFrame(WireMessage{
                    .kind = MessageKind::Hello,
                    .hello = "v3-server",
                });
                overwriteVersionU32(frame, 4, 3);
                badServer->connection()->send(frame);
            }
        };

        guest.setTimeouts(5000ms, 2000ms, 8000ms);
        checkStage(guest.joinRoom("127.0.0.1", port, "访客"), "Part B guest joinRoom");

        const auto start = std::chrono::steady_clock::now();
        pollUntil(2000ms, "Guest detects v3 server immediately", [&] {
            return guest.phase() != LanRoomPhase::Connecting && guest.view().disconnected;
        }, {&guest}, {badServer.get()});
        const auto elapsed = std::chrono::steady_clock::now() - start;
        checkStage(elapsed < 1500ms, "Part B did not hang until handshake timeout");
        checkStage(guest.view().lastError.find("协议版本不兼容") != std::string::npos,
                   "Part B visible version mismatch error", guest.view().lastError);
    }
}

// 4. Full battle privacy, canonical drawPile, same requestId, duplicate idempotency, authority, race, end-turn sync.
void lanFullBattlePrivacySimultaneousPlayAndSelection() {
    LanRoomController host;
    LanRoomController guest;
    RoomCleanupGuard guard{{&host, &guest}, {}};

    setupLobbyAndReady(host, guest, CharacterId::SmallFatFish, CharacterId::BigFatFish, "battle4");
    host.startBattle(2026ULL);

    pollUntil(5000ms, "both enter InBattle", [&] {
        return host.phase() == LanRoomPhase::InBattle && guest.phase() == LanRoomPhase::InBattle
            && host.hasReadyBattleSession() && guest.hasReadyBattleSession();
    }, {&host, &guest});

    auto hostSess = host.activeSession();
    auto guestSess = guest.activeSession();
    checkStage(hostSess && guestSess, "sessions non-null");

    const auto hSnap0 = hostSess->snapshot();
    const auto gSnap0 = guestSess->snapshot();
    checkStage(!hSnap0.battleId.empty() && hSnap0.battleId == gSnap0.battleId, "same battleId");
    checkStage(hSnap0.enemies.size() == 2 && gSnap0.enemies.size() == 2, "2 enemies");
    checkStage(hSnap0.enemies[0].name == gSnap0.enemies[0].name
                   && hSnap0.enemies[0].hp == gSnap0.enemies[0].hp
                   && hSnap0.enemies[1].name == gSnap0.enemies[1].name
                   && hSnap0.enemies[1].hp == gSnap0.enemies[1].hp,
               "identical enemies");
    checkStage(hSnap0.controlledPlayers == std::vector<ActorId>{1}, "P1 only controls {1}");
    checkStage(gSnap0.controlledPlayers == std::vector<ActorId>{2}, "P2 only controls {2}");

    auto checkSeatPrivacy = [](const GameSnapshot& snap, ActorId seatId, std::string_view stage) {
        for (const auto& c : snap.hand) checkStage(c.ownerId == seatId, stage, "hand owner mismatch");
        for (const auto& c : snap.discard) checkStage(c.ownerId == seatId, stage, "discard owner mismatch");
        for (const auto& c : snap.drawPile) checkStage(c.ownerId == seatId, stage, "drawPile owner mismatch");
        checkStage(isCanonicalDrawPileOrder(snap.drawPile), stage, "drawPile not canonical sorted");
    };
    checkSeatPrivacy(hSnap0, 1, "P1 initial privacy");
    checkSeatPrivacy(gSnap0, 2, "P2 initial privacy");

    // Both P1 and P2 use the SAME requestId (id == 1) without colliding
    const CardView* p1Card1 = findPlayableCard(hSnap0, 1, true);
    const CardView* p2Card1 = findPlayableCard(gSnap0, 2, true);
    const EnemyView* enemy0 = firstAliveEnemy(hSnap0);
    checkStage(p1Card1 && p2Card1 && enemy0, "initial playable cards and enemy");

    auto ctx1 = hostSess->nextContext(1);
    auto ctx2 = guestSess->nextContext(2);
    checkStage(ctx1.id == 1 && ctx2.id == 1, "both start with requestId == 1");

    const std::optional<ActorId> t1 = requiresExplicitTarget(p1Card1->target) ? std::optional<ActorId>{enemy0->id} : std::nullopt;
    const std::optional<ActorId> t2 = requiresExplicitTarget(p2Card1->target) ? std::optional<ActorId>{enemy0->id} : std::nullopt;

    (void)hostSess->drainUpdates();
    (void)guestSess->drainUpdates();

    hostSess->submit(ctx1, PlayCard{p1Card1->uid, t1});
    guestSess->submit(ctx2, PlayCard{p2Card1->uid, t2});

    bool p1Ack = false;
    bool p2Ack = false;
    pollUntil(5000ms, "simultaneous id=1 PlayCard", [&] {
        for (const auto& u : hostSess->drainUpdates()) {
            if (u.context.playerId == 1 && u.context.id == 1 && u.accepted) p1Ack = true;
        }
        for (const auto& u : guestSess->drainUpdates()) {
            if (u.context.playerId == 2 && u.context.id == 1 && u.accepted) p2Ack = true;
        }
        return p1Ack && p2Ack;
    }, {&host, &guest});

    // Duplicate submission: resend P2's exact same framed PlayCard twice
    {
        const auto gBefore = guestSess->snapshot();
        const CardView* p2DupCard = findPlayableCard(gBefore, 2, true);
        const EnemyView* targetEnemy = firstAliveEnemy(gBefore);
        checkStage(p2DupCard && targetEnemy, "P2 card for duplicate test");
        const int energyBefore = gBefore.energy[1];
        const int cardCost = p2DupCard->cost;

        const auto dupCtx = guestSess->nextContext(2);
        const std::optional<ActorId> dupTarget = requiresExplicitTarget(p2DupCard->target)
            ? std::optional<ActorId>{targetEnemy->id}
            : std::nullopt;
        const auto frame = MessageCodec::encodeFrame(WireMessage{
            .kind = MessageKind::Request,
            .requestId = dupCtx.id,
            .sequence = dupCtx.sequence,
            .context = dupCtx,
            .request = PlayCard{p2DupCard->uid, dupTarget},
        });
        checkStage(guest.sendRawFrameForTest(frame), "sendRawFrameForTest #1");
        checkStage(guest.sendRawFrameForTest(frame), "sendRawFrameForTest #2");

        pollUntil(5000ms, "duplicate PlayCard applied once", [&] {
            return guestSess->snapshot().energy[1] == energyBefore - cardCost;
        }, {&host, &guest});
        pollFor(30ms, {&host, &guest});
        checkStage(guestSess->snapshot().energy[1] == energyBefore - cardCost,
                   "duplicate PlayCard did not spend energy twice");
    }

    // Unauthorized requests during battle from Guest (StartCoopBattle, StartBattle, forged playerId = 1)
    {
        (void)hostSess->drainUpdates();
        (void)guestSess->drainUpdates();

        const auto sendUnauth = [&](RequestContext ctx, Request req) {
            const auto frame = MessageCodec::encodeFrame(WireMessage{
                .kind = MessageKind::Request,
                .requestId = ctx.id,
                .sequence = ctx.sequence,
                .context = ctx,
                .request = std::move(req),
            });
            checkStage(guest.sendRawFrameForTest(frame), "sendRawFrameForTest unauthorized");
        };

        auto c1 = guestSess->nextContext(2);
        sendUnauth(c1, StartCoopBattle{});
        auto c2 = guestSess->nextContext(2);
        sendUnauth(c2, StartBattle{});
        auto c3 = guestSess->nextContext(1); // forged playerId = 1!
        sendUnauth(c3, EndTurn{});

        int rejectedCount = 0;
        pollUntil(5000ms, "unauthorized battle requests rejected to guest", [&] {
            for (const auto& u : guestSess->drainUpdates()) {
                if (!u.accepted && (u.context.id == c1.id || u.context.id == c2.id || u.context.id == c3.id)) {
                    ++rejectedCount;
                }
            }
            return rejectedCount == 3;
        }, {&host, &guest});

        const auto hUpd = hostSess->drainUpdates();
        for (const auto& u : hUpd) {
            checkStage(u.accepted, "host received no error from guest unauthorized requests");
        }
        checkStage(host.phase() == LanRoomPhase::InBattle && !hostSess->snapshot().endedTurn[0],
                   "P1 uninterrupted by guest forged/unauthorized requests");
    }

    // Invalid target rejection: requester-only, card stays in hand, energy unchanged
    {
        const auto gBefore = guestSess->snapshot();
        const CardView* atk = nullptr;
        for (const auto& c : gBefore.hand) {
            if (c.ownerId == 2 && c.type == CardType::Attack && c.cost <= gBefore.energy[1]) {
                atk = &c;
                break;
            }
        }
        if (atk) {
            const int energyBefore = gBefore.energy[1];
            const std::size_t handBefore = gBefore.hand.size();
            (void)guestSess->drainUpdates();
            const auto badCtx = guestSess->nextContext(2);
            guestSess->submit(badCtx, PlayCard{atk->uid, ActorId{99999}});

            bool gotReject = false;
            pollUntil(5000ms, "invalid target rejected", [&] {
                for (const auto& u : guestSess->drainUpdates()) {
                    if (u.context.id == badCtx.id && !u.accepted && u.error == SessionError::InvalidTarget) {
                        gotReject = true;
                    }
                }
                return gotReject;
            }, {&host, &guest});

            const auto gAfter = guestSess->snapshot();
            checkStage(gAfter.energy[1] == energyBefore && gAfter.hand.size() == handBefore,
                       "invalid target kept card in hand and energy unchanged");
        }
    }

    // End-turn synchronization: P1 ends turn -> P1 waits while P2 still plays -> P2 ends turn -> Round 2
    {
        const auto endCtx1 = hostSess->nextContext(1);
        hostSess->submit(endCtx1, EndTurn{});
        pollUntil(5000ms, "P1 ended turn", [&] {
            const auto hs = hostSess->snapshot();
            const auto gs = guestSess->snapshot();
            return hs.round == 1 && hs.endedTurn[0] && !hs.endedTurn[1]
                && gs.round == 1 && gs.endedTurn[0] && !gs.endedTurn[1];
        }, {&host, &guest});

        // P2 can still play a card if affordable
        const auto gMid = guestSess->snapshot();
        if (const CardView* p2Late = findPlayableCard(gMid, 2, false)) {
            const EnemyView* en = firstAliveEnemy(gMid);
            const std::optional<ActorId> tgt = requiresExplicitTarget(p2Late->target) && en
                ? std::optional<ActorId>{en->id}
                : std::nullopt;
            const auto lateCtx = guestSess->nextContext(2);
            (void)guestSess->drainUpdates();
            guestSess->submit(lateCtx, PlayCard{p2Late->uid, tgt});
            bool lateAck = false;
            pollUntil(5000ms, "P2 plays card after P1 ended turn", [&] {
                for (const auto& u : guestSess->drainUpdates()) {
                    if (u.context.id == lateCtx.id && u.accepted) lateAck = true;
                }
                return lateAck;
            }, {&host, &guest});
        }

        const auto endCtx2 = guestSess->nextContext(2);
        guestSess->submit(endCtx2, EndTurn{});
        pollUntil(5000ms, "Round 2 synced on both sides", [&] {
            const auto hs = hostSess->snapshot();
            const auto gs = guestSess->snapshot();
            return hs.round == 2 && gs.round == 2 && !hs.endedTurn[0] && !hs.endedTurn[1];
        }, {&host, &guest});

        const auto hs2 = hostSess->snapshot();
        const auto gs2 = guestSess->snapshot();
        checkStage(hs2.hp == gs2.hp && hs2.playerBlocks == gs2.playerBlocks, "Round 2 HP/block match");
        checkStage(hs2.enemies.size() == gs2.enemies.size(), "Round 2 enemy count match");
        for (std::size_t i = 0; i < hs2.enemies.size(); ++i) {
            checkStage(hs2.enemies[i].hp == gs2.enemies[i].hp
                           && hs2.enemies[i].block == gs2.enemies[i].block
                           && hs2.enemies[i].intent.label == gs2.enemies[i].intent.label
                           && hs2.enemies[i].intent.damage == gs2.enemies[i].intent.damage,
                       "Round 2 enemy state/intent match");
        }
        checkSeatPrivacy(hs2, 1, "P1 Round 2 privacy");
        checkSeatPrivacy(gs2, 2, "P2 Round 2 privacy");
    }
}

void playUntilBattleEnds(LanRoomController& host,
                         LanRoomController& guest,
                         const std::shared_ptr<IGameSession>& hostSess,
                         const std::shared_ptr<IGameSession>& guestSess,
                         std::string_view stage) {
    const auto playOneSeatStep = [&](const std::shared_ptr<IGameSession>& sess, ActorId seatId) {
        const auto snap = sess->snapshot();
        if (snap.battlePhase != BattlePhase::PlayerTurn) {
            return;
        }
        if (snap.selection && snap.selection->playerId == seatId && !snap.selection->candidates.empty()) {
            const auto ctx = sess->nextContext(seatId);
            sess->submit(ctx, SelectCard{snap.selection->candidates.front().uid});
            return;
        }
        const std::size_t seatIdx = seatId == 1 ? 0 : 1;
        if (seatIdx < snap.endedTurn.size() && snap.endedTurn[seatIdx]) {
            return;
        }
        if (const CardView* card = findPlayableCard(snap, seatId, true)) {
            const EnemyView* enemy = firstAliveEnemy(snap);
            if (!requiresExplicitTarget(card->target) || enemy != nullptr) {
                const std::optional<ActorId> tgt = requiresExplicitTarget(card->target)
                    ? std::optional<ActorId>{enemy->id}
                    : std::nullopt;
                const auto ctx = sess->nextContext(seatId);
                sess->submit(ctx, PlayCard{card->uid, tgt});
                return;
            }
        }
        const auto ctx = sess->nextContext(seatId);
        sess->submit(ctx, EndTurn{});
    };

    const auto deadline = std::chrono::steady_clock::now() + 5000ms;
    while (host.phase() != LanRoomPhase::Result || guest.phase() != LanRoomPhase::Result) {
        host.poll(1.0f / 60.0f);
        guest.poll(1.0f / 60.0f);
        (void)hostSess->drainUpdates();
        (void)guestSess->drainUpdates();

        if (host.phase() == LanRoomPhase::InBattle && guest.phase() == LanRoomPhase::InBattle) {
            playOneSeatStep(hostSess, 1);
            playOneSeatStep(guestSess, 2);
        }

        if (std::chrono::steady_clock::now() > deadline) {
            throw std::runtime_error("Timeout at stage: " + std::string(stage));
        }
        std::this_thread::sleep_for(1ms);
    }
}

// 5. Full battle to Victory -> Result -> Return to Lobby -> Rematch with new battleId.
void lanBattleVictoryReturnToLobbyAndRematch() {
    LanRoomController host;
    LanRoomController guest;
    RoomCleanupGuard guard{{&host, &guest}, {}};

    setupLobbyAndReady(host, guest, CharacterId::BigFatFish, CharacterId::BigFatFish, "rematch");
    host.startBattle(2026ULL);

    pollUntil(5000ms, "battle #1 start", [&] {
        return host.phase() == LanRoomPhase::InBattle && guest.phase() == LanRoomPhase::InBattle
            && host.hasReadyBattleSession() && guest.hasReadyBattleSession();
    }, {&host, &guest});

    auto hostSess1 = host.activeSession();
    auto guestSess1 = guest.activeSession();
    const std::string battleId1 = hostSess1->snapshot().battleId;
    const std::string scopeId1 = hostSess1->snapshot().scopeId;
    checkStage(host.view().matchNumber == 1 && guest.view().matchNumber == 1, "matchNumber == 1");

    playUntilBattleEnds(host, guest, hostSess1, guestSess1, "battle #1 completion");

    const auto hResult = hostSess1->snapshot();
    const auto gResult = guestSess1->snapshot();
    checkStage(hResult.battlePhase == BattlePhase::Victory && gResult.battlePhase == BattlePhase::Victory,
               "both observe Victory");
    checkStage(hResult.battleId == battleId1 && gResult.battleId == battleId1, "Result battleId matches");

    // Guest confirms return alone -> stay in Result
    guest.confirmReturnToLobby();
    pollUntil(5000ms, "guest confirmReturnToLobby", [&] {
        return host.view().seats[1].returnConfirmed && !host.view().seats[0].returnConfirmed;
    }, {&host, &guest});
    checkStage(host.phase() == LanRoomPhase::Result && guest.phase() == LanRoomPhase::Result,
               "stay in Result when only guest confirmed");

    // Host confirms return -> both return to Lobby on same TCP connection, ready cleared
    host.confirmReturnToLobby();
    pollUntil(5000ms, "both return to Lobby", [&] {
        const auto hv = host.view();
        const auto gv = guest.view();
        return hv.phase == LanRoomPhase::Lobby && gv.phase == LanRoomPhase::Lobby
            && !hv.seats[0].ready && !hv.seats[1].ready
            && !gv.seats[0].ready && !gv.seats[1].ready;
    }, {&host, &guest});

    // Re-ready and start battle #2
    host.setReady(true);
    guest.setReady(true);
    pollUntil(5000ms, "rematch re-ready", [&] {
        return host.view().seats[0].ready && host.view().seats[1].ready
            && guest.view().seats[0].ready && guest.view().seats[1].ready;
    }, {&host, &guest});

    host.startBattle(9999ULL);
    pollUntil(5000ms, "battle #2 start", [&] {
        return host.phase() == LanRoomPhase::InBattle && guest.phase() == LanRoomPhase::InBattle
            && host.view().matchNumber == 2 && guest.view().matchNumber == 2
            && host.hasReadyBattleSession() && guest.hasReadyBattleSession();
    }, {&host, &guest});

    auto hostSess2 = host.activeSession();
    auto guestSess2 = guest.activeSession();
    const std::string battleId2 = hostSess2->snapshot().battleId;
    checkStage(!battleId2.empty() && battleId2 != battleId1, "battle #2 has new battleId");
    checkStage(guestSess2->snapshot().battleId == battleId2, "guest battle #2 battleId matches");

    // Stale battle #1 request cannot apply to battle #2
    {
        (void)guestSess2->drainUpdates();
        const RequestContext staleCtx{9001, 9001, scopeId1, 2, battleId1};
        const auto staleFrame = MessageCodec::encodeFrame(WireMessage{
            .kind = MessageKind::Request,
            .requestId = staleCtx.id,
            .sequence = staleCtx.sequence,
            .context = staleCtx,
            .request = EndTurn{},
        });
        checkStage(guest.sendRawFrameForTest(staleFrame), "send stale battle #1 frame");
        bool staleRejected = false;
        pollUntil(5000ms, "stale battle #1 request rejected", [&] {
            for (const auto& u : guestSess2->drainUpdates()) {
                if (u.context.id == staleCtx.id && !u.accepted) {
                    staleRejected = true;
                }
            }
            return staleRejected;
        }, {&host, &guest});
        checkStage(!hostSess2->snapshot().endedTurn[1], "battle #2 unaffected by stale request");
    }

    // Play 1 card in battle #2 cleanly
    const auto gSnap2 = guestSess2->snapshot();
    if (const CardView* c = findPlayableCard(gSnap2, 2, true)) {
        const EnemyView* en = firstAliveEnemy(gSnap2);
        const std::optional<ActorId> tgt = requiresExplicitTarget(c->target) && en
            ? std::optional<ActorId>{en->id}
            : std::nullopt;
        const auto ctx = guestSess2->nextContext(2);
        (void)guestSess2->drainUpdates();
        guestSess2->submit(ctx, PlayCard{c->uid, tgt});
        bool ack2 = false;
        pollUntil(5000ms, "battle #2 card play accepted", [&] {
            for (const auto& u : guestSess2->drainUpdates()) {
                if (u.context.id == ctx.id && u.accepted) ack2 = true;
            }
            return ack2;
        }, {&host, &guest});
    }
}

// 6. Disconnect during battle + immediate rehost on same port, handshake timeout, and heartbeat timeout.
void lanDisconnectHeartbeatTimeoutAndRehost() {
    // Subcase A: Abrupt disconnect during battle -> Host cleans up, frees port, rehosts same port
    {
        LanRoomController host;
        LanRoomController guest;
        RoomCleanupGuard guard{{&host, &guest}, {}};

        setupLobbyAndReady(host, guest, CharacterId::BigFatFish, CharacterId::BigFatFish, "subcaseA");
        const std::uint16_t port = host.boundPort();
        host.startBattle(2026ULL);

        pollUntil(5000ms, "Subcase A InBattle", [&] {
            return host.phase() == LanRoomPhase::InBattle && guest.phase() == LanRoomPhase::InBattle;
        }, {&host, &guest});

        guest.leaveRoom();
        pollUntil(5000ms, "Host detects guest disconnect during battle", [&] {
            const auto hv = host.view();
            return hv.disconnected && !hv.disconnectReason.empty()
                && hv.phase == LanRoomPhase::Idle && !host.hasReadyBattleSession();
        }, {&host});

        checkStage(host.hostRoom(port, "房主"), "Host immediately rehosts same port");
        checkStage(host.phase() == LanRoomPhase::Hosting && host.boundPort() == port,
                   "Rehosted on exact same port");
    }

    // Subcase B1: Handshake timeout against silent TCP server
    {
        std::unique_ptr<ITransport> silentServer = createTcpTransport();
        LanRoomController guest;
        RoomCleanupGuard guard{{&guest}, {&silentServer}};

        silentServer->listen(0);
        const std::uint16_t port = silentServer->boundPort();
        checkStage(port != 0, "Subcase B1 silentServer boundPort");

        guest.setTimeouts(200ms, 50ms, 180ms);
        checkStage(guest.joinRoom("127.0.0.1", port, "访客"), "Subcase B1 guest joinRoom");

        pollUntil(2000ms, "Guest handshake timeout", [&] {
            return guest.phase() == LanRoomPhase::Idle && !guest.view().lastError.empty();
        }, {&guest}, {silentServer.get()});
        checkStage(guest.view().lastError.find("超时") != std::string::npos,
                   "Handshake timeout error visible", guest.view().lastError);
    }

    // Subcase B2: Heartbeat timeout on connected pair when peer stops responding
    {
        LanRoomController host;
        LanRoomController guest;
        RoomCleanupGuard guard{{&host, &guest}, {}};

        host.setTimeouts(500ms, 50ms, 180ms);
        guest.setTimeouts(500ms, 50ms, 180ms);
        setupLobbyAndReady(host, guest, CharacterId::BigFatFish, CharacterId::BigFatFish, "subcaseB2");

        // Stop polling host so it stops replying to Guest's pings; Guest hits heartbeat timeout.
        pollUntil(2000ms, "Guest heartbeat timeout", [&] {
            return guest.view().disconnected;
        }, {&guest});
        checkStage(guest.view().lastError.find("连接超时") != std::string::npos
                       || guest.view().disconnectReason.find("连接超时") != std::string::npos,
                   "Heartbeat timeout error visible", guest.view().lastError);
    }
}

// 7. Host interface ranking (physical LAN before virtual NICs), manual selection, and live detection parity.
void lanHostInterfaceRankingAndManualSelection() {
    const std::vector<LocalNetworkInterface> mixed{
        {"vEthernet (WSL)", "172.31.240.1"},
        {"VMware Network Adapter VMnet8", "192.168.184.1"},
        {"Clash", "198.18.0.1"},
        {"Tailscale", "100.81.87.238"},
        {"以太网", "10.10.0.5"},
        {"WLAN", "192.168.31.88"},
    };

    const auto ranked = rankLocalNetworkInterfaces(mixed);
    checkStage(ranked.size() == 6, "ranked interface count == 6");
    checkStage(ranked[0].ipv4 == "192.168.31.88" && !ranked[0].isVirtual && ranked[0].isPhysicalLan,
               "index 0 is WLAN physical LAN");
    checkStage(ranked[1].ipv4 == "10.10.0.5" && !ranked[1].isVirtual && ranked[1].isPhysicalLan,
               "index 1 is Ethernet physical LAN");
    for (std::size_t i = 2; i < ranked.size(); ++i) {
        checkStage(ranked[i].isVirtual, "virtual NIC appears after physical NICs");
    }

    LanRoomController host;
    RoomCleanupGuard guard{{&host}, {}};
    checkStage(host.hostRoom(0, "房主"), "hostRoom for interface selection");
    const std::uint16_t port = host.boundPort();
    checkStage(port != 0, "boundPort non-zero");

    host.setDetectedInterfacesForTest(mixed);
    const std::string portSuffix = ":" + std::to_string(port);
    checkStage(host.view().primaryHostAddress == "192.168.31.88" + portSuffix,
               "default primaryHostAddress is top ranked physical LAN");
    checkStage(host.view().selectedHostAddressIndex == 0, "default selectedHostAddressIndex == 0");
    checkStage(host.formattedHostAddress(1) == "10.10.0.5" + portSuffix,
               "formattedHostAddress(1) matches second physical LAN");

    host.selectHostAddress(1);
    checkStage(host.view().primaryHostAddress == "10.10.0.5" + portSuffix,
               "primaryHostAddress updated after selectHostAddress(1)");
    checkStage(host.view().selectedHostAddressIndex == 1, "selectedHostAddressIndex == 1");

    // Campus CGNAT Wi-Fi (e.g. WLAN 100.81.87.238) must still outrank WSL & Mihomo virtual adapters.
    {
        const std::vector<LocalNetworkInterface> campusRaw = {
            {"vEthernet (WSL (Hyper-V firewall))", "172.31.240.1", false, false},
            {"Mihomo", "198.18.0.1", false, false},
            {"WLAN", "100.81.87.238", false, false},
        };
        const auto campusRanked = rankLocalNetworkInterfaces(campusRaw);
        checkStage(campusRanked.size() == 3, "campus NIC count");
        checkStage(campusRanked[0].ipv4 == "100.81.87.238" && !campusRanked[0].isVirtual && campusRanked[0].isPhysicalLan,
                   "campus physical WLAN CGNAT outranks WSL/Mihomo");
        checkStage(campusRanked[1].isVirtual && campusRanked[2].isVirtual, "WSL and Mihomo marked virtual");
    }

    const auto detectedIfs = detectLocalNetworkInterfaces();
    const auto detectedIps = detectLocalIPv4Addresses();
    checkStage(detectedIfs.size() == detectedIps.size(), "detectLocalNetworkInterfaces and IPv4 sizes match");
    for (std::size_t i = 0; i < detectedIfs.size(); ++i) {
        checkStage(detectedIfs[i].ipv4 == detectedIps[i], "detected interface IPv4 order matches 1:1");
    }
}

// 8. Same-seed rematch assigns a new battleId and rejects stale battle #1 or empty-battleId requests.
void lanSameSeedRematchRejectsStaleBattleRequest() {
    LanRoomController host;
    LanRoomController guest;
    RoomCleanupGuard guard{{&host, &guest}, {}};

    setupLobbyAndReady(host, guest, CharacterId::BigFatFish, CharacterId::BigFatFish, "sameSeed");
    host.startBattle(2026ULL);

    pollUntil(5000ms, "sameSeed battle #1 start", [&] {
        return host.phase() == LanRoomPhase::InBattle && guest.phase() == LanRoomPhase::InBattle
            && host.hasReadyBattleSession() && guest.hasReadyBattleSession();
    }, {&host, &guest});

    auto hostSess1 = host.activeSession();
    auto guestSess1 = guest.activeSession();
    const std::string battleId1 = hostSess1->snapshot().battleId;
    const std::string scopeId1 = hostSess1->snapshot().scopeId;
    checkStage(battleId1 == "battle-1", "battleId1 == battle-1", battleId1);
    checkStage(scopeId1 == "battle:2026", "scopeId1 == battle:2026", scopeId1);

    const RequestContext staleCtx{999, 999, scopeId1, 2, battleId1};

    playUntilBattleEnds(host, guest, hostSess1, guestSess1, "sameSeed battle #1 completion");
    checkStage(hostSess1->snapshot().battlePhase == BattlePhase::Victory
                   && guestSess1->snapshot().battlePhase == BattlePhase::Victory,
               "sameSeed battle #1 Victory");

    guest.confirmReturnToLobby();
    host.confirmReturnToLobby();
    pollUntil(5000ms, "sameSeed both return to Lobby", [&] {
        const auto hv = host.view();
        const auto gv = guest.view();
        return hv.phase == LanRoomPhase::Lobby && gv.phase == LanRoomPhase::Lobby
            && !hv.seats[0].ready && !hv.seats[1].ready
            && !gv.seats[0].ready && !gv.seats[1].ready;
    }, {&host, &guest});

    host.setReady(true);
    guest.setReady(true);
    pollUntil(5000ms, "sameSeed re-ready", [&] {
        return host.view().seats[0].ready && host.view().seats[1].ready
            && guest.view().seats[0].ready && guest.view().seats[1].ready;
    }, {&host, &guest});

    host.startBattle(2026ULL);
    pollUntil(5000ms, "sameSeed battle #2 start", [&] {
        return host.phase() == LanRoomPhase::InBattle && guest.phase() == LanRoomPhase::InBattle
            && host.view().matchNumber == 2 && guest.view().matchNumber == 2
            && host.hasReadyBattleSession() && guest.hasReadyBattleSession();
    }, {&host, &guest});

    auto hostSess2 = host.activeSession();
    auto guestSess2 = guest.activeSession();
    const std::string battleId2 = hostSess2->snapshot().battleId;
    checkStage(!battleId2.empty() && battleId2 != battleId1, "sameSeed battle #2 has new battleId");
    checkStage(hostSess2->snapshot().scopeId == "battle:2026"
                   && guestSess2->snapshot().scopeId == "battle:2026",
               "both sides keep scopeId == battle:2026");

    // Send stale battle #1 request with same scopeId but old battleId1
    (void)guestSess2->drainUpdates();
    const auto staleFrame = MessageCodec::encodeFrame(WireMessage{
        .kind = MessageKind::Request,
        .requestId = staleCtx.id,
        .sequence = staleCtx.sequence,
        .context = staleCtx,
        .request = EndTurn{},
    });
    checkStage(guest.sendRawFrameForTest(staleFrame), "send stale same-seed frame");

    bool staleRejected = false;
    pollUntil(5000ms, "stale same-seed request rejected", [&] {
        for (const auto& u : guestSess2->drainUpdates()) {
            if (!u.accepted && u.context.id == 999) {
                staleRejected = true;
            }
        }
        return staleRejected;
    }, {&host, &guest});

    checkStage(!hostSess2->snapshot().endedTurn[1] && !guestSess2->snapshot().endedTurn[1]
                   && hostSess2->snapshot().round == 1 && guestSess2->snapshot().round == 1,
               "P2 endedTurn[1] still false and round == 1 after stale battleId1 request");

    // Send request with empty battleId
    const RequestContext emptyBattleCtx{1000, 1000, "battle:2026", 2, ""};
    const auto emptyBattleFrame = MessageCodec::encodeFrame(WireMessage{
        .kind = MessageKind::Request,
        .requestId = emptyBattleCtx.id,
        .sequence = emptyBattleCtx.sequence,
        .context = emptyBattleCtx,
        .request = EndTurn{},
    });
    checkStage(guest.sendRawFrameForTest(emptyBattleFrame), "send empty-battleId frame");

    bool emptyRejected = false;
    pollUntil(5000ms, "empty-battleId request rejected", [&] {
        for (const auto& u : guestSess2->drainUpdates()) {
            if (!u.accepted && u.context.id == 1000) {
                emptyRejected = true;
            }
        }
        return emptyRejected;
    }, {&host, &guest});

    checkStage(!hostSess2->snapshot().endedTurn[1] && !guestSess2->snapshot().endedTurn[1]
                   && hostSess2->snapshot().round == 1 && guestSess2->snapshot().round == 1,
               "P2 endedTurn[1] still false and round == 1 after empty battleId request");

    // Normal battle #2 action from P2 still succeeds
    const auto gSnap2 = guestSess2->snapshot();
    const CardView* playable = findPlayableCard(gSnap2, 2, true);
    const EnemyView* enemy = firstAliveEnemy(gSnap2);
    const auto validCtx = guestSess2->nextContext(2);
    (void)guestSess2->drainUpdates();
    if (playable && (!requiresExplicitTarget(playable->target) || enemy != nullptr)) {
        const std::optional<ActorId> tgt = requiresExplicitTarget(playable->target)
            ? std::optional<ActorId>{enemy->id}
            : std::nullopt;
        guestSess2->submit(validCtx, PlayCard{playable->uid, tgt});
    } else {
        guestSess2->submit(validCtx, EndTurn{});
    }

    bool validAccepted = false;
    pollUntil(5000ms, "normal battle #2 P2 request accepted", [&] {
        for (const auto& u : guestSess2->drainUpdates()) {
            if (u.accepted && u.context.id == validCtx.id) {
                validAccepted = true;
            }
        }
        return validAccepted;
    }, {&host, &guest});
}

// 9. Co-op Defeat sync when both SmallFatFish players only end turn until defeated, then return to Lobby.
void lanCoopDefeatSyncWhenBothPlayersOnlyEndTurn() {
    LanRoomController host;
    LanRoomController guest;
    RoomCleanupGuard guard{{&host, &guest}, {}};

    setupLobbyAndReady(host, guest, CharacterId::SmallFatFish, CharacterId::SmallFatFish, "defeatSync");
    host.startBattle(2026ULL);

    pollUntil(5000ms, "defeatSync battle start", [&] {
        return host.phase() == LanRoomPhase::InBattle && guest.phase() == LanRoomPhase::InBattle
            && host.hasReadyBattleSession() && guest.hasReadyBattleSession();
    }, {&host, &guest});

    auto hostSess = host.activeSession();
    auto guestSess = guest.activeSession();
    checkStage(hostSess && guestSess, "defeatSync sessions non-null");

    for (int iter = 0; iter < 60; ++iter) {
        if (host.phase() == LanRoomPhase::Result && guest.phase() == LanRoomPhase::Result) {
            break;
        }
        const auto hs = hostSess->snapshot();
        const auto gs = guestSess->snapshot();
        if (hs.battlePhase != BattlePhase::PlayerTurn) {
            pollUntil(5000ms, "defeatSync wait Result", [&] {
                return host.phase() == LanRoomPhase::Result && guest.phase() == LanRoomPhase::Result;
            }, {&host, &guest});
            break;
        }

        const int currentRound = hs.round;
        if (hs.hp.size() >= 1 && hs.hp[0] > 0 && !hs.endedTurn[0]) {
            hostSess->submit(hostSess->nextContext(1), EndTurn{});
        }
        if (gs.hp.size() >= 2 && gs.hp[1] > 0 && !gs.endedTurn[1]) {
            guestSess->submit(guestSess->nextContext(2), EndTurn{});
        }

        pollUntil(5000ms, "defeatSync round advance or Result", [&] {
            (void)hostSess->drainUpdates();
            (void)guestSess->drainUpdates();
            if (host.phase() == LanRoomPhase::Result && guest.phase() == LanRoomPhase::Result) {
                return true;
            }
            const auto hNow = hostSess->snapshot();
            const auto gNow = guestSess->snapshot();
            return hNow.round > currentRound && gNow.round > currentRound;
        }, {&host, &guest});
    }

    const auto hFinal = hostSess->snapshot();
    const auto gFinal = guestSess->snapshot();
    checkStage(host.phase() == LanRoomPhase::Result && guest.phase() == LanRoomPhase::Result,
               "both in LanRoomPhase::Result after Defeat");
    checkStage(hFinal.battlePhase == BattlePhase::Defeat && gFinal.battlePhase == BattlePhase::Defeat,
               "both observe BattlePhase::Defeat");
    checkStage(!hFinal.battleId.empty() && hFinal.battleId == gFinal.battleId,
               "Defeat battleId matches on Host and Guest");
    checkStage(hFinal.hp.size() == 2 && hFinal.hp[0] == 0 && hFinal.hp[1] == 0
                   && gFinal.hp.size() == 2 && gFinal.hp[0] == 0 && gFinal.hp[1] == 0,
               "both players at 0 HP on both Host and Guest");

    host.confirmReturnToLobby();
    guest.confirmReturnToLobby();
    pollUntil(5000ms, "defeatSync both return to Lobby", [&] {
        const auto hv = host.view();
        const auto gv = guest.view();
        return hv.phase == LanRoomPhase::Lobby && gv.phase == LanRoomPhase::Lobby
            && !hv.seats[0].ready && !hv.seats[1].ready
            && !gv.seats[0].ready && !gv.seats[1].ready;
    }, {&host, &guest});
}

void lanEventContinuityAfterPrivateRejection() {
    LanRoomController host;
    LanRoomController guest;
    RoomCleanupGuard guard{{&host, &guest}, {}};
    setupLobbyAndReady(host, guest, CharacterId::SmallFatFish, CharacterId::BigFatFish, "event continuity");
    host.startBattle(2026ULL);
    pollUntil(5000ms, "event continuity start", [&] {
        return host.hasReadyBattleSession() && guest.hasReadyBattleSession();
    }, {&host, &guest});
    const auto p1 = host.activeSession();
    const auto p2 = guest.activeSession();
    (void)p1->drainUpdates();
    (void)p2->drainUpdates();
    auto next1 = p1->snapshot().eventEnd;
    auto next2 = p2->snapshot().eventEnd;
    checkStage(next1 == next2 && next1 > 0, "initial event cursors");

    // Eight of the ten starter cards are basic strikes or blocks.
    const auto basicPlay = [](const GameSnapshot& snap) {
        const auto it = std::ranges::find_if(snap.hand, [](const CardView& card) {
            return card.definitionId == "token_strike" || card.definitionId == "firewall";
        });
        checkStage(it != snap.hand.end() && !snap.enemies.empty(), "starter card and target");
        PlayCard play{it->uid, std::nullopt};
        if (requiresExplicitTarget(it->target)) play.targetId = snap.enemies.front().id;
        return play;
    };
    auto invalid = basicPlay(p2->snapshot());
    if (invalid.targetId) invalid.targetId.reset();
    else invalid.targetId = kHostSeatId;
    p2->submit(p2->nextContext(kGuestSeatId), invalid);
    pollUntil(5000ms, "private rejection", [&] { return p2->snapshot().eventEnd > next2; }, {&host, &guest});
    const auto rejected = p2->drainUpdates();
    checkStage(p1->drainUpdates().empty() && rejected.size() == 1 && !rejected.front().accepted,
               "only P2 receives rejection");
    const auto& failure = rejected.front().snapshot;
    checkStage(failure.eventBegin == next2 && failure.eventEnd == next2 + 1 && failure.events.size() == 1
        && failure.events.front().type == BattleEventType::CommandRejected
        && failure.events.front().sourceId == kGuestSeatId && failure.events.front().cardUid == invalid.cardUid
        && failure.events.front().error != CommandError::None, "engine rejection advances P2 cursor");
    next2 = failure.eventEnd;

    const auto consume = [](IGameSession& client, std::uint64_t& next, ActorId sender, bool expectRedaction) {
        const auto updates = client.drainUpdates();
        checkStage(updates.size() == 1 && updates.front().accepted && updates.front().context.playerId == sender,
                   "one accepted broadcast per play");
        const auto& snap = updates.front().snapshot;
        checkStage(snap.eventBegin <= next && snap.eventEnd > next && snap.eventEnd - snap.eventBegin == snap.events.size(),
                   "no event gap or truncated slice");
        const auto first = static_cast<std::size_t>(next - snap.eventBegin);
        if (expectRedaction) {
            const auto& hidden = snap.events.at(first);
            checkStage(hidden.type == BattleEventType::CommandRejected && hidden.sourceId == kInvalidActorId
                && hidden.targetId == kInvalidActorId && hidden.cardUid == kInvalidCardInstanceId
                && hidden.cardDefId.empty() && hidden.error == CommandError::None && hidden.detail.empty(),
                "P1 sees only a redacted placeholder");
        }
        checkStage(std::any_of(snap.events.begin() + static_cast<std::ptrdiff_t>(first), snap.events.end(),
            [sender](const BattleEvent& e) { return e.type == BattleEventType::CardPlayed && e.sourceId == sender; }),
            "new events include the accepted play");
        next = snap.eventEnd;
    };
    for (const auto seat : {kHostSeatId, kGuestSeatId}) {
        const auto& sender = seat == kHostSeatId ? p1 : p2;
        sender->submit(sender->nextContext(seat), basicPlay(sender->snapshot()));
        pollUntil(5000ms, "broadcast after rejection", [&] {
            return p1->snapshot().eventEnd > next1 && p2->snapshot().eventEnd > next2;
        }, {&host, &guest});
        consume(*p1, next1, seat, seat == kHostSeatId);
        consume(*p2, next2, seat, false);
        checkStage(next1 == next2, "both cursors converge after each play");
    }
}

struct HostScript {
    std::function<void(ITransport&)> nextPoll;
    int listens = 0;
    bool failRebind = false;
    bool polling = false;
    std::uint16_t port = 0;
};

// Feed wire messages and connection callbacks in a deterministic order within one poll.
class ScriptedHostTransport final : public ITransport {
public:
    explicit ScriptedHostTransport(HostScript& script) : script_(script) {}
    void poll() override {
        if (!script_.nextPoll) return;
        auto step = std::exchange(script_.nextPoll, {});
        script_.polling = true;
        step(*this);
        script_.polling = false;
    }
    void listen(std::uint16_t port) override {
        checkStage(!script_.polling, "listener must reopen outside transport callback");
        ++script_.listens;
        if (script_.failRebind && script_.listens > 1) throw std::runtime_error("port busy");
        script_.port = port;
    }
    void connect(std::string_view, std::uint16_t) override { throw std::runtime_error("host only"); }
    void close() override { script_.port = 0; }
    std::shared_ptr<IConnection> connection() const override { return {}; }
    std::uint16_t boundPort() const override { return script_.port; }
private:
    HostScript& script_;
};

void lanRefreshHostInterfacesKeepsSelectedIp() {
    HostScript script;
    std::vector<LocalNetworkInterface> interfaces{{"WLAN", "192.168.1.8"}, {"tun0", "100.80.1.2"}};
    LanRoomController host([&script] { return std::make_unique<ScriptedHostTransport>(script); },
                           [&interfaces] { return rankLocalNetworkInterfaces(interfaces); });
    checkStage(!host.refreshHostInterfaces() && host.view().hostInterfaces.empty(), "idle skips refresh");
    checkStage(host.hostRoom(32123), "host listens before interface refresh");
    host.selectHostAddress(1);
    interfaces.push_back({"Ethernet", "10.0.0.3"});
    checkStage(host.refreshHostInterfaces(), "new physical interface changes ranking");
    const auto view = host.view();
    checkStage(view.selectedHostAddressIndex == 2 && view.primaryHostAddress == "100.80.1.2:32123",
               "keep selected VPN by IP after its index changes");
    checkStage(view.hostLanAddresses == std::vector<std::string>{"192.168.1.8", "10.0.0.3", "100.80.1.2"},
               "address list follows refreshed ranking");
    checkStage(!host.refreshHostInterfaces() && script.listens == 1, "unchanged list does not rebind");
}

void lanRefreshHostInterfacesFallsBackWhenIpDisappears() {
    HostScript script;
    std::vector<LocalNetworkInterface> interfaces{{"WLAN", "192.168.1.8"}, {"tun0", "100.80.1.2"}};
    LanRoomController host([&script] { return std::make_unique<ScriptedHostTransport>(script); },
                           [&interfaces] { return rankLocalNetworkInterfaces(interfaces); });
    checkStage(host.hostRoom(32123), "host listens before VPN disconnects");
    script.nextPoll = [](ITransport& transport) {
        transport.onConnectionChanged(true);
        transport.onMessage(MessageCodec::encode({.kind = MessageKind::Hello, .hello = "P2"}));
    };
    host.poll();
    checkStage(host.phase() == LanRoomPhase::Lobby, "guest joined before refresh");
    host.selectHostAddress(1);
    interfaces[1] = {"Ethernet", "10.0.0.3"};
    checkStage(host.refreshHostInterfaces(), "selected IP disappeared but old index is still valid");
    const auto view = host.view();
    checkStage(view.selectedHostAddressIndex == 0 && view.primaryHostAddress == "192.168.1.8:32123",
               "missing VPN falls back to first ranked IP");
    interfaces.clear();
    checkStage(host.refreshHostInterfaces(), "last interface disappeared");
    const auto empty = host.view();
    checkStage(empty.hostInterfaces.empty() && empty.hostLanAddresses.empty() &&
                   empty.selectedHostAddressIndex == 0 && empty.primaryHostAddress == "127.0.0.1:32123",
               "empty list clears stale addresses and falls back to loopback");
    checkStage(script.listens == 1 && empty.phase == LanRoomPhase::Lobby && empty.seats[1].connected,
               "refresh preserves listener and guest seat");
}

void lanReturnConfirmationAndDisconnectSamePoll() {
    HostScript script;
    LanRoomController host([&] { return std::make_unique<ScriptedHostTransport>(script); });
    checkStage(host.hostRoom(), "scripted host listens");
    script.nextPoll = [](ITransport& transport) {
        transport.onConnectionChanged(true);
        transport.onMessage(MessageCodec::encode({.kind = MessageKind::Hello, .hello = "P2"}));
        transport.onMessage(MessageCodec::encode({.kind = MessageKind::RoomCommand,
            .roomCommand = LanRoomCommand{.kind = LanRoomCommandKind::SelectCharacter,
                                           .character = CharacterId::SmallFatFish}}));
        transport.onMessage(MessageCodec::encode({.kind = MessageKind::RoomCommand,
            .roomCommand = LanRoomCommand{.kind = LanRoomCommandKind::SetReady, .ready = true}}));
    };
    host.poll();
    host.selectCharacter(CharacterId::SmallFatFish);
    host.setReady(true);
    host.startBattle(2026ULL);
    checkStage(host.hasReadyBattleSession(), "scripted battle started");
    const auto hostSession = host.activeSession();
    for (std::uint64_t id = 1; id <= 60 && host.phase() == LanRoomPhase::InBattle; ++id) {
        const auto snap = hostSession->snapshot();
        if (snap.hp.at(0) > 0) hostSession->submit(hostSession->nextContext(kHostSeatId), EndTurn{});
        if (snap.hp.at(1) > 0) {
            const RequestContext ctx{id, id, snap.scopeId, kGuestSeatId, snap.battleId};
            script.nextPoll = [ctx](ITransport& transport) {
                transport.onMessage(MessageCodec::encode({.kind = MessageKind::Request, .requestId = ctx.id,
                    .sequence = ctx.sequence, .context = ctx, .request = EndTurn{}}));
            };
        }
        host.poll();
    }
    checkStage(host.phase() == LanRoomPhase::Result, "scripted battle finished");
    host.confirmReturnToLobby();
    checkStage(host.view().seats[0].returnConfirmed && !host.view().shouldReturnToLobby(), "await P2 confirmation");
    script.nextPoll = [&host](ITransport& transport) {
        transport.onMessage(MessageCodec::encode({.kind = MessageKind::RoomCommand,
            .roomCommand = LanRoomCommand{.kind = LanRoomCommandKind::ConfirmReturnLobby}}));
        checkStage(host.phase() == LanRoomPhase::Lobby, "both confirmed before disconnect");
        transport.onConnectionChanged(false);
    };
    host.poll();
    const auto view = host.view();
    checkStage(view.phase == LanRoomPhase::Hosting && view.shouldReturnToLobby() && !view.disconnected
        && view.activeBattleId.empty() && !host.hasReadyBattleSession() && !view.seats[1].occupied
        && !view.seats[0].ready && script.listens == 2, "exit result and wait for another guest");
}

void lanHostingRecoversAfterFirstAcceptFailure() {
    const auto baseline = activeLanRoomCount();
    for (const bool failRebind : {false, true}) {
        HostScript script;
        script.failRebind = failRebind;
        LanRoomController host([&] { return std::make_unique<ScriptedHostTransport>(script); });
        checkStage(host.hostRoom(32123) && activeLanRoomCount() == baseline + 1, "hosting counted once");
        script.nextPoll = [&script](ITransport& transport) {
            script.port = 0;
            transport.onConnectionChanged(false);
            checkStage(script.listens == 1, "reopen deferred until poll returns");
        };
        host.poll();
        checkStage(script.listens == 2, "first accept failure triggers exactly one rebind");
        const auto view = host.view();
        if (failRebind) {
            checkStage(view.phase == LanRoomPhase::Idle && !view.lastError.empty() && view.canCreateRoom
                && activeLanRoomCount() == baseline, "rebind failure is visible and releases room");
        } else {
            checkStage(view.phase == LanRoomPhase::Hosting && !view.disconnected && script.port == 32123
                && host.boundPort() == script.port && activeLanRoomCount() == baseline + 1,
                "listener restored on same port without double counting");
        }
    }
    checkStage(activeLanRoomCount() == baseline, "room count restored after destruction");
}

} // namespace

int runLanCoopTests(int& registered) {
    struct Test {
        const char* name;
        void (*run)();
    };
    const Test tests[]{
        {"lanProtocolV4RoomMessagesAndOldVersionRejection", lanProtocolV4RoomMessagesAndOldVersionRejection},
        {"lanRoomHandshakeCharacterReadyAndAuthority", lanRoomHandshakeCharacterReadyAndAuthority},
        {"lanVersionMismatchVisibleWithoutHang", lanVersionMismatchVisibleWithoutHang},
        {"lanFullBattlePrivacySimultaneousPlayAndSelection", lanFullBattlePrivacySimultaneousPlayAndSelection},
        {"lanBattleVictoryReturnToLobbyAndRematch", lanBattleVictoryReturnToLobbyAndRematch},
        {"lanDisconnectHeartbeatTimeoutAndRehost", lanDisconnectHeartbeatTimeoutAndRehost},
        {"lanHostInterfaceRankingAndManualSelection", lanHostInterfaceRankingAndManualSelection},
        {"lanRefreshHostInterfacesKeepsSelectedIp", lanRefreshHostInterfacesKeepsSelectedIp},
        {"lanRefreshHostInterfacesFallsBackWhenIpDisappears", lanRefreshHostInterfacesFallsBackWhenIpDisappears},
        {"lanSameSeedRematchRejectsStaleBattleRequest", lanSameSeedRematchRejectsStaleBattleRequest},
        {"lanCoopDefeatSyncWhenBothPlayersOnlyEndTurn", lanCoopDefeatSyncWhenBothPlayersOnlyEndTurn},
        {"lanEventContinuityAfterPrivateRejection", lanEventContinuityAfterPrivateRejection},
        {"lanReturnConfirmationAndDisconnectSamePoll", lanReturnConfirmationAndDisconnectSamePoll},
        {"lanHostingRecoversAfterFirstAcceptFailure", lanHostingRecoversAfterFirstAcceptFailure},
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
