#include "scenes/StationView.hpp"
#include "spire/game/battle/Card.hpp"

#include "scenes/Act1AssetCatalog.hpp"
#include "scenes/AudioManager.hpp"
#include "scenes/PointerInput.hpp"
#include "scenes/ScreenSkin.hpp"
#include "scenes/TimelineSprite.hpp"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCSprite.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace spire {
namespace {
using namespace cocos2d;

constexpr float shelfLeft = 468, shelfWidth = 632;

// 货架重绘时保留快照中的牌组顺序，重复卡牌也能按原索引选择。
class StationShelf final : public Node {
public:
    CREATE_FUNC(StationShelf);
    std::vector<std::string> cardNames;
};

void key(Menu& menu, Vec2 at, Size size, const std::string& label, const ccMenuCallback& callback,
         bool primary = false, bool enabled = true) {
    auto* item = skin::key(label, size, callback, primary, enabled);
    item->setPosition(at);
    menu.addChild(item);
}

void shelfHeading(Node& root, const std::string& title, const std::string& hint) {
    skin::caption(root, title, {shelfLeft, 645}, 24, 200)->setAnchorPoint({0, .5f});
    skin::caption(root, hint, {1100, 645}, 15, 430, skin::muted)->setAnchorPoint({1, .5f});
}

void drawStage(Node& root) {
    auto* d = skin::layer(root);
    const Color4F blue{.1f, .12f, 1, .95f};
    d->drawSolidCircle({236, 435}, 153, 0, 76, {.12f, .06f, .86f, .72f});
    const Vec2 slash[]{{31, 307}, {120, 307}, {426, 587}, {337, 587}};
    d->drawSolidPoly(slash, 4, blue);
    d->drawSegment({45, 345}, {313, 593}, 2, blue);
    d->drawSegment({222, 296}, {428, 487}, 1, blue);
    d->drawSolidRect({297, 554}, {440, 561}, Color4F(skin::ink));
    d->drawSolidRect({341, 557}, {427, 560}, blue);
    d->drawSolidRect({57, 328}, {104, 332}, Color4F(skin::cyan));
    d->drawSegment({72, 525}, {94, 547}, 4, Color4F(skin::lime));
    d->drawSegment({72, 547}, {94, 525}, 4, Color4F(skin::lime));
    d->drawSolidCircle({239, 274}, 180, 0, 64, 1, .09f, {.01f, .01f, .16f, .64f});
}

void artwork(Node& root, const std::string& path, Vec2 center, Size bounds, bool cropCard = false) {
    auto* image = Sprite::create(path);
    if (!image) return;
    if (cropCard) {
        // Use the illustration window for thumbnails; keep cost and rarity in the full preview.
        const auto sheet = image->getContentSize();
        image->setTextureRect({sheet.width*.048f, sheet.height*.137f, sheet.width*.904f, sheet.height*.534f});
    }
    const auto size = image->getContentSize();
    image->setScale(std::min(bounds.width / size.width, bounds.height / size.height));
    image->setPosition(center);
    root.addChild(image);
}

void offerArt(Node& root, const session::StationOfferView& offer, Vec2 center, Size bounds, bool thumbnail) {
    if (!offer.artPath.empty()) {
        artwork(root, offer.artPath, center, bounds, thumbnail && offer.kind == game::OfferKind::Card);
        return;
    }
    // Services have no card or relic art. Mark them as a stack of operation cards.
    const float side = std::min(bounds.width, bounds.height);
    auto* d = skin::layer(root);
    const Size card{side * .63f, side * .82f};
    skin::plate(*d, center - Vec2{side * .1f, -side * .07f}, card, side * .07f, {.14f, .18f, 1, 1});
    const auto front = center + Vec2{side * .06f, -side * .05f};
    skin::plate(*d, front, card, side * .07f, Color4F(skin::cyan));
    const char* mark = offer.kind == game::OfferKind::RemoveCard ? "−"
                     : offer.kind == game::OfferKind::UpgradeCard ? "+" : "?";
    skin::caption(root, mark, front, side * .56f, card.width, skin::ink);
}

Node* tileFace(Size size, bool available, bool pressed) {
    auto* d = DrawNode::create();
    d->setContentSize(size);
    const auto fill = pressed ? Color4F{.06f, .25f, .62f, .96f}
                    : available ? Color4F{.065f, .08f, .39f, .88f} : skin::panel;
    skin::plate(*d, {size.width / 2, size.height / 2}, size, 6, fill);
    d->drawSolidRect({0, 9}, {3, size.height - 9}, available ? Color4F(skin::cyan) : skin::line);
    return d;
}

std::string merchantOpenClip(game::MerchantId m) {
    switch (m) {
    case game::MerchantId::WhiteDragon: return "ledger";
    case game::MerchantId::CatGirl: return "shuffle";
    case game::MerchantId::Doubao: return "scan";
    default: return "idle";
    }
}

std::string merchantRecommendClip(game::MerchantId m) {
    return m == game::MerchantId::WhiteDragon ? "appraise" : "recommend";
}

std::string soldOutClip(game::MerchantId merchant) {
    const char* clip = merchant == game::MerchantId::Doubao ? "empty"
        : merchant == game::MerchantId::WhiteDragon ? "hoard" : nullptr;
    if (!clip) return "refuse";
    const auto* timeline = assets::Act1AssetCatalog::instance().actorTimeline(
        assets::Act1AssetCatalog::merchantActorId(merchant));
    if (timeline) {
        const auto it = timeline->clips.find(clip);
        if (it != timeline->clips.end() && !it->second.frames.empty()) return clip;
    }
    return "refuse";
}

const char* stationStatus(const session::StationView& st) {
    if (st.isVault) return st.freeRelicChoices.empty() ? "联合商店已开放" : "领取赠礼后开放交易";
    switch (st.campfireState) {
    case game::CampfireState::Undecided: return "休整与免费升级二选一（商店独立交易）";
    case game::CampfireState::Traded: return "已完成免费升级，可继续交易";
    case game::CampfireState::Rested: return "休整完成，可继续交易";
    }
    return "";
}

} // namespace

