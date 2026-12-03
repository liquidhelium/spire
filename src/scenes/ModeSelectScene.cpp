#include "scenes/ModeSelectScene.hpp"

#include "scenes/CharacterSelectScene.hpp"
#include "scenes/DebugBattleConfig.hpp"
#include "scenes/MainMenuScene.hpp"

#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCLayer.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

#include <algorithm>
#include <string>

namespace spire {
namespace {

using namespace cocos2d;

constexpr float kLogicalWidth = 1152.0f;
constexpr float kLogicalHeight = 819.0f;

Label* addLabel(Node& parent, const std::string& text, float size, Vec2 pos,
                Color3B color = {235, 239, 248}) {
    auto* label = Label::createWithSystemFont(text, "Segoe UI", size);
    label->setPosition(pos);
    label->setTextColor(Color4B(color));
    label->setHorizontalAlignment(TextHAlignment::CENTER);
    parent.addChild(label);
    return label;
}

Node* makeButtonFace(Size size, Color4F fill, Color4F border,
                     const std::string& title, const std::string& subtitle) {
    auto* face = DrawNode::create();
    face->setContentSize(size);
    face->drawSolidRect({0.0f, 0.0f}, {size.width, size.height}, fill);
    face->drawRect({0.0f, 0.0f}, {size.width, size.height}, border);
    if (subtitle.empty()) {
        addLabel(*face, title, 24.0f, {size.width * 0.5f, size.height * 0.5f});
    } else {
        addLabel(*face, title, 28.0f, {size.width * 0.5f, size.height * 0.64f});
        addLabel(*face, subtitle, 16.0f, {size.width * 0.5f, size.height * 0.30f}, {182, 198, 224});
    }
    return face;
}

MenuItemSprite* makeRectButton(Size size, Color4F normalFill, Color4F selectedFill, Color4F border,
                               const std::string& title, const std::string& subtitle,
                               const ccMenuCallback& callback) {
    return MenuItemSprite::create(
        makeButtonFace(size, normalFill, border, title, subtitle),
        makeButtonFace(size, selectedFill, border, title, subtitle),
        nullptr,
        callback);
}

} // namespace

bool ModeSelectScene::init() {
    if (!Scene::init()) {
        return false;
    }

    background_ = LayerColor::create({18, 22, 34, 255});
    root_ = Node::create();
    if (!background_ || !root_) {
        return false;
    }
    root_->setContentSize({kLogicalWidth, kLogicalHeight});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);

    addLabel(*root_, "MODE SELECT (PLACEHOLDER)", 40.0f, {kLogicalWidth * 0.5f, 675.0f});
    addLabel(*root_, "Choose 1P Solo or 2P Local Co-op to enter Character Select and Battle Debug.",
             19.0f, {kLogicalWidth * 0.5f, 622.0f}, {172, 186, 210});

    auto* soloBtn = makeRectButton(
        {360.0f, 150.0f},
        {0.16f, 0.25f, 0.42f, 1.0f},
        {0.23f, 0.36f, 0.58f, 1.0f},
        {0.42f, 0.65f, 0.96f, 1.0f},
        "SOLO (1P)",
        "Single-player battle testbench",
        [](Ref*) {
            if (auto* next = CharacterSelectScene::create(BattleMode::Solo)) {
                Director::getInstance()->replaceScene(next);
            }
        });
    soloBtn->setPosition({356.0f, 415.0f});

    auto* coopBtn = makeRectButton(
        {360.0f, 150.0f},
        {0.20f, 0.30f, 0.28f, 1.0f},
        {0.28f, 0.43f, 0.39f, 1.0f},
        {0.45f, 0.88f, 0.72f, 1.0f},
        "CO-OP (2P)",
        "2-player synchronous turn testbench",
        [](Ref*) {
            if (auto* next = CharacterSelectScene::create(BattleMode::Coop)) {
                Director::getInstance()->replaceScene(next);
            }
        });
    coopBtn->setPosition({796.0f, 415.0f});

    auto* backBtn = makeRectButton(
        {240.0f, 56.0f},
        {0.22f, 0.23f, 0.30f, 1.0f},
        {0.32f, 0.34f, 0.44f, 1.0f},
        {0.55f, 0.58f, 0.70f, 1.0f},
        "Back to Main Menu",
        "",
        [](Ref*) {
            if (auto* next = MainMenuScene::create()) {
                Director::getInstance()->replaceScene(next);
            }
        });
    backBtn->setPosition({kLogicalWidth * 0.5f, 175.0f});

    auto* menu = Menu::create(soloBtn, coopBtn, backBtn, nullptr);
    menu->setPosition(Vec2::ZERO);
    root_->addChild(menu);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }),
        this);

    return true;
}

void ModeSelectScene::onEnter() {
    Scene::onEnter();
    layout();
}

void ModeSelectScene::layout() {
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(canvas.width / kLogicalWidth, canvas.height / kLogicalHeight);
    background_->setContentSize(canvas);
    root_->setScale(scale);
    root_->setPosition({canvas.width * 0.5f, canvas.height * 0.5f});
}

} // namespace spire
