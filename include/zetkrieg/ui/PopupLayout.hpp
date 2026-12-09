#pragma once

// ---------------------------------------------------------------------------
// Zetkrieg popup layout (pure C++, no cocos2d dependency).
//
// Every rectangle the popup uses is computed here, in GD points, relative to
// the popup's bottom-left corner. The popup code only places nodes into these
// rectangles and fits labels into them, so "no overlap / nothing outside the
// popup / touch targets >= MIN_TOUCH" can be unit-tested for every screen
// aspect ratio (tests/layout_tests.cpp).
//
// GD keeps the design height at 320 points; the width depends on the aspect
// ratio (4:3 tablet = 426.7, 16:9 = 568.9, 20:9 = 711.1, 2.28:1 = 728.9 ...).
// ---------------------------------------------------------------------------

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace zetkrieg::ui::layout {

struct Rect {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;

    float maxX() const { return x + w; }
    float maxY() const { return y + h; }
    float midX() const { return x + w * .5f; }
    float midY() const { return y + h * .5f; }

    bool intersects(Rect const& o) const {
        constexpr float e = 1e-3f;
        return x < o.maxX() - e && o.x < maxX() - e && y < o.maxY() - e && o.y < maxY() - e;
    }
    bool contains(Rect const& o) const {
        constexpr float e = 1e-3f;
        return o.x >= x - e && o.maxX() <= maxX() + e && o.y >= y - e && o.maxY() <= maxY() + e;
    }
    Rect translated(float dx, float dy) const { return {x + dx, y + dy, w, h}; }
    // Rectangle of size (cw, ch) centered inside this one.
    Rect centered(float cw, float ch) const { return {midX() - cw * .5f, midY() - ch * .5f, cw, ch}; }
};

struct Slot {
    std::string name;
    Rect rect;
    bool touch = false; // must satisfy the minimum touch target size
};

inline constexpr int TAB_COUNT = 6;
inline constexpr float MIN_TOUCH = 28.f;     // minimum touch target (GD points, ~32-36 dp on phones)
inline constexpr float CLOSE_RADIUS = 18.f;  // Geode popup close button, centered on the top-left corner

inline constexpr float MAX_W = 440.f;
inline constexpr float MIN_W = 340.f;
inline constexpr float MAX_H = 270.f;
inline constexpr float MIN_H = 250.f;
inline constexpr float SIDE = 14.f;   // horizontal padding inside the popup
inline constexpr float FOOTER = 30.f; // status line area at the bottom
inline constexpr float HEADER = 66.f; // title + tab bar at the top
inline constexpr float TAB_H = 28.f;
inline constexpr float TAB_GAP = 3.f;
inline constexpr float TAB_SIDE = 8.f; // tab bar uses slightly less padding than the content

struct Frame {
    float width = 0.f, height = 0.f;
    float screenX = 0.f, screenY = 0.f; // popup bottom-left corner on screen
    Rect title, content, status, closeButton;
    std::array<Rect, TAB_COUNT> tabs{};
};

// Responsive popup frame. Keeps the corner close button fully on screen on
// every aspect ratio and never exceeds a comfortable reading width.
inline Frame computeFrame(float winW, float winH) {
    Frame f;
    f.width = std::clamp(winW - 2.f * (CLOSE_RADIUS + 2.f), MIN_W, MAX_W);
    f.height = std::clamp(winH - 2.f * (CLOSE_RADIUS + 4.f), MIN_H, MAX_H);
    f.screenX = (winW - f.width) * .5f;
    f.screenY = (winH - f.height) * .5f;

    float const w = f.width;
    float const h = f.height;
    f.closeButton = {-CLOSE_RADIUS, h - CLOSE_RADIUS, 2.f * CLOSE_RADIUS, 2.f * CLOSE_RADIUS};
    f.title = {w * .5f - 100.f, h - 27.f, 200.f, 20.f};

    float const tabW = (w - 2.f * TAB_SIDE - TAB_GAP * static_cast<float>(TAB_COUNT - 1)) / static_cast<float>(TAB_COUNT);
    float const tabY = h - 33.f - TAB_H;
    for (int i = 0; i < TAB_COUNT; ++i) {
        f.tabs[static_cast<std::size_t>(i)] = {TAB_SIDE + static_cast<float>(i) * (tabW + TAB_GAP), tabY, tabW, TAB_H};
    }
    f.content = {SIDE, FOOTER, w - 2.f * SIDE, h - HEADER - FOOTER};
    f.status = {20.f, 8.f, w - 40.f, 14.f};
    return f;
}

// ---------------------------------------------------------------------------
// Vertical stacking: items are placed from the top of `area` downwards.
// Extra space is distributed to gaps with a flex weight; when space is short,
// gaps shrink first (never below zero).
// ---------------------------------------------------------------------------
struct VItem {
    float height = 0.f;
    float gapBefore = 0.f;
    float flex = 0.f;
};

inline std::vector<Rect> stackDown(Rect const& area, std::vector<VItem> const& items) {
    float sumH = 0.f, sumGap = 0.f, sumFlex = 0.f;
    for (auto const& it : items) {
        sumH += it.height;
        sumGap += it.gapBefore;
        sumFlex += it.flex;
    }
    float const extra = area.h - sumH - sumGap;
    float gapScale = 1.f;
    if (extra < 0.f && sumGap > 0.f) gapScale = std::max(0.f, (sumGap + extra) / sumGap);

    std::vector<Rect> out;
    out.reserve(items.size());
    float cursor = area.maxY();
    for (auto const& it : items) {
        float gap = it.gapBefore * gapScale;
        if (extra > 0.f && sumFlex > 0.f) gap += extra * (it.flex / sumFlex);
        cursor -= gap;
        out.push_back({area.x, cursor - it.height, area.w, it.height});
        cursor -= it.height;
    }
    return out;
}

// Splits a row into columns with relative weights.
inline std::vector<Rect> splitRow(Rect const& row, std::vector<float> const& weights, float gap) {
    float total = 0.f;
    for (float wgt : weights) total += wgt;
    std::vector<Rect> out;
    if (weights.empty() || total <= 0.f) return out;
    float const usable = row.w - gap * static_cast<float>(weights.size() - 1);
    float x = row.x;
    for (float wgt : weights) {
        float const cw = usable * (wgt / total);
        out.push_back({x, row.y, cw, row.h});
        x += cw + gap;
    }
    return out;
}

// A toggle row: checkbox on the left, title (+ optional description) on the right.
struct ToggleRow {
    Rect row, toggle, title, description;
};

inline ToggleRow toggleRow(Rect const& row, bool withDescription) {
    ToggleRow t;
    t.row = row;
    t.toggle = {row.x + 2.f, row.midY() - 15.f, 30.f, 30.f};
    float const textX = row.x + 42.f;
    float const textW = row.maxX() - textX - 2.f;
    if (withDescription) {
        t.title = {textX, row.midY() + 1.f, textW, 15.f};
        t.description = {textX, row.midY() - 15.f, textW, 13.f};
    } else {
        t.title = {textX, row.midY() - 8.f, textW, 16.f};
    }
    return t;
}

// ---------------------------------------------------------------------------
// Tabs
// ---------------------------------------------------------------------------
struct EmptyState {
    Rect message, hint, button;
};

inline EmptyState emptyState(Rect const& c) {
    auto const r = stackDown(c, {{22.f, 34.f}, {12.f, 6.f}, {30.f, 16.f}});
    EmptyState e;
    e.message = r[0];
    e.hint = r[1];
    e.button = r[2].centered(std::min(180.f, c.w), 30.f);
    return e;
}

struct RunTab {
    Rect runTitle, sessionCounter, range, best, bar, stats1, stats2;
    Rect prev, next, jump, restartSession, restartRun;

    std::vector<Slot> slots() const {
        return {{"run.title", runTitle},       {"run.counter", sessionCounter}, {"run.range", range},
                {"run.best", best},            {"run.bar", bar},                {"run.stats1", stats1},
                {"run.stats2", stats2},        {"run.prev", prev, true},        {"run.next", next, true},
                {"run.jump", jump, true},      {"run.restartSession", restartSession, true},
                {"run.restartRun", restartRun, true}};
    }
};

inline RunTab runTab(Rect const& c) {
    auto const r = stackDown(c, {
                                    {20.f, 2.f},       // run / session counters
                                    {24.f, 4.f},       // session range + best
                                    {10.f, 6.f},       // session bar
                                    {12.f, 6.f},       // stats line 1
                                    {12.f, 2.f},       // stats line 2
                                    {30.f, 8.f, 1.f},  // navigation buttons (extra space above)
                                    {30.f, 6.f},       // restart buttons
                                });
    RunTab t;
    auto const row1 = splitRow(r[0], {58.f, 42.f}, 8.f);
    t.runTitle = row1[0];
    t.sessionCounter = row1[1];
    auto const row2 = splitRow(r[1], {60.f, 40.f}, 8.f);
    t.range = row2[0];
    t.best = row2[1];
    t.bar = r[2];
    t.stats1 = r[3];
    t.stats2 = r[4];
    auto const nav = splitRow(r[5], {1.f, 1.f, 1.2f}, 8.f);
    t.prev = nav[0];
    t.next = nav[1];
    t.jump = nav[2];
    auto const restart = splitRow(r[6], {1.f, 1.f}, 10.f);
    t.restartSession = restart[0];
    t.restartRun = restart[1];
    return t;
}

struct SessionsTab {
    Rect header, list;
    float cellHeight = 40.f;
    float cellGap = 4.f;
};

inline SessionsTab sessionsTab(Rect const& c) {
    SessionsTab t;
    t.header = {c.x, c.maxY() - 16.f, c.w, 16.f};
    t.list = {c.x, c.y, c.w, c.h - 22.f};
    return t;
}

struct SessionCell {
    Rect index, range, stats, select, complete, toggle;

    std::vector<Slot> slots() const {
        return {{"cell.index", index}, {"cell.range", range}, {"cell.stats", stats},
                {"cell.select", select, true}, {"cell.complete", complete, true}, {"cell.toggle", toggle, true}};
    }
};

inline SessionCell sessionCell(float width, float height) {
    SessionCell s;
    s.toggle = {width - 34.f, height * .5f - 15.f, 30.f, 30.f};
    s.complete = {s.toggle.x - 6.f - 56.f, height * .5f - 14.f, 56.f, 28.f};
    s.select = {s.complete.x - 6.f - 58.f, height * .5f - 14.f, 58.f, 28.f};
    s.index = {6.f, 0.f, 26.f, height};
    float const textX = 36.f;
    float const textW = s.select.x - 6.f - textX;
    s.range = {textX, height * .5f + 2.f, textW, 14.f};
    s.stats = {textX, height * .5f - 14.f, textW, 12.f};
    return s;
}

struct AutoJumpTab {
    std::array<ToggleRow, 3> rows;
    Rect footnote;

    std::vector<Slot> slots() const {
        std::vector<Slot> out;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            out.push_back({"autojump.toggle" + std::to_string(i), rows[i].toggle, true});
            out.push_back({"autojump.title" + std::to_string(i), rows[i].title});
            out.push_back({"autojump.desc" + std::to_string(i), rows[i].description});
        }
        out.push_back({"autojump.footnote", footnote});
        return out;
    }
};

