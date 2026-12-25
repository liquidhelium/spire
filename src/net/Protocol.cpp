#include "spire/net/Protocol.hpp"

#include <concepts>
#include <limits>
#include <type_traits>
#include <utility>

namespace spire::net {
namespace {

// Protocol v4 tags are independent of the order of the C++ variant alternatives.
enum class MessageKind : std::uint8_t {
    Request = 1, Update = 2, Hello = 3, RoomCommand = 4, RoomState = 5, RoomError = 6, Ping = 7, Pong = 8,
};

enum class RequestTag : std::uint8_t {
    StartAdventure = 0, StartBattle = 1, StartCoopBattle = 2, PlayCard = 3, EndTurn = 4,
    SelectCard = 5, EnterNode = 6, ContinueAfterBattle = 7, SelectReward = 8, SkipReward = 9,
    RestartAdventure = 10, ClaimFreeRelic = 11, BuyOffer = 12, RestAtCampfire = 13, LeaveStation = 14,
};

struct Writer {
    std::vector<std::uint8_t> data;
    void bytes(const void* p, std::size_t n) {
        if (n) data.insert(data.end(), static_cast<const std::uint8_t*>(p), static_cast<const std::uint8_t*>(p) + n);
    }
    template<std::integral T> void integer(T value) {
        using U = std::make_unsigned_t<T>;
        U v = static_cast<U>(value);
        for (unsigned i = 0; i < sizeof(T) * 8; i += 8) data.push_back(static_cast<std::uint8_t>(v >> i));
    }
    void boolean(bool v) { integer<std::uint8_t>(v); }
    template<typename E> void enumeration(E v) requires std::is_enum_v<E> {
        integer<std::underlying_type_t<E>>(static_cast<std::underlying_type_t<E>>(v));
    }
    void text(std::string_view v) { integer<std::uint32_t>(static_cast<std::uint32_t>(v.size())); bytes(v.data(), v.size()); }
    template<typename T> void optional(const std::optional<T>& v) { boolean(v.has_value()); if (v) write(*v); }
    template<typename T> void list(const std::vector<T>& v) {
        integer<std::uint32_t>(static_cast<std::uint32_t>(v.size()));
        // libc++ can return a proxy even for const vector<bool>. Encode the element type.
        for (const auto& x : v) write<T>(x);
    }
    void counts(const std::vector<std::size_t>& values) {
        integer(static_cast<std::uint32_t>(values.size()));
        for (const auto value : values) integer<std::uint64_t>(value);
    }
    template<typename T> void write(const T& v);
};

// All wire enums in v4 are contiguous. Require explicit endpoints at every call site.
struct Reader {
    std::span<const std::uint8_t> data;
    std::size_t pos = 0;
    bool ok = true;
    std::uint32_t remainingElements = 16384;

