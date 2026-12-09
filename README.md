# Zetkrieg

**By: KaitoShin0** · mod id `kaito.zetkrieg` · v1.1.5

**Zetkrieg** is a Geometry Dash [Geode](https://geode-sdk.org) mod that recreates the
[Blitzkrieg](https://github.com/ZhulinskiiDanil/blitzkrieg) practice-tracker workflow and adds:

1. **Reliable session completion** – frame-by-frame target crossing plus a per-session manual checklist for missed events.
2. **Run & session management** – explicit current run / session cursor, restart run / restart session, automatic session jumping.
3. **Discord run recaps** – automatic and manual reports with session attempts, the selected run's best attempt, and the profile-wide overall best, each with percentage-point distance.
4. **GitHub Actions compilation** – a downloadable `.geode` file without a local toolchain.

Targets **Geode 6.1.0 / Geometry Dash 2.2091**. **Android 64-bit (arm64-v8a) is the primary platform**;
Windows, macOS, iOS and Android 32-bit are built as well.

## v1.1.5 (run-scoped best attempts and clearer recaps)

- Every assigned gameplay attempt updates a best attempt stored on its specific run. The attempt's actual start and furthest end stay together; a farther end wins, with a longer range as the tie-breaker.
- **Best Run in This Run** is separate from the persistent profile-wide **Overall Best Run**. Restarting a run clears only its run-scoped best; restarting a session or manually checking a session does not create an attempt or erase it.
- Existing v1.1.4 profiles keep their historical overall best. Their per-run best starts as **Not recorded** and fills from newly assigned attempts, because older session summaries cannot reliably reconstruct one exact attempt.
- Automatic completion recaps and manual recaps now show both best-attempt ranges, each formatted as `start% – end% (distance%)`. Distance is `end − start` percentage points.
- Existing frame-crossing session completion, one-time success notifications, run snapshots, manual-completion labels, and webhook branding are retained.

## v1.1.4 (reliable session completion and recap controls)

- Session completion is now sampled every gameplay update against the actual configured target Start Position. A below-to-at-or-above crossing completes the active session even when one frame skips past the exact target; resets re-baseline progress to avoid false positives.
- Automatic and manual completion use the same idempotent progression operation. Completed state and manual provenance are saved immediately; manual checks do not increment Session Attempts or Run Attempts.
- The Sessions tab has a per-session **Mark** action and shows whether a completed session was marked automatically or manually. Newly completed sessions display a short Geometry Dash toast, with duplicate completions suppressed.
- Automatic run recaps omit **Current Session**; manually requested recaps retain it. Session result lines distinguish automatic `✓` from `| Manual ✓` completion.
- Attempt stats stay assigned to the session matched to the active Start Position even if the session completes before the attempt ends; an unfinished attempt is not double-counted when the run closes mid-life.

## v1.1.3 (Discord recap accuracy and best-attempt ranges)

- Automatic Discord recaps now use the existing run-completion outcome only, with persistent duplicate protection and a queue for in-flight webhook requests. Deaths, ordinary session passes, and restarts do not trigger completed-run recaps.
- Session rows report their own attempts through first completion; unfinished sessions show their current attempt count and **In Progress**. Run attempts and playtime are tracked independently, with legacy profile totals migrated from session counters.
- Removed Session Start, Session End, and Session Duration from recap embeds while retaining Current Session, Run Attempts, and Run Playtime. Completion recaps use a snapshot of the run just completed, even after the cursor advances.
- Overall Best Run reports the start and furthest progress of one attempt, compares furthest end first and range length second, and remains in the existing persistent per-level profile storage.
- Long session lists are split into Discord fields without breaking lines; the hard embed limit is reported explicitly instead of silently truncating text.

## v1.1.2 (Geometry Dash-style session goal callout)

- The active-session goal keeps its existing vertical line and now places a small upward-pointing triangle and editable label directly below it, centered as one callout.
- Uses the built-in bold `bigFont.fnt`, a restrained dark shadow, and a subtle gradient from the user-selected marker color toward a lighter highlight. The line and pointer retain the selected marker color; no external font or extra color setting is required.
- Callout sizing fits the visible horizontal safe area, and pure layout tests cover the line/pointer/text order and edge fitting across phone, tablet, and desktop aspect ratios.

## v1.1.1 (HUD polish and lifecycle hardening)

- The in-game session HUD is now a compact three-line RUN / SESSION / RANGE block; the redundant BEST RUN line is removed without changing best-run tracking, persistence, or the existing Discord recap output.
- HUD labels restore their visible opacity/scale/position at event-driven refreshes, and the existing HUD node is retained and reattached if a parent change is detected during a reset or start-position switch. The HUD is not recreated per frame.
- The HUD relayouts on screen-size changes, keeps mobile-safe bounds, and uses a restrained dark shadow for contrast.
- The original disappearing-text report still needs in-game confirmation; the lifecycle changes are preventive hardening rather than a verified root-cause fix.

## v1.1.0 (new features + fixes)

| Feature | Where | Notes |
| --- | --- | --- |
| Active session goal marker | `src/ui/ProgressMarkers.hpp`, `HudLayout.hpp::resolveSessionGoalPercent` | One marker for the selected session, matched to the loaded level's actual Start Positions; editable persistent `Goal!` label follows the marker color; old marker UI is replaced on refresh |
| Movable pause-menu button | `src/ui/DragLogoMenu.*` | 6 pt drag threshold, clamped to the screen, saved as window fractions (`logo-position`), hide via `show-pause-button`, reset in the Display tab |
| In-game session info | `src/ui/SessionHud.*`, `HudLayout.hpp::placeHud` | RUN / SESSION / range / BEST RUN; 6 anchor-correct positions (`hud-position`), color (`hud-color`), size (`hud-scale`); responsive safe margins; event driven |
| Best run | `Progression.hpp::BestRun` | Higher end wins, equal end → longer range, never overwritten by a worse attempt; stored per profile |
| Display tab | `src/ui/ZetkriegPopup.cpp` | Toggles, position cycler, editable goal text with reset, color pickers (`geode::ColorPickPopup`), All Settings |

Fixes: the Sessions list was positioned by its center (Geode 6 `ScrollLayer` anchor) and spilled outside the popup;
the pause button fell back to a fixed spot because Node IDs was not installed (`geode.node-ids` is now a dependency).

## v1.0.1 fixes (Android / mobile)

| Bug | Root cause | Fix |
| --- | --- | --- |
| Level music stopped after Jump Now, finishing a session, switching sessions, Auto Jump | Zetkrieg switched start positions with `setActiveStartPosObject` + plain `resetLevel()`. GD's own switch (`PlayLayer::switchToStartPosObject`, decompiled in geode-sdk/bindings) also calls `resetLevelFromStart()`, `updateVisibility(0)`, `updateCamera(0)`, `updateTestModeLabel()` and **`startMusic()`** | All switches go through one `switchStartPos()` that performs exactly GD's sequence; Jump Now resumes through the vanilla pause menu first |
| Orbs frozen / not animating | Orbs use `GameObject::m_usesAudioScale` and pulse with the music metering (`FMODAudioEngine::m_pulse1..3`); no music meant no pulse. The level state was also not rebuilt from the start | Fixed by the switch above (music + `resetLevelFromStart` + visibility refresh); no forced animations |
| Pause button too big, misaligned, overlapping | Fixed 0.8 item scale on a Medium circle sprite inside Node IDs' 40 pt wide column layout; fixed `m_baseScale` undid the layout scale after presses | Round sprite sized like the neighbouring buttons (median), item scale 1, `m_baseScale` synced after `updateLayout()` |
| Popup: title behind tabs, tabs touching, overlapping/oversized buttons | Hard-coded positions for a 420x250 desktop layout, `ButtonSprite` sizes that grow with the label | Responsive layout computed in `include/zetkrieg/ui/PopupLayout.hpp`, unit-tested for 11 aspect ratios (no overlaps, >= 28 pt touch targets, close button on screen) |
| Missing arrows in labels | GD bitmap fonts contain no unicode arrows | ASCII labels in game, arrows only in Discord embeds |
| Possible crash on tab switch / select | UI rebuilt inside the tapped item's `activate()` (use-after-free, Android Scudo) | Sender kept alive until the end of the frame |
| Storage write on every death | `Mod::saveData()` after every attempt | Per-profile save keys, writes on pause / level exit / app background / at most once a minute |

---

## How it works (Blitzkrieg method)

Zetkrieg uses the Blitzkrieg terminology mapped as follows:

| Zetkrieg | Blitzkrieg | Meaning |
| --- | --- | --- |
| Run | Stage | one "level" of the training ladder |
| Session | Range | a `from% → to%` segment between two start positions |
| Attempt | Run | one gameplay attempt |

With sorted start positions `S = [0, s1, s2, …, 100]`, **Run k contains every window of k consecutive
segments** (sliding, overlapping windows – exactly what Blitzkrieg's `generateStages` does):

```
Start positions: 25%, 50%, 75%
Run 1: 0→25, 25→50, 50→75, 75→100
Run 2: 0→50, 25→75, 50→100
Run 3: 0→75, 25→100
Run 4: 0→100
```

Every attempt is assigned to **exactly one session**: when the active Start Position matches an unfinished session, that session is frozen for the attempt's stats; otherwise the existing first-open-run touched/coverage selector is used. During play, the tracker samples continuous progress and immediately marks that session complete when progress crosses its configured target Start Position. The Sessions tab's manual **Mark** action uses the same completion operation. A run is complete when every enabled session has been completed automatically or manually.

## Quick start

1. Open a level that has start positions (12–18 is a good amount) and pause it.
2. Press the **Zetkrieg** button in the pause menu → **Profile** tab → **Create Profile**.
   The runs are generated from the detected start positions.
3. Play. The **Run** tab shows the current run / session, attempts, playtime and best progress.
4. Optional: enable **Auto Jump** so the start position always matches the current session.
5. Optional: configure a **Discord webhook** to receive recaps.

The pause menu and the level info page replace the practice bar with the Zetkrieg progression bar
(`Run X/Y Sessions A/B`), like Blitzkrieg.

## Features in detail

### Run & session management (Run / Sessions tabs)
* Current run number, current session number, total sessions, session start → end, best progress.
* Attempts and playtime per session, per run and for the whole profile; best attempt from 0%.
* **Prev / Next** session (relative to the navigation order), **Select** any session, **Mark** a session manually complete, enable / disable sessions.
* **Restart Session** and **Restart Run** (confirmation required).
* Everything is persisted immediately in the mod's save data.

### Auto Jump (Auto Jump tab / mod settings)
* **Enable Auto Jump** – switch to the start position of the current session.
* **Navigation Direction** – *Forward* (oldest → newest) or *Reverse* (newest → oldest).
* **Automatic Progression** – after the current session is passed, move to the next one in that order
  (wraps inside the run, then moves on to the next run).
* Switches are **queued and applied on the next reset** – a running attempt is never interrupted.
  "Jump Now" uses the game's own *restart from start* path of the pause menu.
* Duplicate transitions are prevented (a request is dropped when the start position already matches),
  there is no wrap-around at the first/last session for manual navigation, disabled sessions are skipped,
  and missing / moved start positions produce a warning instead of a wrong jump.

### Discord recaps (Discord tab / mod settings)
* **Enable Discord Integration**, **Webhook URL**, **Automatically Send Recap**, **Send Recap Now**, **Test Webhook**.
* Automatic recaps fire once when every enabled session in a run is complete, whether by live target crossing
  or manual correction; deaths, ordinary restarts, and session changes alone do not send a recap. A persistent
  completion-sequence key prevents duplicate sends, and auto recaps queue behind an in-flight request.
* The embed reports the completed run's own totals, each session's actual attempts and status (`✓`,
  `| Manual ✓`, or **In Progress**), the profile-wide best single-attempt `from → to` range, Run Attempts,
  Run Playtime, and completion status. **Current Session** is included only in manually requested recaps;
  session start/end/duration remain omitted.
* Requests remain asynchronous (`geode::async::TaskHolder` + `web::WebRequest`); invalid URLs are
  rejected before sending, network / HTTP errors are reported in-game, and the webhook URL is never logged.

### Blitzkrieg behaviour kept
Attempt tracking on `resetLevel` / `destroyPlayer` / `levelComplete`, one-attempt-one-session assignment,
session / run "checked" state, consider (enable/disable) flags, practice-mode ignore setting, noclip
detection (attempts where the player did not actually die are ignored), progression bar, popup from
pause menu and end screen.

## Installation

1. Download the **`zetkrieg-android64`** artifact from Actions (or `kaito.zetkrieg.geode` from a Release) and, if downloaded as an artifact ZIP, extract that outer ZIP first.
2. Put `kaito.zetkrieg.geode` into `<Geometry Dash>/geode/mods/` or choose it in *Geode → Mods → Install from file*.
3. Start the game.

## Building with GitHub Actions (no local toolchain)

1. Open **Actions → Build Zetkrieg → Run workflow** (pushes and pull requests also run CI).
2. Wait for `core-tests` and **`Android64 (arm64-v8a) - primary`**.
3. Download **`zetkrieg-android64`** for the Android-first package. The separate **`zetkrieg-geode`** artifact contains the platforms that built.
4. A version tag matching `mod.json` (for example `v1.1.5`) creates a Release only after every platform job succeeds.

The workflow uses the official `geode-sdk/build-geode-mod` action, selects Geode SDK from `mod.json`, explicitly builds target `Android64` with the Android NDK's `arm64-v8a` ABI, and uploads the verified `.geode` file as `kaito.zetkrieg.geode`.

The `dependencies` manifest field uses the Geode 6 object-map format. The old array form was still accepted by the CLI during packaging, but is not accepted by the Geode 6 runtime metadata parser; it could therefore produce a ZIP that looked like a package to build tooling but was rejected by Geode as invalid. `ci/verify_geode.py` now rejects that legacy form and validates the package root layout, manifest, referenced sprite resources, ZIP CRCs, and binary formats. Android64 artifacts must contain only the root-level `kaito.zetkrieg.android64.so`, verified as an **ELF64 little-endian AArch64 shared object** (arm64-v8a). The all-platform package uses standard DEFLATE compression so CI can CRC-check every entry.

These checks verify compilation/package output, archive integrity, manifest compatibility, and the Android binary's ELF architecture. They are not a substitute for an on-device install/load test; no physical Android device or Geode Android runtime is available in this build environment, so device installation is not claimed as verified.

## Compile check without a device (what was done for v1.1.0)

The Geode-dependent sources were semantically checked against the real Geode 6.1.0 SDK in the Android64
configuration (bindings generated with Geode's own codegen for GD 2.2091, clang 18, `-std=c++23 -fsyntax-only`).
All eight translation units pass; the only compile error found and fixed was a generic lambda passed to
`listenForSettingChanges` in `src/main.cpp` (Geode derives the callback type from `operator()`, which a
generic lambda does not have).

## Building locally

```bash
# Geode CLI + SDK: https://docs.geode-sdk.org/getting-started/
geode sdk install && geode sdk install-binaries
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
# -> build/kaito.zetkrieg.geode

# Core unit tests (no Geode required)
g++ -std=c++20 -Wall -Wextra -Iinclude tests/core_tests.cpp -o core_tests && ./core_tests
g++ -std=c++20 -Wall -Wextra -Iinclude tests/layout_tests.cpp -o layout_tests && ./layout_tests
```

## Project structure

```
mod.json                      Geode manifest + settings
CMakeLists.txt
include/zetkrieg/core/        Progression.hpp (runs/sessions/assignment/navigation), Recap.hpp (Discord model)
src/main.cpp
src/store/ZetStore.*          profiles, cursor, persistence, settings access
src/hooks/PlayLayerHook.cpp   attempt tracking, Auto Jump
src/hooks/LayerHooks.cpp      pause menu / end screen buttons, progression bars
src/net/DiscordRecap.*        webhook sending
src/ui/ZetkriegPopup.*        main popup (Run / Sessions / Auto Jump / Discord / Profile)
src/ui/ProgressionBar.hpp
src/utils/                    LevelKey.hpp, StartPositions.hpp
tests/core_tests.cpp          270 checks for the core
resources/zk-logo.png         button sprite
.github/workflows/build.yml   CI / release
```

## Known limitations

* Local (editor) levels are keyed by level name because they have no level ID.
* One profile per level (Blitzkrieg's multi-level profile linking, backups, goals, graphs, news and the
  curated start-position browser are not part of Zetkrieg).
* Speedhack detection is not implemented (noclip detection is).
* Percentages follow the game: time based for levels saved in 2.2 (`m_timestamp > 0`), position based otherwise.
  Mods that change `getCurrentPercent` (e.g. 2.1 percentage toggles) should be enabled before creating the profile.
* The pause-menu / level-info bar replacement needs the Node IDs mod for the node IDs (it ships with Geode);
  without it the Zetkrieg button is added in a fallback menu and the bars are left untouched.
* The Geode-dependent sources are compiled by the GitHub Actions workflow; the core and the popup layout are compiled and tested locally.
* Jump Now / Auto Jump restart the music at the new start position (exactly like GD's own start position switch) — the
  song restarts from the start position's time instead of continuing, which is the vanilla behaviour.

## Credits & license

* The Blitzkrieg training method was created by [Rudder](https://www.youtube.com/@TheRealRudder).
* The workflow and progression algorithm follow [Blitzkrieg](https://github.com/ZhulinskiiDanil/blitzkrieg)
  by Zhulynskyi Danylo (MIT License). Zetkrieg is an independent re-implementation, no files were copied.
* Zetkrieg by **KaitoShin0** is released under the MIT License (see `LICENSE`).
