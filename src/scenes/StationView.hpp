#pragma once

#include "spire/session/GameSession.hpp"
#include "2d/CCNode.h"

#include <functional>
#include <optional>
#include <string>

namespace spire::battleui {
class TimelineSprite;
}

namespace spire {

class StationView final : public cocos2d::Node {
public:
    using ClaimRelicCallback = std::function<void(const std::string& relicId)>;
    using BuyOfferCallback = std::function<void(const std::string& offerId, std::optional<std::size_t> deckIndex)>;
    using SimpleCallback = std::function<void()>;

    static StationView* create(const session::GameSnapshot& snapshot,
                               ClaimRelicCallback onClaimRelic,
                               BuyOfferCallback onBuyOffer,
                               SimpleCallback onRest,
                               SimpleCallback onLeave,
                               SimpleCallback onOpenDeck,
                               bool playEntranceClip);

private:
    bool initWithSnapshot(const session::GameSnapshot& snapshot,
                          ClaimRelicCallback onClaimRelic,
                          BuyOfferCallback onBuyOffer,
                          SimpleCallback onRest,
                          SimpleCallback onLeave,
                          SimpleCallback onOpenDeck,
                          bool playEntranceClip);
    void rebuildShelf();
    void playMerchantReaction(game::MerchantId speaker, const std::string& clip, bool withCollect = false);

    session::GameSnapshot snapshot_;
    ClaimRelicCallback onClaimRelic_;
    BuyOfferCallback onBuyOffer_;
    SimpleCallback onRest_;
    SimpleCallback onLeave_;
    SimpleCallback onOpenDeck_;

    std::optional<std::string> selectedOfferId_;
    std::optional<std::size_t> selectedDeckIndex_;
    bool confirmRestOpen_ = false;
    bool leaving_ = false;

    battleui::TimelineSprite* primarySprite_ = nullptr;
    battleui::TimelineSprite* secondarySprite_ = nullptr;
    cocos2d::Node* shelfRoot_ = nullptr;
};

} // namespace spire
