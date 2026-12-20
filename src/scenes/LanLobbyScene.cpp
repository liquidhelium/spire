#include "scenes/LanLobbyScene.hpp"

#include "scenes/AudioManager.hpp"
#include "scenes/GameSessionScene.hpp"
#include "scenes/ModeSelectScene.hpp"
#include "scenes/ScreenSkin.hpp"
#include "spire/net/Transport.hpp"

#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCLayer.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventKeyboard.h"
#include "base/CCEventListenerCustom.h"
#include "base/CCEventListenerKeyboard.h"
#include "base/CCEventListenerMouse.h"
#include "base/CCEventMouse.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace spire {
namespace {

using namespace cocos2d;

constexpr float kLogicalWidth = 1152.0f;
constexpr float kLogicalHeight = 819.0f;
const cocos2d::Color4B kGold{236, 206, 138, 255};

DrawNode* addChamferPanel(Node& parent, Rect rect, float cut, Color4F fill, Color4F border,
                          int zOrder = -2, Color4F topStripe = {0.0f, 0.0f, 0.0f, 0.0f},
                          Color4F bottomStripe = {0.0f, 0.0f, 0.0f, 0.0f}, float inset = 1.5f) {
    auto* draw = skin::layer(parent, zOrder);
    const Vec2 center{rect.getMidX(), rect.getMidY()};
    skin::plate(*draw, center, rect.size, cut, border);
    const Size innerSize{std::max(0.0f, rect.size.width - inset * 2.0f),
                         std::max(0.0f, rect.size.height - inset * 2.0f)};
    skin::plate(*draw, center, innerSize, std::max(0.0f, cut - 0.5f), fill);
    if (topStripe.a > 0.0f) {
        draw->drawSolidRect({rect.getMinX() + cut, rect.getMaxY() - 3.0f},
                            {rect.getMaxX() - cut, rect.getMaxY()}, topStripe);
    }
    if (bottomStripe.a > 0.0f) {
        draw->drawSolidRect({rect.getMinX() + cut, rect.getMinY()},
                            {rect.getMaxX() - cut, rect.getMinY() + 3.0f}, bottomStripe);
    }
    return draw;
}

Label* makeInputLabel(Node& parent, Vec2 center, Size box, float font, const char* fontName) {
    auto* label = Label::createWithSystemFont("", fontName, font * 2.0f);
    label->setScale(0.5f);
    label->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    label->setDimensions(box.width * 2.0f, box.height * 2.0f);
    label->setOverflow(Label::Overflow::SHRINK);
    label->setPosition(center);
    label->setTextColor(skin::white);
    parent.addChild(label, 4);
    return label;
}

std::string trimAscii(std::string_view sv) {
    std::size_t first = 0;
    while (first < sv.size() && std::isspace(static_cast<unsigned char>(sv[first]))) {
        ++first;
    }
    std::size_t last = sv.size();
    while (last > first && std::isspace(static_cast<unsigned char>(sv[last - 1]))) {
        --last;
    }
    return std::string(sv.substr(first, last - first));
}

bool parsePort(std::string_view text, std::uint16_t& outPort) {
    const std::string trimmed = trimAscii(text);
    if (trimmed.empty() || trimmed.size() > 5) {
        return false;
    }
    unsigned long value = 0;
    for (char ch : trimmed) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        value = value * 10ul + static_cast<unsigned long>(ch - '0');
    }
    if (value < 1ul || value > 65535ul) {
        return false;
    }
    outPort = static_cast<std::uint16_t>(value);
    return true;
}

std::string filterDigits(std::string_view raw, std::size_t maxLen) {
    std::string result;
    result.reserve(std::min(raw.size(), maxLen));
    for (char ch : raw) {
        if (ch >= '0' && ch <= '9') {
            result.push_back(ch);
            if (result.size() >= maxLen) {
                break;
            }
        }
    }
    return result;
}

std::string filterIpv4Chars(std::string_view raw, std::size_t maxLen) {
    std::string result;
    result.reserve(std::min(raw.size(), maxLen));
    for (char ch : raw) {
        if ((ch >= '0' && ch <= '9') || ch == '.') {
            result.push_back(ch);
            if (result.size() >= maxLen) {
                break;
            }
        }
    }
    return result;
}

void parseAddressAndPort(std::string_view raw, std::string& outIp, std::string& outPort) {
    const std::string trimmed = trimAscii(raw);
    const std::size_t colonPos = trimmed.find(':');
    if (colonPos != std::string::npos) {
        const std::string ipPart = filterIpv4Chars(trimmed.substr(0, colonPos), 45);
        const std::string portPart = filterDigits(trimmed.substr(colonPos + 1), 5);
        if (!ipPart.empty()) {
            outIp = ipPart;
        }
        std::uint16_t parsed = 0;
        if (parsePort(portPart, parsed)) {
            outPort = std::to_string(parsed);
        }
        return;
    }
    const std::string ipOnly = filterIpv4Chars(trimmed, 45);
    if (!ipOnly.empty()) {
        outIp = ipOnly;
    }
}

std::string readClipboardText() {
#ifdef _WIN32
    if (!OpenClipboard(nullptr)) {
        return {};
    }
    std::string result;
    if (HANDLE handle = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* wstr = static_cast<const wchar_t*>(GlobalLock(handle))) {
            const int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
            if (needed > 1) {
                result.resize(static_cast<std::size_t>(needed - 1));
                WideCharToMultiByte(CP_UTF8, 0, wstr, -1, result.data(), needed, nullptr, nullptr);
            }
            GlobalUnlock(handle);
        }
    } else if (HANDLE ansiHandle = GetClipboardData(CF_TEXT)) {
        if (const auto* cstr = static_cast<const char*>(GlobalLock(ansiHandle))) {
            result = cstr;
            GlobalUnlock(ansiHandle);
        }
    }
    CloseClipboard();
    return trimAscii(result);
