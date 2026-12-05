#include "scenes/MapScene.hpp"

#include "scenes/BattleDebugScene.hpp"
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
#include <sstream>
#include <string>
#include <utility>

namespace spire {
namespace {

using namespace cocos2d;
using namespace spire::game;

constexpr float kLogicalWidth = 1152.0f;
constexpr float kLogicalHeight = 819.0f;

Vec2 nodePosition(const MapNode& node) {
    if (node.row == 0) {
        return {196.0f, 474.0f};
    }
    if (node.row == 1) {
        return {576.0f, node.col == 0 ? 598.0f : 350.0f};
    }
    return {956.0f, 474.0f};
}

Label* addLabel(Node& parent, const std::string& text, float size, Vec2 pos,
                Color3B color = {235, 239, 248}, Vec2 anchor = {0.5f, 0.5f},
                TextHAlignment align = TextHAlignment::CENTER) {
    auto* label = Label::createWithSystemFont(text, "Microsoft YaHei", size);
    label->setAnchorPoint(anchor);
    label->setPosition(pos);
    label->setTextColor(Color4B(color));
    label->setHorizontalAlignment(align);
    parent.addChild(label);
    return label;
}

Node* makePanelFace(Size size, Color4F fill, Color4F border,
                    const std::string& text, float fontSize,
                    Color3B textColor = {235, 239, 248}) {
    auto* face = DrawNode::create();
    face->setContentSize(size);
    face->drawSolidRect({0.0f, 0.0f}, {size.width, size.height}, fill);
    face->drawRect({0.0f, 0.0f}, {size.width, size.height}, border);

    auto* label = Label::createWithSystemFont(text, "Microsoft YaHei", fontSize);
    label->setDimensions(size.width - 18.0f, size.height - 14.0f);
    label->setHorizontalAlignment(TextHAlignment::CENTER);
    label->setVerticalAlignment(TextVAlignment::CENTER);
    label->setPosition({size.width * 0.5f, size.height * 0.5f});
    label->setTextColor(Color4B(textColor));
    face->addChild(label);
    return face;
}

MenuItemSprite* makeRectButton(Size size, Color4F fill, Color4F pressedFill, Color4F border,
                               const std::string& text, float fontSize,
                               const ccMenuCallback& cb,
                               Color3B textColor = {235, 239, 248}) {
    return MenuItemSprite::create(
        makePanelFace(size, fill, border, text, fontSize, textColor),
        makePanelFace(size, pressedFill, border, text, fontSize, textColor),
        nullptr,
        cb);
}

} // namespace

MapScene* MapScene::create(std::shared_ptr<AdventureRun> run) {
    auto* scene = new (std::nothrow) MapScene();
    if (scene && scene->initWithRun(std::move(run))) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool MapScene::initWithRun(std::shared_ptr<AdventureRun> run) {
    if (!Scene::init() || !run) {
        return false;
    }
    run_ = std::move(run);

    background_ = LayerColor::create({16, 20, 31, 255});
    root_ = Node::create();
    content_ = Node::create();
    if (!background_ || !root_ || !content_) {
        return false;
    }
    root_->setContentSize({kLogicalWidth, kLogicalHeight});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);
    root_->addChild(content_);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }),
        this);

    refresh();
    return true;
}

void MapScene::onEnter() {
    Scene::onEnter();
    layout();
}

void MapScene::layout() {
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(canvas.width / kLogicalWidth, canvas.height / kLogicalHeight);
    background_->setContentSize(canvas);
    root_->setScale(scale);
    root_->setPosition({canvas.width * 0.5f, canvas.height * 0.5f});
}