    template<std::integral T> T integer() {
        if (!ok || sizeof(T) > data.size() - pos) { ok = false; return {}; }
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i)
            value |= static_cast<std::uint64_t>(data[pos++]) << (8 * i);
        return static_cast<T>(value);
    }
    std::size_t sizeValue() {
        const auto value = integer<std::uint64_t>();
        if (!ok || value > (std::numeric_limits<std::size_t>::max)()) { ok = false; return 0; }
        return static_cast<std::size_t>(value);
    }
    bool boolean() {
        const auto value = integer<std::uint8_t>();
        if (value > 1) ok = false;
        return value == 1;
    }
    template<typename E> E enumeration(E first, E last) {
        using U = std::underlying_type_t<E>;
        const auto raw = integer<U>();
        if (!ok || raw < static_cast<U>(first) || raw > static_cast<U>(last)) { ok = false; return first; }
        return static_cast<E>(raw);
    }
    std::string text() {
        const auto n = integer<std::uint32_t>();
        if (!ok || n > 65536 || n > data.size() - pos) { ok = false; return {}; }
        std::string result(reinterpret_cast<const char*>(data.data() + pos), n);
        pos += n;
        return result;
    }
    template<typename T> std::optional<T> optional() {
        if (!ok || !boolean()) return std::nullopt;
        auto value = read<T>();
        if (!ok) return std::nullopt;
        return value;
    }
    template<typename T, typename ReadOne> std::vector<T> readList(ReadOne readOne) {
        const auto n = integer<std::uint32_t>();
        if (!ok || n > 4096 || n > remainingElements || n > data.size() - pos) { ok = false; return {}; }
        remainingElements -= n;
        std::vector<T> result;
        result.reserve(n);
        for (std::uint32_t i = 0; i < n && ok; ++i) result.push_back(readOne());
        return result;
    }
    template<typename T> std::vector<T> list() {
        return readList<T>([this] { return read<T>(); });
    }
    std::vector<std::size_t> counts() {
        return readList<std::size_t>([this] { return sizeValue(); });
    }
    template<typename T> T read();
};

using session::ActorId;
using session::CardInstanceId;
using session::GameSnapshot;
using session::CardView;
using session::RelicView;
using session::EnemyView;
using session::PlayerSetupView;
using session::GameMode;
using session::ConnectionState;
using session::Request;
using session::RequestContext;
using session::Update;
using session::SessionError;

template<> void Writer::write(const std::string& v) { text(v); }
template<> void Writer::write(const int& v) { integer(v); }
template<> void Writer::write(const unsigned int& v) { integer(v); }
template<> void Writer::write(const std::uint64_t& v) { integer(v); }
template<> void Writer::write(const bool& v) { boolean(v); }
template<> void Writer::write(const std::vector<std::string>& v) { list(v); }

template<> void Writer::write(const RequestContext& v) {
    integer(v.id);
    integer(v.sequence);
    text(v.scopeId);
    integer(v.playerId);
    text(v.battleId);
}
template<> void Writer::write(const PlayerSetupView& v) {
    integer(v.id);
    text(v.name);
    enumeration(v.character);
    integer(v.maxHp);
    integer(v.maxEnergy);
    integer(v.drawPerTurn);
    list(v.deckIds);
}
template<> void Writer::write(const game::StatusEntry& v) { enumeration(v.type); integer(v.stacks); }
template<> void Writer::write(const game::BattleEvent& v) {
    enumeration(v.type);
    integer(v.round);
    integer(v.sourceId);
    integer(v.targetId);
    integer(v.cardUid);
    text(v.cardDefId);
    enumeration(v.fromPile);
    enumeration(v.toPile);
    enumeration(v.status);
    enumeration(v.damageKind);
    integer(v.value);
    integer(v.secondaryValue);
    integer(v.tertiaryValue);
    boolean(v.flag);
    enumeration(v.error);
    text(v.detail);
}
template<> void Writer::write(const std::vector<game::StatusEntry>& v) { list(v); }
template<> void Writer::write(const session::CardTargetPreviewView& v) { integer(v.targetId); text(v.description); }
template<> void Writer::write(const CardView& v) {
    integer(v.uid);
    integer(v.ownerId);
    text(v.definitionId);
    text(v.name);
    text(v.description);
    enumeration(v.type);
    enumeration(v.target);
    integer(v.cost);
    boolean(v.isXCost);
    boolean(v.affordable);
    enumeration(v.rarity);
    enumeration(v.pool);
    text(v.artPath);
    list(v.targetPreviews);
}
template<> void Writer::write(const RelicView& v) {
    text(v.id);
    text(v.name);
    text(v.description);
    text(v.iconPath);
}
template<> void Writer::write(const session::EnemyIntentView& v) {
    text(v.label);
    integer(v.damage);
    boolean(v.isAttack);
    integer(v.targetId);
    integer(v.secondaryValue);
    enumeration(v.kind);
    text(v.actionKey);
}
template<> void Writer::write(const EnemyView& v) {
    integer(v.id);
    text(v.name);
    integer(v.hp);
    integer(v.maxHp);
    integer(v.block);
    list(v.statuses);
    write(v.intent);
    text(v.archetypeId);
    integer(v.phase);
}
template<> void Writer::write(const session::SelectionView& v) {
    integer(v.playerId);
    enumeration(v.kind);
    enumeration(v.sourcePile);
    list(v.candidates);
}
template<> void Writer::write(const session::MapNodeView& v) {
    integer(v.id);
    integer(v.row);
    integer(v.col);
    text(v.title);
    text(v.subtitle);
    enumeration(v.kind);
    list(v.nextNodes);
    boolean(v.available);
    boolean(v.completed);
    boolean(v.inProgress);
    integer(v.layer);
    enumeration(v.merchant);
    text(v.enemiesSummary);
    text(v.rewardSummary);
    boolean(v.missed);
}
template<> void Writer::write(const session::StationOfferView& v) {
    text(v.offerId);
    enumeration(v.kind);
    enumeration(v.merchant);
    text(v.targetId);
    text(v.title);
    text(v.description);
    text(v.artPath);
    integer(v.price);
    integer(v.remainingStock);
    boolean(v.canBuy);
    text(v.unavailableReason);
    counts(v.eligibleDeckIndices);
}
template<> void Writer::write(const session::StationView& v) {
    integer(v.nodeId);
    text(v.title);
    boolean(v.isVault);
    enumeration(v.primaryMerchant);
    enumeration(v.campfireState);
    integer(v.healAmount);
    boolean(v.canRest);
    text(v.restUnavailableReason);
    list(v.freeRelicChoices);
    list(v.offers);
    text(v.lastFeedback);
    text(v.lastMerchantClip);
    enumeration(v.lastMerchantSpeaker);
}
template<> void Writer::write(const GameSnapshot& v) {
    integer(v.revision);
    enumeration(v.mode);
    enumeration(v.connection);
    enumeration(v.phase);
    list(v.controlledPlayers);
    list(v.players);
    list(v.battlePlayers);
    list(v.enemies);
    list(v.hand);
    list(v.discard);
    list(v.drawPile);
    counts(v.drawCounts);
    counts(v.exhaustCounts);
    list(v.hp);
    list(v.maxHp);
    list(v.playerBlocks);
    list(v.playerStatuses);
    list(v.energy);
    list(v.maxEnergy);
    list(v.endedTurn);
    integer(v.round);
    enumeration(v.battlePhase);
    optional(v.selection);
    list(v.mapNodes);
    list(v.rewards);
    text(v.battleId);
    integer(v.eventBegin);
    integer(v.eventEnd);
    list(v.events);
    integer(v.heroHp);
    integer(v.heroMaxHp);
    integer(v.completedNodes);
    integer(v.seed);
    text(v.scopeId);
    text(v.heroName);
    integer(v.gold);
    integer(v.paidRelicsPurchased);
    integer(v.newRelicsAcquired);
    integer(v.lastRewardGold);
    optional(v.lastRewardRelic);
    list(v.relics);
    optional(v.station);
    list(v.visitedPath);
    integer(v.battlesWon);
    integer(v.elitesWon);
    integer(v.goldEarnedTotal);
    integer(v.goldSpentTotal);
    enumeration(v.merchantPreset);
}
template<> void Writer::write(const Update& v) {
    write(v.context);
    boolean(v.accepted);
    enumeration(v.error);
    text(v.message);
    write(v.snapshot);
}

struct RequestWriter {
    Writer& w;

