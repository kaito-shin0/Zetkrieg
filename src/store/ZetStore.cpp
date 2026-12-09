#include "ZetStore.hpp"
#include "../utils/LevelKey.hpp"

#include <zetkrieg/core/Recap.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace zetkrieg {

namespace {

constexpr char const* LEGACY_SAVE_KEY = "profiles"; // v1.0.0: all profiles in one array
constexpr char const* INDEX_KEY = "profile-index";  // v1.0.1+: list of level keys
constexpr char const* PROFILE_PREFIX = "profile:";  // v1.0.1+: one key per profile

std::string profileSaveKey(std::string const& levelKey) { return PROFILE_PREFIX + levelKey; }

double numOr(matjson::Value const& v, char const* key, double def) {
    if (!v.contains(key)) return def;
    return v[key].asDouble().unwrapOr(def);
}

bool boolOr(matjson::Value const& v, char const* key, bool def) {
    if (!v.contains(key)) return def;
    return v[key].asBool().unwrapOr(def);
}

std::string strOr(matjson::Value const& v, char const* key, std::string const& def) {
    if (!v.contains(key)) return def;
    return v[key].asString().unwrapOr(def);
}

matjson::Value sessionToJson(core::Session const& s) {
    matjson::Value o = matjson::Value::object();
    o["id"] = s.id;
    o["from"] = s.from;
    o["to"] = s.to;
    o["firstRunFrom"] = s.firstRunFrom;
    o["firstRunTo"] = s.firstRunTo;
    o["bestRunFrom"] = s.bestRunFrom;
    o["bestRunTo"] = s.bestRunTo;
    o["checked"] = s.checked;
    o["consider"] = s.consider;
    o["completedManually"] = s.completedManually;
    o["attempts"] = static_cast<double>(s.attempts);
    o["timePlayed"] = s.timePlayed;
    o["startedAt"] = static_cast<double>(s.startedAt);
    o["completedAt"] = static_cast<double>(s.completedAt);
    o["attemptsToComplete"] = static_cast<double>(s.attemptsToComplete);
    o["completionCounter"] = static_cast<double>(s.completionCounter);
    return o;
}

core::Session sessionFromJson(matjson::Value const& v) {
    core::Session s;
    s.id = strOr(v, "id", "");
    s.from = static_cast<float>(numOr(v, "from", 0));
    s.to = static_cast<float>(numOr(v, "to", 0));
    s.firstRunFrom = static_cast<float>(numOr(v, "firstRunFrom", 0));
    s.firstRunTo = static_cast<float>(numOr(v, "firstRunTo", 0));
    s.bestRunFrom = static_cast<float>(numOr(v, "bestRunFrom", 0));
    s.bestRunTo = static_cast<float>(numOr(v, "bestRunTo", 0));
    s.checked = boolOr(v, "checked", false);
    s.consider = boolOr(v, "consider", true);
    s.completedManually = boolOr(v, "completedManually", false);
    s.attempts = static_cast<int>(numOr(v, "attempts", 0));
    s.timePlayed = static_cast<float>(numOr(v, "timePlayed", 0));
    s.startedAt = static_cast<std::time_t>(numOr(v, "startedAt", 0));
    s.completedAt = static_cast<std::time_t>(numOr(v, "completedAt", 0));
    s.attemptsToComplete = static_cast<int>(numOr(v, "attemptsToComplete", 0));
    s.completionCounter = static_cast<int>(numOr(v, "completionCounter", 0));
    return s;
}

matjson::Value runToJson(core::Run const& r) {
    matjson::Value o = matjson::Value::object();
    o["id"] = r.id;
    o["number"] = static_cast<double>(r.number);
    o["checked"] = r.checked;
    o["attempts"] = static_cast<double>(r.attempts);
    o["timePlayed"] = r.timePlayed;
    o["completionCounter"] = static_cast<double>(r.completionCounter);
    o["bestAttemptFrom"] = r.bestAttempt.from;
    o["bestAttemptTo"] = r.bestAttempt.to;
    matjson::Value sessions = matjson::Value::array();
    for (auto const& s : r.sessions) sessions.push(sessionToJson(s));
    o["sessions"] = sessions;
    return o;
}

core::Run runFromJson(matjson::Value const& v) {
    core::Run r;
    r.id = strOr(v, "id", "");
    r.number = static_cast<int>(numOr(v, "number", 0));
    r.checked = boolOr(v, "checked", false);
    r.completionCounter = static_cast<int>(numOr(v, "completionCounter", 0));
    r.bestAttempt.from = static_cast<float>(numOr(v, "bestAttemptFrom", 0));
    r.bestAttempt.to = static_cast<float>(numOr(v, "bestAttemptTo", 0));
    bool const hasRunTotals = v.contains("attempts") && v.contains("timePlayed");
    r.attempts = static_cast<int>(numOr(v, "attempts", 0));
    r.timePlayed = numOr(v, "timePlayed", 0.0);
    if (v.contains("sessions")) {
        if (auto arr = v["sessions"].asArray(); arr.isOk()) {
            for (auto const& s : arr.unwrap()) r.sessions.push_back(sessionFromJson(s));
        }
    }
    // Migrate older profiles whose run totals were derived from their session
    // counters. New writes store run totals independently.
    if (!hasRunTotals) {
        r.attempts = 0;
        r.timePlayed = 0.0;
        for (auto const& session : r.sessions) {
            r.attempts += session.attempts;
            r.timePlayed += session.timePlayed;
        }
    }
    return r;
}

matjson::Value profileToJson(Profile const& p) {
    matjson::Value o = matjson::Value::object();
    o["id"] = p.id;
    o["levelKey"] = p.levelKey;
    o["levelName"] = p.levelName;
    matjson::Value sps = matjson::Value::array();
    for (float f : p.startPositions) sps.push(matjson::Value(f));
    o["startPositions"] = sps;
    o["timeBased"] = p.timeBased;
    matjson::Value runs = matjson::Value::array();
    for (auto const& r : p.runs) runs.push(runToJson(r));
    o["runs"] = runs;
    o["cursorRun"] = static_cast<double>(p.cursor.runIndex);
    o["cursorSession"] = static_cast<double>(p.cursor.sessionIndex);
    o["bestFromZero"] = p.bestFromZero;
    o["bestRunFrom"] = p.bestRun.from;
    o["bestRunTo"] = p.bestRun.to;
    o["createdAt"] = static_cast<double>(p.createdAt);
    matjson::Value keys = matjson::Value::array();
    for (auto const& k : p.recentRecapKeys) keys.push(matjson::Value(k));
    o["recentRecapKeys"] = keys;
    return o;
}

Profile profileFromJson(matjson::Value const& v) {
    Profile p;
    p.id = strOr(v, "id", "");
    p.levelKey = strOr(v, "levelKey", "");
    p.levelName = strOr(v, "levelName", "");
    if (v.contains("startPositions")) {
        if (auto arr = v["startPositions"].asArray(); arr.isOk()) {
            for (auto const& f : arr.unwrap()) p.startPositions.push_back(static_cast<float>(f.asDouble().unwrapOr(0)));
        }
    }
    p.timeBased = boolOr(v, "timeBased", false);
    if (v.contains("runs")) {
        if (auto arr = v["runs"].asArray(); arr.isOk()) {
            for (auto const& r : arr.unwrap()) p.runs.push_back(runFromJson(r));
        }
    }
    p.cursor.runIndex = static_cast<int>(numOr(v, "cursorRun", -1));
    p.cursor.sessionIndex = static_cast<int>(numOr(v, "cursorSession", -1));
    p.bestFromZero = static_cast<float>(numOr(v, "bestFromZero", 0));
    p.bestRun.from = static_cast<float>(numOr(v, "bestRunFrom", 0));
    p.bestRun.to = static_cast<float>(numOr(v, "bestRunTo", 0));
    p.createdAt = static_cast<std::time_t>(numOr(v, "createdAt", 0));
    if (v.contains("recentRecapKeys")) {
        if (auto arr = v["recentRecapKeys"].asArray(); arr.isOk()) {
            for (auto const& k : arr.unwrap()) p.recentRecapKeys.push_back(k.asString().unwrapOr(""));
        }
    }
    return p;
}

} // namespace

