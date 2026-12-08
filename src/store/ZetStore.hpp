#pragma once

#include <Geode/Geode.hpp>
#include <zetkrieg/core/Progression.hpp>

#include <chrono>
#include <ctime>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace zetkrieg {

// One profile per level (keyed by LevelKey::forLevel).
struct Profile {
    std::string id;
    std::string levelKey;
    std::string levelName;
    std::vector<float> startPositions; // normalized percentages incl. 0 and 100
    bool timeBased = false;            // percentage mode used when generating
    std::vector<core::Run> runs;
    core::Cursor cursor;
    float bestFromZero = 0.f;          // retained for backward compatibility with existing profiles
    core::BestRun bestRun;             // profile-wide best single attempt [from, to], persisted
    std::time_t createdAt = 0;
    std::vector<std::string> recentRecapKeys; // duplicate protection for auto recaps
};

struct AttemptRecord {
    core::AttemptResult result;
    bool cursorMoved = false;
    bool newBestRun = false;
    core::Cursor cursorBefore;
    core::Cursor cursorAfter;
};

// Normalized position of the draggable pause-menu button (fractions of the window).
struct LogoPosition {
    float fx = 0.f;
    float fy = 0.f;
    bool custom = false; // false = never moved by the user (use the default spot)
};

class ZetStore {
public:
    static ZetStore* get();

    // --- profiles ---
    Profile* profileForKey(std::string const& key);
    Profile* profileForLevel(GJGameLevel* level);
    Profile& createProfile(std::string const& key, std::string const& levelName,
                           std::vector<float> const& startPositions, bool timeBased);
    void removeProfile(std::string const& key);
    std::size_t profileCount() const { return m_profiles.size(); }

    // --- gameplay ---
    // Assigns an attempt to the profile, applies automatic progression and saves.
    // A frozen Start Position target keeps stats on the session being played if
    // progress crossing completes it before the attempt later ends.
    AttemptRecord recordAttempt(Profile& profile, float start, float end, float timePlayed, std::time_t now,
                                int trackedRunIndex = -1, int trackedSessionIndex = -1,
                                bool completedDuringAttempt = false);
    core::SessionCompletionResult completeSession(Profile& profile, core::Cursor target,
                                                  core::CompletionSource source, std::time_t now);

    // Cursor helpers (always sanitized).
    core::Cursor cursorOf(Profile& profile);
    void setCursor(Profile& profile, core::Cursor cursor);
    bool stepCursor(Profile& profile, bool towardsNext); // relative to the navigation order
    void restartSession(Profile& profile);
    void restartRun(Profile& profile);
    void setSessionConsidered(Profile& profile, core::Cursor cursor, bool consider);
    core::Session const* currentSession(Profile& profile);
    core::Run const* currentRun(Profile& profile);

    // Duplicate protection for Discord recaps.
    bool markRecapSent(Profile& profile, std::string const& key);

    // Called after any profile / cursor change (gameplay overlays refresh from it).
    void setChangeCallback(std::function<void()> cb) { m_onChange = std::move(cb); }
    void notifyChanged();

    // Draggable pause-menu button position.
    LogoPosition logoPosition() const;
    void setLogoPosition(float fx, float fy);
    void resetLogoPosition();

    // --- settings (mod.json) ---
    bool autoJumpEnabled() const;
    bool autoProgression() const;
    core::Direction direction() const;
    bool ignorePracticeMode() const;
    bool showNotifications() const;
    bool discordEnabled() const;
    bool discordAutoRecap() const;
    std::string discordWebhook() const;
    bool replacePracticeBar() const;
    bool debugLogs() const;

    // in-game display
    bool showHud() const;
    std::string hudPositionName() const;
    cocos2d::ccColor3B hudColor() const;
    float hudScale() const;
    bool showIndicators() const;
    cocos2d::ccColor3B indicatorColor() const;
    std::string goalLabel() const;
    bool showPauseButton() const;
    void setShowHud(bool v);
    void setHudPositionName(std::string const& name);
    void setHudColor(cocos2d::ccColor3B c);
    void setShowIndicators(bool v);
    void setIndicatorColor(cocos2d::ccColor3B c);
    void setGoalLabel(std::string const& text);
    void resetGoalLabel();
    void setShowPauseButton(bool v);

    static constexpr char const* DEFAULT_GOAL_LABEL = "Goal!";

    void setAutoJumpEnabled(bool v);
    void setAutoProgression(bool v);
    void setDirection(core::Direction d);
    void setDiscordEnabled(bool v);
    void setDiscordAutoRecap(bool v);
    void setDiscordWebhook(std::string const& url);

    // Persistence. Each profile lives in its own saved key ("profile:<levelKey>")
    // so an attempt only re-serializes one profile. Disk writes are throttled:
    //   save()          persist everything and write to disk now (user actions)
    //   flush()         write pending changes to disk now (level exit)
    //   flushIfStale()  write only if the last write is older than FLUSH_INTERVAL
    // Geode also writes all saved values when the game saves / Android
    // backgrounds the app (AppDelegate::trySaveGame hook).
    void save();
    void flush();
    void flushIfStale();

    static constexpr std::chrono::seconds FLUSH_INTERVAL{60};

private:
    ZetStore();
    void load();
    void persist(Profile const& profile);
    void persistIndex();
    void touch(Profile& profile, bool flushNow);

    std::map<std::string, Profile> m_profiles;
    std::function<void()> m_onChange;
    bool m_dirty = false;
    std::chrono::steady_clock::time_point m_lastFlush = std::chrono::steady_clock::now();
};

// Debug logging helper (only prints when the "debug-logs" setting is enabled).
template <class... Args>
void debugLog(fmt::format_string<Args...> fmtStr, Args&&... args) {
    if (ZetStore::get()->debugLogs()) {
        geode::log::info("[debug] {}", fmt::format(fmtStr, std::forward<Args>(args)...));
    }
}

} // namespace zetkrieg
