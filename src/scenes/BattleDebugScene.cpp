#include "scenes/BattleDebugScene.hpp"

#include "game/Action.hpp"
#include "game/Adventure.hpp"
#include "game/BattleEvent.hpp"
#include "game/Combatant.hpp"
#include "scenes/CharacterSelectScene.hpp"
#include "scenes/MainMenuScene.hpp"
#include "scenes/RewardScene.hpp"
#include "scenes/RunResultScene.hpp"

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
#include <utility>
#include <vector>

namespace spire {
namespace {

using namespace cocos2d;
using namespace spire::game;

constexpr float kLogicalWidth = 1152.0f;
constexpr float kLogicalHeight = 819.0f;

std::string formatStatuses(const Actor& actor) {
    if (actor.statuses.empty()) {
        return "无";
    }
    std::ostringstream oss;
    for (std::size_t i = 0; i < actor.statuses.size(); ++i) {
        if (i > 0) {
            oss << "、";
        }
        oss << toDisplayName(actor.statuses[i].type) << "(" << actor.statuses[i].stacks << ")";
    }
    return oss.str();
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
                    Color3B textColor = {235, 239, 248},
                    TextHAlignment align = TextHAlignment::CENTER) {
    auto* face = DrawNode::create();
    face->setContentSize(size);
    face->drawSolidRect({0.0f, 0.0f}, {size.width, size.height}, fill);
    face->drawRect({0.0f, 0.0f}, {size.width, size.height}, border);

    auto* label = Label::createWithSystemFont(text, "Microsoft YaHei", fontSize);
    label->setDimensions(size.width - 14.0f, size.height - 10.0f);
    label->setHorizontalAlignment(align);
    label->setVerticalAlignment(TextVAlignment::CENTER);
    label->setPosition({size.width * 0.5f, size.height * 0.5f});
    label->setTextColor(Color4B(textColor));
    face->addChild(label);
    return face;
}

MenuItemSprite* makeTextButton(Size size, Color4F fill, Color4F pressedFill, Color4F border,
                               const std::string& text, float fontSize,
                               const ccMenuCallback& cb,
                               Color3B textColor = {235, 239, 248},
                               TextHAlignment align = TextHAlignment::CENTER) {
    return MenuItemSprite::create(
        makePanelFace(size, fill, border, text, fontSize, textColor, align),
        makePanelFace(size, pressedFill, border, text, fontSize, textColor, align),
        nullptr,
        cb);
}

} // namespace

BattleDebugScene* BattleDebugScene::create(DebugBattleConfig config) {
    auto* scene = new (std::nothrow) BattleDebugScene();
    if (scene && scene->initWithConfig(std::move(config))) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

BattleDebugScene* BattleDebugScene::createForAdventure(std::shared_ptr<AdventureRun> run) {
    auto* scene = new (std::nothrow) BattleDebugScene();
    if (scene && scene->initForAdventure(std::move(run))) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

BattleEngine* BattleDebugScene::currentEngine() {
    return adventureRun_ ? adventureRun_->activeBattle() : standaloneEngine_.get();
}

const BattleEngine* BattleDebugScene::currentEngine() const {
    return adventureRun_ ? adventureRun_->activeBattle() : standaloneEngine_.get();
}

bool BattleDebugScene::initSceneChrome() {
    background_ = LayerColor::create({14, 17, 26, 255});
    root_ = Node::create();
    uiLayer_ = Node::create();
    if (!background_ || !root_ || !uiLayer_) {
        return false;
    }
    root_->setContentSize({kLogicalWidth, kLogicalHeight});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);
    root_->addChild(uiLayer_);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }),
        this);
    return true;
}

bool BattleDebugScene::initWithConfig(DebugBattleConfig config) {
    if (!Scene::init()) {
        return false;
    }
    config_ = std::move(config);
    config_.normalizePlayerSlots();
    registry_ = CardRegistry::createOfficialRegistry();
    if (!initSceneChrome()) {
        return false;
    }

    startNewBattle();
    return true;
}

bool BattleDebugScene::initForAdventure(std::shared_ptr<AdventureRun> run) {
    if (!Scene::init() || !run || !run->activeBattle()) {
        return false;
    }
    adventureRun_ = std::move(run);
    if (!initSceneChrome()) {
        return false;
    }

    auto* engine = currentEngine();
    activePlayerId_ = engine->players().empty() ? kInvalidActorId : engine->players().front().id;
    lastFeedbackIsError_ = false;
    lastFeedback_ = "遭遇战开始：" + adventureRun_->activeNodeTitle() + "。击败所有敌人后点击右侧继续。";

    refresh();
    return true;
}

void BattleDebugScene::onEnter() {
    Scene::onEnter();
    layout();
}

