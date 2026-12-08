#include <Geode/Geode.hpp>
#include <Geode/modify/EndLevelLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

#include "../store/ZetStore.hpp"
#include "../ui/DragLogoMenu.hpp"
#include "../ui/ProgressionBar.hpp"
#include "../ui/UiKit.hpp"
#include "../ui/ZetkriegPopup.hpp"

using namespace geode::prelude;
using namespace zetkrieg;

// ---------------------------------------------------------------------------
// Pause menu: draggable Zetkrieg button + progression bar.
//
// v1.1.0: the button is its own small menu (ui::DragLogoMenu) instead of an
// item of Node IDs' left column. The user can drag it anywhere; the position
// is saved as fractions of the window size and restored on every pause menu.
// The pause menu's practice bar is still replaced by the Zetkrieg progression
// bar (Node IDs is now a declared dependency, so the IDs exist).
// ---------------------------------------------------------------------------
class $modify(ZetPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        if (ZetStore::get()->showPauseButton()) {
            if (auto* menu = ui::DragLogoMenu::create(this, menu_selector(ZetPauseLayer::onZetkrieg), ui::DragLogoMenu::DEFAULT_SIZE)) {
                this->addChild(menu, ui::DragLogoMenu::Z_ORDER);
            }
        }

        // The player is idle in the pause menu: good moment for a (throttled) save.
        ZetStore::get()->flushIfStale();

        auto* pl = PlayLayer::get();
        if (!pl) return;
        auto* profile = ZetStore::get()->profileForLevel(pl->m_level);
        if (!profile) return;
        ui::replacePracticeBar(this->getChildByID("practice-progress-bar"), this->getChildByID("practice-mode-label"),
                               this->getChildByID("practice-progress-label"), profile);
    }

    void onZetkrieg(CCObject*) {
        auto* pl = PlayLayer::get();
        if (!pl) return;
        if (auto* popup = ui::ZetkriegPopup::create(pl->m_level)) popup->show();
    }
};

// ---------------------------------------------------------------------------
// End level screen: same button so a recap can be sent right after a clear.
// ---------------------------------------------------------------------------
class $modify(ZetEndLevelLayer, EndLevelLayer) {
    void customSetup() {
        EndLevelLayer::customSetup();

        auto* hideMenu = this->getChildByID("hide-layer-menu");
        auto* btn = ui::createLogoButton(hideMenu, nullptr, this, menu_selector(ZetEndLevelLayer::onZetkrieg), 26.f);
        if (hideMenu) {
            ui::addToLayoutMenu(hideMenu, btn);
        } else if (m_mainLayer) {
            auto* menu = CCMenu::create();
            menu->setID("zetkrieg-menu"_spr);
            auto const win = CCDirector::sharedDirector()->getWinSize();
            menu->setContentSize({40.f, 40.f});
            menu->setPosition({win.width - 36.f, win.height - 36.f});
            btn->setPosition({20.f, 20.f});
            menu->addChild(btn);
            m_mainLayer->addChild(menu, 10);
        }
        ZetStore::get()->flushIfStale();
    }

    void onZetkrieg(CCObject*) {
        auto* pl = PlayLayer::get();
        if (!pl) return;
        if (auto* popup = ui::ZetkriegPopup::create(pl->m_level)) popup->show();
    }
};

// ---------------------------------------------------------------------------
// Level info page: progression bar instead of the practice bar.
// ---------------------------------------------------------------------------
class $modify(ZetLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        auto* profile = ZetStore::get()->profileForLevel(level);
        if (!profile) return true;
        ui::replacePracticeBar(this->getChildByID("practice-mode-bar"), this->getChildByID("practice-mode-label"),
                               this->getChildByID("practice-mode-percentage"), profile);
        return true;
    }
};
