#include "scenes/GameSessionScene.hpp"
#include "spire/game/run/Adventure.hpp"

#include "platform/Viewport.hpp"
#include "scenes/Act1AssetCatalog.hpp"
#include "scenes/Act1MapView.hpp"
#include "scenes/AudioManager.hpp"
#include "scenes/BattleSkin.hpp"
#include "scenes/BattleStage.hpp"
#include "scenes/CombatHud.hpp"
#include "scenes/HandView.hpp"
#if SPIRE_ENABLE_LAN
#include "scenes/LanLobbyScene.hpp"
#endif
#include "scenes/MainMenuScene.hpp"
#include "scenes/PointerInput.hpp"
#include "scenes/ScreenSkin.hpp"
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

#include <algorithm>
#include <cmath>
#include <iterator>
#include <sstream>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;
using session::CardView;
constexpr int kControls = 100;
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

void addKey(Menu& menu, const std::string& text, Vec2 center, Size size, const ccMenuCallback& action,
            bool primary = false, bool enabled = true) {
    auto* item = skin::key(text, size, action, primary, enabled);
    item->setPosition(center);
    menu.addChild(item);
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

std::string battleArenaBackdropPath(const session::GameSnapshot& snapshot, bool darioPhase2Triggered) {
    for (const auto& e : snapshot.enemies) {
        if (e.archetypeId == "boss_dario") {
            return (e.phase >= 2 || darioPhase2Triggered)
                ? "backgrounds/bg_arena_boss_p2.png"
                : "backgrounds/bg_arena_boss_p1.png";
        }
        if (e.archetypeId == "compute_monopolist" || e.archetypeId == "security_paranoid"
            || e.archetypeId == "twins_discriminator" || e.archetypeId == "twins_generator") {
            return "backgrounds/bg_arena_parallel.png";
        }
    }
    int layer = 1;
    for (const auto& node : snapshot.mapNodes) {
        if (node.inProgress) {
            layer = node.layer;
            break;
        }
    }
    if (layer >= 7) return "backgrounds/bg_arena_boss_p1.png";
    if (layer >= 4) return "backgrounds/bg_arena_parallel.png";
    return "backgrounds/bg_arena_outer.png";
}

} // namespace

GameSessionScene* GameSessionScene::create(std::shared_ptr<session::IGameSession> session, session::SessionFactory sessions) {
    auto* scene = new (std::nothrow) GameSessionScene();
    if (scene) scene->sessions_ = std::move(sessions);
    if (scene && scene->sessions_ && scene->initWithSession(std::move(session))) { scene->autorelease(); return scene; }
    delete scene; return nullptr;
}

#if SPIRE_ENABLE_LAN
GameSessionScene* GameSessionScene::createForLan(std::shared_ptr<net::LanRoomController> lan, session::SessionFactory sessions) {
    if (!lan || !lan->activeSession()) return nullptr;
    auto* scene = new (std::nothrow) GameSessionScene();
    if (!scene) return nullptr;
    scene->sessions_ = std::move(sessions);
    auto session = lan->activeSession();
    scene->lan_ = std::move(lan);
    scene->lastLanRoomRevision_ = scene->lan_->view().roomRevision;
    if (scene->sessions_ && scene->initWithSession(std::move(session))) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}
#endif

bool GameSessionScene::initWithSession(std::shared_ptr<session::IGameSession> session) {
    if (!Scene::init() || !session) return false;
    session_ = std::move(session);
    snapshot_ = session_->snapshot();
    lastMotionBattleId_ = snapshot_.battleId;
    lastMotionEventEnd_ = snapshot_.eventEnd;
    auto* stage = BattleStage::create();
    if (!stage) return false;
    background_ = LayerColor::create({8, 11, 19, 255}); root_ = Node::create(); content_ = Node::create(); hand_ = HandView::create(*stage);
    gradient_ = LayerGradient::create();
    if (!background_ || !gradient_ || !root_ || !content_ || !hand_) return false;
    hand_->setImmediateSubmit(isLan());
#if SPIRE_ENABLE_LAN
    if (lan_) {
        _eventDispatcher->addEventListenerWithSceneGraphPriority(
            EventListenerCustom::create(platform::foregroundRestored, [this](EventCustom*) { syncBgm(); }), this);
    }
#endif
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
    addChild(stage);
    stage->addChild(background_);
    stage->addChild(root_);
    hand_->setHandlers([this](Vec2 point, game::TargetType type) { return resolveDropTarget(point, type); },
        [this](std::optional<game::ActorId> target) { return targetPosition(target); },
        [this](const CardView& card, std::optional<game::ActorId> target) { completeCardPlay(card, target); });
    if (!snapshot_.controlledPlayers.empty()) activePlayerId_ = snapshot_.controlledPlayers.front();
    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(platform::viewportChanged, [this](EventCustom*) {
            hand_->cancelGesture();
            layout();
        }), this);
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
    const float scale = platform::layout(*root_, *background_);
    const auto frame = background_->getContentSize();
    // Extend the backdrop through the side margins without stretching the playable canvas.
    const bool arena = snapshot_.phase == game::RunPhase::InBattle && !anyModalOpen();
    const float floorHeight = root_->getPositionY() - background_->getPositionY() + (210.f - kHeight * .5f) * scale;
    gradient_->setContentSize({frame.width, arena ? floorHeight : frame.height});
    if (arenaBackdrop_) {
        const Size tex = arenaBackdrop_->getContentSize();
        if (tex.width > 0.0f && tex.height > 0.0f) {
            const float coverScale = std::max(frame.width / tex.width, frame.height / tex.height);
            arenaBackdrop_->setScale(coverScale);
            arenaBackdrop_->setPosition({frame.width * 0.5f, frame.height * 0.5f});
        }
    }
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
    for (std::size_t i = offset; i < state.events.size(); ++i) {
        const auto& event = state.events[i];
        if (event.type == game::BattleEventType::CommandRejected && event.sourceId == game::kInvalidActorId) continue;
        logLines_.push_back(session::formatBattleEvent(event, state));
    }
    nextEventIndex_ = state.eventEnd;
}

