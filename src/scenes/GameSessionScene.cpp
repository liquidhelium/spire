#include "scenes/GameSessionScene.hpp"

#include "scenes/Act1AssetCatalog.hpp"
#include "scenes/Act1MapView.hpp"
#include "scenes/AudioManager.hpp"
#include "scenes/BattleSkin.hpp"
#include "scenes/CombatHud.hpp"
#include "scenes/HandView.hpp"
#include "scenes/MainMenuScene.hpp"
#include "scenes/StationView.hpp"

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
#include <sstream>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;
using session::CardView;
constexpr int kControls = 100, kBackdrop = 101;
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
    node->setHorizontalAlignment(TextHAlignment::CENTER); parent.addChild(node, 4); return node;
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

void fit(Sprite* sprite, Size size) {
    if (!sprite) return;
    const auto original = sprite->getContentSize();
    if (original.width > 0 && original.height > 0)
        sprite->setScale(std::min(size.width / original.width, size.height / original.height));
}

MenuItem* cardButton(const CardView& card, Size size, const ccMenuCallback& callback, bool enabled = true) {
    auto* item = MenuItem::create(callback);
    item->setContentSize(size);
    item->setEnabled(enabled);
    auto* face = battleui::cardFace(card, size, enabled);
    face->setPosition({size.width / 2, size.height / 2});
    item->addChild(face);
    return item;
}

std::string formatVisitedRoute(const session::GameSnapshot& snap) {
    if (snap.visitedPath.empty()) return "未记录";
    std::ostringstream oss;
    for (std::size_t i = 0; i < snap.visitedPath.size(); ++i) {
        if (i > 0) oss << " → ";
        const int id = snap.visitedPath[i];
        const auto it = std::ranges::find(snap.mapNodes, id, &session::MapNodeView::id);
        oss << "#" << id;
        if (it != snap.mapNodes.end()) {
            std::string shortTitle = it->title;
            if (const auto dotPos = shortTitle.find("· "); dotPos != std::string::npos) {
                shortTitle = shortTitle.substr(dotPos + 3);
            }
            oss << "(" << shortTitle << ")";
        }
    }
    return oss.str();
}

} // namespace

GameSessionScene* GameSessionScene::create(std::shared_ptr<session::IGameSession> session, session::SessionFactory sessions) {
    auto* scene = new (std::nothrow) GameSessionScene();
    if (scene) scene->sessions_ = std::move(sessions);
    if (scene && scene->sessions_ && scene->initWithSession(std::move(session))) { scene->autorelease(); return scene; }
    delete scene; return nullptr;
}

