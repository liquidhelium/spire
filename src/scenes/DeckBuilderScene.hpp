#pragma once

#include "scenes/DebugBattleConfig.hpp"
#include "spire/session/SessionFactory.hpp"
#include "2d/CCScene.h"

#include <functional>

namespace cocos2d { class LayerColor; }

namespace spire {

class DeckBuilderScene final : public cocos2d::Scene {
public:
    static DeckBuilderScene* create(DebugBattleConfig config, session::SessionFactory sessions);

private:
    bool initWithConfig(DebugBattleConfig config, session::SessionFactory sessions);
    void onEnter() override;
    void layout();
    void refresh();
    void scheduleRefresh(std::function<cocos2d::Scene*()> nextScene = {});
    void adjust(const std::string& id, bool add);
    void confirm();
    [[nodiscard]] DebugBattleConfig exportConfig() const;

    DebugBattleConfig config_;
    session::SessionFactory sessions_;
    game::CardRegistry registry_;
    struct Draft {
        std::vector<std::string> cards;
        bool custom = false;
    };
    std::vector<Draft> drafts_;
    std::size_t player_ = 0;
    std::size_t page_ = 0;
    std::size_t summaryPage_ = 0;
    std::optional<game::CardPool> pool_;
    bool upgraded_ = false;
    bool refreshPending_ = false;
    std::string feedback_;

    cocos2d::LayerColor* background_ = nullptr;
    cocos2d::Node* root_ = nullptr;
    cocos2d::Node* content_ = nullptr;
};

} // namespace spire
