#pragma once

// ---------------------------------------------------------------------------
// In-game session info HUD + progress bar marker layout (pure C++).
//
// Everything here is independent of cocos2d so that the six HUD positions can
// be checked for every aspect ratio in tests/layout_tests.cpp:
//   - the HUD stays inside the screen with a safe margin
//   - it never covers GD's progress bar row (top center) or the pause button
//     (top right corner)
//   - in practice mode the bottom-right HUD moves above the checkpoint buttons
// ---------------------------------------------------------------------------

#include "PopupLayout.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace zetkrieg::ui::layout {

enum class HudPosition { TopLeft = 0, BottomLeft, TopRight, BottomRight, TopCenter, BottomCenter };
inline constexpr int HUD_POSITION_COUNT = 6;

inline char const* hudPositionName(HudPosition p) {
    switch (p) {
        case HudPosition::TopLeft: return "Top Left";
        case HudPosition::BottomLeft: return "Bottom Left";
        case HudPosition::TopRight: return "Top Right";
        case HudPosition::BottomRight: return "Bottom Right";
        case HudPosition::TopCenter: return "Top Center";
        default: return "Bottom Center";
    }
}

inline HudPosition hudPositionFromName(std::string const& name) {
    for (int i = 0; i < HUD_POSITION_COUNT; ++i) {
        if (name == hudPositionName(static_cast<HudPosition>(i))) return static_cast<HudPosition>(i);
    }
    return HudPosition::TopLeft;
}

inline HudPosition nextHudPosition(HudPosition p, int delta) {
    int i = (static_cast<int>(p) + delta) % HUD_POSITION_COUNT;
    if (i < 0) i += HUD_POSITION_COUNT;
    return static_cast<HudPosition>(i);
}

// Areas of the vanilla gameplay UI that the HUD must not cover (GD points).
inline constexpr float PROGRESS_ROW_HEIGHT = 20.f;    // progress bar + percentage label at the very top
inline constexpr float PAUSE_BUTTON_SIZE = 44.f;      // pause button in the top right corner
inline constexpr float PRACTICE_BUTTONS_HEIGHT = 52.f; // checkpoint buttons in the bottom right (practice mode)
inline constexpr float HUD_MARGIN = 8.f;

inline Rect progressRowRect(float winW, float winH) { return {0.f, winH - PROGRESS_ROW_HEIGHT, winW, PROGRESS_ROW_HEIGHT}; }
inline Rect pauseButtonRect(float winW, float winH) {
    return {winW - PAUSE_BUTTON_SIZE, winH - PAUSE_BUTTON_SIZE, PAUSE_BUTTON_SIZE, PAUSE_BUTTON_SIZE};
}
inline Rect practiceButtonsRect(float winW) { return {winW - 130.f, 0.f, 130.f, PRACTICE_BUTTONS_HEIGHT}; }

struct HudPlacement {
    Rect rect;            // rendered HUD bounds in bottom-left screen coordinates
    float anchorX = 0.f;  // 0 = left aligned lines, .5 = centered, 1 = right aligned
    float anchorY = 1.f;  // 1 = node hangs from its top edge, 0 = grows upwards

    // CCNode::setPosition refers to the point selected by its anchor. These
    // helpers keep that transform consistent with `rect` for every position.
    float nodePositionX() const { return rect.x + anchorX * rect.w; }
    float nodePositionY() const { return rect.y + anchorY * rect.h; }
    Rect boundsFromNodeAnchor() const {
        return {nodePositionX() - anchorX * rect.w, nodePositionY() - anchorY * rect.h, rect.w, rect.h};
    }
};

