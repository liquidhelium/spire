#include "scenes/GameSessionScene.hpp"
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
#include "base/CCEventListenerMouse.h"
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
Node* handCardNode(const CardView& card, Size size) {
    auto* item = Node::create(); item->setContentSize(size);
    if (auto* sprite = Sprite::create(card.artPath)) {
        fit(sprite, size); sprite->setPosition(Vec2::ZERO);
        if (!card.affordable) sprite->setOpacity(110);
        item->addChild(sprite);
    } else {
        auto* fallback = face(size, {0.10f, 0.16f, 0.27f, 1}, {0.42f, 0.65f, 0.96f, 1}, cardText(card), 16);
        fallback->setPosition({-size.width / 2, -size.height / 2}); item->addChild(fallback);
    }
    return item;
}
MenuItem* cardButton(const CardView& card, Size size, const ccMenuCallback& callback, bool enabled = true) {
    auto* sprite = Sprite::create(card.artPath);
    if (!sprite) return button(size, cardText(card), 16, callback, enabled);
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
    background_ = LayerColor::create({8, 11, 19, 255}); root_ = Node::create(); content_ = Node::create();
    if (!background_ || !root_ || !content_) return false;
    root_->addChild(content_); root_->setAnchorPoint({0.5f, 0.5f}); root_->setContentSize({kWidth, kHeight});
    addChild(background_); addChild(root_);
    if (!snapshot_.controlledPlayers.empty()) activePlayerId_ = snapshot_.controlledPlayers.front();
    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }), this);
    setupInput(); scheduleUpdate(); refresh(); return true;
}

void GameSessionScene::onEnter() { Scene::onEnter(); layout(); }
void GameSessionScene::layout() {
    const auto frame = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(frame.width / kWidth, frame.height / kHeight);
    background_->setContentSize(frame); root_->setScale(scale); root_->setPosition(frame / 2);
}

void GameSessionScene::setupInput() {
    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](Event* event) {
        pointer_ = pointerPosition(event);
        if (pointerHeld_ && pressedCardId_ && !dragging_ && pointer_.distanceSquared(pointerDown_) > 100.0f) {
            dragging_ = true;
            const auto it = std::find_if(handCards_.begin(), handCards_.end(), [this](const auto& card) { return card.card.uid == pressedCardId_; });
            if (it != handCards_.end() && it->card.target == game::TargetType::SingleEnemy) selectCard(pressedCardId_);
        }
        auto* hovered = cardAt(pointer_);
        for (auto& card : handCards_) card.hovered = &card == hovered;
        updateTargetLine();
    };
    mouse->onMouseDown = [this](Event* event) {
        auto* mouseEvent = static_cast<EventMouse*>(event);
        if (mouseEvent->getMouseButton() != EventMouse::MouseButton::BUTTON_LEFT) return;
        pointer_ = pointerDown_ = pointerPosition(event); pointerHeld_ = true; dragging_ = false;
        pressedCardId_ = 0;
        if (auto* card = cardAt(pointer_); card && card->card.affordable && snapshot_.battlePhase == game::BattlePhase::PlayerTurn) {
            pressedCardId_ = card->card.uid;
        }
    };
    mouse->onMouseUp = [this](Event* event) {
        auto* mouseEvent = static_cast<EventMouse*>(event);
        if (mouseEvent->getMouseButton() != EventMouse::MouseButton::BUTTON_LEFT) return;
        pointer_ = pointerPosition(event);
        const auto it = std::find_if(handCards_.begin(), handCards_.end(), [this](const auto& card) { return card.card.uid == pressedCardId_; });
        if (it != handCards_.end()) {
            const auto card = it->card;
            const auto enemy = enemyForDrop(pointer_);
            auto* releasedCard = cardAt(pointer_);
            const bool wasDragging = dragging_;
            const bool click = !wasDragging && releasedCard && releasedCard->card.uid == card.uid;
            pointerHeld_ = false; dragging_ = false; pressedCardId_ = 0;
            if (wasDragging && card.target == game::TargetType::SingleEnemy && enemy != game::kInvalidActorId) {
                selectedCardId_ = 0; submit(session::PlayCard{card.uid, enemy}); animateCardPlayed(enemy); return;
            }
            if (wasDragging) {
                selectedCardId_ = 0;
            } else if (click) playCard(card);
        }
        pointerHeld_ = false; dragging_ = false; pressedCardId_ = 0; updateTargetLine();
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);
}

Vec2 GameSessionScene::pointerPosition(Event* event) const {
    const auto* mouse = static_cast<EventMouse*>(event);
    return root_->convertToNodeSpace({mouse->getCursorX(), mouse->getCursorY()});
}
GameSessionScene::HandCard* GameSessionScene::cardAt(Vec2 point) {
    HandCard* result = nullptr;
    for (auto& card : handCards_) {
        const auto size = card.item->getContentSize();
        const Rect restBounds(card.restPosition.x - size.width / 2, card.restPosition.y - size.height / 2, size.width, size.height);
        if (restBounds.containsPoint(point)) result = &card;
    }
    return result;
}