#else
    return {};
#endif
}

bool writeClipboardText(const std::string& utf8) {
#ifdef _WIN32
    if (utf8.empty()) {
        return false;
    }
    const int wideLen = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    if (wideLen <= 0) {
        return false;
    }
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(wideLen) * sizeof(wchar_t));
    if (!mem) {
        return false;
    }
    auto* dst = static_cast<wchar_t*>(GlobalLock(mem));
    if (!dst) {
        GlobalFree(mem);
        return false;
    }
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, dst, wideLen);
    GlobalUnlock(mem);

    if (!OpenClipboard(nullptr)) {
        GlobalFree(mem);
        return false;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, mem)) {
        CloseClipboard();
        GlobalFree(mem);
        return false;
    }
    CloseClipboard();
    return true;
#else
    (void)utf8;
    return false;
#endif
}

Sprite* createCharacterPortrait(game::CharacterId character) {
    const char* primary = character == game::CharacterId::BigFatFish
        ? "characters/big_fat_fish/idle.png"
        : "characters/small_fat_fish/idle.png";
    if (auto* sprite = Sprite::create(primary)) {
        return sprite;
    }
    const char* fallback = character == game::CharacterId::BigFatFish
        ? "characters/da_fei_yu/idle.png"
        : "characters/xiao_fei_yu/idle.png";
    return Sprite::create(fallback);
}

std::optional<char> keyCodeToDigit(EventKeyboard::KeyCode key) {
    switch (key) {
    case EventKeyboard::KeyCode::KEY_0:
    case EventKeyboard::KeyCode::KEY_KP_INSERT:
        return '0';
    case EventKeyboard::KeyCode::KEY_1:
    case EventKeyboard::KeyCode::KEY_KP_END:
        return '1';
    case EventKeyboard::KeyCode::KEY_2:
    case EventKeyboard::KeyCode::KEY_KP_DOWN:
        return '2';
    case EventKeyboard::KeyCode::KEY_3:
    case EventKeyboard::KeyCode::KEY_KP_PG_DOWN:
        return '3';
    case EventKeyboard::KeyCode::KEY_4:
    case EventKeyboard::KeyCode::KEY_KP_LEFT:
        return '4';
    case EventKeyboard::KeyCode::KEY_5:
    case EventKeyboard::KeyCode::KEY_KP_FIVE:
        return '5';
    case EventKeyboard::KeyCode::KEY_6:
    case EventKeyboard::KeyCode::KEY_KP_RIGHT:
        return '6';
    case EventKeyboard::KeyCode::KEY_7:
    case EventKeyboard::KeyCode::KEY_KP_HOME:
        return '7';
    case EventKeyboard::KeyCode::KEY_8:
    case EventKeyboard::KeyCode::KEY_KP_UP:
        return '8';
    case EventKeyboard::KeyCode::KEY_9:
    case EventKeyboard::KeyCode::KEY_KP_PG_UP:
        return '9';
    default:
        return std::nullopt;
    }
}

} // namespace