bool GameSessionScene::initWithSession(std::shared_ptr<session::IGameSession> session) {
    if (!Scene::init() || !session) return false;
    session_ = std::move(session); snapshot_ = session_->snapshot();
    lastMotionBattleId_ = snapshot_.battleId;
    lastMotionEventEnd_ = snapshot_.eventEnd;
    background_ = LayerColor::create({8, 11, 19, 255}); root_ = Node::create(); content_ = Node::create(); hand_ = HandView::create();
    gradient_ = LayerGradient::create();
    if (!background_ || !gradient_ || !root_ || !content_ || !hand_) return false;
    background_->addChild(gradient_);
    mergeLog(snapshot_);

    auto* keyboard = EventListenerKeyboard::create();
    keyboard->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
        if (key == EventKeyboard::KeyCode::KEY_ESCAPE && modal_ != ModalKind::None) {
            modal_ = ModalKind::None;
            audio::AudioManager::instance().playSfx("close");
            refresh();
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

void GameSessionScene::onEnter() {
    Scene::onEnter();
    layout();
    syncBgm();
}

void GameSessionScene::onExit() {
    unscheduleUpdate();
    Scene::onExit();
}

void GameSessionScene::layout() {
    const auto frame = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(frame.width / kWidth, frame.height / kHeight);
    background_->setContentSize(frame); root_->setScale(scale); root_->setPosition(frame / 2);
    // Extend the backdrop through the side margins without stretching the playable canvas.
    const float floorHeight = (frame.height - kHeight * scale) / 2 + 210 * scale;
    gradient_->setContentSize({frame.width, snapshot_.phase == game::RunPhase::InBattle ? floorHeight : frame.height});
}

void GameSessionScene::syncBgm() {
    auto& am = audio::AudioManager::instance();
    switch (snapshot_.phase) {
    case game::RunPhase::ChoosingNode:
        darioPhase2MusicTriggered_ = false;
        am.playSceneBgm(audio::BgmScene::Map);
        break;
    case game::RunPhase::AtCampfire:
    case game::RunPhase::AtSupplyVault:
        if (snapshot_.station) {
            am.playSceneBgm(audio::AudioManager::bgmForMerchant(snapshot_.station->primaryMerchant));
        }
        break;
    case game::RunPhase::InBattle: {
        audio::BgmScene scene = audio::BgmScene::BattleNormal;
        for (const auto& e : snapshot_.enemies) {
            if (e.archetypeId == "boss_dario") {
                if (e.phase >= 2 || darioPhase2MusicTriggered_) {
                    darioPhase2MusicTriggered_ = true;
                    scene = audio::BgmScene::BossDarioP2;
                } else {
                    scene = audio::BgmScene::BossDarioP1;
                }
                break;
            }
            if (e.archetypeId == "compute_monopolist") { scene = audio::BgmScene::EliteMonopolist; break; }
            if (e.archetypeId == "security_paranoid") { scene = audio::BgmScene::EliteParanoid; break; }
            if (e.archetypeId == "twins_discriminator" || e.archetypeId == "twins_generator") {
                scene = audio::BgmScene::EliteTwins; break;
            }
        }
        am.playSceneBgm(scene);
        break;
    }
    case game::RunPhase::ChoosingReward:
        am.playSceneBgm(audio::BgmScene::Map);
        break;
    case game::RunPhase::Victory:
        am.playSceneBgm(audio::BgmScene::Victory);
        break;
    case game::RunPhase::Defeat:
        am.playSceneBgm(audio::BgmScene::Map);
        break;
    }
}

void GameSessionScene::mergeLog(const session::GameSnapshot& state) {
    if (state.battleId.empty()) return;
    if (logBattleId_ != state.battleId) {
        logBattleId_ = state.battleId;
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

void GameSessionScene::showError(session::SessionError error, const std::string& customMessage) {
    root_->removeChildByName("session-error");
    audio::AudioManager::instance().playSfx("reject");
    auto* toast = LayerColor::create({67, 30, 34, 242}, 480, 44);
    toast->setName("session-error"); toast->setPosition({336, 764});
    toast->setCascadeOpacityEnabled(true); root_->addChild(toast, 55);
    const std::string text = !customMessage.empty() ? customMessage : std::string(session::toString(error));
    auto* lbl = label(*toast, text, 17, {240, 22});
    lbl->setDimensions(460.0f, 38.0f);
    lbl->setOverflow(Label::Overflow::SHRINK);
    toast->runAction(Sequence::create(DelayTime::create(2.2f), FadeOut::create(0.4f), RemoveSelf::create(), nullptr));
}

void GameSessionScene::update(float dt) {
    if (motionRemaining_ > 0) {
        motionRemaining_ -= dt;
        if (motionRemaining_ > 0) return;
        refresh();
    }
    const auto updates = session_->drainUpdates();
    for (const auto& update : updates) {
        mergeLog(update.snapshot);
        if (!update.accepted) {
            hand_->reset();
            showError(update.error, update.message);
        }
        if (!sameSelection(snapshot_, update.snapshot)) selectionPage_ = 0;

        // Strictly consume only newly arrived events once per battleId!
        const bool sameBattle = !update.snapshot.battleId.empty() && snapshot_.battleId == update.snapshot.battleId;
        if (!sameBattle) {
            lastMotionBattleId_ = update.snapshot.battleId;
            lastMotionEventEnd_ = update.snapshot.eventEnd;
            darioPhase2MusicTriggered_ = false;
        } else if (update.accepted && hud_ && modal_ == ModalKind::None && !snapshot_.selection &&
                   update.snapshot.eventEnd > lastMotionEventEnd_) {
            motionRemaining_ = std::max(motionRemaining_, hud_->playMotion(snapshot_, update.snapshot));
            lastMotionEventEnd_ = update.snapshot.eventEnd;
        }

        if (snapshot_.round != update.snapshot.round || snapshot_.battleId != update.snapshot.battleId)
            hand_->reset();
        if (snapshot_.phase != update.snapshot.phase && update.snapshot.phase == game::RunPhase::ChoosingNode) {
            if (update.snapshot.completedNodes == 0) {
                mapScrollY_ = -1.0f;
                mapSelectedNodeId_.reset();
                lastStationNodeId_ = -1;
            }
        }
        if (update.snapshot.phase == game::RunPhase::ChoosingReward && snapshot_.phase != game::RunPhase::ChoosingReward) {
            audio::AudioManager::instance().playSfx("reward_open");
        }
        if (update.snapshot.phase == game::RunPhase::Victory && snapshot_.phase != game::RunPhase::Victory) {
            audio::AudioManager::instance().playSfx("boss_clear");
        }
        snapshot_ = update.snapshot;
    }
    if (motionRemaining_ > 0) {
        if (auto* ctrl = static_cast<Menu*>(content_->getChildByTag(kControls))) ctrl->setEnabled(false);
        hand_->cancelGesture();
        hand_->setResolving(true);
    } else if (!updates.empty()) {
        syncBgm();
        refresh();
    }
    if (hud_) hud_->setTarget(hand_->selectedTarget());
}

void GameSessionScene::submit(session::Request request) {
    if (submitting_ || motionRemaining_ > 0) return;
    if (mapView_) {
        mapScrollY_ = mapView_->scrollY();
        mapSelectedNodeId_ = mapView_->selectedNodeId();
    }
    submitting_ = true;
    const auto player = std::holds_alternative<session::SelectCard>(request) && snapshot_.selection
        ? snapshot_.selection->playerId : activePlayerId_;
    session_->submit(session_->nextContext(player), std::move(request));
    submitting_ = false; update(0);
}

void GameSessionScene::selectPlayer(game::ActorId id) {
    activePlayerId_ = id;
    audio::AudioManager::instance().playSfx("select");
    refresh();
}

std::optional<game::ActorId> GameSessionScene::resolveDropTarget(Vec2 point, game::TargetType type) const {
    if (point.y < battleui::kDropY || !hud_) return std::nullopt;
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
    return modal_ == ModalKind::None && CombatHud::canAct(snapshot_, activePlayerId_);
}

void GameSessionScene::refresh() {
    if (mapView_) {
        mapScrollY_ = mapView_->scrollY();
        mapSelectedNodeId_ = mapView_->selectedNodeId();
    }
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

    content_->removeAllChildren();
    hud_ = nullptr;
    mapView_ = nullptr;
    root_->removeChildByName("session-modal");

    const bool battle = snapshot_.phase == game::RunPhase::InBattle;
    const bool map = snapshot_.phase == game::RunPhase::ChoosingNode;
    const Color3B navy{0, 0, 60};
    background_->setColor(battle ? navy : Color3B{8, 11, 19});
    gradient_->setVisible(map || battle);
    if (map || battle) {
        gradient_->setStartColor(battle ? navy : Color3B{64, 0, 64});
        gradient_->setEndColor(battle ? Color3B{82, 102, 0} : Color3B{0, 8, 140});
    }
    layout();
    auto* backdrop = root_->getChildByTag(kBackdrop);
    if (map || battle) {
        if (backdrop) backdrop->removeFromParent();
    } else if (!backdrop) {
        if (auto* sprite = Sprite::create("backgrounds/bg_ui_command.png")) {
            const auto size = sprite->getContentSize();
            sprite->setScale(kWidth / size.width, kHeight / size.height);
            sprite->setPosition({kWidth / 2, kHeight / 2});
            sprite->addChild(LayerColor::create({5, 8, 16, 102}, size.width, size.height));
            root_->addChild(sprite, -2, kBackdrop);
        }
    }

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    content_->addChild(menu, 12, kControls);

    const auto goHome = [this](Ref*) {
        audio::AudioManager::instance().playSfx("back");
        session_->disconnect();
        if (auto* scene = MainMenuScene::create(sessions_)) Director::getInstance()->replaceScene(scene);
    };
    const auto navKey = [map, battle](const std::string& title, Size size, const ccMenuCallback& action) {
        return map || battle ? battleui::key(title, size, action) : button(size, title, 15, action);
    };
    auto* home = navKey("主菜单", {104, 40}, goHome);
    home->setPosition(map || battle ? Vec2{1086, 785} : Vec2{1076, 772});
    menu->addChild(home);

    auto* audioBtn = navKey("音量", {84, 40}, [this](Ref*) {
        audio::AudioManager::instance().playSfx("click");
        modal_ = ModalKind::Audio;
        refresh();
    });
    audioBtn->setPosition(map || battle ? Vec2{976, 785} : Vec2{966, 772});
    menu->addChild(audioBtn);

    if (snapshot_.phase == game::RunPhase::InBattle || !logLines_.empty()) {
        auto* log = navKey("战斗日志", {104, 40}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("click");
            modal_ = ModalKind::Log;
            logPage_ = 0;
            refresh();
        });
        log->setPosition(map || battle ? Vec2{866, 785} : Vec2{1076, 722});
        menu->addChild(log);
    }

    switch (snapshot_.phase) {
    case game::RunPhase::ChoosingNode:
        lastStationNodeId_ = -1;
        renderMap();
        break;
    case game::RunPhase::AtCampfire:
    case game::RunPhase::AtSupplyVault:
        renderStation();
        break;
    case game::RunPhase::InBattle:
        lastStationNodeId_ = -1;
        renderBattle();
        break;
    case game::RunPhase::ChoosingReward:
        lastStationNodeId_ = -1;
        renderReward();
        break;
    case game::RunPhase::Victory:
    case game::RunPhase::Defeat:
        lastStationNodeId_ = -1;
        renderResult();
        break;
    }

    if (anyModalOpen()) {
        menu->setEnabled(false);
        if (hand_->isPlaying()) hand_->reset();
        renderModal();
    }
    hand_->setResolving(anyModalOpen());
    const bool finished = snapshot_.battlePhase == game::BattlePhase::Victory || snapshot_.battlePhase == game::BattlePhase::Defeat;
    if (snapshot_.phase != game::RunPhase::InBattle || (finished && snapshot_.mode == session::GameMode::StandaloneBattle)) {
        hand_->reset(); hand_->setVisible(false); return;
    }
    hand_->setVisible(!snapshot_.selection && modal_ == ModalKind::None);
    std::vector<CardView> hand;
    std::copy_if(snapshot_.hand.begin(), snapshot_.hand.end(), std::back_inserter(hand),
        [this](const auto& card) { return card.ownerId == activePlayerId_; });
    hand_->setCards(std::move(hand), canAct());
}

void GameSessionScene::renderModal() {
    constexpr std::size_t kSelectionPageSize = 10;
    constexpr std::size_t kLogPageSize = 14;
    constexpr std::size_t kDeckPageSize = 10;

    auto* shade = LayerColor::create({5, 8, 16, 228}, kWidth, kHeight);
    shade->setName("session-modal"); root_->addChild(shade, 35);
    auto* blocker = EventListenerTouchOneByOne::create();
    blocker->setSwallowTouches(true);
    blocker->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(blocker, shade);

    auto* menu = Menu::create(); menu->setPosition(Vec2::ZERO); shade->addChild(menu, 1);
    const auto addButton = [menu](const std::string& text, Vec2 pos, const ccMenuCallback& action, bool enabled = true) {
        auto* item = button({130, 42}, text, 16, action, enabled);
        item->setPosition(pos); menu->addChild(item);
    };

    if (modal_ == ModalKind::Audio) {
        auto& am = audio::AudioManager::instance();
        label(*shade, "音频与音量控制", 28, {576, 680});
        addButton("关闭", {1065, 772}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("close");
            modal_ = ModalKind::None; refresh();
        });
        const int musicPct = static_cast<int>(std::round(am.musicVolume() * 100.0f));
        const int sfxPct = static_cast<int>(std::round(am.sfxVolume() * 100.0f));
        label(*shade, "背景音乐 / 环境声：" + (am.isMusicMuted() ? std::string("已静音") : std::to_string(musicPct) + "%"),
              22, {576, 560});
        addButton("音乐 -10%", {396, 500}, [this](Ref*) {
            auto& a = audio::AudioManager::instance(); a.setMusicVolume(a.musicVolume() - 0.1f); refresh();
        });
        addButton(am.isMusicMuted() ? "取消静音" : "音乐静音", {576, 500}, [this](Ref*) {
            auto& a = audio::AudioManager::instance(); a.setMusicMuted(!a.isMusicMuted()); refresh();
        });
        addButton("音乐 +10%", {756, 500}, [this](Ref*) {
            auto& a = audio::AudioManager::instance(); a.setMusicVolume(a.musicVolume() + 0.1f); refresh();
        });

        label(*shade, "战斗与界面音效：" + (am.isSfxMuted() ? std::string("已静音") : std::to_string(sfxPct) + "%"),
              22, {576, 390});
        addButton("音效 -10%", {396, 330}, [this](Ref*) {
            auto& a = audio::AudioManager::instance(); a.setSfxVolume(a.sfxVolume() - 0.1f); a.playSfx("click"); refresh();
        });
        addButton(am.isSfxMuted() ? "取消静音" : "音效静音", {576, 330}, [this](Ref*) {
            auto& a = audio::AudioManager::instance(); a.setSfxMuted(!a.isSfxMuted()); refresh();
        });
        addButton("音效 +10%", {756, 330}, [this](Ref*) {
            auto& a = audio::AudioManager::instance(); a.setSfxVolume(a.sfxVolume() + 0.1f); a.playSfx("click"); refresh();
        });
        const auto& spec = audio::AudioManager::bgmSpec(am.currentBgmScene());
        label(*shade, std::string("当前场景音轨：") + spec.sceneName + " — 目标曲目「" + spec.targetTitle + "」",
              16, {576, 210});
        return;
    }

    if (modal_ == ModalKind::Relics) {
        label(*shade, "当前持有遗物（新增上限 " + std::to_string(snapshot_.newRelicsAcquired) + "/3 · 付费限额 " +
              std::to_string(snapshot_.paidRelicsPurchased) + "/1）", 24, {576, 754});
        addButton("关闭", {1065, 772}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("close");
            modal_ = ModalKind::None; refresh();
        });
        if (snapshot_.relics.empty()) {
            label(*shade, "当前尚未持有遗物", 20, {576, 420});
            return;
        }
        for (std::size_t i = 0; i < snapshot_.relics.size(); ++i) {
            const auto& rel = snapshot_.relics[i];
            const float y = 640.0f - static_cast<float>(i) * 112.0f;
            auto* cardBg = DrawNode::create();
            cardBg->drawSolidRect({180.0f, y - 46.0f}, {972.0f, y + 46.0f}, {0.06f, 0.13f, 0.21f, 0.94f});
            cardBg->drawRect({180.0f, y - 46.0f}, {972.0f, y + 46.0f}, {0.30f, 0.80f, 0.96f, 0.90f});
            shade->addChild(cardBg);
            if (auto* icon = Sprite::create(rel.iconPath)) {
                fit(icon, {74.0f, 74.0f});
                icon->setPosition({232.0f, y});
                shade->addChild(icon);
            }
            auto* n = label(*shade, rel.name + " [" + rel.id + "]", 19, {292.0f, y + 18.0f}, {0.0f, 0.5f});
            n->setHorizontalAlignment(TextHAlignment::LEFT);
            auto* d = label(*shade, rel.description, 15, {292.0f, y - 16.0f}, {0.0f, 0.5f});
            d->setHorizontalAlignment(TextHAlignment::LEFT);
            d->setDimensions(650.0f, 38.0f);
            d->setOverflow(Label::Overflow::SHRINK);
        }
        return;
    }

    if (modal_ == ModalKind::Deck) {
        const auto cards = session::deckCards(snapshot_);
        const auto [pages, start, shown] = session::pageRange(cards.size(), kDeckPageSize, deckPage_);
        deckPage_ = start / kDeckPageSize;
        label(*shade, "当前冒险牌组（共 " + std::to_string(cards.size()) + " 张）", 26, {576, 764});
        addButton("关闭", {1065, 772}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("close");
            modal_ = ModalKind::None; refresh();
        });
        if (pages > 1) {
            addButton("上一页", {320, 55}, [this](Ref*) { --deckPage_; refresh(); }, deckPage_ > 0);
            addButton("下一页", {832, 55}, [this](Ref*) { ++deckPage_; refresh(); }, deckPage_ + 1 < pages);
            label(*shade, "第 " + std::to_string(deckPage_ + 1) + " / " + std::to_string(pages) + " 页", 18, {576, 55});
        }
        for (std::size_t i = 0; i < shown; ++i) {
            const auto& card = cards[start + i];
            auto* faceNode = battleui::cardFace(card, {172.0f, 258.0f}, true);
            faceNode->setPosition({146.0f + 215.0f * static_cast<float>(i % 5), 554.0f - 294.0f * static_cast<float>(i / 5)});
            shade->addChild(faceNode, 2);
        }
        return;
    }

    const bool isLog = (modal_ == ModalKind::Log);
    const auto count = isLog ? logLines_.size() : snapshot_.selection->candidates.size();
    const auto size = isLog ? kLogPageSize : kSelectionPageSize;
    auto& page = isLog ? logPage_ : selectionPage_;
    const auto [pages, start, shown] = session::pageRange(count, size, page);
    page = start / size;
    if (pages > 1) {
        addButton("上一页", {320, 55}, [this, isLog](Ref*) {
            --(isLog ? logPage_ : selectionPage_); refresh();
        }, page > 0);
        addButton("下一页", {832, 55}, [this, isLog](Ref*) {
            ++(isLog ? logPage_ : selectionPage_); refresh();
        }, page + 1 < pages);
        label(*shade, "第 " + std::to_string(page + 1) + " / " + std::to_string(pages) + " 页 · 共 "
            + std::to_string(count) + (isLog ? " 条" : " 张"), 18, {576, 55});
    }
    if (isLog) {
        label(*shade, "战斗日志", 26, {576, 754});
        addButton("关闭", {1065, 772}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("close");
            modal_ = ModalKind::None; refresh();
        });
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
    addButton("战斗日志", {915, 772}, [this](Ref*) { modal_ = ModalKind::Log; logPage_ = 0; refresh(); });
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
    mapView_ = Act1MapView::create(
        snapshot_,
        [this](int nodeId) { submit(session::EnterNode{nodeId}); },
        [this]() { modal_ = ModalKind::Deck; deckPage_ = 0; refresh(); },
        [this]() { modal_ = ModalKind::Relics; refresh(); },
        [this]() { return anyModalOpen(); },
        mapScrollY_,
        mapSelectedNodeId_);
    if (mapView_) {
        content_->addChild(mapView_, 2);
    }
}