inline AutoJumpTab autoJumpTab(Rect const& c) {
    auto const r = stackDown(c, {{38.f, 2.f}, {38.f, 6.f}, {38.f, 6.f}, {24.f, 8.f, 1.f}});
    AutoJumpTab t;
    for (std::size_t i = 0; i < 3; ++i) t.rows[i] = toggleRow(r[i], true);
    t.footnote = r[3];
    return t;
}

struct DiscordTab {
    ToggleRow enable, autoRecap;
    Rect webhookLabel, input, paste, send, test;

    std::vector<Slot> slots() const {
        return {{"discord.enableToggle", enable.toggle, true},
                {"discord.enableTitle", enable.title},
                {"discord.autoToggle", autoRecap.toggle, true},
                {"discord.autoTitle", autoRecap.title},
                {"discord.autoDesc", autoRecap.description},
                {"discord.webhookLabel", webhookLabel},
                {"discord.input", input, true},
                {"discord.paste", paste, true},
                {"discord.send", send, true},
                {"discord.test", test, true}};
    }
};

inline DiscordTab discordTab(Rect const& c) {
    auto const r = stackDown(c, {
                                    {32.f, 2.f},        // enable toggle
                                    {38.f, 4.f},        // auto recap toggle + description
                                    {12.f, 6.f},        // webhook label
                                    {30.f, 3.f},        // input + paste
                                    {30.f, 10.f, 1.f},  // send / test
                                });
    DiscordTab t;
    t.enable = toggleRow(r[0], false);
    t.autoRecap = toggleRow(r[1], true);
    t.webhookLabel = r[2];
    t.paste = {r[3].maxX() - 72.f, r[3].y, 72.f, 30.f};
    t.input = {r[3].x, r[3].y, r[3].w - 72.f - 8.f, 30.f};
    auto const buttons = splitRow(r[4], {1.f, 1.f}, 10.f);
    t.send = buttons[0];
    t.test = buttons[1];
    return t;
}

