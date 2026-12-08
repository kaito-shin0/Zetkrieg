#pragma once

// Small API exposed by the PlayLayer hook to the UI (popup / pause layer).

#include <Geode/Geode.hpp>
#include <string>
#include <vector>

#include "../utils/StartPositions.hpp"

namespace zetkrieg::gameplay {

// Start positions detected in the currently running level (empty outside PlayLayer).
std::vector<StartPosInfo> startPositionsOfCurrentLevel();

// Percentage mode of the current level (time-based for levels saved in 2.2).
bool currentLevelUsesTimeBasedPercent();

// Queues a start-position switch to the profile's current session. The switch
// is applied on the next level reset, never during a running attempt.
// Returns false when there is no PlayLayer / profile / matching start position.
bool queueJumpToCurrentSession(std::string* error = nullptr);

// "Jump Now" from the popup.
enum class JumpResult {
    Switched, // game resumed and restarted at the current session's start position
    Queued,   // no pause menu (e.g. end screen): applied on the next reset
    Failed
};

// Checks that a jump is possible (level loaded, profile, matching start position).
bool canJumpNow(std::string* error = nullptr);

// Resumes the game through the vanilla pause menu and restarts at the current
// session using the same sequence as GD's own start position switch.
JumpResult jumpNow(std::string* error = nullptr);

// Rebuilds the in-game overlays (session info HUD + progress bar markers) of
// the running level from the current profile. Cheap; no-op outside a level.
void refreshOverlays();

// Re-applies display settings (position, colors, scale, visibility) to the
// running level's overlays. Called from the setting change listeners.
void applyDisplaySettings();

} // namespace zetkrieg::gameplay