StationView* StationView::create(const session::GameSnapshot& snapshot,
                                 ClaimRelicCallback onClaimRelic,
                                 BuyOfferCallback onBuyOffer,
                                 SimpleCallback onRest,
                                 SimpleCallback onLeave,
                                 SimpleCallback onOpenDeck,
                                 bool playEntranceClip) {
    auto* view = new (std::nothrow) StationView();
    if (view && view->initWithSnapshot(snapshot, std::move(onClaimRelic), std::move(onBuyOffer),
                                       std::move(onRest), std::move(onLeave), std::move(onOpenDeck),
                                       playEntranceClip)) {
        view->autorelease();
        return view;
    }
    delete view;
    return nullptr;
}

bool StationView::initWithSnapshot(const session::GameSnapshot& snapshot,
                                   ClaimRelicCallback onClaimRelic,
                                   BuyOfferCallback onBuyOffer,
                                   SimpleCallback onRest,
                                   SimpleCallback onLeave,
                                   SimpleCallback onOpenDeck,
                                   bool playEntranceClip) {
    if (!Node::init() || !snapshot.station.has_value()) return false;
    station_ = *snapshot.station;
    gold_ = snapshot.gold;
    hp_ = snapshot.heroHp;
    maxHp_ = snapshot.heroMaxHp;
    heroName_ = snapshot.heroName;
    onClaimRelic_ = std::move(onClaimRelic);
    onBuyOffer_ = std::move(onBuyOffer);
    onRest_ = std::move(onRest);
    onLeave_ = std::move(onLeave);
    onOpenDeck_ = std::move(onOpenDeck);
    setContentSize({1152.0f, 819.0f});

    const auto& st = station_;
    skin::heading(*this, st.isVault ? "ST // RELIC VAULT" : "ST // CAMPFIRE", st.title);
    auto& catalog = assets::Act1AssetCatalog::instance();
    if (auto* hp = catalog.createIconSprite("03-resources/hp", 28)) {
        hp->setPosition({606, 727});
        addChild(hp);
    }
    skin::code(*this, std::to_string(hp_) + "/" + std::to_string(maxHp_), {630, 727}, 21, skin::white);
    if (auto* gold = catalog.createIconSprite("03-resources/gold", 28)) {
        gold->setPosition({741, 727});
        addChild(gold);
    }
    skin::caption(*this, std::to_string(gold_) + " 金", {763, 727}, 20, 85, skin::lime)->setAnchorPoint({0, .5f});
    skin::caption(*this, "付费遗物 " + std::to_string(snapshot.paidRelicsPurchased) + "/1    新增遗物 " +
                  std::to_string(snapshot.newRelicsAcquired) + "/3", {1100, 727}, 16, 243, skin::muted)
        ->setAnchorPoint({1, .5f});

    drawStage(*this);
    skin::caption(*this, st.isVault ? "GPT 白龙娘  ×  Gemini 猫娘" : game::toDisplayName(st.primaryMerchant),
                  {52, 645}, 24, 382)->setAnchorPoint({0, .5f});
    const auto merchant = [this](game::MerchantId id, Vec2 baseline, float height) {
        auto* sprite = battleui::TimelineSprite::createAnimated(assets::Act1AssetCatalog::merchantActorId(id), height);
        if (sprite) {
            sprite->setPosition(baseline);
            addChild(sprite, 2);
        }
        return sprite;
    };
    if (st.isVault) {
        primarySprite_ = merchant(game::MerchantId::WhiteDragon, {148, 335}, 284);
        secondarySprite_ = merchant(game::MerchantId::CatGirl, {331, 275}, 265);
    } else {
        primarySprite_ = merchant(st.primaryMerchant, {239, 269}, 377);
    }

    if (playEntranceClip) {
        if (st.isVault) {
            if (primarySprite_) primarySprite_->playSequence("welcome", "ledger");
            if (secondarySprite_) secondarySprite_->playSequence("welcome", "shuffle");
        } else if (primarySprite_) {
            primarySprite_->playSequence("welcome", merchantOpenClip(st.primaryMerchant));
        }
    } else if (!st.lastMerchantClip.empty() && st.lastMerchantClip != "welcome") {
        const bool isPaidPurchase = st.lastFeedback.find("免费") == std::string::npos &&
            (st.lastMerchantClip == "deal" || st.lastMerchantClip == "banana"
            || st.lastMerchantClip == "recycle" || st.lastMerchantClip == "refine"
            || st.lastMerchantClip == "relic");
        playMerchantReaction(st.lastMerchantSpeaker, st.lastMerchantClip, isPaidPurchase);
    }

    skin::caption(*this, stationStatus(st), {52, 227}, 20, 382, skin::lime)->setAnchorPoint({0, .5f});
    const char* welcome = st.isVault
        ? "联合商店提供遗物、卡牌和晶石精炼。花 75 金可升级 1 张牌，本站不可休整。"
        : "休整可回复生命，免费精炼可升级 1 张牌。两项只能选一项，购物不受影响。";
    skin::body(*this, st.lastFeedback.empty() ? welcome : st.lastFeedback, {52, 162}, 16, {382, 100}, skin::white);

    auto* actions = tapMenu();
    actions->setPosition(Vec2::ZERO);
    addChild(actions, 3);
    const auto deckCount = snapshot.players.empty() ? 0 : snapshot.players.front().deckIds.size();
    const float width = st.isVault ? 182.f : 114.f;
    key(*actions, {52 + width / 2, 68}, {width, 52}, "牌组 (" + std::to_string(deckCount) + ")", [this](Ref*) {
        audio::AudioManager::instance().playSfx("click");
        if (onOpenDeck_) onOpenDeck_();
    });
    const bool campfireUsed = st.campfireState != game::CampfireState::Undecided;
    if (!st.isVault) {
        key(*actions, {243, 68}, {134, 52}, "休整 +" + std::to_string(st.healAmount) + " HP", [this](Ref*) {
            audio::AudioManager::instance().playSfx("click");
            confirmRestOpen_ = true;
            selectedOffer_ = nullptr;
            rebuildShelf();
        }, false, !campfireUsed && st.canRest);
        if (!st.canRest && !st.restUnavailableReason.empty())
            skin::caption(*this, st.restUnavailableReason, {243, 22}, 14, 382, skin::muted);
    }
    key(*actions, {434 - width / 2, 68}, {width, 52}, "离开站点", [this, actions](Ref*) {
        actions->setEnabled(false);
        shelfMenu_->setEnabled(false);
        audio::AudioManager::instance().playSfx("step");
        if (primarySprite_) primarySprite_->playClip("farewell", false);
        if (secondarySprite_) secondarySprite_->playClip("farewell", false);
        runAction(Sequence::create(DelayTime::create(.24f),
            CallFunc::create([this] { if (onLeave_) onLeave_(); }), nullptr));
    }, campfireUsed, st.freeRelicChoices.empty());

    auto* shelf = StationShelf::create();
    if (!shelf) return false;
    if (deckCount > 0) {
        const auto registry = game::CardRegistry::createOfficialRegistry();
        shelf->cardNames.reserve(deckCount);
        for (const auto& id : snapshot.players.front().deckIds) {
            const auto* def = registry.find(id);
            shelf->cardNames.push_back(def ? def->name : id);
        }
    }
    shelfRoot_ = shelf;
    addChild(shelfRoot_, 4);
    rebuildShelf();

    return true;
}