void BattleDebugScene::layout() {
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(canvas.width / kLogicalWidth, canvas.height / kLogicalHeight);
    background_->setContentSize(canvas);
    const bool scaleChanged = root_->getScale() != scale;
    root_->setScale(scale);
    root_->setPosition({canvas.width * 0.5f, canvas.height * 0.5f});
    if (scaleChanged) scheduleRefresh();
}

void BattleDebugScene::startNewBattle() {
    standaloneEngine_ = std::make_unique<BattleEngine>(registry_, config_.seed);

    for (std::size_t i = 0; i < config_.characters.size(); ++i) {
        const CharacterId preset = config_.characters[i];
        std::ostringstream name;
        name << "P" << (i + 1) << " " << toDisplayName(preset);
        standaloneEngine_->addPlayer(PlayerSetup{
            .name = name.str(),
            .maxHp = characterMaxHp(preset),
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = config_.startingDeck(i, registry_),
            .passive = nullptr,
            .relics = {},
        });
    }

    standaloneEngine_->addEnemy(EnemySetup{
        .name = "巡逻兵",
        .maxHp = 30,
        .ai = std::make_unique<BasicAttackEnemyAI>(7, "攻击"),
    });
    standaloneEngine_->addEnemy(EnemySetup{
        .name = "狂暴怪",
        .maxHp = 24,
        .ai = std::make_unique<ReactiveBruteAI>(5, 12, "轻击", "狂暴重击"),
    });

    const CommandResult startRes = standaloneEngine_->startBattle();
    activePlayerId_ = standaloneEngine_->players().empty()
        ? kInvalidActorId
        : standaloneEngine_->players().front().id;
    selectedEnemyId_ = selectedAllyId_ = kInvalidActorId;
    focusedTeam_ = Team::Enemy;
    lastFeedbackIsError_ = !startRes.ok;
    lastFeedback_ = startRes.ok
        ? "战斗开始：点击敌人选择目标，再点击下方手牌出牌（可故意非法操作测试校验提示）。"
        : toDisplayName(startRes.error);

    refresh();
}

void BattleDebugScene::scheduleRefresh() {
    refreshPending_ = true;
    scheduleOnce([this](float) { refresh(); }, 0.0f, "battle_debug_refresh");
}

void BattleDebugScene::ensureValidActivePlayer() {
    auto* engine = currentEngine();
    if (!engine || engine->players().empty()) {
        activePlayerId_ = kInvalidActorId;
        return;
    }
    const auto* current = engine->findPlayer(activePlayerId_);
    if (current && current->isAlive() && !current->endedTurn) {
        return;
    }
    for (const auto& player : engine->players()) {
        if (player.isAlive() && !player.endedTurn) {
            activePlayerId_ = player.id;
            return;
        }
    }
    if (!current) {
        activePlayerId_ = engine->players().front().id;
    }
}

void BattleDebugScene::normalizeTargets(const BattleEngine& engine) {
    const auto livingTarget = [](const auto& actors, ActorId selected) {
        ActorId first = kInvalidActorId;
        for (const auto& actor : actors) {
            if (!actor.isAlive()) continue;
            if (actor.id == selected) return selected;
            if (first == kInvalidActorId) first = actor.id;
        }
        return first;
    };
    selectedEnemyId_ = livingTarget(engine.enemies(), selectedEnemyId_);
    selectedAllyId_ = livingTarget(engine.players(), selectedAllyId_);
}

std::optional<ActorId> BattleDebugScene::targetFor(TargetType type) const {
    ActorId target = kInvalidActorId;
    if (strictTargetForwarding_) {
        if (focusedTeam_) target = *focusedTeam_ == Team::Enemy ? selectedEnemyId_ : selectedAllyId_;
    } else if (type == TargetType::SingleEnemy) {
        target = selectedEnemyId_;
    } else if (type == TargetType::SingleAlly) {
        target = selectedAllyId_;
    }
    return target == kInvalidActorId ? std::nullopt : std::optional<ActorId>(target);
}

void BattleDebugScene::onPlayCard(CardInstanceId cardUid,
                                  TargetType targetType,
                                  int expectedRound,
                                  ActorId expectedPlayerId) {
    auto* engine = currentEngine();
    if (!engine || refreshPending_ || engine->phase() != BattlePhase::PlayerTurn) {
        return;
    }
    if (engine->round() != expectedRound || activePlayerId_ != expectedPlayerId) {
        return;
    }
    normalizeTargets(*engine);
    const CommandResult res = engine->submitPlayCard(PlayCardCommand{
        .playerId = activePlayerId_,
        .cardUid = cardUid,
        .targetId = targetFor(targetType),
    });
    if (res.ok) {
        lastFeedbackIsError_ = false;
        std::ostringstream oss;
        oss << "出牌成功（触发 " << res.events.size() << " 条事件）";
        lastFeedback_ = oss.str();
    } else {
        lastFeedbackIsError_ = true;
        lastFeedback_ = std::string("操作被拒绝：") + toDisplayName(res.error);
    }
    ensureValidActivePlayer();
    scheduleRefresh();
}