    void operator()(const session::StartAdventure& v) const {
        w.enumeration(RequestTag::StartAdventure);
        w.enumeration(v.character);
        w.integer(v.seed);
        w.optional(v.customDeck);
        w.enumeration(v.merchantPreset);
    }
    void operator()(const session::StartBattle& v) const {
        w.enumeration(RequestTag::StartBattle);
        w.write(v.player);
        w.integer(v.seed);
    }
    void operator()(const session::StartCoopBattle& v) const {
        w.enumeration(RequestTag::StartCoopBattle);
        w.write(v.players[0]);
        w.write(v.players[1]);
        w.integer(v.seed);
    }
    void operator()(session::PlayCard v) const {
        w.enumeration(RequestTag::PlayCard);
        w.integer(v.cardUid);
        w.optional(v.targetId);
    }
    void operator()(session::EndTurn) const { w.enumeration(RequestTag::EndTurn); }
    void operator()(session::SelectCard v) const { w.enumeration(RequestTag::SelectCard); w.integer(v.cardUid); }
    void operator()(session::EnterNode v) const { w.enumeration(RequestTag::EnterNode); w.integer(v.nodeId); }
    void operator()(session::ContinueAfterBattle) const { w.enumeration(RequestTag::ContinueAfterBattle); }
    void operator()(session::SelectReward v) const {
        w.enumeration(RequestTag::SelectReward);
        w.integer<std::uint64_t>(v.choice);
    }
    void operator()(session::SkipReward) const { w.enumeration(RequestTag::SkipReward); }
    void operator()(session::RestartAdventure v) const { w.enumeration(RequestTag::RestartAdventure); w.integer(v.seed); }
    void operator()(const session::ClaimFreeRelic& v) const { w.enumeration(RequestTag::ClaimFreeRelic); w.text(v.relicId); }
    void operator()(const session::BuyOffer& v) const {
        w.enumeration(RequestTag::BuyOffer);
        w.text(v.offerId);
        w.boolean(v.deckIndex.has_value());
        if (v.deckIndex) w.integer<std::uint64_t>(*v.deckIndex);
    }
    void operator()(session::RestAtCampfire) const { w.enumeration(RequestTag::RestAtCampfire); }
    void operator()(session::LeaveStation) const { w.enumeration(RequestTag::LeaveStation); }
};

template<> void Writer::write(const LanSeatState& v) {
    integer(v.seatId);
    boolean(v.occupied);
    boolean(v.connected);
    text(v.playerName);
    boolean(v.character.has_value());
    if (v.character) enumeration(*v.character);
    boolean(v.ready);
    boolean(v.returnConfirmed);
}
template<> void Writer::write(const LanRoomCommand& v) {
    enumeration(v.kind);
    boolean(v.character.has_value());
    if (v.character) enumeration(*v.character);
    boolean(v.ready);
}
template<> void Writer::write(const LanRoomState& v) {
    integer(v.roomRevision);
    integer(v.matchNumber);
    enumeration(v.phase);
    integer(v.assignedSeatId);
    text(v.activeBattleId);
    integer(v.activeSeed);
    write(v.seats[0]);
    write(v.seats[1]);
    text(v.statusNotice);
}
template<> void Writer::write(const LanRoomError& v) {
    enumeration(v.code);
    integer(v.expectedVersion);
    text(v.message);
}

template<> std::string Reader::read<std::string>() { return text(); }
template<> int Reader::read<int>() { return integer<int>(); }
template<> unsigned int Reader::read<unsigned int>() { return integer<unsigned int>(); }
template<> std::uint64_t Reader::read<std::uint64_t>() { return integer<std::uint64_t>(); }
template<> bool Reader::read<bool>() { return boolean(); }
template<> std::vector<std::string> Reader::read<std::vector<std::string>>() { return list<std::string>(); }

template<> RequestContext Reader::read<RequestContext>() {
    RequestContext v;
    v.id = integer<std::uint64_t>();
    v.sequence = integer<std::uint64_t>();
    v.scopeId = text();
    v.playerId = integer<ActorId>();
    v.battleId = text();
    return v;
}
template<> PlayerSetupView Reader::read<PlayerSetupView>() {
    PlayerSetupView v;
    v.id = integer<ActorId>();
    v.name = text();
    v.character = enumeration(game::CharacterId::BigFatFish, game::CharacterId::SmallFatFish);
    v.maxHp = integer<int>();
    v.maxEnergy = integer<int>();
    v.drawPerTurn = integer<int>();
    v.deckIds = list<std::string>();
    return v;
}
template<> game::StatusEntry Reader::read<game::StatusEntry>() {
    game::StatusEntry v;
    v.type = enumeration(game::StatusType::Poison, game::StatusType::BlockOnExhaust);
    v.stacks = integer<int>();
    return v;
}
template<> game::BattleEvent Reader::read<game::BattleEvent>() {
    game::BattleEvent v;
    v.type = enumeration(game::BattleEventType::BattleStarted, game::BattleEventType::CommandRejected);
    v.round = integer<int>();
    v.sourceId = integer<ActorId>();
    v.targetId = integer<ActorId>();
    v.cardUid = integer<CardInstanceId>();
    v.cardDefId = text();
    v.fromPile = enumeration(game::PileType::Draw, game::PileType::Exhaust);
    v.toPile = enumeration(game::PileType::Draw, game::PileType::Exhaust);
    v.status = enumeration(game::StatusType::Poison, game::StatusType::BlockOnExhaust);
    v.damageKind = enumeration(game::DamageKind::Attack, game::DamageKind::Piercing);
    v.value = integer<int>();
    v.secondaryValue = integer<int>();
    v.tertiaryValue = integer<int>();
    v.flag = boolean();
    v.error = enumeration(game::CommandError::None, game::CommandError::InvalidSelection);
    v.detail = text();
    return v;
}
template<> std::vector<game::StatusEntry> Reader::read<std::vector<game::StatusEntry>>() { return list<game::StatusEntry>(); }
template<> session::CardTargetPreviewView Reader::read<session::CardTargetPreviewView>() { return {integer<ActorId>(), text()}; }
template<> CardView Reader::read<CardView>() {
    CardView v;
    v.uid = integer<CardInstanceId>();
    v.ownerId = integer<ActorId>();
    v.definitionId = text();
    v.name = text();
    v.description = text();
    v.type = enumeration(game::CardType::Attack, game::CardType::Curse);
    v.target = enumeration(game::TargetType::None, game::TargetType::AllAllies);
    v.cost = integer<int>();
    v.isXCost = boolean();
    v.affordable = boolean();
    v.rarity = enumeration(game::CardRarity::Starter, game::CardRarity::Rare);
    v.pool = enumeration(game::CardPool::BigFatFish, game::CardPool::Shared);
    v.artPath = text();
    v.targetPreviews = list<session::CardTargetPreviewView>();
    return v;
}
template<> RelicView Reader::read<RelicView>() {
    RelicView v;
    v.id = text();
    v.name = text();
    v.description = text();
    v.iconPath = text();
    return v;
}
template<> session::EnemyIntentView Reader::read<session::EnemyIntentView>() {
    session::EnemyIntentView v;
    v.label = text();
    v.damage = integer<int>();
    v.isAttack = boolean();
    v.targetId = integer<ActorId>();
    v.secondaryValue = integer<int>();
    v.kind = enumeration(game::EnemyIntentKind::Attack, game::EnemyIntentKind::Rage);
    v.actionKey = text();
    return v;
}
template<> EnemyView Reader::read<EnemyView>() {
    EnemyView v;
    v.id = integer<ActorId>();
    v.name = text();
    v.hp = integer<int>();
    v.maxHp = integer<int>();
    v.block = integer<int>();
    v.statuses = list<game::StatusEntry>();
    v.intent = read<session::EnemyIntentView>();
    v.archetypeId = text();
    v.phase = integer<int>();
    return v;
}
template<> session::SelectionView Reader::read<session::SelectionView>() {
    session::SelectionView v;
    v.playerId = integer<ActorId>();
    v.kind = enumeration(game::SelectionKind::ExhaustHand, game::SelectionKind::RecoverDiscard);
    v.sourcePile = enumeration(game::PileType::Draw, game::PileType::Exhaust);
    v.candidates = list<CardView>();
    return v;
}
template<> session::MapNodeView Reader::read<session::MapNodeView>() {
    session::MapNodeView v;
    v.id = integer<int>();
    v.row = integer<int>();
    v.col = integer<int>();
    v.title = text();
    v.subtitle = text();
    v.kind = enumeration(game::MapNodeKind::Combat, game::MapNodeKind::Boss);
    v.nextNodes = list<int>();
    v.available = boolean();
    v.completed = boolean();
    v.inProgress = boolean();
    v.layer = integer<int>();
    v.merchant = enumeration(game::MerchantId::None, game::MerchantId::BothVault);
    v.enemiesSummary = text();
    v.rewardSummary = text();
    v.missed = boolean();
    return v;
}
template<> session::StationOfferView Reader::read<session::StationOfferView>() {
    session::StationOfferView v;
    v.offerId = text();
    v.kind = enumeration(game::OfferKind::Card, game::OfferKind::UpgradeCard);
    v.merchant = enumeration(game::MerchantId::None, game::MerchantId::BothVault);
    v.targetId = text();
    v.title = text();
    v.description = text();
    v.artPath = text();
    v.price = integer<int>();
    v.remainingStock = integer<int>();
    v.canBuy = boolean();
    v.unavailableReason = text();
    v.eligibleDeckIndices = counts();
    return v;
}
template<> session::StationView Reader::read<session::StationView>() {
    session::StationView v;
    v.nodeId = integer<int>();
    v.title = text();
    v.isVault = boolean();
    v.primaryMerchant = enumeration(game::MerchantId::None, game::MerchantId::BothVault);
    v.campfireState = enumeration(game::CampfireState::Undecided, game::CampfireState::Rested);
    v.healAmount = integer<int>();
    v.canRest = boolean();
    v.restUnavailableReason = text();
    v.freeRelicChoices = list<RelicView>();
    v.offers = list<session::StationOfferView>();
    v.lastFeedback = text();
    v.lastMerchantClip = text();
    v.lastMerchantSpeaker = enumeration(game::MerchantId::None, game::MerchantId::BothVault);
    return v;
}
template<> GameSnapshot Reader::read<GameSnapshot>() {
    GameSnapshot v;
    v.revision = integer<std::uint64_t>();
    v.mode = enumeration(GameMode::SoloAdventure, GameMode::StandaloneBattle);
    v.connection = enumeration(ConnectionState::Disconnected, ConnectionState::Reconnecting);
    v.phase = enumeration(game::RunPhase::ChoosingNode, game::RunPhase::Defeat);
    v.controlledPlayers = list<ActorId>();
    v.players = list<PlayerSetupView>();
    v.battlePlayers = list<PlayerSetupView>();
    v.enemies = list<EnemyView>();
    v.hand = list<CardView>();
    v.discard = list<CardView>();
    v.drawPile = list<CardView>();
    v.drawCounts = counts();
    v.exhaustCounts = counts();
    v.hp = list<int>();
    v.maxHp = list<int>();
    v.playerBlocks = list<int>();
    v.playerStatuses = list<std::vector<game::StatusEntry>>();
    v.energy = list<int>();
    v.maxEnergy = list<int>();
    v.endedTurn = list<bool>();
    v.round = integer<int>();
    v.battlePhase = enumeration(game::BattlePhase::NotStarted, game::BattlePhase::Defeat);
    v.selection = optional<session::SelectionView>();
    v.mapNodes = list<session::MapNodeView>();
    v.rewards = list<CardView>();
    v.battleId = text();
    v.eventBegin = integer<std::uint64_t>();
    v.eventEnd = integer<std::uint64_t>();
    v.events = list<game::BattleEvent>();
    v.heroHp = integer<int>();
    v.heroMaxHp = integer<int>();
    v.completedNodes = integer<int>();
    v.seed = integer<std::uint64_t>();
    v.scopeId = text();
    v.heroName = text();
    v.gold = integer<int>();
    v.paidRelicsPurchased = integer<int>();
    v.newRelicsAcquired = integer<int>();
    v.lastRewardGold = integer<int>();
    v.lastRewardRelic = optional<RelicView>();
    v.relics = list<RelicView>();
    v.station = optional<session::StationView>();
    v.visitedPath = list<int>();
    v.battlesWon = integer<int>();
    v.elitesWon = integer<int>();
    v.goldEarnedTotal = integer<int>();
    v.goldSpentTotal = integer<int>();
    v.merchantPreset = enumeration(game::MerchantPreset::DefaultDoubaoCenter, game::MerchantPreset::LegacyV7RandomCenter);

    const auto n = v.battlePlayers.size();
    if (v.hp.size() != n || v.maxHp.size() != n || v.playerBlocks.size() != n || v.playerStatuses.size() != n
        || v.energy.size() != n || v.maxEnergy.size() != n || v.endedTurn.size() != n || v.drawCounts.size() != n
        || v.exhaustCounts.size() != n || v.eventEnd < v.eventBegin || v.eventEnd - v.eventBegin != v.events.size())
        ok = false;
    return v;
}
template<> Update Reader::read<Update>() {
    Update v;
    v.context = read<RequestContext>();
    v.accepted = boolean();
    v.error = enumeration(SessionError::None, SessionError::StationActionRejected);
    v.message = text();
    v.snapshot = read<GameSnapshot>();
    return v;
}
template<> LanSeatState Reader::read<LanSeatState>() {
    LanSeatState v;
    v.seatId = integer<ActorId>();
    v.occupied = boolean();
    v.connected = boolean();
    v.playerName = text();
    if (boolean()) v.character = enumeration(game::CharacterId::BigFatFish, game::CharacterId::SmallFatFish);
    v.ready = boolean();
    v.returnConfirmed = boolean();
    return v;
}
template<> LanRoomCommand Reader::read<LanRoomCommand>() {
    LanRoomCommand v;
    v.kind = enumeration(LanRoomCommandKind::SelectCharacter, LanRoomCommandKind::LeaveRoom);
    if (boolean()) v.character = enumeration(game::CharacterId::BigFatFish, game::CharacterId::SmallFatFish);
    v.ready = boolean();
    return v;
}
template<> LanRoomState Reader::read<LanRoomState>() {
    LanRoomState v;
    v.roomRevision = integer<std::uint64_t>();
    v.matchNumber = integer<std::uint64_t>();
    v.phase = enumeration(LanRoomPhase::Idle, LanRoomPhase::Result);
    v.assignedSeatId = integer<ActorId>();
    v.activeBattleId = text();
    v.activeSeed = integer<std::uint64_t>();
    v.seats[0] = read<LanSeatState>();
    v.seats[1] = read<LanSeatState>();
    v.statusNotice = text();
    return v;
}
template<> LanRoomError Reader::read<LanRoomError>() {
    LanRoomError v;
    v.code = enumeration(LanRoomErrorCode::None, LanRoomErrorCode::PeerLeft);
    v.expectedVersion = integer<std::uint32_t>();
    v.message = text();
    return v;
}

Request readRequest(Reader& r) {
    switch (r.enumeration(RequestTag::StartAdventure, RequestTag::LeaveStation)) {
    case RequestTag::StartAdventure: {
        session::StartAdventure v;
        v.character = r.enumeration(game::CharacterId::BigFatFish, game::CharacterId::SmallFatFish);
        v.seed = r.integer<std::uint64_t>();
        v.customDeck = r.optional<std::vector<std::string>>();
        v.merchantPreset = r.enumeration(game::MerchantPreset::DefaultDoubaoCenter, game::MerchantPreset::LegacyV7RandomCenter);
        return v;
    }
    case RequestTag::StartBattle: return session::StartBattle{r.read<PlayerSetupView>(), r.integer<std::uint64_t>()};
    case RequestTag::StartCoopBattle:
        return session::StartCoopBattle{{r.read<PlayerSetupView>(), r.read<PlayerSetupView>()}, r.integer<std::uint64_t>()};
    case RequestTag::PlayCard: return session::PlayCard{r.integer<CardInstanceId>(), r.optional<ActorId>()};
    case RequestTag::EndTurn: return session::EndTurn{};
    case RequestTag::SelectCard: return session::SelectCard{r.integer<CardInstanceId>()};
    case RequestTag::EnterNode: return session::EnterNode{r.integer<int>()};
    case RequestTag::ContinueAfterBattle: return session::ContinueAfterBattle{};
    case RequestTag::SelectReward: return session::SelectReward{r.sizeValue()};
    case RequestTag::SkipReward: return session::SkipReward{};
    case RequestTag::RestartAdventure: return session::RestartAdventure{r.integer<std::uint64_t>()};
    case RequestTag::ClaimFreeRelic: return session::ClaimFreeRelic{r.text()};
    case RequestTag::BuyOffer: {
        session::BuyOffer v;
        v.offerId = r.text();
        if (r.boolean()) v.deckIndex = r.sizeValue();
        return v;
    }
    case RequestTag::RestAtCampfire: return session::RestAtCampfire{};
    case RequestTag::LeaveStation: return session::LeaveStation{};
    }
    r.ok = false;
    return {};
}

// The redundant context and presence flags exist only in the v4 byte layout.
struct MessageWriter {
    Writer& w;

