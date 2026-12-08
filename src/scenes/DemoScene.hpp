#pragma once

#include "spire/game/battle/DemoBattle.hpp"

#include "2d/CCScene.h"

namespace cocos2d {
class Label;
class MenuItem;
}

namespace spire {

class DemoScene final : public cocos2d::Scene {
public:
    CREATE_FUNC(DemoScene);
    bool init() override;

private:
    void refresh();

    game::DemoBattle battle_;
    cocos2d::Label* status_ = nullptr;
    cocos2d::Label* hint_ = nullptr;
    cocos2d::MenuItem* strike_ = nullptr;
};

} // namespace spire
