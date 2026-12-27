#pragma once

#include "spire/session/SessionFactory.hpp"
#include "2d/CCScene.h"

namespace cocos2d {
 class LayerColor;
 class Menu;
 class Node;
}

namespace spire {

class ModeSelectScene final : public cocos2d::Scene {
public:
     static ModeSelectScene* create(session::SessionFactory, bool showDebug = false);
    bool init() override;

private:
    void onEnter() override;
    void layout();
     void showDebugMenu();

    session::SessionFactory sessions_;
    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
     cocos2d::Menu* modeMenu_ = nullptr;
     cocos2d::Node* debugPanel_ = nullptr;
};

} // namespace spire