void GameSessionScene::showError(session::SessionError error, const std::string& customMessage) {
    root_->removeChildByName("session-error");
    audio::AudioManager::instance().playSfx("reject");
    auto* toast = LayerColor::create(skin::ink, 536, 60);
    toast->setName("session-error");
    toast->setPosition({308, 552});
    toast->setCascadeOpacityEnabled(true);
    root_->addChild(toast, 55);
    auto* bar = skin::layer(*toast);
    bar->drawSolidRect({0,0}, {6,60}, Color4F(skin::alert));
    bar->drawSolidRect({10,45}, {28,48}, Color4F(skin::alert));
    skin::code(*toast, "ERR /", {35,30}, 19, skin::alert);
    const auto message = session::toString(error);
    std::string text = customMessage;
    if (text.empty()) text = message;
    else if (std::ranges::all_of(text, [](unsigned char ch) { return ch < 128; }))
        text = std::string(message) + "  /  " + text;
    skin::body(*toast, text, {108,30}, 18, {408,52}, skin::white);
    toast->runAction(Sequence::create(DelayTime::create(2.2f), FadeOut::create(0.4f), RemoveSelf::create(), nullptr));
}

void GameSessionScene::update(float dt) {
#if SPIRE_ENABLE_LAN
    if (lan_) {
        // Always poll non-blocking network I/O BEFORE any motion early return.
        lan_->poll(dt);
        const auto lv = lan_->view();
        if (lv.shouldReturnToLobby()) {
            if (auto* lobby = LanLobbyScene::create(sessions_, lan_)) {
                Director::getInstance()->replaceScene(lobby);
            }
            return;
        }
        if (lv.disconnected) {
            if (!lanDisconnectShown_) {
                lanDisconnectShown_ = true;
                pendingRequest_.reset();
                lanTimeoutWarned_ = false;
                motionRemaining_ = 0.0f;
                hand_->reset();
                refresh();
            }
            return;
        }
        if (pendingRequest_) {
            pendingRequest_->elapsed += dt;
            if (pendingRequest_->elapsed >= 8.0f && !lanTimeoutWarned_) {
                lanTimeoutWarned_ = true;
                showError(session::SessionError::InvalidRequest, "等待主机确认超时，可点击右上角退出房间");
                refresh();
            }
        }
        if (lv.roomRevision != lastLanRoomRevision_) {
            lastLanRoomRevision_ = lv.roomRevision;
            if (lv.phase == net::LanRoomPhase::Result && motionRemaining_ <= 0.0f) {
                refresh();
            }
        }
    }
#endif
    if (motionRemaining_ > 0) {
        motionRemaining_ -= dt;
        if (motionRemaining_ > 0) return;
        syncBgm();
        refresh();
    }
    const auto updates = session_->drainUpdates();
    for (const auto& update : updates) {
        mergeLog(update.snapshot);
#if SPIRE_ENABLE_LAN
        if (pendingRequest_) {
            const bool matchedSelf = update.context.playerId == pendingRequest_->playerId
                && update.context.id == pendingRequest_->requestId;
            const bool battleChanged = update.snapshot.battleId != snapshot_.battleId;
            const bool battleFinished = update.snapshot.battlePhase == game::BattlePhase::Victory
                || update.snapshot.battlePhase == game::BattlePhase::Defeat;
            if (matchedSelf) {
                if (update.accepted && pendingRequest_->card && hud_) {
                    hud_->animateCardEffect(*pendingRequest_->card, pendingRequest_->previousHp,
                                            pendingRequest_->playerId, update.snapshot);
                }
                pendingRequest_.reset();
                lanTimeoutWarned_ = false;
            } else if (battleChanged || battleFinished) {
                pendingRequest_.reset();
                lanTimeoutWarned_ = false;
            }
        }
#endif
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
        } else if (update.snapshot.eventEnd > lastMotionEventEnd_) {
            if (update.accepted && hud_ && modal_ == ModalKind::None && !snapshot_.selection) {
                motionRemaining_ = std::max(motionRemaining_, hud_->playMotion(snapshot_, update.snapshot));
            }
            if (update.accepted && snapshot_.selection && snapshot_.selection->kind == game::SelectionKind::ExhaustHand
                && snapshot_.selection->playerId == activePlayerId_ && !update.snapshot.selection) {
                const auto& after = update.snapshot;
                for (std::size_t i = 0; i < after.events.size(); ++i) {
                    const auto& event = after.events[i];
                    if (after.eventBegin + i >= lastMotionEventEnd_ && event.type == game::BattleEventType::CardMoved
                        && event.toPile == game::PileType::Exhaust && event.sourceId == activePlayerId_) {
                        hand_->exhaustSelected(event.cardUid, selectionCenter_);
                        break;
                    }
                }
            }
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

void GameSessionScene::submit(session::Request request, std::optional<session::CardView> playedCard,
                              std::unordered_map<game::ActorId, int> previousHp) {
    if (submitting_ || motionRemaining_ > 0) return;
#if SPIRE_ENABLE_LAN
    if (lan_) {
        const auto lv = lan_->view();
        if (pendingRequest_ || lv.disconnected || lv.phase != net::LanRoomPhase::InBattle) return;
    }
#endif
    if (mapView_) {
        mapScrollY_ = mapView_->scrollY();
        mapSelectedNodeId_ = mapView_->selectedNodeId();
    }
    submitting_ = true;
    const auto player = std::holds_alternative<session::SelectCard>(request) && snapshot_.selection
        ? snapshot_.selection->playerId : activePlayerId_;
    const auto context = session_->nextContext(player);
#if SPIRE_ENABLE_LAN
    if (lan_) {
        pendingRequest_ = PendingRequest{
            .playerId = context.playerId,
            .requestId = context.id,
            .card = std::move(playedCard),
            .previousHp = std::move(previousHp),
            .elapsed = 0.0f,
        };
        lanTimeoutWarned_ = false;
    }
#else
    (void)playedCard;
    (void)previousHp;
#endif
    session_->submit(context, std::move(request));
    submitting_ = false;
    update(0);
#if SPIRE_ENABLE_LAN
    if (lan_ && pendingRequest_ && motionRemaining_ <= 0.0f) {
        refresh();
    }
#endif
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
#if SPIRE_ENABLE_LAN
    if (lan_) {
        submit(session::PlayCard{card.uid, requestTarget}, card, std::move(previousHp));
        return;
    }
#endif
    const auto previousRevision = snapshot_.revision;
    submit(session::PlayCard{card.uid, requestTarget});
    if (hud_ && snapshot_.revision != previousRevision) hud_->animateCardEffect(card, previousHp, activePlayerId_, snapshot_);
}

bool GameSessionScene::canAct() const {
#if SPIRE_ENABLE_LAN
    if (lan_) {
        const auto lv = lan_->view();
        if (pendingRequest_ || lv.disconnected || lv.phase != net::LanRoomPhase::InBattle) return false;
    }
#endif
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

    const bool battle = snapshot_.phase == game::RunPhase::InBattle;
    const bool map = snapshot_.phase == game::RunPhase::ChoosingNode;
    const bool modal = anyModalOpen();
    const bool arena = battle && !modal;
    const Color3B navy{0, 0, 60};
    background_->setColor(navy);
    bool arenaArtVisible = false;
    if (arena) {
        const std::string desiredPath = battleArenaBackdropPath(snapshot_, darioPhase2MusicTriggered_);
        if (!arenaBackdrop_ || arenaBackdropPath_ != desiredPath) {
            if (arenaBackdrop_) {
                arenaBackdrop_->removeFromParent();
                arenaBackdrop_ = nullptr;
            }
            arenaBackdropPath_.clear();
            if (auto* sprite = Sprite::create(desiredPath)) {
                arenaBackdrop_ = sprite;
                arenaBackdropPath_ = desiredPath;
                background_->addChild(arenaBackdrop_, 1);
            }
        }
        if (arenaBackdrop_) {
            arenaBackdrop_->setVisible(true);
            arenaArtVisible = true;
        }
    } else if (arenaBackdrop_) {
        arenaBackdrop_->setVisible(false);
    }
    gradient_->setVisible(!arenaArtVisible);
    gradient_->setStartColor(arena ? navy : map && !modal ? Color3B{64, 0, 64} : Color3B(skin::sky));
    gradient_->setEndColor(arena ? Color3B{82, 102, 0} : map && !modal ? Color3B{0, 8, 140} : Color3B(skin::deep));
    layout();
    if (modal || (!map && !battle)) skin::traces(*content_);

    // Modal pages replace the interactive layer, including the map's scroll listener.
    hand_->setResolving(modal);
    if (modal) {
        hand_->hideForModal();
        renderModal();
        return;
    }

    auto* menu = tapMenu();
    menu->setPosition(Vec2::ZERO);
    content_->addChild(menu, 12, kControls);

    const auto goHome = [this](Ref*) {
        audio::AudioManager::instance().playSfx("back");
#if SPIRE_ENABLE_LAN
        if (lan_) {
            lan_->leaveRoom();
            if (auto* scene = LanLobbyScene::create(sessions_, lan_)) Director::getInstance()->replaceScene(scene);
            return;
        }
#endif
        session_->disconnect();
        if (auto* scene = MainMenuScene::create(sessions_)) Director::getInstance()->replaceScene(scene);
    };
    auto* home = skin::key(isLan() ? "退出房间" : "主菜单", {104, 40}, goHome);
    home->setPosition({1086, 785});
    menu->addChild(home);

    auto* audioBtn = skin::key("音量", {84, 40}, [this](Ref*) {
        audio::AudioManager::instance().playSfx("click");
        modal_ = ModalKind::Audio;
        refresh();
    });
    audioBtn->setPosition({976, 785});
    menu->addChild(audioBtn);

    if (snapshot_.phase == game::RunPhase::InBattle || !logLines_.empty()) {
        auto* log = skin::key("战斗日志", {104, 40}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("click");
            modal_ = ModalKind::Log;
            logPage_ = 0;
            refresh();
        });
        log->setPosition({866, 785});
        menu->addChild(log);
    }

    if (battle) {
        auto* drawBtn = skin::key("抽牌堆", {92, 40}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("click");
            modal_ = ModalKind::DrawPile;
            drawPilePage_ = 0;
            refresh();
        });
        drawBtn->setPosition({758, 785});
        menu->addChild(drawBtn);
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

    const bool finished = snapshot_.battlePhase == game::BattlePhase::Victory || snapshot_.battlePhase == game::BattlePhase::Defeat;
    if (snapshot_.phase != game::RunPhase::InBattle || (finished && snapshot_.mode == session::GameMode::StandaloneBattle)) {
        hand_->reset(); hand_->setVisible(false); return;
    }
    hand_->setVisible(true);
    std::vector<CardView> hand;
    std::copy_if(snapshot_.hand.begin(), snapshot_.hand.end(), std::back_inserter(hand),
        [this](const auto& card) { return card.ownerId == activePlayerId_; });
#if SPIRE_ENABLE_LAN
    if (pendingRequest_ && pendingRequest_->card) {
        std::erase_if(hand, [this](const auto& card) { return card.uid == pendingRequest_->card->uid; });
    }
#endif
    hand_->setCards(std::move(hand), canAct());
}

void GameSessionScene::renderModal() {
    auto& pageRoot = *content_;
    auto* menu = tapMenu();
    menu->setPosition(Vec2::ZERO);
    pageRoot.addChild(menu, 2);

#if SPIRE_ENABLE_LAN
    if (isLanDisconnected()) {
        const auto lv = lan_->view();
        skin::heading(pageRoot, "LAN  //  DISCONNECTED", "联机连接已中断");
        auto* box = skin::layer(pageRoot);
        skin::plate(*box, {576, 420}, {724, 264}, 19, Color4F(skin::alert));
        skin::plate(*box, {576, 420}, {720, 260}, 18, skin::panel);
        box->drawSolidRect({234, 546}, {918, 550}, Color4F(skin::alert));
        const std::string reason = lv.disconnectReason.empty() ? "网络连接已关闭" : lv.disconnectReason;
        skin::caption(pageRoot, reason, {576, 466}, 23, 660, skin::white, 72);
        skin::caption(pageRoot, "当前对局已停止，请返回大厅重新建房或加入。", {576, 404}, 17, 660, skin::muted);
        addKey(*menu, "返回联机大厅", {456, 336}, {214, 52}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("confirm");
            lan_->clearDisconnectNotice();
            if (auto* scene = LanLobbyScene::create(sessions_, lan_)) Director::getInstance()->replaceScene(scene);
        }, true);
        addKey(*menu, "返回主菜单", {696, 336}, {190, 52}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("back");
            lan_->leaveRoom();
            if (auto* scene = MainMenuScene::create(sessions_)) Director::getInstance()->replaceScene(scene);
        });
        return;
    }