    void header(MessageKind kind, std::uint64_t id = 0, std::uint64_t sequence = 0,
                const RequestContext& context = {}, std::string_view name = {}) const {
        w.integer(protocolVersion);
        w.enumeration(kind);
        w.integer(id);
        w.integer(sequence);
        w.text(name);
        w.write(context);
    }

    void operator()(const Hello& hello) const {
        header(MessageKind::Hello, 0, 0, {}, hello.playerName);
        w.boolean(false);
        w.boolean(false);
    }
    void operator()(const RequestMessage& m) const {
        header(MessageKind::Request, m.context.id, m.context.sequence, m.context);
        w.boolean(true);
        std::visit(RequestWriter{w}, m.request);
        w.boolean(false);
    }
    void operator()(const UpdateMessage& m) const {
        header(MessageKind::Update, m.update.context.id, m.sequence, m.update.context);
        w.boolean(false);
        w.boolean(true);
        w.write(m.update);
    }
    void operator()(const LanRoomCommand& cmd) const {
        header(MessageKind::RoomCommand);
        w.boolean(true);
        w.write(cmd);
    }
    void operator()(const LanRoomState& room) const {
        header(MessageKind::RoomState, 0, room.roomRevision);
        w.boolean(true);
        w.write(room);
    }
    void operator()(const LanRoomError& error) const {
        header(MessageKind::RoomError);
        w.boolean(true);
        w.write(error);
    }
    void operator()(Ping ping) const { header(MessageKind::Ping, ping.requestId, ping.sequence); }
    void operator()(Pong pong) const { header(MessageKind::Pong, pong.requestId, pong.sequence); }
};

std::optional<WireMessage> readMessage(Reader& r) {
    const auto kind = r.enumeration(MessageKind::Request, MessageKind::Pong);
    const auto id = r.integer<std::uint64_t>();
    const auto sequence = r.integer<std::uint64_t>();
    auto name = r.text();
    auto context = r.read<RequestContext>();
    if (!r.ok || (kind != MessageKind::Hello && !name.empty())) return std::nullopt;

    switch (kind) {
    case MessageKind::Hello:
        if (r.boolean() || r.boolean()) return std::nullopt;
        return Hello{std::move(name)};
    case MessageKind::Request: {
        if (id != context.id || sequence != context.sequence || !r.boolean()) return std::nullopt;
        auto request = readRequest(r);
        if (r.boolean()) return std::nullopt;
        return RequestMessage{std::move(context), std::move(request)};
    }
    case MessageKind::Update: {
        if (r.boolean() || !r.boolean()) return std::nullopt;
        auto update = r.read<Update>();
        if (id != update.context.id || context != update.context) return std::nullopt;
        return UpdateMessage{sequence, std::move(update)};
    }
    case MessageKind::RoomCommand:
        if (!r.boolean()) return std::nullopt;
        return r.read<LanRoomCommand>();
    case MessageKind::RoomState:
        if (!r.boolean()) return std::nullopt;
        return r.read<LanRoomState>();
    case MessageKind::RoomError:
        if (!r.boolean()) return std::nullopt;
        return r.read<LanRoomError>();
    case MessageKind::Ping: return Ping{id, sequence};
    case MessageKind::Pong: return Pong{id, sequence};
    }
    return std::nullopt;
}

} // namespace

