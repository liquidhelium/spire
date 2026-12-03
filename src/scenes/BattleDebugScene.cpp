#include "scenes/BattleDebugScene.hpp"

#include "game/Action.hpp"
#include "game/BattleEvent.hpp"
#include "game/Combatant.hpp"
#include "scenes/CharacterSelectScene.hpp"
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
#include <utility>
#include <vector>

namespace spire {
namespace {

using namespace cocos2d;
using namespace spire::game;

constexpr float kLogicalWidth = 1152.0f;
constexpr float kLogicalHeight = 819.0f;

class ReactiveBruteAI final : public IEnemyAI {
public:
    EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override {
        ActorId targetId = kInvalidActorId;
        for (const auto& player : engine.players()) {
            if (player.isAlive()) {
                targetId = player.id;
                break;
            }
        }
        if (self.hp * 2 <= self.maxHp) {
            return EnemyIntent{"Enraged Smash", 12, true, targetId};
        }
        return EnemyIntent{"Light Poke", 5, true, targetId};
    }

    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override {
        ActorId targetId = intent.preferredTargetId;
        const auto* preferred = engine.findPlayer(targetId);
        if (!preferred || !preferred->isAlive()) {
            targetId = kInvalidActorId;
            for (const auto& player : engine.players()) {
                if (player.isAlive()) {
                    targetId = player.id;
                    break;
                }
            }
        }
        if (targetId != kInvalidActorId && intent.primaryValue > 0) {
            engine.enqueueBottom(std::make_unique<DamageAction>(self.id, targetId, intent.primaryValue, false));
        }
    }

    bool refreshIntentOnStateChange(const BattleEngine&,
                                    const EnemyState& self,
                                    EnemyIntent& intent) override {
        if (self.hp * 2 <= self.maxHp && intent.label != "Enraged Smash") {
            intent.label = "Enraged Smash";
            intent.primaryValue = 12;
            return true;
        }
        return false;
    }
};

CardRegistry buildDebugRegistry() {
    CardRegistry registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "poison_dart",
        .name = "Poison Dart",
        .description = "Apply 4 Poison.",
        .type = CardType::Skill,
        .target = TargetType::SingleEnemy,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<ApplyStatusEffect>(StatusType::Poison, 4, EffectTarget::CardTarget)},
    });
    registry.registerCard(CardDef{
        .id = "draw_three",
        .name = "Skim",
        .description = "Draw 3 cards.",
        .type = CardType::Skill,
        .target = TargetType::None,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<DrawCardEffect>(3)},
    });
    registry.registerCard(CardDef{
        .id = "barricade_stance",
        .name = "Barricade",
        .description = "Retain Block + 5 Block. Exhaust.",
        .type = CardType::Power,
        .target = TargetType::Self,
        .cost = 1,
        .exhausts = true,
        .effects = {
            std::make_shared<ApplyStatusEffect>(StatusType::RetainBlock, 1, EffectTarget::Self),
            std::make_shared<GainBlockEffect>(5, EffectTarget::Self),
        },
    });
    registry.registerCard(CardDef{
        .id = "ally_shield",
        .name = "Cover",
        .description = "Give an ally 6 Block.",
        .type = CardType::Skill,
        .target = TargetType::SingleAlly,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<GainBlockEffect>(6, EffectTarget::CardTarget)},
    });
    return registry;
}

std::vector<std::string> buildStarterDeck(CharacterPreset preset, bool extended) {
    if (!extended) {
        return {"strike", "strike", "strike", "strike", "strike",
                "defend", "defend", "defend", "defend", "defend"};
    }
    if (preset == CharacterPreset::Vanguard) {
        return {"strike", "strike", "strike", "strike",
                "defend", "defend", "defend", "defend",
                "barricade_stance", "ally_shield"};
    }
    return {"strike", "strike", "strike", "strike",
            "defend", "defend", "defend", "defend",
            "poison_dart", "draw_three"};
}

std::string formatStatuses(const Actor& actor) {
    if (actor.statuses.empty()) {
        return "None";
    }
    std::ostringstream oss;
    for (std::size_t i = 0; i < actor.statuses.size(); ++i) {
        if (i > 0) {
            oss << ", ";
        }
        oss << toString(actor.statuses[i].type) << "(" << actor.statuses[i].stacks << ")";
    }
    return oss.str();
}

