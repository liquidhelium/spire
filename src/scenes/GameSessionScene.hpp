#pragma once

#include "spire/net/LanRoomController.hpp"
#include "spire/session/GameSession.hpp"
#include "spire/session/SessionFactory.hpp"
#include "2d/CCScene.h"
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace cocos2d {
class LayerColor;
class LayerGradient;
class Node;
}
namespace spire {
class Act1MapView;
class CombatHud;
class HandView;

class GameSessionScene final : public cocos2d::Scene {
public:
    static GameSessionScene* create(std::shared_ptr<session::IGameSession>, session::SessionFactory);
    static GameSessionScene* createForLan(std::shared_ptr<net::LanRoomController>, session::SessionFactory);

private:
    enum class ModalKind { None, Log, Deck, Relics, Audio, DrawPile };
    struct PendingRequest {
        game::ActorId playerId = game::kInvalidActorId;
        std::uint64_t requestId = 0;
        std::optional<session::CardView> card;
        std::unordered_map<game::ActorId, int> previousHp;
        float elapsed = 0.0f;
    };

    bool initWithSession(std::shared_ptr<session::IGameSession>, std::shared_ptr<net::LanRoomController> = nullptr);
    void onEnter() override;
    void onExit() override;
    void update(float) override;
    void layout();
    void refresh();
    void syncBgm();
    void renderMap();
    void renderStation();
    void renderBattle();
    void renderModal();
    void mergeLog(const session::GameSnapshot&);
    void showError(session::SessionError, const std::string& customMessage = {});
    [[nodiscard]] bool canAct() const;
    [[nodiscard]] bool isLanDisconnected() const { return lan_ && lan_->view().disconnected; }
    [[nodiscard]] bool anyModalOpen() const { return modal_ != ModalKind::None || snapshot_.selection.has_value() || isLanDisconnected(); }
    void renderReward();
    void renderResult();
    void submit(session::Request, std::optional<session::CardView> playedCard = std::nullopt,
                std::unordered_map<game::ActorId, int> previousHp = {});
    void selectPlayer(game::ActorId);
    void completeCardPlay(const session::CardView&, std::optional<game::ActorId>);
    [[nodiscard]] std::optional<game::ActorId> resolveDropTarget(cocos2d::Vec2, game::TargetType) const;
    [[nodiscard]] cocos2d::Vec2 targetPosition(std::optional<game::ActorId>) const;

    std::shared_ptr<session::IGameSession> session_;
    std::shared_ptr<net::LanRoomController> lan_;
    session::SessionFactory sessions_;
    session::GameSnapshot snapshot_;
    game::ActorId activePlayerId_ = game::kInvalidActorId;
    std::string logBattleId_;
    std::vector<std::string> logLines_;
    std::uint64_t nextEventIndex_ = 0;
    std::string lastMotionBattleId_;
    std::uint64_t lastMotionEventEnd_ = 0;
    bool darioPhase2MusicTriggered_ = false;
    int lastStationNodeId_ = -1;
    float mapScrollY_ = -1.0f;
    std::optional<int> mapSelectedNodeId_;
    std::size_t logPage_ = 0;
    std::size_t selectionPage_ = 0;
    std::size_t deckPage_ = 0;
    std::size_t drawPilePage_ = 0;
    ModalKind modal_ = ModalKind::None;
    float motionRemaining_ = 0.0f;
    bool submitting_ = false;
    std::optional<PendingRequest> pendingRequest_;
    std::uint64_t lastLanRoomRevision_ = 0;
    bool lanDisconnectShown_ = false;
    bool lanTimeoutWarned_ = false;
    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::LayerGradient* gradient_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* content_ = nullptr;
    Act1MapView* mapView_ = nullptr;
    HandView* hand_ = nullptr;
    CombatHud* hud_ = nullptr;
};
} // namespace spire
