#include "scenes/CombatHud.hpp"

#include "2d/CCActionEase.h"
#include "2d/CCActionInterval.h"
#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCSprite.h"
#include "platform/CCGL.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;
using session::CardView;
constexpr float kWidth = 1152.0f;

Label* label(Node& parent, const std::string& text, float size, Vec2 pos) {
    auto* node = Label::createWithSystemFont(text, "Microsoft YaHei", size);
    node->setPosition(pos); node->setTextColor(Color4B(235, 239, 248, 255));
    node->setHorizontalAlignment(TextHAlignment::CENTER); parent.addChild(node); return node;
}
void fit(Sprite* sprite, Size size) {
    const auto original = sprite->getContentSize();
    if (original.width > 0 && original.height > 0)
        sprite->setScale(std::min(size.width / original.width, size.height / original.height));
}
Sprite* artwork(Node& parent, const std::string& path, Vec2 position, Size size) {
    auto* sprite = Sprite::create(path); if (!sprite) return nullptr;
    fit(sprite, size); sprite->setPosition(position); parent.addChild(sprite); return sprite;
}
float actorX(std::size_t index, std::size_t count, bool enemy) {
    const float left = count <= 1 ? 250.0f
        : 135.0f + static_cast<float>(index) * (270.0f / static_cast<float>(count - 1));
    return enemy ? kWidth - left : left;
}
std::string characterPath(game::CharacterId character) {
    return character == game::CharacterId::BigFatFish ? "characters/big_fat_fish/" : "characters/small_fat_fish/";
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
void statusLine(Node& parent, float x, const std::vector<game::StatusEntry>& statuses, std::string text = {}) {
    for (const auto& entry : statuses) {
        if (!text.empty()) text += " · ";
        text += game::toDisplayName(entry.type);
        text += " " + std::to_string(entry.stacks);
    }
    if (text.empty()) return;
    // Leave the pile counts at the left edge clear in two-player battles.
    const bool besideCounts = x < 200.0f;
    auto* line = label(parent, text, 14, {besideCounts ? 202.0f : x, 302});
    line->setAnchorPoint({0.5f, 1});
    line->setDimensions(besideCounts ? 134.0f : 240.0f, 42);
    line->setOverflow(Label::Overflow::SHRINK);
    line->setTextColor({181, 218, 246, 255});
}
void leftEnergy(Node& parent, int energy, int maxEnergy) {
    auto* orb = DrawNode::create(); orb->setPosition({65, 410}); parent.addChild(orb);
    orb->drawSolidCircle(Vec2::ZERO, 48, 0, 48, {0.18f, 0.55f, 0.82f, 1});
    orb->drawSolidCircle(Vec2::ZERO, 42, 0, 48, {0.06f, 0.12f, 0.22f, 1});
    label(*orb, std::to_string(energy), 34, {0, 8});
    label(*orb, "/ " + std::to_string(maxEnergy), 16, {0, -19});
    label(parent, "能量", 18, {65, 480});
}
int currentHp(const session::GameSnapshot& snapshot, game::ActorId id) {
    if (const auto* enemy = session::findEnemy(snapshot, id)) return enemy->hp;
    for (std::size_t i = 0; i < snapshot.battlePlayers.size(); ++i)
        if (snapshot.battlePlayers[i].id == id) return i < snapshot.hp.size() ? snapshot.hp[i] : 0;
    return 0;
}
}

CombatHud* CombatHud::create() {
    auto* hud = new (std::nothrow) CombatHud();
    if (hud && hud->init()) { hud->autorelease(); return hud; }
    delete hud; return nullptr;
}
bool CombatHud::init() { return Node::init(); }