Label* addLabel(Node& parent, const std::string& text, float size, Vec2 pos,
                Color3B color = {235, 239, 248}, Vec2 anchor = {0.5f, 0.5f},
                TextHAlignment align = TextHAlignment::CENTER) {
    auto* label = Label::createWithSystemFont(text, "Segoe UI", size);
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

    auto* label = Label::createWithSystemFont(text, "Segoe UI", fontSize);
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

bool BattleDebugScene::initWithConfig(DebugBattleConfig config) {
    if (!Scene::init()) {
        return false;
    }
    config_ = std::move(config);
    if (config_.characters.empty()) {
        config_.characters.push_back(CharacterPreset::Vanguard);
    }
    registry_ = buildDebugRegistry();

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

    startNewBattle();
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
    root_->setScale(scale);
    root_->setPosition({canvas.width * 0.5f, canvas.height * 0.5f});
}

void BattleDebugScene::startNewBattle() {
    engine_ = std::make_unique<BattleEngine>(registry_, config_.seed);

    for (std::size_t i = 0; i < config_.characters.size(); ++i) {
        const CharacterPreset preset = config_.characters[i];
        std::ostringstream name;
        name << "P" << (i + 1) << " " << characterName(preset);
        engine_->addPlayer(PlayerSetup{
            .name = name.str(),
            .maxHp = characterMaxHp(preset),
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = buildStarterDeck(preset, config_.useExtendedDeck),
            .passive = nullptr,
            .relics = {},
        });
    }

    const ActorId e1 = engine_->addEnemy(EnemySetup{
        .name = "Cultist",
        .maxHp = 30,
        .ai = std::make_unique<BasicAttackEnemyAI>(7),
    });
    engine_->addEnemy(EnemySetup{
        .name = "Enraging Brute",
        .maxHp = 24,
        .ai = std::make_unique<ReactiveBruteAI>(),
    });

    const CommandResult startRes = engine_->startBattle();
    activePlayerId_ = engine_->players().empty() ? kInvalidActorId : engine_->players().front().id;
    selectedTargetId_ = e1;
    lastFeedbackIsError_ = !startRes.ok;
    lastFeedback_ = startRes.ok
        ? "Battle started. Click an enemy to target, click a card to play, or try invalid moves to inspect debug checks."
        : startRes.debugMessage;

    refresh();
}

void BattleDebugScene::scheduleRefresh() {
    scheduleOnce([this](float) { refresh(); }, 0.0f, "battle_debug_refresh");
}

void BattleDebugScene::ensureValidActivePlayer() {
    if (!engine_ || engine_->players().empty()) {
        activePlayerId_ = kInvalidActorId;
        return;
    }
    const auto* current = engine_->findPlayer(activePlayerId_);
    if (current && current->isAlive() && !current->endedTurn) {
        return;
    }
    for (const auto& player : engine_->players()) {
        if (player.isAlive() && !player.endedTurn) {
            activePlayerId_ = player.id;
            return;
        }
    }
    if (!current) {
        activePlayerId_ = engine_->players().front().id;
    }
}

void BattleDebugScene::onPlayCard(CardInstanceId cardUid, TargetType targetType) {
    if (!engine_) {
        return;
    }
    std::optional<ActorId> targetToSend = selectedTargetId_;
    if (!strictTargetForwarding_ && !requiresExplicitTarget(targetType)) {
        targetToSend = std::nullopt;
    }

    const CommandResult res = engine_->submitPlayCard(PlayCardCommand{
        .playerId = activePlayerId_,
        .cardUid = cardUid,
        .targetId = targetToSend,
    });
    if (res.ok) {
        lastFeedbackIsError_ = false;
        std::ostringstream oss;
        oss << "OK (" << res.events.size() << " events emitted)";
        lastFeedback_ = oss.str();
    } else {
        lastFeedbackIsError_ = true;
        std::ostringstream oss;
        oss << "[REJECTED: " << toString(res.error) << "] " << res.debugMessage;
        lastFeedback_ = oss.str();
    }
    ensureValidActivePlayer();
    scheduleRefresh();
}

void BattleDebugScene::onEndTurn() {
    if (!engine_) {
        return;
    }
    const CommandResult res = engine_->submitEndTurn(EndTurnCommand{activePlayerId_});
    if (res.ok) {
        lastFeedbackIsError_ = false;
        std::ostringstream oss;
        oss << "EndTurn OK (" << res.events.size() << " events emitted)";
        lastFeedback_ = oss.str();
    } else {
        lastFeedbackIsError_ = true;
        std::ostringstream oss;
        oss << "[REJECTED: " << toString(res.error) << "] " << res.debugMessage;
        lastFeedback_ = oss.str();
    }
    ensureValidActivePlayer();
    scheduleRefresh();
}

void BattleDebugScene::refresh() {
    uiLayer_->removeAllChildren();
    if (!engine_) {
        return;
    }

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
    header << "Round " << engine_->round()
           << "  |  Phase: " << toString(engine_->phase())
           << "  |  Seed: " << config_.seed
           << "  |  Mode: " << (config_.mode == BattleMode::Solo ? "1P" : "2P")
           << "  |  Deck: " << (config_.useExtendedDeck ? "Extended" : "Basic");
    addLabel(*uiLayer_, header.str(), 18.0f, {20.0f, 788.0f}, {226, 236, 250},
             {0.0f, 0.5f}, TextHAlignment::LEFT);

    auto* toggleDeckBtn = makeTextButton(
        {116.0f, 38.0f},
        {0.18f, 0.24f, 0.38f, 1.0f},
        {0.26f, 0.34f, 0.52f, 1.0f},
        {0.48f, 0.62f, 0.88f, 1.0f},
        config_.useExtendedDeck ? "Deck: Ext" : "Deck: Basic",
        15.0f,
        [this](Ref*) {
            config_.useExtendedDeck = !config_.useExtendedDeck;
            ++config_.seed;
            scheduleOnce([this](float) { startNewBattle(); }, 0.0f, "battle_debug_restart");
        });
    toggleDeckBtn->setPosition({708.0f, 788.0f});
    menu->addChild(toggleDeckBtn);

    auto* resetBtn = makeTextButton(
        {96.0f, 38.0f},
        {0.22f, 0.28f, 0.22f, 1.0f},
        {0.30f, 0.40f, 0.30f, 1.0f},
        {0.45f, 0.78f, 0.50f, 1.0f},
        "Reset",
        15.0f,
        [this](Ref*) {
            ++config_.seed;
            scheduleOnce([this](float) { startNewBattle(); }, 0.0f, "battle_debug_restart");
        });
    resetBtn->setPosition({822.0f, 788.0f});
    menu->addChild(resetBtn);

    auto* charBtn = makeTextButton(
        {112.0f, 38.0f},
        {0.22f, 0.23f, 0.32f, 1.0f},
        {0.32f, 0.34f, 0.46f, 1.0f},
        {0.55f, 0.58f, 0.72f, 1.0f},
        "Char Select",
        15.0f,
        [mode = config_.mode](Ref*) {
            if (auto* next = CharacterSelectScene::create(mode)) {
                Director::getInstance()->replaceScene(next);
            }
        });
    charBtn->setPosition({934.0f, 788.0f});
    menu->addChild(charBtn);

    auto* mainMenuBtn = makeTextButton(
        {112.0f, 38.0f},
        {0.25f, 0.20f, 0.24f, 1.0f},
        {0.36f, 0.28f, 0.34f, 1.0f},
        {0.68f, 0.50f, 0.58f, 1.0f},
        "Main Menu",
        15.0f,
        [](Ref*) {
            if (auto* next = MainMenuScene::create()) {
                Director::getInstance()->replaceScene(next);
            }
        });
    mainMenuBtn->setPosition({1056.0f, 788.0f});
    menu->addChild(mainMenuBtn);

    // Players section (left)
    addLabel(*uiLayer_, "PLAYERS (click box to target)", 16.0f, {20.0f, 734.0f},
             {152, 212, 240}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    const auto& players = engine_->players();
    const bool isCoop = players.size() > 1;
    for (std::size_t i = 0; i < players.size(); ++i) {
        const auto& player = players[i];
        const bool isActive = player.id == activePlayerId_;
        const bool isTargeted = selectedTargetId_.has_value() && *selectedTargetId_ == player.id;

        std::ostringstream info;
        info << player.name << " (id=" << player.id << ")";
        if (!player.isAlive()) {
            info << " [DEAD]";
        } else if (player.endedTurn) {
            info << " [ENDED]";
        } else if (isActive) {
            info << " [ACTIVE]";
        }
        if (isTargeted) {
            info << " [TARGET]";
        }
        info << "\nHP: " << player.hp << "/" << player.maxHp
             << "   Block: " << player.block
             << "   Energy: " << player.energy << "/" << player.maxEnergy
             << "\nStatuses: " << formatStatuses(player);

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
                selectedTargetId_ = pid;
                scheduleRefresh();
            },
            {235, 240, 248}, TextHAlignment::LEFT);
        playerBtn->setPosition({x, y});
        menu->addChild(playerBtn);

        if (isCoop) {
            auto* controlBtn = makeTextButton(
                {96.0f, h},
                isActive ? Color4F{0.18f, 0.42f, 0.24f, 1.0f} : Color4F{0.18f, 0.20f, 0.28f, 1.0f},
                {0.26f, 0.52f, 0.34f, 1.0f},
                isActive ? Color4F{0.56f, 1.0f, 0.20f, 1.0f} : Color4F{0.44f, 0.50f, 0.64f, 1.0f},
                isActive ? "Acting" : "Control",
                15.0f,
                [this, pid = player.id](Ref*) {
                    activePlayerId_ = pid;
                    scheduleRefresh();
                });
            controlBtn->setPosition({486.0f, y});
            menu->addChild(controlBtn);
        }
    }

    // Enemies section (right)
    addLabel(*uiLayer_, "ENEMIES (click to select target; dead enemies stay clickable for debug)",
             16.0f, {584.0f, 734.0f}, {255, 178, 178}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    const auto& enemies = engine_->enemies();
    for (std::size_t i = 0; i < enemies.size(); ++i) {
        const auto& enemy = enemies[i];
        const bool isTargeted = selectedTargetId_.has_value() && *selectedTargetId_ == enemy.id;

        std::ostringstream info;
        info << enemy.name << " (id=" << enemy.id << ")";
        if (!enemy.isAlive()) {
            info << " [DEAD]";
        }
        if (isTargeted) {
            info << " [TARGET]";
        }
        info << "\nHP: " << enemy.hp << "/" << enemy.maxHp
             << "   Block: " << enemy.block
             << "   Statuses: " << formatStatuses(enemy)
             << "\nIntent: ";
        if (!enemy.isAlive()) {
            info << "None (Dead)";
        } else {
            info << enemy.intent.label;
            if (enemy.intent.primaryValue > 0) {
                info << " (" << enemy.intent.primaryValue << ")";
            }
            if (enemy.intent.preferredTargetId != kInvalidActorId) {
                info << " -> id=" << enemy.intent.preferredTargetId;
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
                selectedTargetId_ = eid;
                scheduleRefresh();
            },
            enemy.isAlive() ? Color3B{245, 232, 232} : Color3B{150, 145, 155},
            TextHAlignment::LEFT);
        enemyBtn->setPosition({858.0f, y});
        menu->addChild(enemyBtn);
    }

    // Feedback banner
    addLabel(*uiLayer_, lastFeedback_, 16.0f, {32.0f, 439.0f},
             lastFeedbackIsError_ ? Color3B{255, 200, 204} : Color3B{194, 248, 210},
             {0.0f, 0.5f}, TextHAlignment::LEFT);

    // Event log (latest 8)
    addLabel(*uiLayer_, "EVENT STREAM LOG (latest 8):", 14.0f, {30.0f, 398.0f},
             {152, 184, 224}, {0.0f, 0.5f}, TextHAlignment::LEFT);
    const auto& log = engine_->eventLog();
    constexpr std::size_t kMaxLines = 8;
    const std::size_t startIdx = log.size() > kMaxLines ? log.size() - kMaxLines : 0;
    for (std::size_t idx = startIdx; idx < log.size(); ++idx) {
        const float y = 376.0f - static_cast<float>(idx - startIdx) * 20.0f;
        addLabel(*uiLayer_, formatEvent(log[idx]), 13.0f, {30.0f, y},
                 {208, 218, 235}, {0.0f, 0.5f}, TextHAlignment::LEFT);
    }

    // Active player hand & pile summary
    const auto* activePlayer = engine_->findPlayer(activePlayerId_);
    std::ostringstream pileLine;
    if (activePlayer) {
        pileLine << "Acting: " << activePlayer->name
                 << " (Energy " << activePlayer->energy << "/" << activePlayer->maxEnergy << ")"
                 << "  |  Selected Target: ";
        if (selectedTargetId_.has_value()) {
            if (const auto* targetActor = engine_->findActor(*selectedTargetId_)) {
                pileLine << targetActor->name << " (id=" << targetActor->id << ")";
            } else {
                pileLine << "id=" << *selectedTargetId_;
            }
        } else {
            pileLine << "None";
        }
        pileLine << "  |  Draw: " << activePlayer->deck.drawPile().size()
                 << "  Hand: " << activePlayer->deck.hand().size() << "/" << Deck::kMaxHandSize
                 << "  Discard: " << activePlayer->deck.discardPile().size()
                 << "  Exhaust: " << activePlayer->deck.exhaustPile().size();
    }
    addLabel(*uiLayer_, pileLine.str(), 15.0f, {20.0f, 202.0f},
             {214, 228, 248}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    if (activePlayer) {
        const auto& hand = activePlayer->deck.hand();
        if (hand.empty()) {
            addLabel(*uiLayer_, "(Hand is empty)", 20.0f, {470.0f, 102.0f}, {140, 152, 174});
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
                std::ostringstream cardText;
                cardText << "[" << cost << "] " << (card.def ? card.def->name : "?")
                         << "\n(" << (card.def ? toString(card.def->target) : "None") << ")"
                         << "\n\n" << (card.def ? card.def->description : "");

                const Color4F fill = affordable
                    ? Color4F{0.16f, 0.25f, 0.42f, 1.0f}
                    : Color4F{0.18f, 0.16f, 0.20f, 1.0f};
                const Color4F border = affordable
                    ? Color4F{0.44f, 0.72f, 0.98f, 1.0f}
                    : Color4F{0.45f, 0.35f, 0.38f, 1.0f};

                const TargetType tType = card.def ? card.def->target : TargetType::None;
                auto* cardBtn = makeTextButton(
                    {cardW, cardH}, fill, {0.26f, 0.38f, 0.60f, 1.0f}, border,
                    cardText.str(), fontSize,
                    [this, uid = card.uid, tType](Ref*) { onPlayCard(uid, tType); });
                const float x = areaLeft + cardW * 0.5f + static_cast<float>(i) * (cardW + gap);
                cardBtn->setPosition({x, 102.0f});
                menu->addChild(cardBtn);
            }
        }
    }

    // Right control buttons
    auto* endTurnBtn = makeTextButton(
        {186.0f, 60.0f},
        {0.48f, 0.22f, 0.16f, 1.0f},
        {0.64f, 0.30f, 0.20f, 1.0f},
        {0.96f, 0.58f, 0.34f, 1.0f},
        "End Turn",
        20.0f,
        [this](Ref*) { onEndTurn(); });
    endTurnBtn->setPosition({1039.0f, 150.0f});
    menu->addChild(endTurnBtn);

    auto* clearTargetBtn = makeTextButton(
        {186.0f, 40.0f},
        {0.20f, 0.22f, 0.30f, 1.0f},
        {0.28f, 0.32f, 0.42f, 1.0f},
        {0.52f, 0.56f, 0.70f, 1.0f},
        "Clear Target",
        15.0f,
        [this](Ref*) {
            selectedTargetId_ = std::nullopt;
            scheduleRefresh();
        });
    clearTargetBtn->setPosition({1039.0f, 92.0f});
    menu->addChild(clearTargetBtn);

    auto* strictBtn = makeTextButton(
        {186.0f, 40.0f},
        strictTargetForwarding_ ? Color4F{0.34f, 0.20f, 0.40f, 1.0f} : Color4F{0.16f, 0.18f, 0.24f, 1.0f},
        {0.44f, 0.28f, 0.52f, 1.0f},
        strictTargetForwarding_ ? Color4F{0.86f, 0.52f, 0.96f, 1.0f} : Color4F{0.42f, 0.46f, 0.58f, 1.0f},
        strictTargetForwarding_ ? "Strict Target: ON" : "Strict Target: OFF",
        14.0f,
        [this](Ref*) {
            strictTargetForwarding_ = !strictTargetForwarding_;
            scheduleRefresh();
        });
    strictBtn->setPosition({1039.0f, 44.0f});
    menu->addChild(strictBtn);
}

} // namespace spire
