#include "scenes/DeckBuilderScene.hpp"

#include "scenes/CharacterSelectScene.hpp"
#include "scenes/ScreenSkin.hpp"

#include "2d/CCMenu.h"
#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

#include <algorithm>
#include <array>
#include <sstream>

namespace spire {
namespace {
using namespace cocos2d;
using namespace game;

constexpr float width = 1152, height = 819;
constexpr std::size_t perPage = 8;

void cardRow(Node& parent, const CardDef& def, Vec2 origin, std::size_t copies) {
    auto* row = skin::layer(parent);
    row->setPosition(origin);
    skin::plate(*row, {257, 0}, {514, 91}, 5, skin::panel);
    if (auto* art = Sprite::create(def.artPath)) {
        // Use the printed illustration only; all text below comes from the registry.
        const auto sheet = art->getContentSize();
        const Rect crop{sheet.width * .048f, sheet.height * .137f, sheet.width * .904f, sheet.height * .534f};
        art->setTextureRect(crop);
        art->setScale(94 / crop.size.width, 83 / crop.size.height);
        art->setPosition({51, 0});
        row->addChild(art);
    }
    auto* trim = skin::layer(*row);
    skin::plate(*trim, {17, 29}, {32, 30}, 4, Color4F(skin::cyan));
    skin::caption(*row, def.isXCost ? "X" : std::to_string(def.cost), {17, 29}, 19, 26, skin::ink);
    skin::caption(*row, def.name, {111, 24}, 20, 179, def.upgraded ? skin::lime : skin::white)
        ->setAnchorPoint({0, .5f});
    skin::caption(*row, toDisplayName(def.rarity), {326, 24}, 15, 58, skin::cyan);
    skin::caption(*row, "× " + std::to_string(copies), {445, 24}, 19, 82, copies ? skin::lime : skin::muted)
        ->setAnchorPoint({1, .5f});
    skin::body(*row, def.description, {111, -14}, 16, {338, 52}, {209, 218, 255, 255});
}

std::string playerName(const DebugBattleConfig& cfg, std::size_t slot) {
    return "P" + std::to_string(slot + 1) + "（" + toDisplayName(cfg.characters[slot]) + "）";
}
} // namespace

DeckBuilderScene* DeckBuilderScene::create(DebugBattleConfig config, session::SessionFactory sessions) {
    auto* scene = new (std::nothrow) DeckBuilderScene();
    if (scene && scene->initWithConfig(std::move(config), std::move(sessions))) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool DeckBuilderScene::initWithConfig(DebugBattleConfig config, session::SessionFactory sessions) {
    if (!Scene::init() || !sessions) return false;
    config_ = std::move(config);
    sessions_ = std::move(sessions);
    config_.normalizePlayerSlots();
    registry_ = CardRegistry::createOfficialRegistry();
    for (std::size_t i = 0; i < config_.characters.size(); ++i) {
        drafts_.push_back({config_.startingDeck(i, registry_), config_.hasCustomDeck(i)});
    }
    background_ = skin::backdrop();
    root_ = Node::create();
    content_ = Node::create();
    if (!background_ || !root_ || !content_) return false;
    root_->setContentSize({width, height});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);
    skin::traces(*root_);
    skin::heading(*root_, "03 // DECK BUILDER", "自选开局卡牌");
    root_->addChild(content_);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }), this);
    refresh();
    return true;
}

void DeckBuilderScene::onEnter() { Scene::onEnter(); layout(); }

void DeckBuilderScene::layout() {
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    background_->setContentSize(canvas);
    root_->setScale(std::min(canvas.width / width, canvas.height / height));
    root_->setPosition({canvas.width / 2, canvas.height / 2});
}

void DeckBuilderScene::scheduleRefresh(std::function<Scene*()> nextScene) {
    if (refreshPending_) return;
    refreshPending_ = true;
    scheduleOnce([this, nextScene = std::move(nextScene)](float) {
        if (nextScene) {
            if (auto* next = nextScene()) { Director::getInstance()->replaceScene(next); return; }
            feedback_ = "未能进入下一场景，已保留当前牌组。";
        }
        refreshPending_ = false;
        refresh();
    }, 0.0f, "deck_builder_refresh");
}

DebugBattleConfig DeckBuilderScene::exportConfig() const {
    auto config = config_;
    for (std::size_t i = 0; i < drafts_.size(); ++i) {
        if (drafts_[i].custom) config.customDecks[i] = drafts_[i].cards;
        else config.customDecks[i].clear();
    }
    return config;
}

void DeckBuilderScene::adjust(const std::string& id, bool add) {
    auto& draft = drafts_[player_];
    if (add) draft.cards.push_back(id);
    else if (const auto it = std::find(draft.cards.begin(), draft.cards.end(), id); it != draft.cards.end()) draft.cards.erase(it);
    draft.custom = true;
}

void DeckBuilderScene::confirm() {
    for (std::size_t i = 0; i < drafts_.size(); ++i) {
        if (!drafts_[i].cards.empty()) continue;
        player_ = i;
        summaryPage_ = 0;
        feedback_ = playerName(config_, i) + " 的牌组为空，请至少加入 1 张牌再开局。";
        return;
    }
    scheduleRefresh([this] { return createOpeningScene(exportConfig(), sessions_); });
}

