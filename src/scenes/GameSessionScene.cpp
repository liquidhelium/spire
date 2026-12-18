#include "scenes/GameSessionScene.hpp"
#include "scenes/CombatHud.hpp"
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
#include "base/CCEventListenerKeyboard.h"
#include "base/CCEventListenerTouch.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;
using session::CardView;
constexpr float kWidth = 1152.0f, kHeight = 819.0f;

std::size_t playerIndex(const session::GameSnapshot& state, game::ActorId id) {
    const auto it = std::ranges::find(state.battlePlayers, id, &session::PlayerSetupView::id);
    return static_cast<std::size_t>(it - state.battlePlayers.begin());
}
bool sameSelection(const session::GameSnapshot& a, const session::GameSnapshot& b) {
    if (!a.selection || !b.selection || a.battleId != b.battleId) return false;
    return a.selection->playerId == b.selection->playerId && a.selection->kind == b.selection->kind
        && a.selection->sourcePile == b.selection->sourcePile
        && std::ranges::equal(a.selection->candidates, b.selection->candidates, {}, &CardView::uid, &CardView::uid);
}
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
MenuItem* cardButton(const CardView& card, Size size, const ccMenuCallback& callback, bool enabled = true) {
    auto* sprite = Sprite::create(card.artPath);
    if (!sprite) return button(size, cardText(card), 16, callback, enabled);
    sprite->getTexture()->setAntiAliasTexParameters();
    auto* item = MenuItem::create(callback); item->setContentSize(size); item->setEnabled(enabled);
    fit(sprite, size); sprite->setPosition({size.width / 2, size.height / 2});
    if (!enabled) sprite->setOpacity(110);
    item->addChild(sprite); return item;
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
    mergeLog(snapshot_);
    root_->addChild(LayerColor::create({5, 8, 16, 85}, kWidth, kHeight), -1);
    auto* keyboard = EventListenerKeyboard::create();
    keyboard->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
        if (key == EventKeyboard::KeyCode::KEY_ESCAPE && logModalOpen_) {
            logModalOpen_ = false; refresh();
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard, this);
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
void GameSessionScene::mergeLog(const session::GameSnapshot& state) {
    if (state.battleId.empty()) return;
    if (logBattleId_ != state.battleId) {
        logBattleId_ = state.battleId;
        // A session joined mid-battle may initially supply only a suffix.
        logLines_.clear(); nextEventIndex_ = state.eventBegin; logPage_ = 0;
    }
    if (state.eventBegin > state.eventEnd || state.eventBegin > nextEventIndex_ || state.eventEnd < nextEventIndex_
        || state.eventEnd - state.eventBegin != state.events.size()) return;
    if (state.eventBegin == 0) {
        logLines_.clear(); nextEventIndex_ = 0;
    }
    const auto offset = static_cast<std::size_t>(nextEventIndex_ - state.eventBegin);
    for (std::size_t i = offset; i < state.events.size(); ++i)
        logLines_.push_back(session::formatBattleEvent(state.events[i], state));
    nextEventIndex_ = state.eventEnd;
}

void GameSessionScene::showError(session::SessionError error) {
    root_->removeChildByName("session-error");
    auto* toast = LayerColor::create({67, 30, 34, 242}, 430, 44);
    toast->setName("session-error"); toast->setPosition({361, 764});
    toast->setCascadeOpacityEnabled(true); root_->addChild(toast, 50);
    label(*toast, std::string(session::toString(error)), 18, {215, 22});
    toast->runAction(Sequence::create(DelayTime::create(2.1f), FadeOut::create(0.4f), RemoveSelf::create(), nullptr));
}

void GameSessionScene::update(float) {
    const auto updates = session_->drainUpdates();
    for (const auto& update : updates) {
        mergeLog(update.snapshot);
        if (!update.accepted) {
            hand_->cancelPendingPlay();
            showError(update.error);
        }
        if (!sameSelection(snapshot_, update.snapshot)) selectionPage_ = 0;
        snapshot_ = update.snapshot;
    }
    if (!updates.empty()) refresh();
    if (hud_) hud_->setTarget(hand_->selectedTarget());
}
void GameSessionScene::submit(session::Request request) {
    if (submitting_) return;
    submitting_ = true;
    const auto player = std::holds_alternative<session::SelectCard>(request) && snapshot_.selection
        ? snapshot_.selection->playerId : activePlayerId_;
    session_->submit(session_->nextContext(player), std::move(request));
    submitting_ = false; update(0);
}
void GameSessionScene::selectPlayer(game::ActorId id) { activePlayerId_ = id; refresh(); }

std::optional<game::ActorId> GameSessionScene::resolveDropTarget(Vec2 point, game::TargetType type) const {
    if (point.y < 180.0f || !hud_) return std::nullopt;
    if (type == game::TargetType::Self) return activePlayerId_;
    if (type == game::TargetType::SingleEnemy) return hud_->nearestLivingEnemy(point.x);
    if (type == game::TargetType::SingleAlly) return hud_->nearestLivingPlayer(point.x);
    return std::nullopt;
}
Vec2 GameSessionScene::targetPosition(std::optional<game::ActorId> target) const {
    if (target && hud_) if (const auto position = hud_->actorPosition(*target)) return *position;
    return {kWidth / 2, 470};
}

void GameSessionScene::completeCardPlay(const CardView& card, std::optional<game::ActorId> target) {
    std::unordered_map<game::ActorId, int> previousHp;
    for (std::size_t i = 0; i < snapshot_.battlePlayers.size() && i < snapshot_.hp.size(); ++i)
        previousHp[snapshot_.battlePlayers[i].id] = snapshot_.hp[i];
    for (const auto& enemy : snapshot_.enemies) previousHp[enemy.id] = enemy.hp;
    const auto requestTarget = card.target == game::TargetType::Self ? std::nullopt : target;
    const auto previousRevision = snapshot_.revision;
    submit(session::PlayCard{card.uid, requestTarget});
    if (hud_ && snapshot_.revision != previousRevision) hud_->animateCardEffect(card, previousHp, activePlayerId_, snapshot_);
}

bool GameSessionScene::canAct() const {
    const auto i = playerIndex(snapshot_, activePlayerId_);
    return snapshot_.battlePhase == game::BattlePhase::PlayerTurn && !snapshot_.selection && !logModalOpen_
        && i < snapshot_.hp.size() && snapshot_.hp[i] > 0 && i < snapshot_.endedTurn.size() && !snapshot_.endedTurn[i];
}

void GameSessionScene::refresh() {
    const auto& controlled = snapshot_.controlledPlayers;
    const auto alive = [this](game::ActorId id) {
        const auto i = playerIndex(snapshot_, id);
        return i < snapshot_.hp.size() && snapshot_.hp[i] > 0;
    };
    if (controlled.empty()) activePlayerId_ = game::kInvalidActorId;
    else if (std::ranges::find(controlled, activePlayerId_) == controlled.end() || !alive(activePlayerId_)) {
        const auto first = std::ranges::find_if(controlled, alive);
        activePlayerId_ = first == controlled.end() ? controlled.front() : *first;
    }
    content_->removeAllChildren(); hud_ = nullptr;
    root_->removeChildByName("session-modal");
    root_->removeChildByName("screen-art");
    std::string background = "backgrounds/bg_ui_command.png";
    if (snapshot_.phase == game::RunPhase::ChoosingNode) background = "backgrounds/bg_map_act1.png";
    else if (snapshot_.phase == game::RunPhase::InBattle) {
        const bool boss = std::ranges::any_of(snapshot_.mapNodes, [](const auto& node) {
            return node.inProgress && node.kind == game::MapNodeKind::Boss;
        });
        background = boss ? "backgrounds/bg_battle_boss.png" : "backgrounds/bg_battle_normal.png";
    }
    if (auto* sprite = Sprite::create(background)) {
        const auto size = sprite->getContentSize(); sprite->setScale(std::max(kWidth / size.width, kHeight / size.height));
        sprite->setPosition({kWidth / 2, kHeight / 2}); sprite->setName("screen-art"); root_->addChild(sprite, -2);
    }
    auto* menu = Menu::create(); menu->setPosition(Vec2::ZERO); content_->addChild(menu);
    label(*content_, "SPIRE · " + std::to_string(snapshot_.seed), 20, {576, 790});
    auto* home = button({130, 42}, "主菜单", 16, [this](Ref*) {
        session_->disconnect(); if (auto* scene = MainMenuScene::create(sessions_)) Director::getInstance()->replaceScene(scene);
    });
    home->setPosition({1065, 780}); menu->addChild(home);
    if (snapshot_.phase == game::RunPhase::InBattle || !logLines_.empty()) {
        auto* log = button({130, 42}, "战斗日志", 16, [this](Ref*) { logModalOpen_ = true; logPage_ = 0; refresh(); });
        log->setPosition({915, 780}); menu->addChild(log);
    }
    switch (snapshot_.phase) {
    case game::RunPhase::ChoosingNode: renderMap(); break;
    case game::RunPhase::InBattle: renderBattle(); break;
    case game::RunPhase::ChoosingReward: renderReward(); break;
    case game::RunPhase::Victory: case game::RunPhase::Defeat: renderResult(); break;
    }
    if (snapshot_.selection || logModalOpen_) {
        menu->setEnabled(false);
        renderModal();
    }
    hand_->setInputEnabled(!snapshot_.selection && !logModalOpen_);
    const bool finished = snapshot_.battlePhase == game::BattlePhase::Victory || snapshot_.battlePhase == game::BattlePhase::Defeat;
    if (snapshot_.phase != game::RunPhase::InBattle || (finished && snapshot_.mode == session::GameMode::StandaloneBattle)) {
        hand_->reset(); hand_->setVisible(false); return;
    }
    hand_->setVisible(!snapshot_.selection); hand_->setDefaults(targetId_, activePlayerId_);
    std::vector<CardView> hand;
    std::copy_if(snapshot_.hand.begin(), snapshot_.hand.end(), std::back_inserter(hand),
        [this](const auto& card) { return card.ownerId == activePlayerId_; });
    hand_->setCards(std::move(hand), canAct());
}

void GameSessionScene::renderModal() {
    constexpr std::size_t kSelectionPageSize = 10;
    constexpr std::size_t kLogPageSize = 14;
    auto* shade = LayerColor::create({5, 8, 16, 222}, kWidth, kHeight);
    shade->setName("session-modal"); root_->addChild(shade, 30);
    auto* blocker = EventListenerTouchOneByOne::create();
    blocker->setSwallowTouches(true);
    blocker->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(blocker, shade);
    auto* menu = Menu::create(); menu->setPosition(Vec2::ZERO); shade->addChild(menu, 1);
    const auto addButton = [menu](const std::string& text, Vec2 pos, const ccMenuCallback& action, bool enabled = true) {
        auto* item = button({130, 42}, text, 16, action, enabled);
        item->setPosition(pos); menu->addChild(item);
    };
    const auto count = logModalOpen_ ? logLines_.size() : snapshot_.selection->candidates.size();
    const auto size = logModalOpen_ ? kLogPageSize : kSelectionPageSize;
    auto& page = logModalOpen_ ? logPage_ : selectionPage_;
    const auto [pages, start, shown] = session::pageRange(count, size, page);
    page = start / size;
    if (pages > 1) {
        addButton("上一页", {320, 55}, [this](Ref*) {
            --(logModalOpen_ ? logPage_ : selectionPage_); refresh();
        }, page > 0);
        addButton("下一页", {832, 55}, [this](Ref*) {
            ++(logModalOpen_ ? logPage_ : selectionPage_); refresh();
        }, page + 1 < pages);
        label(*shade, "第 " + std::to_string(page + 1) + " / " + std::to_string(pages) + " 页 · 共 "
            + std::to_string(count) + (logModalOpen_ ? " 条" : " 张"), 18, {576, 55});
    }
    if (logModalOpen_) {
        label(*shade, "战斗日志", 26, {576, 754});
        addButton("关闭", {1065, 780}, [this](Ref*) { logModalOpen_ = false; refresh(); });
        if (!count) label(*shade, "暂无战斗记录", 20, {576, 410});
        for (std::size_t i = 0; i < shown; ++i) {
            auto* line = label(*shade, logLines_[count - 1 - start - i], 18,
                {116, 688.0f - 43.0f * static_cast<float>(i)}, {0, 0.5f});
            line->setDimensions(920, 42); line->setOverflow(Label::Overflow::SHRINK);
            line->setAlignment(TextHAlignment::LEFT, TextVAlignment::CENTER);
        }
        return;
    }
    const auto& selection = *snapshot_.selection;
    label(*shade, std::string(session::selectionTitle(selection.kind)), 25, {576, 766});
    addButton("战斗日志", {915, 780}, [this](Ref*) { logModalOpen_ = true; logPage_ = 0; refresh(); });
    const auto& ids = snapshot_.controlledPlayers;
    const bool allowed = std::ranges::find(ids, selection.playerId) != ids.end();
    if (!allowed) {
        const auto index = playerIndex(snapshot_, selection.playerId);
        const auto name = index < snapshot_.battlePlayers.size() ? snapshot_.battlePlayers[index].name : "队友";
        label(*shade, "等待 " + name + " 选择卡牌...", 18, {576, 724});
    }
    for (std::size_t i = 0; i < shown; ++i) {
        const auto& card = selection.candidates[start + i];
        auto* item = cardButton(card, {180, 270}, [this, uid = card.uid](Ref*) {
            submit(session::SelectCard{uid});
        }, allowed);
        item->setPosition({146.0f + 215.0f * static_cast<float>(i % 5), 554.0f - 300.0f * static_cast<float>(i / 5)});
        menu->addChild(item);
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
    const auto* enemy = session::findEnemy(snapshot_, targetId_);
    if (targetId_ == game::kInvalidActorId || !enemy || !enemy->alive()) {
        const auto first = std::ranges::find_if(snapshot_.enemies, &session::EnemyView::alive);
        targetId_ = first == snapshot_.enemies.end() ? game::kInvalidActorId : first->id;
    }
    hud_ = CombatHud::create(); content_->addChild(hud_);
    CombatHud::PlayerSelected selected;
    if (!snapshot_.selection && !logModalOpen_) selected = [this](game::ActorId id) { selectPlayer(id); };
    hud_->render(snapshot_, activePlayerId_, std::move(selected));
    const auto index = playerIndex(snapshot_, activePlayerId_);
    if (index < snapshot_.drawCounts.size() && index < snapshot_.exhaustCounts.size()) {
        label(*content_, "抽牌 " + std::to_string(snapshot_.drawCounts[index]) + " · 量化 "
            + std::to_string(snapshot_.exhaustCounts[index]), 17, {14, 285}, {0.0f, 0.5f});
    }
    const bool won = snapshot_.battlePhase == game::BattlePhase::Victory;
    const bool finished = won || snapshot_.battlePhase == game::BattlePhase::Defeat;
    if (finished && snapshot_.mode == session::GameMode::StandaloneBattle) {
        label(*content_, won ? "战斗胜利" : "战斗失败", 40, {576, 695});
        auto* restart = button({200, 56}, "重新开始", 21, [this](Ref*) {
            const auto& players = snapshot_.battlePlayers;
            if (players.size() == 2) submit(session::StartCoopBattle{{players[0], players[1]}, snapshot_.seed});
            else if (players.size() == 1) submit(session::StartBattle{players.front(), snapshot_.seed});
        });
        restart->setPosition({576, 204}); menu->addChild(restart);
        return;
    }
    auto* end = button({180, 58}, "结束回合", 20, [this](Ref*) { submit(session::EndTurn{}); },
        canAct(), {0.48f, 0.22f, 0.16f, 0.96f});
    end->setPosition({1040, 105}); menu->addChild(end);
    if (finished) {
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