struct ProfileTab {
    Rect name, info1, info2, info3, detection, primary, secondary, help, author;
    bool hasSecondary = false;

    std::vector<Slot> slots() const {
        std::vector<Slot> out = {{"profile.name", name},       {"profile.info1", info1},
                                 {"profile.info2", info2},     {"profile.info3", info3},
                                 {"profile.detection", detection}, {"profile.primary", primary, true},
                                 {"profile.help", help, true}, {"profile.author", author}};
        if (hasSecondary) out.push_back({"profile.secondary", secondary, true});
        return out;
    }
};

inline ProfileTab profileTab(Rect const& c, bool hasProfile) {
    auto const r = stackDown(c, {
                                    {18.f, 0.f},        // level name
                                    {12.f, 4.f},        // info lines
                                    {12.f, 2.f},
                                    {12.f, 2.f},
                                    {12.f, 5.f},        // detection result
                                    {30.f, 8.f, 1.f},   // create / regenerate (+ delete)
                                    {28.f, 6.f},        // how it works
                                    {12.f, 5.f},        // author line
                                });
    ProfileTab t;
    t.name = r[0];
    t.info1 = r[1];
    t.info2 = r[2];
    t.info3 = r[3];
    t.detection = r[4];
    if (hasProfile) {
        auto const cols = splitRow(r[5].centered(std::min(r[5].w, 340.f), 30.f), {1.f, 1.f}, 12.f);
        t.primary = cols[0];
        t.secondary = cols[1];
        t.hasSecondary = true;
    } else {
        t.primary = r[5].centered(std::min(r[5].w, 190.f), 30.f);
    }
    t.help = r[6].centered(std::min(r[6].w, 150.f), 28.f);
    t.author = r[7];
    return t;
}

