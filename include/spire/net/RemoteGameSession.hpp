#pragma once

#include "spire/net/Protocol.hpp"
#include "spire/net/Transport.hpp"
#include "spire/session/GameSession.hpp"
#include "spire/session/LocalGameSession.hpp"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace spire::net {

class RemoteGameSession final : public session::IGameSession {
public:
    explicit RemoteGameSession(std::shared_ptr<IConnection> connection);
    [[nodiscard]] session::GameSnapshot snapshot() const override;
    session::RequestContext nextContext(session::ActorId playerId) override;
    void submit(session::RequestContext, session::Request) override;
    [[nodiscard]] std::vector<session::Update> drainUpdates() override;
    void disconnect() override;
    void receive(std::span<const std::uint8_t> bytes);
    void markDisconnected(std::string reason);

private:
    std::shared_ptr<IConnection> connection_;
    session::GameSnapshot snapshot_;
    std::vector<session::Update> pending_;
    std::uint64_t nextRequestId_ = 1;
    std::uint64_t lastSequence_ = 0;
    std::string scopeId_;
};

class HostGameSession {
public:
    HostGameSession();
    void setBattleOnlyPolicy(bool enabled) { battleOnlyPolicy_ = enabled; }
    [[nodiscard]] bool battleOnlyPolicy() const noexcept { return battleOnlyPolicy_; }

    void attach(session::ActorId playerId, std::shared_ptr<IConnection> connection);
    void detach(session::ActorId playerId);
    void attachLocalSink(session::ActorId playerId, std::function<void(session::Update)> sink);
    void detachLocalSink(session::ActorId playerId);
    void receive(session::ActorId playerId, std::span<const std::uint8_t> bytes);
    void submitLocal(session::ActorId playerId, session::RequestContext context, session::Request request);
    void publish(session::RequestContext context, session::Update update);

    session::GameSnapshot startAuthoritativeBattle(const session::StartCoopBattle& start);
    void clearBattle();
    [[nodiscard]] session::GameSnapshot snapshot() const { return local_.snapshot(); }
    [[nodiscard]] session::GameSnapshot tailoredSnapshot(session::ActorId recipient) const;

    [[nodiscard]] static std::shared_ptr<session::IGameSession> createLocalSession(
        std::shared_ptr<HostGameSession> host, session::ActorId playerId);

private:
    using Key = std::tuple<std::uint64_t, session::ActorId, std::uint64_t>;
    static session::GameSnapshot tailorFor(session::ActorId recipient, session::GameSnapshot snapshot);
    void processAuthoritative(session::ActorId playerId, const session::RequestContext& context,
                              const session::Request& request);
    void reply(session::ActorId recipient, const session::Update& update);

    session::LocalGameSession local_;
    struct EventCursor {
        std::string battleId;
        std::uint64_t end = 0;
    };
    std::unordered_map<session::ActorId, EventCursor> lastSentEventEnd_;
    std::unordered_map<session::ActorId, std::shared_ptr<IConnection>> connections_;
    std::unordered_map<session::ActorId, std::function<void(session::Update)>> localSinks_;
    std::uint64_t nextBroadcastSequence_ = 0;
    std::uint64_t hostGeneration_ = 0;
    bool battleOnlyPolicy_ = false;
    std::map<Key, session::Update> responses_;
    std::deque<Key> order_;
};

} // namespace spire::net
