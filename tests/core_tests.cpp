// Zetkrieg core tests - compiled with a plain C++20 compiler, no Geode needed.
//   g++ -std=c++20 -Wall -Wextra -Iinclude tests/core_tests.cpp -o core_tests && ./core_tests
//
// Pass "--json" to print the generated runs + a sample Discord payload as JSON
// (used by CI and by the website simulator cross-check).

#include <zetkrieg/core/Progression.hpp>
#include <zetkrieg/core/Recap.hpp>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

using namespace zetkrieg::core;

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond)                                                                           \
    do {                                                                                      \
        if (cond) {                                                                           \
            g_passed++;                                                                       \
        } else {                                                                              \
            g_failed++;                                                                       \
            std::fprintf(stderr, "CHECK FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                                     \
    } while (0)

static int g_idCounter = 0;
static std::string nextId() { return "id-" + std::to_string(++g_idCounter); }

static std::string rangesOf(Run const& r) {
    std::ostringstream o;
    for (std::size_t i = 0; i < r.sessions.size(); ++i) {
        if (i) o << ",";
        o << formatPercent(r.sessions[i].from) << "-" << formatPercent(r.sessions[i].to);
    }
    return o.str();
}

static void testGeneration() {
    auto runs = generateRuns({25.f, 50.f, 75.f}, nextId);
    CHECK(runs.size() == 4);
    CHECK(rangesOf(runs[0]) == "0%-25%,25%-50%,50%-75%,75%-100%");
    CHECK(rangesOf(runs[1]) == "0%-50%,25%-75%,50%-100%");
    CHECK(rangesOf(runs[2]) == "0%-75%,25%-100%");
    CHECK(rangesOf(runs[3]) == "0%-100%");
    CHECK(runs[0].number == 1 && runs[3].number == 4);

    // Unsorted input with duplicates and explicit 0/100 handled.
    auto runs2 = generateRuns({100.f, 40.f, 0.f, 40.f, 70.f}, nextId);
    CHECK(runs2.size() == 3);
    CHECK(rangesOf(runs2[0]) == "0%-40%,40%-70%,70%-100%");

    // Level without start positions: a single run with one session.
    auto runs3 = generateRuns({}, nextId);
    CHECK(runs3.size() == 1);
    CHECK(rangesOf(runs3[0]) == "0%-100%");

    // Out-of-range / NaN values are dropped or clamped.
    auto runs4 = generateRuns({-5.f, 50.f, 120.f, NAN}, nextId);
    CHECK(runs4.size() == 2);
    CHECK(rangesOf(runs4[0]) == "0%-50%,50%-100%");
    CHECK(rangesOf(runs4[1]) == "0%-100%");

    // Many start positions: run k has n-k sessions.
    std::vector<float> many;
    for (int i = 1; i < 16; ++i) many.push_back(i * 100.f / 16.f);
    auto runs5 = generateRuns(many, nextId);
    CHECK(runs5.size() == 16);
    for (std::size_t k = 0; k < runs5.size(); ++k) CHECK(runs5[k].sessions.size() == 16 - k);
}

// Helper replicating README examples: set up one run with given ranges/checked flags.
static std::vector<Run> singleRun(std::vector<std::tuple<float, float, bool>> const& defs) {
    Run r;
    r.id = nextId();
    r.number = 1;
    for (auto const& [from, to, checked] : defs) {
        Session s;
        s.id = nextId();
        s.from = from;
        s.to = to;
        s.checked = checked;
        r.sessions.push_back(s);
    }
    return {r};
}

static void testAssignmentExamples() {
    // 20->40 | 10->30, 20->30, 30->40 unchecked -> 20->30 stats + PASS
    {
        auto runs = singleRun({{10, 30, false}, {20, 30, false}, {30, 40, false}});
        auto res = assignAttempt(runs, 20.f, 40.f, 5.f, 1000);
        CHECK(res.outcome == AttemptOutcome::SessionPassed);
        CHECK(res.sessionIndex == 1);
        CHECK(runs[0].sessions[1].checked);
        CHECK(runs[0].sessions[1].attempts == 1);
        CHECK(!runs[0].sessions[2].checked);
    }
    // 25->28 | 10->30, 20->35, 25->40 unchecked -> 25->40 stats (best coverage? no: coverage rule)
    {
        auto runs = singleRun({{10, 30, false}, {20, 35, false}, {25, 40, false}});
        auto res = assignAttempt(runs, 25.f, 28.f, 1.f, 1000);
        CHECK(res.outcome == AttemptOutcome::Counted);
        CHECK(res.sessionIndex == 2);
        CHECK(runs[0].sessions[2].attempts == 1);
    }
    // 40->60 | 30->50, 50->70 unchecked: equal coverage (50%) and equal start
    // distance. Blitzkrieg's README says 30->50, but its actual RunWindow code
    // breaks the tie with "larger from wins" and selects 50->70. Zetkrieg follows
    // the real code behaviour.
    {
        auto runs = singleRun({{30, 50, false}, {50, 70, false}});
        auto res = assignAttempt(runs, 40.f, 60.f, 1.f, 1000);
        CHECK(res.outcome == AttemptOutcome::Counted);
        CHECK(res.sessionIndex == 1);
    }
    // 65->100 | 50->70 checked, 70->85 unchecked, 85->100 unchecked -> 70->85 stats + PASS
    {
        auto runs = singleRun({{50, 70, true}, {70, 85, false}, {85, 100, false}});
        auto res = assignAttempt(runs, 65.f, 100.f, 1.f, 1000);
        CHECK(res.outcome == AttemptOutcome::SessionPassed);
        CHECK(res.sessionIndex == 1);
        CHECK(!runs[0].sessions[2].checked);
    }
    // 0->100 | 0->20 c, 20->40 c, 40->60 u, 60->80 u, 80->100 u -> 40->60 stats + PASS
    {
        auto runs = singleRun({{0, 20, true}, {20, 40, true}, {40, 60, false}, {60, 80, false}, {80, 100, false}});
        auto res = assignAttempt(runs, 0.f, 100.f, 1.f, 1000);
        CHECK(res.outcome == AttemptOutcome::SessionPassed);
        CHECK(res.sessionIndex == 2);
    }
    // All touched sessions already checked -> counts another pass on the checked pool.
    {
        auto runs = singleRun({{0, 50, true}, {50, 100, false}});
        auto res = assignAttempt(runs, 0.f, 30.f, 1.f, 1000);
        CHECK(res.outcome == AttemptOutcome::Counted);
        CHECK(res.sessionIndex == 0);
        CHECK(runs[0].sessions[0].completionCounter == 0);
        auto res2 = assignAttempt(runs, 0.f, 50.f, 1.f, 1001);
        CHECK(res2.outcome == AttemptOutcome::SessionPassed);
        CHECK(!res2.firstPass);
        CHECK(runs[0].sessions[0].completionCounter == 1);
    }
    // Attempt that touches nothing in the open run is dropped.
    {
        auto runs = singleRun({{0, 20, false}, {20, 40, true}});
        auto res = assignAttempt(runs, 60.f, 90.f, 1.f, 1000);
        CHECK(res.outcome == AttemptOutcome::Dropped);
    }
}

static void testRunCompletionAndCursor() {
    auto runs = generateRuns({25.f, 50.f, 75.f}, nextId);
    Cursor c = defaultCursor(runs, Direction::Forward);
    CHECK(c.runIndex == 0 && c.sessionIndex == 0);
    Cursor cr = defaultCursor(runs, Direction::Reverse);
    CHECK(cr.runIndex == 0 && cr.sessionIndex == 3);

    // Pass every session of run 1 in forward order, using automatic progression.
    std::time_t now = 2000;
    int passes = 0;
    while (true) {
        Session const& s = runs[0].sessions[c.sessionIndex];
        auto res = assignAttempt(runs, s.from, s.to, 10.f, now++);
        CHECK(res.outcome == AttemptOutcome::SessionPassed || res.outcome == AttemptOutcome::RunCompleted);
        passes++;
        Cursor next = advanceAfterPass(runs, c, Direction::Forward);
        if (res.outcome == AttemptOutcome::RunCompleted) {
            CHECK(next.runIndex == 1 && next.sessionIndex == 0);
            c = next;
            break;
        }
        CHECK(next.runIndex == 0 && next.sessionIndex == c.sessionIndex + 1);
        c = next;
        if (passes > 10) { CHECK(false); break; }
    }
    CHECK(passes == 4);
    CHECK(runs[0].checked);
    auto meta = computeMeta(runs);
    CHECK(meta.completedRuns == 1 && meta.currentRunNumber == 2 && meta.currentRunSessions == 3);

    // Reverse navigation on run 2: entry is the last session, stepping goes backwards.
    Cursor r2 = defaultCursor(runs, Direction::Reverse);
    CHECK(r2.runIndex == 1 && r2.sessionIndex == 2);
    auto step = stepCursor(runs, r2, Direction::Reverse);
    CHECK(step && step->sessionIndex == 1);
    auto step2 = stepCursor(runs, *step, Direction::Reverse);
    CHECK(step2 && step2->sessionIndex == 0);
    CHECK(!stepCursor(runs, *step2, Direction::Reverse)); // first session: no wrap
    CHECK(!stepCursor(runs, r2, Direction::Forward));     // last session: no wrap

    // Wrap inside the run when the direction's tail is already done:
    // pass session index 1 and 2 of run 2 while the cursor is at 1 (forward).
    assignAttempt(runs, runs[1].sessions[2].from, runs[1].sessions[2].to, 1.f, now++);
    Cursor mid{1, 1};
    assignAttempt(runs, runs[1].sessions[1].from, runs[1].sessions[1].to, 1.f, now++);
    Cursor wrapped = advanceAfterPass(runs, mid, Direction::Forward);
    CHECK(wrapped.runIndex == 1 && wrapped.sessionIndex == 0);

    // Sanitize an invalid cursor and a cursor pointing at a closed run.
    Cursor bad{7, 9};
    Cursor fixed = sanitizeCursor(runs, bad, Direction::Forward);
    CHECK(fixed.runIndex == 1 && fixed.sessionIndex == 0);
    Cursor closed{0, 2};
    Cursor fixed2 = sanitizeCursor(runs, closed, Direction::Forward);
    CHECK(fixed2.runIndex == 1);

    // Disabling the only open session closes run 2 -> cursor moves to run 3.
    runs[1].sessions[0].consider = false;
    CHECK(isRunDeepChecked(runs[1]));
    Cursor s2 = sanitizeCursor(runs, Cursor{1, 0}, Direction::Forward);
    CHECK(s2.runIndex == 2 && s2.sessionIndex == 0);
    runs[1].sessions[0].consider = true;
    // A disabled session in the middle is skipped by manual stepping.
    auto runsD = generateRuns({25.f, 50.f, 75.f}, nextId);
    runsD[0].sessions[1].consider = false;
    auto st = stepCursor(runsD, Cursor{0, 0}, Direction::Forward);
    CHECK(st && st->sessionIndex == 2);

    // Restart run clears everything, including the run-scoped best attempt.
    restartRun(runs[0]);
    CHECK(!runs[0].checked && !runs[0].bestAttempt.valid());
    for (auto const& s : runs[0].sessions) CHECK(!s.checked && s.attempts == 0);
    CHECK(firstOpenRunIndex(runs) == 0);

    // Everything completed: cursor parks on the last run, meta says allCompleted.
    auto tiny = generateRuns({}, nextId);
    auto res = assignAttempt(tiny, 0.f, 100.f, 30.f, 5000);
    CHECK(res.outcome == AttemptOutcome::RunCompleted);
    auto m2 = computeMeta(tiny);
    CHECK(m2.allCompleted && m2.completedRuns == 1);
    Cursor done = defaultCursor(tiny, Direction::Forward);
    CHECK(done.runIndex == 0 && done.sessionIndex == 0);
    auto res2 = assignAttempt(tiny, 0.f, 100.f, 30.f, 5001);
    CHECK(res2.outcome == AttemptOutcome::Dropped);
}

static void testProgressCrossingAndCentralCompletion() {
    CHECK(crossedProgressTarget(9.5f, 10.f, 10.f));
    CHECK(crossedProgressTarget(9.5f, 10.75f, 10.f)); // one sample may skip over the target
    CHECK(crossedProgressTarget(9.9999f, 10.0001f, 10.f)); // keep small float differences meaningful
    CHECK(!crossedProgressTarget(9.5f, 9.999f, 10.f));
    CHECK(!crossedProgressTarget(10.f, 10.5f, 10.f)); // starting at/after target is not a crossing
    CHECK(!crossedProgressTarget(11.f, 9.f, 10.f));
    CHECK(!crossedProgressTarget(NAN, 11.f, 10.f));

    auto runs = singleRun({{0.f, 10.f, false}, {10.f, 20.f, false}});
    CHECK(sessionIndexForStart(runs[0], 0.1f) == 0);
    CHECK(sessionIndexForStart(runs[0], 10.1f) == 1);

    auto const automatic = completeSession(runs[0], 0, CompletionSource::Automatic, 100);
    CHECK(automatic.completedNow && !automatic.runCompleted);
    CHECK(runs[0].sessions[0].checked && !runs[0].sessions[0].completedManually);
    CHECK(runs[0].sessions[0].attempts == 0 && runs[0].attempts == 0);
    auto const duplicateAutomatic = completeSession(runs[0], 0, CompletionSource::Automatic, 101);
    CHECK(!duplicateAutomatic.completedNow && !duplicateAutomatic.runCompleted);
    CHECK(runs[0].sessions[0].completedAt == 100);

    // Freeze attempt attribution to the session active at its start. Even after
    // immediate completion, the end-of-attempt callback must not credit the
    // next session or next run.
    auto const attempt = assignAttempt(runs, 0.f, 9.999f, 4.f, 102, 0, 0, true); // end sampling may round below the crossed target
    CHECK(attempt.outcome == AttemptOutcome::Counted);
    CHECK(attempt.runIndex == 0 && attempt.sessionIndex == 0);
    CHECK(attempt.newBestAttempt);
    CHECK(runs[0].attempts == 1 && runs[0].sessions[0].attempts == 1);
    CHECK(runs[0].sessions[1].attempts == 0);
    CHECK(runs[0].sessions[0].attemptsToComplete == 1);
    BestRun const bestBeforeManual = runs[0].bestAttempt;

    int const attemptsBeforeManual = runs[0].attempts;
    int const sessionAttemptsBeforeManual = runs[0].sessions[1].attempts;
    auto const manual = completeSession(runs[0], 1, CompletionSource::Manual, 103);
    CHECK(manual.completedNow && manual.runCompleted);
    CHECK(runs[0].checked && runs[0].completionCounter == 1);
    CHECK(runs[0].sessions[1].checked && runs[0].sessions[1].completedManually);
    CHECK(runs[0].sessions[1].attemptsToComplete == sessionAttemptsBeforeManual);
    CHECK(runs[0].attempts == attemptsBeforeManual && runs[0].sessions[1].attempts == sessionAttemptsBeforeManual);
    CHECK(nearlyEqual(runs[0].bestAttempt.from, bestBeforeManual.from));
    CHECK(nearlyEqual(runs[0].bestAttempt.to, bestBeforeManual.to)); // manual completion alone adds no attempt
    auto const duplicateManual = completeSession(runs[0], 1, CompletionSource::Manual, 104);
    CHECK(!duplicateManual.completedNow && !duplicateManual.runCompleted);
    CHECK(runs[0].completionCounter == 1);

    auto manualOnly = singleRun({{0.f, 100.f, false}});
    auto const manualOnlyResult = completeSession(manualOnly[0], 0, CompletionSource::Manual, 105);
    CHECK(manualOnlyResult.completedNow && manualOnly[0].attempts == 0);
    CHECK(!manualOnly[0].bestAttempt.valid()); // marking a session is not an attempt

    auto const automaticRecap = buildRecapForRun("Example", runs, 0, 1, {}, "run", 105);
    CHECK(automaticRecap.sessions[0].checked && !automaticRecap.sessions[0].completedManually);
    CHECK(automaticRecap.sessions[1].checked && automaticRecap.sessions[1].completedManually);
    auto const sessionLines = buildSessionLines(automaticRecap);
    CHECK(sessionLines.find("Session 1: 0% \xE2\x86\x92 10% | Attempts: 1 \xE2\x9C\x93") != std::string::npos);
    CHECK(sessionLines.find("Session 2: 10% \xE2\x86\x92 20% | Attempts: 0 | Manual \xE2\x9C\x93") != std::string::npos);
    auto const automaticPayload = buildDiscordPayloadJson(automaticRecap);
    CHECK(automaticPayload.find("Current Session") == std::string::npos);
    CHECK(automaticPayload.find("Manual \xE2\x9C\x93") != std::string::npos);
    auto const manualRecap = buildRecapForRun("Example", runs, 0, 1, {}, "manual", 106);
    auto const manualPayload = buildDiscordPayloadJson(manualRecap);
    CHECK(manualPayload.find("Current Session") != std::string::npos);

    restartSession(runs[0], 1);
    CHECK(!runs[0].sessions[1].checked && !runs[0].sessions[1].completedManually);
    CHECK(runs[0].completionCounter == 1); // an explicit reset is not a new completion
}

static void testRunCompletionRecapsAndDedupe() {
    auto partial = singleRun({{0.f, 50.f, false}, {50.f, 100.f, false}});
    assignAttempt(partial, 0.f, 20.f, 3.f, 900);
    assignAttempt(partial, 0.f, 30.f, 4.f, 910);
    CHECK(partial[0].attempts == 2 && partial[0].sessions[0].attempts == 2);
    CHECK(nearlyEqual(static_cast<float>(partial[0].timePlayed), 7.f));
    CHECK(nearlyEqual(partial[0].bestAttempt.from, 0.f) && nearlyEqual(partial[0].bestAttempt.to, 30.f));
    restartSession(partial[0], 0);
    CHECK(partial[0].attempts == 0 && partial[0].sessions[0].attempts == 0);
    CHECK(nearlyEqual(static_cast<float>(partial[0].timePlayed), 0.f));
    CHECK(nearlyEqual(partial[0].bestAttempt.from, 0.f) && nearlyEqual(partial[0].bestAttempt.to, 30.f));
    assignAttempt(partial, 50.f, 60.f, 2.f, 920);
    CHECK(partial[0].attempts == 1 && partial[0].sessions[1].attempts == 1);
    CHECK(nearlyEqual(partial[0].bestAttempt.from, 50.f) && nearlyEqual(partial[0].bestAttempt.to, 60.f));

    auto runs = generateRuns({50.f}, nextId);
    // Profile history can predate this run's reset. The current run's range
    // must be independent and must not overwrite the longer historical tie.
    BestRun historicalBest{0.f, 100.f};

    auto const first = assignAttempt(runs, 0.f, 50.f, 5.f, 1000);
    CHECK(first.outcome == AttemptOutcome::SessionPassed);
    CHECK(first.newBestAttempt);
    CHECK(!isRunCompletionEvent(first)); // a session pass is not a run recap event
    auto const final = assignAttempt(runs, 50.f, 100.f, 7.f, 1010);
    CHECK(final.outcome == AttemptOutcome::RunCompleted);
    CHECK(final.newBestAttempt);
    CHECK(isRunCompletionEvent(final));
    CHECK(runs[0].completionCounter == 1);
    CHECK(nearlyEqual(runs[0].bestAttempt.from, 50.f) && nearlyEqual(runs[0].bestAttempt.to, 100.f));

    Cursor const cursorAfterCompletion = defaultCursor(runs, Direction::Forward);
    CHECK(cursorAfterCompletion.runIndex == 1); // normal progression already points at Run 2
    auto const snapshot = buildRecapForRun("Example Level", runs, final.runIndex, final.sessionIndex,
                                           historicalBest, "run", 1020);
    CHECK(snapshot.runNumber == 1 && snapshot.runCompleted);
    CHECK(snapshot.completedSessions == 2 && snapshot.totalSessions == 2);
    CHECK(snapshot.totalAttempts == 2 && snapshot.runAttempts == 2);
    CHECK(snapshot.sessions[0].attempts == 1 && snapshot.sessions[1].attempts == 1);
    CHECK(formatBestRun(snapshot.runBestAttempt) == "50% \xE2\x80\x93 100%");
    CHECK(formatBestRunForRecap(snapshot.runBestAttempt) == "50% \xE2\x80\x93 100% (50%)");
    CHECK(formatBestRun(snapshot.overallBestRun) == "0% \xE2\x80\x93 100%");
    CHECK(formatBestRunForRecap(snapshot.overallBestRun) == "0% \xE2\x80\x93 100% (100%)");
    auto const completedPayload = buildDiscordPayloadJson(snapshot);
    CHECK(completedPayload.find("\"username\":\"Zetkrieg\"") != std::string::npos);
    CHECK(completedPayload.find("Zetkrieg \xE2\x80\xA2 kaito.zetkrieg \xE2\x80\xA2 trigger: run") != std::string::npos);
    CHECK(completedPayload.find("Run Completed: \xE2\x9C\x85") != std::string::npos);
    CHECK(completedPayload.find("**Total Attempts:** 2") != std::string::npos);
    CHECK(completedPayload.find("Best Run in This Run:** 50% \xE2\x80\x93 100% (50%)") != std::string::npos);
    CHECK(completedPayload.find("Overall Best Run:** 0% \xE2\x80\x93 100% (100%)") != std::string::npos);
    CHECK(completedPayload.find("Current Session") == std::string::npos);
    CHECK(completedPayload.find("Session 1: 0% \xE2\x86\x92 50% | Attempts: 1 \xE2\x9C\x93") != std::string::npos);

    auto const nextRun = buildRecap("Example Level", runs, cursorAfterCompletion,
                                    historicalBest, "manual", 1021);
    CHECK(nextRun.runNumber == 2); // the completion snapshot must not use this cursor
    CHECK(!nextRun.runBestAttempt.valid()); // never borrow the previous run's best attempt
    CHECK(formatBestRunForRecap(nextRun.overallBestRun) == "0% \xE2\x80\x93 100% (100%)");
    auto const manualPayload = buildDiscordPayloadJson(nextRun);
    CHECK(manualPayload.find("Current Session") != std::string::npos);
    CHECK(manualPayload.find("Best Run in This Run:** Not recorded") != std::string::npos);
    CHECK(manualPayload.find("Overall Best Run:** 0% \xE2\x80\x93 100% (100%)") != std::string::npos);

    auto const nextRunAttempt = assignAttempt(runs, 0.f, 100.f, 2.f, 1022);
    CHECK(nextRunAttempt.runIndex == 1 && nextRunAttempt.newBestAttempt);
    auto const nextRunWithAttempt = buildRecapForRun("Example Level", runs, 1, 0,
                                                     historicalBest, "manual", 1023);
    CHECK(formatBestRunForRecap(nextRunWithAttempt.runBestAttempt) == "0% \xE2\x80\x93 100% (100%)");
    CHECK(formatBestRunForRecap(snapshot.runBestAttempt) == "50% \xE2\x80\x93 100% (50%)");

    std::string const firstKey = runCompletionRecapKey("profile", runs[0].id, runs[0].completionCounter);
    std::vector<std::string> claimed;
    CHECK(claimRecapKey(claimed, firstKey));
    CHECK(!claimRecapKey(claimed, firstKey)); // repeated callback for the same completion

    restartRun(runs[0]);
    CHECK(runs[0].attempts == 0 && nearlyEqual(static_cast<float>(runs[0].timePlayed), 0.f));
    CHECK(!runs[0].bestAttempt.valid()); // only a real run restart clears its run-scoped best
    CHECK(runs[0].completionCounter == 1); // never reuse a completion key after restart
    CHECK(historicalBest.valid() && nearlyEqual(historicalBest.from, 0.f) && nearlyEqual(historicalBest.to, 100.f));
    auto const firstAgain = assignAttempt(runs, 0.f, 50.f, 1.f, 1030);
    auto const finalAgain = assignAttempt(runs, 50.f, 100.f, 1.f, 1040);
    CHECK(firstAgain.newBestAttempt && finalAgain.newBestAttempt);
    CHECK(!isRunCompletionEvent(firstAgain) && isRunCompletionEvent(finalAgain));
    CHECK(nearlyEqual(runs[0].bestAttempt.from, 50.f) && nearlyEqual(runs[0].bestAttempt.to, 100.f));
    CHECK(nearlyEqual(historicalBest.from, 0.f) && nearlyEqual(historicalBest.to, 100.f));
    CHECK(runs[0].completionCounter == 2);
    std::string const secondKey = runCompletionRecapKey("profile", runs[0].id, runs[0].completionCounter);
    CHECK(secondKey != firstKey);
    CHECK(claimRecapKey(claimed, secondKey));
}

static void testStatsAndFormatting() {
    auto runs = generateRuns({40.f, 75.f}, nextId);
    assignAttempt(runs, 0.f, 20.f, 12.f, 100);
    assignAttempt(runs, 0.f, 35.f, 20.f, 160);
    assignAttempt(runs, 0.f, 40.f, 25.f, 200); // pass session 1
    assignAttempt(runs, 40.f, 72.2f, 20.f, 300);
    auto const& s1 = runs[0].sessions[0];
    auto const& s2 = runs[0].sessions[1];
    CHECK(s1.checked && s1.attempts == 3 && s1.attemptsToComplete == 3);
    CHECK(s1.startedAt == 100 && s1.completedAt == 200);
    CHECK(nearlyEqual(sessionBestPercent(s1), 100.f));
    CHECK(nearlyEqual(sessionBestPercent(s2), 92.f, 0.5f));
    // A later retry of an already-passed segment still counts for the run,
    // but it must not inflate the session's attempts-to-complete figure.
    assignAttempt(runs, 0.f, 20.f, 12.f, 350);
    CHECK(s1.attempts == 4 && s1.attemptsToComplete == 3);
    auto t = runTotals(runs[0]);
    CHECK(t.attempts == 5 && nearlyEqual(static_cast<float>(t.timePlayed), 89.f));
    CHECK(runs[0].attempts == 5);
    CHECK(formatDuration(1543) == "25m 43s");
    CHECK(formatDuration(3723) == "1h 02m 03s");
    CHECK(formatDuration(0) == "0s");
    CHECK(formatPercent(40.f) == "40%");
    CHECK(formatPercent(40.5f) == "40.50%");

    BestRun historicalBest{60.f, 80.f};
    auto recap = buildRecap("Example Level", runs, Cursor{0, 1}, historicalBest, "manual", 400);
    CHECK(recap.runNumber == 1 && recap.totalRuns == 3);
    CHECK(recap.completedSessions == 1 && recap.totalSessions == 3);
    CHECK(recap.totalAttempts == 5 && recap.runAttempts == 5);
    CHECK(nearlyEqual(static_cast<float>(recap.totalPlaytime), 89.f));
    CHECK(recap.currentSessionNumber == 2 && recap.currentSessionAttempts == 1);
    CHECK(recap.sessions[0].attempts == 3); // first completion, not later retries
    CHECK(recap.sessions[1].attempts == 1 && !recap.sessions[1].checked);
    auto text = buildRecapPlainText(recap);
    CHECK(text.find("Session 1: 0% \xE2\x86\x92 40% | Attempts: 3") != std::string::npos);
    CHECK(text.find("Session 2: 40% \xE2\x86\x92 75% | Attempts: 1 (In Progress)") != std::string::npos);
    CHECK(text.find("Best Run in This Run: 40% \xE2\x80\x93 72.20% (32.20%)") != std::string::npos);
    CHECK(text.find("Overall Best Run: 60% \xE2\x80\x93 80% (20%)") != std::string::npos);
    CHECK(text.find("Session Start") == std::string::npos);
    CHECK(text.find("Session End") == std::string::npos);
    CHECK(text.find("Session Duration") == std::string::npos);
    CHECK(text.find(" | Best:") == std::string::npos);

    auto const payload = buildDiscordPayloadJson(recap);
    CHECK(payload.find("Session Results") != std::string::npos);
    CHECK(payload.find("Attempts: 3") != std::string::npos);
    CHECK(payload.find("(In Progress)") != std::string::npos);
    CHECK(payload.find("Best Run in This Run:** 40% \xE2\x80\x93 72.20% (32.20%)") != std::string::npos);
    CHECK(payload.find("Overall Best Run:** 60% \xE2\x80\x93 80% (20%)") != std::string::npos);
    CHECK(payload.find("60% \xE2\x80\x93 80%") != std::string::npos); // UTF-8 is emitted directly
    CHECK(payload.find("Session Start") == std::string::npos);
    CHECK(payload.find("Session End") == std::string::npos);
    CHECK(payload.find("Session Duration") == std::string::npos);
    CHECK(payload.find(" | Best:") == std::string::npos);

    auto const manualCurrent = buildRecap("Example Level", runs, Cursor{0, 0}, historicalBest, "manual", 401);
    CHECK(manualCurrent.currentSessionNumber == 1 && manualCurrent.currentSessionAttempts == 4);
    auto const manualCurrentPayload = buildDiscordPayloadJson(manualCurrent);
    CHECK(manualCurrentPayload.find("Session 1: 0% \xE2\x86\x92 40% | Attempts: 4") != std::string::npos);

    RunRecap longRecap = recap;
    longRecap.sessions.clear();
    longRecap.totalSessions = longRecap.completedSessions = 150;
    longRecap.runCompleted = true;
    for (int i = 0; i < 150; ++i) {
        SessionRecap row;
        row.number = i + 1;
        row.from = static_cast<float>(i % 100);
        row.to = std::min(100.f, row.from + 1.f);
        row.checked = true;
        row.attempts = 1;
        longRecap.sessions.push_back(row);
    }
    auto const longPayload = buildDiscordPayloadJson(longRecap);
    CHECK(longPayload.find("Session 1:") != std::string::npos);
    CHECK(longPayload.find("additional session(s) omitted because of Discord's embed size limit") != std::string::npos);
    CHECK(longPayload.find("Session Start") == std::string::npos);

    CHECK(jsonEscape("a\"b\\c\nd") == "a\\\"b\\\\c\\nd");
    CHECK(formatTimestampUtc(0).empty());
    CHECK(formatTimestampUtc(1700000000) == "2023-11-14T22:13:20Z");

    CHECK(isValidDiscordWebhookUrl("https://discord.com/api/webhooks/123456789/abcDEF_-123"));
    CHECK(isValidDiscordWebhookUrl("https://ptb.discord.com/api/webhooks/1/t"));
    CHECK(!isValidDiscordWebhookUrl("http://discord.com/api/webhooks/123/abc"));
    CHECK(!isValidDiscordWebhookUrl("https://example.com/api/webhooks/123/abc"));
    CHECK(!isValidDiscordWebhookUrl("https://discord.com/api/webhooks/abc/def"));
    CHECK(!isValidDiscordWebhookUrl("https://discord.com/api/webhooks/123/"));
    CHECK(!isValidDiscordWebhookUrl(""));
    CHECK(maskWebhookUrl("https://discord.com/api/webhooks/123/secret") == "https://discord.com/api/webhooks/***");
}

static void testRunScopedBestAttempt() {
    auto runs = singleRun({{0.f, 50.f, false}, {50.f, 100.f, false}});

    // The run best stores the actual attempt endpoints, even when the best end
    // extends past the session used for attribution.
    auto const first = assignAttempt(runs, 10.f, 60.f, 2.f, 100, 0, 0);
    CHECK(first.runIndex == 0 && first.sessionIndex == 0 && first.newBestAttempt);
    CHECK(nearlyEqual(runs[0].bestAttempt.from, 10.f) && nearlyEqual(runs[0].bestAttempt.to, 60.f));

    // Furthest end wins; for an equal end, only a longer attempt replaces it.
    auto const shorterTie = assignAttempt(runs, 30.f, 60.f, 2.f, 101, 0, 0);
    CHECK(!shorterTie.newBestAttempt);
    CHECK(nearlyEqual(runs[0].bestAttempt.from, 10.f));
    auto const longerTie = assignAttempt(runs, 0.f, 60.f, 2.f, 102, 0, 0);
    CHECK(longerTie.newBestAttempt);
    CHECK(nearlyEqual(runs[0].bestAttempt.from, 0.f) && nearlyEqual(runs[0].bestAttempt.to, 60.f));
    auto const higherEnd = assignAttempt(runs, 20.f, 61.f, 2.f, 103, 0, 0);
    CHECK(higherEnd.newBestAttempt); // higher end beats a longer range
    CHECK(nearlyEqual(runs[0].bestAttempt.from, 20.f) && nearlyEqual(runs[0].bestAttempt.to, 61.f));

    // Assignment geometry may normalize backwards samples for session stats,
    // but must not swap them into a fabricated best attempt.
    auto const backwards = assignAttempt(runs, 80.f, 70.f, 2.f, 104, 0, 1);
    CHECK(backwards.runIndex == 0 && backwards.sessionIndex == 1);
    CHECK(!backwards.newBestAttempt);
    CHECK(nearlyEqual(runs[0].bestAttempt.from, 20.f) && nearlyEqual(runs[0].bestAttempt.to, 61.f));
}

static void testBestRun() {
    BestRun best;
    CHECK(!best.valid());
    CHECK(updateBestRun(best, 0.f, 43.9f));
    CHECK(nearlyEqual(best.from, 0.f) && nearlyEqual(best.to, 43.9f));
    // worse end never overwrites
    CHECK(!updateBestRun(best, 0.f, 30.f));
    CHECK(nearlyEqual(best.to, 43.9f));
    // higher end wins even with a shorter range
    CHECK(updateBestRun(best, 82.87f, 100.f));
    CHECK(nearlyEqual(best.from, 82.87f) && nearlyEqual(best.to, 100.f));
    // same end, longer range wins
    CHECK(updateBestRun(best, 60.f, 100.f));
    CHECK(nearlyEqual(best.from, 60.f));
    // same end, shorter range loses
    CHECK(!updateBestRun(best, 70.f, 100.f));
    CHECK(nearlyEqual(best.from, 60.f));
    // degenerate / invalid attempts are ignored
    CHECK(!updateBestRun(best, 50.f, 50.f));
    CHECK(!updateBestRun(best, NAN, 100.f));
    CHECK(!updateBestRun(best, 80.f, 60.f)); // never swap endpoints into a fabricated range

    BestRun bestSingleAttempt;
    CHECK(updateBestRun(bestSingleAttempt, 0.f, 65.f));
    CHECK(updateBestRun(bestSingleAttempt, 60.f, 80.f));
    CHECK(!updateBestRun(bestSingleAttempt, 0.f, 75.f));
    CHECK(nearlyEqual(bestSingleAttempt.from, 60.f) && nearlyEqual(bestSingleAttempt.to, 80.f));
    CHECK(updateBestRun(bestSingleAttempt, 40.f, 80.f)); // same end: longer range wins
    CHECK(nearlyEqual(bestSingleAttempt.from, 40.f) && nearlyEqual(bestSingleAttempt.to, 80.f));
    CHECK(formatPercent2(82.87f) == "82.87%");
    CHECK(formatPercent2(100.f) == "100.00%");

    BestRun fractional{42.25f, 63.75f};
    CHECK(formatBestRun(fractional) == "42.25% \xE2\x80\x93 63.75%");
    CHECK(formatBestRunForRecap(fractional) == "42.25% \xE2\x80\x93 63.75% (21.50%)");
    CHECK(formatBestRunForRecap({}) == "Not recorded");
}

static std::string runsToJson(std::vector<Run> const& runs) {
    std::ostringstream o;
    o << "[";
    for (std::size_t i = 0; i < runs.size(); ++i) {
        if (i) o << ",";
        o << "{\"number\":" << runs[i].number << ",\"sessions\":[";
        for (std::size_t j = 0; j < runs[i].sessions.size(); ++j) {
            if (j) o << ",";
            o << "{\"from\":" << runs[i].sessions[j].from << ",\"to\":" << runs[i].sessions[j].to << "}";
        }
        o << "]}";
    }
    o << "]";
    return o.str();
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--json") {
        auto runs = generateRuns({25.f, 50.f, 75.f}, nextId);
        assignAttempt(runs, 0.f, 25.f, 10.f, 1700000000);
        assignAttempt(runs, 25.f, 45.f, 10.f, 1700000100);
        BestRun best;
        updateBestRun(best, 0.f, 45.f);
        auto recap = buildRecap("Example \"Level\" \\ test", runs, Cursor{0, 1}, best, "manual", 1700000200);
        std::cout << "{\"runs\":" << runsToJson(runs) << ",\"payload\":" << buildDiscordPayloadJson(recap) << "}" << std::endl;
        return 0;
    }
    testGeneration();
    testAssignmentExamples();
    testProgressCrossingAndCentralCompletion();
    testRunCompletionAndCursor();
    testRunCompletionRecapsAndDedupe();
    testStatsAndFormatting();
    testRunScopedBestAttempt();
    testBestRun();
    std::printf("zetkrieg core tests: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
