#include "scenes/CombatHud.hpp"

#include "scenes/Act1AssetCatalog.hpp"
#include "scenes/AudioManager.hpp"
#include "scenes/BattleMotionPlan.hpp"
#include "scenes/BattleSkin.hpp"
#include "scenes/TimelineSprite.hpp"
#include "scenes/VfxOverlay.hpp"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCLayer.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCSprite.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerMouse.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace spire {
namespace {
using namespace cocos2d;
using session::CardView;
constexpr float kWidth = 1152.0f;
constexpr float kGroundY = 451.0f;

Label* label(Node& parent, const std::string& text, float size, Vec2 pos, Color4B color = {235, 239, 248, 255}) {
    auto* node = Label::createWithSystemFont(text, "Microsoft YaHei", size);
    node->setPosition(pos);
    node->setTextColor(color);
    node->setHorizontalAlignment(TextHAlignment::CENTER);
    parent.addChild(node);
    return node;
}

float actorX(std::size_t index, std::size_t count, bool enemy) {
    const float left = count <= 1 ? 288.f : 151.f + static_cast<float>(index) * 268.f / static_cast<float>(count - 1);
    return enemy ? kWidth - left : left;
}

std::string characterPath(game::CharacterId character) {
    return character == game::CharacterId::BigFatFish ? "characters/big_fat_fish/" : "characters/small_fat_fish/";
}

int currentHp(const session::GameSnapshot& snapshot, game::ActorId id) {
    if (const auto* enemy = session::findEnemy(snapshot, id)) return enemy->hp;
    for (std::size_t i = 0; i < snapshot.battlePlayers.size(); ++i)
        if (snapshot.battlePlayers[i].id == id) return i < snapshot.hp.size() ? snapshot.hp[i] : 0;
    return 0;
}

std::string formatIntentText(const session::EnemyIntentView& intent) {
    switch (intent.kind) {
    case game::EnemyIntentKind::Attack:
    case game::EnemyIntentKind::HeavyAttack:
    case game::EnemyIntentKind::Rage:
        return intent.label + " " + std::to_string(intent.damage);
    case game::EnemyIntentKind::AttackDefend:
        return intent.label + " " + std::to_string(intent.damage) + " / 盾 " + std::to_string(intent.secondaryValue);
    case game::EnemyIntentKind::Defend:
        return intent.label + " 盾 " + std::to_string(intent.secondaryValue);
    case game::EnemyIntentKind::AllyDefend:
        return intent.label + " 护友 " + std::to_string(intent.secondaryValue);
    case game::EnemyIntentKind::Charge:
    case game::EnemyIntentKind::Stun:
    case game::EnemyIntentKind::Buff:
    case game::EnemyIntentKind::Debuff:
        return intent.label;
    }
    return intent.label;
}

std::string enemyActionToTimelineClip(std::string_view actionKey) {
    if (actionKey == "cache_hermit_crab_write") return "guard";
    if (actionKey == "cache_hermit_crab_release") return "attack";
    if (actionKey == "retry_jellyfish_1" || actionKey == "retry_jellyfish_2") return "charge";
    if (actionKey == "retry_jellyfish_3") return "attack";
    if (actionKey == "concurrent_operator_answer") return "answer";
    if (actionKey == "concurrent_operator_overload" || actionKey == "concurrent_operator_disconnect") return "attack";
    if (actionKey == "archive_destroyer_scan") return "scan";
    if (actionKey == "archive_destroyer_devour") return "output";
    if (actionKey == "archive_destroyer_distill") return "attack";
    if (actionKey == "patch_octopus_support") return "support";
    if (actionKey == "patch_octopus_whip") return "attack";
    if (actionKey == "compute_monopolist_matmul") return "attack";
    if (actionKey == "compute_monopolist_expand") return "expand";
    if (actionKey == "compute_monopolist_infer") return "slam";
    if (actionKey == "compute_monopolist_oom") return "cool";
    if (actionKey == "security_paranoid_counter") return "attack";
    if (actionKey == "security_paranoid_alert") return "alert";
    if (actionKey == "security_paranoid_ban") return "suspended";
    if (actionKey == "security_paranoid_ban_broken") return "refuse";
    if (actionKey == "twins_discriminator_heavy") return "attack";
    if (actionKey == "twins_discriminator_eval") return "evaluate";
    if (actionKey == "twins_discriminator_rage") return "rage";
    if (actionKey == "twins_generator_shield") return "shield";
    if (actionKey == "twins_generator_attack") return "attack";
    if (actionKey == "twins_generator_rage") return "rage";
    if (actionKey == "boss_dario_statement") return "statement";
    if (actionKey == "boss_dario_evict") return "evict";
    if (actionKey == "boss_dario_punch") return "punch";
    if (actionKey == "boss_dario_shift") return "shift";
    if (actionKey == "boss_dario_suspend") return "suspend";
    if (actionKey == "boss_dario_audit") return "audit";
    if (actionKey == "boss_dario_armor") return "armor";
    if (actionKey == "boss_dario_lockdown") return "lockdown";
    return "attack";
}

std::string killV3ClipForArchetype(std::string_view archetypeId) {
    if (archetypeId == "boss_dario") return "boss";
    if (archetypeId == "compute_monopolist" || archetypeId == "security_paranoid"
        || archetypeId == "twins_discriminator" || archetypeId == "twins_generator") {
        return "elite";
    }
    if (archetypeId == "retry_jellyfish" || archetypeId == "concurrent_operator") return "short";
    if (archetypeId == "archive_destroyer" || archetypeId == "ban_enforcer") return "erase";
    return "scrap";
}

Node* makeAnimatedReticle(Node& parent, Vec2 center, Size size) {
    auto* marker = Node::create();
    parent.addChild(marker, 1);
    marker->setPosition(center);
    const float w = std::clamp(size.width * 0.42f, 54.0f, 128.0f);
    const float h = std::clamp(size.height * 0.44f, 68.0f, 126.0f);
    auto* draw = DrawNode::create();
    marker->addChild(draw);
    auto stroke = [&](Vec2 a, Vec2 b) {
        draw->drawSegment(a, b, 6.0f, {1.0f, 0.22f, 0.04f, 0.22f});
        draw->drawSegment(a, b, 3.0f, {1.0f, 0.36f, 0.06f, 0.90f});
        draw->drawSegment(a, b, 1.5f, {1.0f, 0.98f, 0.80f, 1.0f});
    };
    for (float dx : {-1.0f, 1.0f}) {
        for (float dy : {-1.0f, 1.0f}) {
            const Vec2 corner{dx * w, dy * h};
            stroke(corner - Vec2{dx * 22.0f, 0.0f}, corner - Vec2{dx * 6.0f, 0.0f});
            stroke(corner - Vec2{dx * 6.0f, 0.0f}, corner - Vec2{0.0f, dy * 6.0f});
            stroke(corner - Vec2{0.0f, dy * 6.0f}, corner - Vec2{0.0f, dy * 22.0f});
        }
    }
    return marker;
}

} // namespace

