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
    float bestPercent = 0.f; // % of the session covered by the best attempt
    int attempts = 0;
    double timePlayed = 0.0;
};

struct RunRecap {
    std::string levelName;
    std::string trigger; // "session", "run", "manual"
    int runNumber = 0;
    int totalRuns = 0;
    int completedSessions = 0;
    int totalSessions = 0;
    int runAttempts = 0;
    double runPlaytime = 0.0;
    int totalAttempts = 0;    // whole profile
    double totalPlaytime = 0.0; // whole profile
    float overallBestRun = 0.f; // best attempt that started at 0%
    // Current (cursor) session
    int currentSessionNumber = 0;
    float currentFrom = 0.f;
    float currentTo = 0.f;
    std::time_t sessionStart = 0;
    std::time_t sessionEnd = 0; // 0 while the session is still open
    double sessionDuration = 0.0;
    std::time_t generatedAt = 0;
    std::vector<SessionRecap> sessions;
};

inline RunRecap buildRecap(std::string levelName, std::vector<Run> const& runs, Cursor cursor,
                           float overallBestRun, std::string trigger, std::time_t now) {
    RunRecap r;
    r.levelName = std::move(levelName);
    r.trigger = std::move(trigger);
    r.generatedAt = now;
    r.overallBestRun = overallBestRun;

    auto const meta = computeMeta(runs);
    r.totalRuns = meta.totalRuns;

    if (!cursorExists(runs, cursor)) {
        if (runs.empty()) return r;
        cursor = defaultCursor(runs, Direction::Forward);
        if (!cursorExists(runs, cursor)) return r;
    }
    Run const& run = runs[static_cast<std::size_t>(cursor.runIndex)];
    r.runNumber = run.number;

    auto const totals = profileTotals(runs);
    r.totalAttempts = totals.attempts;
    r.totalPlaytime = totals.timePlayed;
    auto const rt = runTotals(run);
    r.runAttempts = rt.attempts;
    r.runPlaytime = rt.timePlayed;

    int number = 0;
    for (std::size_t i = 0; i < run.sessions.size(); ++i) {
        Session const& s = run.sessions[i];
        SessionRecap sr;
        sr.number = static_cast<int>(i) + 1;
        sr.from = s.from;
        sr.to = s.to;
        sr.checked = s.checked;
        sr.consider = s.consider;
        sr.bestPercent = sessionBestPercent(s);
        sr.attempts = s.attempts;
        sr.timePlayed = s.timePlayed;
        if (s.consider) {
            r.totalSessions++;
            if (s.checked) r.completedSessions++;
        }
        r.sessions.push_back(sr);
        (void)number;
    }

    Session const& cur = run.sessions[static_cast<std::size_t>(cursor.sessionIndex)];
    r.currentSessionNumber = cursor.sessionIndex + 1;
    r.currentFrom = cur.from;
    r.currentTo = cur.to;
    r.sessionStart = cur.startedAt;
    r.sessionEnd = cur.completedAt;
    if (cur.startedAt > 0) {
        std::time_t const endRef = cur.completedAt > 0 ? cur.completedAt : now;
        r.sessionDuration = std::difftime(endRef, cur.startedAt);
        if (r.sessionDuration < 0) r.sessionDuration = 0;
    }
    return r;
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

inline std::string formatClockUtc(std::time_t t) {
    if (t <= 0) return "-";
    std::tm tmv{};
#if defined(_WIN32)
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%H:%M:%S UTC", &tmv);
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

// Session list in the embed description (Discord limit: 4096 chars).
inline std::string buildSessionLines(RunRecap const& r) {
    std::string lines;
    int hidden = 0;
    for (auto const& s : r.sessions) {
        if (!s.consider) continue;
        std::string line = "- Session " + std::to_string(s.number) + ": " + formatPercent(s.from) + " \xE2\x86\x92 " +
                           formatPercent(s.to) + " | Best: " + formatPercent(s.bestPercent);
        if (s.checked) line += " \xE2\x9C\x85";
        line += "\n";
        if (lines.size() + line.size() > 3600) {
            hidden++;
            continue;
        }
        lines += line;
    }
    if (hidden > 0) lines += "... and " + std::to_string(hidden) + " more sessions\n";
    return lines;
}

inline std::string buildRecapPlainText(RunRecap const& r) {
    std::string t;
    t += "ZETKRIEG RUN RECAP\n";
    t += "Level: " + r.levelName + "\n";
    t += "Run: " + std::to_string(r.runNumber) + "/" + std::to_string(r.totalRuns) + "\n";
    t += "Completed Sessions: " + std::to_string(r.completedSessions) + "/" + std::to_string(r.totalSessions) + "\n";
    t += "Total Attempts: " + std::to_string(r.totalAttempts) + "\n";
    t += "Total Playtime: " + formatDuration(r.totalPlaytime) + "\n";
    t += "Overall Best Run: " + formatPercent(r.overallBestRun) + "\n";
    t += "Session Results:\n" + buildSessionLines(r);
    return t;
}

// Builds the full Discord webhook body (JSON) using embeds.
inline std::string buildDiscordPayloadJson(RunRecap const& r) {
    std::string const title = r.trigger == "run" ? "\xF0\x9F\x8F\x81 ZETKRIEG RUN COMPLETED"
                                                 : "\xF0\x9F\x8E\xAE ZETKRIEG RUN RECAP";
    int const color = r.trigger == "run" ? 0x57F287 : 0xFF0052;

    std::string description;
    description += "\xF0\x9F\x93\x8C **Level:** " + r.levelName + "\n";
    description += "\xF0\x9F\x8F\x81 **Run:** " + std::to_string(r.runNumber) + " / " + std::to_string(r.totalRuns) + "\n";
    description += "\xF0\x9F\x93\x8A **Completed Sessions:** " + std::to_string(r.completedSessions) + " / " +
                   std::to_string(r.totalSessions) + "\n";
    description += "\xF0\x9F\x94\x81 **Total Attempts:** " + std::to_string(r.totalAttempts) + "\n";
    description += "\xE2\x8F\xB1\xEF\xB8\x8F **Total Playtime:** " + formatDuration(r.totalPlaytime) + "\n";
    description += "\xF0\x9F\x8F\x86 **Overall Best Run:** " + formatPercent(r.overallBestRun) + "\n\n";
    description += "**Session Results:**\n" + buildSessionLines(r);
    description = truncateUtf8(description, 4000);

    std::string fields;
    auto addField = [&](std::string const& name, std::string const& value, bool inlineField) {
        if (!fields.empty()) fields += ",";
        fields += "{\"name\":" + jsonString(name) + ",\"value\":" + jsonString(truncateUtf8(value, 1000)) +
                  ",\"inline\":" + (inlineField ? "true" : "false") + "}";
    };
    std::string const current = "Session " + std::to_string(r.currentSessionNumber) + ": " + formatPercent(r.currentFrom) +
                                " \xE2\x86\x92 " + formatPercent(r.currentTo);
    addField("Current Session", current, false);
    addField("Session Start", formatClockUtc(r.sessionStart), true);
    addField("Session End", r.sessionEnd > 0 ? formatClockUtc(r.sessionEnd) : "In progress", true);
    addField("Session Duration", formatDuration(r.sessionDuration), true);
    addField("Run Attempts", std::to_string(r.runAttempts), true);
    addField("Run Playtime", formatDuration(r.runPlaytime), true);

    std::string json = "{";
    json += "\"username\":\"Zetkrieg\",";
    json += "\"embeds\":[{";
    json += "\"title\":" + jsonString(title) + ",";
    json += "\"color\":" + std::to_string(color) + ",";
    json += "\"description\":" + jsonString(description) + ",";
    json += "\"fields\":[" + fields + "],";
    json += "\"footer\":{\"text\":" + jsonString("Zetkrieg \xE2\x80\xA2 kaito.zetkrieg \xE2\x80\xA2 trigger: " + r.trigger) + "}";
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
