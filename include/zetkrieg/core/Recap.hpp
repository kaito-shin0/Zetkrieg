#pragma once

// ---------------------------------------------------------------------------
// Zetkrieg Discord recap model.
// Pure C++ (no Geode dependency) so the payload can be unit-tested.
// ---------------------------------------------------------------------------

#include "Progression.hpp"

#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>
#include <vector>

namespace zetkrieg::core {

struct SessionRecap {
    int number = 0; // 1-based inside the run
    float from = 0.f;
    float to = 0.f;
    bool checked = false;
    bool consider = true;
    bool completedManually = false;
    // For completed sessions this is attemptsToComplete; for open sessions it
    // is the current session-specific attempt count.
    int attempts = 0;
    double timePlayed = 0.0;
};

struct RunRecap {
    std::string levelName;
    std::string trigger; // "run" or "manual"
    int runNumber = 0;
    int totalRuns = 0;
    int completedSessions = 0;
    int totalSessions = 0;
    // Total attempts/time for the selected run (not the whole profile).
    int totalAttempts = 0;
    double totalPlaytime = 0.0;
    // Kept as explicit run-scoped fields for the Discord embed's detail fields.
    int runAttempts = 0;
    double runPlaytime = 0.0;
    BestRun runBestAttempt; // best single attempt assigned to this run
    BestRun overallBestRun; // profile-wide best single-attempt [from, to]
    bool runCompleted = false;
    // Current (cursor or just-completed) session.
    int currentSessionNumber = 0;
    float currentFrom = 0.f;
    float currentTo = 0.f;
    int currentSessionAttempts = 0;
    std::time_t generatedAt = 0;
    std::vector<SessionRecap> sessions;
};

inline int recapAttemptsFor(Session const& session) {
    if (session.checked && session.attemptsToComplete > 0) return session.attemptsToComplete;
    return std::max(0, session.attempts);
}

// Builds a snapshot for an explicitly selected run. This is important for the
// completion callback: the profile cursor may already have advanced to the
// next run by the time the Discord request is constructed.
inline RunRecap buildRecapForRun(std::string levelName, std::vector<Run> const& runs, int runIndex,
                                 int currentSessionIndex, BestRun overallBestRun,
                                 std::string trigger, std::time_t now) {
    RunRecap r;
    r.levelName = std::move(levelName);
    r.trigger = std::move(trigger);
    r.generatedAt = now;
    r.overallBestRun = overallBestRun;
    r.totalRuns = computeMeta(runs).totalRuns;
    if (runIndex < 0 || static_cast<std::size_t>(runIndex) >= runs.size()) return r;

    Run const& run = runs[static_cast<std::size_t>(runIndex)];
    r.runNumber = run.number;
    r.runBestAttempt = run.bestAttempt;
    r.runCompleted = isRunDeepChecked(run);
    auto const totals = runTotals(run);
    r.totalAttempts = r.runAttempts = totals.attempts;
    r.totalPlaytime = r.runPlaytime = totals.timePlayed;

    for (std::size_t i = 0; i < run.sessions.size(); ++i) {
        Session const& session = run.sessions[i];
        SessionRecap recap;
        recap.number = static_cast<int>(i) + 1;
        recap.from = session.from;
        recap.to = session.to;
        recap.checked = session.checked;
        recap.consider = session.consider;
        recap.completedManually = session.completedManually;
        recap.attempts = recapAttemptsFor(session);
        recap.timePlayed = session.timePlayed;
        if (session.consider) {
            r.totalSessions++;
            if (session.checked) r.completedSessions++;
        }
        r.sessions.push_back(recap);
    }

    if (run.sessions.empty()) return r;
    if (currentSessionIndex < 0 || static_cast<std::size_t>(currentSessionIndex) >= run.sessions.size())
        currentSessionIndex = entrySessionIndex(run, Direction::Forward);
    if (currentSessionIndex < 0) return r;

    Session const& current = run.sessions[static_cast<std::size_t>(currentSessionIndex)];
    r.currentSessionNumber = currentSessionIndex + 1;
    r.currentFrom = current.from;
    r.currentTo = current.to;
    r.currentSessionAttempts = std::max(0, current.attempts);
    return r;
}

inline RunRecap buildRecap(std::string levelName, std::vector<Run> const& runs, Cursor cursor,
                           BestRun overallBestRun, std::string trigger, std::time_t now) {
    if (!cursorExists(runs, cursor)) {
        if (runs.empty()) return {};
        cursor = defaultCursor(runs, Direction::Forward);
        if (!cursorExists(runs, cursor)) return {};
    }
    return buildRecapForRun(std::move(levelName), runs, cursor.runIndex, cursor.sessionIndex,
                            overallBestRun, std::move(trigger), now);
}

inline bool isRunCompletionEvent(AttemptResult const& result) {
    return result.outcome == AttemptOutcome::RunCompleted;
}

inline std::string runCompletionRecapKey(std::string_view profileId, std::string_view runId,
                                         int completionCounter) {
    return "auto-run-v2:" + std::string(profileId) + ":" + std::string(runId) + ":" +
           std::to_string(completionCounter);
}

inline bool claimRecapKey(std::vector<std::string>& recentKeys, std::string const& key,
                          std::size_t maxEntries = 64) {
    if (std::find(recentKeys.begin(), recentKeys.end(), key) != recentKeys.end()) return false;
    recentKeys.push_back(key);
    if (recentKeys.size() > maxEntries)
        recentKeys.erase(recentKeys.begin(), recentKeys.begin() + (recentKeys.size() - maxEntries));
    return true;
}

// ---------------------------------------------------------------------------
// Minimal JSON helpers (RFC 8259 string escaping).
// ---------------------------------------------------------------------------
inline std::string jsonEscape(std::string_view in) {
    std::string out;
    out.reserve(in.size() + 8);
    for (unsigned char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

inline std::string jsonString(std::string_view in) { return "\"" + jsonEscape(in) + "\""; }

inline std::string formatTimestampUtc(std::time_t t) {
    if (t <= 0) return "";
    std::tm tmv{};
#if defined(_WIN32)
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tmv);
    return buf;
}

// Truncates UTF-8 safely (does not cut inside a multi-byte sequence).
inline std::string truncateUtf8(std::string s, std::size_t maxBytes) {
    if (s.size() <= maxBytes) return s;
    std::size_t cut = maxBytes;
    while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
    s.resize(cut);
    return s;
}

inline std::string truncateUtf8WithEllipsis(std::string s, std::size_t maxBytes) {
    if (s.size() <= maxBytes) return s;
    if (maxBytes <= 3) return truncateUtf8(std::move(s), maxBytes);
    s = truncateUtf8(std::move(s), maxBytes - 3);
    s += "...";
    return s;
}

inline std::vector<std::string> buildSessionLineList(RunRecap const& r) {
    std::vector<std::string> lines;
    for (auto const& session : r.sessions) {
        if (!session.consider) continue;
        std::string line = "\xE2\x80\xA2 Session " + std::to_string(session.number) + ": " +
                           formatPercent(session.from) + " \xE2\x86\x92 " + formatPercent(session.to) +
                           " | Attempts: " + std::to_string(std::max(0, session.attempts));
        if (session.checked) {
            line += session.completedManually ? " | Manual \xE2\x9C\x93" : " \xE2\x9C\x93";
        } else {
            line += " (In Progress)";
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

inline std::string buildSessionLines(RunRecap const& r) {
    std::string lines;
    for (auto const& line : buildSessionLineList(r)) {
        if (!lines.empty()) lines += "\n";
        lines += line;
    }
    return lines;
}

inline std::string formatBestRun(BestRun const& best) {
    if (!best.valid()) return "Not recorded";
    return formatPercent(best.from) + " \xE2\x80\x93 " + formatPercent(best.to);
}

inline std::string formatBestRunForRecap(BestRun const& best) {
    if (!best.valid()) return "Not recorded";
    // The distance is percentage-point subtraction, not a relative increase
    // and not the absolute end percentage.
    float const distance = best.to - best.from;
    return formatBestRun(best) + " (" + formatPercent(distance) + ")";
}

inline std::string buildRecapPlainText(RunRecap const& r) {
    std::string t;
    t += "ZETKRIEG RUN SUMMARY\n";
    t += "Level: " + r.levelName + "\n";
    t += "Run: " + std::to_string(r.runNumber) + " / " + std::to_string(r.totalRuns) + "\n";
    t += "Completed Sessions: " + std::to_string(r.completedSessions) + " / " + std::to_string(r.totalSessions) + "\n";
    t += "Total Attempts: " + std::to_string(r.totalAttempts) + "\n";
    t += "Total Playtime: " + formatDuration(r.totalPlaytime) + "\n";
    t += "Best Run in This Run: " + formatBestRunForRecap(r.runBestAttempt) + "\n";
    t += "Overall Best Run: " + formatBestRunForRecap(r.overallBestRun) + "\n";
    t += "Session Results:\n" + buildSessionLines(r) + "\n";
    if (r.trigger == "manual") {
        t += "Current Session: " + std::to_string(r.currentSessionNumber) + ", " +
             formatPercent(r.currentFrom) + " \xE2\x86\x92 " + formatPercent(r.currentTo) + " | Attempts: " +
             std::to_string(r.currentSessionAttempts) + "\n";
    }
    t += "Run Attempts: " + std::to_string(r.runAttempts) + "\n";
    t += "Run Playtime: " + formatDuration(r.runPlaytime) + "\n";
    t += "Current Run Status\nRun Completed: ";
    t += r.runCompleted ? "\xE2\x9C\x85\n" : "No (In Progress)\n";
    return t;
}

struct DiscordEmbedField {
    std::string name;
    std::string value;
    bool inlineField = false;
};

inline std::vector<DiscordEmbedField> packSessionFields(std::vector<std::string> const& lines,
                                                        std::size_t includedCount) {
    std::vector<std::string> chunks;
    for (std::size_t i = 0; i < includedCount; ++i) {
        auto const& line = lines[i];
        if (chunks.empty() || chunks.back().size() + 1 + line.size() > 1024) chunks.emplace_back(line);
        else chunks.back() += "\n" + line;
    }
    if (includedCount < lines.size()) {
        std::string const notice = "\xE2\x80\xA6 " + std::to_string(lines.size() - includedCount) +
                                   " additional session(s) omitted because of Discord's embed size limit.";
        if (chunks.empty() || chunks.back().size() + 1 + notice.size() > 1024) chunks.push_back(notice);
        else chunks.back() += "\n" + notice;
    }

    std::vector<DiscordEmbedField> fields;
    fields.reserve(chunks.size());
    for (std::size_t i = 0; i < chunks.size(); ++i) {
        std::string name = i == 0 ? "Session Results" : "Session Results (" + std::to_string(i + 1) + ")";
        fields.push_back({std::move(name), std::move(chunks[i]), false});
    }
    return fields;
}

inline bool discordEmbedFits(std::string const& title, std::string const& description,
                             std::string const& footer, std::vector<DiscordEmbedField> const& fields) {
    if (description.size() > 4096 || fields.size() > 25) return false;
    std::size_t total = title.size() + description.size() + footer.size();
    for (auto const& field : fields) {
        if (field.name.size() > 256 || field.value.empty() || field.value.size() > 1024) return false;
        total += field.name.size() + field.value.size();
    }
    return total <= 6000;
}

// Builds one Discord message. Session lines are packed on line boundaries into
// fields; if the API's hard embed limits are reached, the payload names the
// number omitted instead of silently cutting a line or UTF-8 character.
inline std::string buildDiscordPayloadJson(RunRecap const& r) {
    std::string const title = r.trigger == "run" ? "\xF0\x9F\x8F\x81 ZETKRIEG RUN SUMMARY"
                                                 : "\xF0\x9F\x8E\xae ZETKRIEG RUN RECAP";
    int const color = r.trigger == "run" ? 0x57F287 : 0xFF0052;
    std::string const levelName = truncateUtf8WithEllipsis(r.levelName, 256);
    std::string const footer = "Zetkrieg \xE2\x80\xA2 kaito.zetkrieg \xE2\x80\xA2 trigger: " + r.trigger;

    std::string description;
    description += "\xF0\x9F\x93\x8C **Level:** " + levelName + "\n";
    description += "\xF0\x9F\x8F\x81 **Run:** " + std::to_string(r.runNumber) + " / " + std::to_string(r.totalRuns) + "\n";
    description += "\xF0\x9F\x93\x8A **Completed Sessions:** " + std::to_string(r.completedSessions) + " / " +
                   std::to_string(r.totalSessions) + "\n";
    description += "\xF0\x9F\x94\x84 **Total Attempts:** " + std::to_string(r.totalAttempts) + "\n";
    description += "\xE2\x8F\xB1\xEF\xB8\x8F **Total Playtime:** " + formatDuration(r.totalPlaytime) + "\n";
    description += "\xF0\x9F\x8E\xAF **Best Run in This Run:** " + formatBestRunForRecap(r.runBestAttempt) + "\n";
    description += "\xF0\x9F\x8F\x86 **Overall Best Run:** " + formatBestRunForRecap(r.overallBestRun);

    std::vector<DiscordEmbedField> fields;
    if (r.trigger == "manual") {
        std::string const current = r.currentSessionNumber > 0
                                        ? "Session " + std::to_string(r.currentSessionNumber) + ": " +
                                              formatPercent(r.currentFrom) + " \xE2\x86\x92 " + formatPercent(r.currentTo) +
                                              " | Attempts: " + std::to_string(std::max(0, r.currentSessionAttempts))
                                        : "No current session";
        fields.push_back({"Current Session", current, false});
    }
    fields.push_back({"Current Run Status", r.runCompleted ? "Run Completed: \xE2\x9C\x85" : "Run In Progress: \xE2\x8F\xB3", false});
    fields.push_back({"Run Attempts", std::to_string(r.runAttempts), true});
    fields.push_back({"Run Playtime", formatDuration(r.runPlaytime), true});

    auto const sessionLines = buildSessionLineList(r);
    std::size_t low = 0;
    std::size_t high = sessionLines.size();
    std::vector<DiscordEmbedField> bestSessionFields;
    // The number of included whole lines is monotonic with the required space.
    // Test the all-sessions case first, then find the largest fitting prefix.
    auto candidateFields = packSessionFields(sessionLines, high);
    auto allFields = fields;
    allFields.insert(allFields.end(), candidateFields.begin(), candidateFields.end());
    if (discordEmbedFits(title, description, footer, allFields)) {
        bestSessionFields = std::move(candidateFields);
        low = high;
    } else {
        while (low < high) {
            std::size_t const mid = low + (high - low + 1) / 2;
            auto candidate = packSessionFields(sessionLines, mid);
            auto combined = fields;
            combined.insert(combined.end(), candidate.begin(), candidate.end());
            if (discordEmbedFits(title, description, footer, combined)) {
                low = mid;
                bestSessionFields = std::move(candidate);
            } else {
                high = mid - 1;
            }
        }
        if (low == 0 && bestSessionFields.empty()) bestSessionFields = packSessionFields(sessionLines, 0);
    }
    // Keep the session results immediately after the run summary, before the
    // compact Current Session / Status / Run totals details.
    std::vector<DiscordEmbedField> orderedFields = std::move(bestSessionFields);
    orderedFields.insert(orderedFields.end(), fields.begin(), fields.end());
    fields = std::move(orderedFields);

    std::string fieldsJson;
    for (auto const& field : fields) {
        if (!fieldsJson.empty()) fieldsJson += ",";
        fieldsJson += "{\"name\":" + jsonString(field.name) + ",\"value\":" + jsonString(field.value) +
                      ",\"inline\":" + (field.inlineField ? "true" : "false") + "}";
    }

    std::string json = "{";
    json += "\"username\":\"Zetkrieg\",";
    json += "\"embeds\":[{";
    json += "\"title\":" + jsonString(title) + ",";
    json += "\"color\":" + std::to_string(color) + ",";
    json += "\"description\":" + jsonString(description) + ",";
    json += "\"fields\":[" + fieldsJson + "],";
    json += "\"footer\":{\"text\":" + jsonString(footer) + "}";
    if (r.generatedAt > 0) json += ",\"timestamp\":" + jsonString(formatTimestampUtc(r.generatedAt));
    json += "}]}";
    return json;
}

// Accepts only Discord webhook endpoints (https).
inline bool isValidDiscordWebhookUrl(std::string_view url) {
    static constexpr std::string_view prefixes[] = {
        "https://discord.com/api/webhooks/",
        "https://discordapp.com/api/webhooks/",
        "https://ptb.discord.com/api/webhooks/",
        "https://canary.discord.com/api/webhooks/",
    };
    if (url.size() > 512) return false;
    for (auto p : prefixes) {
        if (url.size() > p.size() && url.substr(0, p.size()) == p) {
            std::string_view rest = url.substr(p.size());
            auto slash = rest.find('/');
            if (slash == std::string_view::npos || slash == 0 || slash + 1 >= rest.size()) return false;
            for (char c : rest.substr(0, slash))
                if (c < '0' || c > '9') return false;
            for (char c : rest.substr(slash + 1)) {
                bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-';
                if (!ok) return false;
            }
            return true;
        }
    }
    return false;
}

// Masks a webhook URL for logs: keeps the host and hides id/token.
inline std::string maskWebhookUrl(std::string_view url) {
    auto pos = url.find("/api/webhooks/");
    if (pos == std::string_view::npos) return "<webhook>";
    return std::string(url.substr(0, pos)) + "/api/webhooks/***";
}

} // namespace zetkrieg::core