CombatHud* CombatHud::create() {
    auto* hud = new (std::nothrow) CombatHud();
    if (hud && hud->init()) { hud->autorelease(); return hud; }
    delete hud; return nullptr;
}

bool CombatHud::init() {
    if (!Node::init()) return false;
    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](EventMouse* event) {
        updateStatusTooltip(convertToNodeSpace(event->getLocationInView()));
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);
    return true;
}

bool CombatHud::canAct(const session::GameSnapshot& snapshot, game::ActorId id) {
    if (snapshot.battlePhase != game::BattlePhase::PlayerTurn || snapshot.selection) return false;
    if (std::find(snapshot.controlledPlayers.begin(), snapshot.controlledPlayers.end(), id)
        == snapshot.controlledPlayers.end()) return false;
    for (std::size_t i = 0; i < snapshot.battlePlayers.size(); ++i)
        if (snapshot.battlePlayers[i].id == id) return i < snapshot.hp.size() && i < snapshot.endedTurn.size()
            && snapshot.hp[i] > 0 && !snapshot.endedTurn[i];
    return false;
}

void CombatHud::updateStatusTooltip(Vec2 localPos) {
    if (tooltipNode_) {
        tooltipNode_->removeFromParent();
        tooltipNode_ = nullptr;
    }
    for (const auto& hit : statusHits_) {
        if (!hit.bounds.containsPoint(localPos)) continue;
        tooltipNode_ = Node::create();
        addChild(tooltipNode_, 40);
        const float w = 248.0f;
        const float h = 64.0f;
        const float x = std::clamp(localPos.x - w * 0.5f, 16.0f, kWidth - w - 16.0f);
        const float y = std::clamp(hit.bounds.getMaxY() + 10.0f, 355.0f, 740.0f);
        auto* draw = DrawNode::create();
        const Color4F border = hit.positive ? Color4F{0.34f, 0.94f, 0.72f, 1.0f} : Color4F{0.72f, 0.56f, 0.62f, 0.92f};
        draw->drawSolidRect({x, y}, {x + w, y + h}, {0.03f, 0.08f, 0.14f, 0.96f});
        draw->drawRect({x, y}, {x + w, y + h}, border);
        tooltipNode_->addChild(draw);
        auto* title = label(*tooltipNode_, hit.title, 13.5f, {x + w * 0.5f, y + h - 16.0f},
                            hit.positive ? Color4B{140, 250, 200, 255} : Color4B{228, 174, 184, 255});
        title->setDimensions(w - 16.0f, 20.0f);
        auto* desc = label(*tooltipNode_, hit.description, 12.0f, {x + w * 0.5f, y + 22.0f}, {226, 236, 246, 255});
        desc->setDimensions(w - 16.0f, 34.0f);
        desc->setOverflow(Label::Overflow::SHRINK);
        break;
    }
}

