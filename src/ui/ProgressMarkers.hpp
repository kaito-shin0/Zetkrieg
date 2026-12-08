#pragma once

// One active-session goal marker on GD's level progress bar (PlayLayer::m_progressBar).
// The marker and its label are children of the bar, so they follow its position,
// scale and visibility (other mods that move or hide the bar keep working).
// Rebuilds remove the previous container before adding the current goal.

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <zetkrieg/ui/HudLayout.hpp>

#include "../store/ZetStore.hpp"
#include "../utils/StartPositions.hpp"

#include <algorithm>
#include <vector>

namespace zetkrieg::ui {

class ProgressMarkers {
public:
    static constexpr char const* CONTAINER_ID = "zetkrieg-markers";

    // Rebuilds the active session's goal from the current level's actual Start
    // Positions. `startPositions` comes from ZetPlayLayer's setup-time scan.
    // A nullptr profile, disabled setting, invalid cursor, or stale goal clears
    // the old UI and leaves no marker behind.
    static void rebuild(PlayLayer* pl, Profile* profile, std::vector<StartPosInfo> const& startPositions) {
        using namespace geode::prelude;
        if (!pl || !pl->m_progressBar) return;
        auto* bar = pl->m_progressBar;

        if (auto* old = bar->getChildByID(CONTAINER_ID)) old->removeFromParent();

        auto* store = ZetStore::get();
        if (!profile || !store->showIndicators() || pl->m_isPlatformer) return;
        auto const* session = store->currentSession(*profile);
        if (!session) return;

        std::vector<float> actualStartPercentages;
        actualStartPercentages.reserve(startPositions.size());
        for (auto const& start : startPositions) actualStartPercentages.push_back(start.percent);
        auto const goal = layout::resolveSessionGoalPercent(session->to, actualStartPercentages);
        if (!goal) return;

        // Fill geometry: the fill sprite begins `inset` points from the bar's
        // left edge and the available range ends at the mirrored inset.
        float const barW = bar->getContentWidth();
        float const barH = bar->getContentHeight();
        if (barW <= 0.f || barH <= 0.f) return;
        float inset = 2.5f;
        if (auto* fill = pl->m_progressFill) {
            float const x = fill->getPositionX();
            if (fill->getAnchorPoint().x < .01f && x > 0.f && x < barW * .25f) inset = x;
        }
        float const span = std::max(1.f, barW - 2.f * inset);
        float const goalX = inset + span * *goal / 100.f;

        auto* container = CCNode::create();
        container->setID(CONTAINER_ID);
        container->setContentSize(bar->getContentSize());
        container->setPosition({0.f, 0.f});
        container->setAnchorPoint({0.f, 0.f});
        bar->addChild(container, 10);

        ccColor3B const color = store->indicatorColor();
        float const markerW = 2.5f;
        float const markerH = barH + 4.f;
        auto* marker = CCLayerColor::create(ccc4(color.r, color.g, color.b, 255), markerW, markerH);
        marker->setPosition({goalX - markerW * .5f, (barH - markerH) * .5f});
        container->addChild(marker, 1);

        std::string const labelText = store->goalLabel();
        if (!labelText.empty()) {
            if (auto* label = CCLabelBMFont::create(labelText.c_str(), "bigFont.fnt")) {
                auto const labelSize = label->getContentSize();
                float scale = .45f;
                if (labelSize.width > 0.f) scale = std::min(scale, barW / labelSize.width);
                scale = std::max(scale, .1f);
                float const scaledHeight = labelSize.height * scale;
                float const labelY = barH + scaledHeight * .5f + 5.f;
                if (auto* shadow = CCLabelBMFont::create(labelText.c_str(), "bigFont.fnt")) {
                    shadow->setColor({0, 0, 0});
                    shadow->setOpacity(210);
                    shadow->setScale(scale);
                    shadow->setAnchorPoint({.5f, .5f});
                    shadow->setPosition({goalX + 1.f, labelY - 1.f});
                    container->addChild(shadow, 2);
                }
                label->setScale(scale);
                label->setAnchorPoint({.5f, .5f});
                label->setColor(color);
                label->setPosition({goalX, labelY});
                container->addChild(label, 3);
            }
        }
    }

    static void clear(PlayLayer* pl) {
        if (!pl || !pl->m_progressBar) return;
        if (auto* old = pl->m_progressBar->getChildByID(CONTAINER_ID)) old->removeFromParent();
    }
};

} // namespace zetkrieg::ui
