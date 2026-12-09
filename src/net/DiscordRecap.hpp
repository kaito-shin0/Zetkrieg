#pragma once

#include <Geode/Geode.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>

#include "../store/ZetStore.hpp"

#include <chrono>
#include <deque>
#include <functional>
#include <string>

namespace zetkrieg {

// Sends run recaps to a Discord webhook. Requests are asynchronous (the task
// holder lives in this singleton, so a request survives scene changes) and the
// webhook URL is never logged.
class DiscordRecap {
public:
    using Callback = std::function<void(bool ok, std::string message)>;

    static DiscordRecap* get();

    // trigger: "run" or "manual". Returns false (and reports why through
    // the callback) when nothing was sent.
    bool sendRecap(Profile& profile, std::string const& trigger, Callback callback = nullptr);

    // Sends a tiny test embed to verify the webhook configuration.
    bool sendTest(Callback callback = nullptr);

    // Called from gameplay after an attempt; applies the auto-recap rules and
    // duplicate protection.
    void onAttemptRecorded(Profile& profile, AttemptRecord const& record);
    // Called for centralized automatic or manual session completion when it
    // closes a run; recaps always snapshot the completed run by its indices.
    void onRunCompleted(Profile& profile, int runIndex, int sessionIndex);

    bool isBusy() const { return m_inFlight || !m_autoQueue.empty(); }

private:
    struct PendingAutomatic {
        std::string url;
        std::string jsonBody;
        Callback callback;
    };

    DiscordRecap() = default;
    bool post(std::string const& url, std::string const& jsonBody, Callback callback, bool automatic = false);
    void sendNextAutomatic();

    geode::async::TaskHolder<geode::utils::web::WebResponse> m_task;
    std::deque<PendingAutomatic> m_autoQueue;
    bool m_inFlight = false;
    std::chrono::steady_clock::time_point m_lastSend{};
};

} // namespace zetkrieg
