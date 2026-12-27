#include "scenes/CharacterSelectScene.hpp"

#include "scenes/AudioManager.hpp"
#include "scenes/GameSessionScene.hpp"
#include "scenes/DeckBuilderScene.hpp"
#include "scenes/ModeSelectScene.hpp"
#include "scenes/PointerInput.hpp"
#include "scenes/ScreenSkin.hpp"

#include "2d/CCMenu.h"
#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"
#include "platform/Viewport.hpp"

#include <algorithm>
#include <random>
#include <string>

namespace spire {
namespace {
std::uint64_t newMapSeed() {
    static std::mt19937 rng{std::random_device{}()};
    return std::uniform_int_distribution<int>(10000000, 99999999)(rng);
}


using namespace cocos2d;

constexpr float kLogicalWidth = 1152.0f;
constexpr float kLogicalHeight = 819.0f;

Node* heroField(bool big, bool selected, bool compact, bool pressed) {
    const float h = compact ? 174.f : 370.f;
    const float slash = compact ? 176.f : 236.f;
    auto* art = DrawNode::create();
    art->setContentSize({504, h});
    skin::plate(*art, {252, h / 2}, {504, h}, 10,
                pressed ? Color4F{.06f, .24f, .58f, 1} : skin::panel);
    const Vec2 band[]{{0, 10}, {10, 0}, {slash * .46f, 0}, {slash, h}, {0, h}};
    const auto hue = big ? Color4F{.02f, .19f, 1, 1} : Color4F{.39f, .07f, .93f, 1};
    art->drawSolidPoly(band, 5, hue);
    art->drawSegment({slash * .46f + 10, 2}, {slash + 10, h - 2}, 1.5f, hue);
    art->drawSolidRect({0, h * .32f}, {slash * .73f, h * .32f + 4}, Color4F(skin::ink));
    art->drawSolidRect({0, h * .32f + 6}, {39, h * .32f + 8}, Color4F(skin::cyan));
    if (selected) art->drawSolidRect({10, 0}, {494, 4}, Color4F(skin::lime));
    return art;
}

MenuItem* heroCard(CharacterId id, const std::string& deck, bool selected, bool compact,
                   const ccMenuCallback& callback) {
    const bool big = id == CharacterId::BigFatFish;
    auto* item = MenuItemSprite::create(heroField(big, selected, compact, false),
                                       heroField(big, selected, compact, true), callback);
    const float h = item->getContentSize().height;
    const float x = compact ? 181.f : 247.f;
    const float nameY = h - (compact ? 34.f : 69.f);
    const float roleY = compact ? 105.f : 238.f;
    const float ruleY = compact ? 80.f : 151.f;
    auto* trim = skin::layer(*item);
    trim->drawSolidRect({x, ruleY}, {483, ruleY + 1}, skin::line);
    skin::caption(*item, toDisplayName(id), {x, nameY}, compact ? 28.f : 42.f, 142)
        ->setAnchorPoint({0, .5f});
    skin::plate(*trim, {448, nameY}, {70, 31}, 4, selected ? Color4F(skin::lime) : skin::line);
    skin::caption(*item, selected ? "已选" : "选择", {448, nameY}, 16, 62, selected ? skin::ink : skin::white);
    skin::body(*item, big ? "叠加算力，护盾反击" : "施加幻觉，引爆敌群", {x, roleY},
               compact ? 16.f : 21.f, {compact ? 150.f : 233.f, 36}, skin::white);
    const auto profile = characterProfile(id);
    skin::code(*item, "HP " + std::to_string(profile.maxHp) + "   EN " + std::to_string(profile.maxEnergy),
               compact ? Vec2{352, roleY} : Vec2{x, 192}, compact ? 18.f : 22.f);
    if (!compact) skin::code(*item, "STARTER DECK", {x, 123}, 16);
    skin::body(*item, deck, {x, compact ? 42.f : 74.f}, compact ? 16.f : 17.f, {484 - x, 76});

    // Crop the transparent staging area so both silhouettes share a baseline.
    const auto path = big ? "characters/big_fat_fish/idle.png" : "characters/small_fat_fish/skill.png";
    const Rect crop = big ? Rect{100, 36, 456, 560} : Rect{251, 153, 324, 443};
    if (auto* hero = Sprite::create(path, crop)) {
        hero->setAnchorPoint({.5f, 0});
        hero->setPosition(compact ? Vec2{86, 10} : Vec2{119, 40});
        hero->setScale((compact ? 156.f : 283.f) / crop.size.height);
        item->addChild(hero);
    }
    return item;
}

} // namespace

Scene* createOpeningScene(const DebugBattleConfig& config, const session::SessionFactory& sessions) {
    if (!sessions) return nullptr;
    auto session=sessions();
    if (!session) return nullptr;
    if(config.mode==BattleMode::Coop){
        std::array<session::PlayerSetupView, 2> players;
        const auto& registry = game::CardRegistry::official();
        for (std::size_t i = 0; i < players.size(); ++i) {
            players[i] = session::PlayerSetupView::forSeat(static_cast<game::ActorId>(i + 1),
                config.characters[i], config.startingDeck(i, registry));
        }
        session->submit(session->nextContext(1), session::StartCoopBattle{std::move(players), config.seed});
    }else{
        std::optional<std::vector<std::string>> deck;
        if (config.hasCustomDeck(0)) deck = config.customDecks.front();
        session->submit(session->nextContext(1),
            session::StartAdventure{config.characters.front(), config.seed, std::move(deck)});
    }
    return GameSessionScene::create(std::move(session), sessions);
}

CharacterSelectScene* CharacterSelectScene::create(BattleMode mode, session::SessionFactory sessions) {
    DebugBattleConfig config;
    config.mode = mode;
     if (mode != BattleMode::Coop) config.seed = newMapSeed();
    return create(std::move(config), std::move(sessions));
}

CharacterSelectScene* CharacterSelectScene::create(DebugBattleConfig config, session::SessionFactory sessions) {
    auto* scene = new (std::nothrow) CharacterSelectScene();
    if (scene && scene->initWithConfig(std::move(config), std::move(sessions))) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool CharacterSelectScene::initWithConfig(DebugBattleConfig config, session::SessionFactory sessions) {
    if (!Scene::init() || !sessions) {
        return false;
    }
    config_ = std::move(config);
    sessions_ = std::move(sessions);
    config_.normalizePlayerSlots();

    background_ = skin::backdrop();
    root_ = Node::create();
    content_ = Node::create();
    if (!background_ || !root_ || !content_) {
        return false;
    }
    root_->setContentSize({kLogicalWidth, kLogicalHeight});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);
    skin::traces(*root_);
    skin::heading(*root_, "02 // CHARACTER", "角色选择");
     const char* mode = config_.mode == BattleMode::Solo ? "1P   /   单人冒险"
                      : config_.mode == BattleMode::DebugSolo ? "调试模式   /   单人自由构筑"
                                                             : "调试模式   /   同机双人";
     skin::caption(*root_, mode, {1100, 726}, 22, 340, skin::cyan)->setAnchorPoint({1, .5f});
    root_->addChild(content_);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(platform::viewportChanged, [this](EventCustom*) { layout(); }),
        this);

