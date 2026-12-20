#include "spire/net/RemoteGameSession.hpp"

#include <algorithm>
#include <utility>

namespace spire::net {
using namespace spire::session;
namespace {
bool opensGame(const Request& request) {
    return std::holds_alternative<StartAdventure>(request) || std::holds_alternative<StartBattle>(request)
        || std::holds_alternative<StartCoopBattle>(request) || std::holds_alternative<RestartAdventure>(request);
}

bool isAllowedBattleAction(const Request& request) {
    return std::holds_alternative<PlayCard>(request)
        || std::holds_alternative<EndTurn>(request)
        || std::holds_alternative<SelectCard>(request);
}

void sendFrame(IConnection& connection, const WireMessage& message) {
    const auto frame = MessageCodec::encodeFrame(message);
    connection.send(frame);
}

class HostLocalSession final : public session::IGameSession {
public:
    HostLocalSession(std::shared_ptr<HostGameSession> host, ActorId playerId)
        : host_(std::move(host)), playerId_(playerId) {
        if (auto locked = host_.lock()) {
            snapshot_ = locked->tailoredSnapshot(playerId_);
            snapshot_.connection = ConnectionState::Connected;
        }
    }

    ~HostLocalSession() override {
        if (auto locked = host_.lock()) locked->detachLocalSink(playerId_);
    }

    void bind(const std::shared_ptr<HostLocalSession>& self) {
        if (auto locked = host_.lock()) {
            std::weak_ptr<HostLocalSession> weakSelf = self;
            locked->attachLocalSink(playerId_, [weakSelf](Update update) {
                if (auto s = weakSelf.lock()) s->onHostUpdate(std::move(update));
            });
        }
    }

    GameSnapshot snapshot() const override { return snapshot_; }

    RequestContext nextContext(ActorId playerId) override {
        const auto id = nextRequestId_++;
        const auto seat = playerId != game::kInvalidActorId ? playerId : playerId_;
        return {id, id, snapshot_.scopeId, seat, snapshot_.battleId};
    }

    void submit(RequestContext context, Request request) override {
        auto locked = host_.lock();
        if (!locked || disconnected_) {
            snapshot_.connection = ConnectionState::Disconnected;
            pending_.push_back({context, false, SessionError::InvalidRequest, "联机会话已断开", snapshot_});
            return;
        }
        locked->submitLocal(playerId_, std::move(context), std::move(request));
    }

    std::vector<Update> drainUpdates() override { return std::exchange(pending_, {}); }

    void disconnect() override {
        disconnected_ = true;
        if (auto locked = host_.lock()) locked->detachLocalSink(playerId_);
        snapshot_.connection = ConnectionState::Disconnected;
    }

private:
    void onHostUpdate(Update update) {
        if (disconnected_) return;
        snapshot_ = update.snapshot;
        pending_.push_back(std::move(update));
    }