void BattleDebugScene::onEndTurn(int expectedRound, ActorId expectedPlayerId) {
    auto* engine = currentEngine();
    if (!engine || refreshPending_ || engine->phase() != BattlePhase::PlayerTurn) {
        return;
    }
    if (engine->round() != expectedRound || activePlayerId_ != expectedPlayerId) {
        return;
    }
    const CommandResult res = engine->submitEndTurn(EndTurnCommand{activePlayerId_});
    if (res.ok) {
        lastFeedbackIsError_ = false;
        std::ostringstream oss;
        oss << "结束回合成功（触发 " << res.events.size() << " 条事件）";
        lastFeedback_ = oss.str();
    } else {
        lastFeedbackIsError_ = true;
        lastFeedback_ = std::string("操作被拒绝：") + toDisplayName(res.error);
    }
    ensureValidActivePlayer();
    scheduleRefresh();
}

void BattleDebugScene::onContinueAdventure() {
    if (!adventureRun_) {
        return;
    }
    if (adventureRun_->phase() == RunPhase::InBattle) {
        if (!adventureRun_->finishActiveBattle()) {
            return;
        }
    }
    if (adventureRun_->phase() == RunPhase::ChoosingReward) {
        if (auto* next = RewardScene::create(adventureRun_)) {
            Director::getInstance()->replaceScene(next);
        }
    } else if (adventureRun_->phase() == RunPhase::Victory ||
               adventureRun_->phase() == RunPhase::Defeat) {
        if (auto* next = RunResultScene::create(adventureRun_)) {
            Director::getInstance()->replaceScene(next);
        }
    }
}

void BattleDebugScene::showSelectionPanel(BattleEngine& engine, const PendingCardSelection& selection) {
    const auto* player = engine.findPlayer(selection.playerId);
    if (!player) return;
    constexpr std::size_t perPage = 8;
    const auto lastPage = (selection.candidates.size() - 1) / perPage;
    selectionPage_ = std::min(selectionPage_, lastPage);
    addLabel(*uiLayer_, player->name + " · " + selection.prompt(), 30, {576, 745});
    addLabel(*uiLayer_, std::string(toDisplayName(selection.sourcePile)) + "　" + std::to_string(selectionPage_ + 1) +
        " / " + std::to_string(lastPage + 1), 20, {576, 690});
    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    uiLayer_->addChild(menu);
    auto button = [&](Size size, Vec2 pos, const std::string& text, const ccMenuCallback& callback) {
        auto* item = makeTextButton(size, {0.14f, 0.23f, 0.36f, 1}, {0.24f, 0.36f, 0.52f, 1},
                                    {0.45f, 0.74f, 0.86f, 1}, text, 18, callback);
        item->setPosition(pos);
        menu->addChild(item);
    };
    const auto& pile = selection.sourcePile == PileType::Hand ? player->deck.hand() : player->deck.discardPile();
    for (std::size_t i = selectionPage_ * perPage; i < std::min(selection.candidates.size(), (selectionPage_ + 1) * perPage); ++i) {
        const auto uid = selection.candidates[i];
        const auto it = std::find_if(pile.begin(), pile.end(), [uid](const auto& c) { return c.uid == uid; });
        if (it == pile.end() || !it->def) continue;
        const auto& def = *it->def;
        const std::string text = "[" + (def.isXCost ? "X" : std::to_string(it->effectiveCost())) + "费] " + def.name + "\n" +
            formatCardDescription(def, engine, player->id, def.target == TargetType::SingleEnemy ? std::optional<ActorId>(selectedEnemyId_) : std::nullopt);
        const float x = i % 2 == 0 ? 302.0f : 850.0f;
        const float y = 590.0f - static_cast<float>((i % perPage) / 2) * 139.0f;
        button({520, 124}, {x, y}, text, [this, uid, owner = player->id](Ref*) {
            auto* battle = currentEngine();
            if (!battle || refreshPending_ || !battle->pendingSelection()) return;
            const auto result = battle->submitCardSelection({owner, uid});
            lastFeedbackIsError_ = !result.ok;
            lastFeedback_ = result.ok ? "已完成选牌" : toDisplayName(result.error);
            selectionPage_ = 0;
            ensureValidActivePlayer();
            scheduleRefresh();
        });
    }
    if (selectionPage_ > 0) button({180, 50}, {440, 56}, "上一页", [this](Ref*) {
        if (!refreshPending_) { --selectionPage_; scheduleRefresh(); }
    });
    if (selectionPage_ < lastPage) button({180, 50}, {712, 56}, "下一页", [this](Ref*) {
        if (!refreshPending_) { ++selectionPage_; scheduleRefresh(); }
    });
}

