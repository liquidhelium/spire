#include "scenes/ModeSelectScene.hpp"

#include "scenes/CharacterSelectScene.hpp"
#include "scenes/DebugBattleConfig.hpp"
#include "scenes/MainMenuScene.hpp"

#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCLayer.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCSprite.h"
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
    auto* label = Label::createWithSystemFont(text, "Microsoft YaHei", size);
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

ModeSelectScene* ModeSelectScene::create(session::SessionFactory sessions) {
    auto* scene = new (std::nothrow) ModeSelectScene();
    if (scene) scene->sessions_ = std::move(sessions);
    if (scene && scene->sessions_ && scene->init()) { scene->autorelease(); return scene; }
    delete scene;
    return nullptr;
}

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
    if (auto* art = Sprite::create("backgrounds/bg_ui_command.png")) {
        const auto size = art->getContentSize();
        art->setScale(std::max(kLogicalWidth / size.width, kLogicalHeight / size.height));
        art->setPosition({kLogicalWidth / 2, kLogicalHeight / 2});
        root_->addChild(art, -2);
    }
    root_->addChild(LayerColor::create({5, 8, 16, 110}, kLogicalWidth, kLogicalHeight), -1);

    addLabel(*root_, "模式选择", 40.0f, {kLogicalWidth * 0.5f, 675.0f});
    addLabel(*root_, "选择单人冒险 (1P) 或双人合作调试 (2P) 进入角色选择界面。",
             19.0f, {kLogicalWidth * 0.5f, 622.0f}, {172, 186, 210});

    auto* soloBtn = makeRectButton(
        {360.0f, 150.0f},
        {0.16f, 0.25f, 0.42f, 1.0f},
        {0.23f, 0.36f, 0.58f, 1.0f},
        {0.42f, 0.65f, 0.96f, 1.0f},
        "单人冒险 (1P)",
        "体验第一章分支路线与战后选牌",
        [this](Ref*) {
            if (auto* next = CharacterSelectScene::create(BattleMode::Solo, sessions_)) {
                Director::getInstance()->replaceScene(next);
            }
        });
    soloBtn->setPosition({356.0f, 415.0f});

    auto* coopBtn = makeRectButton(
        {360.0f, 150.0f},
        {0.20f, 0.30f, 0.28f, 1.0f},
        {0.28f, 0.43f, 0.39f, 1.0f},
        {0.45f, 0.88f, 0.72f, 1.0f},
        "双人调试 (2P)",
        "本地双人同步回合战斗测试台",
        [this](Ref*) {
            if (auto* next = CharacterSelectScene::create(BattleMode::Coop, sessions_)) {
                Director::getInstance()->replaceScene(next);
            }
        });
    coopBtn->setPosition({796.0f, 415.0f});

    auto* backBtn = makeRectButton(
        {240.0f, 56.0f},
        {0.22f, 0.23f, 0.30f, 1.0f},
        {0.32f, 0.34f, 0.44f, 1.0f},
        {0.55f, 0.58f, 0.70f, 1.0f},
        "返回主菜单",
        "",
        [this](Ref*) {
            if (auto* next = MainMenuScene::create(sessions_)) {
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
