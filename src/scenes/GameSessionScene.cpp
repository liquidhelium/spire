#include "scenes/GameSessionScene.hpp"
#include "scenes/HandView.hpp"
#include "scenes/MainMenuScene.hpp"

#include "2d/CCAction.h"
#include "2d/CCActionEase.h"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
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
#include <cmath>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;
using session::CardView;
constexpr float kWidth = 1152.0f, kHeight = 819.0f;

Label* label(Node& parent, const std::string& text, float size, Vec2 pos, Vec2 anchor = {0.5f, 0.5f}) {
    auto* node = Label::createWithSystemFont(text, "Microsoft YaHei", size);
    node->setAnchorPoint(anchor); node->setPosition(pos); node->setTextColor(Color4B(235, 239, 248, 255));
    node->setHorizontalAlignment(TextHAlignment::CENTER); parent.addChild(node); return node;
}
Node* face(Size size, Color4F fill, Color4F border, const std::string& text, float fontSize) {
    auto* node = DrawNode::create(); node->setContentSize(size);
    node->drawSolidRect({}, size, fill); node->drawRect({}, size, border);
    auto* textNode = label(*node, text, fontSize, {size.width / 2, size.height / 2});
    textNode->setDimensions(size.width - 16, size.height - 10); textNode->setVerticalAlignment(TextVAlignment::CENTER);
    return node;
}
MenuItemSprite* button(Size size, const std::string& text, float fontSize, const ccMenuCallback& callback,
                       bool enabled = true, Color4F fill = {0.10f, 0.16f, 0.27f, 0.94f}) {
    auto* item = MenuItemSprite::create(face(size, fill, {0.42f, 0.65f, 0.96f, 1}, text, fontSize),
        face(size, {0.23f, 0.36f, 0.58f, 0.96f}, {0.68f, 0.82f, 1, 1}, text, fontSize), nullptr, callback);
    item->setEnabled(enabled); if (!enabled) item->setOpacity(125); return item;
}
std::string cardText(const CardView& card) {
    return card.name + "\n" + (card.isXCost ? "X" : std::to_string(card.cost)) + " 费\n" + card.description;
}
void fit(Sprite* sprite, Size size) {
    if (!sprite) return;
    const auto original = sprite->getContentSize();
    if (original.width > 0 && original.height > 0)
        sprite->setScale(std::min(size.width / original.width, size.height / original.height));
}
Sprite* artwork(Node& parent, const std::string& path, Vec2 position, Size size) {
    auto* sprite = Sprite::create(path); if (!sprite) return nullptr;
    fit(sprite, size); sprite->setPosition(position); parent.addChild(sprite); return sprite;
}
MenuItem* cardButton(const CardView& card, Size size, const ccMenuCallback& callback, bool enabled = true) {
    auto* sprite = Sprite::create(card.artPath);
    if (!sprite) return button(size, cardText(card), 16, callback, enabled);
    sprite->getTexture()->setAntiAliasTexParameters();
    auto* item = MenuItem::create(callback); item->setContentSize(size); item->setEnabled(enabled);
    fit(sprite, size); sprite->setPosition({size.width / 2, size.height / 2});
    if (!enabled) sprite->setOpacity(110);
    item->addChild(sprite); return item;
}
float actorX(std::size_t index, std::size_t count, bool enemy) {
    const float left = count <= 1 ? 250.0f
        : 135.0f + static_cast<float>(index) * (270.0f / static_cast<float>(count - 1));
    return enemy ? kWidth - left : left;
}
void healthBar(Node& parent, Vec2 position, int hp, int maxHp) {
    constexpr float width = 210.0f, height = 20.0f;
    auto* bar = DrawNode::create(); bar->setPosition(position); parent.addChild(bar);
    bar->drawSolidRect({-width / 2, -height / 2}, {width / 2, height / 2}, {0.08f, 0.09f, 0.12f, 0.95f});
    const float ratio = maxHp > 0 ? std::clamp(static_cast<float>(hp) / maxHp, 0.0f, 1.0f) : 0.0f;
    bar->drawSolidRect({-width / 2 + 2, -height / 2 + 2}, {-width / 2 + 2 + (width - 4) * ratio, height / 2 - 2}, {0.82f, 0.16f, 0.19f, 1});
    bar->drawRect({-width / 2, -height / 2}, {width / 2, height / 2}, {0.92f, 0.52f, 0.48f, 1});
    label(*bar, std::to_string(hp) + " / " + std::to_string(maxHp), 15, Vec2::ZERO);
}
void leftEnergy(Node& parent, int energy, int maxEnergy) {
    auto* orb = DrawNode::create(); orb->setPosition({65, 410}); parent.addChild(orb);
    orb->drawSolidCircle(Vec2::ZERO, 48, 0, 48, {0.18f, 0.55f, 0.82f, 1});
    orb->drawSolidCircle(Vec2::ZERO, 42, 0, 48, {0.06f, 0.12f, 0.22f, 1});
    label(*orb, std::to_string(energy), 34, {0, 8});
    label(*orb, "/ " + std::to_string(maxEnergy), 16, {0, -19});
    label(parent, "能量", 18, {65, 480});
}
std::string characterPath(game::CharacterId character) {
    return character == game::CharacterId::BigFatFish ? "characters/big_fat_fish/" : "characters/small_fat_fish/";
}
}

