#include "scenes/StationView.hpp"

#include "scenes/Act1AssetCatalog.hpp"
#include "scenes/AudioManager.hpp"
#include "scenes/TimelineSprite.hpp"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCSprite.h"

#include <algorithm>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;

Label* mkLabel(Node& parent, const std::string& text, float fontSize, Vec2 pos,
               Color4B color = {234, 242, 250, 255}, Vec2 anchor = {0.5f, 0.5f},
               TextHAlignment align = TextHAlignment::CENTER, int zOrder = 5) {
    auto* lbl = Label::createWithSystemFont(text, "Microsoft YaHei", fontSize);
    lbl->setAnchorPoint(anchor);
    lbl->setPosition(pos);
    lbl->setTextColor(color);
    lbl->setHorizontalAlignment(align);
    parent.addChild(lbl, zOrder);
    return lbl;
}

void drawPanel(DrawNode& draw, Vec2 origin, Size size, float cut, Color4F fill, Color4F border) {
    const float x = origin.x;
    const float y = origin.y;
    const float w = size.width;
    const float h = size.height;
    const float c = std::min({cut, w * 0.4f, h * 0.4f});
    const Vec2 pts[] = {
        {x + c, y}, {x + w - c, y}, {x + w, y + c}, {x + w, y + h - c},
        {x + w - c, y + h}, {x + c, y + h}, {x, y + h - c}, {x, y + c},
    };
    draw.drawSolidPoly(pts, 8, fill);
    for (int i = 0; i < 8; ++i) {
        draw.drawSegment(pts[i], pts[(i + 1) % 8], 1.2f, border);
    }
}