#endif

    if (modal_ != ModalKind::None) {
        addKey(*menu, platform::touchFirst() ? "关闭" : "关闭  /  ESC", {1026,779}, {148,46}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("close");
            modal_ = ModalKind::None;
            refresh();
        });
    }
    if (modal_ == ModalKind::Audio) {
        skin::heading(pageRoot, "AUDIO  //  MIXER", "音量控制");
        auto& mixer = audio::AudioManager::instance();
        const auto channel = [&](bool music, float y) {
            const bool muted = music ? mixer.isMusicMuted() : mixer.isSfxMuted();
            const float gain = music ? mixer.musicVolume() : mixer.sfxVolume();
            const auto accent = muted ? skin::muted : music ? skin::lime : skin::cyan;
            skin::code(pageRoot, music ? "01   BGM" : "02   SFX", {52,y+56}, 17, accent);
            skin::caption(pageRoot, music ? "音乐与环境声" : "战斗与界面音效", {52,y}, 27, 214)->setAnchorPoint({0,.5f});
            const auto level = std::to_string(std::lround(gain*100)) + "%";
            skin::caption(pageRoot, muted ? "已静音" : level, {1098,y+54}, 36, 140, accent)->setAnchorPoint({1,.5f});
            auto* meter = skin::layer(pageRoot);
            for (int i = 0; i < 20; ++i) {
                const float x = 351.f + 26*i;
                const float filled = muted ? 0 : std::clamp(20*gain-i, 0.f, 1.f);
                meter->drawSolidRect({x,y-15}, {x+21,y+15}, skin::line);
                if (filled > 0) meter->drawSolidRect({x,y-15}, {x+21*filled,y+15}, Color4F(accent));
            }
            for (int direction : {-1, 1}) {
                addKey(*menu, direction < 0 ? "−10%" : "+10%", {direction < 0 ? 298.f : 919.f, y},
                       {80,50}, [this, music, direction](Ref*) {
                    auto& manager = audio::AudioManager::instance();
                    if (music) manager.setMusicVolume(manager.musicVolume() + .1f*direction);
                    else {
                        manager.setSfxVolume(manager.sfxVolume() + .1f*direction);
                        manager.playSfx("click");
                    }
                    refresh();
                }, false, direction < 0 ? gain > 0 : gain < 1);
            }
            addKey(*menu, muted ? "取消静音" : "静音", {1037,y}, {126,50}, [this,music](Ref*) {
                auto& manager = audio::AudioManager::instance();
                if (music) manager.setMusicMuted(!manager.isMusicMuted());
                else manager.setSfxMuted(!manager.isSfxMuted());
                refresh();
            }, muted);
        };
        channel(true, 526);
        channel(false, 316);
        const auto& track = audio::AudioManager::bgmSpec(mixer.currentBgmScene());
        skin::code(pageRoot, "TRACK  //", {52,115}, 17);
        skin::body(pageRoot, std::string(track.sceneName) + "   /   " + track.targetTitle, {176,115}, 19, {916,54});
        return;
    }

    if (modal_ == ModalKind::Relics) {
        skin::heading(pageRoot, "INVENTORY  //  RELICS", "持有遗物");
        const auto& relics = snapshot_.relics;
        const auto limits = "新增  " + std::to_string(snapshot_.newRelicsAcquired) + " / 3      付费  " +
                            std::to_string(snapshot_.paidRelicsPurchased) + " / 1";
        skin::caption(pageRoot, limits, {1100,727}, 19, 380, skin::lime)->setAnchorPoint({1,.5f});
        if (relics.empty()) skin::caption(pageRoot, "尚未获得遗物", {576,389}, 23, 580, skin::muted);
        for (std::size_t i = 0; i < relics.size(); ++i) {
            const auto& relic = relics[i];
            const bool single = relics.size() == 1;
            const float x = single ? 290.f : 145.f + 528*(i%2);
            const float y = relics.size() <= 2 ? 394.f : 535.f - 287*(i/2);
            const float radius = single ? 146.f : 73.f;
            auto* rings = skin::layer(pageRoot);
            rings->drawSolidCircle({x,y}, radius, 0, 80, skin::panel);
            rings->drawCircle({x,y}, radius, 0, 80, false, Color4F(skin::cyan));
            rings->drawSolidRect({x+radius-6,y-3}, {x+radius+6,y+3}, Color4F(skin::lime));
            if (auto* icon = Sprite::create(relic.iconPath)) {
                fit(icon, {radius*1.4f,radius*1.4f});
                icon->setPosition({x,y});
                pageRoot.addChild(icon);
            }
            const float left = x + radius + (single ? 74.f : 27.f);
            const float width = single ? 520.f : 315.f;
            skin::code(pageRoot, "0" + std::to_string(i+1) + " / " + relic.id, {left,y+61}, 16);
            skin::caption(pageRoot, relic.name, {left,y+15}, single ? 37.f : 26.f, width)->setAnchorPoint({0,.5f});
            skin::body(pageRoot, relic.description, {left,y-50}, single ? 21.f : 17.f, {width,82});
        }
        return;
    }

    const bool log = modal_ == ModalKind::Log;
    const bool deck = modal_ == ModalKind::Deck;
    const bool drawPile = modal_ == ModalKind::DrawPile;
    std::vector<CardView> viewCards;
    if (deck) {
        viewCards = session::deckCards(snapshot_);
    } else if (drawPile) {
        std::copy_if(snapshot_.drawPile.begin(), snapshot_.drawPile.end(), std::back_inserter(viewCards),
                     [this](const CardView& c) { return c.ownerId == activePlayerId_; });
    }
    const auto& cards = (log || deck || drawPile) ? viewCards : snapshot_.selection->candidates;
    const auto count = log ? logLines_.size() : cards.size();
    const std::size_t size = log ? 14 : 10;
    auto& page = log ? logPage_ : deck ? deckPage_ : drawPile ? drawPilePage_ : selectionPage_;
    const auto [pages, start, shown] = session::pageRange(count, size, page);
    page = start / size;
    if (pages > 1) {
        addKey(*menu, "上一页", {360,49}, {136,44}, [this,&page](Ref*) { --page; refresh(); }, false, page > 0);
        addKey(*menu, "下一页", {792,49}, {136,44}, [this,&page](Ref*) { ++page; refresh(); }, false, page+1 < pages);
        skin::caption(pageRoot, std::to_string(page+1) + "   /   " + std::to_string(pages), {576,49}, 19, 190, skin::lime);
    }
    skin::caption(pageRoot, std::to_string(count) + (log ? " 条记录" : " 张卡牌"), {1100,726}, 20, 180,
                  skin::lime)->setAnchorPoint({1,.5f});
    if (log) {
        skin::heading(pageRoot, "TRACE  //  LATEST FIRST", "战斗日志");
        if (!count) skin::caption(pageRoot, "暂无战斗记录", {576,389}, 23, 580, skin::muted);
        auto* rail = skin::layer(pageRoot);
        for (std::size_t i = 0; i < shown; ++i) {
            const auto index = count - start - i;
            const float y = 648.f - 41*i;
            if (i % 2 == 0) rail->drawSolidRect({52,y-20}, {1100,y+20}, {.14f,.19f,.63f,.24f});
            skin::code(pageRoot, "#" + std::to_string(index), {70,y}, 17, skin::muted);
            skin::code(pageRoot, ">", {149,y}, 22, i == 0 ? skin::lime : skin::cyan);
            skin::body(pageRoot, logLines_[index-1], {190,y}, 18, {890,40}, i == 0 ? skin::lime : skin::white);
        }
        return;
    }

    bool allowed = false;
    const bool readOnlyCards = deck || drawPile;
    if (deck) {
        skin::heading(pageRoot, "INVENTORY  //  DECK", "冒险牌组");
    } else if (drawPile) {
        skin::heading(pageRoot, "BATTLE  //  DRAW PILE (UNORDERED)", "抽牌堆（无序展示）");
        if (cards.empty()) skin::caption(pageRoot, "抽牌堆为空", {576,389}, 23, 580, skin::muted);
    } else {
        const auto& selection = *snapshot_.selection;
        skin::heading(pageRoot, "BATTLE  //  SELECT", std::string(session::selectionTitle(selection.kind)));
        addKey(*menu, "战斗日志", {1026,779}, {148,46}, [this](Ref*) { modal_ = ModalKind::Log; logPage_ = 0; refresh(); });
        const auto& ids = snapshot_.controlledPlayers;
        const bool ownsSelection = std::ranges::find(ids, selection.playerId) != ids.end();
        allowed = ownsSelection;
        if (!ownsSelection) {
            const auto index = playerIndex(snapshot_, selection.playerId);
            const auto name = index < snapshot_.battlePlayers.size() ? snapshot_.battlePlayers[index].name : "队友";
            skin::caption(pageRoot, "等待 " + name + " 选牌", {576,781}, 18, 510, skin::lime);
        }
#if SPIRE_ENABLE_LAN
        else if (pendingRequest_) {
            allowed = false;
            skin::caption(pageRoot, "已提交选牌，等待主机确认...", {576,781}, 18, 510, skin::cyan);
        }
#endif
    }
    const bool large = !readOnlyCards && shown <= 4;
    const Size cardSize = large ? Size{220,330} : Size{174,261};
    for (std::size_t i = 0; i < shown; ++i) {
        const auto& card = cards[start+i];
        const float offset = static_cast<float>(i%5) - (std::min<std::size_t>(shown,5)-1)*.5f;
        const Vec2 center{576 + offset*(large ? 261 : 215), shown <= 5 ? 385.f : 523.f - 292*(i/5)};
        if (readOnlyCards) {
            auto* face = battleui::cardFace(card, cardSize, true);
            face->setPosition(center);
            pageRoot.addChild(face);
        } else {
            auto* item = cardButton(card, cardSize, [this, uid = card.uid, center](Ref*) {
                selectionCenter_ = center;
                submit(session::SelectCard{uid});
            }, allowed);
            item->setPosition(center);
            menu->addChild(item);
        }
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
    if (!isLan() && !anyModalOpen()) {
        selected = [this](game::ActorId id) { if (!hand_->isPlaying() && motionRemaining_ <= 0) selectPlayer(id); };
    }
    hud_->render(snapshot_, activePlayerId_, std::move(selected));

#if SPIRE_ENABLE_LAN
    if (lan_) {
        const auto lv = lan_->view();
        // Keep strictly left of BattleSkin::roundPlate (x >= 461) and above BattleSkin::health labels (y <= 732).
        auto* strip = DrawNode::create();
        skin::plate(*strip, {236.0f, 780.0f}, {418.0f, 58.0f}, 9.0f, Color4F(skin::cyan));
        skin::plate(*strip, {236.0f, 780.0f}, {414.0f, 54.0f}, 8.0f, skin::panel);
        strip->drawSolidRect({36.0f, 753.0f}, {118.0f, 755.0f}, Color4F(skin::lime));
        content_->addChild(strip, 2);

        std::string header = std::string("LAN  //  ")
            + (lv.role == net::LanRole::Host ? "房主 P1" : "访客 P2")
            + " · " + (snapshot_.battleId.empty() ? "-" : snapshot_.battleId);
        if (pendingRequest_) header += " · 确认中...";
        auto* hdr = skin::caption(*content_, header, {40.0f, 793.0f}, 13.5f, 392.0f, skin::cyan, 20.0f,
                                  platform::FontRole::Body);
        hdr->setAnchorPoint({0.0f, 0.5f});
        hdr->setHorizontalAlignment(TextHAlignment::LEFT);
        hdr->setLocalZOrder(4);

        std::ostringstream oss;
        for (std::size_t i = 0; i < snapshot_.battlePlayers.size() && i < 2; ++i) {
            if (i > 0) oss << "   |   ";
            const auto& bp = snapshot_.battlePlayers[i];
            const bool isSelf = (bp.id == activePlayerId_);
            const int hp = i < snapshot_.hp.size() ? snapshot_.hp[i] : 0;
            const int en = i < snapshot_.energy.size() ? snapshot_.energy[i] : 0;
            const int maxEn = i < snapshot_.maxEnergy.size() ? snapshot_.maxEnergy[i] : bp.maxEnergy;
            const bool ended = i < snapshot_.endedTurn.size() ? snapshot_.endedTurn[i] : false;
            const std::string turnState = hp <= 0 ? "阵亡" : (ended ? "已结束" : "行动中");
            oss << (isSelf ? "[本机]" : "[队友]") << " P" << (i + 1)
                << " 能" << en << "/" << maxEn
                << " " << turnState;
        }
        auto* row = skin::caption(*content_, oss.str(), {40.0f, 767.0f}, 12.5f, 392.0f, skin::white, 20.0f,
                                  platform::FontRole::Body);
        row->setAnchorPoint({0.0f, 0.5f});
        row->setHorizontalAlignment(TextHAlignment::LEFT);
        row->setLocalZOrder(4);
    }
#endif

    if (snapshot_.mode == session::GameMode::SoloAdventure && !snapshot_.relics.empty()) {
        for (std::size_t i = 0; i < snapshot_.relics.size(); ++i) {
            if (auto* icon = Sprite::create(snapshot_.relics[i].iconPath)) {
                fit(icon, {34.0f, 34.0f});
                icon->setPosition({34.0f + static_cast<float>(i) * 40.0f, 785.0f});
                content_->addChild(icon, 6);
            }
        }
        skin::caption(*content_, std::to_string(snapshot_.gold) + " 金",
                      {48.f + snapshot_.relics.size()*40.f,785}, 16, 115, skin::lime)->setAnchorPoint({0,.5f});
    }

    const bool won = snapshot_.battlePhase == game::BattlePhase::Victory;
    const bool finished = won || snapshot_.battlePhase == game::BattlePhase::Defeat;
    if (finished && snapshot_.mode == session::GameMode::StandaloneBattle) {
#if SPIRE_ENABLE_LAN
        if (lan_) {
            const auto lv = lan_->view();
            const Color4F accent(won ? skin::lime : skin::alert);
            auto* panel = DrawNode::create();
            skin::plate(*panel, {576.0f, 268.0f}, {664.0f, 248.0f}, 17.0f, accent);
            skin::plate(*panel, {576.0f, 268.0f}, {660.0f, 244.0f}, 16.0f, skin::panel);
            panel->drawSolidRect({264.0f, 386.0f}, {888.0f, 390.0f}, accent);
            content_->addChild(panel, 3);

            auto* title = skin::caption(*content_, won ? "合作战斗胜利！" : "合作战斗失败",
                                        {576.0f, 348.0f}, 36.0f, 520.0f, won ? skin::lime : skin::alert);
            title->setLocalZOrder(4);
            auto* sub = skin::caption(*content_, "战斗编号：" + snapshot_.battleId + " · 双方确认后将返回房间并清空准备",
                                      {576.0f, 300.0f}, 16.0f, 610.0f, skin::muted);
            sub->setLocalZOrder(4);

            const std::string p1Ack = lv.seats[0].returnConfirmed ? "P1 已确认返回" : "P1 等待确认";
            const std::string p2Ack = lv.seats[1].returnConfirmed ? "P2 已确认返回" : "P2 等待确认";
            auto* ackLbl = skin::caption(*content_, p1Ack + "　｜　" + p2Ack, {576.0f, 260.0f}, 18.0f, 560.0f, skin::cyan);
            ackLbl->setLocalZOrder(4);

            const std::string confirmText = lv.canConfirmReturn ? "返回房间（再战）" : "已确认 · 等待队友...";
            auto* backRoom = skin::key(confirmText, {236, 52}, [this](Ref*) {
                audio::AudioManager::instance().playSfx("confirm");
                lan_->confirmReturnToLobby();
                refresh();
            }, true, lv.canConfirmReturn);
            backRoom->setPosition({446, 194});
            menu->addChild(backRoom);

            auto* leaveBtn = skin::key("离开房间", {196, 52}, [this](Ref*) {
                audio::AudioManager::instance().playSfx("back");
                lan_->leaveRoom();
                if (auto* scene = LanLobbyScene::create(sessions_, lan_)) Director::getInstance()->replaceScene(scene);
            });
            leaveBtn->setPosition({706, 194});
            menu->addChild(leaveBtn);
            return;
        }
#endif
        skin::caption(*content_, won ? "战斗胜利" : "战斗失败", {576,576}, 40, 460, won ? skin::lime : skin::alert);
        auto* restart = skin::key("重新开始", {200, 56}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("confirm");
            const auto& players = snapshot_.battlePlayers;
            if (players.size() == 2) submit(session::StartCoopBattle{{players[0], players[1]}, snapshot_.seed});
            else if (players.size() == 1) submit(session::StartBattle{players.front(), snapshot_.seed});
        }, true);
        restart->setPosition({576, 204}); menu->addChild(restart);
        return;
    }
    auto* end = skin::key("结束回合", {124, 50}, [this](Ref*) {
        if (!hand_->isPlaying() && canAct()) {
            audio::AudioManager::instance().playSfx("end_turn");
            submit(session::EndTurn{});
        }
    }, true, canAct());
    end->setPosition({1076, 225});
    menu->addChild(end);
    if (finished) {
        end->setVisible(false);
        auto* next = skin::key(won ? "领取战利品 / 继续" : "查看结算", {228, 56}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("confirm");
            submit(session::ContinueAfterBattle{});
        }, true);
        next->setPosition({576, 480}); menu->addChild(next);
    }
}

