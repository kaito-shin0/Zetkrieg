#include "SessionHud.hpp"

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace zetkrieg::ui {

SessionHud* SessionHud::create() {
    auto* ret = new SessionHud();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool SessionHud::init() {
    if (!CCNode::init()) return false;
    this->setID("session-hud"_spr);
    this->setAnchorPoint({0.f, 0.f});

    if (auto* panel = cocos2d::extension::CCScale9Sprite::create("square02_small.png", {0.f, 0.f, 40.f, 40.f})) {
        panel->setColor({0, 0, 0});
        panel->setOpacity(135);
        panel->setAnchorPoint({0.f, 0.f});
        this->addChild(panel, -1);
        m_backdrop = panel;
    } else {
        auto* panel = CCLayerColor::create({0, 0, 0, 135}, 1.f, 1.f);
        if (!panel) return false;
        panel->setAnchorPoint({0.f, 0.f});
        this->addChild(panel, -1);
        m_backdrop = panel;
    }

    for (int i = 0; i < LINES; ++i) {
        auto* shadow = CCLabelBMFont::create("", "bigFont.fnt");
        auto* label = CCLabelBMFont::create("", "bigFont.fnt");
        if (!shadow || !label) return false;

        shadow->setColor({0, 0, 0});
        shadow->setOpacity(210);
        this->addChild(shadow, 0);
        label->setOpacity(255);
        this->addChild(label, 1);
        m_shadows[static_cast<std::size_t>(i)] = shadow;
        m_labels[static_cast<std::size_t>(i)] = label;
    }
    this->setVisible(false);
    return true;
}

void SessionHud::refresh(Profile* profile) {
    auto* store = ZetStore::get();
    m_hasProfile = profile != nullptr;
    if (!profile || !store->showHud()) {
        this->setVisible(false);
        return;
    }
    auto const* run = store->currentRun(*profile);
    auto const* session = store->currentSession(*profile);
    auto const cursor = store->cursorOf(*profile);

    std::array<std::string, LINES> texts;
    texts[0] = run ? fmt::format("RUN: {}", run->number) : "RUN: -";
    texts[1] = session ? fmt::format("SESSION: {}", cursor.sessionIndex + 1) : "SESSION: -";
    texts[2] = session ? fmt::format("RANGE: {} - {}", core::formatPercent(session->from), core::formatPercent(session->to)) : "RANGE: -";

    for (int i = 0; i < LINES; ++i) {
        auto const idx = static_cast<std::size_t>(i);
        auto* label = m_labels[idx];
        auto* shadow = m_shadows[idx];
        if (!label || !shadow) continue;

        // Reset presentation state at the event-driven refresh boundary. This
        // prevents a stale visibility/opacity/scale state surviving a reset.
        label->setVisible(true);
        label->setOpacity(255);
        shadow->setVisible(true);
        shadow->setOpacity(210);

        if (texts[idx] != m_texts[idx]) {
            m_texts[idx] = texts[idx];
            label->setString(texts[idx].c_str());
            shadow->setString(texts[idx].c_str());
        }
    }
    this->setOpacity(255);
    this->setVisible(true);
    // Profile refreshes are infrequent (not per-frame); relayout also restores
    // label scale/position after any game-side UI reset, even when text is same.
    this->relayout();
}

void SessionHud::applySettings(bool practiceMode) {
    m_practice = practiceMode;
    auto* store = ZetStore::get();
    m_scale = store->hudScale();
    auto const color = store->hudColor();
    for (std::size_t i = 0; i < m_labels.size(); ++i) {
        if (m_labels[i]) {
            m_labels[i]->setColor(color);
            m_labels[i]->setOpacity(255);
            m_labels[i]->setVisible(true);
        }
        if (m_shadows[i]) {
            m_shadows[i]->setColor({0, 0, 0});
            m_shadows[i]->setOpacity(210);
            m_shadows[i]->setVisible(true);
        }
    }
    if (!m_hasProfile || !store->showHud()) {
        this->setVisible(false);
        return;
    }
    this->setOpacity(255);
    this->setVisible(true);
    this->relayout();
}

void SessionHud::relayoutIfWindowSizeChanged() {
    if (!m_hasProfile || !ZetStore::get()->showHud()) return;
    auto const win = CCDirector::sharedDirector()->getWinSize();
    if (std::fabs(win.width - m_lastWinW) < .5f && std::fabs(win.height - m_lastWinH) < .5f) return;
    this->relayout();
}

void SessionHud::relayout() {
    // Measure only the three active-session lines. Best Run remains tracked
    // and visible in the Run/Profile tabs, not duplicated in this compact HUD.
    float constexpr PAD_X = 6.f;
    float constexpr PAD_Y = 4.f;
    float const lineGap = 3.f;
    float maxW = 0.f;
    float lineH = 0.f;
    for (auto* label : m_labels) {
        if (!label) continue;
        label->setScale(m_scale);
        auto const size = label->getContentSize();
        maxW = std::max(maxW, size.width * m_scale);
        lineH = std::max(lineH, size.height * m_scale);
    }
    float const textBlockH = static_cast<float>(LINES) * lineH + static_cast<float>(LINES - 1) * lineGap;
    float const blockW = maxW + 2.f * PAD_X;
    float const blockH = textBlockH + 2.f * PAD_Y;

    auto const win = CCDirector::sharedDirector()->getWinSize();
    auto const pos = layout::hudPositionFromName(ZetStore::get()->hudPositionName());
    auto const placed = layout::placeHud(win.width, win.height, pos, blockW, blockH, m_practice);

    // If the block does not fit (tiny screens / large user scale) shrink only
    // the text uniformly; keep enough room for the panel padding.
    float fit = 1.f;
    float const availableTextW = std::max(1.f, placed.rect.w - 2.f * PAD_X);
    float const availableTextH = std::max(1.f, placed.rect.h - 2.f * PAD_Y);
    if (maxW > availableTextW) fit = std::min(fit, availableTextW / maxW);
    if (textBlockH > availableTextH) fit = std::min(fit, availableTextH / textBlockH);
    float const scale = m_scale * fit;
    float const usedH = textBlockH * fit;
    float const usedLineH = lineH * fit;

    this->setContentSize({placed.rect.w, placed.rect.h});
    this->setAnchorPoint({placed.anchorX, placed.anchorY});
    this->setPosition({placed.nodePositionX(), placed.nodePositionY()});
    if (m_backdrop) {
        m_backdrop->setContentSize({placed.rect.w, placed.rect.h});
        m_backdrop->setAnchorPoint({0.f, 0.f});
        m_backdrop->setPosition({0.f, 0.f});
        m_backdrop->setVisible(true);
    }

    // Align the first line to the selected edge; keep the range as the most
    // visually prominent line while preserving a consistent font and color.
    float const anchorX = placed.anchorX;
    float const startY = placed.anchorY > .5f ? placed.rect.h - PAD_Y : PAD_Y + usedH;
    float const x = anchorX < .01f ? PAD_X : (anchorX > .99f ? placed.rect.w - PAD_X : placed.rect.w * .5f);
    for (int i = 0; i < LINES; ++i) {
        auto const idx = static_cast<std::size_t>(i);
        float const y = startY - usedLineH * static_cast<float>(i) - lineGap * fit * static_cast<float>(i) - usedLineH * .5f;
        for (auto* node : {m_shadows[idx], m_labels[idx]}) {
            if (!node) continue;
            node->setScale(scale);
            node->setAnchorPoint({anchorX, .5f});
            node->setPosition({x, y});
            node->setVisible(true);
        }
        if (m_shadows[idx]) {
            m_shadows[idx]->setPosition({x + 1.f, y - 1.f});
            m_shadows[idx]->setOpacity(210);
        }
        if (m_labels[idx]) m_labels[idx]->setOpacity(255);
    }
    m_lastWinW = win.width;
    m_lastWinH = win.height;
}

} // namespace zetkrieg::ui