GameSessionScene* GameSessionScene::create(std::shared_ptr<session::IGameSession> session, session::SessionFactory sessions) {
    auto* scene = new (std::nothrow) GameSessionScene();
    if (scene) scene->sessions_ = std::move(sessions);
    if (scene && scene->sessions_ && scene->initWithSession(std::move(session))) { scene->autorelease(); return scene; }
    delete scene; return nullptr;
}

bool GameSessionScene::initWithSession(std::shared_ptr<session::IGameSession> session) {
    if (!Scene::init() || !session) return false;
    session_ = std::move(session); snapshot_ = session_->snapshot();
    background_ = LayerColor::create({8, 11, 19, 255}); root_ = Node::create(); content_ = Node::create(); hand_ = HandView::create();
    if (!background_ || !root_ || !content_ || !hand_) return false;
    root_->addChild(content_); root_->addChild(hand_, 10);
    root_->setAnchorPoint({0.5f, 0.5f}); root_->setContentSize({kWidth, kHeight});
    addChild(background_); addChild(root_);
    hand_->setHandlers([this](Vec2 point, game::TargetType type) { return resolveDropTarget(point, type); },
        [this](std::optional<game::ActorId> target) { return targetPosition(target); },
        [this](const CardView& card, std::optional<game::ActorId> target) { completeCardPlay(card, target); });
    if (!snapshot_.controlledPlayers.empty()) activePlayerId_ = snapshot_.controlledPlayers.front();
    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }), this);
    scheduleUpdate(); refresh(); return true;
}

void GameSessionScene::onEnter() { Scene::onEnter(); layout(); }
void GameSessionScene::layout() {
    const auto frame = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(frame.width / kWidth, frame.height / kHeight);
    background_->setContentSize(frame); root_->setScale(scale); root_->setPosition(frame / 2);
}
void GameSessionScene::update(float) {
    bool changed = false;
    for (const auto& update : session_->drainUpdates()) { snapshot_ = update.snapshot; changed = true; }
    if (changed) refresh();
    updateTargetGlow();
}
void GameSessionScene::submit(session::Request request) {
    if (submitting_) return;
    submitting_ = true;
    const game::ActorId player = snapshot_.mode == session::GameMode::SoloAdventure ? 1 : activePlayerId_;
    session_->submit({nextRequestId_++, nextSequence_++, snapshot_.scopeId, player}, std::move(request));
    submitting_ = false; update(0);
}
void GameSessionScene::selectPlayer(game::ActorId id) { activePlayerId_ = id; refresh(); }

