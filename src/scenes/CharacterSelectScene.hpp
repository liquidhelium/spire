#pragma once

#include "scenes/DebugBattleConfig.hpp"
#include "spire/session/SessionFactory.hpp"

#include "2d/CCScene.h"

#include <functional>

namespace cocos2d {
class LayerColor;
class Node;
}

namespace spire {

// Both the normal start button and deck builder launch through the same path.
cocos2d::Scene* createOpeningScene(const DebugBattleConfig& config, const session::SessionFactory& sessions);

class CharacterSelectScene final : public cocos2d::Scene {
public:
    static CharacterSelectScene* create(BattleMode mode, session::SessionFactory sessions);
    static CharacterSelectScene* create(DebugBattleConfig config, session::SessionFactory sessions);

private:
    bool initWithConfig(DebugBattleConfig config, session::SessionFactory sessions);
    void onEnter() override;
    void layout();
    void scheduleRefresh(std::function<cocos2d::Scene*()> nextScene = {});
    void refresh();

    DebugBattleConfig config_;
    session::SessionFactory sessions_;
    bool refreshPending_ = false;

    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* content_ = nullptr;
};

} // namespace spire
