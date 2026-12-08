#include "scenes/DeckBuilderScene.hpp"

#include "scenes/CharacterSelectScene.hpp"
#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCLayer.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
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
const Color4F normal{0.16f, 0.21f, 0.30f, 1};
const Color4F accent{0.10f, 0.38f, 0.39f, 1};
const Color4F muted{0.12f, 0.14f, 0.18f, 1};

void label(Node& parent, const std::string& text, Vec2 center, Size bounds, float fontSize,
           TextHAlignment align = TextHAlignment::CENTER, Color3B ink = {235, 242, 249}) {
    auto* item = Label::createWithSystemFont(text, "Microsoft YaHei", fontSize);
    item->setDimensions(bounds.width, bounds.height);
    item->setHorizontalAlignment(align);
    item->setVerticalAlignment(TextVAlignment::CENTER);
    item->setOverflow(Label::Overflow::SHRINK);
    item->setTextColor(Color4B(ink));
    item->setPosition(center);
    parent.addChild(item, 1);
}

Node* face(Size size, const std::string& text, Color4F color, bool enabled) {
    auto* panel = DrawNode::create();
    panel->setContentSize(size);
    panel->drawSolidRect(Vec2::ZERO, {size.width, size.height}, color);
    panel->drawRect(Vec2::ZERO, {size.width, size.height}, {0.37f, 0.49f, 0.56f, 1});
    label(*panel, text, {size.width / 2, size.height / 2}, {size.width - 8, size.height - 4}, 19,
          TextHAlignment::CENTER, enabled ? Color3B{239, 245, 251} : Color3B{133, 150, 162});
    return panel;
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
    background_ = LayerColor::create({18, 22, 34, 255});
    root_ = Node::create();
    content_ = Node::create();
    if (!background_ || !root_ || !content_) return false;
    root_->setContentSize({width, height});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);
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
    auto* panels = DrawNode::create();
    content_->addChild(panels);
    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    content_->addChild(menu, 2);
    auto button = [&](Vec2 pos, Size size, const std::string& text, Color4F fill, std::function<void()> action, bool enabled = true) {
        auto* item = MenuItemSprite::create(face(size, text, enabled ? fill : muted, enabled),
            face(size, text, {0.27f, 0.44f, 0.55f, 1}, enabled), nullptr, [this, action = std::move(action)](Ref*) {
                if (refreshPending_) return;
                feedback_.clear();
                action();
                // Navigation may already be queued. Never remove menu items on their touch stack.
                scheduleRefresh();
            });
        item->setPosition(pos);
        item->setEnabled(enabled);
        menu->addChild(item);
    };

    auto& draft = drafts_[player_];
    label(*content_, "自选开局卡牌", {164, 779}, {272, 54}, 34, TextHAlignment::LEFT);
    label(*content_, "正在编辑：" + playerName(config_, player_), {552, 779}, {456, 50}, 24);
    if (drafts_.size() == 2) {
        const std::size_t other = 1 - player_;
        button({971, 779}, {288, 48}, "切换至 " + playerName(config_, other), normal, [this, other] {
            player_ = other;
            summaryPage_ = 0;
        });
    }
    const std::array<std::optional<CardPool>, 4> filters{std::nullopt, CardPool::BigFatFish, CardPool::SmallFatFish, CardPool::Shared};
    label(*content_, "卡池", {63, 704}, {70, 40}, 19);
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const auto pool = filters[i];
        button({156 + static_cast<float>(i) * 121, 704}, {113, 45}, pool ? toDisplayName(*pool) : "全部",
               pool == pool_ ? accent : normal, [this, pool] { pool_ = pool; page_ = 0; });
    }
    button({833, 704}, {164, 45}, "基础卡", !upgraded_ ? accent : normal, [this] { upgraded_ = false; page_ = 0; });
    button({1027, 704}, {186, 45}, "升级卡 (+)", upgraded_ ? accent : normal, [this] { upgraded_ = true; page_ = 0; });

    auto cards = registry_.listCards(upgraded_);
    if (pool_) std::erase_if(cards, [this](const CardDef* def) { return def->pool != *pool_; });
    const auto lastPage = cards.empty() ? 0 : (cards.size() - 1) / perPage;
    page_ = std::min(page_, lastPage);
    for (std::size_t slot = 0; slot < perPage && page_ * perPage + slot < cards.size(); ++slot) {
        const auto& def = *cards[page_ * perPage + slot];
        const float left = slot % 2 == 0 ? 24.0f : 584.0f;
        const float top = 658.0f - static_cast<float>(slot / 2) * 108.0f;
        panels->drawSolidRect({left, top - 100}, {left + 544, top}, {0.12f, 0.17f, 0.25f, 1});
        const auto count = std::count(draft.cards.begin(), draft.cards.end(), def.id);
        const std::string title = "[" + (def.isXCost ? "X" : std::to_string(def.cost)) + "费] [" + toDisplayName(def.rarity) + "] " + def.name;
        label(*content_, title, {left + 205, top - 22}, {386, 35}, 21, TextHAlignment::LEFT);
        label(*content_, "×" + std::to_string(count), {left + 430, top - 22}, {62, 34}, 20, TextHAlignment::RIGHT, {161, 230, 208});
        label(*content_, def.description, {left + 236, top - 66}, {448, 55}, 18, TextHAlignment::LEFT, {199, 214, 236});
        button({left + 506, top - 26}, {60, 40}, "+1", accent, [this, id = def.id] { adjust(id, true); });
        button({left + 506, top - 74}, {60, 40}, "−1", normal, [this, id = def.id] { adjust(id, false); }, count > 0);
    }
    button({383, 203}, {144, 42}, "上一页", normal, [this] { --page_; }, page_ > 0);
    label(*content_, "卡牌 " + std::to_string(page_ + 1) + " / " + std::to_string(lastPage + 1), {576, 203}, {214, 42}, 20);
    button({769, 203}, {144, 42}, "下一页", normal, [this] { ++page_; }, page_ < lastPage);

    // Keep every selected ID inspectable even when all 56 definitions are used.
    std::istringstream summary(formatDeckSummary(registry_, draft.cards, 4));
    std::vector<std::string> lines;
    for (std::string line; std::getline(summary, line);) lines.push_back(std::move(line));
    if (lines.empty()) lines.emplace_back("尚未选择卡牌");
    summaryPage_ = std::min(summaryPage_, lines.size() - 1);
    const auto total = "已选 " + std::to_string(draft.cards.size()) + " 张　｜　牌组摘要 " + std::to_string(summaryPage_ + 1) + " / " + std::to_string(lines.size());
    label(*content_, total, {253, 152}, {458, 36}, 19, TextHAlignment::LEFT, {157, 228, 214});
    label(*content_, feedback_.empty() ? "返回选角保留自选；空牌组返回后使用默认配置。" : feedback_, {803, 152}, {646, 36}, 18,
          TextHAlignment::RIGHT, feedback_.empty() ? Color3B{182, 202, 219} : Color3B{255, 189, 126});
    label(*content_, lines[summaryPage_], {480, 110}, {912, 44}, 19, TextHAlignment::LEFT);
    button({981, 110}, {74, 38}, "上段", normal, [this] { --summaryPage_; }, summaryPage_ > 0);
    button({1075, 110}, {74, 38}, "下段", normal, [this] { ++summaryPage_; }, summaryPage_ + 1 < lines.size());

    button({154, 47}, {250, 52}, "恢复标准 10 张", normal, [this] {
        drafts_[player_] = {starterDeck(config_.characters[player_]), config_.mode == BattleMode::Coop && config_.useTrialDeck};
        summaryPage_ = 0;
    });
    button({408, 47}, {216, 52}, "清空牌组", normal, [this] { drafts_[player_] = {{}, true}; summaryPage_ = 0; });
    button({696, 47}, {238, 52}, "返回选角", normal, [this] {
        scheduleRefresh([this] { return CharacterSelectScene::create(exportConfig(), sessions_); });
    });
    button({992, 47}, {262, 52}, "确认并开局", accent, [this] { confirm(); });
}

} // namespace spire
