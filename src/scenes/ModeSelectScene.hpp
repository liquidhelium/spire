#pragma once

#include "spire/session/SessionFactory.hpp"
#include "2d/CCScene.h"

namespace cocos2d {
class LayerColor;
class Node;
}

namespace spire {

class ModeSelectScene final : public cocos2d::Scene {
public:
    static ModeSelectScene* create(session::SessionFactory);
    bool init() override;

private:
    void onEnter() override;
    void layout();

    session::SessionFactory sessions_;
    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
};

} // namespace spire
