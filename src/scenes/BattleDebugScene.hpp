#pragma once

#include "game/BattleEngine.hpp"
#include "game/Card.hpp"
#include "game/Types.hpp"
#include "scenes/DebugBattleConfig.hpp"

#include "2d/CCScene.h"

#include <memory>
#include <optional>
#include <string>

namespace cocos2d {
class LayerColor;
class Node;
}

namespace spire {

class BattleDebugScene final : public cocos2d::Scene {
public:
    static BattleDebugScene* create(DebugBattleConfig config);
    bool initWithConfig(DebugBattleConfig config);

private:
    void onEnter() override;
    void layout();
    void startNewBattle();
    void scheduleRefresh();
    void refresh();
    void ensureValidActivePlayer();
    void onPlayCard(game::CardInstanceId cardUid, game::TargetType targetType);
    void onEndTurn();

    DebugBattleConfig config_;
    game::CardRegistry registry_;
    std::unique_ptr<game::BattleEngine> engine_;
    game::ActorId activePlayerId_ = game::kInvalidActorId;
    std::optional<game::ActorId> selectedTargetId_;
    bool strictTargetForwarding_ = false;
    std::string lastFeedback_ = "Battle started. Select an enemy and click a card.";
    bool lastFeedbackIsError_ = false;

    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* uiLayer_ = nullptr;
};

} // namespace spire