    std::weak_ptr<HostGameSession> host_;
    ActorId playerId_ = game::kInvalidActorId;
    GameSnapshot snapshot_;
    std::vector<Update> pending_;
    std::uint64_t nextRequestId_ = 1;
    bool disconnected_ = false;
};

} // namespace

RemoteGameSession::RemoteGameSession(std::shared_ptr<IConnection> connection) : connection_(std::move(connection)) {
    if (connection_ && connection_->connected()) snapshot_.connection = ConnectionState::Connected;
}

GameSnapshot RemoteGameSession::snapshot() const { return snapshot_; }
RequestContext RemoteGameSession::nextContext(ActorId playerId) {
    const auto id = nextRequestId_++;
    return {id, id, snapshot_.scopeId, playerId, snapshot_.battleId};
}

void RemoteGameSession::submit(RequestContext context, Request request) {
    if (!connection_ || !connection_->connected()) {
        snapshot_.connection = ConnectionState::Disconnected;
        pending_.push_back({context, false, SessionError::InvalidRequest, "连接已断开", snapshot_});
        return;
    }
    if (!opensGame(request) && !scopeId_.empty() && context.scopeId != scopeId_) {
        pending_.push_back({context, false, SessionError::InvalidRequest, "请求不属于当前游戏", snapshot_});
        return;
    }
    if (!opensGame(request) && !snapshot_.battleId.empty() && !context.battleId.empty()
        && context.battleId != snapshot_.battleId) {
        pending_.push_back({context, false, SessionError::InvalidRequest, "请求不属于当前战斗", snapshot_});
        return;
    }
    sendFrame(*connection_, WireMessage{.kind = MessageKind::Request, .requestId = context.id,
        .sequence = context.sequence, .context = context, .request = std::move(request)});
}

void RemoteGameSession::receive(std::span<const std::uint8_t> bytes) {
    auto message = MessageCodec::decode(bytes);
    if (!message || message->kind != MessageKind::Update || message->sequence <= lastSequence_) return;
    lastSequence_ = message->sequence;
    auto& update = *message->update;
    if (update.snapshot.scopeId == scopeId_ && update.snapshot.battleId == snapshot_.battleId
        && update.snapshot.revision < snapshot_.revision) return;
    scopeId_ = update.snapshot.scopeId;
    snapshot_ = update.snapshot;
    pending_.push_back(std::move(update));
}
std::vector<Update> RemoteGameSession::drainUpdates() { return std::exchange(pending_, {}); }
void RemoteGameSession::disconnect() {
    if (connection_) connection_->close();
    snapshot_.connection = ConnectionState::Disconnected;
}
void RemoteGameSession::markDisconnected(std::string reason) {
    snapshot_.connection = ConnectionState::Disconnected;
    if (!reason.empty()) {
        pending_.push_back({RequestContext{}, false, SessionError::InvalidRequest, std::move(reason), snapshot_});
    }
}

HostGameSession::HostGameSession() = default;
void HostGameSession::attach(ActorId playerId, std::shared_ptr<IConnection> connection) {
    lastSentEventEnd_.erase(playerId);
    connections_[playerId] = std::move(connection);
    reply(playerId, Update{.accepted = true, .snapshot = local_.snapshot()});
}
void HostGameSession::detach(ActorId playerId) {
    connections_.erase(playerId);
    if (!localSinks_.contains(playerId)) lastSentEventEnd_.erase(playerId);
}

void HostGameSession::attachLocalSink(ActorId playerId, std::function<void(Update)> sink) {
    lastSentEventEnd_.erase(playerId);
    localSinks_[playerId] = std::move(sink);
    reply(playerId, Update{.accepted = true, .snapshot = local_.snapshot()});
}
void HostGameSession::detachLocalSink(ActorId playerId) {
    localSinks_.erase(playerId);
    if (!connections_.contains(playerId)) lastSentEventEnd_.erase(playerId);
}

GameSnapshot HostGameSession::tailoredSnapshot(ActorId recipient) const {
    return tailorFor(recipient, local_.snapshot());
}

std::shared_ptr<IGameSession> HostGameSession::createLocalSession(
    std::shared_ptr<HostGameSession> host, ActorId playerId) {
    if (!host) return {};
    auto adapter = std::make_shared<HostLocalSession>(std::move(host), playerId);
    adapter->bind(adapter);
    return adapter;
}

GameSnapshot HostGameSession::tailorFor(ActorId recipient, GameSnapshot snapshot) {
    std::erase_if(snapshot.controlledPlayers, [recipient](ActorId id) { return id != recipient; });
    const auto other = [recipient](const CardView& card) { return card.ownerId != recipient; };
    std::erase_if(snapshot.hand, other);
    std::erase_if(snapshot.discard, other);
    std::erase_if(snapshot.drawPile, other);
    if (snapshot.selection && snapshot.selection->playerId != recipient) snapshot.selection->candidates.clear();
    // Keep event indices stable without revealing the contents of another hand.
    for (auto& event : snapshot.events) {
        if (event.type == game::BattleEventType::CommandRejected && event.sourceId != recipient) {
            // An anonymous rejection occupies one index but has no visible log entry.
            event = game::BattleEvent{.type = game::BattleEventType::CommandRejected};
            continue;
        }
        const bool privateCard = event.type == game::BattleEventType::CardDrawn
            || event.type == game::BattleEventType::CardMoved || event.type == game::BattleEventType::CardUpgraded;
        if (privateCard && event.targetId != recipient) {
            event.cardUid = game::kInvalidCardInstanceId;
            event.cardDefId = "卡牌";
        }
    }
    return snapshot;
}

void HostGameSession::reply(ActorId recipient, const Update& update) {
    const auto localIt = localSinks_.find(recipient);
    const auto it = connections_.find(recipient);
    const auto connection = it != connections_.end() ? it->second : nullptr;
    const bool hasSink = localIt != localSinks_.end() && localIt->second;
    if (!hasSink && (!connection || !connection->connected())) return;

    auto snapshot = update.snapshot;
    auto& cursor = lastSentEventEnd_[recipient];
    if (cursor.battleId != snapshot.battleId) cursor = {snapshot.battleId, 0};
    if (!snapshot.battleId.empty() && cursor.end < snapshot.eventBegin) {
        // A private rejection advanced the shared event log without a broadcast.
        const auto full = local_.snapshot();
        if (full.battleId == snapshot.battleId && cursor.end <= snapshot.eventEnd
            && snapshot.eventEnd <= full.events.size()) {
            snapshot.events.assign(full.events.begin() + static_cast<std::ptrdiff_t>(cursor.end),
                                   full.events.begin() + static_cast<std::ptrdiff_t>(snapshot.eventEnd));
            snapshot.eventBegin = cursor.end;
        }
    }
    cursor.end = std::max(cursor.end, snapshot.eventEnd);
    Update tailored{update.context, update.accepted, update.error, update.message, tailorFor(recipient, std::move(snapshot))};
    if (hasSink) {
        auto sink = localIt->second;
        sink(tailored);
    }
    if (!connection || !connection->connected()) return;
    sendFrame(*connection, WireMessage{.kind = MessageKind::Update, .requestId = update.context.id,
        .sequence = ++nextBroadcastSequence_, .context = update.context, .update = std::move(tailored)});
}

void HostGameSession::receive(ActorId playerId, std::span<const std::uint8_t> bytes) {
    const auto message = MessageCodec::decode(bytes);
    if (!message || message->kind != MessageKind::Request || !playerId) return;
    if (message->context.playerId != playerId) {
        if (battleOnlyPolicy_) {
            reply(playerId, Update{message->context, false, SessionError::InvalidPlayer,
                "越权操作：不能代替其他席位提交指令", local_.snapshot()});
        }
        return;
    }
    processAuthoritative(playerId, message->context, *message->request);
}

void HostGameSession::submitLocal(ActorId playerId, RequestContext context, Request request) {
    if (!playerId) return;
    if (context.playerId != playerId) {
        reply(playerId, Update{context, false, SessionError::InvalidPlayer,
            "越权操作：不能代替其他席位提交指令", local_.snapshot()});
        return;
    }
    processAuthoritative(playerId, context, request);
}

void HostGameSession::processAuthoritative(ActorId playerId, const RequestContext& context, const Request& request) {
    const bool opening = opensGame(request);
    auto current = local_.snapshot();
    if (battleOnlyPolicy_) {
        if (!isAllowedBattleAction(request)) {
            reply(playerId, Update{context, false, SessionError::InvalidRequest,
                "联机对战中仅允许提交出牌、选牌或结束回合", std::move(current)});
            return;
        }
        if (current.phase != game::RunPhase::InBattle || current.battleId.empty()) {
            reply(playerId, Update{context, false, SessionError::BattleNotActive,
                "当前没有进行中的联机战斗", std::move(current)});
            return;
        }
        if (std::ranges::find(current.controlledPlayers, playerId) == current.controlledPlayers.end()) {
            reply(playerId, Update{context, false, SessionError::InvalidPlayer,
                "当前席位未参与本场战斗", std::move(current)});
            return;
        }
        if (context.scopeId != current.scopeId) {
            reply(playerId, Update{context, false, SessionError::InvalidRequest,
                "请求已过期或不属于当前对局", std::move(current)});
            return;
        }
        if (context.battleId.empty() || context.battleId != current.battleId) {
            reply(playerId, Update{context, false, SessionError::InvalidRequest,
                "请求已过期或不属于当前战斗（战斗编号不匹配）", std::move(current)});
            return;
        }
    } else if (!opening && context.scopeId != current.scopeId) {
        return;
    }

    const Key key{hostGeneration_, playerId, context.id};
    if (const auto it = responses_.find(key); it != responses_.end()) {
        auto cached = it->second;
        // Rejections can advance the event cursor without incrementing revision.
        if (current.revision > cached.snapshot.revision || current.eventEnd > cached.snapshot.eventEnd)
            cached.snapshot = std::move(current);
        reply(playerId, cached);
        return;
    }
    local_.submit(context, request);
    for (auto& update : local_.drainUpdates()) {
        if (opening && update.accepted) {
            ++hostGeneration_;
            lastSentEventEnd_.clear();
            responses_.clear(); order_.clear();
        }
        const Key receipt{hostGeneration_, playerId, context.id};
        constexpr std::size_t capacity = 256;
        if (order_.size() == capacity) {
            responses_.erase(order_.front()); order_.pop_front();
        }
        order_.push_back(receipt);
        responses_.emplace(receipt, update);
        if (update.accepted) {
            publish(context, std::move(update));
        } else {
            update.context = context;
            reply(playerId, update);
        }
    }
}

GameSnapshot HostGameSession::startAuthoritativeBattle(const StartCoopBattle& start) {
    ++hostGeneration_;
    lastSentEventEnd_.clear();
    responses_.clear();
    order_.clear();
    const auto ctx = local_.nextContext(1);
    local_.submit(ctx, start);
    for (auto& update : local_.drainUpdates()) {
        publish(ctx, std::move(update));
    }
    return local_.snapshot();
}

void HostGameSession::clearBattle() {
    ++hostGeneration_;
    lastSentEventEnd_.clear();
    responses_.clear();
    order_.clear();
    local_.disconnect();
}

void HostGameSession::publish(RequestContext context, Update update) {
    update.context = std::move(context);
    std::vector<ActorId> recipients;
    for (const auto& entry : localSinks_) recipients.push_back(entry.first);
    for (const auto& entry : connections_) {
        if (std::ranges::find(recipients, entry.first) == recipients.end()) recipients.push_back(entry.first);
    }
    for (const auto id : recipients) reply(id, update);
}
} // namespace spire::net