ZetStore* ZetStore::get() {
    static ZetStore instance;
    return &instance;
}

ZetStore::ZetStore() { load(); }

void ZetStore::load() {
    m_profiles.clear();
    auto* mod = Mod::get();
    auto const index = mod->getSavedValue<matjson::Value>(INDEX_KEY, matjson::Value());
    bool migrated = false;

    auto addProfile = [this](matjson::Value const& v) {
        Profile p = profileFromJson(v);
        if (p.levelKey.empty() || p.runs.empty()) return;
        p.cursor = core::sanitizeCursor(p.runs, p.cursor, direction());
        m_profiles[p.levelKey] = std::move(p);
    };

    if (index.isArray()) {
        if (auto keys = index.asArray(); keys.isOk()) {
            for (auto const& key : keys.unwrap()) {
                auto const levelKey = key.asString().unwrapOr("");
                if (levelKey.empty()) continue;
                auto const v = mod->getSavedValue<matjson::Value>(profileSaveKey(levelKey), matjson::Value());
                if (v.isObject()) addProfile(v);
            }
        }
    } else {
        // Migrate the v1.0.0 format (single "profiles" array).
        auto const legacy = mod->getSavedValue<matjson::Value>(LEGACY_SAVE_KEY, matjson::Value());
        if (legacy.isObject() && legacy.contains("profiles")) {
            if (auto list = legacy["profiles"].asArray(); list.isOk()) {
                for (auto const& v : list.unwrap()) addProfile(v);
            }
            migrated = true;
        }
    }

    if (migrated) {
        for (auto const& [key, p] : m_profiles) persist(p);
        persistIndex();
        mod->getSaveContainer().erase(LEGACY_SAVE_KEY);
        flush();
        log::info("Migrated {} Zetkrieg profile(s) to the per-profile save format", m_profiles.size());
    }
    log::info("Loaded {} Zetkrieg profile(s)", m_profiles.size());
}