void GameSessionScene::renderReward() {
    skin::heading(*content_, "VICTORY  //  REWARD", "战斗胜利");
    skin::caption(*content_, "+" + std::to_string(snapshot_.lastRewardGold) + " 金", {790,728}, 34, 190, skin::lime);
    skin::caption(*content_, "余额   " + std::to_string(snapshot_.gold) + " 金", {1100,728}, 19, 182)->setAnchorPoint({1,.5f});
    if (snapshot_.lastRewardRelic) {
        const auto& relic = *snapshot_.lastRewardRelic;
        if (auto* icon = Sprite::create(relic.iconPath)) {
            fit(icon, {54,54});
            icon->setPosition({81,633});
            content_->addChild(icon);
        }
        skin::body(*content_, "获得遗物  /  " + relic.name + "    " + relic.description,
                   {128,633}, 18, {962,62}, skin::cyan);
    } else if (snapshot_.lastRewardGold == game::AdventureRun::kEliteCombatGold + game::AdventureRun::kRelicCompensation) {
        skin::caption(*content_, "本次金币含遗物补偿 +40 金", {576,633}, 20, 720, skin::cyan);
    }
    auto* menu = static_cast<Menu*>(content_->getChildByTag(kControls));
    for (std::size_t i = 0; i < snapshot_.rewards.size(); ++i) {
        const auto& card = snapshot_.rewards[i];
        auto* item = cardButton(card, {240, 360}, [this, i](Ref*) {
            audio::AudioManager::instance().playSfx("reward");
            submit(session::SelectReward{i});
        });
        const float x = 260.f + static_cast<float>(i) * 316;
        skin::code(*content_, "0" + std::to_string(i+1) + "  /", {x-119,183}, 18);
        item->setPosition({x,392});
        menu->addChild(item);
        item->runAction(Sequence::create(DelayTime::create(static_cast<float>(i) * 0.07f),
            EaseSineOut::create(MoveBy::create(0.18f, Vec2{0, 14})),
            EaseSineInOut::create(MoveBy::create(0.18f, Vec2{0, -14})), nullptr));
    }
    skin::body(*content_, "选择一张卡牌加入牌组", {52,90}, 22, {610,52}, skin::white);
    addKey(*menu, "跳过选牌", {1002,90}, {196,52}, [this](Ref*) {
        audio::AudioManager::instance().playSfx("back");
        submit(session::SkipReward{});
    });
}

