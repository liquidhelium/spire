#pragma once

#include "game/Adventure.hpp"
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
    static BattleDebugScene* createForAdventure(std::shared_ptr<game::AdventureRun> run);
    bool initWithConfig(DebugBattleConfig config);
    bool initForAdventure(std::shared_ptr<game::AdventureRun> run);

private:
    bool initSceneChrome();
    [[nodiscard]] game::BattleEngine* currentEngine();
    [[nodiscard]] const game::BattleEngine* currentEngine() const;
    void onEnter() override;
    void layout();
    void startNewBattle();
    void scheduleRefresh();
    void refresh();
    void showSelectionPanel(game::BattleEngine& engine, const game::PendingCardSelection& selection);
    std::size_t selectionPage_ = 0;
    void ensureValidActivePlayer();
    void normalizeTargets(const game::BattleEngine& engine);
    [[nodiscard]] std::optional<game::ActorId> targetFor(game::TargetType type) const;
    void onPlayCard(game::CardInstanceId cardUid,
                    game::TargetType targetType,
                    int expectedRound,
                    game::ActorId expectedPlayerId);
    void onEndTurn(int expectedRound, game::ActorId expectedPlayerId);
    void onContinueAdventure();

    DebugBattleConfig config_;
    std::shared_ptr<game::AdventureRun> adventureRun_;
    game::CardRegistry registry_;
    std::unique_ptr<game::BattleEngine> standaloneEngine_;
    game::ActorId activePlayerId_ = game::kInvalidActorId;
    game::ActorId selectedEnemyId_ = game::kInvalidActorId;
    game::ActorId selectedAllyId_ = game::kInvalidActorId;
    // Strict validation forwards the last explicit selection, even for a wrong-team card.
    std::optional<game::Team> focusedTeam_ = game::Team::Enemy;
    bool strictTargetForwarding_ = false;
    bool refreshPending_ = false;
    std::string lastFeedback_ = "战斗开始：点击敌人选择目标，再点击下方手牌出牌。";
    bool lastFeedbackIsError_ = false;

    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* uiLayer_ = nullptr;
};

} // namespace spire