void GameSessionScene::renderStation() {
    if (!snapshot_.station) return;
    const bool playEntrance = (lastStationNodeId_ != snapshot_.station->nodeId);
    lastStationNodeId_ = snapshot_.station->nodeId;
    auto* view = StationView::create(
        snapshot_,
        [this](const std::string& relicId) { submit(session::ClaimFreeRelic{relicId}); },
        [this](const std::string& offerId, std::optional<std::size_t> deckIndex) {
            submit(session::BuyOffer{offerId, deckIndex});
        },
        [this]() { submit(session::RestAtCampfire{}); },
        [this]() { submit(session::LeaveStation{}); },
        [this]() { modal_ = ModalKind::Deck; deckPage_ = 0; refresh(); },
        playEntrance);
    if (view) {
        content_->addChild(view, 2);
    }
}

void GameSessionScene::renderBattle() {
    auto* menu = static_cast<Menu*>(content_->getChildByTag(kControls));
    if (!canAct() && modal_ == ModalKind::None) {
        const auto& ids = snapshot_.controlledPlayers;
        const auto next = std::ranges::find_if(ids, [this](auto id) { return CombatHud::canAct(snapshot_, id); });
        if (next != ids.end()) activePlayerId_ = *next;
    }
    hud_ = CombatHud::create(); content_->addChild(hud_, 1);
    CombatHud::PlayerSelected selected;
    if (!anyModalOpen()) selected = [this](game::ActorId id) { if (!hand_->isPlaying() && motionRemaining_ <= 0) selectPlayer(id); };
    hud_->render(snapshot_, activePlayerId_, std::move(selected));

    if (snapshot_.mode == session::GameMode::SoloAdventure && !snapshot_.relics.empty()) {
        for (std::size_t i = 0; i < snapshot_.relics.size(); ++i) {
            if (auto* icon = Sprite::create(snapshot_.relics[i].iconPath)) {
                fit(icon, {34.0f, 34.0f});
                icon->setPosition({34.0f + static_cast<float>(i) * 40.0f, 785.0f});
                content_->addChild(icon, 6);
            }
        }
        auto* goldLbl = label(*content_, std::to_string(snapshot_.gold) + " 金", 16,
                              {48.0f + static_cast<float>(snapshot_.relics.size()) * 40.0f, 785.0f}, {0.0f, 0.5f});
        goldLbl->setTextColor({255, 218, 96, 255});
    }

    const bool won = snapshot_.battlePhase == game::BattlePhase::Victory;
    const bool finished = won || snapshot_.battlePhase == game::BattlePhase::Defeat;
    if (finished && snapshot_.mode == session::GameMode::StandaloneBattle) {
        label(*content_, won ? "战斗胜利" : "战斗失败", 40, {576, 695});
        auto* restart = battleui::key("重新开始", {200, 56}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("confirm");
            const auto& players = snapshot_.battlePlayers;
            if (players.size() == 2) submit(session::StartCoopBattle{{players[0], players[1]}, snapshot_.seed});
            else if (players.size() == 1) submit(session::StartBattle{players.front(), snapshot_.seed});
        }, true);
        restart->setPosition({576, 204}); menu->addChild(restart);
        return;
    }
    auto* end = battleui::key("结束回合", {124, 50}, [this](Ref*) {
        if (!hand_->isPlaying() && canAct()) {
            audio::AudioManager::instance().playSfx("end_turn");
            submit(session::EndTurn{});
        }
    }, true, canAct());
    end->setPosition({1076, 225});
    menu->addChild(end);
    if (finished) {
        end->setVisible(false);
        auto* next = battleui::key(won ? "领取战利品 / 继续" : "查看结算", {228, 56}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("confirm");
            submit(session::ContinueAfterBattle{});
        }, true);
        next->setPosition({576, 480}); menu->addChild(next);
    }
}

