#pragma once

#include "spire/session/SessionFactory.hpp"
#include "2d/CCScene.h"

#include <array>

namespace cocos2d {
class LayerGradient;
class Sprite;
}

namespace spire {

class MainMenuDecorations;

class MainMenuScene final : public cocos2d::Scene {
public:
    static MainMenuScene* create(session::SessionFactory);
    bool init() override;

    static constexpr const char* cursorLeftWindow = "spire.cursorLeftWindow";

private:
    void onEnter() override;
    void update(float dt) override;
    void layout();
    void placeEntranceItems();
    void clearPointerState();
    void updateMenuColors();
    [[nodiscard]] int itemAt(cocos2d::Vec2 position) const;

    session::SessionFactory sessions_;
    cocos2d::LayerGradient* background_ = nullptr;
    MainMenuDecorations* decor_ = nullptr;
    cocos2d::Sprite* title_ = nullptr;
    cocos2d::Node* menu_ = nullptr;
    std::array<cocos2d::Sprite*, 4> items_{};
    float entranceTime_ = 0.0f;
    int hovered_ = -1;
    int pressed_ = -1;
    int clicked_ = -1;
};

} // namespace spire
