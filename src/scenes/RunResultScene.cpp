#include "scenes/RunResultScene.hpp"

#include "scenes/MainMenuScene.hpp"
#include "scenes/MapScene.hpp"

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
#include <sstream>
#include <string>
#include <utility>

namespace spire {
namespace {

using namespace cocos2d;
using namespace spire::game;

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

Node* makeButtonFace(Size size, Color4F fill, Color4F border, const std::string& text, float fontSize) {
    auto* face = DrawNode::create();
    face->setContentSize(size);
    face->drawSolidRect({0.0f, 0.0f}, {size.width, size.height}, fill);
    face->drawRect({0.0f, 0.0f}, {size.width, size.height}, border);
    addLabel(*face, text, fontSize, {size.width * 0.5f, size.height * 0.5f});
    return face;
}

MenuItemSprite* makeRectButton(Size size, Color4F fill, Color4F pressedFill, Color4F border,
                               const std::string& text, float fontSize,
                               const ccMenuCallback& cb) {
    return MenuItemSprite::create(
        makeButtonFace(size, fill, border, text, fontSize),
        makeButtonFace(size, pressedFill, border, text, fontSize),
        nullptr,
        cb);
}

} // namespace

RunResultScene* RunResultScene::create(std::shared_ptr<AdventureRun> run) {
    auto* scene = new (std::nothrow) RunResultScene();
    if (scene && scene->initWithRun(std::move(run))) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool RunResultScene::initWithRun(std::shared_ptr<AdventureRun> run) {
    if (!Scene::init() || !run) {
        return false;
    }
    run_ = std::move(run);

    const bool victory = run_->phase() == RunPhase::Victory;
    background_ = LayerColor::create(victory ? Color4B{14, 26, 22, 255} : Color4B{28, 15, 18, 255});
    root_ = Node::create();
    if (!background_ || !root_) {
        return false;
    }
    root_->setContentSize({kLogicalWidth, kLogicalHeight});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);

    addLabel(*root_,
             victory ? "第一章通关！（胜利）" : "冒险失败",
             44.0f,
             {kLogicalWidth * 0.5f, 650.0f},
             victory ? Color3B{148, 255, 178} : Color3B{255, 156, 162});

    std::ostringstream stats;
    stats << "角色: " << run_->heroName()
          << "   |   最终生命: " << run_->hp() << "/" << run_->maxHp()
          << "   |   已通关节点: " << run_->completedNodeCount() << "/3"
          << "   |   种子: " << run_->config().seed;
    addLabel(*root_, stats.str(), 20.0f, {kLogicalWidth * 0.5f, 578.0f}, {220, 232, 246});

    auto* deckBox = DrawNode::create();
    deckBox->drawSolidRect({116.0f, 310.0f}, {1036.0f, 520.0f}, {0.09f, 0.11f, 0.17f, 1.0f});
    deckBox->drawRect({116.0f, 310.0f}, {1036.0f, 520.0f}, {0.36f, 0.44f, 0.58f, 1.0f});
    root_->addChild(deckBox);

    std::ostringstream deckTitle;
    deckTitle << "最终牌组（共 " << run_->masterDeck().size() << " 张）";
    addLabel(*root_, deckTitle.str(), 20.0f, {kLogicalWidth * 0.5f, 488.0f}, {154, 214, 242});

    auto* deckText = Label::createWithSystemFont(
        formatDeckSummary(run_->registry(), run_->masterDeck()), "Microsoft YaHei", 17.0f);
    deckText->setDimensions(870.0f, 130.0f);
    deckText->setPosition({kLogicalWidth * 0.5f, 400.0f});
    deckText->setHorizontalAlignment(TextHAlignment::CENTER);
    deckText->setVerticalAlignment(TextVAlignment::CENTER);
    deckText->setTextColor(Color4B{228, 236, 248, 255});
    root_->addChild(deckText);

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    root_->addChild(menu);

    auto* restartBtn = makeRectButton(
        {290.0f, 64.0f},
        {0.18f, 0.42f, 0.28f, 1.0f},
        {0.26f, 0.56f, 0.38f, 1.0f},
        {0.56f, 1.0f, 0.20f, 1.0f},
        "重新开始冒险",
        22.0f,
        [this](Ref*) {
            AdventureConfig nextCfg = run_->config();
            ++nextCfg.seed;
            auto freshRun = std::make_shared<AdventureRun>(std::move(nextCfg));
            if (auto* next = MapScene::create(std::move(freshRun))) {
                Director::getInstance()->replaceScene(next);
            }
        });
    restartBtn->setPosition({396.0f, 178.0f});
    menu->addChild(restartBtn);

    auto* mainMenuBtn = makeRectButton(
        {290.0f, 64.0f},
        {0.22f, 0.23f, 0.30f, 1.0f},
        {0.32f, 0.34f, 0.44f, 1.0f},
        {0.58f, 0.62f, 0.74f, 1.0f},
        "返回主菜单",
        22.0f,
        [](Ref*) {
            if (auto* next = MainMenuScene::create()) {
                Director::getInstance()->replaceScene(next);
            }
        });
    mainMenuBtn->setPosition({756.0f, 178.0f});
    menu->addChild(mainMenuBtn);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }),
        this);

    return true;
}

void RunResultScene::onEnter() {
    Scene::onEnter();
    layout();
}

void RunResultScene::layout() {
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(canvas.width / kLogicalWidth, canvas.height / kLogicalHeight);
    background_->setContentSize(canvas);
    root_->setScale(scale);
    root_->setPosition({canvas.width * 0.5f, canvas.height * 0.5f});
}

} // namespace spire