LanLobbyScene* LanLobbyScene::create(session::SessionFactory sessions,
                                     std::shared_ptr<net::LanRoomController> controller) {
    auto* scene = new (std::nothrow) LanLobbyScene();
    if (scene && scene->initWithController(std::move(sessions), std::move(controller))) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool LanLobbyScene::initWithController(session::SessionFactory sessions,
                                         std::shared_ptr<net::LanRoomController> controller) {
    if (!Scene::init() || !sessions) {
        return false;
    }
    sessions_ = std::move(sessions);
    controller_ = controller ? std::move(controller) : net::createDefaultLanController();
    if (!controller_) {
        return false;
    }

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
    root_->addChild(content_, 0);

    toastLabel_ = Label::createWithSystemFont("", "Microsoft YaHei", 32.0f);
    toastLabel_->setScale(0.5f);
    toastLabel_->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    toastLabel_->setDimensions(1020.0f * 2.0f, 28.0f * 2.0f);
    toastLabel_->setOverflow(Label::Overflow::SHRINK);
    toastLabel_->setPosition({kLogicalWidth * 0.5f, 101.0f});
    toastLabel_->setTextColor(skin::lime);
    toastLabel_->setVisible(false);
    root_->addChild(toastLabel_, 10);

    auto* mouseListener = EventListenerMouse::create();
    mouseListener->onMouseDown = [this](EventMouse* event) {
        if (event->getMouseButton() != EventMouse::MouseButton::BUTTON_LEFT) {
            return;
        }
        if (!controller_ || controller_->phase() != net::LanRoomPhase::Idle) {
            return;
        }
        const Vec2 local = root_->convertToNodeSpace(event->getLocationInView());
        InputField nextFocus = InputField::None;
        if (hostPortRect_.containsPoint(local)) {
            nextFocus = InputField::HostPort;
        } else if (joinIpRect_.containsPoint(local)) {
            nextFocus = InputField::JoinIp;
        } else if (joinPortRect_.containsPoint(local)) {
            nextFocus = InputField::JoinPort;
        }
        if (nextFocus != focusedField_) {
            focusedField_ = nextFocus;
            if (focusedField_ != InputField::None) {
                audio::AudioManager::instance().playSfx("click");
            }
            updateInputVisuals();
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouseListener, this);

    auto* keyboard = EventListenerKeyboard::create();
    keyboard->onKeyPressed = [this](EventKeyboard::KeyCode key, Event*) {
        if (key == EventKeyboard::KeyCode::KEY_CTRL ||
            key == EventKeyboard::KeyCode::KEY_RIGHT_CTRL) {
            ctrlDown_ = true;
            return;
        }
        if (!controller_ || controller_->phase() != net::LanRoomPhase::Idle) {
            return;
        }

        if (ctrlDown_ && (key == EventKeyboard::KeyCode::KEY_V ||
                          key == EventKeyboard::KeyCode::KEY_CAPITAL_V)) {
            handlePasteShortcut();
            return;
        }

        if (key == EventKeyboard::KeyCode::KEY_TAB) {
            switch (focusedField_) {
            case InputField::None:
                focusedField_ = InputField::HostPort;
                break;
            case InputField::HostPort:
                focusedField_ = InputField::JoinIp;
                break;
            case InputField::JoinIp:
                focusedField_ = InputField::JoinPort;
                break;
            case InputField::JoinPort:
                focusedField_ = InputField::HostPort;
                break;
            }
            audio::AudioManager::instance().playSfx("click");
            updateInputVisuals();
            return;
        }

        if (key == EventKeyboard::KeyCode::KEY_ESCAPE) {
            if (focusedField_ != InputField::None) {
                focusedField_ = InputField::None;
                updateInputVisuals();
            }
            return;
        }

        if (key == EventKeyboard::KeyCode::KEY_RETURN ||
            key == EventKeyboard::KeyCode::KEY_ENTER ||
            key == EventKeyboard::KeyCode::KEY_KP_ENTER) {
            if (focusedField_ == InputField::HostPort) {
                tryHostRoom();
            } else if (focusedField_ == InputField::JoinIp ||
                       focusedField_ == InputField::JoinPort) {
                tryJoinRoom();
            }
            return;
        }

        if (focusedField_ == InputField::None) {
            return;
        }

        std::string* target = nullptr;
        std::size_t maxLen = 5;
        bool allowDot = false;
        if (focusedField_ == InputField::HostPort) {
            target = &hostPortInput_;
        } else if (focusedField_ == InputField::JoinIp) {
            target = &joinIpInput_;
            maxLen = 45;
            allowDot = true;
        } else if (focusedField_ == InputField::JoinPort) {
            target = &joinPortInput_;
        }
        if (!target) {
            return;
        }

        if (key == EventKeyboard::KeyCode::KEY_BACKSPACE) {
            if (!target->empty()) {
                target->pop_back();
                updateInputVisuals();
            }
            return;
        }

        if (allowDot && (key == EventKeyboard::KeyCode::KEY_PERIOD ||
                         key == EventKeyboard::KeyCode::KEY_KP_DELETE)) {
            if (target->size() < maxLen) {
                target->push_back('.');
                updateInputVisuals();
            }
            return;
        }

        if (const auto digit = keyCodeToDigit(key)) {
            if (target->size() < maxLen) {
                target->push_back(*digit);
                updateInputVisuals();
            }
        }
    };
    keyboard->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
        if (key == EventKeyboard::KeyCode::KEY_CTRL ||
            key == EventKeyboard::KeyCode::KEY_RIGHT_CTRL) {
            ctrlDown_ = false;
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard, this);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(
        EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) { layout(); }),
        this);

    scheduleUpdate();
    refresh();
    return true;
}

void LanLobbyScene::onEnter() {
    Scene::onEnter();
    layout();
}

void LanLobbyScene::onExit() {
    // Do NOT call controller_->leaveRoom() here so an active TCP battle session
    // transfers cleanly to GameSessionScene.
    unscheduleUpdate();
    Scene::onExit();
}

void LanLobbyScene::layout() {
    const Size canvas = Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale = std::min(canvas.width / kLogicalWidth, canvas.height / kLogicalHeight);
    background_->setContentSize(canvas);
    root_->setScale(scale);
    root_->setPosition({canvas.width * 0.5f, canvas.height * 0.5f});
}

void LanLobbyScene::update(float dt) {
    if (!controller_) {
        return;
    }

    controller_->poll(dt);

    if (toastRemaining_ > 0.0f) {
        toastRemaining_ -= dt;
        if (toastRemaining_ <= 0.0f) {
            toastRemaining_ = 0.0f;
            toastText_.clear();
            if (toastLabel_) {
                toastLabel_->setVisible(false);
            }
        }
    }

    if (!transitioningToBattle_ && controller_->hasReadyBattleSession()) {
        if (auto* next = GameSessionScene::createForLan(controller_, sessions_)) {
            transitioningToBattle_ = true;
            Director::getInstance()->replaceScene(next);
            return;
        }
    }

    const net::LanLobbyView current = controller_->view();
    const ViewSignature sig = makeSignature(current);
    if (!lastViewSig_ || *lastViewSig_ != sig) {
        refresh();
    }
}

LanLobbyScene::ViewSignature LanLobbyScene::makeSignature(const net::LanLobbyView& view) {
    ViewSignature sig;
    sig.role = view.role;
    sig.phase = view.phase;
    sig.localSeatId = view.localSeatId;
    sig.port = view.port;
    sig.selectedHostAddressIndex = view.selectedHostAddressIndex;
    sig.primaryHostAddress = view.primaryHostAddress;
    sig.connectedHostIp = view.connectedHostIp;
    sig.roomRevision = view.roomRevision;
    sig.statusText = view.statusText;
    sig.lastError = view.lastError;
    sig.disconnected = view.disconnected;
    sig.disconnectReason = view.disconnectReason;
    sig.canSelectCharacter = view.canSelectCharacter;
    sig.canToggleReady = view.canToggleReady;
    sig.canStartBattle = view.canStartBattle;
    for (std::size_t i = 0; i < 2; ++i) {
        sig.seats[i].occupied = view.seats[i].occupied;
        sig.seats[i].connected = view.seats[i].connected;
        sig.seats[i].playerName = view.seats[i].playerName;
        sig.seats[i].character = view.seats[i].character;
        sig.seats[i].ready = view.seats[i].ready;
    }
    return sig;
}