    refresh();
    return true;
}

void CharacterSelectScene::onEnter() {
    Scene::onEnter();
    layout();
    audio::AudioManager::instance().playSceneBgm(audio::BgmScene::CharSelect);
}

void CharacterSelectScene::layout() {
    platform::layout(*root_, *background_);
}

void CharacterSelectScene::scheduleRefresh(std::function<Scene*()> nextScene) {
    if (refreshPending_) return;
    refreshPending_ = true;
    scheduleOnce([this, nextScene = std::move(nextScene)](float) {
        if (nextScene) {
            if (auto* next = nextScene()) { Director::getInstance()->replaceScene(next); return; }
        }
        refreshPending_ = false;
        refresh();
    }, 0.0f, "character_select_refresh");
}

void CharacterSelectScene::refresh() {
    content_->removeAllChildren();

    const bool coop = config_.mode == BattleMode::Coop;
    auto* menu = tapMenu();
    menu->setPosition(Vec2::ZERO);
    content_->addChild(menu);

    const auto& registry = game::CardRegistry::official();
    for (const auto id : {CharacterId::BigFatFish, CharacterId::SmallFatFish}) {
        const bool big = id == CharacterId::BigFatFish;
        const auto deck = game::formatDeckSummary(registry, game::starterDeck(id), 2);
        for (std::size_t player = 0; player < config_.characters.size(); ++player) {
            auto* item = heroCard(id, deck, config_.characters[player] == id, coop, [this, player, id](Ref*) {
                if (refreshPending_ || config_.characters[player] == id) return;
                config_.characters[player] = id;
                scheduleRefresh();
            });
            item->setPosition(coop ? Vec2{player == 0 ? 304.f : 848.f, big ? 533.f : 345.f}
                                   : Vec2{big ? 304.f : 848.f, 460});
            menu->addChild(item);
        }
    }
    if (coop) {
        skin::code(*content_, "P1 // PLAYER 01", {52, 649}, 19);
        skin::code(*content_, "P2 // PLAYER 02", {596, 649}, 19);
    }

    std::string status = "开局牌组：";
    for (std::size_t i = 0; i < config_.characters.size(); ++i) {
        if (i) status += "　｜　";
        status += "P" + std::to_string(i + 1) + " " + toDisplayName(config_.characters[i]);
        status += config_.hasCustomDeck(i) ? " · 自选 " + std::to_string(config_.customDecks[i].size()) + " 张"
                                          : config_.useTrialDeck ? " · 试玩 16 张" : " · 标准 10 张";
    }
     const bool debug = config_.isDebug();
     skin::caption(*content_, status, {52, debug ? 220.f : 183.f}, 19, debug ? 1048.f : 640.f, skin::cyan)
         ->setAnchorPoint({0, .5f});
    auto control = [&](const std::string& title, Vec2 center, Size size, const ccMenuCallback& cb, bool primary = false) {
        auto* item = skin::key(title, size, cb, primary);
        item->setPosition(center);
        menu->addChild(item);
    };
     if (debug) {
         control("自选开局卡牌", {206, 161}, {308, 48}, [this](Ref*) {
             scheduleRefresh([this] { return DeckBuilderScene::create(config_, sessions_); });
         });
         control("重置为标准 10 张", {946, 161}, {308, 48}, [this](Ref*) {
             if (refreshPending_) return;
             for (auto& deck : config_.customDecks) deck.clear();
             config_.useTrialDeck = false;
             scheduleRefresh();
         });
     }
    if (coop) {
        control(config_.useTrialDeck ? "默认：随机试玩 16 张" : "默认：标准初始 10 张", {576, 161}, {372, 48}, [this](Ref*) {
            if (refreshPending_) return;
            audio::AudioManager::instance().playSfx("click");
            config_.useTrialDeck = !config_.useTrialDeck;
            scheduleRefresh();
        });
    } else {
         const Vec2 mapPosition = debug ? Vec2{576, 161} : Vec2{914, 183};
         control("换一张地图  /  " + std::to_string(config_.seed), mapPosition, {372, 48}, [this](Ref*) {
            if (refreshPending_) return;
            audio::AudioManager::instance().playSfx("click");
            config_.seed = newMapSeed();
            scheduleRefresh();
        });
    }
     control(debug ? "返回调试菜单" : "返回模式选择", {146, 66}, {188, 54}, [this](Ref*) {
         scheduleRefresh([this] { return ModeSelectScene::create(sessions_, config_.isDebug()); });
     });
     control(coop ? "开始双人战斗" : "开始冒险", {958, 66}, {284, 54}, [this](Ref*) {
        scheduleRefresh([this] { return createOpeningScene(config_, sessions_); });
    }, true);
}

} // namespace spire