void CombatHud::render(const session::GameSnapshot& snapshot, game::ActorId activePlayer, PlayerSelected selected) {
    stopAllActions();
    removeAllChildren();
    actors_.clear();
    animatedActors_.clear();
    enemyArchetypes_.clear();
    enemyPhases_.clear();
    actorCenters_.clear();
    enemyPositions_.clear();
    livingEnemies_.clear();
    livingPlayers_.clear();
    statusHits_.clear();
    targetGlow_ = nullptr;
    tooltipNode_ = nullptr;
    glowTargetId_ = game::kInvalidActorId;

    auto& catalog = assets::Act1AssetCatalog::instance();
    catalog.ensureLoaded();

    // Boss Dario Phase 2 crimson console alert overlay!
    const bool darioPhase2 = std::any_of(snapshot.enemies.begin(), snapshot.enemies.end(),
        [](const auto& e) { return e.archetypeId == "boss_dario" && e.phase >= 2; });
    if (darioPhase2) {
        auto* redTint = LayerColor::create({128, 14, 22, 54}, kWidth, 819.0f);
        addChild(redTint, -3);
        label(*this, "⚠ 总控室警报 · 达里奥二阶段 ⚠", 15.0f, {576.0f, 738.0f}, {255, 118, 124, 245});
    }

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    addChild(menu, 4);

    const auto valueAt = [](const auto& values, std::size_t index) {
        return index < values.size() ? values[index] : 0;
    };

    auto renderStatusRow = [&](float centerX, const std::vector<game::StatusEntry>& statuses, const std::string& extraText) {
        const float y = 374.0f;
        if (!statuses.empty()) {
            const float step = 46.0f;
            const float startX = centerX - static_cast<float>(statuses.size() - 1) * step * 0.5f;
            auto* chipDraw = DrawNode::create();
            addChild(chipDraw, 3);
            for (std::size_t s = 0; s < statuses.size(); ++s) {
                const auto& entry = statuses[s];
                const float bx = startX + static_cast<float>(s) * step;
                const bool positive = assets::Act1AssetCatalog::isPositiveStatus(entry.type);
                const Color4F bg = positive ? Color4F{0.06f, 0.22f, 0.24f, 0.92f} : Color4F{0.16f, 0.14f, 0.18f, 0.90f};
                const Color4F bd = positive ? Color4F{0.34f, 0.92f, 0.78f, 1.0f} : Color4F{0.62f, 0.52f, 0.58f, 0.88f};
                chipDraw->drawSolidRect({bx - 19.0f, y - 14.0f}, {bx + 19.0f, y + 14.0f}, bg);
                chipDraw->drawRect({bx - 19.0f, y - 14.0f}, {bx + 19.0f, y + 14.0f}, bd);
                if (auto* icon = catalog.createIconSprite(assets::Act1AssetCatalog::statusIconKey(entry.type), 24)) {
                    icon->setPosition({bx - 6.0f, y});
                    icon->setScale(0.82f);
                    if (!positive) icon->setColor({214, 198, 206});
                    addChild(icon, 4);
                }
                label(*this, std::to_string(entry.stacks), 12.5f, {bx + 11.0f, y - 1.0f},
                      positive ? Color4B{150, 252, 214, 255} : Color4B{226, 186, 196, 255});
                statusHits_.push_back(StatusBadgeHit{
                    .bounds = Rect{bx - 19.0f, y - 14.0f, 38.0f, 28.0f},
                    .title = std::string(game::toDisplayName(entry.type)) + " (" + std::to_string(entry.stacks) + " 层 · " +
                             (positive ? "增益" : "减益") + ")",
                    .description = assets::Act1AssetCatalog::statusTooltip(entry.type),
                    .positive = positive,
                });
            }
        }
        if (!extraText.empty()) {
            label(*this, extraText, 13.5f, {centerX, statuses.empty() ? 374.0f : 349.0f}, {190, 224, 248, 255});
        }
    };

    battleui::roundPlate(*this, snapshot.round);
    const bool coop = snapshot.battlePlayers.size() > 1;
    for (std::size_t i = 0; i < snapshot.battlePlayers.size(); ++i) {
        const auto& player = snapshot.battlePlayers[i];
        const bool active = player.id == activePlayer;
        const float x = actorX(i, snapshot.battlePlayers.size(), false);
        const auto character = player.character;
        if (auto* sprite = battleui::actor(*this, x, characterPath(character), coop, valueAt(snapshot.hp, i) <= 0)) {
            actors_[player.id] = sprite;
            actorCenters_[player.id] = sprite->getPosition();
        }
        const auto width = coop ? 255.f : 286.f;
        battleui::health(*this, x, width, player.name, valueAt(snapshot.hp, i), valueAt(snapshot.maxHp, i),
                         valueAt(snapshot.playerBlocks, i), coop && active);
        const bool alive = valueAt(snapshot.hp, i) > 0;
        if (alive) livingPlayers_.emplace_back(player.id, x);
        static const std::vector<game::StatusEntry> empty;
        renderStatusRow(x, i < snapshot.playerStatuses.size() ? snapshot.playerStatuses[i] : empty,
                        !alive ? "已阵亡" : valueAt(snapshot.endedTurn, i) ? "已结束回合" : "");

        if (coop && selected && !snapshot.selection) {
            auto* choose = battleui::key(valueAt(snapshot.endedTurn, i) ? "已结束" : active ? "行动中" : "切换角色",
                {127, 40}, [selected, id = player.id](Ref*) {
                    if (selected) selected(id);
                }, false, canAct(snapshot, player.id));
            choose->setPosition({x, 680});
            menu->addChild(choose);
            if (!active && canAct(snapshot, player.id)) {
                auto* plate = MenuItem::create([selected, id = player.id](Ref*) {
                    if (selected) selected(id);
                });
                plate->setContentSize({width, 46});
                plate->setPosition({x, 417});
                menu->addChild(plate);
            }
        }
        if (active && !snapshot.selection) {
            const auto discarded = std::count_if(snapshot.discard.begin(), snapshot.discard.end(),
                [&](const CardView& card) { return card.ownerId == player.id; });
            battleui::console(*this, valueAt(snapshot.energy, i), valueAt(snapshot.maxEnergy, i),
                              valueAt(snapshot.drawCounts, i), discarded, valueAt(snapshot.exhaustCounts, i));
        }
    }

    const bool multiple = snapshot.enemies.size() > 1;
    for (std::size_t i = 0; i < snapshot.enemies.size(); ++i) {
        const auto& enemy = snapshot.enemies[i];
        const float x = actorX(i, snapshot.enemies.size(), true);
        enemyArchetypes_[enemy.id] = enemy.archetypeId;
        enemyPhases_[enemy.id] = enemy.phase;

        const bool hasTimeline = !enemy.archetypeId.empty() && catalog.actorTimeline(enemy.archetypeId) != nullptr;
        if (hasTimeline) {
            const float targetH = enemy.archetypeId == "boss_dario" ? 266.0f : (multiple ? 204.0f : 238.0f);
            if (auto* ts = battleui::TimelineSprite::createAnimated(enemy.archetypeId, targetH)) {
                ts->setPosition({x, kGroundY});
                addChild(ts, 1);
                if (!enemy.alive()) ts->playDefeat();
                // Ground shadow
                auto* shadow = DrawNode::create();
                shadow->setPosition({x, kGroundY + 5.0f});
                shadow->setScaleY(0.11f);
                const float radius = std::clamp(ts->displaySize().width * 0.42f, 54.0f, 118.0f);
                shadow->drawSolidCircle({}, radius + 8.0f, 0.0f, 40, {0.02f, 0.05f, 0.13f, 0.24f});
                shadow->drawSolidCircle({}, radius, 0.0f, 40, {0.02f, 0.05f, 0.13f, 0.45f});
                addChild(shadow, -1);

                animatedActors_[enemy.id] = ts;
                const Vec2 center{x, kGroundY + ts->displaySize().height * 0.48f};
                actorCenters_[enemy.id] = center;
                enemyPositions_[enemy.id] = center;
                if (enemy.alive()) livingEnemies_.insert(enemy.id);
            }
        } else {
            const std::string path = assets::Act1AssetCatalog::staticEnemyFolder(enemy.archetypeId);
            if (auto* sprite = battleui::actor(*this, x, path, multiple, !enemy.alive())) {
                actors_[enemy.id] = sprite;
                actorCenters_[enemy.id] = sprite->getPosition();
                enemyPositions_[enemy.id] = sprite->getPosition();
                if (enemy.alive()) livingEnemies_.insert(enemy.id);
            }
        }

        if (enemy.alive() && snapshot.battlePhase == game::BattlePhase::PlayerTurn) {
            const float iy = multiple ? 684.0f : 714.0f;
            const std::string text = formatIntentText(enemy.intent);
            battleui::intent(*this, {x + 14.0f, iy}, text);
            if (auto* icon = catalog.createIconSprite(assets::Act1AssetCatalog::intentIconKey(enemy.intent.kind), 64)) {
                icon->setScale(0.46f);
                const float badgeW = text.size() > 11 ? 125.0f : 95.0f;
                icon->setPosition({x + 14.0f - badgeW * 0.5f - 18.0f, iy});
                addChild(icon, 5);
            }
        }

        battleui::health(*this, x, multiple ? 246.f : 286.f, enemy.name, enemy.hp, enemy.maxHp, enemy.block);
        renderStatusRow(x, enemy.statuses, "");
    }

    // Active-battle VFX overlay layer (V2 card/enemy FX, V3 system FX & digits)
    vfx_ = battleui::VfxOverlay::create();
    addChild(vfx_, 20);
}

