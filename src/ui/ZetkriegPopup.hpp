#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>

#include <zetkrieg/ui/PopupLayout.hpp>

#include "../store/ZetStore.hpp"
#include "UiKit.hpp"

#include <string>

namespace zetkrieg::ui {

// Main Zetkrieg popup (pause menu / end screen). Responsive: the frame and
// every element position come from layout::computeFrame and the per-tab
// layout functions, which are unit-tested for all common aspect ratios.
class ZetkriegPopup : public geode::Popup {
public:
    static ZetkriegPopup* create(GJGameLevel* level);

protected:
    enum class Tab { Run = 0, Sessions, AutoJump, Discord, Display, Profile };

    bool init(GJGameLevel* level);

    void buildTabs();
    void rebuild();
    void buildRunTab();
    void buildSessionsTab();
    void buildAutoJumpTab();
    void buildDiscordTab();
    void buildDisplayTab();
    void buildProfileTab();

    Profile* profile();
    cocos2d::CCMenu* contentMenu();
    cocos2d::CCLabelBMFont* addLabel(std::string const& text, layout::Rect const& r, char const* font, float maxScale,
                                     Align align = Align::Center);
    CCMenuItemSpriteExtra* addButton(cocos2d::CCMenu* menu, std::string const& text, layout::Rect const& r, char const* texture,
                                     cocos2d::SEL_MenuHandler selector, int tag = 0);
    CCMenuItemToggler* addToggleRow(cocos2d::CCMenu* menu, layout::ToggleRow const& row, bool isOn, cocos2d::SEL_MenuHandler selector,
                                    std::string const& title, std::string const& description);
    void addSessionBar(core::Run const& run, int currentIndex, layout::Rect const& r);
    void setStatus(std::string const& text, bool error);
    bool isInsideSessionList(cocos2d::CCNode* node) const;
    void afterCursorChange(std::string const& message);

    // tab bar
    void onTab(cocos2d::CCObject* sender);
    // run tab
    void onPrevSession(cocos2d::CCObject*);
    void onNextSession(cocos2d::CCObject*);
    void onJump(cocos2d::CCObject*);
    void onRestartSession(cocos2d::CCObject*);
    void onRestartRun(cocos2d::CCObject*);
    // sessions tab
    void onSelectSession(cocos2d::CCObject* sender);
    void onCompleteSession(cocos2d::CCObject* sender);
    void onToggleConsider(cocos2d::CCObject* sender);
    // auto jump tab
    void onToggleAutoJump(cocos2d::CCObject* sender);
    void onToggleDirection(cocos2d::CCObject* sender);
    void onToggleProgression(cocos2d::CCObject* sender);
    // discord tab
    void onToggleDiscord(cocos2d::CCObject* sender);
    void onToggleAutoRecap(cocos2d::CCObject* sender);
    void onPasteWebhook(cocos2d::CCObject*);
    void onSendRecap(cocos2d::CCObject*);
    void onTestWebhook(cocos2d::CCObject*);
    // display tab
    void onToggleHud(cocos2d::CCObject* sender);
    void onHudPositionPrev(cocos2d::CCObject*);
    void onHudPositionNext(cocos2d::CCObject*);
    void onToggleIndicators(cocos2d::CCObject* sender);
    void onResetGoalLabel(cocos2d::CCObject*);
    void onToggleLogo(cocos2d::CCObject* sender);
    void onResetLogo(cocos2d::CCObject*);
    void onHudColor(cocos2d::CCObject*);
    void onIndicatorColor(cocos2d::CCObject*);
    void onOpenSettings(cocos2d::CCObject*);
    void cycleHudPosition(int delta);
    // profile tab
    void onCreateProfile(cocos2d::CCObject*);
    void onDeleteProfile(cocos2d::CCObject*);
    void onInfo(cocos2d::CCObject*);

    GJGameLevel* m_level = nullptr;
    std::string m_levelKey;
    Tab m_tab = Tab::Run;
    layout::Frame m_frame;
    cocos2d::CCMenu* m_tabMenu = nullptr;
    cocos2d::CCNode* m_content = nullptr;
    cocos2d::CCLabelBMFont* m_status = nullptr;
    geode::TextInput* m_webhookInput = nullptr;
    geode::TextInput* m_goalLabelInput = nullptr;
    geode::ScrollLayer* m_sessionScroll = nullptr;
};

} // namespace zetkrieg::ui