void ZetStore::persist(Profile const& profile) {
    // Write straight into the save container (no copy of the previous value).
    Mod::get()->getSaveContainer().set(profileSaveKey(profile.levelKey), profileToJson(profile));
    m_dirty = true;
}

void ZetStore::persistIndex() {
    matjson::Value keys = matjson::Value::array();
    for (auto const& [key, p] : m_profiles) keys.push(matjson::Value(key));
    Mod::get()->getSaveContainer().set(INDEX_KEY, keys);
    m_dirty = true;
}

void ZetStore::touch(Profile& profile, bool flushNow) {
    persist(profile);
    if (flushNow) flush();
    else flushIfStale();
}

void ZetStore::save() {
    for (auto const& [key, p] : m_profiles) persist(p);
    persistIndex();
    flush();
}

void ZetStore::flush() {
    if (!m_dirty) return;
    m_dirty = false;
    m_lastFlush = std::chrono::steady_clock::now();
    if (auto res = Mod::get()->saveData(); res.isErr()) {
        log::warn("Failed to save Zetkrieg data: {}", res.unwrapErr());
        m_dirty = true; // retry on the next opportunity
    }
}

void ZetStore::flushIfStale() {
    if (m_dirty && std::chrono::steady_clock::now() - m_lastFlush >= FLUSH_INTERVAL) flush();
}

Profile* ZetStore::profileForKey(std::string const& key) {
    auto it = m_profiles.find(key);
    return it == m_profiles.end() ? nullptr : &it->second;
}

Profile* ZetStore::profileForLevel(GJGameLevel* level) {
    if (!level) return nullptr;
    return profileForKey(LevelKey::forLevel(level));
}

Profile& ZetStore::createProfile(std::string const& key, std::string const& levelName,
                                 std::vector<float> const& startPositions, bool timeBased) {
    Profile p;
    p.id = utils::random::generateUUID();
    p.levelKey = key;
    p.levelName = levelName;
    p.startPositions = core::normalizeStartPositions(startPositions);
    p.timeBased = timeBased;
    p.runs = core::generateRuns(p.startPositions, [] { return utils::random::generateUUID(); });
    p.cursor = core::defaultCursor(p.runs, direction());
    p.createdAt = std::time(nullptr);
    m_profiles[key] = std::move(p);
    persistIndex();
    touch(m_profiles[key], true);
    notifyChanged();
    return m_profiles[key];
}

