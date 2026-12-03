#pragma once

#include "scenes/DebugBattleConfig.hpp"

#include "2d/CCScene.h"

namespace cocos2d {
class LayerColor;
class Node;
}

namespace spire {

class CharacterSelectScene final : public cocos2d::Scene {
public:
    static CharacterSelectScene* create(BattleMode mode);
    bool initWithMode(BattleMode mode);

private:
    void onEnter() override;
    void layout();
    void scheduleRefresh();
    void refresh();

    BattleMode mode_ = BattleMode::Solo;
    CharacterPreset p1Preset_ = CharacterPreset::Vanguard;
    CharacterPreset p2Preset_ = CharacterPreset::Alchemist;
    bool useExtendedDeck_ = false;

    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* content_ = nullptr;
};

} // namespace spire