void LanLobbyScene::updateInputVisuals() {
    auto updateBox = [](DrawNode* box, Label* label, const Rect& rect,
                        const std::string& value, const std::string& placeholder, bool focused) {
        if (!box || !label) {
            return;
        }
        box->clear();
        const Vec2 center{rect.getMidX(), rect.getMidY()};
        const Color4F border = focused ? Color4F(skin::cyan) : skin::line;
        const Color4F fill = focused ? Color4F{0.05f, 0.14f, 0.34f, 1.0f} : Color4F{0.02f, 0.03f, 0.15f, 1.0f};
        skin::plate(*box, center, rect.size, 6.0f, border);
        skin::plate(*box, center, {rect.size.width - 3.0f, rect.size.height - 3.0f}, 5.5f, fill);
        if (focused) {
            box->drawSolidRect({rect.getMinX() + 6.0f, rect.getMinY()},
                               {rect.getMaxX() - 6.0f, rect.getMinY() + 2.5f}, Color4F(skin::lime));
        }

        if (value.empty() && !focused && !placeholder.empty()) {
            label->setString(placeholder);
            label->setTextColor(Color4B{120, 132, 178, 255});
        } else {
            label->setString(focused ? (value + "_") : value);
            label->setTextColor(skin::white);
        }
    };

    updateBox(hostPortBox_, hostPortLabel_, hostPortRect_, hostPortInput_, "24680",
              focusedField_ == InputField::HostPort);
    updateBox(joinIpBox_, joinIpLabel_, joinIpRect_, joinIpInput_, "例如 192.168.1.23",
              focusedField_ == InputField::JoinIp);
    updateBox(joinPortBox_, joinPortLabel_, joinPortRect_, joinPortInput_, "24680",
              focusedField_ == InputField::JoinPort);
}

void LanLobbyScene::tryHostRoom() {
    std::uint16_t port = 0;
    if (!parsePort(hostPortInput_, port)) {
        localValidationError_ = "房主端口无效，请输入 1 ~ 65535 之间的整数。";
        audio::AudioManager::instance().playSfx("reject");
        refresh();
        return;
    }
    localValidationError_.clear();
    audio::AudioManager::instance().playSfx("confirm");
    controller_->hostRoom(port, "房主");
    refresh();
}

void LanLobbyScene::tryJoinRoom() {
    std::uint16_t port = 0;
    if (!parsePort(joinPortInput_, port)) {
        localValidationError_ = "连接端口无效，请输入 1 ~ 65535 之间的整数。";
        audio::AudioManager::instance().playSfx("reject");
        refresh();
        return;
    }
    const std::string ip = trimAscii(joinIpInput_);
    if (ip.empty()) {
        localValidationError_ = "请输入房主 IPv4 地址（或点击“填入本机 127.0.0.1”进行本机双开测试）。";
        audio::AudioManager::instance().playSfx("reject");
        refresh();
        return;
    }
    localValidationError_.clear();
    audio::AudioManager::instance().playSfx("confirm");
    controller_->joinRoom(ip, port, "访客", true);
    refresh();
}

void LanLobbyScene::handlePasteShortcut() {
    const std::string clip = readClipboardText();
    if (clip.empty()) {
        return;
    }
    if (focusedField_ == InputField::JoinIp) {
        parseAddressAndPort(clip, joinIpInput_, joinPortInput_);
        audio::AudioManager::instance().playSfx("click");
        updateInputVisuals();
    } else if (focusedField_ == InputField::JoinPort) {
        const std::string digits = filterDigits(clip, 5);
        if (!digits.empty()) {
            joinPortInput_ = digits;
            audio::AudioManager::instance().playSfx("click");
            updateInputVisuals();
        }
    } else if (focusedField_ == InputField::HostPort) {
        const std::string digits = filterDigits(clip, 5);
        if (!digits.empty()) {
            hostPortInput_ = digits;
            audio::AudioManager::instance().playSfx("click");
            updateInputVisuals();
        }
    }
}