std::optional<game::ActorId> GameSessionScene::resolveDropTarget(Vec2 point, game::TargetType type) const {
    if (point.y < 180.0f) return std::nullopt;
    if (type == game::TargetType::Self) return activePlayerId_;
    game::ActorId result = game::kInvalidActorId; float nearest = kWidth + 1.0f;
    if (type == game::TargetType::SingleEnemy) {
        for (const auto& [id, position] : enemyPositions_) {
            const auto* enemy = session::findEnemy(snapshot_, id); if (!enemy || !enemy->alive()) continue;
            const float distance = std::abs(point.x - position.x);
            if (distance < nearest) { nearest = distance; result = id; }
        }
    } else if (type == game::TargetType::SingleAlly) {
        for (const auto id : snapshot_.controlledPlayers) {
            const auto actor = actorSprites_.find(id); if (actor == actorSprites_.end()) continue;
            const float distance = std::abs(point.x - actor->second->getPositionX());
            if (distance < nearest) { nearest = distance; result = id; }
        }
    }
    return result == game::kInvalidActorId ? std::nullopt : std::optional<game::ActorId>(result);
}
Vec2 GameSessionScene::targetPosition(std::optional<game::ActorId> target) const {
    if (target) if (const auto actor = actorSprites_.find(*target); actor != actorSprites_.end()) return actor->second->getPosition();
    return {kWidth / 2, 470};
}

void GameSessionScene::updateTargetGlow() {
    const auto selected = hand_->selectedTarget();
    const auto id = selected.value_or(game::kInvalidActorId);
    if (id == glowTargetId_ && (id == game::kInvalidActorId || targetGlow_)) {
        if (targetGlow_) { const auto actor = actorSprites_.find(id); if (actor != actorSprites_.end()) targetGlow_->setPosition(actor->second->getPosition()); }
        return;
    }
    if (targetGlow_) targetGlow_->removeFromParent();
    targetGlow_ = nullptr; glowTargetId_ = id;
    if (id == game::kInvalidActorId) return;
    const auto actor = actorSprites_.find(id);
    if (actor == actorSprites_.end()) return;
    auto* glow = Node::create(); glow->setPosition(actor->second->getPosition()); content_->addChild(glow, 0); targetGlow_ = glow;
    actor->second->setLocalZOrder(1);
    for (const auto& [distance, opacity] : {std::pair<float, int>{3.0f, 150}, {6.0f, 60}}) {
        for (int direction = 0; direction < 8; ++direction) {
            const float angle = static_cast<float>(direction) * 3.14159265f / 4.0f;
            auto* halo = Sprite::createWithTexture(actor->second->getTexture());
            halo->setTextureRect(actor->second->getTextureRect()); halo->setColor({255, 215, 70});
            halo->setPosition({std::cos(angle) * distance, std::sin(angle) * distance});
            halo->setOpacity(static_cast<GLubyte>(opacity)); halo->setBlendFunc(BlendFunc::ALPHA_PREMULTIPLIED);
            halo->setScale(actor->second->getScale()); glow->addChild(halo);
        }
    }
}

