#include "SessionHud.hpp"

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
    for (int i = 0; i < LINES; ++i) {
        auto* shadow = CCLabelBMFont::create("", "bigFont.fnt");
        shadow->setColor({0, 0, 0});
        shadow->setOpacity(170);
        this->addChild(shadow, 0);
        auto* label = CCLabelBMFont::create("", "bigFont.fnt");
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
    texts[2] = session ? fmt::format("{} - {}", core::formatPercent(session->from), core::formatPercent(session->to)) : "-";
    texts[3] = profile->bestRun.valid()
                   ? fmt::format("BEST RUN: {} - {}", core::formatPercent2(profile->bestRun.from), core::formatPercent2(profile->bestRun.to))
                   : "BEST RUN: -";

    bool changed = !this->isVisible();
    for (int i = 0; i < LINES; ++i) {
        auto const idx = static_cast<std::size_t>(i);
        if (texts[idx] == m_texts[idx]) continue;
        m_texts[idx] = texts[idx];
        m_labels[idx]->setString(texts[idx].c_str());
        m_shadows[idx]->setString(texts[idx].c_str());
        changed = true;
    }
    this->setVisible(true);
    if (changed) this->relayout();
}

void SessionHud::applySettings(bool practiceMode) {
    m_practice = practiceMode;
    auto* store = ZetStore::get();
    m_scale = store->hudScale();
    auto const color = store->hudColor();
    for (auto* label : m_labels) label->setColor(color);
    if (!m_hasProfile || !store->showHud()) {
        this->setVisible(false);
        return;
    }
    this->setVisible(true);
    this->relayout();
}

void SessionHud::relayout() {
    // Measure the block at the configured scale.
    float const lineGap = 2.f;
    float maxW = 0.f;
    float lineH = 0.f;
    for (auto* label : m_labels) {
        label->setScale(m_scale);
        auto const size = label->getContentSize();
        maxW = std::max(maxW, size.width * m_scale);
        lineH = std::max(lineH, size.height * m_scale);
    }
    float const blockH = static_cast<float>(LINES) * lineH + static_cast<float>(LINES - 1) * lineGap;

    auto const win = CCDirector::sharedDirector()->getWinSize();
    auto const pos = layout::hudPositionFromName(ZetStore::get()->hudPositionName());
    auto const placed = layout::placeHud(win.width, win.height, pos, maxW, blockH, m_practice);

    // If the block does not fit (tiny screens / huge scale) shrink it uniformly.
    float fit = 1.f;
    if (maxW > placed.rect.w) fit = std::min(fit, placed.rect.w / maxW);
    if (blockH > placed.rect.h) fit = std::min(fit, placed.rect.h / blockH);
    float const scale = m_scale * fit;
    float const usedH = blockH * fit;
    float const usedLineH = lineH * fit;

    this->setContentSize({placed.rect.w, placed.rect.h});
    this->setAnchorPoint({placed.anchorX, placed.anchorY});
    this->setPosition({placed.nodePositionX(), placed.nodePositionY()});

    // Lines are stacked from the top of the block; horizontal alignment follows the anchor.
    float const anchorX = placed.anchorX;
    float const startY = placed.anchorY > .5f ? placed.rect.h : usedH;
    for (int i = 0; i < LINES; ++i) {
        auto const idx = static_cast<std::size_t>(i);
        float const y = startY - usedLineH * static_cast<float>(i) - lineGap * fit * static_cast<float>(i) - usedLineH * .5f;
        float const x = anchorX * placed.rect.w;
        for (auto* node : {m_shadows[idx], m_labels[idx]}) {
            node->setScale(scale);
            node->setAnchorPoint({anchorX, .5f});
            node->setPosition({x, y});
        }
        m_shadows[idx]->setPosition({x + 1.f, y - 1.f});
    }
}

} // namespace zetkrieg::ui