MenuItemSprite* mkButton(Size size, const std::string& text, float fontSize, const ccMenuCallback& cb,
                         bool enabled = true,
                         Color4F fill = {0.07f, 0.17f, 0.27f, 0.96f},
                         Color4F border = {0.26f, 0.80f, 0.96f, 1.0f}) {
    auto makeFace = [&](Color4F bg, Color4F edge) {
        auto* n = Node::create();
        n->setContentSize(size);
        auto* d = DrawNode::create();
        drawPanel(*d, Vec2::ZERO, size, 8.0f, bg, edge);
        n->addChild(d);
        auto* l = mkLabel(*n, text, fontSize, {size.width * 0.5f, size.height * 0.5f});
        l->setDimensions(size.width - 14.0f, size.height - 6.0f);
        l->setVerticalAlignment(TextVAlignment::CENTER);
        l->setOverflow(Label::Overflow::SHRINK);
        return n;
    };
    auto* item = MenuItemSprite::create(
        makeFace(fill, border),
        makeFace({fill.r + 0.08f, fill.g + 0.10f, fill.b + 0.12f, 1.0f}, {0.82f, 0.96f, 1.0f, 1.0f}),
        nullptr, cb);
    item->setEnabled(enabled);
    if (!enabled) item->setOpacity(118);
    return item;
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

std::string campfireStateBadge(const session::StationView& st) {
    if (st.isVault) {
        return st.freeRelicChoices.empty() ? "遗物仓 · 自由交易与精炼" : "遗物仓 · 请先领取免费遗物";
    }
    switch (st.campfireState) {
    case game::CampfireState::Undecided: return "未选择 · 交易与休整互斥";
    case game::CampfireState::Traded: return "已交易 · 可继续消费，已禁用休整";
    case game::CampfireState::Rested: return "已休整 · 本站已停止交易";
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
    snapshot_ = snapshot;
    onClaimRelic_ = std::move(onClaimRelic);
    onBuyOffer_ = std::move(onBuyOffer);
    onRest_ = std::move(onRest);
    onLeave_ = std::move(onLeave);
    onOpenDeck_ = std::move(onOpenDeck);
    setContentSize({1152.0f, 819.0f});

    const auto& st = *snapshot_.station;

    // 1. Top status bar
    auto* topDraw = DrawNode::create();
    drawPanel(*topDraw, {22.0f, 740.0f}, {864.0f, 64.0f}, 10.0f,
              {0.04f, 0.09f, 0.15f, 0.94f}, {0.96f, 0.64f, 0.24f, 0.90f});
    addChild(topDraw, 1);

    mkLabel(*this, st.title + " · " + game::toDisplayName(st.primaryMerchant), 19.0f,
            {40.0f, 772.0f}, {255, 232, 186, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    auto& catalog = assets::Act1AssetCatalog::instance();
    if (auto* hpIcon = catalog.createIconSprite("03-resources/hp", 24)) {
        hpIcon->setPosition({390.0f, 772.0f});
        addChild(hpIcon, 2);
    }
    mkLabel(*this, std::to_string(snapshot_.heroHp) + "/" + std::to_string(snapshot_.heroMaxHp),
            17.0f, {408.0f, 772.0f}, {255, 134, 142, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    if (auto* goldIcon = catalog.createIconSprite("03-resources/gold", 24)) {
        goldIcon->setPosition({512.0f, 772.0f});
        addChild(goldIcon, 2);
    }
    mkLabel(*this, std::to_string(snapshot_.gold) + " 金",
            18.0f, {530.0f, 772.0f}, {255, 218, 92, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    mkLabel(*this, "付费遗物 " + std::to_string(snapshot_.paidRelicsPurchased) + "/1 · 新增遗物 " +
            std::to_string(snapshot_.newRelicsAcquired) + "/3",
            14.0f, {618.0f, 772.0f}, {180, 220, 240, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

    // 2. Left Merchant Stage (x: 22..458, y: 22..726)
    auto* stageDraw = DrawNode::create();
    drawPanel(*stageDraw, {22.0f, 22.0f}, {436.0f, 704.0f}, 12.0f,
              {0.03f, 0.08f, 0.14f, 0.93f}, {0.26f, 0.74f, 0.92f, 0.85f});
    // Floor ellipse under merchant(s)
    stageDraw->drawSolidCircle({240.0f, 268.0f}, 145.0f, 0.0f, 40, {0.10f, 0.28f, 0.42f, 0.28f});
    addChild(stageDraw, 1);

    // Status banner at top of stage
    auto* badgeDraw = DrawNode::create();
    drawPanel(*badgeDraw, {40.0f, 668.0f}, {400.0f, 40.0f}, 6.0f,
              {0.12f, 0.20f, 0.28f, 0.92f}, {0.96f, 0.70f, 0.26f, 0.92f});
    addChild(badgeDraw, 2);
    mkLabel(*this, campfireStateBadge(st), 14.5f, {240.0f, 688.0f}, {255, 232, 174, 255});

    if (st.isVault) {
        primarySprite_ = battleui::TimelineSprite::createAnimated("merchant_white_dragon", 285.0f);
        if (primarySprite_) {
            primarySprite_->setPosition({144.0f, 272.0f});
            addChild(primarySprite_, 3);
        }
        secondarySprite_ = battleui::TimelineSprite::createAnimated("merchant_cat_girl", 285.0f);
        if (secondarySprite_) {
            secondarySprite_->setPosition({336.0f, 272.0f});
            addChild(secondarySprite_, 3);
        }
        mkLabel(*this, "GPT 白龙娘", 14.0f, {144.0f, 248.0f}, {168, 228, 255, 255});
        mkLabel(*this, "Gemini 猫娘", 14.0f, {336.0f, 248.0f}, {255, 212, 160, 255});
    } else {
        const std::string actorId = assets::Act1AssetCatalog::merchantActorId(st.primaryMerchant);
        primarySprite_ = battleui::TimelineSprite::createAnimated(actorId, 340.0f);
        if (primarySprite_) {
            primarySprite_->setPosition({240.0f, 270.0f});
            addChild(primarySprite_, 3);
        }
        mkLabel(*this, game::toDisplayName(st.primaryMerchant), 16.0f, {240.0f, 246.0f}, {182, 236, 255, 255});
    }

    // Play entrance or last action merchant animation!
    if (playEntranceClip) {
        if (st.isVault) {
            if (primarySprite_) primarySprite_->playSequence("welcome", "ledger");
            if (secondarySprite_) secondarySprite_->playSequence("welcome", "shuffle");
        } else if (primarySprite_) {
            primarySprite_->playSequence("welcome", merchantOpenClip(st.primaryMerchant));
        }
    } else if (!st.lastMerchantClip.empty() && st.lastMerchantClip != "welcome") {
        const bool isPaidPurchase = (st.lastMerchantClip == "deal" || st.lastMerchantClip == "banana"
            || st.lastMerchantClip == "recycle" || st.lastMerchantClip == "refine"
            || (st.lastMerchantClip == "relic" && st.lastFeedback.find("免费") == std::string::npos));
        playMerchantReaction(st.lastMerchantSpeaker, st.lastMerchantClip, isPaidPurchase);
    }

    // Feedback dialogue box below merchant
    auto* msgDraw = DrawNode::create();
    drawPanel(*msgDraw, {38.0f, 114.0f}, {404.0f, 118.0f}, 8.0f,
              {0.05f, 0.11f, 0.19f, 0.95f}, {0.28f, 0.68f, 0.88f, 0.78f});
    addChild(msgDraw, 2);

    const std::string feedbackText = st.lastFeedback.empty()
        ? (st.isVault
               ? "欢迎来到第 08 层遗物仓。\n先从免费遗物中二选一，随后可购买遗物、卡牌或进行 50 金晶石精炼。前方总控室：达里奥 210 HP（105 血转阶段）。"
               : "欢迎光临深海营火补给站。\n查看商品或余额不足不会锁定营火；首次成交后将禁用休整，确认休整后将停止本站交易。")
        : st.lastFeedback;
    auto* fbLbl = mkLabel(*this, feedbackText, 14.5f, {52.0f, 218.0f}, {230, 242, 252, 255},
                          {0.0f, 1.0f}, TextHAlignment::LEFT);
    fbLbl->setDimensions(376.0f, 96.0f);
    fbLbl->setOverflow(Label::Overflow::SHRINK);

    // Bottom-left action bar: Deck + Rest (campfire only) + Leave
    auto* leftMenu = Menu::create();
    leftMenu->setPosition(Vec2::ZERO);
    addChild(leftMenu, 5);

    const std::size_t deckCount = snapshot_.players.empty() ? 0 : snapshot_.players.front().deckIds.size();
    auto* deckBtn = mkButton({122.0f, 48.0f}, "牌组 (" + std::to_string(deckCount) + ")", 15.0f,
                             [this](Ref*) {
                                 audio::AudioManager::instance().playSfx("click");
                                 if (onOpenDeck_) onOpenDeck_();
                             });
    deckBtn->setPosition({99.0f, 66.0f});
    leftMenu->addChild(deckBtn);

    if (!st.isVault) {
        const std::string restLabel = "休整 (+" + std::to_string(st.healAmount) + " HP)";
        auto* restBtn = mkButton({142.0f, 48.0f}, restLabel, 15.0f,
                                 [this](Ref*) {
                                     audio::AudioManager::instance().playSfx("click");
                                     confirmRestOpen_ = true;
                                     selectedOfferId_.reset();
                                     rebuildShelf();
                                 },
                                 st.canRest,
                                 {0.12f, 0.30f, 0.22f, 0.96f}, {0.32f, 0.92f, 0.62f, 1.0f});
        restBtn->setPosition({240.0f, 66.0f});
        leftMenu->addChild(restBtn);
        if (!st.canRest && !st.restUnavailableReason.empty()) {
            mkLabel(*this, st.restUnavailableReason, 11.5f, {240.0f, 32.0f}, {226, 174, 150, 230});
        }
    }

    const bool canLeave = !st.isVault || st.freeRelicChoices.empty();
    auto* leaveBtn = mkButton({122.0f, 48.0f}, "离开站点", 16.0f,
                              [this](Ref*) {
                                  if (leaving_) return;
                                  leaving_ = true;
                                  audio::AudioManager::instance().playSfx("step");
                                  if (primarySprite_) primarySprite_->playClip("farewell", false);
                                  if (secondarySprite_) secondarySprite_->playClip("farewell", false);
                                  runAction(Sequence::create(
                                      DelayTime::create(0.24f),
                                      CallFunc::create([this] { if (onLeave_) onLeave_(); }),
                                      nullptr));
                              },
                              canLeave,
                              {0.24f, 0.14f, 0.16f, 0.95f}, {0.96f, 0.54f, 0.42f, 1.0f});
    leaveBtn->setPosition({381.0f, 66.0f});
    leftMenu->addChild(leaveBtn);

    // 3. Right Shelf Panel (x: 472..1130, y: 22..726)
    shelfRoot_ = Node::create();
    addChild(shelfRoot_, 4);
    rebuildShelf();

    return true;
}

void StationView::playMerchantReaction(game::MerchantId speaker, const std::string& clip, bool withCollect) {
    battleui::TimelineSprite* target = primarySprite_;
    if (snapshot_.station && snapshot_.station->isVault && speaker == game::MerchantId::CatGirl && secondarySprite_) {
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
    const auto& st = *snapshot_.station;

    auto* bg = DrawNode::create();
    drawPanel(*bg, {472.0f, 22.0f}, {658.0f, 704.0f}, 12.0f,
              {0.03f, 0.08f, 0.14f, 0.95f}, {0.26f, 0.74f, 0.92f, 0.88f});
    shelfRoot_->addChild(bg, 0);

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    shelfRoot_->addChild(menu, 3);

    // Case A: Mandatory Vault Free Relic Choice (cannot skip!)
    if (st.isVault && !st.freeRelicChoices.empty()) {
        mkLabel(*shelfRoot_, "遗物仓免费赠礼 · 二选一（必领，不消耗金币与付费名额）",
                18.0f, {801.0f, 690.0f}, {126, 250, 188, 255});
        const float startX = st.freeRelicChoices.size() == 1 ? 801.0f : 656.0f;
        const float spacing = 290.0f;
        for (std::size_t i = 0; i < st.freeRelicChoices.size(); ++i) {
            const auto& rel = st.freeRelicChoices[i];
            const float cx = startX + static_cast<float>(i) * spacing;
            drawPanel(*bg, {cx - 126.0f, 240.0f}, {252.0f, 380.0f}, 10.0f,
                      {0.06f, 0.16f, 0.22f, 0.96f}, {0.30f, 0.92f, 0.64f, 0.95f});
            if (auto* icon = Sprite::create(rel.iconPath)) {
                const auto sz = icon->getContentSize();
                const float sc = std::min(120.0f / std::max(1.0f, sz.width), 120.0f / std::max(1.0f, sz.height));
                icon->setScale(sc);
                icon->setPosition({cx, 536.0f});
                shelfRoot_->addChild(icon, 2);
            }
            mkLabel(*shelfRoot_, rel.name, 20.0f, {cx, 444.0f}, {244, 252, 255, 255});
            auto* desc = mkLabel(*shelfRoot_, rel.description, 14.5f, {cx, 368.0f}, {204, 232, 244, 255});
            desc->setDimensions(220.0f, 110.0f);
            desc->setOverflow(Label::Overflow::SHRINK);

            auto* claimBtn = mkButton({180.0f, 48.0f}, "免费领取", 17.0f,
                                      [this, id = rel.id](Ref*) {
                                          audio::AudioManager::instance().playSfx("relic");
                                          if (onClaimRelic_) onClaimRelic_(id);
                                      },
                                      true, {0.10f, 0.36f, 0.24f, 0.98f}, {0.36f, 0.98f, 0.68f, 1.0f});
            claimBtn->setPosition({cx, 282.0f});
            menu->addChild(claimBtn);
        }
        return;
    }

    // Case B: Rest Confirmation Overlay inside shelf
    if (confirmRestOpen_) {
        mkLabel(*shelfRoot_, "确认营火休整", 24.0f, {801.0f, 560.0f}, {132, 248, 190, 255});
        const int nextHp = std::min(snapshot_.heroMaxHp, snapshot_.heroHp + st.healAmount);
        mkLabel(*shelfRoot_, "本次休整将为 " + snapshot_.heroName + " 回复 " + std::to_string(st.healAmount) + " 点生命\n" +
                "生命变化：" + std::to_string(snapshot_.heroHp) + " → " + std::to_string(nextHp) + " / " + std::to_string(snapshot_.heroMaxHp) +
                "\n\n注意：确认休整后将立即锁定并停止本站交易。",
                16.0f, {801.0f, 446.0f}, {232, 244, 248, 255});

        auto* okBtn = mkButton({184.0f, 52.0f}, "确认休整", 18.0f,
                               [this](Ref*) {
                                   confirmRestOpen_ = false;
                                   audio::AudioManager::instance().playSfx("rest");
                                   if (onRest_) onRest_();
                               },
                               st.canRest, {0.10f, 0.36f, 0.24f, 0.98f}, {0.36f, 0.98f, 0.68f, 1.0f});
        okBtn->setPosition({700.0f, 290.0f});
        menu->addChild(okBtn);

        auto* cancelBtn = mkButton({150.0f, 52.0f}, "取消", 17.0f,
                                   [this](Ref*) {
                                       confirmRestOpen_ = false;
                                       audio::AudioManager::instance().playSfx("back");
                                       rebuildShelf();
                                   });
        cancelBtn->setPosition({902.0f, 290.0f});
        menu->addChild(cancelBtn);
        return;
    }

    // Case C: Offer Confirmation & Deck-Card Picker (for selected offer)
    if (selectedOfferId_) {
        const auto it = std::find_if(st.offers.begin(), st.offers.end(),
                                     [&](const auto& o) { return o.offerId == *selectedOfferId_; });
        if (it != st.offers.end()) {
            const auto& offer = *it;
            mkLabel(*shelfRoot_, "商品详情与交易确认", 20.0f, {801.0f, 688.0f}, {136, 228, 252, 255});
            drawPanel(*bg, {500.0f, 424.0f}, {602.0f, 232.0f}, 10.0f,
                      {0.05f, 0.13f, 0.22f, 0.96f}, {0.32f, 0.86f, 0.98f, 0.95f});

            if (!offer.artPath.empty()) {
                if (auto* art = Sprite::create(offer.artPath)) {
                    const auto sz = art->getContentSize();
                    const float sc = std::min(130.0f / std::max(1.0f, sz.width), 178.0f / std::max(1.0f, sz.height));
                    art->setScale(sc);
                    art->setPosition({582.0f, 540.0f});
                    shelfRoot_->addChild(art, 2);
                }
            }
            const float tx = offer.artPath.empty() ? 526.0f : 668.0f;
            const float tw = offer.artPath.empty() ? 550.0f : 412.0f;
            mkLabel(*shelfRoot_, offer.title + " · " + std::to_string(offer.price) + " 金",
                    21.0f, {tx, 622.0f}, {255, 224, 128, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);
            mkLabel(*shelfRoot_, "商人：" + std::string(game::toDisplayName(offer.merchant)) +
                    " · 库存：" + std::to_string(offer.remainingStock) +
                    " · 购后余额：" + std::to_string(snapshot_.gold - offer.price) + " 金",
                    14.0f, {tx, 586.0f}, {158, 224, 244, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

            auto* desc = mkLabel(*shelfRoot_, offer.description, 15.0f, {tx, 558.0f}, {232, 242, 250, 255},
                                 {0.0f, 1.0f}, TextHAlignment::LEFT);
            desc->setDimensions(tw, 92.0f);
            desc->setOverflow(Label::Overflow::SHRINK);

            if (!offer.canBuy) {
                mkLabel(*shelfRoot_, "不可购买：" + offer.unavailableReason,
                        15.0f, {tx, 452.0f}, {255, 134, 134, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);
            }

            // If RemoveCard / UpgradeCard, let player pick a specific Token Strike instance from masterDeck!
            const bool needsDeckPick = (offer.kind == game::OfferKind::RemoveCard || offer.kind == game::OfferKind::UpgradeCard);
            if (needsDeckPick) {
                mkLabel(*shelfRoot_, offer.kind == game::OfferKind::RemoveCard
                            ? "选择牌组中要移除的未升级 Token 冲击："
                            : "选择牌组中要精炼为 Token 冲击+ 的卡牌：",
                        15.0f, {506.0f, 386.0f}, {255, 220, 132, 255}, {0.0f, 0.5f}, TextHAlignment::LEFT);

                if (offer.eligibleDeckIndices.empty()) {
                    mkLabel(*shelfRoot_, "当前牌组中没有未升级的 Token 冲击。", 15.0f, {801.0f, 326.0f}, {255, 144, 144, 255});
                } else {
                    if (!selectedDeckIndex_ ||
                        std::find(offer.eligibleDeckIndices.begin(), offer.eligibleDeckIndices.end(), *selectedDeckIndex_)
                            == offer.eligibleDeckIndices.end()) {
                        selectedDeckIndex_ = offer.eligibleDeckIndices.front();
                    }
                    const std::size_t shown = std::min<std::size_t>(offer.eligibleDeckIndices.size(), 8);
                    for (std::size_t k = 0; k < shown; ++k) {
                        const std::size_t deckIdx = offer.eligibleDeckIndices[k];
                        const bool picked = selectedDeckIndex_ && *selectedDeckIndex_ == deckIdx;
                        const float bx = 574.0f + static_cast<float>(k % 4) * 148.0f;
                        const float by = 330.0f - static_cast<float>(k / 4) * 60.0f;
                        auto* pickBtn = mkButton({134.0f, 46.0f}, "Token 冲击 #" + std::to_string(deckIdx + 1), 13.5f,
                                                 [this, deckIdx](Ref*) {
                                                     selectedDeckIndex_ = deckIdx;
                                                     audio::AudioManager::instance().playSfx("select");
                                                     rebuildShelf();
                                                 },
                                                 true,
                                                 picked ? Color4F{0.12f, 0.34f, 0.42f, 0.98f} : Color4F{0.07f, 0.13f, 0.21f, 0.94f},
                                                 picked ? Color4F{0.34f, 0.98f, 1.0f, 1.0f} : Color4F{0.32f, 0.54f, 0.72f, 0.85f});
                        pickBtn->setPosition({bx, by});
                        menu->addChild(pickBtn);
                    }
                }
            }

            const bool confirmEnabled = offer.canBuy && (!needsDeckPick || selectedDeckIndex_.has_value());
            auto* confirmBtn = mkButton({196.0f, 52.0f}, "确认购买 (-" + std::to_string(offer.price) + " 金)", 16.5f,
                                        [this, id = offer.offerId, needsDeckPick](Ref*) {
                                            const auto pick = needsDeckPick ? selectedDeckIndex_ : std::nullopt;
                                            selectedOfferId_.reset();
                                            selectedDeckIndex_.reset();
                                            audio::AudioManager::instance().playSfx("coins");
                                            if (onBuyOffer_) onBuyOffer_(id, pick);
                                        },
                                        confirmEnabled,
                                        {0.10f, 0.34f, 0.24f, 0.98f}, {0.36f, 0.98f, 0.68f, 1.0f});
            confirmBtn->setPosition({696.0f, 118.0f});
            menu->addChild(confirmBtn);

            auto* cancelBtn = mkButton({148.0f, 52.0f}, "返回货架", 16.0f,
                                       [this](Ref*) {
                                           selectedOfferId_.reset();
                                           selectedDeckIndex_.reset();
                                           audio::AudioManager::instance().playSfx("back");
                                           rebuildShelf();
                                       });
            cancelBtn->setPosition({902.0f, 118.0f});
            menu->addChild(cancelBtn);
            return;
        }
        selectedOfferId_.reset();
    }

    // Case D: Full Station Shelf Grid
    mkLabel(*shelfRoot_, st.isVault ? "遗物仓联合货架（点击查看详情并确认购买）" : "本站货架（点击商品查看详情与余额试算）",
            17.0f, {801.0f, 694.0f}, {132, 226, 250, 255});

    const std::size_t count = st.offers.size();
    const bool twoCol = count > 5;
    const float cardW = twoCol ? 304.0f : 604.0f;
    const float cardH = twoCol ? 112.0f : 114.0f;
    const float gapY = twoCol ? 120.0f : 124.0f;

    for (std::size_t i = 0; i < count; ++i) {
        const auto& offer = st.offers[i];
        const std::size_t col = twoCol ? (i % 2) : 0;
        const std::size_t row = twoCol ? (i / 2) : i;
        const float ox = twoCol ? (492.0f + static_cast<float>(col) * 316.0f) : 499.0f;
        const float oy = 550.0f - static_cast<float>(row) * gapY;

        const bool special60 = (st.nodeId == 6 && offer.targetId == "bastion_host" && offer.price == 60);
        const Color4F border = offer.canBuy
            ? (special60 ? Color4F{1.0f, 0.80f, 0.24f, 1.0f} : Color4F{0.28f, 0.84f, 0.98f, 0.95f})
            : Color4F{0.34f, 0.38f, 0.44f, 0.65f};
        const Color4F fill = offer.canBuy
            ? Color4F{0.05f, 0.13f, 0.22f, 0.96f}
            : Color4F{0.06f, 0.08f, 0.11f, 0.80f};
        drawPanel(*bg, {ox, oy}, {cardW, cardH}, 8.0f, fill, border);

        if (!offer.artPath.empty()) {
            if (auto* thumb = Sprite::create(offer.artPath)) {
                const auto sz = thumb->getContentSize();
                const float sc = std::min(56.0f / std::max(1.0f, sz.width), 78.0f / std::max(1.0f, sz.height));
                thumb->setScale(sc);
                thumb->setPosition({ox + 38.0f, oy + cardH * 0.5f});
                if (!offer.canBuy) thumb->setOpacity(135);
                shelfRoot_->addChild(thumb, 2);
            }
        }
        const float textX = offer.artPath.empty() ? (ox + 14.0f) : (ox + 76.0f);
        const float textW = cardW - (textX - ox) - 10.0f;

        std::string head = offer.title + " · " + std::to_string(offer.price) + " 金";
        if (special60) head += " [中央特价]";
        auto* titleLbl = mkLabel(*shelfRoot_, head, twoCol ? 14.5f : 16.5f,
                                 {textX, oy + cardH - 22.0f},
                                 offer.canBuy ? Color4B{255, 232, 148, 255} : Color4B{162, 170, 182, 225},
                                 {0.0f, 0.5f}, TextHAlignment::LEFT);
        titleLbl->setDimensions(textW, 24.0f);
        titleLbl->setOverflow(Label::Overflow::SHRINK);

        auto* descLbl = mkLabel(*shelfRoot_, offer.description, twoCol ? 12.0f : 13.5f,
                                {textX, oy + cardH - 40.0f},
                                offer.canBuy ? Color4B{214, 232, 246, 245} : Color4B{146, 154, 166, 210},
                                {0.0f, 1.0f}, TextHAlignment::LEFT);
        descLbl->setDimensions(textW, 40.0f);
        descLbl->setOverflow(Label::Overflow::SHRINK);

        const std::string statusLine = offer.canBuy
            ? ("库存 " + std::to_string(offer.remainingStock) + " · 购后余额 " + std::to_string(snapshot_.gold - offer.price) + " 金")
            : offer.unavailableReason;
        auto* statusLbl = mkLabel(*shelfRoot_, statusLine, 12.0f, {textX, oy + 16.0f},
                                  offer.canBuy ? Color4B{120, 244, 194, 255} : Color4B{248, 134, 134, 235},
                                  {0.0f, 0.5f}, TextHAlignment::LEFT);
        statusLbl->setDimensions(textW, 18.0f);
        statusLbl->setOverflow(Label::Overflow::SHRINK);

        // Transparent clickable overlay over entire offer row/tile so player can inspect even unavailable items!
        auto* hit = MenuItem::create([this, id = offer.offerId, merchant = offer.merchant, canBuy = offer.canBuy](Ref*) {
            selectedOfferId_ = id;
            selectedDeckIndex_.reset();
            audio::AudioManager::instance().playSfx(canBuy ? "select" : "reject");
            playMerchantReaction(merchant, canBuy ? merchantRecommendClip(merchant) : "refuse", false);
            rebuildShelf();
        });
        hit->setContentSize({cardW, cardH});
        hit->setPosition({ox + cardW * 0.5f, oy + cardH * 0.5f});
        menu->addChild(hit);
    }
}

} // namespace spire
