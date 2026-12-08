#pragma once

// In-game session info (RUN / SESSION / range / BEST RUN).
//
// Four bigFont labels with a one-pixel shadow each. Nothing runs per frame:
// `refresh()` is called by the PlayLayer hook only when a profile changes
// (attempt recorded, cursor moved, settings changed) and only touches labels
// whose text actually changed. Position / color / scale come from the mod
// settings; placement is computed by layout::placeHud (unit tested).

#include <Geode/Geode.hpp>
#include <zetkrieg/ui/HudLayout.hpp>

#include "../store/ZetStore.hpp"

#include <array>
#include <string>

namespace zetkrieg::ui {

class SessionHud : public cocos2d::CCNode {
public:
    static SessionHud* create();

    // Updates the texts from the profile (nullptr hides the HUD).
    void refresh(Profile* profile);
    // Re-applies position / color / scale from the settings (cheap).
    void applySettings(bool practiceMode);

private:
    static constexpr int LINES = 4;
    bool init() override;
    void relayout();

    std::array<cocos2d::CCLabelBMFont*, LINES> m_labels{};
    std::array<cocos2d::CCLabelBMFont*, LINES> m_shadows{};
    std::array<std::string, LINES> m_texts{};
    float m_scale = .45f;
    bool m_practice = false;
    bool m_hasProfile = false;
};

} // namespace zetkrieg::ui