void ZetStore::removeProfile(std::string const& key) {
    m_profiles.erase(key);
    Mod::get()->getSaveContainer().erase(profileSaveKey(key));
    persistIndex();
    flush();
    notifyChanged();
}

AttemptRecord ZetStore::recordAttempt(Profile& profile, float start, float end, float timePlayed, std::time_t now,
                                      int trackedRunIndex, int trackedSessionIndex, bool completedDuringAttempt) {
    AttemptRecord rec;
    rec.cursorBefore = cursorOf(profile);
    rec.result = core::assignAttempt(profile.runs, start, end, timePlayed, now, trackedRunIndex, trackedSessionIndex,
                                     completedDuringAttempt);

    if (std::isfinite(start) && std::isfinite(end)) {
        float const safeStart = std::clamp(start, 0.f, 100.f);
        float const safeEnd = std::clamp(end, 0.f, 100.f);
        if (safeStart <= core::EPS && safeEnd >= safeStart)
            profile.bestFromZero = std::max(profile.bestFromZero, safeEnd);
    }
    rec.newBestRun = core::updateBestRun(profile.bestRun, start, end);

    debugLog("attempt {:.2f}% -> {:.2f}% ({:.1f}s): outcome={} run={} session={} rule='{}'", start, end, timePlayed,
             static_cast<int>(rec.result.outcome), rec.result.runIndex, rec.result.sessionIndex, rec.result.reason);

    // Automatic progression: move on when the cursor's own session has been passed.
    core::Cursor cursor = rec.cursorBefore;
    bool const passed = rec.result.outcome == core::AttemptOutcome::SessionPassed ||
                        rec.result.outcome == core::AttemptOutcome::RunCompleted;
    if (passed && core::cursorExists(profile.runs, cursor) && rec.result.runIndex == cursor.runIndex &&
        rec.result.sessionIndex == cursor.sessionIndex) {
        auto const& cs = profile.runs[cursor.runIndex].sessions[cursor.sessionIndex];
        bool const runClosed = core::isRunDeepChecked(profile.runs[cursor.runIndex]);
        if (runClosed) {
            cursor = core::defaultCursor(profile.runs, direction());
        } else if (cs.checked && autoJumpEnabled() && autoProgression()) {
            cursor = core::advanceAfterPass(profile.runs, cursor, direction());
        }
    }
    cursor = core::sanitizeCursor(profile.runs, cursor, direction());
    rec.cursorAfter = cursor;
    rec.cursorMoved = cursor != rec.cursorBefore;
    profile.cursor = cursor;
    // New profile-wide or run-scoped bests, and newly completed runs, must
    // survive a restart; ordinary attempt updates remain throttled.
    touch(profile, rec.newBestRun || rec.result.newBestAttempt ||
                       rec.result.outcome == core::AttemptOutcome::RunCompleted);
    notifyChanged();
    return rec;
}

core::SessionCompletionResult ZetStore::completeSession(Profile& profile, core::Cursor target,
                                                       core::CompletionSource source, std::time_t now) {
    core::SessionCompletionResult result;
    result.sessionIndex = target.sessionIndex;
    result.source = source;
    if (!core::cursorExists(profile.runs, target)) return result;

    core::Cursor const cursorBefore = cursorOf(profile);
    result = core::completeSession(profile.runs[static_cast<std::size_t>(target.runIndex)], target.sessionIndex, source, now);
    if (!result.completedNow) return result;

    core::Cursor cursor = cursorBefore;
    if (result.runCompleted) {
        cursor = core::defaultCursor(profile.runs, direction());
    } else if (cursorBefore == target && autoJumpEnabled() && autoProgression()) {
        cursor = core::advanceAfterPass(profile.runs, target, direction());
    }
    profile.cursor = core::sanitizeCursor(profile.runs, cursor, direction());
    // Completion state and manual provenance must survive app restarts as soon
    // as they are acknowledged, not only at the next attempt or level exit.
    touch(profile, true);
    notifyChanged();
    return result;
}