// Display tab: in-game HUD, progress bar markers, pause button.
struct DisplayTab {
    ToggleRow hud;          // "Session info during gameplay"
    Rect positionLabel, positionPrev, positionNext;
    ToggleRow markers;      // active-session goal marker
    Rect goalLabelTitle, goalLabelInput, resetGoalLabel;
    ToggleRow logo;         // "Zetkrieg button in the pause menu"
    Rect resetLogo;
    Rect hudColor, markerColor, settings;

    std::vector<Slot> slots() const {
        return {{"display.hudToggle", hud.toggle, true},       {"display.hudTitle", hud.title},
                {"display.positionLabel", positionLabel},       {"display.positionPrev", positionPrev, true},
                {"display.positionNext", positionNext, true},   {"display.markersToggle", markers.toggle, true},
                {"display.markersTitle", markers.title},        {"display.goalLabelTitle", goalLabelTitle},
                {"display.goalLabelInput", goalLabelInput, true}, {"display.resetGoalLabel", resetGoalLabel, true},
                {"display.logoToggle", logo.toggle, true},       {"display.logoTitle", logo.title},
                {"display.resetLogo", resetLogo, true},          {"display.hudColor", hudColor, true},
                {"display.markerColor", markerColor, true},      {"display.settings", settings, true}};
    }
};

inline DisplayTab displayTab(Rect const& c) {
    auto const r = stackDown(c, {
                                    {30.f, 0.f},       // HUD toggle + position controls
                                    {30.f, 1.f},       // active goal toggle
                                    {30.f, 1.f},       // editable goal text + reset
                                    {30.f, 1.f},       // logo toggle + reset button
                                    {30.f, 1.f, 1.f},  // color / settings buttons
                                });
    DisplayTab t;
    // Row 1: toggle on the left, position cycler on the right.
    float const cyclerW = std::min(190.f, r[0].w * .48f);
    Rect const cycler{r[0].maxX() - cyclerW, r[0].y, cyclerW, r[0].h};
    t.hud = toggleRow({r[0].x, r[0].y, r[0].w - cyclerW - 8.f, r[0].h}, false);
    t.positionPrev = {cycler.x, cycler.y, 30.f, 30.f};
    t.positionNext = {cycler.maxX() - 30.f, cycler.y, 30.f, 30.f};
    t.positionLabel = {cycler.x + 34.f, cycler.y + 8.f, cycler.w - 68.f, 14.f};
    // Row 2: active-session goal toggle.
    t.markers = toggleRow(r[1], false);
    // Row 3: goal label editor, centered between a short title and reset control.
    float constexpr labelTitleW = 52.f;
    float constexpr goalResetW = 60.f;
    t.goalLabelTitle = {r[2].x, r[2].y, labelTitleW, r[2].h};
    t.goalLabelInput = {r[2].x + labelTitleW + 4.f, r[2].y, r[2].w - labelTitleW - goalResetW - 10.f, r[2].h};
    t.resetGoalLabel = {r[2].maxX() - goalResetW, r[2].y, goalResetW, r[2].h};
    // Row 4: logo toggle + reset position.
    float const resetW = std::min(150.f, r[3].w * .4f);
    t.logo = toggleRow({r[3].x, r[3].y, r[3].w - resetW - 8.f, r[3].h}, false);
    t.resetLogo = {r[3].maxX() - resetW, r[3].y, resetW, 30.f};
    // Row 5: colors + mod settings.
    auto const cols = splitRow(r[4], {1.f, 1.f, 1.f}, 8.f);
    t.hudColor = cols[0];
    t.markerColor = cols[1];
    t.settings = cols[2];
    return t;
}

} // namespace zetkrieg::ui::layout
