#pragma once

// In-game session info (RUN / SESSION / range).
//
// Three bigFont labels with a restrained dark shadow. `refresh()` is event-
// driven (profile/settings/lifecycle changes); the PlayLayer hook checks the HUD's
// parent and screen size so it can recover from game UI-layer resets without
// rebuilding the labels every frame. Position / color / scale come from the
// mod settings; placement is computed by layout::placeHud (unit tested).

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
    // Cheap guards used by PlayLayer::update: only relayout on a real window-size change.
    void relayoutIfWindowSizeChanged();

private:
    static constexpr int LINES = 3;
    bool init() override;
    void relayout();

    cocos2d::CCNode* m_backdrop = nullptr;
    std::array<cocos2d::CCLabelBMFont*, LINES> m_labels{};
    std::array<cocos2d::CCLabelBMFont*, LINES> m_shadows{};
    std::array<std::string, LINES> m_texts{};
    float m_scale = .45f;
    float m_lastWinW = -1.f;
    float m_lastWinH = -1.f;
    bool m_practice = false;
    bool m_hasProfile = false;
};

} // namespace zetkrieg::ui