void StationView::playMerchantReaction(game::MerchantId speaker, const std::string& clip, bool withCollect) {
    battleui::TimelineSprite* target = primarySprite_;
    if (station_.isVault && speaker == game::MerchantId::CatGirl && secondarySprite_) {
        target = secondarySprite_;
    }
    if (!target) return;
    if (withCollect) {
        target->playSequence("collect", clip);
    } else {
        target->playClip(clip, false);
    }
}

void StationView::rebuildShelf() {
    shelfRoot_->removeAllChildren();
    shelfMenu_ = tapMenu();
    shelfMenu_->setPosition(Vec2::ZERO);
    shelfRoot_->addChild(shelfMenu_, 1);
    if (!station_.freeRelicChoices.empty()) showGifts(*shelfMenu_);
    else if (confirmRestOpen_) showRest(*shelfMenu_);
    else if (selectedOffer_) showOffer(*shelfMenu_, *selectedOffer_);
    else showStock(*shelfMenu_);
}

void StationView::showGifts(Menu& menu) {
    auto& root = *shelfRoot_;
    shelfHeading(root, "免费遗物", "选取 1 件，不消耗金币或付费名额");
    auto* draw = skin::layer(root);
    const auto& choices = station_.freeRelicChoices;
    for (std::size_t i = 0; i < choices.size(); ++i) {
        const auto& relic = choices[i];
        const float x = choices.size() == 1 ? 784.f : 620.f + 328.f * static_cast<float>(i);
        skin::plate(*draw, {x, 361}, {304, 486}, 10, skin::panel);
        draw->drawSolidCircle({x, 457}, 101, 0, 64, {.1f, .12f, 1, .43f});
        draw->drawSegment({x - 101, 368}, {x + 102, 555}, 3, {.09f, .26f, 1, 1});
        skin::code(root, i == 0 ? "01" : "02", {x - 132, 576}, 17);
        artwork(root, relic.iconPath, {x, 457}, {184, 184});
        skin::caption(root, relic.name, {x, 310}, 25, 268);
        skin::body(root, relic.description, {x - 128, 214}, 17, {256, 126})->setHorizontalAlignment(TextHAlignment::CENTER);
        key(menu, {x, 68}, {304, 52}, "免费领取", [this, id = relic.id](Ref*) {
            audio::AudioManager::instance().playSfx("relic");
            if (onClaimRelic_) onClaimRelic_(id);
        }, true);
    }
}

