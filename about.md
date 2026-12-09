# Zetkrieg

**By: KaitoShin0**

A **Blitzkrieg**-style practice tracker: your level is split into **runs** and **sessions** generated from the
start positions of the level, every attempt is tracked automatically and assigned to one session.

## Zetkrieg adds
- **Run & session management** - current run / session, restart run, restart session, select or disable sessions.
- **Auto Jump** - the start position follows the current session (forward or reverse order, optional automatic progression).
- **Session markers** on the level progress bar and an **in-game session info** display (RUN, SESSION, range) in six positions, both with customizable colors.
- **Movable pause-menu button** - drag it anywhere, the position is remembered.
- **Discord recaps** - webhook embeds with attempts, playtime, the best attempt in the selected run and the historical overall best run, each with its percentage-point distance.

## How to use
1. Pause a level that has start positions and press the round **Zetkrieg** button.
2. **Profile > Create Profile** generates the runs.
3. Play! The **Run** tab shows your progress, the pause menu shows the progression bar.

Run *k* contains every window of *k* consecutive start-position segments. Pass every session of a run to move on to the next one.

Made for Android first (arm64-v8a), also built for Windows, macOS and iOS.

The Blitzkrieg training method was created by **Rudder**; the workflow follows the Blitzkrieg mod by **Zhulis** (MIT).
