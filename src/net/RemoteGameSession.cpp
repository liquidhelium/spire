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

void sendFrame(IConnection& connection, const WireMessage& message) {
    const auto bytes = MessageCodec::encode(message);
    std::vector<std::uint8_t> frame(4);
    const auto length = static_cast<std::uint32_t>(bytes.size());
    for (unsigned i = 0; i < 4; ++i) frame[i] = static_cast<std::uint8_t>(length >> (i * 8));
    frame.insert(frame.end(), bytes.begin(), bytes.end());
    connection.send(frame);
}
} // namespace

RemoteGameSession::RemoteGameSession(std::shared_ptr<IConnection> connection) : connection_(std::move(connection)) {
    if (connection_ && connection_->connected()) snapshot_.connection = ConnectionState::Connected;
}

GameSnapshot RemoteGameSession::snapshot() const { return snapshot_; }
RequestContext RemoteGameSession::nextContext(ActorId playerId) {
    const auto id = nextRequestId_++;
    return {id, id, snapshot_.scopeId, playerId};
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
    sendFrame(*connection_, WireMessage{.kind=MessageKind::Request, .requestId=context.id,
        .sequence=context.sequence, .context=context, .request=std::move(request)});
}

void RemoteGameSession::receive(std::span<const std::uint8_t> bytes) {
    auto message = MessageCodec::decode(bytes);
    if (!message || message->kind != MessageKind::Update || message->sequence <= lastSequence_) return;
    lastSequence_ = message->sequence;
    auto& update = *message->update;
    if (update.snapshot.scopeId == scopeId_ && update.snapshot.revision < snapshot_.revision) return;
    scopeId_ = update.snapshot.scopeId;
    snapshot_ = update.snapshot;
    pending_.push_back(std::move(update));
}
std::vector<Update> RemoteGameSession::drainUpdates() { return std::exchange(pending_, {}); }
void RemoteGameSession::disconnect() {
    if (connection_) connection_->close();
    snapshot_.connection = ConnectionState::Disconnected;
}

HostGameSession::HostGameSession() = default;
void HostGameSession::attach(ActorId playerId, std::shared_ptr<IConnection> connection) {
    connections_[playerId] = std::move(connection);
    reply(playerId, Update{.accepted=true, .snapshot=local_.snapshot()});
}
void HostGameSession::detach(ActorId playerId) { connections_.erase(playerId); }

GameSnapshot HostGameSession::tailorFor(ActorId recipient, GameSnapshot snapshot) {
    std::erase_if(snapshot.controlledPlayers, [recipient](ActorId id) { return id != recipient; });
    const auto other = [recipient](const CardView& card) { return card.ownerId != recipient; };
    std::erase_if(snapshot.hand, other);
    std::erase_if(snapshot.discard, other);
    if (snapshot.selection && snapshot.selection->playerId != recipient) snapshot.selection->candidates.clear();
    // Keep event indices stable without revealing the contents of another hand.
    for (auto& event : snapshot.events) {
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
    const auto it = connections_.find(recipient);
    if (it == connections_.end()) return;
    const auto connection = it->second;
    if (!connection || !connection->connected()) return;
    Update tailored{update.context, update.accepted, update.error, update.message, tailorFor(recipient, update.snapshot)};
    sendFrame(*connection, WireMessage{.kind=MessageKind::Update, .requestId=update.context.id,
        .sequence=++nextBroadcastSequence_, .context=update.context, .update=std::move(tailored)});
}

void HostGameSession::receive(ActorId playerId, std::span<const std::uint8_t> bytes) {
    const auto message = MessageCodec::decode(bytes);
    if (!message || message->kind != MessageKind::Request || !playerId || message->context.playerId != playerId) return;
    const auto& context = message->context;
    const bool opening = opensGame(*message->request);
    auto current = local_.snapshot();
    if (!opening && context.scopeId != current.scopeId) return;
    const Key key{hostGeneration_, playerId, context.id};
    if (const auto it = responses_.find(key); it != responses_.end()) {
        auto cached = it->second;
        // Rejections can advance the event cursor without incrementing revision.
        if (current.revision > cached.snapshot.revision || current.eventEnd > cached.snapshot.eventEnd)
            cached.snapshot = std::move(current);
        reply(playerId, cached);
        return;
    }
    local_.submit(context, *message->request);
    for (auto& update : local_.drainUpdates()) {
        if (opening && update.accepted) {
            ++hostGeneration_;
            responses_.clear(); order_.clear();
        }
        const Key receipt{hostGeneration_, playerId, context.id};
        constexpr std::size_t capacity = 256;
        if (order_.size() == capacity) {
            responses_.erase(order_.front()); order_.pop_front();
        }
        order_.push_back(receipt);
        responses_.emplace(receipt, update);
        publish(context, std::move(update));
    }
}

void HostGameSession::publish(RequestContext context, Update update) {
    update.context = std::move(context);
    std::vector<ActorId> recipients;
    for (const auto& entry : connections_) recipients.push_back(entry.first);
    for (const auto id : recipients) reply(id, update);
}
} // namespace spire::net
