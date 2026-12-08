// Zetkrieg popup layout tests - plain C++20, no Geode needed.
//   g++ -std=c++20 -Wall -Wextra -Iinclude tests/layout_tests.cpp -o layout_tests && ./layout_tests
//
// Verifies, for every common Android / iOS / desktop aspect ratio, that the
// popup fits on screen (including the corner close button), that no two
// elements overlap, that everything stays inside its container and that every
// interactive element is at least MIN_TOUCH points tall and wide.

#include <zetkrieg/ui/HudLayout.hpp>
#include <zetkrieg/ui/PopupLayout.hpp>

#include <cstdio>
#include <string>
#include <vector>

using namespace zetkrieg::ui::layout;

static int g_failed = 0;
static int g_passed = 0;

static void check(bool cond, std::string const& what) {
    if (cond) {
        g_passed++;
    } else {
        g_failed++;
        std::fprintf(stderr, "FAILED: %s\n", what.c_str());
    }
}

static std::string fmtRect(Rect const& r) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "{x=%.1f y=%.1f w=%.1f h=%.1f}", r.x, r.y, r.w, r.h);
    return buf;
}

static void checkSlots(std::string const& ctx, Rect const& container, std::vector<Slot> const& slots) {
    for (std::size_t i = 0; i < slots.size(); ++i) {
        auto const& a = slots[i];
        check(a.rect.w > 0.f && a.rect.h > 0.f, ctx + " " + a.name + " has a size " + fmtRect(a.rect));
        check(container.contains(a.rect), ctx + " " + a.name + " " + fmtRect(a.rect) + " inside " + fmtRect(container));
        if (a.touch) {
            check(a.rect.h >= MIN_TOUCH - 1e-3f && a.rect.w >= MIN_TOUCH - 1e-3f,
                  ctx + " " + a.name + " touch target >= " + std::to_string(MIN_TOUCH) + " " + fmtRect(a.rect));
        }
        for (std::size_t j = i + 1; j < slots.size(); ++j) {
            auto const& b = slots[j];
            check(!a.rect.intersects(b.rect), ctx + " " + a.name + " " + fmtRect(a.rect) + " overlaps " + b.name + " " + fmtRect(b.rect));
        }
    }
}

struct Screen {
    char const* name;
    float w;
    float h;
};

static std::string jsonRect(Rect const& r) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "[%.2f,%.2f,%.2f,%.2f]", r.x, r.y, r.w, r.h);
    return buf;
}

static std::string jsonSlots(std::vector<Slot> const& slots) {
    std::string out = "[";
    for (std::size_t i = 0; i < slots.size(); ++i) {
        if (i) out += ",";
        out += "{\"name\":\"" + slots[i].name + "\",\"r\":" + jsonRect(slots[i].rect) + ",\"touch\":" + (slots[i].touch ? "true" : "false") + "}";
    }
    return out + "]";
}