void CombatHud::render(const session::GameSnapshot& snapshot, game::ActorId activePlayer, PlayerSelected selected) {
    removeAllChildren(); actors_.clear(); enemyPositions_.clear(); livingEnemies_.clear(); livingPlayers_.clear();
    targetGlow_ = nullptr; glowTargetId_ = game::kInvalidActorId;
    auto* menu = Menu::create(); menu->setPosition(Vec2::ZERO); addChild(menu);

    for (std::size_t i = 0; i < snapshot.battlePlayers.size(); ++i) {
        const auto& player = snapshot.battlePlayers[i]; const float x = actorX(i, snapshot.battlePlayers.size(), false);
        const bool alive = i < snapshot.hp.size() && snapshot.hp[i] > 0;
        if (alive) livingPlayers_.emplace_back(player.id, x);
        if (auto* sprite = artwork(*this, characterPath(player.character) + "idle.png", {x, 475}, {210, 240})) {
            sprite->setLocalZOrder(1); actors_[player.id] = sprite;
            sprite->runAction(RepeatForever::create(Sequence::create(
                EaseSineInOut::create(MoveBy::create(0.9f, {0, 5})), EaseSineInOut::create(MoveBy::create(0.9f, {0, -5})), nullptr)));
        }
        auto* name = Label::createWithSystemFont(player.name, "Microsoft YaHei", 22);
        name->setTextColor(player.id == activePlayer ? Color4B{135, 240, 190, 255} : Color4B{235, 239, 248, 255});
        auto* nameItem = MenuItemLabel::create(name, [selected, id = player.id](Ref*) { if (selected) selected(id); });
        nameItem->setEnabled(selected && alive && std::ranges::find(snapshot.controlledPlayers, player.id) != snapshot.controlledPlayers.end());
        nameItem->setPosition({x, 610}); menu->addChild(nameItem);
        healthBar(*this, {x, 345}, i < snapshot.hp.size() ? snapshot.hp[i] : 0, i < snapshot.maxHp.size() ? snapshot.maxHp[i] : 0);
        label(*this, "护盾 " + std::to_string(i < snapshot.playerBlocks.size() ? snapshot.playerBlocks[i] : 0), 18, {x, 315});
        const bool ended = i < snapshot.endedTurn.size() && snapshot.endedTurn[i];
        static const std::vector<game::StatusEntry> empty;
        statusLine(*this, x, i < snapshot.playerStatuses.size() ? snapshot.playerStatuses[i] : empty,
                   !alive ? "已阵亡" : ended ? "已结束回合" : "");
    }

    for (std::size_t i = 0; i < snapshot.enemies.size(); ++i) {
        const auto& enemy = snapshot.enemies[i]; const float x = actorX(i, snapshot.enemies.size(), true);
        std::string path = "enemies/compliance_sentinel/sprites/";
        if (enemy.name == "狂暴怪") path = "enemies/ban_enforcer/sprites/";
        else if (enemy.name == "守关首领") path = "enemies/boss_dario/sprites/";
        if (auto* sprite = artwork(*this, path + (enemy.alive() ? "idle.png" : "defeat.png"), {x, 475}, {210, 230})) {
            sprite->setLocalZOrder(1); actors_[enemy.id] = sprite;
        }
        label(*this, enemy.name, 22, {x, 610});
        auto* intent = label(*this, enemy.intent.label + (enemy.intent.isAttack ? " " + std::to_string(enemy.intent.damage) : ""), 20, {x, 645});
        intent->setTextColor({255, 185, 105, 255});
        healthBar(*this, {x, 345}, enemy.hp, enemy.maxHp);
        label(*this, "护盾 " + std::to_string(enemy.block), 18, {x, 315});
        statusLine(*this, x, enemy.statuses);
        enemyPositions_[enemy.id] = {x, 475}; if (enemy.alive()) livingEnemies_.insert(enemy.id);
    }

    for (std::size_t i = 0; i < snapshot.battlePlayers.size(); ++i)
        if (snapshot.battlePlayers[i].id == activePlayer) {
            leftEnergy(*this, i < snapshot.energy.size() ? snapshot.energy[i] : 0, i < snapshot.maxEnergy.size() ? snapshot.maxEnergy[i] : 0);
            break;
        }
}

std::optional<Vec2> CombatHud::actorPosition(game::ActorId id) const {
    const auto actor = actors_.find(id);
    return actor == actors_.end() ? std::nullopt : std::optional<Vec2>(actor->second->getPosition());
}
std::optional<Vec2> CombatHud::enemyPosition(game::ActorId id) const {
    const auto enemy = enemyPositions_.find(id);
    return enemy == enemyPositions_.end() ? std::nullopt : std::optional<Vec2>(enemy->second);
}
std::optional<game::ActorId> CombatHud::nearestLivingEnemy(float x) const {
    game::ActorId result = game::kInvalidActorId; float nearest = kWidth + 1.0f;
    for (const auto id : livingEnemies_) {
        const float distance = std::abs(x - enemyPositions_.at(id).x);
        if (distance < nearest) { nearest = distance; result = id; }
    }
    return result == game::kInvalidActorId ? std::nullopt : std::optional<game::ActorId>(result);
}
std::optional<game::ActorId> CombatHud::nearestLivingPlayer(float x) const {
    game::ActorId result = game::kInvalidActorId; float nearest = kWidth + 1.0f;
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
    targetGlow_ = nullptr; glowTargetId_ = id;
    const auto actor = actors_.find(id); if (actor == actors_.end()) return;
    auto* glow = Node::create(); glow->setPosition(actor->second->getPosition()); addChild(glow, 0); targetGlow_ = glow;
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