void MapScene::refresh() {
    content_->removeAllChildren();

    auto* draw = DrawNode::create();
    // Top bar
    draw->drawSolidRect({0.0f, 748.0f}, {kLogicalWidth, kLogicalHeight}, {0.09f, 0.12f, 0.20f, 1.0f});
    // Deck panel
    draw->drawSolidRect({28.0f, 28.0f}, {1124.0f, 184.0f}, {0.08f, 0.10f, 0.17f, 1.0f});
    draw->drawRect({28.0f, 28.0f}, {1124.0f, 184.0f}, {0.30f, 0.38f, 0.54f, 1.0f});

    // Connecting lines between map nodes
    const auto& nodes = run_->nodes();
    for (const auto& node : nodes) {
        const Vec2 from = nodePosition(node);
        for (const int nextId : node.nextNodes) {
            if (nextId < 0 || static_cast<std::size_t>(nextId) >= nodes.size()) {
                continue;
            }
            const Vec2 to = nodePosition(nodes[static_cast<std::size_t>(nextId)]);
            const bool activeEdge = run_->isNodeCompleted(node.id) && run_->canEnterNode(nextId);
            const Color4F lineColor = activeEdge
                ? Color4F{0.56f, 1.0f, 0.20f, 1.0f}
                : Color4F{0.34f, 0.42f, 0.56f, 1.0f};
            draw->drawSegment(from, to, activeEdge ? 3.5f : 2.0f, lineColor);
        }
    }
    content_->addChild(draw);

    std::ostringstream header;
    header << "第一章路线图（占位）  |  " << run_->heroName()
           << "  |  生命: " << run_->hp() << "/" << run_->maxHp()
           << "  |  已通关: " << run_->completedNodeCount() << "/3"
           << "  |  种子: " << run_->config().seed;
    addLabel(*content_, header.str(), 19.0f, {24.0f, 784.0f}, {226, 236, 250},
             {0.0f, 0.5f}, TextHAlignment::LEFT);

    addLabel(*content_, "点击高亮的 [可选] 节点进入战斗（打完第 1 关后可选择上路或下路分支）。",
             17.0f, {kLogicalWidth * 0.5f, 710.0f}, {168, 198, 226});

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    content_->addChild(menu);

    auto* menuBtn = makeRectButton(
        {150.0f, 40.0f},
        {0.26f, 0.19f, 0.23f, 1.0f},
        {0.38f, 0.26f, 0.32f, 1.0f},
        {0.72f, 0.48f, 0.56f, 1.0f},
        "返回主菜单",
        15.0f,
        [](Ref*) {
            if (auto* next = MainMenuScene::create()) {
                Director::getInstance()->replaceScene(next);
            }
        });
    menuBtn->setPosition({1052.0f, 784.0f});
    menu->addChild(menuBtn);

    for (const auto& node : nodes) {
        const bool inProgress = run_->phase() == RunPhase::InBattle &&
                                run_->activeNodeId() == node.id &&
                                run_->activeBattle() != nullptr;
        const bool available = run_->canEnterNode(node.id) || inProgress;
        const bool completed = run_->isNodeCompleted(node.id);

        std::ostringstream text;
        text << node.title;
        if (inProgress) {
            text << "\n[进行中]";
        } else if (available) {
            text << "\n[可选]";
        } else if (completed) {
            text << "\n[已通关]";
        } else {
            text << "\n[未解锁]";
        }
        text << "\n" << node.subtitle;

        Color4F fill{0.13f, 0.15f, 0.21f, 1.0f};
        Color4F pressed{0.16f, 0.18f, 0.25f, 1.0f};
        Color4F border{0.32f, 0.36f, 0.48f, 1.0f};
        Color3B txtColor{150, 158, 174};
        if (available) {
            fill = node.kind == MapNodeKind::Boss
                ? Color4F{0.34f, 0.15f, 0.20f, 1.0f}
                : Color4F{0.15f, 0.28f, 0.40f, 1.0f};
            pressed = {0.24f, 0.42f, 0.58f, 1.0f};
            border = {0.56f, 1.0f, 0.20f, 1.0f};
            txtColor = {240, 246, 255};
        } else if (completed) {
            fill = {0.12f, 0.24f, 0.22f, 1.0f};
            border = {0.34f, 0.72f, 0.62f, 1.0f};
            txtColor = {178, 224, 214};
        }

        auto* nodeBtn = makeRectButton(
            {272.0f, 134.0f}, fill, pressed, border, text.str(), 16.0f,
            [this, nodeId = node.id](Ref*) {
                BattleEngine* engine = nullptr;
                if (run_->phase() == RunPhase::InBattle && run_->activeNodeId() == nodeId) {
                    engine = run_->activeBattle();
                } else if (run_->canEnterNode(nodeId)) {
                    engine = run_->enterNode(nodeId);
                }
                if (engine) {
                    if (auto* next = BattleDebugScene::createForAdventure(run_)) {
                        Director::getInstance()->replaceScene(next);
                    }
                }
            },
            txtColor);
        nodeBtn->setPosition(nodePosition(node));
        nodeBtn->setEnabled(available);
        menu->addChild(nodeBtn);
    }

    // Bottom master deck summary
    std::ostringstream deckHeader;
    deckHeader << "当前永久牌组（共 " << run_->masterDeck().size() << " 张，战后选牌将持续带入后续战斗）：";
    addLabel(*content_, deckHeader.str(), 17.0f, {48.0f, 154.0f},
             {152, 214, 240}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    auto* deckLabel = Label::createWithSystemFont(
        formatDeckSummary(run_->registry(), run_->masterDeck()), "Microsoft YaHei", 16.0f);
    deckLabel->setAnchorPoint({0.0f, 1.0f});
    deckLabel->setDimensions(1056.0f, 102.0f);
    deckLabel->setPosition({48.0f, 132.0f});
    deckLabel->setTextColor(Color4B{222, 232, 246, 255});
    deckLabel->setHorizontalAlignment(TextHAlignment::LEFT);
    content_->addChild(deckLabel);
}

} // namespace spire