void BattleDebugScene::refresh() {
    refreshPending_ = false;
    uiLayer_->removeAllChildren();
    auto* engine = currentEngine();
    if (!engine) {
        if (adventureRun_ && adventureRun_->phase() != RunPhase::InBattle) {
            auto* fallbackMenu = Menu::create();
            fallbackMenu->setPosition(Vec2::ZERO);
            uiLayer_->addChild(fallbackMenu);

            const std::string continueText = adventureRun_->phase() == RunPhase::ChoosingReward
                ? "继续 -> 选牌奖励"
                : adventureRun_->phase() == RunPhase::Victory
                    ? "继续 -> 胜利结算"
                    : "继续 -> 失败结算";
            auto* continueBtn = makeTextButton(
                {260.0f, 64.0f},
                {0.16f, 0.42f, 0.28f, 1.0f},
                {0.24f, 0.56f, 0.36f, 1.0f},
                {0.56f, 1.0f, 0.20f, 1.0f},
                continueText,
                20.0f,
                [this](Ref*) { onContinueAdventure(); });
            continueBtn->setPosition({kLogicalWidth * 0.5f, 450.0f});
            fallbackMenu->addChild(continueBtn);

            auto* menuBtn = makeTextButton(
                {220.0f, 52.0f},
                {0.25f, 0.20f, 0.24f, 1.0f},
                {0.36f, 0.28f, 0.34f, 1.0f},
                {0.68f, 0.50f, 0.58f, 1.0f},
                "返回主菜单",
                18.0f,
                [](Ref*) {
                    if (auto* next = MainMenuScene::create()) {
                        Director::getInstance()->replaceScene(next);
                    }
                });
            menuBtn->setPosition({kLogicalWidth * 0.5f, 360.0f});
            fallbackMenu->addChild(menuBtn);
        }
        return;
    }

    normalizeTargets(*engine);
    if (engine->pendingSelection()) {
        showSelectionPanel(*engine, *engine->pendingSelection());
        return; // Exclusive menu: no hand, target switching, or end-turn callbacks.
    }
    const bool interactive = engine->phase() == BattlePhase::PlayerTurn;
    auto* chrome = DrawNode::create();
    // Top bar
    chrome->drawSolidRect({0.0f, 756.0f}, {kLogicalWidth, kLogicalHeight}, {0.09f, 0.12f, 0.20f, 1.0f});
    // Event log box
    chrome->drawSolidRect({20.0f, 224.0f}, {1132.0f, 412.0f}, {0.06f, 0.08f, 0.13f, 1.0f});
    chrome->drawRect({20.0f, 224.0f}, {1132.0f, 412.0f}, {0.26f, 0.32f, 0.45f, 1.0f});
    // Feedback bar
    const Color4F fbFill = lastFeedbackIsError_
        ? Color4F{0.34f, 0.11f, 0.14f, 1.0f}
        : Color4F{0.10f, 0.24f, 0.16f, 1.0f};
    const Color4F fbBorder = lastFeedbackIsError_
        ? Color4F{0.92f, 0.36f, 0.42f, 1.0f}
        : Color4F{0.34f, 0.78f, 0.48f, 1.0f};
    chrome->drawSolidRect({20.0f, 420.0f}, {1132.0f, 458.0f}, fbFill);
    chrome->drawRect({20.0f, 420.0f}, {1132.0f, 458.0f}, fbBorder);
    uiLayer_->addChild(chrome);

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    uiLayer_->addChild(menu);

    // Top bar status & buttons
    std::ostringstream header;
    if (adventureRun_) {
        header << adventureRun_->activeNodeTitle()
               << "  |  第 " << engine->round() << " 回合"
               << "  |  阶段: " << toDisplayName(engine->phase())
               << "  |  第一章单人冒险";
    } else {
        header << "第 " << engine->round() << " 回合"
               << "  |  阶段: " << toDisplayName(engine->phase())
               << "  |  种子: " << config_.seed
               << "  |  模式: " << (config_.mode == BattleMode::Solo ? "单人" : "双人")
               << "  |  卡组: " << (std::any_of(config_.customDecks.begin(), config_.customDecks.end(), [](const auto& deck) { return !deck.empty(); })
                   ? "自选" : config_.useTrialDeck ? "试玩" : "标准");
    }
    addLabel(*uiLayer_, header.str(), 18.0f, {20.0f, 788.0f}, {226, 236, 250},
             {0.0f, 0.5f}, TextHAlignment::LEFT);

    if (!adventureRun_ && interactive && std::any_of(config_.customDecks.begin(), config_.customDecks.end(),
                                                    [](const auto& deck) { return deck.empty(); })) {
        auto* toggleDeckBtn = makeTextButton(
            {116.0f, 38.0f},
            {0.18f, 0.24f, 0.38f, 1.0f},
            {0.26f, 0.34f, 0.52f, 1.0f},
            {0.48f, 0.62f, 0.88f, 1.0f},
            config_.useTrialDeck ? "卡组: 试玩" : "卡组: 标准",
            15.0f,
            [this](Ref*) {
                config_.useTrialDeck = !config_.useTrialDeck;
                ++config_.seed;
                scheduleOnce([this](float) { startNewBattle(); }, 0.0f, "battle_debug_restart");
            });
        toggleDeckBtn->setPosition({708.0f, 788.0f});
        menu->addChild(toggleDeckBtn);

    }
    if (!adventureRun_) {
        auto* resetBtn = makeTextButton(
            {96.0f, 38.0f},
            {0.22f, 0.28f, 0.22f, 1.0f},
            {0.30f, 0.40f, 0.30f, 1.0f},
            {0.45f, 0.78f, 0.50f, 1.0f},
            "重新开始",
            15.0f,
            [this](Ref*) {
                ++config_.seed;
                scheduleOnce([this](float) { startNewBattle(); }, 0.0f, "battle_debug_restart");
            });
        resetBtn->setPosition({822.0f, 788.0f});
        menu->addChild(resetBtn);

    }
    if (!adventureRun_ && interactive) {
        auto* charBtn = makeTextButton(
            {112.0f, 38.0f},
            {0.22f, 0.23f, 0.32f, 1.0f},
            {0.32f, 0.34f, 0.46f, 1.0f},
            {0.55f, 0.58f, 0.72f, 1.0f},
            "角色选择",
            15.0f,
            [this](Ref*) {
                if (auto* next = CharacterSelectScene::create(config_)) {
                    Director::getInstance()->replaceScene(next);
                }
            });
        charBtn->setPosition({934.0f, 788.0f});
        menu->addChild(charBtn);
    }

    auto* mainMenuBtn = makeTextButton(
        {112.0f, 38.0f},
        {0.25f, 0.20f, 0.24f, 1.0f},
        {0.36f, 0.28f, 0.34f, 1.0f},
        {0.68f, 0.50f, 0.58f, 1.0f},
        "返回主菜单",
        15.0f,
        [](Ref*) {
            if (auto* next = MainMenuScene::create()) {
                Director::getInstance()->replaceScene(next);
            }
        });
    mainMenuBtn->setPosition({1056.0f, 788.0f});
    menu->addChild(mainMenuBtn);

    // Players section (left)
    addLabel(*uiLayer_, interactive ? "玩家（点击选择友方目标）" : "玩家", 16.0f, {20.0f, 734.0f},
             {152, 212, 240}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    const auto& players = engine->players();
    const bool isCoop = players.size() > 1;
    for (std::size_t i = 0; i < players.size(); ++i) {
        const auto& player = players[i];
        const bool isActive = interactive && player.isAlive() && !player.endedTurn && player.id == activePlayerId_;
        const bool isTargeted = interactive && targetFor(TargetType::SingleAlly) == player.id;

        std::ostringstream info;
        info << player.name << " (id=" << player.id << ")";
        if (!player.isAlive()) {
            info << " [阵亡]";
        } else if (engine->phase() == BattlePhase::Victory) {
            info << " [已胜利]";
        } else if (engine->phase() == BattlePhase::Defeat) {
            info << " [战斗结束]";
        } else if (player.endedTurn) {
            info << " [已结束]";
        } else if (isActive) {
            info << " [行动中]";
        }
        if (isTargeted) {
            info << " [已选目标]";
        }
        info << "\n生命: " << player.hp << "/" << player.maxHp
             << "   护盾: " << player.block
             << "   能量: " << player.energy << "/" << player.maxEnergy
             << "\n状态: " << formatStatuses(player);

        const float y = isCoop ? (i == 0 ? 656.0f : 528.0f) : 600.0f;
        const float h = isCoop ? 114.0f : 148.0f;
        const float w = isCoop ? 408.0f : 514.0f;
        const float x = 20.0f + w * 0.5f;

        const Color4F fill = !player.isAlive()
            ? Color4F{0.16f, 0.14f, 0.16f, 1.0f}
            : isActive ? Color4F{0.15f, 0.24f, 0.38f, 1.0f} : Color4F{0.12f, 0.16f, 0.25f, 1.0f};
        const Color4F border = isTargeted
            ? Color4F{0.96f, 0.84f, 0.24f, 1.0f}
            : isActive ? Color4F{0.56f, 1.0f, 0.20f, 1.0f} : Color4F{0.35f, 0.44f, 0.60f, 1.0f};

        auto* playerBtn = makeTextButton(
            {w, h}, fill, {0.22f, 0.34f, 0.52f, 1.0f}, border,
            info.str(), 16.0f,
            [this, pid = player.id](Ref*) {
                if (refreshPending_) return;
                selectedAllyId_ = pid;
                focusedTeam_ = Team::Player;
                scheduleRefresh();
            },
            {235, 240, 248}, TextHAlignment::LEFT);
        playerBtn->setEnabled(interactive && player.isAlive());
        playerBtn->setPosition({x, y});
        menu->addChild(playerBtn);

        if (isCoop && interactive) {
            auto* controlBtn = makeTextButton(
                {96.0f, h},
                isActive ? Color4F{0.18f, 0.42f, 0.24f, 1.0f} : Color4F{0.18f, 0.20f, 0.28f, 1.0f},
                {0.26f, 0.52f, 0.34f, 1.0f},
                isActive ? Color4F{0.56f, 1.0f, 0.20f, 1.0f} : Color4F{0.44f, 0.50f, 0.64f, 1.0f},
                isActive ? "操作中" : "切换操作",
                15.0f,
                [this, pid = player.id](Ref*) {
                    if (refreshPending_) return;
                    activePlayerId_ = pid;
                    scheduleRefresh();
                });
            controlBtn->setEnabled(player.isAlive() && !player.endedTurn);
            controlBtn->setPosition({486.0f, y});
            menu->addChild(controlBtn);
        }
    }

    // Enemies section (right)
    addLabel(*uiLayer_, interactive ? "敌人（点击选择敌方目标）" : "敌人",
             16.0f, {584.0f, 734.0f}, {255, 178, 178}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    const auto& enemies = engine->enemies();
    for (std::size_t i = 0; i < enemies.size(); ++i) {
        const auto& enemy = enemies[i];
        const bool isTargeted = interactive && targetFor(TargetType::SingleEnemy) == enemy.id;

        std::ostringstream info;
        info << enemy.name << " (id=" << enemy.id << ")";
        if (!enemy.isAlive()) {
            info << " [已阵亡]";
        }
        if (isTargeted) {
            info << " [已选目标]";
        }
        info << "\n生命: " << enemy.hp << "/" << enemy.maxHp
             << "   护盾: " << enemy.block
             << "   状态: " << formatStatuses(enemy)
             << "\n意图: ";
        if (!enemy.isAlive()) {
            info << "无（已阵亡）";
        } else {
            info << enemy.intent.label;
            if (enemy.intent.primaryValue > 0) {
                if (enemy.intent.isAttack) {
                    const std::optional<ActorId> intentTarget =
                        enemy.intent.preferredTargetId != kInvalidActorId
                            ? std::optional<ActorId>(enemy.intent.preferredTargetId)
                            : std::nullopt;
                    const int previewDmg = engine->previewDamage(
                        enemy.id, intentTarget, enemy.intent.primaryValue, false);
                    info << " " << previewDmg;
                    if (previewDmg != enemy.intent.primaryValue) {
                        info << " (基础" << enemy.intent.primaryValue << ")";
                    }
                } else {
                    info << " (" << enemy.intent.primaryValue << ")";
                }
            }
            if (enemy.intent.preferredTargetId != kInvalidActorId) {
                if (const auto* dst = engine->findActor(enemy.intent.preferredTargetId)) {
                    info << " -> " << dst->name;
                }
            }
        }

        const float y = i == 0 ? 656.0f : 528.0f;
        const Color4F fill = !enemy.isAlive()
            ? Color4F{0.15f, 0.13f, 0.15f, 1.0f}
            : Color4F{0.24f, 0.13f, 0.16f, 1.0f};
        const Color4F border = isTargeted
            ? Color4F{0.56f, 1.0f, 0.20f, 1.0f}
            : Color4F{0.62f, 0.34f, 0.40f, 1.0f};

        auto* enemyBtn = makeTextButton(
            {548.0f, 114.0f}, fill, {0.34f, 0.18f, 0.22f, 1.0f}, border,
            info.str(), 16.0f,
            [this, eid = enemy.id](Ref*) {
                if (refreshPending_) return;
                selectedEnemyId_ = eid;
                focusedTeam_ = Team::Enemy;
                scheduleRefresh();
            },
            enemy.isAlive() ? Color3B{245, 232, 232} : Color3B{150, 145, 155},
            TextHAlignment::LEFT);
        enemyBtn->setEnabled(interactive && enemy.isAlive());
        enemyBtn->setPosition({858.0f, y});
        menu->addChild(enemyBtn);
    }

    // Feedback banner
    addLabel(*uiLayer_, lastFeedback_, 16.0f, {32.0f, 439.0f},
             lastFeedbackIsError_ ? Color3B{255, 200, 204} : Color3B{194, 248, 210},
             {0.0f, 0.5f}, TextHAlignment::LEFT);

    // Keep at least 12 screen pixels per log glyph. Show fewer single-line rows as space shrinks.
    const float scale = std::max(root_->getScale(), 0.01f);
    const float logFont = std::max(14.0f, 12.0f / scale);
    const float rowHeight = std::max(20.0f, logFont * 1.35f);
    addLabel(*uiLayer_, "最近战斗记录", 16.0f, {30.0f, 398.0f},
             {152, 184, 224}, {0.0f, 0.5f}, TextHAlignment::LEFT);
    const auto& log = engine->eventLog();
    const auto count = std::min(log.size(), static_cast<std::size_t>(160.0f / rowHeight));
    for (std::size_t row = 0; row < count; ++row) {
        const auto& event = log[log.size() - count + row];
        const float y = 386.0f - rowHeight * (static_cast<float>(row) + 0.5f);
        auto* line = addLabel(*uiLayer_, formatEventDisplay(event, *engine), logFont, {30.0f, y},
                              {208, 218, 235}, {0.0f, 0.5f}, TextHAlignment::LEFT);
        line->setDimensions(1090.0f, rowHeight);
        line->setOverflow(Label::Overflow::CLAMP);
        line->setVerticalAlignment(TextVAlignment::CENTER);
    }

    const auto* activePlayer = engine->findPlayer(activePlayerId_);
    std::ostringstream pileLine;
    if (interactive && activePlayer) {
        const auto targetName = [&](TargetType type) {
            const auto id = targetFor(type);
            const auto* actor = id ? engine->findActor(*id) : nullptr;
            return actor ? actor->name : std::string("无");
        };
        pileLine << "操作：" << activePlayer->name;
        if (strictTargetForwarding_) {
            pileLine << "  |  指定目标：" << targetName(TargetType::None);
        } else {
            pileLine << "  |  敌方：" << targetName(TargetType::SingleEnemy)
                     << "  友方：" << targetName(TargetType::SingleAlly);
        }
        pileLine << "  |  抽牌堆: " << activePlayer->deck.drawPile().size()
                 << "  手牌: " << activePlayer->deck.hand().size() << "/" << Deck::kMaxHandSize
                 << "  弃牌堆: " << activePlayer->deck.discardPile().size()
                 << "  量化堆: " << activePlayer->deck.exhaustPile().size();
    }
    addLabel(*uiLayer_, pileLine.str(), 15.0f, {20.0f, 202.0f},
             {214, 228, 248}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    if (interactive && activePlayer) {
        const auto& hand = activePlayer->deck.hand();
        if (hand.empty()) {
            addLabel(*uiLayer_, "（当前无手牌）", 20.0f, {470.0f, 102.0f}, {140, 152, 174});
        } else {
            constexpr float areaLeft = 20.0f;
            constexpr float areaWidth = 906.0f;
            const float gap = hand.size() > 6 ? 6.0f : 10.0f;
            const float maxCardWidth = 168.0f;
            const float countF = static_cast<float>(hand.size());
            const float cardW = std::min(maxCardWidth, (areaWidth - gap * (countF - 1.0f)) / countF);
            const float cardH = 156.0f;
            const float fontSize = hand.size() > 7 ? 12.0f : 14.0f;

            for (std::size_t i = 0; i < hand.size(); ++i) {
                const auto& card = hand[i];
                const int cost = card.effectiveCost();
                const bool affordable = activePlayer->energy >= cost;
                const TargetType tType = card.def ? card.def->target : TargetType::None;
                auto previewTarget = targetFor(tType);
                // Strict mode permits deliberately invalid commands, but a wrong-team
                // selection must never contribute its status modifiers to the preview.
                if (previewTarget && ((tType == TargetType::SingleEnemy && !engine->findEnemy(*previewTarget)) ||
                                      (tType == TargetType::SingleAlly && !engine->findPlayer(*previewTarget)))) {
                    previewTarget.reset();
                }
                const std::string dynamicDesc = card.def
                    ? formatCardDescription(*card.def, *engine, activePlayerId_, previewTarget)
                    : "";

                std::ostringstream cardText;
                cardText << "[" << (card.def && card.def->isXCost ? "X" : std::to_string(cost)) << "费] " << (card.def ? card.def->name : "?")
                         << "\n(" << toDisplayName(tType) << ")"
                         << "\n\n" << dynamicDesc;

                const Color4F fill = affordable
                    ? Color4F{0.16f, 0.25f, 0.42f, 1.0f}
                    : Color4F{0.18f, 0.16f, 0.20f, 1.0f};
                const Color4F border = affordable
                    ? Color4F{0.44f, 0.72f, 0.98f, 1.0f}
                    : Color4F{0.45f, 0.35f, 0.38f, 1.0f};

                const int roundSnap = engine->round();
                const ActorId playerSnap = activePlayerId_;
                auto* cardBtn = makeTextButton(
                    {cardW, cardH}, fill, {0.26f, 0.38f, 0.60f, 1.0f}, border,
                    cardText.str(), fontSize,
                    [this, uid = card.uid, tType, roundSnap, playerSnap](Ref*) {
                        onPlayCard(uid, tType, roundSnap, playerSnap);
                    });
                const float x = areaLeft + cardW * 0.5f + static_cast<float>(i) * (cardW + gap);
                cardBtn->setPosition({x, 102.0f});
                menu->addChild(cardBtn);
            }
        }
    }

    // Right control buttons
    const bool battleFinished =
        engine->phase() == BattlePhase::Victory || engine->phase() == BattlePhase::Defeat;
    if (adventureRun_ && battleFinished) {
        const bool won = engine->phase() == BattlePhase::Victory;
        const std::string continueText = !won
            ? "继续 -> 失败结算"
            : adventureRun_->isActiveNodeBoss()
                ? "继续 -> 胜利结算"
                : "继续 -> 选牌奖励";
        auto* continueBtn = makeTextButton(
            {186.0f, 60.0f},
            won ? Color4F{0.16f, 0.46f, 0.26f, 1.0f} : Color4F{0.48f, 0.16f, 0.20f, 1.0f},
            won ? Color4F{0.24f, 0.62f, 0.36f, 1.0f} : Color4F{0.64f, 0.24f, 0.28f, 1.0f},
            won ? Color4F{0.56f, 1.0f, 0.20f, 1.0f} : Color4F{0.96f, 0.42f, 0.48f, 1.0f},
            continueText,
            16.0f,
            [this](Ref*) { onContinueAdventure(); });
        continueBtn->setPosition({1039.0f, 150.0f});
        menu->addChild(continueBtn);
    } else if (interactive) {
        const int roundSnap = engine->round();
        const ActorId playerSnap = activePlayerId_;
        auto* endTurnBtn = makeTextButton(
            {186.0f, 60.0f},
            {0.48f, 0.22f, 0.16f, 1.0f},
            {0.64f, 0.30f, 0.20f, 1.0f},
            {0.96f, 0.58f, 0.34f, 1.0f},
            "结束回合",
            20.0f,
            [this, roundSnap, playerSnap](Ref* sender) {
                if (auto* item = dynamic_cast<MenuItem*>(sender)) {
                    item->setEnabled(false);
                }
                onEndTurn(roundSnap, playerSnap);
            });
        endTurnBtn->setPosition({1039.0f, 150.0f});
        menu->addChild(endTurnBtn);
    }

    if (!interactive) return;

    // Clearing is an explicit negative-test action; normal play always has living defaults.
    if (strictTargetForwarding_) {
        auto* clearTargetBtn = makeTextButton(
            {186.0f, 40.0f}, {0.20f, 0.22f, 0.30f, 1.0f}, {0.28f, 0.32f, 0.42f, 1.0f},
            {0.52f, 0.56f, 0.70f, 1.0f}, "清除指定目标", 15.0f, [this](Ref*) {
                if (refreshPending_) return;
                focusedTeam_.reset();
                scheduleRefresh();
            });
        clearTargetBtn->setPosition({1039.0f, 92.0f});
        menu->addChild(clearTargetBtn);
    }

    auto* strictBtn = makeTextButton(
        {186.0f, 40.0f},
        strictTargetForwarding_ ? Color4F{0.34f, 0.20f, 0.40f, 1.0f} : Color4F{0.16f, 0.18f, 0.24f, 1.0f},
        {0.44f, 0.28f, 0.52f, 1.0f},
        strictTargetForwarding_ ? Color4F{0.86f, 0.52f, 0.96f, 1.0f} : Color4F{0.42f, 0.46f, 0.58f, 1.0f},
        strictTargetForwarding_ ? "严格目标校验: 开" : "严格目标校验: 关",
        14.0f,
        [this](Ref*) {
            if (refreshPending_) return;
            strictTargetForwarding_ = !strictTargetForwarding_;
            scheduleRefresh();
        });
    strictBtn->setPosition({1039.0f, 44.0f});
    menu->addChild(strictBtn);
}

} // namespace spire