void GameSessionScene::completeCardPlay(const CardView& card, std::optional<game::ActorId> target) {
    std::unordered_map<game::ActorId, int> previousHp;
    for (std::size_t i = 0; i < snapshot_.battlePlayers.size(); ++i) previousHp[snapshot_.battlePlayers[i].id] = snapshot_.hp[i];
    for (const auto& enemy : snapshot_.enemies) previousHp[enemy.id] = enemy.hp;
    const auto requestTarget = card.target == game::TargetType::Self ? std::nullopt : target;
    submit(session::PlayCard{card.uid, requestTarget}); animateCardEffect(card, previousHp);
}
void GameSessionScene::animateCardEffect(const CardView& card, const std::unordered_map<game::ActorId, int>& previousHp) {
    for (const auto& [id, sprite] : actorSprites_) {
        int hp = 0; bool enemy = false;
        if (const auto* view = session::findEnemy(snapshot_, id)) { hp = view->hp; enemy = true; }
        else {
            for (std::size_t i = 0; i < snapshot_.battlePlayers.size(); ++i)
                if (snapshot_.battlePlayers[i].id == id) { hp = snapshot_.hp[i]; break; }
        }
        const auto before = previousHp.find(id);
        const bool damaged = before != previousHp.end() && hp < before->second;
        const bool addressed = (card.target == game::TargetType::Self && id == activePlayerId_)
            || (enemy && card.target == game::TargetType::AllEnemies)
            || (!enemy && card.target == game::TargetType::AllAllies);
        if (!damaged && !addressed) continue;
        Color3B color = damaged ? Color3B{255, 100, 95}
            : card.type == game::CardType::Power ? Color3B{255, 215, 110}
            : card.type == game::CardType::Attack ? Color3B{255, 255, 255}
            : enemy ? Color3B{205, 155, 255} : Color3B{110, 235, 205};
        sprite->runAction(Sequence::create(TintTo::create(0.07f, color.r, color.g, color.b), TintTo::create(0.18f, 255, 255, 255), nullptr));
    }
}

void GameSessionScene::refresh() {
    snapshot_ = session_->snapshot(); content_->removeAllChildren(); enemyPositions_.clear(); actorSprites_.clear();
    targetGlow_ = nullptr; glowTargetId_ = game::kInvalidActorId;
    root_->removeChildByName("screen-art"); root_->removeChildByName("screen-shade");
    std::string background = "backgrounds/bg_ui_command.png";
    if (snapshot_.phase == game::RunPhase::ChoosingNode) background = "backgrounds/bg_map_act1.png";
    else if (snapshot_.phase == game::RunPhase::InBattle) background = "backgrounds/bg_battle_normal.png";
    if (auto* sprite = Sprite::create(background)) {
        const auto size = sprite->getContentSize(); sprite->setScale(std::max(kWidth / size.width, kHeight / size.height));
        sprite->setPosition({kWidth / 2, kHeight / 2}); sprite->setName("screen-art"); root_->addChild(sprite, -2);
    }
    root_->addChild(LayerColor::create({5, 8, 16, 85}, kWidth, kHeight), -1);
    auto* menu = Menu::create(); menu->setPosition(Vec2::ZERO); content_->addChild(menu);
    label(*content_, "SPIRE · " + std::to_string(snapshot_.seed), 20, {576, 790});
    auto* home = button({130, 42}, "主菜单", 16, [this](Ref*) {
        session_->disconnect(); if (auto* scene = MainMenuScene::create(sessions_)) Director::getInstance()->replaceScene(scene);
    });
    home->setPosition({1065, 780}); menu->addChild(home);
    switch (snapshot_.phase) {
    case game::RunPhase::ChoosingNode: renderMap(); break;
    case game::RunPhase::InBattle: renderBattle(); break;
    case game::RunPhase::ChoosingReward: renderReward(); break;
    case game::RunPhase::Victory: case game::RunPhase::Defeat: renderResult(); break;
    }
    if (snapshot_.phase != game::RunPhase::InBattle) { hand_->reset(); hand_->setVisible(false); return; }
    hand_->setVisible(!snapshot_.selection.has_value()); hand_->setDefaults(targetId_, activePlayerId_);
    std::vector<CardView> hand;
    if (!snapshot_.selection) std::copy_if(snapshot_.hand.begin(), snapshot_.hand.end(), std::back_inserter(hand),
        [this](const auto& card) { return card.ownerId == activePlayerId_; });
    hand_->setCards(std::move(hand), snapshot_.battlePhase == game::BattlePhase::PlayerTurn);
}

