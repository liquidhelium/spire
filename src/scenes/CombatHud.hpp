#pragma once

#include "spire/session/GameSession.hpp"
#include "2d/CCNode.h"
#include <functional>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace cocos2d { class Sprite; }
namespace spire {

class CombatHud final : public cocos2d::Node {
public:
    using PlayerSelected = std::function<void(game::ActorId)>;

    static CombatHud* create();
    bool init() override;
    void render(const session::GameSnapshot&, game::ActorId activePlayer, PlayerSelected);
    void setTarget(std::optional<game::ActorId>);
    [[nodiscard]] std::optional<cocos2d::Vec2> actorPosition(game::ActorId) const;
    [[nodiscard]] std::optional<cocos2d::Vec2> enemyPosition(game::ActorId) const;
    [[nodiscard]] std::optional<game::ActorId> nearestLivingEnemy(float x) const;
    [[nodiscard]] std::optional<game::ActorId> nearestLivingPlayer(float x) const;
    void animateCardEffect(const session::CardView&, const std::unordered_map<game::ActorId, int>& previousHp,
                           game::ActorId activePlayer, const session::GameSnapshot&);

private:
    std::unordered_map<game::ActorId, cocos2d::Sprite*> actors_;
    std::unordered_map<game::ActorId, cocos2d::Vec2> enemyPositions_;
    std::unordered_set<game::ActorId> livingEnemies_;
    std::vector<std::pair<game::ActorId, float>> livingPlayers_;
    cocos2d::Node* targetGlow_ = nullptr;
    game::ActorId glowTargetId_ = game::kInvalidActorId;
};
} // namespace spire
