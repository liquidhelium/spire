#pragma once

#include "spire/net/LanRoomController.hpp"
#include "spire/session/SessionFactory.hpp"
#include "2d/CCScene.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace cocos2d {
class DrawNode;
class Label;
class LayerGradient;
class Node;
} // namespace cocos2d

namespace spire {

class LanLobbyScene final : public cocos2d::Scene {
public:
    static LanLobbyScene* create(session::SessionFactory sessions,
                                 std::shared_ptr<net::LanRoomController> controller = nullptr);

private:
    enum class InputField {
        None,
        HostPort,
        JoinIp,
        JoinPort,
    };

    struct SeatSignature {
        bool occupied = false;
        bool connected = false;
        std::string playerName;
        std::optional<game::CharacterId> character;
        bool ready = false;

        bool operator==(const SeatSignature&) const = default;
    };

    struct ViewSignature {
        net::LanRole role = net::LanRole::None;
        net::LanRoomPhase phase = net::LanRoomPhase::Idle;
        session::ActorId localSeatId = 0;
        std::uint16_t port = 0;
        std::vector<net::LocalNetworkInterface> hostInterfaces;
        std::size_t selectedHostAddressIndex = 0;
        std::string primaryHostAddress;
        std::string connectedHostIp;
        std::uint64_t roomRevision = 0;
        std::string statusText;
        std::string lastError;
        bool disconnected = false;
        std::string disconnectReason;
        bool canSelectCharacter = false;
        bool canToggleReady = false;
        bool canStartBattle = false;
        std::array<SeatSignature, 2> seats;

        bool operator==(const ViewSignature&) const = default;
    };

    bool initWithController(session::SessionFactory sessions,
                            std::shared_ptr<net::LanRoomController> controller);
    void onEnter() override;
    void onExit() override;
    void update(float dt) override;
    void layout();
    void refresh();
    void updateInputVisuals();
    std::string& focusedValue();
    void editField(char key);
    void finishEditing();

    void tryHostRoom();
    void tryJoinRoom();
    void handlePasteShortcut();
    [[nodiscard]] static ViewSignature makeSignature(const net::LanLobbyView& view);

    session::SessionFactory sessions_;
    std::shared_ptr<net::LanRoomController> controller_;

    cocos2d::LayerGradient* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* content_ = nullptr;

    // Input state preserved across refresh() calls.
    std::string hostPortInput_ = "24680";
    std::string joinIpInput_;
    std::string joinPortInput_ = "24680";
    InputField focusedField_ = InputField::None;
    bool ctrlDown_ = false;

    // Transient UI-only feedback (validation error & clipboard toast).
    std::string localValidationError_;
    std::string toastText_;
    float toastRemaining_ = 0.0f;
    cocos2d::Label* toastLabel_ = nullptr;

    // Idle-phase input box nodes (rebound on each refresh()).
    cocos2d::Rect hostPortRect_{};
    cocos2d::Rect joinIpRect_{};
    cocos2d::Rect joinPortRect_{};
    cocos2d::DrawNode* hostPortBox_ = nullptr;
    cocos2d::DrawNode* joinIpBox_ = nullptr;
    cocos2d::DrawNode* joinPortBox_ = nullptr;
    cocos2d::Label* hostPortLabel_ = nullptr;
    cocos2d::Label* joinIpLabel_ = nullptr;
    cocos2d::Label* joinPortLabel_ = nullptr;
    cocos2d::Label* keypadLabel_ = nullptr;

    std::optional<ViewSignature> lastViewSig_;
    bool transitioningToBattle_ = false;
};

} // namespace spire
