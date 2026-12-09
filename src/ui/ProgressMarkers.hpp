#pragma once

// One active-session goal marker on GD's level progress bar (PlayLayer::m_progressBar).
// The line, upward pointer and label are children of the bar, so the complete
// callout follows its position, scale and visibility (other mods that move or
// hide the bar keep working). Rebuilds remove the previous container first.

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <zetkrieg/ui/HudLayout.hpp>

#include "../store/ZetStore.hpp"
#include "../utils/StartPositions.hpp"

#include <algorithm>
#include <cmath>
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
        float const markerH = barH + 2.f * layout::GOAL_MARKER_LINE_OVERHANG;
        auto* marker = CCLayerColor::create(ccc4(color.r, color.g, color.b, 255), markerW, markerH);
        marker->setAnchorPoint({0.f, 0.f});
        marker->setPosition({goalX - markerW * .5f, -layout::GOAL_MARKER_LINE_OVERHANG});
        container->addChild(marker, 1);

        std::string const labelText = store->goalLabel();
        if (!labelText.empty()) {
            auto* label = CCLabelBMFont::create(labelText.c_str(), "bigFont.fnt");
            auto* shadow = CCLabelBMFont::create(labelText.c_str(), "bigFont.fnt");
            if (label && shadow) {
                auto const labelSize = label->getContentSize();
                auto* director = CCDirector::sharedDirector();
                auto const visibleOrigin = director->getVisibleOrigin();
                auto const visibleSize = director->getVisibleSize();
                auto const markerWorld = bar->convertToWorldSpace({goalX, 0.f});
                auto const nextWorld = bar->convertToWorldSpace({goalX + 1.f, 0.f});
                float const worldUnitsPerLocalX = std::fabs(nextWorld.x - markerWorld.x);
                auto const callout = layout::goalCalloutLayout(
                    goalX, labelSize.width, labelSize.height, .45f, markerWorld.x, worldUnitsPerLocalX,
                    visibleOrigin.x + layout::GOAL_LABEL_EDGE_PADDING,
                    visibleOrigin.x + visibleSize.width - layout::GOAL_LABEL_EDGE_PADDING);

                if (auto* pointer = CCDrawNode::create()) {
                    pointer->setContentSize(bar->getContentSize());
                    pointer->setAnchorPoint({0.f, 0.f});
                    pointer->setPosition({0.f, 0.f});
                    CCPoint vertices[3] = {
                        {callout.centerX, callout.triangleTipY},
                        {callout.centerX - layout::GOAL_POINTER_HALF_WIDTH, callout.triangleBaseY},
                        {callout.centerX + layout::GOAL_POINTER_HALF_WIDTH, callout.triangleBaseY},
                    };
                    ccColor4F const fillColor{color.r / 255.f, color.g / 255.f, color.b / 255.f, 1.f};
                    ccColor4F const outlineColor{0.f, 0.f, 0.f, .85f};
                    pointer->drawPolygon(vertices, 3, fillColor, .75f, outlineColor);
                    container->addChild(pointer, 2);
                }

                shadow->setColor({0, 0, 0});
                shadow->setOpacity(210);
                shadow->setScale(callout.labelScale);
                shadow->setAnchorPoint({.5f, .5f});
                shadow->setPosition({callout.centerX + 1.f, callout.labelCenterY - 1.f});
                container->addChild(shadow, 3);

                label->setScale(callout.labelScale);
                label->setAnchorPoint({.5f, .5f});
                label->setPosition({callout.centerX, callout.labelCenterY});
                applyGoalTextGradient(label, color);
                container->addChild(label, 4);
            }
        }
    }

    static void clear(PlayLayer* pl) {
        if (!pl || !pl->m_progressBar) return;
        if (auto* old = pl->m_progressBar->getChildByID(CONTAINER_ID)) old->removeFromParent();
    }

private:
    // bigFont.fnt is Geometry Dash's bold built-in bitmap font. Tint each
    // glyph along a subtle base-to-highlight ramp derived from the existing
    // marker-color setting, so customization stays synchronized.
    static void applyGoalTextGradient(cocos2d::CCLabelBMFont* label, cocos2d::ccColor3B baseColor) {
        using namespace geode::prelude;
        if (!label) return;
        label->setColor({255, 255, 255});
        label->setOpacity(255);

        auto* glyphs = label->getChildren();
        if (!glyphs) return;
        unsigned int const glyphCount = glyphs->count();
        for (unsigned int i = 0; i < glyphCount; ++i) {
            auto* glyph = typeinfo_cast<CCSprite*>(glyphs->objectAtIndex(i));
            if (!glyph) continue;
            float const t = glyphCount > 1 ? static_cast<float>(i) / static_cast<float>(glyphCount - 1) : .5f;
            float const highlight = .32f * t;
            auto blend = [highlight](GLubyte channel) {
                return static_cast<GLubyte>(static_cast<float>(channel) + (255.f - static_cast<float>(channel)) * highlight);
            };
            glyph->setColor({blend(baseColor.r), blend(baseColor.g), blend(baseColor.b)});
            glyph->setOpacity(255);
        }
    }
};

} // namespace zetkrieg::ui
