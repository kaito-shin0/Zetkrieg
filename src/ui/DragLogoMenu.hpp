#pragma once

// Draggable Zetkrieg button for the pause menu.
//
// A CCMenu with a single CCMenuItemSpriteExtra. Touches that start on the
// button are tracked by the menu as usual; once the finger moves more than
// DRAG_THRESHOLD points the item is unselected and the whole menu follows the
// finger (clamped to the screen). Releasing after a drag saves the position
// (as fractions of the window size, so it survives resolution changes) and
// does not open the popup; a plain tap opens it. Touches outside the button
// are not claimed, so the vanilla pause buttons keep working. The menu has a
// high z-order: with Geode's z-order touch priority it wins over buttons it
// happens to overlap, which is also what the user sees on screen.

#include <Geode/Geode.hpp>

namespace zetkrieg::ui {

class DragLogoMenu : public cocos2d::CCMenu {
public:
    static constexpr float DRAG_THRESHOLD = 6.f;
    static constexpr float DEFAULT_SIZE = 30.f;
    static constexpr int Z_ORDER = 200;

    static DragLogoMenu* create(cocos2d::CCObject* target, cocos2d::SEL_MenuHandler selector, float size);

    // Restores the saved position (or the default spot) and clamps it to the screen.
    void restorePosition();
    // Moves back to the default spot and forgets the saved position.
    void resetPosition();

    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;

private:
    bool initWithButton(cocos2d::CCObject* target, cocos2d::SEL_MenuHandler selector, float size);
    cocos2d::CCPoint clampToScreen(cocos2d::CCPoint p) const;
    cocos2d::CCPoint defaultPosition() const;
    void finishDrag(bool save);

    float m_size = DEFAULT_SIZE;
    bool m_dragging = false;
    cocos2d::CCPoint m_touchStart;
    cocos2d::CCPoint m_menuStart;
};

} // namespace zetkrieg::ui