std::vector<std::uint8_t> MessageCodec::encode(const WireMessage& message) {
    Writer w;
    std::visit(MessageWriter{w}, message);
    return std::move(w.data);
}

std::vector<std::uint8_t> MessageCodec::encodeFrame(const WireMessage& message) {
    Writer w;
    w.data.resize(4);
    std::visit(MessageWriter{w}, message);
    const auto length = static_cast<std::uint32_t>(w.data.size() - 4);
    for (unsigned i = 0; i < 4; ++i) w.data[i] = static_cast<std::uint8_t>(length >> (i * 8));
    return std::move(w.data);
}

std::optional<std::uint32_t> MessageCodec::peekVersion(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < 4) return std::nullopt;
    Reader r{bytes.first(4)};
    return r.integer<std::uint32_t>();
}

std::optional<WireMessage> MessageCodec::decode(std::span<const std::uint8_t> bytes) {
    if (bytes.size() > maxMessageBytes) return std::nullopt;
    Reader r{bytes};
    if (r.integer<std::uint32_t>() != protocolVersion) return std::nullopt;
    auto message = readMessage(r);
    if (!r.ok || r.pos != bytes.size()) return std::nullopt;
    return message;
}

void FrameBuffer::append(std::span<const std::uint8_t> bytes) {
    if (!failed_) data_.insert(data_.end(), bytes.begin(), bytes.end());
}
std::optional<std::vector<std::uint8_t>> FrameBuffer::next() {
    if (failed_ || data_.size() < 4) return std::nullopt;
    Reader header{std::span<const std::uint8_t>(data_).first(4)};
    const auto n = header.integer<std::uint32_t>();
    if (!n || n > maxMessageBytes) {
        failed_ = true;
        data_.clear();
        return std::nullopt;
    }
    if (data_.size() - 4 < n) return std::nullopt;
    const auto end = data_.begin() + 4 + static_cast<std::ptrdiff_t>(n);
    std::vector<std::uint8_t> result(data_.begin() + 4, end);
    data_.erase(data_.begin(), end);
    return result;
}
} // namespace spire::net
