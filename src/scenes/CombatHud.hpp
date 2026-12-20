#pragma once

#include "scenes/PointerInput.hpp"
#include "spire/session/GameSession.hpp"
#include "2d/CCNode.h"
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace cocos2d {
class DrawNode;
class Label;
class Sprite;
}
namespace spire::battleui {
class TimelineSprite;
class VfxOverlay;
}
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

    float playMotion(const session::GameSnapshot&, const session::GameSnapshot&);
    static bool canAct(const session::GameSnapshot&, game::ActorId);

private:
    struct StatusBadgeHit {
        cocos2d::Rect bounds;
        std::string title;
        std::string description;
        bool positive = true;
    };

    void updateStatusTooltip(cocos2d::Vec2 localPos);
    void clearStatusTooltip();

    std::unordered_map<game::ActorId, cocos2d::Sprite*> actors_;
    std::unordered_map<game::ActorId, battleui::TimelineSprite*> animatedActors_;
    std::unordered_map<game::ActorId, std::string> enemyArchetypes_;
    std::unordered_map<game::ActorId, int> enemyPhases_;
    std::unordered_map<game::ActorId, cocos2d::Vec2> actorCenters_;
    std::unordered_map<game::ActorId, cocos2d::Vec2> enemyPositions_;
    std::unordered_set<game::ActorId> livingEnemies_;
    std::vector<std::pair<game::ActorId, float>> livingPlayers_;
    std::vector<StatusBadgeHit> statusHits_;

    battleui::VfxOverlay* vfx_ = nullptr;
    PointerInput input_;
    const StatusBadgeHit* tooltipHit_ = nullptr;
    cocos2d::Node* tooltipNode_ = nullptr;
    cocos2d::Node* targetGlow_ = nullptr;
    game::ActorId glowTargetId_ = game::kInvalidActorId;
};
} // namespace spire