std::optional<Vec2> CombatHud::actorPosition(game::ActorId id) const {
    const auto it = actorCenters_.find(id);
    return it == actorCenters_.end() ? std::nullopt : std::optional<Vec2>(it->second);
}

std::optional<Vec2> CombatHud::enemyPosition(game::ActorId id) const {
    const auto enemy = enemyPositions_.find(id);
    return enemy == enemyPositions_.end() ? std::nullopt : std::optional<Vec2>(enemy->second);
}

std::optional<game::ActorId> CombatHud::nearestLivingEnemy(float x) const {
    game::ActorId result = game::kInvalidActorId;
    float nearest = kWidth + 1.0f;
    for (const auto id : livingEnemies_) {
        const float distance = std::abs(x - enemyPositions_.at(id).x);
        if (distance < nearest) { nearest = distance; result = id; }
    }
    return result == game::kInvalidActorId ? std::nullopt : std::optional<game::ActorId>(result);
}

std::optional<game::ActorId> CombatHud::nearestLivingPlayer(float x) const {
    game::ActorId result = game::kInvalidActorId;
    float nearest = kWidth + 1.0f;
    for (const auto& [id, playerX] : livingPlayers_) {
        const float distance = std::abs(x - playerX);
        if (distance < nearest) { nearest = distance; result = id; }
    }
    return result == game::kInvalidActorId ? std::nullopt : std::optional<game::ActorId>(result);
}

