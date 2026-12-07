#include "scenes/RewardScene.hpp"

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

Node* makeCardFace(Size size, Color4F fill, Color4F border, const std::string& text, float fontSize) {
    auto* face = DrawNode::create();
    face->setContentSize(size);
    face->drawSolidRect({0.0f, 0.0f}, {size.width, size.height}, fill);
    face->drawRect({0.0f, 0.0f}, {size.width, size.height}, border);

    auto* label = Label::createWithSystemFont(text, "Microsoft YaHei", fontSize);
    label->setDimensions(size.width - 24.0f, size.height - 20.0f);
    label->setHorizontalAlignment(TextHAlignment::CENTER);
    label->setVerticalAlignment(TextVAlignment::CENTER);
    label->setPosition({size.width * 0.5f, size.height * 0.5f});
    label->setTextColor(Color4B{238, 244, 252, 255});
    face->addChild(label);
    return face;
}

MenuItemSprite* makeRectButton(Size size, Color4F fill, Color4F pressedFill, Color4F border,
                               const std::string& text, float fontSize,
                               const ccMenuCallback& cb) {
    return MenuItemSprite::create(
        makeCardFace(size, fill, border, text, fontSize),
        makeCardFace(size, pressedFill, border, text, fontSize),
        nullptr,
        cb);
}

} // namespace

RewardScene* RewardScene::create(std::shared_ptr<AdventureRun> run) {
    auto* scene = new (std::nothrow) RewardScene();
    if (scene && scene->initWithRun(std::move(run))) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool RewardScene::initWithRun(std::shared_ptr<AdventureRun> run) {
    if (!Scene::init() || !run) {
        return false;
    }
    run_ = std::move(run);

    background_ = LayerColor::create({16, 22, 32, 255});
    root_ = Node::create();
    if (!background_ || !root_) {
        return false;
    }
    root_->setContentSize({kLogicalWidth, kLogicalHeight});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);

    addLabel(*root_, "战斗胜利！选择一张奖励卡牌", 36.0f, {kLogicalWidth * 0.5f, 718.0f}, {162, 248, 192});

    std::ostringstream sub;
    sub << run_->heroName() << "   |   生命: " << run_->hp() << "/" << run_->maxHp()
        << "   |   当前牌组: " << run_->masterDeck().size() << " 张";
    addLabel(*root_, sub.str(), 19.0f, {kLogicalWidth * 0.5f, 666.0f}, {178, 206, 232});

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    root_->addChild(menu);

    const auto& choices = run_->rewardChoices();
    const float centers[3] = {226.0f, 576.0f, 926.0f};
    for (std::size_t i = 0; i < choices.size() && i < 3; ++i) {
        const CardDef* def = run_->registry().find(choices[i]);
        std::ostringstream cardText;
        if (def) {
            cardText << "[" << (def->isXCost ? "X" : std::to_string(def->cost)) << " 费] [" << toDisplayName(def->rarity) << "] " << def->name
                     << "\n" << toDisplayName(def->type) << "  |  目标: " << toDisplayName(def->target)
                     << "\n\n" << def->description
                     << "\n\n（点击加入牌组）";
        } else {
            cardText << choices[i];
        }

        auto* btn = makeRectButton(
            {304.0f, 250.0f},
            {0.15f, 0.24f, 0.39f, 1.0f},
            {0.24f, 0.38f, 0.60f, 1.0f},
            {0.56f, 1.0f, 0.20f, 1.0f},
            cardText.str(),
            17.0f,
            [this, idx = i](Ref*) {
                if (run_->phase() == RunPhase::ChoosingReward) {
                    if (!run_->selectRewardCard(idx)) {
                        return;
                    }
                }
                if (run_->phase() == RunPhase::ChoosingNode) {
                    if (auto* next = MapScene::create(run_)) {
                        Director::getInstance()->replaceScene(next);
                    }
                }
            });
        btn->setPosition({centers[i], 438.0f});
        menu->addChild(btn);
    }

    auto* skipBtn = makeRectButton(
        {260.0f, 58.0f},
        {0.22f, 0.23f, 0.30f, 1.0f},
        {0.32f, 0.34f, 0.44f, 1.0f},
        {0.58f, 0.62f, 0.74f, 1.0f},
        "跳过奖励",
        20.0f,
        [this](Ref*) {
            if (run_->phase() == RunPhase::ChoosingReward) {
                if (!run_->skipReward()) {
                    return;
                }
            }
            if (run_->phase() == RunPhase::ChoosingNode) {
                if (auto* next = MapScene::create(run_)) {
                    Director::getInstance()->replaceScene(next);
                }
            }
        });
    skipBtn->setPosition({kLogicalWidth * 0.5f, 188.0f});
    menu->addChild(skipBtn);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }),
        this);

    return true;
}

void RewardScene::onEnter() {
    Scene::onEnter();
    layout();
}

void RewardScene::layout() {
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(canvas.width / kLogicalWidth, canvas.height / kLogicalHeight);
    background_->setContentSize(canvas);
    root_->setScale(scale);
    root_->setPosition({canvas.width * 0.5f, canvas.height * 0.5f});
}

} // namespace spire