void StationView::showRest(Menu& menu) {
    auto& root = *shelfRoot_;
    shelfHeading(root, "营火休整", heroName_);
    const int nextHp = std::min(maxHp_, hp_ + station_.healAmount);
    skin::code(root, "HP  /  RECOVERY", {shelfLeft, 532}, 18);
    skin::caption(root, std::to_string(hp_), {538, 434}, 66, 140);
    auto* d = skin::layer(root);
    d->drawSegment({633, 434}, {716, 434}, 3, Color4F(skin::cyan));
    d->drawSegment({696, 452}, {716, 434}, 3, Color4F(skin::cyan));
    d->drawSegment({696, 416}, {716, 434}, 3, Color4F(skin::cyan));
    skin::caption(root, std::to_string(nextHp), {814, 434}, 76, 150, skin::lime);
    skin::code(root, "/ " + std::to_string(maxHp_) + " HP", {916, 420}, 30, skin::muted);
    const float scale = shelfWidth / maxHp_;
    d->drawSolidRect({shelfLeft, 351}, {1100, 364}, skin::line);
    d->drawSolidRect({shelfLeft, 351}, {shelfLeft + scale * hp_, 364}, Color4F(skin::cyan));
    d->drawSolidRect({shelfLeft + scale * hp_, 351}, {shelfLeft + scale * nextHp, 364}, Color4F(skin::lime));
    skin::caption(root, "本次回复 " + std::to_string(nextHp - hp_) + " 点生命", {shelfLeft, 290}, 23, shelfWidth)
        ->setAnchorPoint({0, .5f});
    skin::body(root, "确认休整后将放弃本次免费升级，仍可继续交易。", {shelfLeft, 235}, 18, {shelfWidth, 44}, skin::alert);
    key(menu, {554, 68}, {172, 52}, "取消", [this](Ref*) {
        confirmRestOpen_ = false;
        audio::AudioManager::instance().playSfx("back");
        rebuildShelf();
    });
    key(menu, {968, 68}, {264, 52}, "确认休整", [this](Ref*) {
        confirmRestOpen_ = false;
        audio::AudioManager::instance().playSfx("rest");
        if (onRest_) onRest_();
    }, true, station_.canRest);
}