// Places a HUD block of size (w, h) for the given position. The block never
// leaves the screen: when it is larger than the available space it is clamped
// to the margins (and the caller fits the labels into the returned rect).
inline HudPlacement placeHud(float winW, float winH, HudPosition pos, float w, float h, bool practiceMode) {
    HudPlacement p;
    float const top = winH - PROGRESS_ROW_HEIGHT - 2.f;  // below the progress bar row
    float const bottom = HUD_MARGIN;
    float left = HUD_MARGIN;
    float right = winW - HUD_MARGIN;
    float blockTop = top;
    float blockBottom = bottom;

    bool const isTop = pos == HudPosition::TopLeft || pos == HudPosition::TopRight || pos == HudPosition::TopCenter;
    bool const isRight = pos == HudPosition::TopRight || pos == HudPosition::BottomRight;
    bool const isCenter = pos == HudPosition::TopCenter || pos == HudPosition::BottomCenter;

    if (pos == HudPosition::TopRight) right = winW - PAUSE_BUTTON_SIZE - 4.f; // stay clear of the pause button
    if (pos == HudPosition::BottomRight && practiceMode) blockBottom = PRACTICE_BUTTONS_HEIGHT + 2.f;

    float const availW = std::max(10.f, right - left);
    float const availH = std::max(10.f, blockTop - blockBottom);
    float const bw = std::min(w, availW);
    float const bh = std::min(h, availH);

    float x = left;
    if (isRight) x = right - bw;
    else if (isCenter) x = (winW - bw) * .5f;
    float const y = isTop ? blockTop - bh : blockBottom;

    p.rect = {x, y, bw, bh};
    p.anchorX = isRight ? 1.f : (isCenter ? .5f : 0.f);
    p.anchorY = isTop ? 1.f : 0.f;
    return p;
}

// ---------------------------------------------------------------------------
// Progress-bar goal: resolve only the selected session's end against the
// actual Start Positions in the loaded level. A stale profile must not draw a
// marker at a position that no longer exists. 100% is the level-end goal and
// does not require a StartPosObject.
// ---------------------------------------------------------------------------
inline std::optional<float> resolveSessionGoalPercent(float sessionGoal, std::vector<float> const& actualStartPositions,
                                                      float tolerance = 0.3f) {
    if (!std::isfinite(sessionGoal)) return std::nullopt;
    float const goal = std::clamp(sessionGoal, 0.f, 100.f);
    if (goal >= 99.95f) return 100.f;
    if (goal <= 0.05f) return std::nullopt;

    float const maxDistance = std::max(0.f, tolerance);
    float bestDistance = maxDistance;
    std::optional<float> resolved;
    for (float percent : actualStartPositions) {
        if (!std::isfinite(percent)) continue;
        float const candidate = std::clamp(percent, 0.f, 100.f);
        if (candidate <= 0.05f) continue; // the level start is not a useful goal marker
        float const distance = std::fabs(candidate - goal);
        if (distance <= bestDistance) {
            bestDistance = distance;
            resolved = candidate;
        }
    }
    return resolved;
}

// A compact callout attached to the lower end of the progress-bar marker.
// Cocos2d uses a bottom-left origin, so negative y values place the pointer
// and its label below the bar without touching the bar itself.
inline constexpr float GOAL_MARKER_LINE_OVERHANG = 2.f;
inline constexpr float GOAL_POINTER_HEIGHT = 4.5f;
inline constexpr float GOAL_POINTER_HALF_WIDTH = 3.5f;
inline constexpr float GOAL_POINTER_TEXT_GAP = 2.f;
inline constexpr float GOAL_LABEL_EDGE_PADDING = 6.f;

struct GoalCalloutLayout {
    float centerX = 0.f;
    float lineBottomY = 0.f;
    float triangleTipY = 0.f;
    float triangleBaseY = 0.f;
    float labelCenterY = 0.f;
    float labelScale = 0.f;
};

// Keeps the text centered on the marker and scales it only as much as needed
// to fit inside the visible horizontal safe area (including on phone screens).
inline GoalCalloutLayout goalCalloutLayout(float markerLocalX, float labelWidth, float labelHeight, float preferredScale,
                                           float markerWorldX, float worldUnitsPerLocalX, float safeLeftWorldX,
                                           float safeRightWorldX) {
    float scale = std::max(0.f, preferredScale);
    float const widthAtUnitScale = labelWidth * std::fabs(worldUnitsPerLocalX);
    if (widthAtUnitScale > 0.f) {
        float const halfRoom = std::max(0.f, std::min(markerWorldX - safeLeftWorldX, safeRightWorldX - markerWorldX));
        float const maxScale = (2.f * halfRoom) / widthAtUnitScale;
        scale = std::min(scale, maxScale);
    }

    float const lineBottomY = -GOAL_MARKER_LINE_OVERHANG;
    float const triangleTipY = lineBottomY;
    float const triangleBaseY = triangleTipY - GOAL_POINTER_HEIGHT;
    float const labelCenterY = triangleBaseY - GOAL_POINTER_TEXT_GAP - labelHeight * scale * .5f;
    return {markerLocalX, lineBottomY, triangleTipY, triangleBaseY, labelCenterY, scale};
}

} // namespace zetkrieg::ui::layout
