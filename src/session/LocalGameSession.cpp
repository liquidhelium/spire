#include "spire/session/LocalGameSession.hpp"

#include <algorithm>
#include <iterator>
#include <tuple>
#include <utility>

namespace spire::session {

PlayerSetupView PlayerSetupView::forSeat(ActorId seat, game::CharacterId character, std::vector<std::string> deck) {
    if (deck.empty()) deck = game::starterDeck(character);
    return {.id = seat, .name = "P" + std::to_string(seat) + " " + game::toDisplayName(character),
            .character = character, .deckIds = std::move(deck)};
}

namespace {
CardView cardView(const game::CardDef& def, std::string description) {
    return {.definitionId = def.id, .name = def.name, .description = std::move(description),
            .type = def.type, .disposition = def.disposition(), .target = def.target, .cost = def.cost,
            .isXCost = def.isXCost, .rarity = def.rarity, .pool = def.pool, .artPath = def.artPath};
}

void appendBattleCards(std::vector<CardView>& result, const std::vector<game::CardInstance>& cards,
                       const game::BattleEngine& engine) {
    result.reserve(result.size() + cards.size());
    for (const auto& card : cards) {
        if (!card.def) continue;
        const auto* player = engine.findPlayer(card.ownerId);
        auto& view = result.emplace_back(cardView(*card.def,
            game::formatCardDescription(*card.def, engine, card.ownerId, std::nullopt)));
        view.uid = card.uid;
        view.ownerId = card.ownerId;
        view.cost = card.effectiveCost();
        view.affordable = player && (view.isXCost || player->energy >= view.cost);
        const auto preview = [&](ActorId id) {
            view.targetPreviews.push_back({id, game::formatCardDescription(*card.def, engine, card.ownerId, id)});
        };
        if (card.def->target == game::TargetType::SingleEnemy) {
            for (const auto& enemy : engine.enemies()) if (enemy.isAlive()) preview(enemy.id);
        } else if (card.def->target == game::TargetType::SingleAlly) {
            for (const auto& ally : engine.players()) if (ally.isAlive()) preview(ally.id);
        } else if (card.def->target == game::TargetType::Self && player && player->isAlive()) {
            preview(card.ownerId);
        }
    }
}

CardView rewardView(const std::string& id, const game::CardRegistry& registry) {
    const auto* def = registry.find(id);
    return def ? cardView(*def, def->description) : CardView{.definitionId=id,.name=id};
}

RelicView relicView(const std::string& id, const game::RelicRegistry& registry) {
    const auto* def = registry.find(id);
    return def ? RelicView{.id=def->id,.name=def->name,.description=def->description,.iconPath=def->iconPath}
               : RelicView{.id=id,.name=id};
}

game::PlayerSetup makePlayer(const PlayerSetupView& view) {
    static const auto relics = game::RelicRegistry::createOfficialRegistry();
    game::PlayerSetup setup{.name = view.name, .maxHp = view.maxHp, .maxEnergy = view.maxEnergy,
                            .drawPerTurn = view.drawPerTurn, .starterDeckIds = view.deckIds};
    setup.relics.push_back(relics.create(game::characterProfile(view.character).starterRelic));
    return setup;
}

std::string battleId(std::uint64_t number) {
    return "battle-" + std::to_string(number);
}
} // namespace

std::vector<CardView> battleCardViews(const std::vector<game::CardInstance>& cards, const game::BattleEngine& engine) {
    std::vector<CardView> result;
    appendBattleCards(result, cards, engine);
    return result;
}

std::vector<CardView> deckCards(const GameSnapshot& snapshot) {
    if (snapshot.players.empty()) return {};
    const auto& registry = game::CardRegistry::official();
    const auto& ids = snapshot.players.front().deckIds;
    std::vector<CardView> cards;
    cards.reserve(ids.size());
    for (const auto& id : ids) {
        if (const auto* def = registry.find(id)) cards.push_back(cardView(*def, def->description));
    }
    return cards;
}

LocalGameSession::StandaloneBattle::StandaloneBattle(std::uint64_t initialSeed, std::span<PlayerSetupView> players)
    : seed(initialSeed), engine(game::CardRegistry::official(), seed),
      openingPlayers(std::make_move_iterator(players.begin()), std::make_move_iterator(players.end())) {
    for (auto& player : openingPlayers) player.id = engine.addPlayer(makePlayer(player));
    if (openingPlayers.size() == 2) {
        engine.addEnemy({"巡逻兵", 30, std::make_unique<game::BasicAttackEnemyAI>(7, "攻击"), "compliance_sentinel"});
    }
    engine.addEnemy({"狂暴怪", 24, std::make_unique<game::ReactiveBruteAI>(), "ban_enforcer"});
    engine.startBattle();
}

game::BattleEngine* LocalGameSession::currentBattle() {
    if (auto* run = std::get_if<game::AdventureRun>(&mode_)) return run->activeBattle();
    if (auto* standalone = std::get_if<StandaloneBattle>(&mode_)) return &standalone->engine;
    return nullptr;
}

std::string LocalGameSession::scopeId() const {
    if (const auto* run = std::get_if<game::AdventureRun>(&mode_)) return "adventure:" + std::to_string(run->config().seed);
    if (const auto* standalone = std::get_if<StandaloneBattle>(&mode_)) return "battle:" + std::to_string(standalone->seed);
    return {};
}

RequestContext LocalGameSession::nextContext(ActorId playerId) {
    const auto id = nextRequestId_++;
    return {id, id, scopeId(), playerId, currentBattle() ? battleId(battleNumber_) : std::string{}};
}

void LocalGameSession::submit(RequestContext context, Request request) {
    if (inRequest_) {
        pending_.push_back({std::move(context), false, SessionError::ReentrancyNotAllowed, "结算中，请稍后操作", snapshot()});
        return;
    }
    struct Guard {
        bool& flag;
        explicit Guard(bool& f) : flag(f) { flag = true; }
        ~Guard() { flag = false; }
    } guard{inRequest_};

    const auto previousBattle = battleNumber_;
    const auto* battle = currentBattle();
    const auto start = battle ? battle->eventLog().size() : 0;
    Result result;
    if (!context.battleId.empty() && (!battle || context.battleId != battleId(battleNumber_))) {
        result = {SessionError::InvalidRequest, "请求不属于当前战斗"};
    } else {
        result = std::visit([this, &context](auto& command) {
            return process(context.playerId, std::move(command));
        }, request);
    }
    const bool accepted = result.error == SessionError::None;
    if (accepted) ++revision_;
    pending_.push_back({std::move(context), accepted, result.error, std::move(result.message),
                        makeSnapshot(previousBattle == battleNumber_ ? start : 0)});
}

LocalGameSession::Result LocalGameSession::fromBattle(game::CommandResult result) {
    if (result.ok) return {};
    return {sessionError(result.error), std::move(result.debugMessage)};
}

LocalGameSession::Result LocalGameSession::fromStation(game::StationCommandResult result) {
    if (result.ok) return {};
    return {SessionError::StationActionRejected, std::move(result.message)};
}

LocalGameSession::Result LocalGameSession::process(ActorId, StartAdventure start) {
    mode_.emplace<game::AdventureRun>(game::AdventureConfig{
        .character = start.character,
        .seed = start.seed,
        .customStarterDeckIds = std::move(start.customDeck),
    });
    return {};
}

LocalGameSession::Result LocalGameSession::process(ActorId, StartBattle start) {
    mode_.emplace<StandaloneBattle>(start.seed, std::span{&start.player, 1});
    ++battleNumber_;
    return {};
}

LocalGameSession::Result LocalGameSession::process(ActorId, StartCoopBattle start) {
    mode_.emplace<StandaloneBattle>(start.seed, start.players);
    ++battleNumber_;
    return {};
}

LocalGameSession::Result LocalGameSession::process(ActorId player, PlayCard card) {
    auto* battle = currentBattle();
    if (!battle) return {SessionError::WrongPhase, "当前没有战斗"};
    return fromBattle(battle->submitPlayCard({player, card.cardUid, card.targetId}));
}

LocalGameSession::Result LocalGameSession::process(ActorId player, EndTurn) {
    auto* battle = currentBattle();
    if (!battle) return {SessionError::WrongPhase, "当前没有战斗"};
    return fromBattle(battle->submitEndTurn({player}));
}

LocalGameSession::Result LocalGameSession::process(ActorId player, SelectCard card) {
    auto* battle = currentBattle();
    if (!battle) return {SessionError::WrongPhase, "当前没有战斗"};
    return fromBattle(battle->submitCardSelection({player, card.cardUid}));
}

LocalGameSession::Result LocalGameSession::process(ActorId, EnterNode node) {
    auto* run = std::get_if<game::AdventureRun>(&mode_);
    if (!run) return {SessionError::WrongPhase, "当前没有冒险"};
    if (run->phase() == game::RunPhase::InBattle && run->activeNodeId() == node.nodeId) return {};
    if (!run->enterNodeStationOrBattle(node.nodeId)) return {SessionError::WrongPhase, "该节点当前不可进入"};
    if (run->activeBattle()) ++battleNumber_;
    return {};
}

LocalGameSession::Result LocalGameSession::process(ActorId, ContinueAfterBattle) {
    auto* run = std::get_if<game::AdventureRun>(&mode_);
    if (!run || !run->finishActiveBattle()) return {SessionError::WrongPhase, "战斗尚未结束"};
    return {};
}

LocalGameSession::Result LocalGameSession::process(ActorId, SelectReward reward) {
    auto* run = std::get_if<game::AdventureRun>(&mode_);
    if (!run || !run->selectRewardCard(reward.choice)) return {SessionError::WrongPhase, "当前不能选择该奖励"};
    return {};
}

LocalGameSession::Result LocalGameSession::process(ActorId, SkipReward) {
    auto* run = std::get_if<game::AdventureRun>(&mode_);
    if (!run || !run->skipReward()) return {SessionError::WrongPhase, "当前不能跳过奖励"};
    return {};
}

LocalGameSession::Result LocalGameSession::process(ActorId, RestartAdventure restart) {
    const auto* run = std::get_if<game::AdventureRun>(&mode_);
    if (!run) return {SessionError::WrongPhase, "当前没有冒险"};
    auto cfg = run->config();
    cfg.seed = restart.seed;
    mode_.emplace<game::AdventureRun>(std::move(cfg));
    return {};
}

LocalGameSession::Result LocalGameSession::process(ActorId, const ClaimFreeRelic& claim) {
    auto* run = std::get_if<game::AdventureRun>(&mode_);
    if (!run) return {SessionError::WrongPhase, "当前没有冒险"};
    return fromStation(run->claimFreeRelic(claim.relicId));
}

LocalGameSession::Result LocalGameSession::process(ActorId, const BuyOffer& offer) {
    auto* run = std::get_if<game::AdventureRun>(&mode_);
    if (!run) return {SessionError::WrongPhase, "当前没有冒险"};
    return fromStation(run->buyOffer(offer.offerId, offer.deckIndex));
}

LocalGameSession::Result LocalGameSession::process(ActorId, RestAtCampfire) {
    auto* run = std::get_if<game::AdventureRun>(&mode_);
    if (!run) return {SessionError::WrongPhase, "当前没有冒险"};
    return fromStation(run->restAtCampfire());
}

LocalGameSession::Result LocalGameSession::process(ActorId, LeaveStation) {
    auto* run = std::get_if<game::AdventureRun>(&mode_);
    if (!run) return {SessionError::WrongPhase, "当前没有冒险"};
    return fromStation(run->leaveStation());
}

GameSnapshot LocalGameSession::makeSnapshot(std::size_t start) const {
    GameSnapshot r;
    r.revision = revision_;
    r.scopeId = scopeId();
    const game::BattleEngine* battle = nullptr;
    if (const auto* run = std::get_if<game::AdventureRun>(&mode_)) {
        r.mode = GameMode::SoloAdventure;
        r.seed = run->config().seed;
        r.controlledPlayers = {1};
        battle = run->activeBattle();
        r.phase = run->phase();
        r.heroHp = run->hp();
        r.heroMaxHp = run->maxHp();
        r.completedNodes = run->completedNodeCount();
        r.heroName = run->heroName();
        r.gold = run->gold();
        r.paidRelicsPurchased = run->paidRelicsPurchased();
        r.newRelicsAcquired = run->newRelicsAcquired();
        r.lastRewardGold = run->lastRewardGold();
        if (const auto& relId = run->lastRewardRelicId()) {
            r.lastRewardRelic = relicView(*relId, run->relicRegistry());
        }
        for (const auto& id : run->relicIds()) {
            r.relics.push_back(relicView(id, run->relicRegistry()));
        }
        r.visitedPath = run->visitedPath();
        r.battlesWon = run->battlesWon();
        r.elitesWon = run->elitesWon();
        r.goldEarnedTotal = run->goldEarnedTotal();
        r.goldSpentTotal = run->goldSpentTotal();

        r.players.push_back({.id = 1, .name = r.heroName, .character = run->config().character,
                             .maxHp = run->maxHp(), .deckIds = run->masterDeck()});
        r.mapNodes.reserve(run->nodes().size());
        for (const auto& n : run->nodes()) {
            const bool activeHere = (run->phase() == game::RunPhase::InBattle
                || run->phase() == game::RunPhase::AtCampfire
                || run->phase() == game::RunPhase::AtSupplyVault)
                && run->activeNodeId() == n.id;
            r.mapNodes.push_back(MapNodeView{
                .id = n.id,
                .row = n.row,
                .col = n.col,
                .title = n.concealed ? "未知信号" : n.title,
                .subtitle = n.concealed ? "进入后揭晓" : n.subtitle,
                .kind = n.concealed ? game::MapNodeKind::Unknown : n.kind,
                .nextNodes = n.nextNodes,
                .available = run->canEnterNode(n.id),
                .completed = run->isNodeCompleted(n.id),
                .inProgress = activeHere,
                .layer = n.layer,
                .merchant = n.concealed ? game::MerchantId::None : n.merchant,
                .enemiesSummary = n.concealed ? "可能遭遇普通敌人，也可能找到驻有商人的营火。" : n.enemiesSummary,
                .rewardSummary = n.concealed ? "进入后揭晓，无法返回岔路。" : n.rewardSummary,
                .missed = run->isNodeMissed(n.id),
            });
        }
        for (const auto& id : run->rewardChoices()) r.rewards.push_back(rewardView(id, run->registry()));

        if (const auto& st = run->activeStation()) {
            StationView sv;
            sv.nodeId = st->nodeId;
            sv.title = st->title;
            sv.isVault = st->isVault;
            sv.primaryMerchant = st->primaryMerchant;
            sv.campfireState = st->campfireState;
            sv.healAmount = game::characterCampfireHeal(run->config().character);
            sv.canRest = run->canRestAtCampfire(&sv.restUnavailableReason);
            for (const auto& rid : st->freeRelicChoices) {
                sv.freeRelicChoices.push_back(relicView(rid, run->relicRegistry()));
            }
            for (const auto& offer : st->offers) {
                StationOfferView ov;
                ov.offerId = offer.offerId;
                ov.kind = offer.kind;
                ov.merchant = offer.merchant;
                ov.targetId = offer.targetId;
                ov.title = offer.title;
                ov.description = offer.description;
                if (offer.kind == game::OfferKind::Card) {
                    if (const auto* def = run->registry().find(offer.targetId)) ov.artPath = def->artPath;
                } else if (offer.kind == game::OfferKind::Relic) {
                    if (const auto* def = run->relicRegistry().find(offer.targetId)) ov.artPath = def->iconPath;
                }
                ov.price = offer.price;
                ov.remainingStock = offer.remainingStock;
                ov.canBuy = run->canBuyOffer(offer, &ov.unavailableReason);
                ov.eligibleDeckIndices = run->eligibleDeckIndices(offer.kind);
                sv.offers.push_back(std::move(ov));
            }
            sv.lastFeedback = st->lastFeedback;
            sv.lastMerchantClip = st->lastMerchantClip;
            sv.lastMerchantSpeaker = st->lastMerchantSpeaker;
            r.station = std::move(sv);
        }
        if (battle) {
            const auto& hero = battle->players().front();
            r.battlePlayers.push_back({hero.id, hero.name, run->config().character, hero.maxHp,
                                       hero.maxEnergy, hero.drawPerTurn, run->masterDeck()});
        }
    } else if (const auto* standalone = std::get_if<StandaloneBattle>(&mode_)) {
        r.mode = GameMode::StandaloneBattle;
        r.phase = game::RunPhase::InBattle;
        r.seed = standalone->seed;
        r.battlePlayers = standalone->openingPlayers;
        for (const auto& player : r.battlePlayers) r.controlledPlayers.push_back(player.id);
        battle = &standalone->engine;
    } else {
        return r;
    }
    r.connection = ConnectionState::Connected;
    if (const auto* e = battle) {
        r.battleId = battleId(battleNumber_);
        r.round = e->round(); r.battlePhase = e->phase();
        for (const auto& p : e->players()) {
            r.playerStatuses.push_back(p.statuses);
            r.hp.push_back(p.hp); r.maxHp.push_back(p.maxHp);
            r.energy.push_back(p.energy); r.maxEnergy.push_back(p.maxEnergy);
            r.playerBlocks.push_back(p.block); r.endedTurn.push_back(p.endedTurn);
            r.drawCounts.push_back(p.deck.drawPile().size()); r.exhaustCounts.push_back(p.deck.exhaustPile().size());
        }
        for (const auto& en : e->enemies()) {
            const auto& intent = en.intent;
            const auto target = intent.targetId();
            const int damage = intent.damage();
            r.enemies.push_back(EnemyView{
                .id = en.id,
                .name = en.name,
                .hp = en.hp,
                .maxHp = en.maxHp,
                .block = en.block,
                .statuses = en.statuses,
                .intent = EnemyIntentView{
                    .label = intent.label,
                    .damage = damage > 0 ? e->previewDamage(en.id, target, damage, false) : 0,
                    .block = intent.block(),
                    .targetId = target,
                    .kind = intent.kind(),
                },
                .archetypeId = en.archetypeId,
                .phase = en.phase,
            });
        }
        if (const auto& s = e->pendingSelection()) {
            SelectionView v{s->playerId, s->kind, {}};
            if (const auto* p = e->findPlayer(s->playerId)) {
                v.candidates = battleCardViews(s->sourceCards(p->deck), *e);
                std::erase_if(v.candidates, [&s](const auto& c) {
                    return std::find(s->candidates.begin(), s->candidates.end(), c.uid) == s->candidates.end();
                });
            }
            r.selection = std::move(v);
        }
        for (const auto& player : e->players()) {
            appendBattleCards(r.hand, player.deck.hand(), *e);
            appendBattleCards(r.discard, player.deck.discardPile(), *e);
            appendBattleCards(r.drawPile, player.deck.drawPile(), *e);
        }
        std::ranges::sort(r.drawPile, [](const CardView& a, const CardView& b) {
            return std::tie(a.ownerId, a.definitionId, a.name, a.cost, a.uid)
                 < std::tie(b.ownerId, b.definitionId, b.name, b.cost, b.uid);
        });
        const auto& log = e->eventLog();
        start = std::min(start, log.size());
        r.eventBegin = start;
        r.eventEnd = log.size();
        r.events.assign(log.begin() + static_cast<std::ptrdiff_t>(start), log.end());
    }
    return r;
}

GameSnapshot LocalGameSession::snapshot() const { return makeSnapshot(0); }
std::vector<Update> LocalGameSession::drainUpdates() { return std::exchange(pending_, {}); }
void LocalGameSession::disconnect() {
    mode_.emplace<std::monostate>();
    pending_.clear();
}
} // namespace spire::session