void DeckBuilderScene::refresh() {
    content_->removeAllChildren();
    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    content_->addChild(menu, 2);
    auto button = [&](Vec2 pos, Size size, const std::string& text, std::function<void()> action,
                      bool primary = false, bool enabled = true) {
        auto* item = skin::key(text, size, [this, action = std::move(action)](Ref*) {
            if (refreshPending_) return;
            feedback_.clear();
            action();
            // Navigation may already be queued. Never remove menu items on their touch stack.
            scheduleRefresh();
        }, primary, enabled);
        item->setPosition(pos);
        menu->addChild(item);
    };

    const auto& draft = drafts_[player_];
    skin::caption(*content_, "正在编辑：" + playerName(config_, player_), {drafts_.size() == 2 ? 815.f : 1100.f, 728},
                  21, 396, skin::cyan)->setAnchorPoint({1, .5f});
    if (drafts_.size() == 2) {
        const std::size_t other = 1 - player_;
        button({972, 728}, {256, 46}, "切换至 " + playerName(config_, other), [this, other] {
            player_ = other;
            summaryPage_ = 0;
        });
    }
    const std::array<std::optional<CardPool>, 4> filters{std::nullopt, CardPool::BigFatFish, CardPool::SmallFatFish, CardPool::Shared};
    skin::caption(*content_, "卡池", {71, 640}, 16, 40, skin::muted);
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const auto pool = filters[i];
        button({148 + static_cast<float>(i) * 96, 640}, {86, 42}, pool ? toDisplayName(*pool) : "全部",
               [this, pool] { pool_ = pool; page_ = 0; }, pool == pool_);
    }
    button({565, 640}, {100, 42}, "基础卡", [this] { upgraded_ = false; page_ = 0; }, !upgraded_);
    button({683, 640}, {116, 42}, "升级卡 +", [this] { upgraded_ = true; page_ = 0; }, upgraded_);

    auto cards = registry_.listCards(upgraded_);
    if (pool_) std::erase_if(cards, [this](const CardDef* def) { return def->pool != *pool_; });
    const auto lastPage = cards.empty() ? 0 : (cards.size() - 1) / perPage;
    page_ = std::min(page_, lastPage);
    for (std::size_t slot = 0; slot < perPage && page_ * perPage + slot < cards.size(); ++slot) {
        const auto& def = *cards[page_ * perPage + slot];
        const Vec2 origin{slot % 2 == 0 ? 52.f : 586.f, 552 - static_cast<float>(slot / 2) * 99};
        const auto count = std::count(draft.cards.begin(), draft.cards.end(), def.id);
        cardRow(*content_, def, origin, count);
        button(origin + Vec2{484, 22}, {48, 38}, "+1", [this, id = def.id] { adjust(id, true); });
        button(origin + Vec2{484, -22}, {48, 38}, "−1", [this, id = def.id] { adjust(id, false); }, false, count > 0);
    }
    button({838, 640}, {94, 42}, "上一页", [this] { --page_; }, false, page_ > 0);
    skin::caption(*content_, std::to_string(page_ + 1) + " / " + std::to_string(lastPage + 1), {946, 640}, 20, 106);
    button({1053, 640}, {94, 42}, "下一页", [this] { ++page_; }, false, page_ < lastPage);

    // Keep every selected ID inspectable even when all 56 definitions are used.
    std::istringstream summary(formatDeckSummary(registry_, draft.cards, 4));
    std::vector<std::string> lines;
    for (std::string line; std::getline(summary, line);) lines.push_back(std::move(line));
    if (lines.empty()) lines.emplace_back("尚未选择卡牌");
    summaryPage_ = std::min(summaryPage_, lines.size() - 1);
    skin::caption(*content_, "已选 " + std::to_string(draft.cards.size()) + " 张", {52, 174}, 22, 121, skin::lime)
        ->setAnchorPoint({0, .5f});
    skin::caption(*content_, "牌组摘要  " + std::to_string(summaryPage_ + 1) + " / " + std::to_string(lines.size()),
                  {281, 174}, 17, 190, skin::cyan);
    skin::caption(*content_, feedback_.empty() ? "返回选角保留自选；空牌组返回后使用默认配置。" : feedback_,
                  {1100, 174}, 16, 684, feedback_.empty() ? skin::muted : skin::alert)->setAnchorPoint({1, .5f});
    skin::caption(*content_, lines[summaryPage_], {52, 130}, 18, 850)->setAnchorPoint({0, .5f});
    button({971, 130}, {80, 38}, "上段", [this] { --summaryPage_; }, false, summaryPage_ > 0);
    button({1060, 130}, {80, 38}, "下段", [this] { ++summaryPage_; }, false, summaryPage_ + 1 < lines.size());

    button({378, 54}, {216, 52}, "恢复标准 10 张", [this] {
        drafts_[player_] = {starterDeck(config_.characters[player_]), config_.mode == BattleMode::Coop && config_.useTrialDeck};
        summaryPage_ = 0;
    });
    button({599, 54}, {178, 52}, "清空牌组", [this] { drafts_[player_] = {{}, true}; summaryPage_ = 0; });
    button({146, 54}, {188, 52}, "返回选角", [this] {
        scheduleRefresh([this] { return CharacterSelectScene::create(exportConfig(), sessions_); });
    });
    button({958, 54}, {284, 52}, "确认并开局", [this] { confirm(); }, true);
}

} // namespace spire
