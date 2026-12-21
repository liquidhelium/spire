#include "scenes/DemoScene.hpp"
#include "scenes/PointerInput.hpp"

#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"

#include <cstdio>
#include <string>

namespace spire {
namespace {

using namespace cocos2d;

Label* addLabel(Node& parent, const std::string& text, float size, Vec2 position,
                Color3B color = {235, 239, 248}) {
    auto* label = Label::createWithSystemFont(text, "Segoe UI", size);
    label->setPosition(position);
    label->setTextColor(Color4B(color));
    parent.addChild(label);
    return label;
}

Node* buttonFace(Color4F fill) {
    auto* face = DrawNode::create();
    face->setContentSize({168, 84});
    face->drawSolidRect({0, 0}, {168, 84}, fill);
    addLabel(*face, "Strike", 27, {84, 54});
    addLabel(*face, "1 energy / 6 damage", 15, {84, 23});
    return face;
}

} // namespace

bool DemoScene::init() {
    using namespace cocos2d;
    if (!Scene::init()) {
        return false;
    }

    auto* backdrop = DrawNode::create();
    backdrop->drawSolidRect({0, 0}, {960, 540}, {0.07f, 0.09f, 0.15f, 1.0f});
    backdrop->drawSolidRect({180, 244}, {780, 386}, {0.13f, 0.17f, 0.25f, 1.0f});
    addChild(backdrop);

    addLabel(*this, "SPIRE / TRAINING ROOM", 38, {480, 449});
    addLabel(*this, "Training Dummy", 26, {480, 353}, {156, 212, 230});
    status_ = addLabel(*this, "", 24, {480, 300});
    hint_ = addLabel(*this, "", 18, {480, 207}, {174, 187, 209});

    strike_ = MenuItemSprite::create(buttonFace({0.23f, 0.35f, 0.58f, 1.0f}),
                                    buttonFace({0.32f, 0.48f, 0.73f, 1.0f}),
                                    buttonFace({0.25f, 0.27f, 0.32f, 1.0f}),
                                    [this](Ref*) {
                                        battle_.strike();
                                        refresh();
                                    });
    strike_->setPosition({480, 128});

    auto* reset = MenuItemLabel::create(Label::createWithSystemFont("Reset", "Segoe UI", 22),
                                        [this](Ref*) {
                                            battle_ = {};
                                            refresh();
                                        });
    reset->setPosition({480, 54});

    auto* menu = tapMenu({strike_, reset});
    menu->setPosition(Vec2::ZERO);
    addChild(menu);
    refresh();
    return true;
}

void DemoScene::refresh() {
    char status[64];
    std::snprintf(status, sizeof(status), "HP: %d / %d     Energy: %d / %d",
                  battle_.hp(), battle_.maxHp, battle_.energy(), battle_.maxEnergy);
    status_->setString(status);
    hint_->setString(battle_.hp() == 0 ? "Dummy defeated! Reset to play again." : "Click Strike to play the card.");
    strike_->setEnabled(battle_.canStrike());
}

} // namespace spire