void GameSessionScene::update(float dt) {
    bool changed = false;
    for (const auto& update : session_->drainUpdates()) {
        snapshot_ = update.snapshot;
        changed = true;
    }
    if (changed) refresh();
    updateCards(dt); updateTargetLine();
}

game::ActorId GameSessionScene::enemyForDrop(Vec2 point) const {
    if (point.y < 310.0f) return game::kInvalidActorId;
    game::ActorId result = game::kInvalidActorId;
    float nearest = kWidth + 1.0f;
    for (const auto& [id, item] : enemyItems_) {
        const auto* enemy = session::findEnemy(snapshot_, id);
        if (!enemy || !enemy->alive()) continue;
        const float distance = std::abs(point.x - item->getPositionX());
        if (distance < nearest) { nearest = distance; result = id; }
    }
    return result;
}

void GameSessionScene::updateCards(float dt) {
    const float blend = std::min(1.0f, dt * 16.0f);
    for (std::size_t i = 0; i < handCards_.size(); ++i) {
        auto& card = handCards_[i];
        Vec2 target = card.restPosition;
        float rotation = card.restRotation, scale = 1.0f;
        const bool selected = card.card.uid == selectedCardId_;
        if (dragging_ && card.card.uid == pressedCardId_) {
            target = pointer_; rotation = 0; scale = 1.06f;
        } else if (card.hovered || selected) {
            target.y += card.hovered ? 32.0f : 20.0f; rotation = 0; scale = card.hovered ? 1.12f : 1.06f;
        }
        card.item->setPosition(card.item->getPosition() + (target - card.item->getPosition()) * blend);
        card.item->setRotation(card.item->getRotation() + (rotation - card.item->getRotation()) * blend);
        card.item->setScale(card.item->getScale() + (scale - card.item->getScale()) * blend);
        card.item->setLocalZOrder(card.hovered || selected || (dragging_ && card.card.uid == pressedCardId_)
            ? 1000 : static_cast<int>(i));
    }
}
void GameSessionScene::updateTargetLine() {
    if (!targetLine_) return;
    targetLine_->clear();
    const auto it = std::find_if(handCards_.begin(), handCards_.end(), [this](const auto& card) { return card.card.uid == selectedCardId_; });
    if (it == handCards_.end()) { selectedCardId_ = 0; return; }
    if (dragging_) {
        targetId_ = enemyForDrop(pointer_);
        if (targetId_ == game::kInvalidActorId) return;
    }
    const auto enemy = enemyItems_.find(targetId_);
    if (enemy == enemyItems_.end()) return;
    const Vec2 end = enemy->second->getPosition();
    const Vec2 start = it->item->getPosition() + Vec2{0, 90};
    targetLine_->drawLine(start, end, {0.95f, 0.35f, 0.22f, 0.9f});
    targetLine_->drawCircle(end, 14, 0, 24, false, {1.0f, 0.58f, 0.28f, 1});
}
void GameSessionScene::selectCard(game::CardInstanceId uid) {
    const auto it = std::find_if(snapshot_.hand.begin(), snapshot_.hand.end(), [uid](const auto& card) { return card.uid == uid; });
    if (it == snapshot_.hand.end() || !it->affordable) return;
    selectedCardId_ = uid; targetId_ = snapshot_.enemies.empty() ? game::kInvalidActorId : snapshot_.enemies.front().id;
    updateTargetLine();
}

void GameSessionScene::submit(session::Request request) {
    if (submitting_) return;
    submitting_ = true;
    const game::ActorId player = snapshot_.mode == session::GameMode::SoloAdventure ? 1 : activePlayerId_;
    session_->submit({nextRequestId_++, nextSequence_++, snapshot_.scopeId, player}, std::move(request));
    submitting_ = false; update(0);
}
void GameSessionScene::selectPlayer(game::ActorId id) { activePlayerId_ = id; selectedCardId_ = 0; refresh(); }
void GameSessionScene::playCard(const CardView& card) {
    if (card.target == game::TargetType::SingleEnemy) {
        if (selectedCardId_ == card.uid) selectedCardId_ = 0;
        else selectCard(card.uid);
        updateTargetLine(); return;
    }
    std::optional<game::ActorId> target;
    if (card.target == game::TargetType::SingleAlly) target = activePlayerId_;
    selectedCardId_ = 0; submit(session::PlayCard{card.uid, target}); animateCardPlayed(activePlayerId_);
}
void GameSessionScene::animateCardPlayed(game::ActorId target) {
    if (const auto it = actorSprites_.find(target); it != actorSprites_.end()) {
        it->second->runAction(Sequence::create(TintTo::create(0.07f, 255, 110, 100), TintTo::create(0.18f, 255, 255, 255), nullptr));
    }
}

