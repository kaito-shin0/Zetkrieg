# v1.1.5
- **Run-scoped best attempt:** each assigned gameplay attempt contributes its actual start and furthest end to the best stored on that run. Furthest end wins; an equal end prefers the longer percentage-point range.
- **Independent best statistics:** recaps show **Best Run in This Run** separately from the historical **Overall Best Run**. A genuine run restart resets only the former; session restart and manual completion do not clear or fabricate an attempt.
- Existing profiles retain their historical Overall Best Run; the new per-run value is populated from attempts recorded after upgrading because legacy session summaries cannot reconstruct one exact attempt.
- **Clearer Discord ranges:** automatic and manual recaps format both statistics as `start% – end% (distance%)`, with distance calculated as `end − start` percentage points. The selected run snapshot, session labels, and webhook branding remain intact.

# v1.1.4
- **Reliable automatic completion:** PlayLayer progress is sampled after each gameplay update and compared with the active session's real Start Position target; crossing from below to at/above completes it immediately, even if a frame skips the exact percentage.
- **Unified manual checklist:** Sessions-tab Mark controls use the same idempotent completion path as automatic detection. Manual provenance persists, completion state saves immediately, and repeated completions do not duplicate toasts or run events.
- **Accurate attempt accounting:** an attempt started at a configured session Start Position stays attributed to that session through its later death/restart callback, even if it was completed mid-attempt; run totals remain independent.
- **Conditional recap details:** automatic completed-run embeds omit Current Session; manual recaps still include the actual current session. Automatic and manual completions are labeled separately in Session Results.
- **Mobile session toasts:** a brief success notification identifies each newly completed session; explicit run/restart behavior remains unchanged.

# v1.1.3
- **Discord recap accuracy:** session rows now show the attempts attributed to that session through its first completion; unfinished sessions show their own current attempts and an In Progress status.
- **Run completion automation:** automatic recaps now trigger only from the existing RunCompleted progression outcome, are deduplicated by a persistent per-run completion sequence, and queue behind an in-flight webhook request.
- **Cleaner run summary:** removed Session Start, Session End, and Session Duration from the embed while retaining Current Session, Run Attempts, and Run Playtime. Totals now describe the selected run rather than all historical runs.
- **Best single-attempt range:** Overall Best Run now displays the saved start and furthest end of the same attempt; the furthest end wins, with longer progress range as the tie-breaker. A new best is flushed to persistent storage immediately.
- **Long recaps:** session rows are packed into line-safe Discord fields; if Discord's hard embed limit is exceeded, omitted row count is made explicit rather than cutting a line.

# v1.1.2
- **Redesigned:** the active session goal callout now shows the unchanged vertical marker, a small upward pointer, then the editable label below it.
- **Polished:** the label uses Geometry Dash's built-in bold `bigFont.fnt`, a subtle marker-color-to-highlight gradient, and a restrained dark shadow; the pointer matches the marker color.
- **Responsive:** callout text remains centered and scales to the visible safe area; the marker, pointer, and label follow the progress bar together.

# v1.1.0
- **Fixed (build):** `src/main.cpp` used a generic lambda for `listenForSettingChanges`, which does not compile with Geode's callback traits; the listeners now use typed lambdas.
- **New:** session markers on the level progress bar: one marker per session end of the current run (positions from the real start positions), the current session highlighted; close markers merge; customizable color (gold by default).
- **New:** the Zetkrieg pause-menu button can be dragged anywhere; the position is saved and restored; it can be hidden; "Reset Position" in the Display tab.
- **New:** in-game session info (RUN, SESSION, session range, BEST RUN) in six positions with customizable color and size; updates immediately when settings change.
- **New:** Best Run tracking per level (furthest end percentage, ties broken by the longer range), saved persistently.
- **New:** Display tab in the Zetkrieg popup (toggles, position cycler, color pickers, shortcut to all settings).
- **Fixed:** the Sessions list was drawn outside the popup (Geode 6 ScrollLayer is positioned by its center).
- **Fixed:** the pause-menu button was not placed in the left column because Node IDs was missing; `geode.node-ids` is now a dependency.
- Android: overlays update only on events (no per-frame work); markers are children of the vanilla bar; start position detection unchanged.

# v1.0.1
- **Fixed:** level music stopping after Jump Now, after a session was finished, after switching sessions and after Auto Jump.
  Start position switches now use exactly the same steps as Geometry Dash's own switch (reset from start, visibility/camera refresh, music restart).
- **Fixed:** orbs looking frozen after a start position switch (orbs pulse with the music, which was not playing).
- **Fixed:** the pause menu button was larger than the other buttons, misaligned and overlapped the next button.
- **Fixed:** popup layout on phones and tablets: title hidden behind the tabs, tabs touching each other, overlapping buttons, oversized buttons.
  The popup is now responsive (4:3 to 21:9) with touch targets of at least 28 points and a scrollable session list.
- **Fixed:** missing arrows in labels (GD fonts have no unicode arrows).
- **Fixed:** a possible crash when switching tabs or selecting sessions (menu item freed during its own callback).
- **New:** Paste button for the Discord webhook URL.
- **Android:** progression is no longer written to storage on every death (saved on pause, level exit, app background and at most once a minute);
  faster start position detection on big levels.
- Author: KaitoShin0.

# v1.0.0
- Initial release.
- Blitzkrieg-style run / session progression generated from start positions.
- Attempt tracking with one-attempt-one-session assignment, noclip guard, practice-mode option.
- Run & session management popup (Run, Sessions, Auto Jump, Discord, Profile tabs).
- Auto Jump with forward / reverse navigation and automatic progression.
- Discord webhook recaps (automatic + manual, duplicate protection).
- Progression bar replacing the practice bar in the pause menu and level info page.
