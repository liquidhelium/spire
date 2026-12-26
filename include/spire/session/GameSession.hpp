#pragma once

#include "spire/game/battle/BattleEvent.hpp"
#include "spire/game/battle/Types.hpp"
#include "spire/game/run/Types.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace spire::session {

using game::ActorId;
using game::CardInstanceId;

enum class GameMode { SoloAdventure, StandaloneBattle };
enum class ConnectionState { Disconnected, Connecting, Connected, Reconnecting };
enum class SessionError {
    None,
    WrongPhase,
    PlayerNotReady,
    PlayerBusy,
    InvalidRequest,
    UnknownEncounter,
    ReentrancyNotAllowed,
    InvalidPlayer,
    PlayerDead,
    PlayerAlreadyEndedTurn,
    CardNotInHand,
    CardNotOwnedByPlayer,
    NotEnoughEnergy,
    MissingTarget,
    UnexpectedTarget,
    InvalidTarget,
    TargetDead,
    TargetWrongTeam,
    PendingSelectionRequired,
    NoPendingSelection,
    InvalidSelection,
    NotPlayerTurn,
    BattleNotActive,
    StationActionRejected,
};

struct RequestContext {
    std::uint64_t id = 0;
    std::uint64_t sequence = 0;
    std::string scopeId;
    ActorId playerId = 0;
    std::string battleId;

    bool operator==(const RequestContext&) const = default;
};
struct PlayerSetupView {
    ActorId id = 0;
    std::string name;
    game::CharacterId character = game::CharacterId::BigFatFish;
    int maxHp = game::characterProfile(character).maxHp;
    int maxEnergy = game::characterProfile(character).maxEnergy;
    int drawPerTurn = game::characterProfile(character).drawPerTurn;
    std::vector<std::string> deckIds;

    [[nodiscard]] static PlayerSetupView forSeat(ActorId seat, game::CharacterId character,
                                                std::vector<std::string> deck = {});
};
struct StartAdventure {
    game::CharacterId character = game::CharacterId::BigFatFish;
    std::uint64_t seed = 2026;
    std::optional<std::vector<std::string>> customDeck;
    game::MerchantPreset merchantPreset = game::MerchantPreset::DefaultDoubaoCenter;
};
struct StartBattle { PlayerSetupView player; std::uint64_t seed = 2026; };
struct StartCoopBattle { std::array<PlayerSetupView, 2> players; std::uint64_t seed = 2026; };
struct PlayCard { CardInstanceId cardUid = 0; std::optional<ActorId> targetId; };
struct EndTurn {};
struct SelectCard { CardInstanceId cardUid = 0; };
struct EnterNode { int nodeId = 0; };
struct ContinueAfterBattle {};
struct SelectReward { std::size_t choice = 0; };
struct SkipReward {};
struct RestartAdventure { std::uint64_t seed = 2026; };
struct ClaimFreeRelic { std::string relicId; };
struct BuyOffer { std::string offerId; std::optional<std::size_t> deckIndex; };
struct RestAtCampfire {};
struct LeaveStation {};

using Request = std::variant<
    StartAdventure,
    StartBattle,
    StartCoopBattle,
    PlayCard,
    EndTurn,
    SelectCard,
    EnterNode,
    ContinueAfterBattle,
    SelectReward,
    SkipReward,
    RestartAdventure,
    ClaimFreeRelic,
    BuyOffer,
    RestAtCampfire,
    LeaveStation>;