void GameSessionScene::renderMap() {
    label(*content_, snapshot_.heroName + "  HP " + std::to_string(snapshot_.heroHp) + "/" + std::to_string(snapshot_.heroMaxHp), 26, {576, 730});
    auto* menu = static_cast<Menu*>(content_->getChildren().at(0));
    for (const auto& node : snapshot_.mapNodes) {
        const float x = 180.0f + static_cast<float>(node.row) * 390.0f;
        const float y = 430.0f + (node.col == 0 ? 120.0f : -120.0f);
        auto* item = button({250, 130}, node.title + "\n" + node.subtitle, 22,
            [this, id = node.id](Ref*) { submit(session::EnterNode{id}); }, node.available);
        item->setPosition({x, y}); menu->addChild(item);
        if (node.completed) label(*content_, "已完成", 18, {x, y - 88});
    }
    label(*content_, "牌组 " + std::to_string(snapshot_.players.empty() ? 0 : snapshot_.players.front().deckIds.size())
        + " 张 · 已完成节点 " + std::to_string(snapshot_.completedNodes), 20, {576, 120});
}

void GameSessionScene::renderBattle() {
    auto* menu = static_cast<Menu*>(content_->getChildren().at(0));
    for (std::size_t i = 0; i < snapshot_.battlePlayers.size(); ++i) {
        const auto& player = snapshot_.battlePlayers[i]; const float x = actorX(i, snapshot_.battlePlayers.size(), false);
        const auto character = snapshot_.mode == session::GameMode::SoloAdventure && !snapshot_.players.empty()
            ? snapshot_.players.front().character : (i == 0 ? game::CharacterId::BigFatFish : game::CharacterId::SmallFatFish);
        if (auto* sprite = artwork(*content_, characterPath(character) + "idle.png", {x, 475}, {210, 240})) {
            actorSprites_[player.id] = sprite;
            sprite->runAction(RepeatForever::create(Sequence::create(
                EaseSineInOut::create(MoveBy::create(0.9f, {0, 5})), EaseSineInOut::create(MoveBy::create(0.9f, {0, -5})), nullptr)));
        }
        auto* name = Label::createWithSystemFont(player.name, "Microsoft YaHei", 22);
        name->setTextColor(player.id == activePlayerId_ ? Color4B{135, 240, 190, 255} : Color4B{235, 239, 248, 255});
        auto* nameItem = MenuItemLabel::create(name, [this, id = player.id](Ref*) { selectPlayer(id); });
        nameItem->setPosition({x, 610}); menu->addChild(nameItem);
        healthBar(*content_, {x, 345}, snapshot_.hp[i], snapshot_.maxHp[i]);
        label(*content_, "护盾 " + std::to_string(i < snapshot_.playerBlocks.size() ? snapshot_.playerBlocks[i] : 0), 18, {x, 315});
    }
    if (!snapshot_.enemies.empty() && (targetId_ == game::kInvalidActorId || !session::findEnemy(snapshot_, targetId_))) targetId_ = snapshot_.enemies.front().id;
    for (std::size_t i = 0; i < snapshot_.enemies.size(); ++i) {
        const auto& enemy = snapshot_.enemies[i]; const float x = actorX(i, snapshot_.enemies.size(), true);
        std::string path = "enemies/compliance_sentinel/sprites/";
        if (enemy.name == "狂暴怪") path = "enemies/ban_enforcer/sprites/";
        else if (enemy.name == "守关首领") path = "enemies/boss_dario/sprites/";
        if (auto* sprite = artwork(*content_, path + (enemy.alive() ? "idle.png" : "defeat.png"), {x, 475}, {210, 230}))
            actorSprites_[enemy.id] = sprite;
        label(*content_, enemy.name, 22, {x, 610});
        auto* intent = label(*content_, enemy.intent.label + (enemy.intent.isAttack ? " " + std::to_string(enemy.intent.damage) : ""), 20, {x, 645});
        intent->setTextColor({255, 185, 105, 255});
        healthBar(*content_, {x, 345}, enemy.hp, enemy.maxHp);
        label(*content_, "护盾 " + std::to_string(enemy.block), 18, {x, 315});
        enemyPositions_[enemy.id] = {x, 475};
    }
    for (std::size_t i = 0; i < snapshot_.battlePlayers.size(); ++i)
        if (snapshot_.battlePlayers[i].id == activePlayerId_) { leftEnergy(*content_, snapshot_.energy[i], snapshot_.maxEnergy[i]); break; }
    if (snapshot_.selection) {
        label(*content_, "请选择一张卡牌", 25, {576, 540});
        std::size_t shown = 0;
        for (const auto& card : snapshot_.selection->candidates) {
            auto* item = cardButton(card, {180, 270}, [this, uid = card.uid](Ref*) { submit(session::SelectCard{uid}); });
            item->setPosition({120.0f + static_cast<float>(shown % 5) * 225.0f, 350.0f - static_cast<float>(shown / 5) * 290.0f});
            menu->addChild(item); ++shown;
        }
        return;
    }
    if (const auto it = std::find(snapshot_.controlledPlayers.begin(), snapshot_.controlledPlayers.end(), activePlayerId_);
        it != snapshot_.controlledPlayers.end()) {
        const auto index = static_cast<std::size_t>(std::distance(snapshot_.controlledPlayers.begin(), it));
        if (index < snapshot_.drawCounts.size())
            label(*content_, "抽牌 " + std::to_string(snapshot_.drawCounts[index]) + "  ·  量化 " + std::to_string(snapshot_.exhaustCounts[index]), 17, {65, 285});
    }
    auto* end = button({180, 58}, "结束回合", 20, [this](Ref*) { submit(session::EndTurn{}); },
        snapshot_.battlePhase == game::BattlePhase::PlayerTurn, {0.48f, 0.22f, 0.16f, 0.96f});
    end->setPosition({1040, 105}); menu->addChild(end);
    if (snapshot_.mode == session::GameMode::SoloAdventure
        && (snapshot_.battlePhase == game::BattlePhase::Victory || snapshot_.battlePhase == game::BattlePhase::Defeat)) {
        auto* next = button({240, 64}, "继续", 24, [this](Ref*) { submit(session::ContinueAfterBattle{}); });
        next->setPosition({576, 480}); menu->addChild(next);
    }
}

