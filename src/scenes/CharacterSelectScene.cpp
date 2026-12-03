#include "scenes/CharacterSelectScene.hpp"

#include "scenes/BattleDebugScene.hpp"
#include "scenes/ModeSelectScene.hpp"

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
        addLabel(*face, title, 22.0f, {size.width * 0.5f, size.height * 0.5f});
    } else {
        addLabel(*face, title, 26.0f, {size.width * 0.5f, size.height * 0.72f});
        addLabel(*face, subtitle, 16.0f, {size.width * 0.5f, size.height * 0.34f}, {190, 206, 230});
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

CharacterSelectScene* CharacterSelectScene::create(BattleMode mode) {
    auto* scene = new (std::nothrow) CharacterSelectScene();
    if (scene && scene->initWithMode(mode)) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool CharacterSelectScene::initWithMode(BattleMode mode) {
    if (!Scene::init()) {
        return false;
    }
    mode_ = mode;

    background_ = LayerColor::create({18, 22, 34, 255});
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

void CharacterSelectScene::onEnter() {
    Scene::onEnter();
    layout();
}

void CharacterSelectScene::layout() {
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(canvas.width / kLogicalWidth, canvas.height / kLogicalHeight);
    background_->setContentSize(canvas);
    root_->setScale(scale);
    root_->setPosition({canvas.width * 0.5f, canvas.height * 0.5f});
}

void CharacterSelectScene::scheduleRefresh() {
    scheduleOnce([this](float) { refresh(); }, 0.0f, "character_select_refresh");
}

void CharacterSelectScene::refresh() {
    content_->removeAllChildren();

    const std::string modeLabel = mode_ == BattleMode::Solo ? "Mode: Solo (1P)" : "Mode: Local Co-op (2P)";
    addLabel(*content_, "CHARACTER SELECT (PLACEHOLDER)", 38.0f, {kLogicalWidth * 0.5f, 735.0f});
    addLabel(*content_, modeLabel, 20.0f, {kLogicalWidth * 0.5f, 688.0f}, {150, 214, 232});

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    content_->addChild(menu);

    auto addHeroCard = [&](CharacterPreset preset, float x, float y, bool isSelected, const ccMenuCallback& cb) {
        const Color4F fill = isSelected ? Color4F{0.20f, 0.34f, 0.54f, 1.0f} : Color4F{0.13f, 0.17f, 0.26f, 1.0f};
        const Color4F pressed = {0.26f, 0.42f, 0.65f, 1.0f};
        const Color4F border = isSelected ? Color4F{0.56f, 1.0f, 0.20f, 1.0f} : Color4F{0.38f, 0.45f, 0.60f, 1.0f};
        std::string title = characterName(preset);
        if (isSelected) {
            title += " [SELECTED]";
        }
        auto* btn = makeRectButton({340.0f, 170.0f}, fill, pressed, border,
                                   title, characterSummary(preset), cb);
        btn->setPosition({x, y});
        menu->addChild(btn);
    };

    if (mode_ == BattleMode::Solo) {
        addLabel(*content_, "Player 1 Character", 22.0f, {kLogicalWidth * 0.5f, 615.0f});
        addHeroCard(CharacterPreset::Vanguard, 366.0f, 495.0f, p1Preset_ == CharacterPreset::Vanguard,
                    [this](Ref*) {
                        p1Preset_ = CharacterPreset::Vanguard;
                        scheduleRefresh();
                    });
        addHeroCard(CharacterPreset::Alchemist, 786.0f, 495.0f, p1Preset_ == CharacterPreset::Alchemist,
                    [this](Ref*) {
                        p1Preset_ = CharacterPreset::Alchemist;
                        scheduleRefresh();
                    });
    } else {
        addLabel(*content_, "Player 1 Slot", 20.0f, {330.0f, 628.0f}, {162, 224, 255});
        addHeroCard(CharacterPreset::Vanguard, 330.0f, 520.0f, p1Preset_ == CharacterPreset::Vanguard,
                    [this](Ref*) {
                        p1Preset_ = CharacterPreset::Vanguard;
                        scheduleRefresh();
                    });
        addHeroCard(CharacterPreset::Alchemist, 330.0f, 332.0f, p1Preset_ == CharacterPreset::Alchemist,
                    [this](Ref*) {
                        p1Preset_ = CharacterPreset::Alchemist;
                        scheduleRefresh();
                    });

        addLabel(*content_, "Player 2 Slot", 20.0f, {822.0f, 628.0f}, {162, 255, 200});
        addHeroCard(CharacterPreset::Vanguard, 822.0f, 520.0f, p2Preset_ == CharacterPreset::Vanguard,
                    [this](Ref*) {
                        p2Preset_ = CharacterPreset::Vanguard;
                        scheduleRefresh();
                    });
        addHeroCard(CharacterPreset::Alchemist, 822.0f, 332.0f, p2Preset_ == CharacterPreset::Alchemist,
                    [this](Ref*) {
                        p2Preset_ = CharacterPreset::Alchemist;
                        scheduleRefresh();
                    });
    }

    const std::string deckText = useExtendedDeck_
        ? "Deck Preset: EXTENDED (Strike/Defend + Poison/Draw/RetainBlock/Cover)"
        : "Deck Preset: BASIC (5 Strike + 5 Defend)";
    auto* deckBtn = makeRectButton(
        {680.0f, 54.0f},
        {0.18f, 0.22f, 0.34f, 1.0f},
        {0.26f, 0.32f, 0.48f, 1.0f},
        {0.55f, 0.65f, 0.88f, 1.0f},
        deckText,
        "",
        [this](Ref*) {
            useExtendedDeck_ = !useExtendedDeck_;
            scheduleRefresh();
        });
    deckBtn->setPosition({kLogicalWidth * 0.5f, 198.0f});
    menu->addChild(deckBtn);

    auto* backBtn = makeRectButton(
        {240.0f, 60.0f},
        {0.22f, 0.23f, 0.30f, 1.0f},
        {0.32f, 0.34f, 0.44f, 1.0f},
        {0.55f, 0.58f, 0.70f, 1.0f},
        "Back",
        "",
        [](Ref*) {
            if (auto* next = ModeSelectScene::create()) {
                Director::getInstance()->replaceScene(next);
            }
        });
    backBtn->setPosition({396.0f, 102.0f});
    menu->addChild(backBtn);

    auto* startBtn = makeRectButton(
        {300.0f, 60.0f},
        {0.18f, 0.44f, 0.28f, 1.0f},
        {0.25f, 0.58f, 0.36f, 1.0f},
        {0.56f, 1.0f, 0.20f, 1.0f},
        "Start Battle",
        "",
        [this](Ref*) {
            DebugBattleConfig cfg;
            cfg.mode = mode_;
            cfg.useExtendedDeck = useExtendedDeck_;
            cfg.characters = mode_ == BattleMode::Solo
                ? std::vector<CharacterPreset>{p1Preset_}
                : std::vector<CharacterPreset>{p1Preset_, p2Preset_};
            if (auto* next = BattleDebugScene::create(cfg)) {
                Director::getInstance()->replaceScene(next);
            }
        });
    startBtn->setPosition({736.0f, 102.0f});
    menu->addChild(startBtn);
}

} // namespace spire
