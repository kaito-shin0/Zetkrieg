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
    Rect rect;            // where the HUD block ends up (bottom-left origin)
    float anchorX = 0.f;  // 0 = left aligned lines, .5 = centered, 1 = right aligned
    float anchorY = 1.f;  // 1 = block hangs from its top edge, 0 = grows upwards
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
// Progress bar markers: one marker per session end of the current run.
// Ends closer than `minGapPercent` are merged into one (slightly wider) marker
// so that dense start positions never draw overlapping markers.
// ---------------------------------------------------------------------------
struct Marker {
    float percent = 0.f; // 0..100
    int merged = 1;      // how many session ends share this marker
    bool current = false; // the current session ends here
};

inline std::vector<Marker> buildMarkers(std::vector<float> ends, float currentEnd, float minGapPercent) {
    std::vector<Marker> out;
    std::vector<float> clean;
    for (float e : ends) {
        if (!std::isfinite(e)) continue;
        if (e <= 0.05f || e >= 99.95f) continue; // the bar edges are not markers
        clean.push_back(std::clamp(e, 0.f, 100.f));
    }
    std::sort(clean.begin(), clean.end());
    for (float e : clean) {
        bool const isCurrent = std::fabs(e - currentEnd) < 0.01f;
        if (!out.empty() && e - out.back().percent < minGapPercent) {
            Marker& m = out.back();
            // keep the merged marker centered between the ends it represents
            m.percent = (m.percent * static_cast<float>(m.merged) + e) / static_cast<float>(m.merged + 1);
            m.merged++;
            m.current = m.current || isCurrent;
        } else {
            out.push_back({e, 1, isCurrent});
        }
    }
    return out;
}

} // namespace zetkrieg::ui::layout
