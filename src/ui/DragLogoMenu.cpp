#include "DragLogoMenu.hpp"

#include "../store/ZetStore.hpp"

using namespace geode::prelude;

namespace zetkrieg::ui {

DragLogoMenu* DragLogoMenu::create(CCObject* target, SEL_MenuHandler selector, float size) {
    auto* ret = new DragLogoMenu();
    if (ret->initWithButton(target, selector, size)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool DragLogoMenu::initWithButton(CCObject* target, SEL_MenuHandler selector, float size) {
    if (!CCMenu::init()) return false;
    m_size = size;
    this->setID("zetkrieg-logo-menu"_spr);
    this->setZOrder(Z_ORDER);
    // The menu is exactly the button: its position is the button's center.
    this->ignoreAnchorPointForPosition(false);
    this->setAnchorPoint({.5f, .5f});
    this->setContentSize({size, size});

    CCNode* sprite = CCSprite::create("zk-logo-circle.png"_spr);
    if (!sprite) sprite = ButtonSprite::create("ZK", .6f);
    float const base = std::max(sprite->getContentWidth(), sprite->getContentHeight());
    if (base > 0.f) sprite->setScale(size / base);

    auto* btn = CCMenuItemSpriteExtra::create(sprite, target, selector);
    btn->setID("zetkrieg-button"_spr);
    btn->setPosition({size * .5f, size * .5f});
    this->addChild(btn);

    this->restorePosition();
    return true;
}

CCPoint DragLogoMenu::defaultPosition() const {
    // Bottom-left corner, below the vanilla left column (x = 36 like Node IDs' column).
    return {36.f, 44.f};
}

CCPoint DragLogoMenu::clampToScreen(CCPoint p) const {
    auto const win = CCDirector::sharedDirector()->getWinSize();
    float const r = m_size * .5f + 2.f;
    p.x = std::clamp(p.x, r, std::max(r, win.width - r));
    p.y = std::clamp(p.y, r, std::max(r, win.height - r));
    return p;
}

void DragLogoMenu::restorePosition() {
    auto const win = CCDirector::sharedDirector()->getWinSize();
    auto const saved = ZetStore::get()->logoPosition();
    CCPoint pos = saved.custom ? CCPoint{saved.fx * win.width, saved.fy * win.height} : defaultPosition();
    this->setPosition(clampToScreen(pos));
}

void DragLogoMenu::resetPosition() {
    ZetStore::get()->resetLogoPosition();
    this->setPosition(clampToScreen(defaultPosition()));
}

bool DragLogoMenu::ccTouchBegan(CCTouch* touch, CCEvent* event) {
    if (!CCMenu::ccTouchBegan(touch, event)) return false; // not on the button: let it through
    m_dragging = false;
    m_touchStart = touch->getLocation();
    m_menuStart = this->getPosition();
    return true;
}

void DragLogoMenu::ccTouchMoved(CCTouch* touch, CCEvent* event) {
    if (m_eState != kCCMenuStateTrackingTouch) return;
    auto const loc = touch->getLocation();
    if (!m_dragging) {
        if (ccpDistance(loc, m_touchStart) < DRAG_THRESHOLD) {
            CCMenu::ccTouchMoved(touch, event);
            return;
        }
        // Start dragging: release the button so it does not fire on touch end.
        m_dragging = true;
        if (m_pSelectedItem) {
            m_pSelectedItem->unselected();
            m_pSelectedItem = nullptr;
        }
    }
    this->setPosition(clampToScreen(m_menuStart + (loc - m_touchStart)));
}

void DragLogoMenu::ccTouchEnded(CCTouch* touch, CCEvent* event) {
    if (m_dragging) {
        finishDrag(true);
        return;
    }
    CCMenu::ccTouchEnded(touch, event); // tap: activates the button
}

void DragLogoMenu::ccTouchCancelled(CCTouch* touch, CCEvent* event) {
    if (m_dragging) {
        finishDrag(true);
        return;
    }
    CCMenu::ccTouchCancelled(touch, event);
}

void DragLogoMenu::finishDrag(bool save) {
    m_dragging = false;
    m_eState = kCCMenuStateWaiting;
    if (m_pSelectedItem) {
        m_pSelectedItem->unselected();
        m_pSelectedItem = nullptr;
    }
    if (save) {
        auto const win = CCDirector::sharedDirector()->getWinSize();
        auto const p = this->getPosition();
        if (win.width > 0.f && win.height > 0.f) ZetStore::get()->setLogoPosition(p.x / win.width, p.y / win.height);
    }
}

} // namespace zetkrieg::ui
