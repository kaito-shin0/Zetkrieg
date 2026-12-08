#pragma once

// Small cocos2d helpers used by every Zetkrieg UI. All of them place nodes into
// rectangles computed by include/zetkrieg/ui/PopupLayout.hpp, so sizes are
// deterministic on every screen:
//   - labels are scaled to fit their rectangle (never clipped / overflowing)
//   - buttons have an exact size (nine-slice GD button textures)
//   - toggles get an enlarged hit area for touch screens

#include <Geode/Geode.hpp>
#include <zetkrieg/ui/PopupLayout.hpp>

#include <algorithm>
#include <string>
#include <vector>

namespace zetkrieg::ui {

namespace tex {
inline constexpr char const* PRIMARY = "GJ_button_01.png"; // green
inline constexpr char const* ACCENT = "GJ_button_02.png";  // pink (Zetkrieg)
inline constexpr char const* NEUTRAL = "GJ_button_04.png"; // gray
inline constexpr char const* INFO = "GJ_button_05.png";    // blue
inline constexpr char const* DANGER = "GJ_button_06.png";  // red
} // namespace tex

enum class Align { Left, Center, Right };

// Scales `label` so it fits inside `r` (never larger than maxScale) and aligns it.
inline void fitLabel(cocos2d::CCLabelBMFont* label, layout::Rect const& r, float maxScale, Align align) {
    if (!label) return;
    label->setScale(1.f);
    auto const size = label->getContentSize();
    float scale = maxScale;
    if (size.width > 0.f) scale = std::min(scale, r.w / size.width);
    if (size.height > 0.f) scale = std::min(scale, r.h / size.height);
    label->setScale(std::max(scale, .1f));
    switch (align) {
        case Align::Left:
            label->setAnchorPoint({0.f, .5f});
            label->setPosition({r.x, r.midY()});
            break;
        case Align::Right:
            label->setAnchorPoint({1.f, .5f});
            label->setPosition({r.maxX(), r.midY()});
            break;
        case Align::Center:
            label->setAnchorPoint({.5f, .5f});
            label->setPosition({r.midX(), r.midY()});
            break;
    }
}

inline cocos2d::CCLabelBMFont* makeLabel(std::string const& text, char const* font, layout::Rect const& r, float maxScale,
                                         Align align) {
    auto* label = cocos2d::CCLabelBMFont::create(text.c_str(), font);
    fitLabel(label, r, maxScale, align);
    return label;
}

// GD-style button with an exact size. Falls back to ButtonSprite if the
// nine-slice texture cannot be created.
inline CCMenuItemSpriteExtra* makeButton(std::string const& text, layout::Rect const& r, char const* texture,
                                         cocos2d::CCObject* target, cocos2d::SEL_MenuHandler selector, float maxLabelScale = .55f) {
    cocos2d::CCNode* sprite = nullptr;
    if (auto* bg = cocos2d::extension::CCScale9Sprite::create(texture, {0.f, 0.f, 40.f, 40.f})) {
        bg->setContentSize({r.w, r.h});
        auto* label = cocos2d::CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        fitLabel(label, {0.f, 0.f, std::max(4.f, r.w - 14.f), std::max(4.f, r.h - 10.f)}, maxLabelScale, Align::Center);
        label->setPosition({r.w * .5f, r.h * .5f + 1.f});
        bg->addChild(label, 1);
        sprite = bg;
    } else {
        sprite = ButtonSprite::create(text.c_str(), static_cast<int>(r.w), true, "bigFont.fnt", texture, r.h, maxLabelScale);
    }
    auto* item = CCMenuItemSpriteExtra::create(sprite, target, selector);
    item->setPosition({r.midX(), r.midY()});
    return item;
}

// Checkbox scaled to the rectangle, with a 1.5x hit area for fingers.
inline CCMenuItemToggler* makeToggle(layout::Rect const& r, bool isOn, cocos2d::CCObject* target, cocos2d::SEL_MenuHandler selector) {
    auto* offSpr = cocos2d::CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
    auto* onSpr = cocos2d::CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
    float const base = std::max(1.f, onSpr ? onSpr->getContentHeight() : 1.f);
    float const scale = std::min(r.w, r.h) / base;
    if (offSpr) offSpr->setScale(scale);
    if (onSpr) onSpr->setScale(scale);
    auto* toggler = CCMenuItemToggler::create(offSpr, onSpr, target, selector);
    toggler->setPosition({r.midX(), r.midY()});
    toggler->toggle(isOn);
    toggler->setSizeMult(1.5f);
    return toggler;
}

// Dark translucent rounded panel (GD list style).
inline cocos2d::CCNode* makePanel(layout::Rect const& r, cocos2d::ccColor3B color, GLubyte opacity) {
    if (auto* panel = cocos2d::extension::CCScale9Sprite::create("square02_small.png", {0.f, 0.f, 40.f, 40.f})) {
        panel->setContentSize({r.w, r.h});
        panel->setAnchorPoint({0.f, 0.f});
        panel->setPosition({r.x, r.y});
        panel->setColor(color);
        panel->setOpacity(opacity);
        return panel;
    }
    auto* layer = cocos2d::CCLayerColor::create({color.r, color.g, color.b, opacity}, r.w, r.h);
    layer->setPosition({r.x, r.y});
    return layer;
}

// Median on-screen size of the buttons already in a menu (0 if none).
inline float siblingButtonSize(cocos2d::CCNode* menu) {
    if (!menu || menu->getChildrenCount() == 0) return 0.f;
    std::vector<float> sizes;
    for (auto* child : geode::cocos::CCArrayExt<cocos2d::CCNode*>(menu->getChildren())) {
        if (!child || !child->isVisible()) continue;
        auto const s = child->getScaledContentSize();
        float const m = std::max(s.width, s.height);
        if (m >= 12.f && m <= 72.f) sizes.push_back(m);
    }
    if (sizes.empty()) return 0.f;
    std::sort(sizes.begin(), sizes.end());
    return std::clamp(sizes[sizes.size() / 2], 18.f, 44.f);
}

// Round Zetkrieg button sized like its neighbours (pause menu / end screen).
// The sprite carries the scale and the menu item stays at scale 1, so column
// layouts compute the correct bounding box and the press animation returns to
// the layout's scale (see addToLayoutMenu).
inline CCMenuItemSpriteExtra* createLogoButton(cocos2d::CCNode* menu, cocos2d::CCNode* reference, cocos2d::CCObject* target,
                                               cocos2d::SEL_MenuHandler selector, float fallbackSize) {
    using namespace geode::prelude;
    float size = siblingButtonSize(menu);
    if (size <= 0.f) size = siblingButtonSize(reference);
    if (size <= 0.f) size = fallbackSize;

    cocos2d::CCNode* sprite = cocos2d::CCSprite::create("zk-logo-circle.png"_spr);
    if (!sprite) sprite = ButtonSprite::create("ZK", .6f);
    float const base = std::max(sprite->getContentWidth(), sprite->getContentHeight());
    if (base > 0.f) sprite->setScale(size / base);

    auto* btn = CCMenuItemSpriteExtra::create(sprite, target, selector);
    btn->setID("zetkrieg-button"_spr);
    return btn;
}

// Callbacks that rebuild the UI destroy the menu item that is still inside
// CCMenuItem::activate(). Keep it alive until the autorelease pool drains at
// the end of the frame (avoids a use-after-free that Android's Scudo
// allocator can turn into a crash).
inline void keepAliveThisFrame(cocos2d::CCObject* obj) {
    if (!obj) return;
    obj->retain();
    obj->autorelease();
}

inline void addToLayoutMenu(cocos2d::CCNode* menu, CCMenuItemSpriteExtra* btn) {
    menu->addChild(btn);
    menu->updateLayout();
    // If the layout had to scale items down, keep the press animation consistent.
    btn->m_baseScale = btn->getScale();
}

} // namespace zetkrieg::ui