void StationView::showOffer(Menu& menu, const session::StationOfferView& offer) {
    auto& root = *shelfRoot_;
    shelfHeading(root, "商品详情", std::string(game::toDisplayName(offer.merchant)) +
                 "    /    库存 " + std::to_string(offer.remainingStock));
    const bool remove = offer.kind == game::OfferKind::RemoveCard;
    const bool pickCard = remove || offer.kind == game::OfferKind::UpgradeCard;
    const float y = pickCard ? 480.f : 410.f;
    offerArt(root, offer, {586, y}, pickCard ? Size{184, 206} : Size{236, 354}, false);
    skin::caption(root, offer.title, {740, y + 85}, 32, 360)->setAnchorPoint({0, .5f});
    skin::caption(root, std::to_string(offer.price) + " 金", {740, y + 23}, 26, 360, skin::lime)->setAnchorPoint({0, .5f});
    skin::body(root, offer.description, {740, y - 68}, 18, {360, 128}, skin::white);

    const float lineY = pickCard ? 341.f : 202.f;
    skin::layer(root)->drawSolidRect({shelfLeft, lineY}, {1100, lineY + 1}, skin::line);
    std::optional<std::size_t> target;
    if (pickCard) {
        const auto& eligible = offer.eligibleDeckIndices;
        if (eligible.empty()) {
            skin::body(root, remove ? "牌组中无可回收的卡牌" : "牌组中无可升级的卡牌", {shelfLeft, 256}, 18, {shelfWidth, 52});
        } else {
            const auto& names = static_cast<const StationShelf&>(root).cardNames;
            deckPick_ = std::min(deckPick_, eligible.size() - 1);
            target = eligible[deckPick_];
            skin::caption(root, remove ? "选择要回收的卡牌" : "选择要精炼的卡牌",
                          {shelfLeft, 309}, 18, 396)->setAnchorPoint({0, .5f});
            constexpr std::size_t pageSize = 8;
            const auto first = deckPick_ / pageSize * pageSize;
            if (eligible.size() > pageSize) {
                key(menu, {945, 309}, {94, 36}, "上一页", [this, first](Ref*) {
                    deckPick_ = first - pageSize;
                    rebuildShelf();
                }, false, first > 0);
                key(menu, {1053, 309}, {94, 36}, "下一页", [this, first](Ref*) {
                    deckPick_ = first + pageSize;
                    rebuildShelf();
                }, false, first + pageSize < eligible.size());
            }
            for (std::size_t i = first; i < std::min(first + pageSize, eligible.size()); ++i) {
                const float x = 543 + 160.5f * static_cast<float>((i - first) % 4);
                const float rowY = 255 - 58.f * static_cast<float>((i - first) / 4);
                const auto index = eligible[i];
                const auto label = "#" + std::to_string(index + 1) + " " + (index < names.size() ? names[index] : "卡牌");
                key(menu, {x, rowY}, {150, 46}, label, [this, i](Ref*) {
                    deckPick_ = i;
                    audio::AudioManager::instance().playSfx("select");
                    rebuildShelf();
                }, i == deckPick_);
            }
        }
    }
    const auto summary = offer.canBuy ? "购后余额   " + std::to_string(gold_ - offer.price) + " 金"
                                      : "不可购买   /   " + offer.unavailableReason;
    skin::body(root, summary, {shelfLeft, 136}, 18, {shelfWidth, 52}, offer.canBuy ? skin::cyan : skin::alert);
    key(menu, {554, 68}, {172, 52}, "返回货架", [this](Ref*) {
        selectedOffer_ = nullptr;
        audio::AudioManager::instance().playSfx("back");
        rebuildShelf();
    });
    const bool enabled = offer.canBuy && (!pickCard || target.has_value());
    const bool freeUpgrade = offer.offerId == "service:campfire_upgrade";
    key(menu, {968, 68}, {264, 52}, freeUpgrade ? "确认免费升级" : "确认购买   −" + std::to_string(offer.price) + " 金",
        [this, id = offer.offerId, target, freeUpgrade](Ref*) {
            selectedOffer_ = nullptr;
            audio::AudioManager::instance().playSfx(freeUpgrade ? "select" : "coins");
            if (onBuyOffer_) onBuyOffer_(id, target);
        }, enabled, enabled);
}