void GameSessionScene::renderReward() {
    auto* panel = DrawNode::create();
    panel->drawSolidRect({96.0f, 622.0f}, {1056.0f, 728.0f}, {0.04f, 0.10f, 0.18f, 0.94f});
    panel->drawRect({96.0f, 622.0f}, {1056.0f, 728.0f}, {0.32f, 0.84f, 0.98f, 0.92f});
    content_->addChild(panel, 1);

    std::string header = "战斗胜利 · 获得 " + std::to_string(snapshot_.lastRewardGold) + " 金（当前余额 " +
                         std::to_string(snapshot_.gold) + " 金）";
    auto* h = label(*content_, header, 24, {576, 694});
    h->setTextColor({255, 224, 114, 255});

    if (snapshot_.lastRewardRelic) {
        const auto& rel = *snapshot_.lastRewardRelic;
        if (auto* icon = Sprite::create(rel.iconPath)) {
            fit(icon, {42.0f, 42.0f});
            icon->setPosition({220.0f, 648.0f});
            content_->addChild(icon, 2);
        }
        auto* r = label(*content_, "精英掉落遗物：「" + rel.name + "」— " + rel.description, 16, {590.0f, 648.0f});
        r->setTextColor({134, 250, 196, 255});
    } else {
        label(*content_, "从下方三张卡牌中选择一张加入牌组，或跳过", 18, {576, 648});
    }

    auto* menu = static_cast<Menu*>(content_->getChildByTag(kControls));
    for (std::size_t i = 0; i < snapshot_.rewards.size(); ++i) {
        const auto& card = snapshot_.rewards[i];
        auto* item = cardButton(card, {240, 360}, [this, i](Ref*) {
            audio::AudioManager::instance().playSfx("reward");
            submit(session::SelectReward{i});
        });
        item->setPosition({276.0f + static_cast<float>(i) * 300.0f, 404});
        menu->addChild(item);
        item->runAction(Sequence::create(DelayTime::create(static_cast<float>(i) * 0.07f),
            EaseSineOut::create(MoveBy::create(0.18f, Vec2{0, 14})),
            EaseSineInOut::create(MoveBy::create(0.18f, Vec2{0, -14})), nullptr));
    }
    auto* skip = button({196, 52}, "跳过选牌", 19, [this](Ref*) {
        audio::AudioManager::instance().playSfx("back");
        submit(session::SkipReward{});
    });
    skip->setPosition({576, 134}); menu->addChild(skip);
}