void LanLobbyScene::refresh() {
    content_->removeAllChildren();
    hostPortBox_ = nullptr;
    joinIpBox_ = nullptr;
    joinPortBox_ = nullptr;
    hostPortLabel_ = nullptr;
    joinIpLabel_ = nullptr;
    joinPortLabel_ = nullptr;

    const net::LanLobbyView view = controller_->view();
    lastViewSig_ = makeSignature(view);

    auto* menu = Menu::create();
    menu->setPosition(Vec2::ZERO);
    content_->addChild(menu, 3);

    auto addKey = [&](const std::string& title, Vec2 center, Size size,
                      const ccMenuCallback& cb, bool primary = false, bool enabled = true) {
        auto* item = skin::key(title, size, cb, primary, enabled);
        item->setPosition(center);
        menu->addChild(item);
        return item;
    };

    if (view.phase == net::LanRoomPhase::Idle) {
        skin::heading(*content_, "03 // LAN CO-OP", "局域网双人合作");
        skin::caption(*content_, "TCP 联机   /   房主 P1 · 访客 P2",
                      {1100.0f, 726.0f}, 22.0f, 340.0f, skin::cyan)
            ->setAnchorPoint({1.0f, 0.5f});

        // Left Card: Create Room (Host P1), x = 52..556, y = 190..648
        const Rect leftCard{52.0f, 190.0f, 504.0f, 458.0f};
        addChamferPanel(*content_, leftCard, 10.0f, skin::panel, skin::line, -2, Color4F(skin::cyan));
        auto* leftRule = skin::layer(*content_, -1);
        leftRule->drawSolidRect({76.0f, 562.0f}, {532.0f, 563.0f}, skin::line);

        skin::code(*content_, "HOST // PLAYER 01", {76.0f, 620.0f}, 15.0f, skin::cyan);
        skin::caption(*content_, "创建房间 · 房主 P1", {76.0f, 588.0f}, 28.0f, 456.0f, skin::white)
            ->setAnchorPoint({0.0f, 0.5f});

        const auto localIfaces = net::detectLocalNetworkInterfaces();
        skin::body(*content_, "本机局域网网卡（优先物理网卡）：", {76.0f, 540.0f},
                   15.0f, {456.0f, 24.0f}, skin::muted);
        if (localIfaces.empty()) {
            skin::body(*content_, "未检测到局域网网卡（仅本机回环可用）", {76.0f, 508.0f},
                       15.0f, {456.0f, 24.0f}, kGold);
        } else {
            const std::size_t maxShown = std::min<std::size_t>(localIfaces.size(), 3);
            for (std::size_t i = 0; i < maxShown; ++i) {
                const auto& iface = localIfaces[i];
                const std::string tag = iface.isVirtual ? "[虚拟] " : (iface.isPhysicalLan ? "[物理] " : "[网卡] ");
                const std::string lineText = tag + iface.name + " · " + iface.ipv4;
                skin::body(*content_, lineText, {76.0f, 514.0f - static_cast<float>(i) * 24.0f},
                           14.5f, {456.0f, 22.0f}, iface.isVirtual ? kGold : skin::cyan);
            }
        }

        skin::body(*content_, "监听端口（默认 24680）：", {76.0f, 432.0f},
                   15.5f, {456.0f, 24.0f}, skin::white);
        hostPortRect_ = {164.0f, 368.0f, 280.0f, 46.0f};
        hostPortBox_ = skin::layer(*content_, -1);
        hostPortLabel_ = makeInputLabel(*content_, {304.0f, 391.0f}, hostPortRect_.size, 22.0f, "Consolas");

        skin::caption(*content_, "创建后将显示可复制的房主地址，发给访客即可加入",
                      {304.0f, 340.0f}, 14.0f, 456.0f, skin::muted);

        addKey("创建房间", {304.0f, 244.0f}, {260.0f, 54.0f},
               [this](Ref*) { tryHostRoom(); }, true);

        // Right Card: Join Room (Guest P2), x = 596..1100, y = 190..648
        const Rect rightCard{596.0f, 190.0f, 504.0f, 458.0f};
        addChamferPanel(*content_, rightCard, 10.0f, skin::panel, skin::line, -2, Color4F(skin::lime));
        auto* rightRule = skin::layer(*content_, -1);
        rightRule->drawSolidRect({620.0f, 562.0f}, {1076.0f, 563.0f}, skin::line);

        skin::code(*content_, "GUEST // PLAYER 02", {620.0f, 620.0f}, 15.0f, skin::lime);
        skin::caption(*content_, "加入房间 · 访客 P2", {620.0f, 588.0f}, 28.0f, 456.0f, skin::white)
            ->setAnchorPoint({0.0f, 0.5f});

        skin::body(*content_, "房主 IPv4 地址：", {620.0f, 540.0f},
                   15.5f, {456.0f, 24.0f}, skin::white);
        joinIpRect_ = {658.0f, 478.0f, 380.0f, 46.0f};
        joinIpBox_ = skin::layer(*content_, -1);
        joinIpLabel_ = makeInputLabel(*content_, {848.0f, 501.0f}, joinIpRect_.size, 21.0f, "Microsoft YaHei");

        addKey("填入本机 127.0.0.1", {750.0f, 444.0f}, {184.0f, 34.0f}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("click");
            joinIpInput_ = "127.0.0.1";
            focusedField_ = InputField::JoinIp;
            updateInputVisuals();
        });
        addKey("粘贴地址", {946.0f, 444.0f}, {184.0f, 34.0f}, [this](Ref*) {
            const std::string clip = readClipboardText();
            if (clip.empty()) {
                audio::AudioManager::instance().playSfx("reject");
                return;
            }
            audio::AudioManager::instance().playSfx("click");
            parseAddressAndPort(clip, joinIpInput_, joinPortInput_);
            focusedField_ = InputField::JoinIp;
            updateInputVisuals();
        });

        skin::body(*content_, "房主端口：", {658.0f, 386.0f}, 16.0f, {120.0f, 28.0f}, skin::white);
        joinPortRect_ = {788.0f, 364.0f, 250.0f, 44.0f};
        joinPortBox_ = skin::layer(*content_, -1);
        joinPortLabel_ = makeInputLabel(*content_, {913.0f, 386.0f}, joinPortRect_.size, 21.0f, "Consolas");

        skin::caption(*content_, "双机实测请填房主局域网 IPv4（勿填 127.0.0.1 / 0.0.0.0）",
                      {848.0f, 336.0f}, 14.0f, 456.0f, skin::cyan);

        addKey("加入房间", {848.0f, 244.0f}, {260.0f, 54.0f},
               [this](Ref*) { tryJoinRoom(); }, true);

        updateInputVisuals();

        // Error / Disconnect banner, x = 52..1100, y = 114..168
        std::string bannerMsg = localValidationError_;
        if (bannerMsg.empty() && !view.lastError.empty()) {
            bannerMsg = view.lastError;
        } else if (bannerMsg.empty() && view.disconnected) {
            bannerMsg = view.disconnectReason.empty() ? "连接已断开。" : view.disconnectReason;
        }
        if (!bannerMsg.empty()) {
            addChamferPanel(*content_, {52.0f, 114.0f, 1048.0f, 54.0f}, 6.0f,
                            {0.22f, 0.04f, 0.12f, 0.94f}, Color4F(skin::alert),
                            -2, Color4F(skin::alert));
            skin::body(*content_, bannerMsg, {74.0f, 141.0f}, 16.0f, {870.0f, 38.0f}, skin::alert);
            addKey("清除提示", {1024.0f, 141.0f}, {116.0f, 36.0f}, [this](Ref*) {
                audio::AudioManager::instance().playSfx("click");
                localValidationError_.clear();
                controller_->clearDisconnectNotice();
                refresh();
            });
        }

        addKey("返回模式选择", {157.0f, 66.0f}, {210.0f, 54.0f}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("back");
            controller_->leaveRoom();
            if (auto* next = ModeSelectScene::create(sessions_)) {
                Director::getInstance()->replaceScene(next);
            }
        });
        return;
    }

    if (view.phase == net::LanRoomPhase::Connecting) {
        skin::heading(*content_, "03 // LAN CONNECTING", "正在连接房间");
        skin::caption(*content_, "TCP HANDSHAKE", {1100.0f, 726.0f}, 22.0f, 340.0f, skin::cyan)
            ->setAnchorPoint({1.0f, 0.5f});

        addChamferPanel(*content_, {236.0f, 248.0f, 680.0f, 320.0f}, 12.0f,
                        skin::panel, Color4F(skin::cyan), -2, Color4F(skin::cyan));
        skin::code(*content_, "CONNECTING // TCP", {272.0f, 516.0f}, 16.0f, skin::cyan);
        skin::caption(*content_, "正在连接", {576.0f, 468.0f}, 22.0f, 600.0f, skin::muted);

        const std::string targetAddr = view.connectedHostIp + ":" + std::to_string(view.port);
        auto* addrLbl = skin::code(*content_, targetAddr, {576.0f, 426.0f}, 28.0f, skin::lime);
        addrLbl->setAnchorPoint({0.5f, 0.5f});

        skin::caption(*content_,
                      view.statusText.empty() ? "正在等待房主响应握手" : view.statusText,
                      {576.0f, 382.0f}, 18.0f, 600.0f, skin::white);
        if (!view.lastError.empty()) {
            skin::caption(*content_, view.lastError, {576.0f, 344.0f}, 16.0f, 600.0f, skin::alert);
        }

        addKey("取消连接", {576.0f, 294.0f}, {220.0f, 48.0f}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("back");
            controller_->leaveRoom();
            refresh();
        });
        return;
    }

    // Hosting / Lobby (or InBattle/Result fallback view while transitioning)
    const bool isHostView = (view.role == net::LanRole::Host);
    skin::heading(*content_, "03 // LAN ROOM", "联机准备大厅");

    std::string roleBadge;
    if (isHostView) {
        if (view.canStartBattle) {
            roleBadge = "房主 P1 · 双方就绪可开战";
        } else if (view.seats[1].connected) {
            roleBadge = "房主 P1 · 访客已加入";
        } else {
            roleBadge = "房主 P1 · 等待访客加入";
        }
    } else {
        roleBadge = "访客 P2 · 已加入房间";
    }
    skin::caption(*content_, roleBadge, {1100.0f, 726.0f}, 22.0f, 420.0f,
                  view.canStartBattle ? skin::lime : skin::cyan)
        ->setAnchorPoint({1.0f, 0.5f});

    if (isHostView) {
        const auto showCopyToast = [this](const std::string& labelText, const std::string& addr) {
            if (writeClipboardText(addr)) {
                audio::AudioManager::instance().playSfx("confirm");
                toastText_ = "已复制 " + labelText + "：" + addr;
            } else {
                audio::AudioManager::instance().playSfx("reject");
                toastText_ = "复制失败，请手动记录：" + addr;
            }
            toastRemaining_ = 2.6f;
            if (toastLabel_) {
                toastLabel_->setString(toastText_);
                toastLabel_->setVisible(true);
            }
        };

        // Host address bar: x = 52..1100, y = 516..660 (h = 144)
        addChamferPanel(*content_, {52.0f, 516.0f, 1048.0f, 144.0f}, 8.0f,
                        skin::panel, skin::line, -2, Color4F(skin::cyan));

        const std::string addrText = view.primaryHostAddress.empty()
            ? ("127.0.0.1:" + std::to_string(view.port))
            : view.primaryHostAddress;
        std::string selectedName = "本机回环";
        if (view.selectedHostAddressIndex < view.hostInterfaces.size()) {
            const auto& sel = view.hostInterfaces[view.selectedHostAddressIndex];
            selectedName = (sel.isVirtual ? "[虚拟] " : (sel.isPhysicalLan ? "[物理] " : "[网卡] ")) + sel.name;
        }
        skin::code(*content_, "HOST ADDRESS", {74.0f, 632.0f}, 14.0f, skin::cyan);
        skin::body(*content_, "当前默认（" + selectedName + "）：" + addrText,
                   {196.0f, 632.0f}, 16.0f, {704.0f, 28.0f}, skin::white);
        addKey("复制当前地址", {1000.0f, 632.0f}, {164.0f, 34.0f},
               [showCopyToast, selectedName, addrText](Ref*) {
                   showCopyToast(selectedName, addrText);
               }, true);

        if (!view.hostInterfaces.empty()) {
            const std::size_t maxCards = std::min<std::size_t>(view.hostInterfaces.size(), 4);
            for (std::size_t idx = 0; idx < maxCards; ++idx) {
                const auto& iface = view.hostInterfaces[idx];
                const bool selected = (idx == view.selectedHostAddressIndex);
                const std::string itemAddr = iface.ipv4 + ":" + std::to_string(view.port);
                const float colX = (idx % 2 == 0) ? 72.0f : 580.0f;
                const float rowY = (idx / 2 == 0) ? 568.0f : 524.0f;
                const Rect chipRect{colX, rowY, 500.0f, 38.0f};
                addChamferPanel(*content_, chipRect, 5.0f,
                                selected ? Color4F{0.05f, 0.16f, 0.36f, 0.98f} : Color4F{0.02f, 0.03f, 0.14f, 0.92f},
                                selected ? Color4F(skin::cyan) : skin::line, -1);

                const std::string tag = iface.isVirtual ? "[虚拟] " : (iface.isPhysicalLan ? "[物理] " : "[网卡] ");
                skin::body(*content_, tag + iface.name + " · " + itemAddr,
                           {colX + 12.0f, rowY + 19.0f}, 13.5f, {316.0f, 26.0f},
                           iface.isVirtual ? kGold : skin::cyan);

                addKey(selected ? "默认中" : "设为默认", {colX + 378.0f, rowY + 19.0f}, {82.0f, 28.0f},
                       [this, idx](Ref*) {
                           audio::AudioManager::instance().playSfx("select");
                           controller_->selectHostAddress(idx);
                           refresh();
                       }, selected, !selected);

                addKey("复制", {colX + 459.0f, rowY + 19.0f}, {66.0f, 28.0f},
                       [showCopyToast, name = iface.name, itemAddr](Ref*) {
                           showCopyToast(name, itemAddr);
                       });
            }
        }
    } else {
        // Guest connected bar: x = 52..1100, y = 592..660 (h = 68)
        addChamferPanel(*content_, {52.0f, 592.0f, 1048.0f, 68.0f}, 8.0f,
                        skin::panel, Color4F(skin::cyan), -2, Color4F(skin::cyan));
        skin::code(*content_, "CONNECTED // HOST", {76.0f, 626.0f}, 16.0f, skin::cyan);
        skin::caption(*content_, "已连接房主：" + view.connectedHostIp + ":" + std::to_string(view.port),
                      {576.0f, 626.0f}, 22.0f, 620.0f, skin::lime);
    }

    // Two Seat Cards side-by-side: x = 52..556 and x = 596..1100
    const float seatHeight = isHostView ? 302.0f : 376.0f;
    const std::array<Rect, 2> seatRects = {
        Rect{52.0f, 198.0f, 504.0f, seatHeight},
        Rect{596.0f, 198.0f, 504.0f, seatHeight},
    };
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& seat = view.seats[i];
        const Rect& card = seatRects[i];
        const Vec2 origin = card.origin;
        const float h = card.size.height;
        const float slash = isHostView ? 204.0f : 236.0f;
        const bool isLocal = (seat.seatId != 0 && seat.seatId == view.localSeatId);

        const Color4F border = isLocal ? Color4F(skin::cyan) : skin::line;
        const Color4F bottomStripe = seat.ready
            ? Color4F(skin::lime)
            : (isLocal ? Color4F(skin::cyan) : Color4F{0.0f, 0.0f, 0.0f, 0.0f});
        auto* cardArt = addChamferPanel(*content_, card, 10.0f, skin::panel, border, -2,
                                        {0.0f, 0.0f, 0.0f, 0.0f}, bottomStripe);

        // Diagonal hero slash band on the left (matches top-left & bottom-left 10px chamfers)
        const Vec2 band[] = {
            origin + Vec2{0.0f, 10.0f},
            origin + Vec2{10.0f, 0.0f},
            origin + Vec2{slash * 0.46f, 0.0f},
            origin + Vec2{slash, h},
            origin + Vec2{10.0f, h},
            origin + Vec2{0.0f, h - 10.0f},
        };
        Color4F hue{0.06f, 0.09f, 0.28f, 1.0f};
        if (seat.character.has_value()) {
            hue = (*seat.character == game::CharacterId::BigFatFish)
                ? Color4F{0.02f, 0.19f, 1.0f, 1.0f}
                : Color4F{0.39f, 0.07f, 0.93f, 1.0f};
        }
        cardArt->drawSolidPoly(band, 6, hue);
        cardArt->drawSegment(origin + Vec2{slash * 0.46f + 10.0f, 2.0f},
                             origin + Vec2{slash + 10.0f, h - 2.0f}, 1.5f, hue);
        cardArt->drawSolidRect(origin + Vec2{0.0f, h * 0.32f},
                               origin + Vec2{slash * 0.73f, h * 0.32f + 4.0f}, Color4F(skin::ink));
        cardArt->drawSolidRect(origin + Vec2{0.0f, h * 0.32f + 6.0f},
                               origin + Vec2{39.0f, h * 0.32f + 8.0f}, Color4F(skin::cyan));

        if (seat.character.has_value()) {
            const bool big = (*seat.character == game::CharacterId::BigFatFish);
            const char* path = big ? "characters/big_fat_fish/idle.png" : "characters/small_fat_fish/skill.png";
            const Rect crop = big ? Rect{100.0f, 36.0f, 456.0f, 560.0f} : Rect{251.0f, 153.0f, 324.0f, 443.0f};
            Sprite* hero = Sprite::create(path, crop);
            float sourceHeight = crop.size.height;
            if (!hero) {
                hero = createCharacterPortrait(*seat.character);
                if (hero) {
                    sourceHeight = std::max(1.0f, hero->getContentSize().height);
                }
            }
            if (hero) {
                hero->setAnchorPoint({0.5f, 0.0f});
                hero->setPosition(origin + Vec2{isHostView ? 104.0f : 119.0f, isHostView ? 22.0f : 36.0f});
                hero->setScale((isHostView ? 234.0f : 280.0f) / sourceHeight);
                content_->addChild(hero, 3);
            }
        } else {
            skin::caption(*content_, "?", origin + Vec2{slash * 0.42f, h * 0.56f},
                          72.0f, 120.0f, Color4B{100, 118, 190, 180});
            skin::caption(*content_, "待选角色", origin + Vec2{slash * 0.42f, h * 0.34f},
                          16.0f, 120.0f, skin::muted);
        }

        // Right column inside seat card
        const float colX = origin.x + (isHostView ? 218.0f : 247.0f);
        const float rightW = card.getMaxX() - 22.0f - colX;
        std::string seatTag = (i == 0) ? "P1 // HOST" : "P2 // GUEST";
        if (isLocal) {
            seatTag += " · 本机";
        }
        skin::code(*content_, seatTag, {colX, card.getMaxY() - 32.0f}, 15.0f,
                   isLocal ? skin::cyan : skin::muted);

        const std::string connText = seat.connected
            ? "● 已连接"
            : (seat.occupied ? "● 连接中" : "○ 等待加入");
        const Color4B connColor = seat.connected
            ? skin::lime
            : (seat.occupied ? skin::cyan : skin::muted);
        skin::body(*content_, connText, {colX, card.getMaxY() - 60.0f}, 16.0f, {rightW, 26.0f}, connColor);

        auto* trim = skin::layer(*content_, -1);
        trim->drawSolidRect({colX, card.getMaxY() - 80.0f},
                            {card.getMaxX() - 20.0f, card.getMaxY() - 79.0f}, skin::line);

        if (seat.character.has_value()) {
            const bool big = (*seat.character == game::CharacterId::BigFatFish);
            skin::caption(*content_, game::toDisplayName(*seat.character),
                          {colX, card.getMaxY() - 114.0f}, isHostView ? 32.0f : 38.0f,
                          rightW, skin::white)
                ->setAnchorPoint({0.0f, 0.5f});
            skin::code(*content_, "HP " + std::to_string(game::characterMaxHp(*seat.character)) + "   EN 3",
                       {colX, card.getMaxY() - 152.0f}, 17.0f, skin::cyan);
            skin::body(*content_, big ? "叠加算力，护盾反击" : "施加幻觉，引爆敌群",
                       {colX, card.getMaxY() - 186.0f}, 16.5f, {rightW, 34.0f}, skin::muted);
        } else {
            skin::caption(*content_, "未选择角色", {colX, card.getMaxY() - 122.0f},
                          26.0f, rightW, skin::muted)
                ->setAnchorPoint({0.0f, 0.5f});
            skin::body(*content_, "请在下方选择出战角色", {colX, card.getMaxY() - 166.0f},
                       16.0f, {rightW, 34.0f}, skin::muted);
        }

        // Chamfered Ready pill
        const Vec2 pillCenter{colX + 86.0f, origin.y + 42.0f};
        skin::plate(*trim, pillCenter, {172.0f, 38.0f}, 5.0f,
                    seat.ready ? Color4F(skin::lime) : skin::line);
        skin::caption(*content_, seat.ready ? "已准备" : "未准备", pillCenter,
                      18.0f, 156.0f, seat.ready ? skin::ink : skin::white);
    }

    // Determine local seat ready state
    bool localReady = false;
    std::optional<game::CharacterId> localChar;
    for (const auto& seat : view.seats) {
        if (seat.seatId != 0 && seat.seatId == view.localSeatId) {
            localReady = seat.ready;
            localChar = seat.character;
            break;
        }
    }

    // Bottom Action Bar (y = 140, aligned x = 52..1100 with 16px gaps)
    const bool bigSelected = localChar == game::CharacterId::BigFatFish;
    addKey("选择大肥鱼", {148.0f, 140.0f}, {192.0f, 52.0f}, [this](Ref*) {
        audio::AudioManager::instance().playSfx("select");
        controller_->selectCharacter(game::CharacterId::BigFatFish);
    }, bigSelected, view.canSelectCharacter);

    const bool smallSelected = localChar == game::CharacterId::SmallFatFish;
    addKey("选择小肥鱼", {356.0f, 140.0f}, {192.0f, 52.0f}, [this](Ref*) {
        audio::AudioManager::instance().playSfx("select");
        controller_->selectCharacter(game::CharacterId::SmallFatFish);
    }, smallSelected, view.canSelectCharacter);

    addKey(localReady ? "取消准备" : "准备", {558.0f, 140.0f}, {180.0f, 52.0f},
           [this, localReady](Ref*) {
               audio::AudioManager::instance().playSfx("click");
               controller_->setReady(!localReady);
           },
           !localReady && !isHostView && view.canToggleReady, view.canToggleReady);

    if (isHostView) {
        addKey("开始战斗", {784.0f, 140.0f}, {240.0f, 52.0f}, [this](Ref*) {
            audio::AudioManager::instance().playSfx("confirm");
            controller_->startBattle();
        }, true, view.canStartBattle);
    } else {
        addKey("等待房主开战", {784.0f, 140.0f}, {240.0f, 52.0f}, [](Ref*) {}, false, false);
    }

    addKey("退出房间", {1010.0f, 140.0f}, {180.0f, 52.0f}, [this](Ref*) {
        audio::AudioManager::instance().playSfx("back");
        controller_->leaveRoom();
        refresh();
    });

    // Footer status bar: x = 52..1100, y = 26..88 (h = 62)
    const bool hasError = !view.lastError.empty();
    addChamferPanel(*content_, {52.0f, 26.0f, 1048.0f, 62.0f}, 6.0f,
                    skin::panel, hasError ? Color4F(skin::alert) : skin::line, -2,
                    {0.0f, 0.0f, 0.0f, 0.0f},
                    hasError ? Color4F(skin::alert) : Color4F{0.0f, 0.0f, 0.0f, 0.0f});
    if (hasError) {
        skin::caption(*content_, view.statusText, {576.0f, 69.0f}, 15.0f, 1000.0f, skin::muted);
        skin::caption(*content_, view.lastError, {576.0f, 44.0f}, 16.0f, 1000.0f, skin::alert);
    } else {
        skin::caption(*content_,
                      view.statusText.empty() ? "房间已就绪" : view.statusText,
                      {576.0f, 57.0f}, 17.0f, 1000.0f, skin::muted);
    }
}

} // namespace spire