void GameSessionScene::renderResult() {
    const bool victory = snapshot_.phase == game::RunPhase::Victory;
    const auto accent = victory ? skin::lime : skin::alert;
    skin::heading(*content_, victory ? "ACT 01  //  ACCESS GRANTED" : "ACT 01  //  CONNECTION LOST",
                  victory ? "第一章通关" : "突袭失败");
    skin::code(*content_, "SEED  /  " + std::to_string(snapshot_.seed), {1100,727}, 18)->setAnchorPoint({1,.5f});
    auto* grid = skin::layer(*content_);
    skin::code(*content_, "ROUTE  //", {52,630}, 18);
    skin::caption(*content_, std::to_string(snapshot_.completedNodes) + " / 11", {52,541}, 95, 340, accent)
        ->setAnchorPoint({0,.5f});
    skin::caption(*content_, snapshot_.heroName, {52,443}, 30, 241)->setAnchorPoint({0,.5f});
    skin::code(*content_, "HP   " + std::to_string(snapshot_.heroHp) + " / " + std::to_string(snapshot_.heroMaxHp),
               {52,393}, 22, accent);
    skin::body(*content_, "胜场  " + std::to_string(snapshot_.battlesWon) + "    精英  " + std::to_string(snapshot_.elitesWon),
               {52,329}, 20, {317,42}, skin::white);
    skin::body(*content_, "余额  " + std::to_string(snapshot_.gold) + " 金", {52,276}, 20, {317,42}, skin::white);
    skin::code(*content_, "IN  +" + std::to_string(snapshot_.goldEarnedTotal) + "    OUT  -" +
               std::to_string(snapshot_.goldSpentTotal), {52,235}, 17, skin::muted);
    grid->drawSolidRect({392,202}, {393,642}, skin::line);
    skin::caption(*content_, "行动路线", {447,626}, 21, 170, skin::cyan)->setAnchorPoint({0,.5f});
    std::ostringstream route;
    for (std::size_t i = 0; i < snapshot_.visitedPath.size(); ++i) {
        if (i) route << "   /   ";
        const auto id = snapshot_.visitedPath[i];
        const auto it = std::ranges::find(snapshot_.mapNodes, id, &session::MapNodeView::id);
        if (it != snapshot_.mapNodes.end()) route << it->title;
        else route << "#" << id;
    }
    skin::body(*content_, snapshot_.visitedPath.empty() ? "未记录" : route.str(), {447,550}, 17, {651,104}, skin::white);
    skin::caption(*content_, "持有遗物", {447,454}, 21, 170, skin::cyan)->setAnchorPoint({0,.5f});
    for (std::size_t i = 0; i < snapshot_.relics.size(); ++i) {
        const auto& relic = snapshot_.relics[i];
        const float x = 464.f + 164*i;
        if (auto* icon = Sprite::create(relic.iconPath)) {
            fit(icon, {37,37});
            icon->setPosition({x,407});
            content_->addChild(icon);
        }
        skin::body(*content_, relic.name, {x+24,407}, 16, {116,44}, skin::white);
    }
    skin::caption(*content_, "最终牌组", {447,343}, 21, 170, skin::cyan)->setAnchorPoint({0,.5f});
    skin::body(*content_, session::formatDeck(snapshot_), {447,267}, 17, {651,110}, skin::white);
    grid->drawSolidRect({52,165}, {1100,166}, skin::line);
    auto* menu = static_cast<Menu*>(content_->getChildByTag(kControls));
    addKey(*menu, "返回主菜单", {145,87}, {186,56}, [this](Ref*) {
        audio::AudioManager::instance().playSfx("back");
        session_->disconnect();
        if (auto* scene = MainMenuScene::create(sessions_)) Director::getInstance()->replaceScene(scene);
    });
    addKey(*menu, "同种子重开", {753,87}, {212,56}, [this](Ref*) {
        audio::AudioManager::instance().playSfx("confirm");
        submit(session::RestartAdventure{snapshot_.seed});
    });
    addKey(*menu, "新种子开始", {994,87}, {212,56}, [this](Ref*) {
        audio::AudioManager::instance().playSfx("confirm");
        submit(session::RestartAdventure{snapshot_.seed + 1});
    }, true);
}

} // namespace spire
