#pragma once

#include "spire/session/GameSession.hpp"
#include "2d/CCNode.h"

#include <functional>
#include <optional>
#include <string>

namespace cocos2d {
class Menu;
}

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
    void showGifts(cocos2d::Menu& menu);
    void showRest(cocos2d::Menu& menu);
    void showOffer(cocos2d::Menu& menu, const session::StationOfferView& offer);
    void showStock(cocos2d::Menu& menu);
    void playMerchantReaction(game::MerchantId speaker, const std::string& clip, bool withCollect = false);

    session::StationView station_;
    int gold_ = 0, hp_ = 0, maxHp_ = 0;
    std::string heroName_;
    ClaimRelicCallback onClaimRelic_;
    BuyOfferCallback onBuyOffer_;
    SimpleCallback onRest_;
    SimpleCallback onLeave_;
    SimpleCallback onOpenDeck_;

    const session::StationOfferView* selectedOffer_ = nullptr;
    std::size_t deckPick_ = 0; // Slot in the selected offer's eligibleDeckIndices.
    bool confirmRestOpen_ = false;
    cocos2d::Menu* shelfMenu_ = nullptr;

    battleui::TimelineSprite* primarySprite_ = nullptr;
    battleui::TimelineSprite* secondarySprite_ = nullptr;
    cocos2d::Node* shelfRoot_ = nullptr;
};

} // namespace spire