core::Cursor ZetStore::cursorOf(Profile& profile) {
    profile.cursor = core::sanitizeCursor(profile.runs, profile.cursor, direction());
    return profile.cursor;
}

void ZetStore::setCursor(Profile& profile, core::Cursor cursor) {
    profile.cursor = core::sanitizeCursor(profile.runs, cursor, direction());
    touch(profile, false);
    notifyChanged();
}

bool ZetStore::stepCursor(Profile& profile, bool towardsNext) {
    auto const dir = direction();
    auto const stepDir = towardsNext ? dir : (dir == core::Direction::Forward ? core::Direction::Reverse : core::Direction::Forward);
    auto next = core::stepCursor(profile.runs, cursorOf(profile), stepDir);
    if (!next) return false;
    profile.cursor = *next;
    touch(profile, false);
    notifyChanged();
    return true;
}

void ZetStore::restartSession(Profile& profile) {
    auto c = cursorOf(profile);
    if (!core::cursorExists(profile.runs, c)) return;
    auto& run = profile.runs[c.runIndex];
    core::restartSession(run, static_cast<std::size_t>(c.sessionIndex));
    profile.cursor = core::sanitizeCursor(profile.runs, c, direction());
    touch(profile, true);
    notifyChanged();
}

void ZetStore::restartRun(Profile& profile) {
    auto c = cursorOf(profile);
    if (!core::cursorExists(profile.runs, c)) return;
    core::restartRun(profile.runs[c.runIndex]);
    profile.cursor = core::defaultCursor(profile.runs, direction());
    touch(profile, true);
    notifyChanged();
}

void ZetStore::setSessionConsidered(Profile& profile, core::Cursor cursor, bool consider) {
    if (!core::cursorExists(profile.runs, cursor)) return;
    profile.runs[cursor.runIndex].sessions[cursor.sessionIndex].consider = consider;
    profile.cursor = core::sanitizeCursor(profile.runs, profile.cursor, direction());
    touch(profile, true);
    notifyChanged();
}

core::Session const* ZetStore::currentSession(Profile& profile) {
    auto c = cursorOf(profile);
    if (!core::cursorExists(profile.runs, c)) return nullptr;
    return &profile.runs[c.runIndex].sessions[c.sessionIndex];
}

core::Run const* ZetStore::currentRun(Profile& profile) {
    auto c = cursorOf(profile);
    if (!core::cursorExists(profile.runs, c)) return nullptr;
    return &profile.runs[c.runIndex];
}

bool ZetStore::markRecapSent(Profile& profile, std::string const& key) {
    if (!core::claimRecapKey(profile.recentRecapKeys, key)) return false;
    // Completion recaps are rare; persist the dedupe claim before queuing a
    // webhook so a repeated completion callback or fast restart cannot resend.
    touch(profile, true);
    return true;
}

// --- settings ---
bool ZetStore::autoJumpEnabled() const { return Mod::get()->getSettingValue<bool>("auto-jump"); }
bool ZetStore::autoProgression() const { return Mod::get()->getSettingValue<bool>("auto-progression"); }
core::Direction ZetStore::direction() const {
    return Mod::get()->getSettingValue<std::string>("navigation-direction") == "Reverse" ? core::Direction::Reverse
                                                                                           : core::Direction::Forward;
}
bool ZetStore::ignorePracticeMode() const { return Mod::get()->getSettingValue<bool>("ignore-practice-mode"); }
bool ZetStore::showNotifications() const { return Mod::get()->getSettingValue<bool>("show-notifications"); }
bool ZetStore::discordEnabled() const { return Mod::get()->getSettingValue<bool>("discord-enabled"); }
bool ZetStore::discordAutoRecap() const { return Mod::get()->getSettingValue<bool>("discord-auto-recap"); }
std::string ZetStore::discordWebhook() const {
    return utils::string::trim(Mod::get()->getSettingValue<std::string>("discord-webhook"));
}
bool ZetStore::replacePracticeBar() const { return Mod::get()->getSettingValue<bool>("replace-practice-bar"); }
bool ZetStore::debugLogs() const { return Mod::get()->getSettingValue<bool>("debug-logs"); }