void StationView::showStock(Menu& menu) {
    const auto& offers = station_.offers;
    shelfHeading(*shelfRoot_, station_.isVault ? "联合货架" : "商品货架", "点击商品查看详情及购后余额");
    const bool compact = offers.size() > 5;
    const std::size_t rows = compact ? (offers.size() + 1) / 2 : offers.size();
    if (!rows) return;
    const float width = compact ? 310.f : shelfWidth;
    const float pitch = 590.f / static_cast<float>(rows);
    const float height = pitch - (compact ? 8 : 12);
    const Size size{width, height};
    const float artSize = compact ? 62.f : std::min(146.f, height - 22);
    const float textX = artSize + (compact ? 20 : 40);
    const float textWidth = width - textX - (compact ? 10 : 20);
    for (std::size_t i = 0; i < offers.size(); ++i) {
        const auto& offer = offers[i];
        const float x = shelfLeft + width / 2 + static_cast<float>(i / rows) * (width + 12);
        const float y = 612 - height / 2 - pitch * static_cast<float>(i % rows);
        // Even locked stock is inspectable; only the purchase confirmation is disabled.
        auto* tile = MenuItemSprite::create(tileFace(size, offer.canBuy, false), tileFace(size, offer.canBuy, true),
            [this, i](Ref*) {
                selectedOffer_ = &station_.offers[i];
                deckPick_ = 0;
                const auto& selected = *selectedOffer_;
                audio::AudioManager::instance().playSfx(selected.canBuy ? "select" : "reject");
                const auto clip = selected.remainingStock <= 0 ? soldOutClip(selected.merchant)
                    : selected.canBuy ? merchantRecommendClip(selected.merchant) : "refuse";
                playMerchantReaction(selected.merchant, clip);
                rebuildShelf();
            });
        tile->setPosition({x, y});
        menu.addChild(tile);
        offerArt(*tile, offer, {textX / 2, height / 2}, {artSize, artSize}, true);
        const float inset = compact ? 20.f : height * .205f;
        const float titleY = height - inset;
        skin::caption(*tile, offer.title, {textX, titleY}, compact ? 17.f : 22.f, textWidth - (compact ? 62 : 100),
                      offer.canBuy ? skin::white : skin::muted)->setAnchorPoint({0, .5f});
        skin::caption(*tile, std::to_string(offer.price) + " 金", {textX + textWidth, titleY},
                      compact ? 17.f : 22.f, compact ? 60.f : 98.f, offer.canBuy ? skin::lime : skin::muted)
            ->setAnchorPoint({1, .5f});
        skin::body(*tile, offer.description, {textX, height / 2}, compact ? 14.f : 16.f,
                   {textWidth, height - 2 * inset - 18}, skin::muted);
        const auto status = offer.canBuy ? "库存 " + std::to_string(offer.remainingStock) + "   /   购后余额 " +
                                            std::to_string(gold_ - offer.price) + " 金"
                                         : offer.unavailableReason;
        skin::body(*tile, status, {textX, inset - 2}, compact ? 13.f : 15.f, {textWidth, 23},
                   offer.canBuy ? skin::cyan : skin::alert);
    }
}

} // namespace spire