struct CardTargetPreviewView { ActorId targetId = 0; std::string description; };
struct CardView {
    CardInstanceId uid = 0;
    ActorId ownerId = 0;
    std::string definitionId, name, description;
    game::CardType type = game::CardType::Attack;
    game::CardDisposition disposition = game::CardDisposition::Discard;
    game::TargetType target = game::TargetType::None;
    int cost = 0;
    bool isXCost = false;
    bool affordable = false;
    game::CardRarity rarity = game::CardRarity::Starter;
    game::CardPool pool = game::CardPool::Shared;
    std::string artPath;
    std::vector<CardTargetPreviewView> targetPreviews;
};
struct RelicView {
    std::string id;
    std::string name;
    std::string description;
    std::string iconPath;
};
struct EnemyIntentView {
    std::string label;
    int damage = 0;
    int block = 0;
    ActorId targetId = 0;
    game::EnemyIntentKind kind = game::EnemyIntentKind::Attack;
};
struct EnemyView {
    ActorId id = 0;
    std::string name;
    int hp = 0, maxHp = 0, block = 0;
    std::vector<game::StatusEntry> statuses;
    EnemyIntentView intent;
    std::string archetypeId;
    int phase = 1;
    [[nodiscard]] bool alive() const { return hp > 0; }
};
struct SelectionView {
    ActorId playerId = 0;
    game::SelectionKind kind = game::SelectionKind::ExhaustHand;
    std::vector<CardView> candidates;
};
struct MapNodeView {
    int id = 0, row = 0, col = 0;
    std::string title, subtitle;
    game::MapNodeKind kind = game::MapNodeKind::Combat;
    std::vector<int> nextNodes;
    bool available = false, completed = false, inProgress = false;
    int layer = 1;
    game::MerchantId merchant = game::MerchantId::None;
    std::string enemiesSummary;
    std::string rewardSummary;
    bool missed = false;
};
struct StationOfferView {
    std::string offerId;
    game::OfferKind kind = game::OfferKind::Card;
    game::MerchantId merchant = game::MerchantId::None;
    std::string targetId;
    std::string title;
    std::string description;
    std::string artPath;
    int price = 0;
    int remainingStock = 1;
    bool canBuy = false;
    std::string unavailableReason;
    std::vector<std::size_t> eligibleDeckIndices;
};
struct StationView {
    int nodeId = -1;
    std::string title;
    bool isVault = false;
    game::MerchantId primaryMerchant = game::MerchantId::None;
    game::CampfireState campfireState = game::CampfireState::Undecided;
    int healAmount = 0;
    bool canRest = false;
    std::string restUnavailableReason;
    std::vector<RelicView> freeRelicChoices;
    std::vector<StationOfferView> offers;
    std::string lastFeedback;
    std::string lastMerchantClip;
    game::MerchantId lastMerchantSpeaker = game::MerchantId::None;
};
struct GameSnapshot {
    std::uint64_t revision = 0;
    GameMode mode = GameMode::SoloAdventure;
    ConnectionState connection = ConnectionState::Disconnected;
    game::RunPhase phase = game::RunPhase::ChoosingNode;
    std::vector<ActorId> controlledPlayers;
    std::vector<PlayerSetupView> players;
    std::vector<PlayerSetupView> battlePlayers;
    std::vector<EnemyView> enemies;
    std::vector<CardView> hand, discard, drawPile;
    std::vector<std::size_t> drawCounts, exhaustCounts;
    std::vector<int> hp, maxHp, energy, maxEnergy, playerBlocks;
    std::vector<std::vector<game::StatusEntry>> playerStatuses;
    std::vector<bool> endedTurn;
    int round = 0;
    game::BattlePhase battlePhase = game::BattlePhase::NotStarted;
    std::optional<SelectionView> selection;
    std::vector<MapNodeView> mapNodes;
    std::vector<CardView> rewards;
    // Half-open range within this battle. Full snapshots always begin at zero.
    std::string battleId;
    std::uint64_t eventBegin = 0;
    std::uint64_t eventEnd = 0;
    std::vector<game::BattleEvent> events;
    int heroHp = 0, heroMaxHp = 0, completedNodes = 0;
    std::uint64_t seed = 0;
    std::string scopeId, heroName;

    // Act 1 run progression, economy, relics & stations
    int gold = 0;
    int paidRelicsPurchased = 0;
    int newRelicsAcquired = 0;
    int lastRewardGold = 0;
    std::optional<RelicView> lastRewardRelic;
    std::vector<RelicView> relics;
    std::optional<StationView> station;
    std::vector<int> visitedPath;
    int battlesWon = 0;
    int elitesWon = 0;
    int goldEarnedTotal = 0;
    int goldSpentTotal = 0;
    game::MerchantPreset merchantPreset = game::MerchantPreset::DefaultDoubaoCenter;
};
struct Update { RequestContext context; bool accepted = false; SessionError error = SessionError::None; std::string message; GameSnapshot snapshot; };

class IGameSession {
public:
    virtual ~IGameSession() = default;
    [[nodiscard]] virtual GameSnapshot snapshot() const = 0;
    virtual RequestContext nextContext(ActorId playerId) = 0;
    virtual void submit(RequestContext, Request) = 0;
    [[nodiscard]] virtual std::vector<Update> drainUpdates() = 0;
    virtual void disconnect() = 0;
};
[[nodiscard]] std::string_view toString(SessionError);
[[nodiscard]] SessionError sessionError(game::CommandError);
struct PageRange { std::size_t pages, start, shown; };
[[nodiscard]] PageRange pageRange(std::size_t count, std::size_t pageSize, std::size_t page);
[[nodiscard]] std::string_view selectionTitle(game::SelectionKind);
[[nodiscard]] std::string formatBattleEvent(const game::BattleEvent&, const GameSnapshot&);
[[nodiscard]] std::string formatDeck(const GameSnapshot&);
[[nodiscard]] std::vector<CardView> deckCards(const GameSnapshot&);
[[nodiscard]] const EnemyView* findEnemy(const GameSnapshot&, ActorId);
} // namespace spire::session
