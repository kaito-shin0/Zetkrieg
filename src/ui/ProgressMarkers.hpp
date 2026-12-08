#pragma once

// Session markers on GD's level progress bar (PlayLayer::m_progressBar).
//
// The markers are children of the bar sprite, so they follow its position,
// scale and visibility (other mods that move or hide the bar keep working).
// They are rebuilt only when the profile / cursor / settings change.

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <zetkrieg/ui/HudLayout.hpp>

#include "../store/ZetStore.hpp"

#include <algorithm>
#include <vector>

namespace zetkrieg::ui {

class ProgressMarkers {
public:
    static constexpr char const* CONTAINER_ID = "zetkrieg-markers";

    // Rebuilds the markers for the profile's current run. nullptr clears them.
    static void rebuild(PlayLayer* pl, Profile* profile) {
        using namespace geode::prelude;
        if (!pl || !pl->m_progressBar) return;
        auto* bar = pl->m_progressBar;

        if (auto* old = bar->getChildByID(CONTAINER_ID)) old->removeFromParent();

        auto* store = ZetStore::get();
        if (!profile || !store->showIndicators() || pl->m_isPlatformer) return;
        auto const* run = store->currentRun(*profile);
        auto const* session = store->currentSession(*profile);
        if (!run || !session) return;

        // Fill geometry: the fill sprite starts `inset` points from the bar's
        // left edge and spans to the mirrored inset on the right.
        float const barW = bar->getContentWidth();
        float const barH = bar->getContentHeight();
        if (barW <= 0.f || barH <= 0.f) return;
        float inset = 2.5f;
        if (auto* fill = pl->m_progressFill) {
            float const x = fill->getPositionX();
            if (fill->getAnchorPoint().x < .01f && x > 0.f && x < barW * .25f) inset = x;
        }
        float const span = std::max(1.f, barW - 2.f * inset);
        auto const toX = [&](float percent) { return inset + span * std::clamp(percent, 0.f, 100.f) / 100.f; };

        std::vector<float> ends;
        ends.reserve(run->sessions.size());
        for (auto const& s : run->sessions)
            if (s.consider) ends.push_back(s.to);
        // Merge ends closer than ~1 marker width (percent of the bar).
        float const minGap = std::max(.6f, 3.f / span * 100.f);
        auto const markers = layout::buildMarkers(ends, session->to, minGap);

        auto* container = CCNode::create();
        container->setID(CONTAINER_ID);
        container->setContentSize(bar->getContentSize());
        container->setPosition({0.f, 0.f});
        container->setAnchorPoint({0.f, 0.f});
        bar->addChild(container, 10);

        ccColor3B const color = store->indicatorColor();

        // Current session: translucent band from `from` to `to`.
        float const x0 = toX(session->from);
        float const x1 = toX(session->to);
        if (x1 - x0 > 1.f) {
            auto* band = CCLayerColor::create(ccc4(color.r, color.g, color.b, 70), x1 - x0, std::max(1.f, barH - 2.f));
            band->setPosition({x0, 1.f});
            container->addChild(band, 0);
        }

        for (auto const& m : markers) {
            float const w = m.merged > 1 ? 3.f : 2.f;
            float const h = m.current ? barH + 4.f : barH + 1.f;
            auto* mark = CCLayerColor::create(ccc4(color.r, color.g, color.b, m.current ? 255 : 215), w, h);
            mark->setPosition({toX(m.percent) - w * .5f, (barH - h) * .5f});
            container->addChild(mark, 1);
        }
    }

    static void clear(PlayLayer* pl) {
        if (!pl || !pl->m_progressBar) return;
        if (auto* old = pl->m_progressBar->getChildByID(CONTAINER_ID)) old->removeFromParent();
    }
};

} // namespace zetkrieg::ui
