#pragma once

#include "game/Adventure.hpp"

#include "2d/CCScene.h"

#include <memory>

namespace cocos2d {
class LayerColor;
class Node;
}

namespace spire {

class MapScene final : public cocos2d::Scene {
public:
    static MapScene* create(std::shared_ptr<game::AdventureRun> run);
    bool initWithRun(std::shared_ptr<game::AdventureRun> run);

private:
    void onEnter() override;
    void layout();
    void refresh();

    std::shared_ptr<game::AdventureRun> run_;
    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* content_ = nullptr;
};

} // namespace spire
