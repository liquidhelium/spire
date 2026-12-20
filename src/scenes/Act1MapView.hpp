#pragma once

#include "spire/session/GameSession.hpp"
#include "2d/CCClippingRectangleNode.h"
#include "2d/CCNode.h"

#include <functional>
#include <optional>
#include <string>

namespace spire {

class Act1MapView final : public cocos2d::Node {
public:
    using EnterCallback = std::function<void(int nodeId)>;
    using ModalBlockCheck = std::function<bool()>;
    using SimpleCallback = std::function<void()>;

    static Act1MapView* create(const session::GameSnapshot& snapshot,
                               EnterCallback onEnterNode,
                               SimpleCallback onOpenDeck,
                               SimpleCallback onOpenRelics,
                               ModalBlockCheck isBlocked,
                               float savedScrollY = -1.0f,
                               std::optional<int> savedSelectedId = std::nullopt);

    [[nodiscard]] float scrollY() const { return scrollY_; }
    [[nodiscard]] std::optional<int> selectedNodeId() const { return selectedNodeId_; }

private:
    bool initWithSnapshot(const session::GameSnapshot& snapshot,
                          EnterCallback onEnterNode,
                          SimpleCallback onOpenDeck,
                          SimpleCallback onOpenRelics,
                          ModalBlockCheck isBlocked,
                          float savedScrollY,
                          std::optional<int> savedSelectedId);
    void buildMapCanvas();
    void rebuildInspector();
    void applyScroll(float newScrollY);
    [[nodiscard]] cocos2d::Vec2 nodeCanvasPos(const session::MapNodeView& node) const;
    [[nodiscard]] const session::MapNodeView* findNode(int id) const;

    session::GameSnapshot snapshot_;
    EnterCallback onEnterNode_;
    SimpleCallback onOpenDeck_;
    SimpleCallback onOpenRelics_;
    ModalBlockCheck isBlocked_;
    std::optional<int> selectedNodeId_;

    cocos2d::ClippingRectangleNode* clip_ = nullptr;
    cocos2d::Node* canvas_ = nullptr;
    cocos2d::Node* inspectorRoot_ = nullptr;

    float scrollY_ = 0.0f;
    float maxScrollY_ = 0.0f;
    bool dragging_ = false;
    bool movedDuringDrag_ = false;
    cocos2d::Vec2 dragStartLocal_;
    float dragStartScrollY_ = 0.0f;
};

} // namespace spire