void ZetStore::setAutoJumpEnabled(bool v) { Mod::get()->setSettingValue<bool>("auto-jump", v); }
void ZetStore::setAutoProgression(bool v) { Mod::get()->setSettingValue<bool>("auto-progression", v); }
void ZetStore::setDirection(core::Direction d) {
    Mod::get()->setSettingValue<std::string>("navigation-direction", d == core::Direction::Reverse ? "Reverse" : "Forward");
    // Cursors are direction dependent: re-sanitize all of them.
    for (auto& [key, p] : m_profiles) {
        p.cursor = core::sanitizeCursor(p.runs, p.cursor, d);
        persist(p);
    }
    notifyChanged();
}

void ZetStore::notifyChanged() {
    if (m_onChange) m_onChange();
}

// --- draggable pause button position ---
LogoPosition ZetStore::logoPosition() const {
    LogoPosition p;
    auto const v = Mod::get()->getSavedValue<matjson::Value>("logo-position", matjson::Value());
    if (!v.isObject()) return p;
    p.fx = static_cast<float>(numOr(v, "fx", 0));
    p.fy = static_cast<float>(numOr(v, "fy", 0));
    p.custom = std::isfinite(p.fx) && std::isfinite(p.fy) && boolOr(v, "custom", false);
    return p;
}

void ZetStore::setLogoPosition(float fx, float fy) {
    matjson::Value v = matjson::Value::object();
    v["fx"] = std::clamp(fx, 0.f, 1.f);
    v["fy"] = std::clamp(fy, 0.f, 1.f);
    v["custom"] = true;
    Mod::get()->getSaveContainer().set("logo-position", v);
    m_dirty = true;
    flush();
}

void ZetStore::resetLogoPosition() {
    Mod::get()->getSaveContainer().erase("logo-position");
    m_dirty = true;
    flush();
}

// --- in-game display settings ---
bool ZetStore::showHud() const { return Mod::get()->getSettingValue<bool>("show-hud"); }
std::string ZetStore::hudPositionName() const { return Mod::get()->getSettingValue<std::string>("hud-position"); }
ccColor3B ZetStore::hudColor() const { return Mod::get()->getSettingValue<ccColor3B>("hud-color"); }
float ZetStore::hudScale() const { return std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("hud-scale")), .3f, .8f); }
bool ZetStore::showIndicators() const { return Mod::get()->getSettingValue<bool>("show-indicators"); }
ccColor3B ZetStore::indicatorColor() const { return Mod::get()->getSettingValue<ccColor3B>("indicator-color"); }
std::string ZetStore::goalLabel() const { return Mod::get()->getSettingValue<std::string>("goal-label"); }
bool ZetStore::showPauseButton() const { return Mod::get()->getSettingValue<bool>("show-pause-button"); }
void ZetStore::setShowHud(bool v) { Mod::get()->setSettingValue<bool>("show-hud", v); }
void ZetStore::setHudPositionName(std::string const& name) { Mod::get()->setSettingValue<std::string>("hud-position", name); }
void ZetStore::setHudColor(ccColor3B c) { Mod::get()->setSettingValue<ccColor3B>("hud-color", c); }
void ZetStore::setShowIndicators(bool v) { Mod::get()->setSettingValue<bool>("show-indicators", v); }
void ZetStore::setIndicatorColor(ccColor3B c) { Mod::get()->setSettingValue<ccColor3B>("indicator-color", c); }
void ZetStore::setGoalLabel(std::string const& text) { Mod::get()->setSettingValue<std::string>("goal-label", text); }
void ZetStore::resetGoalLabel() { this->setGoalLabel(DEFAULT_GOAL_LABEL); }
void ZetStore::setShowPauseButton(bool v) { Mod::get()->setSettingValue<bool>("show-pause-button", v); }
void ZetStore::setDiscordEnabled(bool v) { Mod::get()->setSettingValue<bool>("discord-enabled", v); }
void ZetStore::setDiscordAutoRecap(bool v) { Mod::get()->setSettingValue<bool>("discord-auto-recap", v); }
void ZetStore::setDiscordWebhook(std::string const& url) {
    Mod::get()->setSettingValue<std::string>("discord-webhook", utils::string::trim(url));
}

} // namespace zetkrieg
