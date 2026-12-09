#pragma once

// ---------------------------------------------------------------------------
// Zetkrieg core progression model.
//
// This header is intentionally free of any Geode / cocos2d / GD dependency so
// that the progression algorithm can be compiled and unit-tested with a plain
// C++ compiler (see tests/core_tests.cpp).
//
// Terminology (Zetkrieg -> Blitzkrieg):
//   Run      == Blitzkrieg "Stage"
//   Session  == Blitzkrieg "Range"
//   Attempt  == one gameplay attempt (from% -> to%)
//
// Progression algorithm (verified against Blitzkrieg's generateStages):
//   Given the sorted start-position percentages S = [0, s1, s2, ..., 100],
//   Run k consists of EVERY window of k consecutive segments:
//       [S[j], S[j+k]]  for j = 0 .. |S|-1-k
//   e.g. with S = [0,25,50,75,100]
//       Run 1: 0-25, 25-50, 50-75, 75-100
//       Run 2: 0-50, 25-75, 50-100
//       Run 3: 0-75, 25-100
//       Run 4: 0-100
//   Windows overlap (sliding), they do NOT simply skip one more start position.
// ---------------------------------------------------------------------------

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace zetkrieg::core {

inline constexpr float EPS = 0.01f;

// A Session is a gameplay segment between two start positions.
struct Session {
    std::string id;

    float from = 0.f;
    float to = 0.f;

    // First attempt that was assigned to this session.
    float firstRunFrom = 0.f;
    float firstRunTo = 0.f;

    // Attempt with the best proportional coverage of this session.
    float bestRunFrom = 0.f;
    float bestRunTo = 0.f;

    bool checked = false;   // completed at least once
    bool consider = true;   // included in progression (user can disable)
    bool completedManually = false; // source is preserved in saved profiles and recaps

    int attempts = 0;
    float timePlayed = 0.f; // seconds

    std::time_t startedAt = 0;   // first attempt assigned to this session
    std::time_t completedAt = 0; // first pass

    int attemptsToComplete = 0;
    int completionCounter = 0;
};

// A best attempt is one indivisible [from, to] progress range. The furthest
// endpoint wins; equal endpoints prefer the longer range. This type is used
// both for profile-wide history and for an individual progression run.
struct BestRun {
    float from = 0.f;
    float to = 0.f;
    bool valid() const { return to > from + EPS; }
};

inline bool isBetterRun(float from, float to, BestRun const& current) {
    if (!(std::isfinite(from) && std::isfinite(to))) return false;
    from = std::clamp(from, 0.f, 100.f);
    to = std::clamp(to, 0.f, 100.f);
    // Keep the values from the same attempt; a backwards/invalid range is not
    // repaired by swapping endpoints, which could invent a better result.
    if (to <= from + EPS) return false;
    if (!current.valid()) return true;
    if (to > current.to + EPS) return true;
    if (to < current.to - EPS) return false;
    return (to - from) > (current.to - current.from) + EPS;
}

// Updates `current` when the attempt is better; returns true when it changed.
inline bool updateBestRun(BestRun& current, float from, float to) {
    if (!std::isfinite(from) || !std::isfinite(to)) return false;
    from = std::clamp(from, 0.f, 100.f);
    to = std::clamp(to, 0.f, 100.f);
    if (!isBetterRun(from, to, current)) return false;
    current.from = from;
    current.to = to;
    return true;
}

// A Run is an ordered list of sessions.
struct Run {
    std::string id;
    int number = 0; // 1-based
    bool checked = false;
    // Run-wide totals are counted once per assigned attempt, independently of
    // the per-session counters used by the recap.
    int attempts = 0;
    double timePlayed = 0.0;
    // Monotonic across explicit restarts so completed-run recap IDs stay unique.
    int completionCounter = 0;
    // Best actual attempt assigned to this run, independent of profile history.
    BestRun bestAttempt;
    std::vector<Session> sessions;
};

enum class CompletionSource { Automatic, Manual };

enum class Direction { Forward, Reverse };

using IdGenerator = std::function<std::string()>;

inline bool nearlyEqual(float a, float b, float eps = EPS) {
    return std::fabs(a - b) < eps;
}

// True when a monotonic progress sample moves from below a target to at or
// beyond it. Inclusive crossing (rather than equality) handles frame-to-frame
// jumps over the target without ever requiring a sample at the exact percent.
inline bool crossedProgressTarget(float previous, float current, float target) {
    if (!(std::isfinite(previous) && std::isfinite(current) && std::isfinite(target))) return false;
    if (current < previous) return false;
    return previous < target && current >= target;
}

// Sorts, clamps to [0,100], removes near-duplicates and guarantees 0 and 100.
inline std::vector<float> normalizeStartPositions(std::vector<float> sps) {
    std::vector<float> out;
    for (float v : sps) {
        if (!std::isfinite(v)) continue;
        out.push_back(std::clamp(v, 0.f, 100.f));
    }
    std::sort(out.begin(), out.end());
    std::vector<float> dedup;
    for (float v : out) {
        if (dedup.empty() || !nearlyEqual(dedup.back(), v, 0.05f)) dedup.push_back(v);
    }
    if (dedup.empty() || !nearlyEqual(dedup.front(), 0.f, 0.05f)) dedup.insert(dedup.begin(), 0.f);
    if (!nearlyEqual(dedup.back(), 100.f, 0.05f)) dedup.push_back(100.f);
    return dedup;
}

// Generates all runs for the given start positions (Blitzkrieg algorithm).
inline std::vector<Run> generateRuns(std::vector<float> startPositions, IdGenerator const& makeId) {
    auto const sps = normalizeStartPositions(std::move(startPositions));
    std::vector<Run> runs;
    std::size_t const n = sps.size();
    if (n < 2) return runs;

    // Run k (1-based) = windows spanning k segments.
    for (std::size_t k = 1; k < n; ++k) {
        Run run;
        run.id = makeId();
        run.number = static_cast<int>(k);
        for (std::size_t j = 0; j + k < n; ++j) {
            float from = sps[j];
            float to = sps[j + k];
            if (nearlyEqual(from, to)) continue;
            Session s;
            s.id = makeId();
            s.from = from;
            s.to = to;
            run.sessions.push_back(std::move(s));
        }
        std::sort(run.sessions.begin(), run.sessions.end(),
                  [](Session const& a, Session const& b) { return a.from < b.from; });
        if (!run.sessions.empty()) runs.push_back(std::move(run));
    }
    return runs;
}

inline bool isRunConsidered(Run const& run) {
    return std::any_of(run.sessions.begin(), run.sessions.end(),
                       [](Session const& s) { return s.consider; });
}

// A run is "deep checked" when every considered session is checked.
inline bool isRunDeepChecked(Run const& run) {
    if (!isRunConsidered(run)) return true; // nothing left to play
    return std::all_of(run.sessions.begin(), run.sessions.end(),
                       [](Session const& s) { return !s.consider || s.checked; });
}

inline int firstOpenRunIndex(std::vector<Run> const& runs) {
    for (std::size_t i = 0; i < runs.size(); ++i)
        if (!isRunDeepChecked(runs[i])) return static_cast<int>(i);
    return -1;
}

// Finds the unchecked session whose configured start is the active Start
// Position. Generated runs have unique starts, so the closest match is stable
// even when the game reports a position with a small rounding difference.
inline int sessionIndexForStart(Run const& run, float startPercent, float tolerance = 0.3f) {
    if (!std::isfinite(startPercent)) return -1;
    int bestIndex = -1;
    float bestDistance = tolerance;
    for (std::size_t i = 0; i < run.sessions.size(); ++i) {
        auto const& session = run.sessions[i];
        if (!session.consider || session.checked) continue;
        float const distance = std::fabs(session.from - startPercent);
        if (distance <= bestDistance) {
            bestDistance = distance;
            bestIndex = static_cast<int>(i);
        }
    }
    return bestIndex;
}

struct ProgressMeta {
    int totalRuns = 0;
    int completedRuns = 0;
    int currentRunIndex = -1;  // -1 when everything is completed
    int currentRunNumber = 0;
    int currentRunSessions = 0;
    int currentRunCompleted = 0;
    bool allCompleted = false;
};

inline ProgressMeta computeMeta(std::vector<Run> const& runs) {
    ProgressMeta m;
    for (auto const& r : runs) {
        if (!isRunConsidered(r)) continue;
        m.totalRuns++;
        if (isRunDeepChecked(r)) m.completedRuns++;
    }
    m.currentRunIndex = firstOpenRunIndex(runs);
    if (m.currentRunIndex >= 0) {
        auto const& r = runs[static_cast<std::size_t>(m.currentRunIndex)];
        m.currentRunNumber = r.number;
        for (auto const& s : r.sessions) {
            if (!s.consider) continue;
            m.currentRunSessions++;
            if (s.checked) m.currentRunCompleted++;
        }
    } else {
        m.allCompleted = m.totalRuns > 0;
    }
    return m;
}

// Geometry of a single attempt [start, end] against sessions (Blitzkrieg RunWindow).
struct AttemptWindow {
    float start = 0.f;
    float end = 0.f;

    float overlap(Session const& s) const {
        float const a = std::max(start, s.from);
        float const b = std::min(end, s.to);
        return std::max(0.f, b - a);
    }
    float coverage(Session const& s) const {
        float const len = s.to - s.from;
        if (len <= EPS) return 0.f;
        return overlap(s) / len;
    }
    bool touches(Session const& s) const { return overlap(s) > EPS; }
    bool passes(Session const& s) const { return start <= s.from + EPS && end + EPS >= s.to; }

    bool isBetterPassable(Session const& cand, Session const* cur, bool checkedPool) const {
        if (!cur) return true;
        float const cd = std::fabs(cand.from - start);
        float const kd = std::fabs(cur->from - start);
        if (std::fabs(cd - kd) > EPS) return cd < kd;
        if (std::fabs(cand.from - cur->from) > EPS) return cand.from < cur->from;
        if (checkedPool) return cand.to > cur->to + EPS;
        return cand.to < cur->to - EPS;
    }

    // Mirrors Blitzkrieg: coverage, then nearest start, then larger `from`, then size.
    bool isBetterCoverage(Session const& cand, Session const* cur, bool checkedPool) const {
        if (!cur) return true;
        float const cc = coverage(cand);
        float const kc = coverage(*cur);
        if (std::fabs(cc - kc) > EPS) return cc > kc;
        float const cd = std::fabs(cand.from - start);
        float const kd = std::fabs(cur->from - start);
        if (std::fabs(cd - kd) > EPS) return cd < kd;
        if (std::fabs(cand.from - cur->from) > EPS) return cand.from > cur->from;
        if (checkedPool) return cand.to > cur->to + EPS;
        return cand.to < cur->to - EPS;
    }

    // Picks the session that receives this attempt's stats.
    // Passable sessions win first; otherwise the best covered one is used.
    Session* selectStatsSession(std::vector<Session*> const& candidates, bool checkedPool,
                                char const*& rule) const {
        Session* best = nullptr;
        for (Session* s : candidates) {
            if (passes(*s) && isBetterPassable(*s, best, checkedPool)) best = s;
        }
        if (best) {
            rule = "passable";
            return best;
        }
        for (Session* s : candidates) {
            if (isBetterCoverage(*s, best, checkedPool)) best = s;
        }
        rule = best ? "coverage" : "none";
        return best;
    }
};

struct SessionCompletionResult {
    int sessionIndex = -1;
    bool completedNow = false;
    bool runCompleted = false;
    CompletionSource source = CompletionSource::Automatic;
};

// The single completion path used by progress crossing, attempt completion,
// and manual checklist confirmation. Status changes are idempotent; a manual
// correction never changes attempt or playtime counters.
inline SessionCompletionResult completeSession(Run& run, int sessionIndex, CompletionSource source,
                                               std::time_t now) {
    SessionCompletionResult result;
    result.sessionIndex = sessionIndex;
    result.source = source;
    if (sessionIndex < 0 || static_cast<std::size_t>(sessionIndex) >= run.sessions.size()) return result;

    Session& session = run.sessions[static_cast<std::size_t>(sessionIndex)];
    if (source == CompletionSource::Automatic && !session.consider) return result;
    if (session.checked) return result;

    bool const wasRunComplete = isRunDeepChecked(run);
    session.checked = true;
    session.completedManually = source == CompletionSource::Manual;
    session.completedAt = now;
    session.attemptsToComplete = std::max(0, session.attempts);
    result.completedNow = true;

    bool const isNowRunComplete = isRunDeepChecked(run);
    run.checked = isNowRunComplete;
    if (!wasRunComplete && isNowRunComplete) {
        run.completionCounter++;
        result.runCompleted = true;
    }
    return result;
}

enum class AttemptOutcome {
    Ignored,       // not evaluated (practice ignored, cheats, no profile)
    Dropped,       // evaluated, but no session of the open run was touched
    Counted,       // stats added, session not passed
    SessionPassed, // stats added and the session got checked (or re-passed)
    RunCompleted   // the session pass closed the whole run
};

struct AttemptResult {
    AttemptOutcome outcome = AttemptOutcome::Dropped;
    int runIndex = -1;
    int sessionIndex = -1;
    bool firstPass = false; // session was unchecked before and is checked now
    bool newBest = false;
    bool newBestAttempt = false; // run-scoped best; may differ from profile history
    std::string reason;
};

// Assigns one attempt [start, end] to exactly one session. Runtime attempts
// that began at a configured Start Position pass their frozen session indices
// so an immediate progress-crossing completion cannot redirect the stats to a
// different session (or next run) when the attempt later ends.
inline AttemptResult assignAttempt(std::vector<Run>& runs, float start, float end, float timePlayed, std::time_t now,
                                   int preferredRunIndex = -1, int preferredSessionIndex = -1,
                                   bool completedDuringAttempt = false) {
    AttemptResult res;
    if (!(std::isfinite(start) && std::isfinite(end))) {
        res.outcome = AttemptOutcome::Ignored;
        res.reason = "invalid percentages";
        return res;
    }
    start = std::clamp(start, 0.f, 100.f);
    end = std::clamp(end, 0.f, 100.f);
    // Preserve the attempt's actual endpoints for run-best comparison. The
    // session assignment geometry below may normalize a backwards sample, but
    // a best attempt must never be fabricated by swapping its start and end.
    float const actualStart = start;
    float const actualEnd = end;
    if (end < start) std::swap(start, end);

    AttemptWindow const w{start, end};
    int runIdx = -1;
    int sessionIdx = -1;
    Session* target = nullptr;
    char const* rule = "";

    if (preferredRunIndex >= 0 && preferredSessionIndex >= 0 &&
        static_cast<std::size_t>(preferredRunIndex) < runs.size() &&
        static_cast<std::size_t>(preferredSessionIndex) < runs[static_cast<std::size_t>(preferredRunIndex)].sessions.size()) {
        auto& preferredRun = runs[static_cast<std::size_t>(preferredRunIndex)];
        auto& preferred = preferredRun.sessions[static_cast<std::size_t>(preferredSessionIndex)];
        if (preferred.consider) {
            runIdx = preferredRunIndex;
            sessionIdx = preferredSessionIndex;
            target = &preferred;
            rule = "active Start Position";
        }
    }

    if (!target) {
        runIdx = firstOpenRunIndex(runs);
        if (runIdx < 0) {
            res.outcome = AttemptOutcome::Dropped;
            res.reason = "every run is already completed";
            return res;
        }
        Run& run = runs[static_cast<std::size_t>(runIdx)];
        std::vector<Session*> touched;
        std::vector<Session*> unchecked;
        for (auto& s : run.sessions) {
            if (!s.consider || !w.touches(s)) continue;
            touched.push_back(&s);
            if (!s.checked) unchecked.push_back(&s);
        }
        if (touched.empty()) {
            res.outcome = AttemptOutcome::Dropped;
            res.reason = "no session of the open run was touched";
            res.runIndex = runIdx;
            return res;
        }

        bool const fromChecked = unchecked.empty();
        target = w.selectStatsSession(fromChecked ? touched : unchecked, fromChecked, rule);
        if (!target) {
            res.outcome = AttemptOutcome::Dropped;
            res.reason = "no session could take the attempt";
            res.runIndex = runIdx;
            return res;
        }
        sessionIdx = static_cast<int>(target - run.sessions.data());
    }

    Run& run = runs[static_cast<std::size_t>(runIdx)];
    res.runIndex = runIdx;
    res.sessionIndex = sessionIdx;
    res.reason = rule;
    res.newBestAttempt = updateBestRun(run.bestAttempt, actualStart, actualEnd);

    // Count this gameplay attempt exactly once at the run level and once in
    // the one session selected by the existing or frozen Start Position rule.
    float const creditedTime = std::max(0.f, timePlayed);
    run.attempts++;
    run.timePlayed += creditedTime;
    target->attempts++;
    target->timePlayed += creditedTime;
    if (target->startedAt == 0) target->startedAt = now;

    float const clippedFrom = std::clamp(std::max(start, target->from), target->from, target->to);
    float const clippedTo = std::max(clippedFrom, std::clamp(std::min(end, target->to), target->from, target->to));
    if (target->attempts == 1) {
        target->firstRunFrom = clippedFrom;
        target->firstRunTo = clippedTo;
    }
    AttemptWindow const prevBest{target->bestRunFrom, target->bestRunTo};
    bool const hadBest = target->bestRunTo > target->bestRunFrom + EPS;
    if (!hadBest || w.coverage(*target) > prevBest.coverage(*target) + 1e-4f) {
        target->bestRunFrom = clippedFrom;
        target->bestRunTo = clippedTo;
        res.newBest = hadBest;
    }

    res.outcome = AttemptOutcome::Counted;
    if (completedDuringAttempt && target->checked) {
        // The update hook already delivered the crossing completion and toast.
        // Native attempt-end percentages may be rounded differently, so use
        // the frozen crossing result rather than re-testing the endpoint here.
        if (!target->completedManually) {
            target->completionCounter++;
            target->attemptsToComplete = target->attempts;
        }
        return res;
    }

    if (w.passes(*target)) {
        target->completionCounter++;
        auto const completion = completeSession(run, sessionIdx, CompletionSource::Automatic, now);
        res.firstPass = completion.completedNow;
        res.outcome = AttemptOutcome::SessionPassed;
        if (completion.runCompleted) res.outcome = AttemptOutcome::RunCompleted;
    }
    return res;
}

// ---------------------------------------------------------------------------
// Cursor & navigation (Zetkrieg addition on top of Blitzkrieg's model).
// The cursor points at the session the player is currently working on.
// ---------------------------------------------------------------------------
struct Cursor {
    int runIndex = -1;
    int sessionIndex = -1;
    bool valid() const { return runIndex >= 0 && sessionIndex >= 0; }
    bool operator==(Cursor const& o) const {
        return runIndex == o.runIndex && sessionIndex == o.sessionIndex;
    }
    bool operator!=(Cursor const& o) const { return !(*this == o); }
};

inline bool cursorExists(std::vector<Run> const& runs, Cursor c) {
    if (!c.valid()) return false;
    if (static_cast<std::size_t>(c.runIndex) >= runs.size()) return false;
    return static_cast<std::size_t>(c.sessionIndex) < runs[static_cast<std::size_t>(c.runIndex)].sessions.size();
}

// First (forward) or last (reverse) considered & unchecked session of a run.
// Falls back to the first/last considered session when all are checked.
inline int entrySessionIndex(Run const& run, Direction dir) {
    int const n = static_cast<int>(run.sessions.size());
    if (n == 0) return -1;
    auto pick = [&](bool requireUnchecked) -> int {
        if (dir == Direction::Forward) {
            for (int i = 0; i < n; ++i) {
                auto const& s = run.sessions[static_cast<std::size_t>(i)];
                if (s.consider && (!requireUnchecked || !s.checked)) return i;
            }
        } else {
            for (int i = n - 1; i >= 0; --i) {
                auto const& s = run.sessions[static_cast<std::size_t>(i)];
                if (s.consider && (!requireUnchecked || !s.checked)) return i;
            }
        }
        return -1;
    };
    int idx = pick(true);
    if (idx < 0) idx = pick(false);
    if (idx < 0) idx = dir == Direction::Forward ? 0 : n - 1;
    return idx;
}

// Default cursor: first open run, entry session for the direction.
inline Cursor defaultCursor(std::vector<Run> const& runs, Direction dir) {
    Cursor c;
    c.runIndex = firstOpenRunIndex(runs);
    if (c.runIndex < 0) {
        if (runs.empty()) return c;
        // Everything is complete: park on the last run so the UI can still show it.
        c.runIndex = static_cast<int>(runs.size()) - 1;
    }
    c.sessionIndex = entrySessionIndex(runs[static_cast<std::size_t>(c.runIndex)], dir);
    return c;
}

// Makes sure the cursor points at an existing session of the first open run.
inline Cursor sanitizeCursor(std::vector<Run> const& runs, Cursor c, Direction dir) {
    int const open = firstOpenRunIndex(runs);
    if (!cursorExists(runs, c)) return defaultCursor(runs, dir);
    if (open >= 0 && c.runIndex != open) return defaultCursor(runs, dir);
    if (open < 0 && c.runIndex != static_cast<int>(runs.size()) - 1) return defaultCursor(runs, dir);
    auto const& s = runs[static_cast<std::size_t>(c.runIndex)].sessions[static_cast<std::size_t>(c.sessionIndex)];
    if (!s.consider) return defaultCursor(runs, dir);
    return c;
}

// Manual navigation: one step in the given direction within the current run.
// Returns nullopt at the first/last session (no wrap-around, no loops).
inline std::optional<Cursor> stepCursor(std::vector<Run> const& runs, Cursor c, Direction dir) {
    if (!cursorExists(runs, c)) return std::nullopt;
    auto const& run = runs[static_cast<std::size_t>(c.runIndex)];
    int const n = static_cast<int>(run.sessions.size());
    int const delta = dir == Direction::Forward ? 1 : -1;
    for (int i = c.sessionIndex + delta; i >= 0 && i < n; i += delta) {
        if (run.sessions[static_cast<std::size_t>(i)].consider) {
            Cursor out = c;
            out.sessionIndex = i;
            return out;
        }
    }
    return std::nullopt;
}

// Automatic progression: called after the cursor's session has been passed.
// 1) next unchecked session in the direction within the same run,
// 2) otherwise wrap inside the run to any unchecked session,
// 3) otherwise (run completed) the entry session of the next open run.
// Returns the same cursor when nothing changes (e.g. everything completed).
inline Cursor advanceAfterPass(std::vector<Run> const& runs, Cursor c, Direction dir) {
    if (!cursorExists(runs, c)) return defaultCursor(runs, dir);
    auto const& run = runs[static_cast<std::size_t>(c.runIndex)];
    if (isRunDeepChecked(run)) return defaultCursor(runs, dir);

    int const n = static_cast<int>(run.sessions.size());
    int const delta = dir == Direction::Forward ? 1 : -1;
    auto isOpen = [&](int i) {
        auto const& s = run.sessions[static_cast<std::size_t>(i)];
        return s.consider && !s.checked;
    };
    for (int i = c.sessionIndex + delta; i >= 0 && i < n; i += delta)
        if (isOpen(i)) return Cursor{c.runIndex, i};
    // wrap within the run
    int const startWrap = dir == Direction::Forward ? 0 : n - 1;
    for (int i = startWrap; i >= 0 && i < n; i += delta)
        if (isOpen(i)) return Cursor{c.runIndex, i};
    return c;
}

// ---------------------------------------------------------------------------
// Restart helpers
// ---------------------------------------------------------------------------
inline void restartSession(Session& s) {
    s.checked = false;
    s.completedManually = false;
    s.attempts = 0;
    s.timePlayed = 0.f;
    s.firstRunFrom = s.firstRunTo = 0.f;
    s.bestRunFrom = s.bestRunTo = 0.f;
    s.startedAt = 0;
    s.completedAt = 0;
    s.attemptsToComplete = 0;
    s.completionCounter = 0;
}

// Restarting one session clears only its own contribution to the independent
// run totals; other sessions and the historical completion sequence survive.
inline void restartSession(Run& run, std::size_t sessionIndex) {
    if (sessionIndex >= run.sessions.size()) return;
    Session& session = run.sessions[sessionIndex];
    run.attempts = std::max(0, run.attempts - session.attempts);
    run.timePlayed = std::max(0.0, run.timePlayed - static_cast<double>(session.timePlayed));
    restartSession(session);
    run.checked = false;
}

inline void restartRun(Run& r) {
    r.checked = false;
    r.attempts = 0;
    r.timePlayed = 0.0;
    r.bestAttempt = {};
    // completionCounter deliberately remains monotonic: a restarted run is a
    // new completion event and must not reuse an earlier Discord dedupe key.
    for (auto& s : r.sessions) restartSession(s);
}

inline std::string formatPercent2(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f%%", static_cast<double>(std::round(v * 100.f) / 100.f));
    return buf;
}

// ---------------------------------------------------------------------------
// Statistics helpers
// ---------------------------------------------------------------------------
struct Totals {
    int attempts = 0;
    double timePlayed = 0.0;
};

inline Totals runTotals(Run const& r) {
    return {r.attempts, r.timePlayed};
}

inline Totals profileTotals(std::vector<Run> const& runs) {
    Totals t;
    for (auto const& r : runs) {
        auto rt = runTotals(r);
        t.attempts += rt.attempts;
        t.timePlayed += rt.timePlayed;
    }
    return t;
}

// Best progress inside a session, 0..100 (% of the session covered by the best attempt).
inline float sessionBestPercent(Session const& s) {
    if (s.checked) return 100.f;
    float const len = s.to - s.from;
    if (len <= EPS) return 0.f;
    float const cov = std::clamp((s.bestRunTo - s.bestRunFrom) / len, 0.f, 1.f);
    return cov * 100.f;
}

inline std::string formatPercent(float v) {
    char buf[32];
    float const r = std::round(v * 100.f) / 100.f;
    if (nearlyEqual(r, std::round(r), 0.005f)) std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(std::lround(r)));
    else std::snprintf(buf, sizeof(buf), "%.2f%%", static_cast<double>(r));
    return buf;
}

inline std::string formatDuration(double seconds) {
    if (!(seconds > 0)) return "0s";
    long long total = static_cast<long long>(std::llround(seconds));
    long long const h = total / 3600;
    long long const m = (total % 3600) / 60;
    long long const s = total % 60;
    char buf[64];
    if (h > 0) std::snprintf(buf, sizeof(buf), "%lldh %02lldm %02llds", h, m, s);
    else if (m > 0) std::snprintf(buf, sizeof(buf), "%lldm %02llds", m, s);
    else std::snprintf(buf, sizeof(buf), "%llds", s);
    return buf;
}

} // namespace zetkrieg::core