void GameSessionScene::refresh() {
    snapshot_ = session_->snapshot(); content_->removeAllChildren();
    handCards_.clear(); enemyItems_.clear(); actorSprites_.clear(); targetLine_ = nullptr;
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
        const auto& player = snapshot_.battlePlayers[i];
        const float x = actorX(i, snapshot_.battlePlayers.size(), false);
        const auto character = snapshot_.mode == session::GameMode::SoloAdventure && !snapshot_.players.empty()
            ? snapshot_.players.front().character : (i == 0 ? game::CharacterId::BigFatFish : game::CharacterId::SmallFatFish);
        if (auto* sprite = artwork(*content_, characterPath(character) + "idle.png", {x, 475}, {210, 240})) {
            actorSprites_[player.id] = sprite;
            sprite->runAction(RepeatForever::create(Sequence::create(
                EaseSineInOut::create(MoveBy::create(0.9f, {0, 5})), EaseSineInOut::create(MoveBy::create(0.9f, {0, -5})), nullptr)));
        }
        const std::string text = player.name + "\nHP " + std::to_string(snapshot_.hp[i]) + "/" + std::to_string(snapshot_.maxHp[i])
            + "\n能量 " + std::to_string(snapshot_.energy[i]) + "/" + std::to_string(snapshot_.maxEnergy[i]);
        auto* item = button({230, 100}, text, 19, [this, id = player.id](Ref*) { selectPlayer(id); }, true,
            player.id == activePlayerId_ ? Color4F{0.12f, 0.38f, 0.23f, 0.94f} : Color4F{0.10f, 0.16f, 0.27f, 0.94f});
        item->setPosition({x, 650}); menu->addChild(item);
    }
    if (snapshot_.enemies.empty()) return;
    if (targetId_ == game::kInvalidActorId || !session::findEnemy(snapshot_, targetId_)) targetId_ = snapshot_.enemies.front().id;
    for (std::size_t i = 0; i < snapshot_.enemies.size(); ++i) {
        const auto& enemy = snapshot_.enemies[i]; const float x = actorX(i, snapshot_.enemies.size(), true);
        std::string path = "enemies/compliance_sentinel/sprites/";
        if (enemy.name == "狂暴怪") path = "enemies/ban_enforcer/sprites/";
        else if (enemy.name == "守关首领") path = "enemies/boss_dario/sprites/";
        if (auto* sprite = artwork(*content_, path + (enemy.alive() ? "idle.png" : "defeat.png"), {x, 475}, {210, 230}))
            actorSprites_[enemy.id] = sprite;
        const std::string text = enemy.name + "\nHP " + std::to_string(enemy.hp) + "/" + std::to_string(enemy.maxHp)
            + "  护盾 " + std::to_string(enemy.block) + "\n" + enemy.intent.label
            + (enemy.intent.isAttack ? " " + std::to_string(enemy.intent.damage) : "");
        auto* item = button({210, 130}, text, 18, [this, id = enemy.id](Ref*) {
            targetId_ = id;
            if (selectedCardId_) { submit(session::PlayCard{selectedCardId_, id}); selectedCardId_ = 0; animateCardPlayed(id); }
            else refresh();
        }, enemy.alive(), enemy.id == targetId_ ? Color4F{0.48f, 0.15f, 0.13f, 0.96f} : Color4F{0.25f, 0.13f, 0.17f, 0.94f});
        item->setPosition({x, 650}); menu->addChild(item); enemyItems_[enemy.id] = item;
    }
    targetLine_ = DrawNode::create(); content_->addChild(targetLine_, 900);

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

    std::vector<CardView> hand;
    std::copy_if(snapshot_.hand.begin(), snapshot_.hand.end(), std::back_inserter(hand),
        [this](const auto& card) { return card.ownerId == activePlayerId_; });
    const std::size_t count = hand.size();
    const float cardWidth = count > 7 ? 150.0f : 170.0f;
    const float spacing = count > 1 ? std::min(cardWidth * 0.82f, 720.0f / static_cast<float>(count - 1)) : 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& card = hand[i];
        auto* item = handCardNode(card, {cardWidth, cardWidth * 1.5f});
        const float offset = static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f;
        const float normalized = count > 1 ? offset / (static_cast<float>(count - 1) * 0.5f) : 0.0f;
        const Vec2 rest{kWidth / 2 + offset * spacing, 110.0f + (1.0f - normalized * normalized) * 34.0f};
        item->setPosition(rest); item->setRotation(normalized * 11.0f); item->setLocalZOrder(static_cast<int>(i)); content_->addChild(item);
        handCards_.push_back({item, card, rest, normalized * 11.0f, false});
    }
    if (const auto it = std::find(snapshot_.controlledPlayers.begin(), snapshot_.controlledPlayers.end(), activePlayerId_);
        it != snapshot_.controlledPlayers.end()) {
        const auto index = static_cast<std::size_t>(std::distance(snapshot_.controlledPlayers.begin(), it));
        if (index < snapshot_.drawCounts.size())
            label(*content_, "抽牌 " + std::to_string(snapshot_.drawCounts[index]) + "  ·  量化 " + std::to_string(snapshot_.exhaustCounts[index]), 17, {150, 335});
    }
    auto* end = button({180, 58}, "结束回合", 20, [this](Ref*) { selectedCardId_ = 0; submit(session::EndTurn{}); },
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
