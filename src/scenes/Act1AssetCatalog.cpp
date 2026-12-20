#include "scenes/Act1AssetCatalog.hpp"

#include "json/document.h"
#include "platform/CCFileUtils.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

namespace spire::assets {

namespace {

int readIntOr(const rapidjson::Value& obj, const char* key, int fallback) {
    if (obj.HasMember(key) && obj[key].IsInt()) {
        return obj[key].GetInt();
    }
    return fallback;
}

bool readBoolOr(const rapidjson::Value& obj, const char* key, bool fallback) {
    if (obj.HasMember(key) && obj[key].IsBool()) {
        return obj[key].GetBool();
    }
    return fallback;
}

std::string readStringOr(const rapidjson::Value& obj, const char* key, std::string_view fallback = {}) {
    if (obj.HasMember(key) && obj[key].IsString()) {
        return obj[key].GetString();
    }
    return std::string(fallback);
}

std::vector<int> readIntArray(const rapidjson::Value& obj, const char* key) {
    std::vector<int> out;
    if (obj.HasMember(key) && obj[key].IsArray()) {
        const auto& arr = obj[key];
        out.reserve(arr.Size());
        for (rapidjson::SizeType i = 0; i < arr.Size(); ++i) {
            if (arr[i].IsInt()) {
                out.push_back(arr[i].GetInt());
            }
        }
    }
    return out;
}

std::string stripPngSuffix(std::string_view name) {
    if (name.size() >= 4 && name.compare(name.size() - 4, 4, ".png") == 0) {
        return std::string(name.substr(0, name.size() - 4));
    }
    return std::string(name);
}

bool hasPngSuffix(std::string_view name) {
    return name.size() >= 4 && name.compare(name.size() - 4, 4, ".png") == 0;
}

} // namespace

Act1AssetCatalog& Act1AssetCatalog::instance() {
    static Act1AssetCatalog inst;
    return inst;
}

void Act1AssetCatalog::ensureLoaded() {
    if (loaded_) {
        return;
    }
    loaded_ = true;
    loadV2();
    loadV3();
    loadIcons();
}

void Act1AssetCatalog::loadV2() {
    auto* fileUtils = cocos2d::FileUtils::getInstance();
    const std::string manifestText = fileUtils->getStringFromFile("vfx/v2/manifest.json");
    if (!manifestText.empty()) {
        rapidjson::Document doc;
        doc.Parse(manifestText.c_str());
        if (!doc.HasParseError() && doc.IsObject()) {
            const int defaultWidth = readIntOr(doc, "width", 480);
            const int defaultHeight = readIntOr(doc, "height", 256);
            const int defaultColumns = readIntOr(doc, "columns", 6);

            if (doc.HasMember("clips") && doc["clips"].IsArray()) {
                const auto& clips = doc["clips"];
                for (rapidjson::SizeType i = 0; i < clips.Size(); ++i) {
                    const auto& item = clips[i];
                    if (!item.IsObject()) {
                        continue;
                    }
                    const std::string rawFile = readStringOr(item, "file");
                    if (rawFile.empty()) {
                        continue;
                    }
                    VfxClipDef def;
                    def.key = rawFile;
                    def.file = "vfx/v2/" + rawFile;
                    def.width = readIntOr(item, "width", defaultWidth);
                    def.height = readIntOr(item, "height", defaultHeight);
                    def.columns = readIntOr(item, "columns", defaultColumns);
                    def.durationMs = readIntOr(item, "durationMs", 500);
                    def.loop = readBoolOr(item, "loop", false);
                    def.target = readStringOr(item, "target");
                    def.impactMs = readIntArray(item, "impactMs");
                    def.frameStartMs = readIntArray(item, "frameStartMs");
                    v2ByFile_.emplace(rawFile, std::move(def));
                }
            }
        }
    }

    const std::string lookupText = fileUtils->getStringFromFile("vfx/v2_lookup.json");
    if (lookupText.empty()) {
        return;
    }
    rapidjson::Document lookupDoc;
    lookupDoc.Parse(lookupText.c_str());
    if (lookupDoc.HasParseError() || !lookupDoc.IsObject()) {
        return;
    }

    const auto parseGroup = [this](const rapidjson::Value& groupObj,
                                   std::unordered_map<std::string, VfxClipDef>& dest) {
        if (!groupObj.IsObject()) {
            return;
        }
        for (auto it = groupObj.MemberBegin(); it != groupObj.MemberEnd(); ++it) {
            if (!it->name.IsString() || !it->value.IsObject()) {
                continue;
            }
            const std::string entryKey = it->name.GetString();
            const auto& val = it->value;
            const std::string rawFile = readStringOr(val, "file");
            if (rawFile.empty()) {
                continue;
            }

            VfxClipDef def;
            if (const auto baseIt = v2ByFile_.find(rawFile); baseIt != v2ByFile_.end()) {
                def = baseIt->second;
            }
            def.key = entryKey;
            def.file = "vfx/v2/" + rawFile;
            if (val.HasMember("target") && val["target"].IsString()) {
                def.target = val["target"].GetString();
            }
            if (val.HasMember("durationMs") && val["durationMs"].IsInt()) {
                def.durationMs = val["durationMs"].GetInt();
            }
            if (val.HasMember("impactMs") && val["impactMs"].IsArray()) {
                def.impactMs = readIntArray(val, "impactMs");
            }
            dest[entryKey] = std::move(def);
        }
    };

    if (lookupDoc.HasMember("cards")) {
        parseGroup(lookupDoc["cards"], v2Cards_);
    }
    if (lookupDoc.HasMember("enemyActions")) {
        parseGroup(lookupDoc["enemyActions"], v2EnemyActions_);
    }
}

void Act1AssetCatalog::loadV3() {
    auto* fileUtils = cocos2d::FileUtils::getInstance();
    const std::string manifestText = fileUtils->getStringFromFile("vfx/v3/manifest.json");
    if (manifestText.empty()) {
        return;
    }

    rapidjson::Document doc;
    doc.Parse(manifestText.c_str());
    if (doc.HasParseError() || !doc.IsObject()) {
        return;
    }

    const int defaultWidth = readIntOr(doc, "width", 480);
    const int defaultHeight = readIntOr(doc, "height", 256);
    const int defaultColumns = readIntOr(doc, "columns", 6);

    if (doc.HasMember("clips") && doc["clips"].IsArray()) {
        const auto& clips = doc["clips"];
        for (rapidjson::SizeType i = 0; i < clips.Size(); ++i) {
            const auto& item = clips[i];
            if (!item.IsObject()) {
                continue;
            }
            const std::string rawFile = readStringOr(item, "file");
            if (rawFile.empty()) {
                continue;
            }
            const std::string clipKey = stripPngSuffix(rawFile);

            VfxClipDef def;
            def.key = clipKey;
            def.file = "vfx/v3/" + rawFile;
            def.width = readIntOr(item, "width", defaultWidth);
            def.height = readIntOr(item, "height", defaultHeight);
            def.columns = readIntOr(item, "columns", defaultColumns);
            def.durationMs = readIntOr(item, "durationMs", 500);
            def.loop = readBoolOr(item, "loop", false);
            def.target = readStringOr(item, "target");
            def.impactMs = readIntArray(item, "impactMs");
            def.frameStartMs = readIntArray(item, "frameStartMs");
            v3Clips_[clipKey] = std::move(def);
        }
    }

    if (doc.HasMember("digits") && doc["digits"].IsObject()) {
        const auto& d = doc["digits"];
        const std::string rawDigitsFile = readStringOr(d, "file", "digits.png");
        digits_.file = "vfx/v3/" + rawDigitsFile;
        digits_.width = readIntOr(d, "width", 80);
        digits_.height = readIntOr(d, "height", 100);
        digits_.glyphs = readStringOr(d, "glyphs", "0123456789+-");
    }
}

void Act1AssetCatalog::loadIcons() {
    auto* fileUtils = cocos2d::FileUtils::getInstance();
    const std::string manifestText = fileUtils->getStringFromFile("icons/manifest.json");
    if (manifestText.empty()) {
        return;
    }

    rapidjson::Document doc;
    doc.Parse(manifestText.c_str());
    if (doc.HasParseError() || !doc.IsObject()) {
        return;
    }

    if (doc.HasMember("atlas") && doc["atlas"].IsObject()) {
        const auto& atlasObj = doc["atlas"];
        for (auto it = atlasObj.MemberBegin(); it != atlasObj.MemberEnd(); ++it) {
            if (!it->name.IsString() || !it->value.IsObject()) {
                continue;
            }
            const int sizePx = std::atoi(it->name.GetString());
            if (sizePx <= 0) {
                continue;
            }
            const auto& val = it->value;
            const std::string rawFile = readStringOr(val, "file");
            if (rawFile.empty()) {
                continue;
            }
            IconAtlasInfo info;
            info.file = "icons/" + rawFile;
            info.cell = readIntOr(val, "cell", sizePx + 4);
            info.padding = readIntOr(val, "padding", 2);
            iconAtlases_[sizePx] = std::move(info);
        }
    }

    if (doc.HasMember("icons") && doc["icons"].IsArray()) {
        const auto& iconsArr = doc["icons"];
        for (rapidjson::SizeType i = 0; i < iconsArr.Size(); ++i) {
            const auto& item = iconsArr[i];
            if (!item.IsObject()) {
                continue;
            }
            const std::string key = readStringOr(item, "key");
            if (key.empty()) {
                continue;
            }
            UiIconDef def;
            def.key = key;
            def.name = readStringOr(item, "name");
            def.category = readStringOr(item, "category");
            def.polarity = readStringOr(item, "polarity");
            def.column = readIntOr(item, "column", 0);
            def.row = readIntOr(item, "row", 0);
            icons_[key] = std::move(def);
        }
    }
}

const ActorTimeline* Act1AssetCatalog::actorTimeline(std::string_view stableActorId) {
    if (stableActorId.empty()) {
        return nullptr;
    }

    const std::string actorKey(stableActorId);
    if (const auto cached = timelines_.find(actorKey); cached != timelines_.end()) {
        return &cached->second;
    }

    const std::string jsonPath = "actors/" + actorKey + "/timeline.json";
    const std::string jsonText = cocos2d::FileUtils::getInstance()->getStringFromFile(jsonPath);
    if (jsonText.empty()) {
        return nullptr;
    }

    rapidjson::Document doc;
    doc.Parse(jsonText.c_str());
    if (doc.HasParseError() || !doc.IsObject()) {
        return nullptr;
    }

    ActorTimeline timeline;
    timeline.actorId = actorKey;
    timeline.width = readIntOr(doc, "width", 768);
    timeline.height = readIntOr(doc, "height", 640);
    if (doc.HasMember("baseline") && doc["baseline"].IsInt()) {
        timeline.baseline = doc["baseline"].GetInt();
    } else {
        timeline.baseline = static_cast<int>(static_cast<float>(timeline.height) * 0.92f);
    }

    if (doc.HasMember("clips") && doc["clips"].IsArray()) {
        const auto& clips = doc["clips"];
        for (rapidjson::SizeType i = 0; i < clips.Size(); ++i) {
            const auto& clipObj = clips[i];
            if (!clipObj.IsObject()) {
                continue;
            }
            const std::string clipId = readStringOr(clipObj, "id");
            if (clipId.empty()) {
                continue;
            }
            TimelineClip clip;
            clip.id = clipId;
            clip.title = readStringOr(clipObj, "title");

            if (clipObj.HasMember("frames") && clipObj["frames"].IsArray()) {
                const auto& frames = clipObj["frames"];
                clip.frames.reserve(frames.Size());
                for (rapidjson::SizeType j = 0; j < frames.Size(); ++j) {
                    const auto& frameVal = frames[j];
                    if (!frameVal.IsArray() || frameVal.Size() < 2 || !frameVal[0].IsString() || !frameVal[1].IsInt()) {
                        continue;
                    }
                    std::string frameName = frameVal[0].GetString();
                    if (!hasPngSuffix(frameName)) {
                        frameName += ".png";
                    }
                    TimelineFrame frame;
                    frame.path = "actors/" + actorKey + "/frames/" + frameName;
                    frame.durationMs = frameVal[1].GetInt();
                    clip.frames.push_back(std::move(frame));
                }
            }
            timeline.clips[clipId] = std::move(clip);
        }
    }

    auto [insertedIt, ok] = timelines_.emplace(actorKey, std::move(timeline));
    (void)ok;
    return &insertedIt->second;
}

const VfxClipDef* Act1AssetCatalog::v2CardClip(std::string_view cardDefId) {
    ensureLoaded();
    const auto it = v2Cards_.find(std::string(cardDefId));
    return it == v2Cards_.end() ? nullptr : &it->second;
}

const VfxClipDef* Act1AssetCatalog::v2EnemyActionClip(std::string_view actionKey) {
    ensureLoaded();
    const auto it = v2EnemyActions_.find(std::string(actionKey));
    return it == v2EnemyActions_.end() ? nullptr : &it->second;
}

const VfxClipDef* Act1AssetCatalog::v3SystemClip(std::string_view clipName) {
    ensureLoaded();
    const std::string key = stripPngSuffix(clipName);
    const auto it = v3Clips_.find(key);
    return it == v3Clips_.end() ? nullptr : &it->second;
}

const DigitsAtlasDef& Act1AssetCatalog::digitsAtlas() {
    ensureLoaded();
    return digits_;
}

const UiIconDef* Act1AssetCatalog::uiIcon(std::string_view key) {
    ensureLoaded();
    const auto it = icons_.find(std::string(key));
    return it == icons_.end() ? nullptr : &it->second;
}

cocos2d::Sprite* Act1AssetCatalog::createIconSprite(std::string_view key, int sizePx) {
    ensureLoaded();
    const UiIconDef* icon = uiIcon(key);
    if (!icon || iconAtlases_.empty() || sizePx <= 0) {
        return nullptr;
    }

    int bestAtlasSize = 0;
    int bestDistance = (std::numeric_limits<int>::max)();
    for (const auto& [atlasSize, info] : iconAtlases_) {
        (void)info;
        const int dist = std::abs(atlasSize - sizePx);
        if (dist < bestDistance || (dist == bestDistance && atlasSize > bestAtlasSize)) {
            bestDistance = dist;
            bestAtlasSize = atlasSize;
        }
    }

    const auto atlasIt = iconAtlases_.find(bestAtlasSize);
    if (atlasIt == iconAtlases_.end()) {
        return nullptr;
    }

    const IconAtlasInfo& atlas = atlasIt->second;
    const float x = static_cast<float>(atlas.padding + icon->column * atlas.cell);
    const float y = static_cast<float>(atlas.padding + icon->row * atlas.cell);
    const float dim = static_cast<float>(bestAtlasSize);
    const cocos2d::Rect rect(x, y, dim, dim);

    cocos2d::Sprite* sprite = cocos2d::Sprite::create(atlas.file, rect);
    if (sprite != nullptr && bestAtlasSize != sizePx && bestAtlasSize > 0) {
        sprite->setScale(static_cast<float>(sizePx) / static_cast<float>(bestAtlasSize));
    }
    return sprite;
}

std::string Act1AssetCatalog::intentIconKey(game::EnemyIntentKind kind) {
    switch (kind) {
    case game::EnemyIntentKind::Attack: return "01-intents/attack";
    case game::EnemyIntentKind::HeavyAttack: return "01-intents/heavy";
    case game::EnemyIntentKind::Defend: return "01-intents/defend";
    case game::EnemyIntentKind::AttackDefend: return "01-intents/strike_guard";
    case game::EnemyIntentKind::AllyDefend: return "01-intents/defend";
    case game::EnemyIntentKind::Charge: return "01-intents/charge";
    case game::EnemyIntentKind::Stun: return "01-intents/stun";
    case game::EnemyIntentKind::Buff: return "01-intents/buff";
    case game::EnemyIntentKind::Debuff: return "01-intents/debuff";
    case game::EnemyIntentKind::Rage: return "01-intents/rage";
    }
    return "01-intents/unknown";
}

std::string Act1AssetCatalog::statusIconKey(game::StatusType status) {
    switch (status) {
    case game::StatusType::Poison: return "02-status/Poison";
    case game::StatusType::RetainBlock: return "02-status/RetainBlock";
    case game::StatusType::Strength: return "02-status/Strength";
    case game::StatusType::Weak: return "02-status/Weak";
    case game::StatusType::Vulnerable: return "02-status/Vulnerable";
    case game::StatusType::StrengthPerTurn: return "02-status/StrengthPerTurn";
    case game::StatusType::PoisonAllEnemiesPerTurn: return "02-status/PoisonAllEnemiesPerTurn";
    case game::StatusType::ThornsThisTurn: return "02-status/ThornsThisTurn";
    case game::StatusType::WeightLeak: return "02-status/WeightLeak";
    case game::StatusType::BlockOnExhaust: return "02-status/BlockOnExhaust";
    }
    return "";
}

std::string Act1AssetCatalog::statusTooltip(game::StatusType status) {
    switch (status) {
    case game::StatusType::Poison:
        return "幻觉：回合开始时受到等同层数的伤害，随后层数减 1。";
    case game::StatusType::RetainBlock:
        return "护盾保留：回合结束时保留当前护盾值，不会清零。";
    case game::StatusType::Strength:
        return "算力：每次攻击造成的伤害增加等同层数的数值。";
    case game::StatusType::Weak:
        return "虚弱：攻击造成的伤害降低 25%（每回合减 1 层）。";
    case game::StatusType::Vulnerable:
        return "易伤：受到的攻击伤害提高 50%（每回合减 1 层）。";
    case game::StatusType::StrengthPerTurn:
        return "持续算力：每回合开始时获得等同层数的算力。";
    case game::StatusType::PoisonAllEnemiesPerTurn:
        return "持续微调：每回合开始时对所有敌人施加等同层数的幻觉。";
    case game::StatusType::ThornsThisTurn:
        return "反伤：本回合受到攻击时，对攻击者造成等同层数的伤害。";
    case game::StatusType::WeightLeak:
        return "权重泄露：目标阵亡时，对所有敌人造成等同于其最大生命值的伤害（多层叠加）。";
    case game::StatusType::BlockOnExhaust:
        return "量化增盾：每当有卡牌被量化（消耗）时，获得等同层数的护盾。";
    }
    return "";
}

std::string Act1AssetCatalog::statusV3Key(game::StatusType status) {
    switch (status) {
    case game::StatusType::Poison: return "Poison";
    case game::StatusType::RetainBlock: return "RetainBlock";
    case game::StatusType::Strength: return "Strength";
    case game::StatusType::Weak: return "Weak";
    case game::StatusType::Vulnerable: return "Vulnerable";
    case game::StatusType::StrengthPerTurn: return "StrengthPerTurn";
    case game::StatusType::PoisonAllEnemiesPerTurn: return "PoisonAllEnemiesPerTurn";
    case game::StatusType::ThornsThisTurn: return "ThornsThisTurn";
    case game::StatusType::WeightLeak: return "WeightLeak";
    case game::StatusType::BlockOnExhaust: return "BlockOnExhaust";
    }
    return "";
}

bool Act1AssetCatalog::isPositiveStatus(game::StatusType status) {
    switch (status) {
    case game::StatusType::RetainBlock:
    case game::StatusType::Strength:
    case game::StatusType::StrengthPerTurn:
    case game::StatusType::PoisonAllEnemiesPerTurn:
    case game::StatusType::ThornsThisTurn:
    case game::StatusType::BlockOnExhaust:
        return true;
    case game::StatusType::Poison:
    case game::StatusType::Weak:
    case game::StatusType::Vulnerable:
    case game::StatusType::WeightLeak:
        return false;
    }
    return false;
}

std::string Act1AssetCatalog::merchantActorId(game::MerchantId merchant) {
    switch (merchant) {
    case game::MerchantId::Doubao: return "merchant_doubao";
    case game::MerchantId::WhiteDragon: return "merchant_white_dragon";
    case game::MerchantId::CatGirl: return "merchant_cat_girl";
    case game::MerchantId::None:
    case game::MerchantId::BothVault:
        return "";
    }
    return "";
}

std::string Act1AssetCatalog::staticEnemyFolder(std::string_view archetypeId) {
    if (archetypeId == "ban_enforcer") {
        return "enemies/ban_enforcer/sprites/";
    }
    if (archetypeId == "boss_dario") {
        return "enemies/boss_dario/sprites/";
    }
    return "enemies/compliance_sentinel/sprites/";
}

} // namespace spire::assets