// Dumps the exact layout for the website preview (src/data/layout-preview.json).
static void dumpJson(std::vector<Screen> const& screens) {
    std::printf("[");
    for (std::size_t i = 0; i < screens.size(); ++i) {
        auto const& s = screens[i];
        Frame const f = computeFrame(s.w, s.h);
        std::vector<Slot> frameSlots = {{"title", f.title}, {"status", f.status}};
        for (int t = 0; t < TAB_COUNT; ++t) frameSlots.push_back({"tab" + std::to_string(t), f.tabs[static_cast<std::size_t>(t)], true});
        auto const sessions = sessionsTab(f.content);
        std::vector<Slot> sessionSlots = {{"header", sessions.header}};
        for (int c = 0; c < 4; ++c) {
            float const y = sessions.list.maxY() - static_cast<float>(c + 1) * sessions.cellHeight - static_cast<float>(c) * sessions.cellGap;
            if (y < sessions.list.y) break;
            for (auto sl : sessionCell(sessions.list.w, sessions.cellHeight).slots()) {
                sl.rect = sl.rect.translated(sessions.list.x, y);
                sl.name = "cell" + std::to_string(c) + "." + sl.name;
                sessionSlots.push_back(sl);
            }
        }
        std::string hud = "[";
        for (int pi = 0; pi < HUD_POSITION_COUNT; ++pi) {
            auto const pos = static_cast<HudPosition>(pi);
            auto const pl = placeHud(s.w, s.h, pos, 202.f, 72.f, false);
            if (pi) hud += ",";
            hud += std::string("{\"name\":\"") + hudPositionName(pos) + "\",\"r\":" + jsonRect(pl.rect) + ",\"ax\":" + std::to_string(pl.anchorX) + "}";
        }
        hud += "]";
        if (i) std::printf(",");
        std::printf("{\"name\":\"%s\",\"winW\":%.2f,\"winH\":%.2f,\"w\":%.2f,\"h\":%.2f,\"close\":%s,\"content\":%s,\"frame\":%s,"
                    "\"tabs\":{\"run\":%s,\"sessions\":%s,\"autojump\":%s,\"discord\":%s,\"display\":%s,\"profile\":%s},"
                    "\"hud\":%s,\"progressRow\":%s,\"pauseButton\":%s}",
                    s.name, s.w, s.h, f.width, f.height, jsonRect(f.closeButton).c_str(), jsonRect(f.content).c_str(), jsonSlots(frameSlots).c_str(),
                    jsonSlots(runTab(f.content).slots()).c_str(), jsonSlots(sessionSlots).c_str(), jsonSlots(autoJumpTab(f.content).slots()).c_str(),
                    jsonSlots(discordTab(f.content).slots()).c_str(), jsonSlots(displayTab(f.content).slots()).c_str(),
                    jsonSlots(profileTab(f.content, true).slots()).c_str(), hud.c_str(), jsonRect(progressRowRect(s.w, s.h)).c_str(),
                    jsonRect(pauseButtonRect(s.w, s.h)).c_str());
    }
    std::printf("]\n");
}