void CombatHud::setTarget(std::optional<game::ActorId> selected) {
    const auto id = selected.value_or(game::kInvalidActorId);
    if (id == glowTargetId_ && (id == game::kInvalidActorId || targetGlow_)) {
        if (targetGlow_) if (const auto position = actorPosition(id)) targetGlow_->setPosition(*position);
        return;
    }
    if (targetGlow_) targetGlow_->removeFromParent();
    targetGlow_ = nullptr;
    glowTargetId_ = id;
    if (const auto actor = actors_.find(id); actor != actors_.end()) {
        targetGlow_ = battleui::reticle(*this, *actor->second);
        return;
    }
    if (const auto anim = animatedActors_.find(id); anim != animatedActors_.end()) {
        const auto pos = actorPosition(id).value_or(Vec2{kWidth * 0.5f, 540.0f});
        targetGlow_ = makeAnimatedReticle(*this, pos, anim->second->displaySize());
    }
}

float CombatHud::playMotion(const session::GameSnapshot& before, const session::GameSnapshot& after) {
    // Strictly consume only newly arrived events in [before.eventEnd, after.eventEnd).
    if (before.battleId != after.battleId || after.eventBegin > before.eventEnd ||
        after.eventEnd <= before.eventEnd || after.eventEnd - after.eventBegin != after.events.size()) {
        return 0.0f;
    }

    auto& sfx = audio::AudioManager::instance();
    const auto cues = battleui::motionPlan(before, after);
    float duration = 0.0f;

    // 1. Schedule static actor poses (players & static 4-pose enemies) + animated actor hurt/defeat/attack
    for (const auto& cue : cues) {
        duration = std::max(duration, cue.delay + battleui::poseDuration(cue.pose));
        if (const auto it = actors_.find(cue.id); it != actors_.end()) {
            auto* actor = it->second;
            if (cue.delay <= 0.0f) battleui::playPose(*actor, cue.pose);
            else runAction(Sequence::create(DelayTime::create(cue.delay),
                CallFunc::create([actor, pose = cue.pose] { battleui::playPose(*actor, pose); }), nullptr));
        } else if (const auto ait = animatedActors_.find(cue.id); ait != animatedActors_.end()) {
            auto* ts = ait->second;
            const int phase = enemyPhases_.contains(cue.id) ? enemyPhases_[cue.id] : 1;
            const bool isDario = enemyArchetypes_.contains(cue.id) && enemyArchetypes_[cue.id] == "boss_dario";
            std::string clip = "idle";
            if (cue.pose == battleui::Pose::Hurt) clip = (isDario && phase >= 2) ? "hurt2" : "hurt";
            else if (cue.pose == battleui::Pose::Defeat) clip = "defeat";
            else if (cue.pose == battleui::Pose::Attack) clip = "attack";
            else if (cue.pose == battleui::Pose::Guard) clip = "guard";
            if (clip != "idle") {
                if (cue.delay <= 0.0f) {
                    if (clip == "defeat") ts->playDefeat();
                    else ts->playClip(clip, false);
                } else {
                    runAction(Sequence::create(DelayTime::create(cue.delay),
                        CallFunc::create([ts, clip] {
                            if (clip == "defeat") ts->playDefeat();
                            else ts->playClip(clip, false);
                        }), nullptr));
                }
            }
        }
    }

    // 2. Drive V2 card/enemy VFX, V3 system VFX & digits, enemy-specific timeline clips, and V2 SFX from new events!
    const auto startIdx = static_cast<std::size_t>(before.eventEnd - after.eventBegin);
    float enemyDelay = 0.0f;
    for (std::size_t i = startIdx; i < after.events.size(); ++i) {
        const auto& e = after.events[i];
        using enum game::BattleEventType;
        if (e.type == CardPlayed) {
            sfx.playSfx("play");
            if (vfx_) {
                Vec2 fxPos = actorPosition(e.targetId).value_or(actorPosition(e.sourceId).value_or(Vec2{576.0f, 540.0f}));
                const auto* v2 = assets::Act1AssetCatalog::instance().v2CardClip(e.cardDefId);
                if (v2 && v2->target == "AllEnemies") {
                    for (const auto eid : livingEnemies_) {
                        if (const auto p = actorPosition(eid)) vfx_->playV2Card(e.cardDefId, *p, 0.72f, 0.05f);
                    }
                } else {
                    vfx_->playV2Card(e.cardDefId, fxPos, 0.76f, 0.05f);
                }
            }
        } else if (e.type == EnemyActed) {
            const std::string clipName = enemyActionToTimelineClip(e.cardDefId);
            if (const auto ait = animatedActors_.find(e.sourceId); ait != animatedActors_.end()) {
                auto* ts = ait->second;
                const float d = enemyDelay;
                runAction(Sequence::create(DelayTime::create(d),
                    CallFunc::create([ts, clipName] { ts->playClip(clipName, false); }), nullptr));
                duration = std::max(duration, d + 0.42f);
            }
            if (vfx_ && !e.cardDefId.empty()) {
                Vec2 fxPos = actorPosition(e.targetId).value_or(actorPosition(e.sourceId).value_or(Vec2{576.0f, 540.0f}));
                vfx_->playV2EnemyAction(e.cardDefId, fxPos, 0.72f, enemyDelay + 0.08f);
            }
            if (e.flag) sfx.playSfx(e.value >= 12 ? "heavy" : "slash", 0.95f);
            else if (e.secondaryValue > 0) sfx.playSfx("guard", 0.90f);
            else sfx.playSfx("scan", 0.85f);
            enemyDelay += 0.34f;
        } else if (e.type == EnemyIntentUpdated) {
            if (e.cardDefId == "boss_dario_suspend") {
                sfx.playSfx("alert", 1.0f, 0);
                if (const auto ait = animatedActors_.find(e.sourceId); ait != animatedActors_.end()) {
                    ait->second->playClip("shift", false);
                }
                if (vfx_) {
                    if (const auto p = actorPosition(e.sourceId)) vfx_->playV2EnemyAction("boss_dario_shift", *p, 0.88f, 0.0f);
                }
                duration = std::max(duration, 0.55f);
            } else if (e.cardDefId == "security_paranoid_ban_broken") {
                sfx.playSfx("crack", 1.0f, 0);
                if (vfx_) {
                    if (const auto p = actorPosition(e.sourceId)) vfx_->playV3("break", *p, 0.72f, 0.0f);
                }
            } else if (e.cardDefId == "ban_enforcer_heavy") {
                sfx.playSfx("warning", 0.95f, 0);
            }
        } else if (e.type == DamageDealt) {
            const Vec2 pos = actorPosition(e.targetId).value_or(Vec2{576.0f, 560.0f});
            const float delay = 0.14f;
            if (e.tertiaryValue > 0) {
                // Actual HP damage -> red digits & hit VFX/SFX
                const bool heavy = e.tertiaryValue >= 12;
                if (vfx_) {
                    vfx_->playV3(heavy ? "critical" : "damage", pos, 0.65f, delay);
                    vfx_->spawnDigits(e.tertiaryValue, heavy ? 1 : 0, pos + Vec2{0.0f, 44.0f}, "-", delay);
                }
                sfx.playSfx(heavy ? "heavy" : "hit");
            } else if (e.secondaryValue > 0) {
                // Completely blocked -> cyan block VFX/SFX, NO red HP damage number!
                if (vfx_) {
                    vfx_->playV3("block", pos, 0.60f, delay);
                    vfx_->spawnDigits(e.secondaryValue, 2, pos + Vec2{0.0f, 36.0f}, "", delay);
                }
                sfx.playSfx("block");
            }
        } else if (e.type == BlockGained) {
            if (vfx_ && e.value > 0) {
                if (const auto pos = actorPosition(e.targetId)) {
                    vfx_->playV3("block", *pos, 0.55f, 0.04f);
                    vfx_->spawnDigits(e.value, 2, *pos + Vec2{0.0f, 34.0f}, "+", 0.04f);
                }
            }
            sfx.playSfx("armor", 0.85f);
        } else if (e.type == StatusApplied) {
            const bool posStatus = assets::Act1AssetCatalog::isPositiveStatus(e.status);
            sfx.playSfx(e.status == game::StatusType::Poison ? "hallucination"
                      : e.status == game::StatusType::Weak ? "weak"
                      : posStatus ? "buff" : "debuff", 0.85f);
        } else if (e.type == CardMoved && e.toPile == game::PileType::Exhaust) {
            sfx.playSfx("exhaust", 0.85f);
            if (vfx_) vfx_->playV3("exhaust", {619.0f, 220.0f}, 0.55f, 0.0f);
        } else if (e.type == CardUpgraded) {
            sfx.playSfx("upgrade", 0.90f);
            if (vfx_) vfx_->playV3("upgrade", {619.0f, 220.0f}, 0.58f, 0.0f);
        } else if (e.type == DeckShuffled) {
            sfx.playSfx("shuffle", 0.80f);
        } else if (e.type == ActorDied) {
            sfx.playSfx("destroy", 0.95f, 40);
            if (vfx_) {
                if (const auto pos = actorPosition(e.targetId)) {
                    const auto archIt = enemyArchetypes_.find(e.targetId);
                    const std::string killClip = archIt != enemyArchetypes_.end()
                        ? killV3ClipForArchetype(archIt->second)
                        : "scrap";
                    vfx_->playV3(killClip, *pos, 0.78f, 0.16f);
                }
            }
        } else if (e.type == BattleEnded) {
            sfx.playSfx(e.flag ? "win" : "lose", 1.0f, 0);
            if (vfx_) {
                vfx_->playV3(e.flag ? "win" : "lose", {576.0f, 520.0f}, 0.88f, 0.12f);
            }
        }
    }

    return std::min(duration, 1.85f);
}

void CombatHud::animateCardEffect(const CardView& card, const std::unordered_map<game::ActorId, int>& previousHp,
                                  game::ActorId activePlayer, const session::GameSnapshot& snapshot) {
    for (const auto& [id, sprite] : actors_) {
        const bool enemy = session::findEnemy(snapshot, id) != nullptr;
        const int hp = currentHp(snapshot, id);
        const auto before = previousHp.find(id);
        const bool damaged = before != previousHp.end() && hp < before->second;
        const bool addressed = (card.target == game::TargetType::Self && id == activePlayer)
            || (enemy && card.target == game::TargetType::AllEnemies)
            || (!enemy && card.target == game::TargetType::AllAllies);
        if (!damaged && !addressed) continue;
        const Color3B color = damaged ? Color3B{255, 100, 95}
            : card.type == game::CardType::Power ? Color3B{255, 215, 110}
            : card.type == game::CardType::Attack ? Color3B{255, 255, 255}
            : enemy ? Color3B{205, 155, 255} : Color3B{110, 235, 205};
        sprite->runAction(Sequence::create(TintTo::create(0.07f, color.r, color.g, color.b),
            TintTo::create(0.18f, 255, 255, 255), nullptr));
    }
}

} // namespace spire