void GameSessionScene::renderReward() {
    label(*content_, "选择一张奖励卡，或跳过", 28, {576, 690});
    auto* menu = static_cast<Menu*>(content_->getChildren().at(0));
    for (std::size_t i = 0; i < snapshot_.rewards.size(); ++i) {
        const auto& card = snapshot_.rewards[i];
        auto* item = cardButton(card, {240, 360}, [this, i](Ref*) { submit(session::SelectReward{i}); });
        item->setPosition({276.0f + static_cast<float>(i) * 300.0f, 420}); menu->addChild(item);
        item->runAction(Sequence::create(DelayTime::create(static_cast<float>(i) * 0.07f),
            EaseSineOut::create(MoveBy::create(0.18f, {0, 14})), EaseSineInOut::create(MoveBy::create(0.18f, {0, -14})), nullptr));
    }
    auto* skip = button({180, 54}, "跳过奖励", 20, [this](Ref*) { submit(session::SkipReward{}); });
    skip->setPosition({576, 145}); menu->addChild(skip);
}
void GameSessionScene::renderResult() {
    const bool victory = snapshot_.phase == game::RunPhase::Victory;
    label(*content_, victory ? "冒险胜利" : "冒险失败", 48, {576, 570});
    label(*content_, "完成节点 " + std::to_string(snapshot_.completedNodes), 25, {576, 480});
    auto* menu = static_cast<Menu*>(content_->getChildren().at(0));
    auto* restart = button({240, 64}, "重新开始", 24, [this](Ref*) { submit(session::RestartAdventure{snapshot_.seed}); });
    restart->setPosition({576, 340}); menu->addChild(restart);
}
} // namespace spire
