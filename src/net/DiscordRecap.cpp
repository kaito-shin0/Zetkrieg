#include "DiscordRecap.hpp"

#include <zetkrieg/core/Recap.hpp>

using namespace geode::prelude;

namespace zetkrieg {

DiscordRecap* DiscordRecap::get() {
    static DiscordRecap instance;
    return &instance;
}

bool DiscordRecap::post(std::string const& url, std::string const& jsonBody, Callback callback, bool automatic) {
    if (!core::isValidDiscordWebhookUrl(url)) {
        if (callback) callback(false, "Invalid Discord webhook URL");
        return false;
    }
    if (m_inFlight) {
        if (automatic) {
            m_autoQueue.push_back({url, jsonBody, std::move(callback)});
            return true;
        }
        if (callback) callback(false, "A recap is already being sent");
        return false;
    }
    auto const now = std::chrono::steady_clock::now();
    if (!automatic && m_lastSend.time_since_epoch().count() != 0 && now - m_lastSend < std::chrono::seconds(3)) {
        if (callback) callback(false, "Please wait a moment before sending again");
        return false;
    }
    m_lastSend = now;
    m_inFlight = true;

    // Build and send in one expression: the builder methods return references
    // to the temporary request, the future returned by post() owns a copy.
    auto future = web::WebRequest()
                      .userAgent("Zetkrieg/1.0 (Geode mod; kaito.zetkrieg)")
                      .header("Content-Type", "application/json")
                      .bodyString(jsonBody)
                      .timeout(asp::Duration::fromSecs(15))
                      .post(url);

    std::string const masked = core::maskWebhookUrl(url);
    m_task.spawn(std::move(future), [this, callback, masked](web::WebResponse res) {
        m_inFlight = false;
        if (res.ok()) {
            debugLog("webhook delivered to {} (HTTP {})", masked, res.code());
            if (callback) callback(true, "Recap sent to Discord");
        } else {
            std::string reason;
            if (res.code() == 401 || res.code() == 403 || res.code() == 404) reason = "Discord rejected the webhook (check the URL)";
            else if (res.code() == 429) reason = "Discord rate limit reached, try again later";
            else if (res.code() >= 500) reason = "Discord is unavailable right now";
            else if (res.code() <= 0) reason = "Network error while contacting Discord";
            else reason = fmt::format("Discord returned HTTP {}", res.code());
            // The error message may contain the response body but never the URL.
            log::warn("Zetkrieg webhook failed ({}): HTTP {} {}", masked, res.code(), res.errorMessage());
            if (callback) callback(false, reason);
        }
        sendNextAutomatic();
    });
    return true;
}

void DiscordRecap::sendNextAutomatic() {
    if (m_inFlight || m_autoQueue.empty()) return;
    PendingAutomatic next = std::move(m_autoQueue.front());
    m_autoQueue.pop_front();
    post(next.url, next.jsonBody, std::move(next.callback), true);
}

bool DiscordRecap::sendRecap(Profile& profile, std::string const& trigger, Callback callback) {
    auto* store = ZetStore::get();
    if (!store->discordEnabled()) {
        if (callback) callback(false, "Discord integration is disabled");
        return false;
    }
    std::string const url = store->discordWebhook();
    if (url.empty()) {
        if (callback) callback(false, "No webhook URL configured");
        return false;
    }
    auto recap = core::buildRecap(profile.levelName, profile.runs, store->cursorOf(profile), profile.bestRun, trigger,
                                  std::time(nullptr));
    return post(url, core::buildDiscordPayloadJson(recap), std::move(callback));
}

bool DiscordRecap::sendTest(Callback callback) {
    auto* store = ZetStore::get();
    std::string const url = store->discordWebhook();
    if (url.empty()) {
        if (callback) callback(false, "No webhook URL configured");
        return false;
    }
    std::string const body =
        "{\"username\":\"Zetkrieg\",\"embeds\":[{\"title\":\"\xE2\x9C\x85 Zetkrieg webhook test\",\"color\":16711762,"
        "\"description\":\"This channel will receive Zetkrieg run recaps.\"}]}";
    return post(url, body, std::move(callback));
}

void DiscordRecap::onAttemptRecorded(Profile& profile, AttemptRecord const& record) {
    auto* store = ZetStore::get();
    if (!store->discordEnabled() || !store->discordAutoRecap()) return;

    auto const& res = record.result;
    // Session passes and ordinary deaths are deliberately quiet: only the
    // existing progression model's first RunCompleted outcome sends a recap.
    if (!core::isRunCompletionEvent(res)) return;
    if (res.runIndex < 0 || res.sessionIndex < 0) return;
    if (static_cast<std::size_t>(res.runIndex) >= profile.runs.size()) return;
    auto const& run = profile.runs[static_cast<std::size_t>(res.runIndex)];
    if (static_cast<std::size_t>(res.sessionIndex) >= run.sessions.size() || run.completionCounter <= 0) return;

    std::string const url = store->discordWebhook();
    if (url.empty() || !core::isValidDiscordWebhookUrl(url)) {
        log::warn("Zetkrieg auto recap skipped: no valid Discord webhook URL is configured");
        return;
    }

    // Build the immutable run snapshot from the result's run/session indices,
    // not the profile cursor (which can already point at the next run).
    auto const recap = core::buildRecapForRun(profile.levelName, profile.runs, res.runIndex, res.sessionIndex,
                                              profile.bestRun, "run", std::time(nullptr));
    std::string const payload = core::buildDiscordPayloadJson(recap);
    std::string const key = core::runCompletionRecapKey(profile.id, run.id, run.completionCounter);
    if (!store->markRecapSent(profile, key)) {
        debugLog("auto run recap skipped, already queued: {}", key);
        return;
    }

    // Automatic completion messages queue behind an in-flight manual/test
    // request, so a successful run completion is not silently dropped.
    post(url, payload, [](bool ok, std::string msg) {
        if (!ok) log::warn("Zetkrieg auto run recap not sent: {}", msg);
    }, true);
}

} // namespace zetkrieg
