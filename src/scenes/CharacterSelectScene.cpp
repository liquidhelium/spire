#include "scenes/CharacterSelectScene.hpp"

#include "scenes/AudioManager.hpp"
#include "scenes/GameSessionScene.hpp"
#include "scenes/DeckBuilderScene.hpp"
#include "scenes/ModeSelectScene.hpp"

#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCLayer.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

#include <algorithm>
#include <string>

namespace spire {
namespace {

using namespace cocos2d;

constexpr float kLogicalWidth = 1152.0f;
constexpr float kLogicalHeight = 819.0f;

Label* addLabel(Node& parent, const std::string& text, float size, Vec2 pos,
                Color3B color = {235, 239, 248}) {
    auto* label = Label::createWithSystemFont(text, "Microsoft YaHei", size);
    label->setPosition(pos);
    label->setTextColor(Color4B(color));
    label->setHorizontalAlignment(TextHAlignment::CENTER);
    parent.addChild(label);
    return label;
}

Node* makeButtonFace(Size size, Color4F fill, Color4F border,
                     const std::string& title, const std::string& subtitle) {
    auto* face = DrawNode::create();
    face->setContentSize(size);
    face->drawSolidRect({0.0f, 0.0f}, {size.width, size.height}, fill);
    face->drawRect({0.0f, 0.0f}, {size.width, size.height}, border);
    if (subtitle.empty()) {
        addLabel(*face, title, 22.0f, {size.width * 0.5f, size.height * 0.5f});
    } else {
        addLabel(*face, title, 26.0f, {size.width * 0.5f, size.height * 0.72f});
        addLabel(*face, subtitle, 16.0f, {size.width * 0.5f, size.height * 0.34f}, {190, 206, 230});
    }
    return face;
}

MenuItemSprite* makeRectButton(Size size, Color4F normalFill, Color4F selectedFill, Color4F border,
                               const std::string& title, const std::string& subtitle,
                               const ccMenuCallback& callback) {
    return MenuItemSprite::create(
        makeButtonFace(size, normalFill, border, title, subtitle),
        makeButtonFace(size, selectedFill, border, title, subtitle),
        nullptr,
        callback);
}

} // namespace

Scene* createOpeningScene(const DebugBattleConfig& config, const session::SessionFactory& sessions) {
    if (!sessions) return nullptr;
    auto session=sessions();
    if (!session) return nullptr;
    if(config.mode==BattleMode::Coop){
        std::array<session::PlayerSetupView,2> players;
        game::CardRegistry registry=game::CardRegistry::createOfficialRegistry();
        for(std::size_t i=0;i<players.size();++i){
            players[i].id=static_cast<game::ActorId>(i+1);
            players[i].name="P"+std::to_string(i+1)+" "+std::string(game::toDisplayName(config.characters[i]));
            players[i].character=config.characters[i];
            players[i].maxHp=game::characterMaxHp(config.characters[i]);
            players[i].deckIds=config.startingDeck(i,registry);
        }
        session->submit(session->nextContext(1),session::StartCoopBattle{players,config.seed});
    }else{
        std::optional<std::vector<std::string>> deck;
        if (config.hasCustomDeck(0)) deck = config.customDecks.front();
        session->submit(session->nextContext(1),
            session::StartAdventure{config.characters.front(), config.seed, std::move(deck), config.merchantPreset});
    }
    return GameSessionScene::create(std::move(session), sessions);
}

CharacterSelectScene* CharacterSelectScene::create(BattleMode mode, session::SessionFactory sessions) {
    DebugBattleConfig config;
    config.mode = mode;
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

    background_ = LayerColor::create({18, 22, 34, 255});
    root_ = Node::create();
    content_ = Node::create();
    if (!background_ || !root_ || !content_) {
        return false;
    }
    root_->setContentSize({kLogicalWidth, kLogicalHeight});
    root_->setAnchorPoint({0.5f, 0.5f});
    addChild(background_);
    addChild(root_);
    if (auto* art = Sprite::create("backgrounds/bg_char_select.png")) {
        const auto size = art->getContentSize();
        art->setScale(std::max(kLogicalWidth / size.width, kLogicalHeight / size.height));
        art->setPosition({kLogicalWidth / 2, kLogicalHeight / 2});
        root_->addChild(art, -2);
    }
    root_->addChild(LayerColor::create({5, 8, 16, 110}, kLogicalWidth, kLogicalHeight), -1);
    root_->addChild(content_);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }),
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
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(canvas.width / kLogicalWidth, canvas.height / kLogicalHeight);
    background_->setContentSize(canvas);
    root_->setScale(scale);
    root_->setPosition({canvas.width * 0.5f, canvas.height * 0.5f});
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

    const std::string modeLabel = config_.mode == BattleMode::Solo ? "模式：单人冒险 (1P)" : "模式：本地双人调试 (2P)";
    addLabel(*content_, "角色选择", 38.0f, {kLogicalWidth * 0.5f, 735.0f});
    addLabel(*content_, modeLabel, 20.0f, {kLogicalWidth * 0.5f, 688.0f}, {150, 214, 232});

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    content_->addChild(menu);

    static const auto registry = game::CardRegistry::createOfficialRegistry();
    auto addHeroCard = [&](CharacterId preset, float x, float y, bool isSelected, const ccMenuCallback& cb) {
        const Color4F fill = isSelected ? Color4F{0.20f, 0.34f, 0.54f, 1.0f} : Color4F{0.13f, 0.17f, 0.26f, 1.0f};
        const Color4F pressed = {0.26f, 0.42f, 0.65f, 1.0f};
        const Color4F border = isSelected ? Color4F{0.56f, 1.0f, 0.20f, 1.0f} : Color4F{0.38f, 0.45f, 0.60f, 1.0f};
        std::string title = toDisplayName(preset);
        if (isSelected) {
            title += " [已选]";
        }
        const auto deckText = game::formatDeckSummary(registry, game::starterDeck(preset), 2);
        std::string summary = preset == CharacterId::BigFatFish ? "叠加算力，护盾反击" : "施加幻觉，引爆敌群";
        summary += "  |  生命 " + std::to_string(characterMaxHp(preset)) + " / 能量 3\n" + deckText;
        auto* btn = makeRectButton({340.0f, 170.0f}, fill, pressed, border,
                                   title, summary, cb);
        btn->setPosition({x, y});
        menu->addChild(btn);
    };

    const auto hero = [&](std::size_t player, CharacterId id, float x, float y) {
        addHeroCard(id, x, y, config_.characters[player] == id, [this, player, id](Ref*) {
            if (refreshPending_) return;
            config_.characters[player] = id;
            scheduleRefresh();
        });
    };
    const bool coop = config_.mode == BattleMode::Coop;
    if (coop) {
        for (std::size_t i = 0; i < 2; ++i) {
            const float x = i == 0 ? 330.0f : 822.0f;
            addLabel(*content_, i == 0 ? "玩家 1 角色" : "玩家 2 角色", 20, {x, 628});
            hero(i, CharacterId::BigFatFish, x, 520);
            hero(i, CharacterId::SmallFatFish, x, 332);
        }
    } else {
        addLabel(*content_, "选择冒险角色", 22, {576, 615});
        hero(0, CharacterId::BigFatFish, 366, 495);
        hero(0, CharacterId::SmallFatFish, 786, 495);
    }

    std::string status = "开局牌组：";
    for (std::size_t i = 0; i < config_.characters.size(); ++i) {
        if (i) status += "　｜　";
        status += "P" + std::to_string(i + 1) + " " + toDisplayName(config_.characters[i]);
        status += config_.hasCustomDeck(i) ? " · 自选 " + std::to_string(config_.customDecks[i].size()) + " 张"
                                          : config_.useTrialDeck ? " · 试玩 16 张" : " · 标准 10 张";
    }
    addLabel(*content_, status, 19, {576, coop ? 219.0f : 287.0f}, {168, 224, 238});
    auto control = [&](const std::string& title, float x, float y, float width, Color4F fill, const ccMenuCallback& cb) {
        auto* item = makeRectButton({width, 54}, fill, {0.27f, 0.40f, 0.53f, 1}, {0.54f, 0.70f, 0.79f, 1}, title, "", cb);
        item->setPosition({x, y});
        menu->addChild(item);
    };
    const auto neutral = Color4F{0.18f, 0.22f, 0.32f, 1};
    const float editY = coop ? 158.0f : 220.0f;
    control("自选开局卡牌", coop ? 227.0f : 412.0f, editY, 286, {0.10f, 0.39f, 0.39f, 1}, [this](Ref*) {
        scheduleRefresh([this] { return DeckBuilderScene::create(config_, sessions_); });
    });
    if (coop) {
        control(config_.useTrialDeck ? "默认：随机试玩 16 张" : "默认：标准初始 10 张", 580, editY, 350, neutral, [this](Ref*) {
            if (refreshPending_) return;
            audio::AudioManager::instance().playSfx("click");
            config_.useTrialDeck = !config_.useTrialDeck;
            scheduleRefresh();
        });
    } else {
        const std::string presetLabel = config_.merchantPreset == game::MerchantPreset::DefaultDoubaoCenter
            ? "中央营火：豆包（默认）" : "中央营火：V7 随机";
        control(presetLabel, 576.0f, 152.0f, 290.0f, neutral, [this](Ref*) {
            if (refreshPending_) return;
            audio::AudioManager::instance().playSfx("click");
            config_.merchantPreset = config_.merchantPreset == game::MerchantPreset::DefaultDoubaoCenter
                ? game::MerchantPreset::LegacyV7RandomCenter
                : game::MerchantPreset::DefaultDoubaoCenter;
            scheduleRefresh();
        });
    }
    control("重置为标准 10 张", coop ? 921.0f : 736.0f, editY, 260, neutral, [this](Ref*) {
        if (refreshPending_) return;
        for (auto& deck : config_.customDecks) deck.clear();
        config_.useTrialDeck = false;
        scheduleRefresh();
    });
    control("返回", 396, 73, 240, neutral, [this](Ref*) {
        scheduleRefresh([this] { return ModeSelectScene::create(sessions_); });
    });
    control(coop ? "进入双人调试" : "开始冒险", 736, 73, 300, {0.18f, 0.44f, 0.28f, 1}, [this](Ref*) {
        scheduleRefresh([this] { return createOpeningScene(config_, sessions_); });
    });
}

} // namespace spire