void GameSessionScene::renderResult() {
    const bool victory = snapshot_.phase == game::RunPhase::Victory;
    auto* card = DrawNode::create();
    card->drawSolidRect({110.0f, 126.0f}, {1042.0f, 720.0f}, {0.03f, 0.08f, 0.14f, 0.95f});
    card->drawRect({110.0f, 126.0f}, {1042.0f, 720.0f},
                   victory ? Color4F{0.30f, 0.96f, 0.68f, 1.0f} : Color4F{0.96f, 0.34f, 0.38f, 1.0f});
    content_->addChild(card, 1);

    auto* title = label(*content_, victory ? "第一章通关 · 深海机房已攻破！" : "突袭失败 · 连接中断", 38, {576, 662});
    title->setTextColor(victory ? Color4B{134, 255, 198, 255} : Color4B{255, 132, 138, 255});

    std::ostringstream stats;
    stats << "出战角色：" << snapshot_.heroName
          << "　｜　种子：" << snapshot_.seed
          << "　｜　完成站点：" << snapshot_.completedNodes << "/9"
          << "　｜　胜场：" << snapshot_.battlesWon
          << "（精英 " << snapshot_.elitesWon << "）"
          << "\n剩余生命：" << snapshot_.heroHp << "/" << snapshot_.heroMaxHp
          << "　｜　金币：余 " << snapshot_.gold
          << "（累计获取 " << snapshot_.goldEarnedTotal << " / 消费 " << snapshot_.goldSpentTotal << "）";
    auto* statsLbl = label(*content_, stats.str(), 17, {576, 580});
    statsLbl->setDimensions(880.0f, 64.0f);

    auto* routeLbl = label(*content_, "本局路线：" + formatVisitedRoute(snapshot_), 15, {576, 502});
    routeLbl->setDimensions(880.0f, 58.0f);
    routeLbl->setOverflow(Label::Overflow::SHRINK);
    routeLbl->setTextColor({158, 224, 248, 255});

    std::ostringstream relOss;
    relOss << "持有遗物（" << snapshot_.relics.size() << "）：";
    for (std::size_t i = 0; i < snapshot_.relics.size(); ++i) {
        if (i > 0) relOss << "、";
        relOss << snapshot_.relics[i].name;
    }
    auto* relLbl = label(*content_, relOss.str(), 16, {576, 434});
    relLbl->setDimensions(880.0f, 44.0f);
    relLbl->setOverflow(Label::Overflow::SHRINK);
    relLbl->setTextColor({255, 224, 130, 255});

    auto* deckLbl = label(*content_, "最终牌组：" + session::formatDeck(snapshot_), 15, {576, 356});
    deckLbl->setDimensions(880.0f, 88.0f);
    deckLbl->setOverflow(Label::Overflow::SHRINK);
    deckLbl->setTextColor({216, 232, 246, 255});

    auto* menu = static_cast<Menu*>(content_->getChildByTag(kControls));
    auto* restart = button({224, 56}, "同种子重开", 20, [this](Ref*) {
        audio::AudioManager::instance().playSfx("confirm");
        submit(session::RestartAdventure{snapshot_.seed});
    }, true, {0.10f, 0.30f, 0.24f, 0.96f});
    restart->setPosition({350, 206});
    menu->addChild(restart);

    auto* newSeed = button({224, 56}, "新种子开始", 20, [this](Ref*) {
        audio::AudioManager::instance().playSfx("confirm");
        submit(session::RestartAdventure{snapshot_.seed + 1});
    }, true, {0.08f, 0.24f, 0.38f, 0.96f});
    newSeed->setPosition({596, 206});
    menu->addChild(newSeed);

    auto* backHome = button({200, 56}, "返回主菜单", 20, [this](Ref*) {
        audio::AudioManager::instance().playSfx("back");
        session_->disconnect();
        if (auto* scene = MainMenuScene::create(sessions_)) Director::getInstance()->replaceScene(scene);
    });
    backHome->setPosition({828, 206});
    menu->addChild(backHome);
}

} // namespace spire