int main(int argc, char** argv) {
    // GD design height is 320 points; width follows the aspect ratio.
    std::vector<Screen> const screens = {
        {"5:4 desktop", 400.f, 320.f},       {"4:3 tablet", 426.67f, 320.f},   {"3:2", 480.f, 320.f},
        {"16:10 tablet", 512.f, 320.f},      {"16:9 phone", 568.89f, 320.f},   {"18:9 phone", 640.f, 320.f},
        {"19.5:9 phone", 693.33f, 320.f},    {"20:9 phone", 711.11f, 320.f},   {"2.28:1 (report device)", 728.89f, 320.f},
        {"21:9 phone", 746.67f, 320.f},      {"ultrawide", 853.33f, 320.f},
    };

    if (argc > 1 && std::string(argv[1]) == "--json") {
        dumpJson(screens);
        return 0;
    }

    for (auto const& s : screens) {
        std::string const ctx = std::string("[") + s.name + "]";
        Frame const f = computeFrame(s.w, s.h);
        Rect const popupLocal{0.f, 0.f, f.width, f.height};
        Rect const screen{0.f, 0.f, s.w, s.h};

        // Popup + close button fully on screen.
        check(screen.contains(popupLocal.translated(f.screenX, f.screenY)), ctx + " popup on screen");
        check(screen.contains(f.closeButton.translated(f.screenX, f.screenY)), ctx + " close button on screen");

        // Frame elements inside the popup and disjoint.
        std::vector<Slot> frameSlots = {{"title", f.title}, {"content", f.content}, {"status", f.status}};
        for (int i = 0; i < TAB_COUNT; ++i) frameSlots.push_back({"tab" + std::to_string(i), f.tabs[static_cast<std::size_t>(i)], true});
        checkSlots(ctx + " frame", popupLocal, frameSlots);
        for (auto const& sl : frameSlots) check(!sl.rect.intersects(f.closeButton), ctx + " " + sl.name + " clear of close button");

        // Tabs.
        checkSlots(ctx + " run", f.content, runTab(f.content).slots());
        auto const empty = emptyState(f.content);
        checkSlots(ctx + " run(empty)", f.content,
                   {{"message", empty.message}, {"hint", empty.hint}, {"button", empty.button, true}});

        auto const sessions = sessionsTab(f.content);
        checkSlots(ctx + " sessions", f.content, {{"header", sessions.header}, {"list", sessions.list}});
        check(sessions.list.h >= 3.f * sessions.cellHeight, ctx + " session list shows >= 3 cells");
        Rect const cellRect{0.f, 0.f, sessions.list.w, sessions.cellHeight};
        checkSlots(ctx + " session cell", cellRect, sessionCell(sessions.list.w, sessions.cellHeight).slots());
        check(sessionCell(sessions.list.w, sessions.cellHeight).range.w >= 120.f, ctx + " session text column wide enough beside manual checklist controls");

        checkSlots(ctx + " autojump", f.content, autoJumpTab(f.content).slots());
        checkSlots(ctx + " discord", f.content, discordTab(f.content).slots());
        check(discordTab(f.content).input.w >= 200.f, ctx + " webhook input wide enough");
        checkSlots(ctx + " profile(new)", f.content, profileTab(f.content, false).slots());
        checkSlots(ctx + " profile(existing)", f.content, profileTab(f.content, true).slots());

        checkSlots(ctx + " display", f.content, displayTab(f.content).slots());
        check(displayTab(f.content).positionLabel.w >= 60.f, ctx + " position label wide enough");

        // Readable minimum widths for button labels.
        auto const run = runTab(f.content);
        check(run.prev.w >= 90.f && run.jump.w >= 100.f, ctx + " navigation buttons wide enough");
        check(f.tabs[0].w >= 52.f, ctx + " tabs wide enough for labels");

        // In-game HUD: six positions, with and without practice mode. Check
        // the node's anchor-transformed bounds, not only the requested rect.
        Rect const screenRect{0.f, 0.f, s.w, s.h};
        for (int pi = 0; pi < HUD_POSITION_COUNT; ++pi) {
            auto const pos = static_cast<HudPosition>(pi);
            for (bool practice : {false, true}) {
                // Typical three-line block plus compact contrast panel and padding.
                auto const pl = placeHud(s.w, s.h, pos, 202.f, 72.f, practice);
                Rect const actual = pl.boundsFromNodeAnchor();
                std::string const hctx = ctx + " hud " + hudPositionName(pos) + (practice ? " (practice)" : "");
                check(std::fabs(actual.x - pl.rect.x) < 1e-3f && std::fabs(actual.y - pl.rect.y) < 1e-3f,
                      hctx + " node anchor produces requested bounds " + fmtRect(actual));
                check(screenRect.contains(actual), hctx + " inside the screen " + fmtRect(actual));
                check(!actual.intersects(progressRowRect(s.w, s.h)), hctx + " clear of the progress bar row");
                check(!actual.intersects(pauseButtonRect(s.w, s.h)), hctx + " clear of the pause button");
                check(actual.y >= HUD_MARGIN - 1e-3f, hctx + " bottom safe margin");
                check(actual.maxY() <= s.h - PROGRESS_ROW_HEIGHT - 2.f + 1e-3f, hctx + " top safe margin");
                if (practice && pos == HudPosition::BottomRight)
                    check(!actual.intersects(practiceButtonsRect(s.w)), hctx + " clear of the practice buttons");
                check(actual.w >= 150.f && actual.h >= 60.f, hctx + " not shrunk " + fmtRect(actual));
                check(actual.x >= HUD_MARGIN - 1e-3f && actual.maxX() <= s.w - HUD_MARGIN + 1e-3f, hctx + " horizontal margin");
            }
            check(hudPositionFromName(hudPositionName(pos)) == pos, "hud position name round trip");
        }
        // An oversized block is clamped into the available area instead of leaving the screen.
        auto const big = placeHud(s.w, s.h, HudPosition::BottomCenter, s.w * 2.f, s.h * 2.f, false);
        check(screenRect.contains(big.boundsFromNodeAnchor()), ctx + " oversized hud clamped");

        std::printf("%-24s popup %.0fx%.0f  content %.0fx%.0f  tab %.1f\n", s.name, f.width, f.height, f.content.w, f.content.h,
                    f.tabs[0].w);
    }

    // Goal callouts stay centered under the existing line, with the text below
    // the pointer and fitted to the visible screen on mobile/desktop widths.
    {
        for (auto const& s : screens) {
            float const barW = s.w * .84f;
            float const barLeft = (s.w - barW) * .5f;
            float const inset = 2.5f;
            float const span = barW - 2.f * inset;
            std::string const ctx = std::string("[") + s.name + "] goal callout";
            for (float percent : {1.f, 25.f, 50.f, 75.f, 99.f, 100.f}) {
                float const localX = inset + span * percent / 100.f;
                float const worldX = barLeft + localX;
                auto const callout = goalCalloutLayout(localX, 180.f, 24.f, .45f, worldX, 1.f, 6.f, s.w - 6.f);
                float const textHalfW = 90.f * callout.labelScale;
                float const textTop = callout.labelCenterY + 12.f * callout.labelScale;
                std::string const item = ctx + " at " + std::to_string(static_cast<int>(percent)) + "%";
                check(std::fabs(callout.centerX - localX) < 1e-4f, item + " text and pointer share marker center");
                check(std::fabs(callout.triangleTipY - callout.lineBottomY) < 1e-4f, item + " pointer touches line end");
                check(callout.triangleBaseY < callout.triangleTipY, item + " pointer faces upward");
                check(textTop < callout.triangleBaseY, item + " text is below the triangle");
                check(textTop < 0.f, item + " text clears the progress bar");
                check(callout.labelScale > 0.f && callout.labelScale <= .45f, item + " text scale is positive and capped");
                check(worldX - textHalfW >= 6.f - 1e-3f && worldX + textHalfW <= s.w - 6.f + 1e-3f,
                      item + " text stays inside horizontal safe margins");
            }
            float const endX = barLeft + inset + span;
            auto const longLabel = goalCalloutLayout(inset + span, 420.f, 24.f, .45f, endX, 1.f, 6.f, s.w - 6.f);
            check(longLabel.labelScale > 0.f && longLabel.labelScale < .45f, ctx + " long edge label scales down");
            check(endX - 210.f * longLabel.labelScale >= 6.f - 1e-3f &&
                      endX + 210.f * longLabel.labelScale <= s.w - 6.f + 1e-3f,
                  ctx + " long edge label remains visible");
        }
    }

    // Progress marker resolves only the selected session goal against actual
    // Start Positions; stale goals disappear and the level end remains valid.
    {
        auto first = resolveSessionGoalPercent(25.f, {25.f, 50.f, 75.f});
        check(first.has_value() && std::fabs(*first - 25.f) < 0.01f, "active session goal resolves to its actual start position");
        auto next = resolveSessionGoalPercent(50.f, {25.f, 50.f, 75.f});
        check(next.has_value() && std::fabs(*next - 50.f) < 0.01f, "session switch selects a single new goal");
        auto near = resolveSessionGoalPercent(49.8f, {25.f, 50.f, 75.f});
        check(near.has_value() && std::fabs(*near - 50.f) < 0.01f, "goal snaps to the actual start position");
        check(!resolveSessionGoalPercent(50.f, {25.f, 75.f}).has_value(), "stale goal with no actual start position is hidden");
        auto end = resolveSessionGoalPercent(100.f, {});
        check(end.has_value() && std::fabs(*end - 100.f) < 0.01f, "100 percent level-end goal needs no StartPosObject");
        check(!resolveSessionGoalPercent(NAN, {50.f}).has_value(), "non-finite goal is rejected");
        check(!resolveSessionGoalPercent(0.f, {0.f, 50.f}).has_value(), "level start is not a goal marker");
        check(nextHudPosition(HudPosition::BottomCenter, 1) == HudPosition::TopLeft, "position cycling wraps");
        check(nextHudPosition(HudPosition::TopLeft, -1) == HudPosition::BottomCenter, "position cycling wraps backwards");
    }

    // stackDown: gaps shrink before items overflow, flex receives extra space.
    {
        Rect const area{0.f, 0.f, 100.f, 50.f};
        auto const r = stackDown(area, {{20.f, 10.f}, {20.f, 10.f}});
        check(r[1].y >= -1e-3f, "stackDown shrinks gaps when space is short");
        auto const f = stackDown({0.f, 0.f, 100.f, 100.f}, {{20.f, 0.f}, {20.f, 0.f, 1.f}});
        check(f[1].y < 1e-3f && f[1].y > -1e-3f, "stackDown gives extra space to flex gaps");
    }

    std::printf("zetkrieg layout tests: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
