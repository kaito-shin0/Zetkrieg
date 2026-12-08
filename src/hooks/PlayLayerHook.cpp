#include <Geode/Geode.hpp>
#include <Geode/binding/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/Notification.hpp>

#include "ZetGameplay.hpp"
#include "../net/DiscordRecap.hpp"
#include "../store/ZetStore.hpp"
#include "../ui/ProgressMarkers.hpp"
#include "../ui/SessionHud.hpp"
#include "../utils/LevelKey.hpp"
#include "../utils/StartPositions.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

using namespace geode::prelude;
using namespace zetkrieg;

// ---------------------------------------------------------------------------
// PlayLayer hook: attempt tracking (Blitzkrieg workflow) + Auto Jump.
//
// Attempt lifecycle:
//   resetLevel()      -> finish a live restart attempt, then start the next one
//   destroyPlayer()   -> attempt ends at getCurrentPercent() (player dead)
//   levelComplete()   -> attempt ends at 100%
//   switchStartPos()  -> explicit jump closes the old attempt and tracks the new start
//
// Start position switching (v1.0.1 fix):
//   Every switch goes through switchStartPos(), which performs exactly the
//   same steps as GD's own PlayLayer::switchToStartPosObject (decompiled in
//   the official geode-sdk/bindings inline sources):
//     setActiveStartPosObject -> resetLevelFromStart -> updateVisibility(0)
//     -> updateCamera(0) -> updateTestModeLabel -> startMusic
//   v1.0.0 only called setActiveStartPosObject + resetLevel, so the level
//   state was not rebuilt from the start and the music was never restarted.
//   Orbs (GameObject::m_usesAudioScale) pulse with the music metering, so
//   they also looked frozen. Switches are still only applied between attempts
//   (queued until the next reset), or on an explicit "Jump Now".
// ---------------------------------------------------------------------------
class $modify(ZetPlayLayer, PlayLayer) {
    struct Fields {
        std::string levelKey;
        std::vector<StartPosInfo> startPositions;
        bool setupDone = false;
        bool gameStarted = false;

        // attempt tracking
        bool hasRespawned = false;
        float attStartPercent = 0.f;
        float attStartTime = 0.f;

        // Per-attempt progress crossing. The target is frozen from the active
        // Start Position so resets and cursor changes cannot redirect it.
        bool hasProgressSample = false;
        float lastProgressPercent = 0.f;
        int trackedRunIndex = -1;
        int trackedSessionIndex = -1;
        float trackedTargetPercent = 0.f;
        bool completedDuringAttempt = false;
        bool pendingRunRecap = false;
        int pendingRunIndex = -1;
        int pendingSessionIndex = -1;

        // noclip detection (same idea as Blitzkrieg)
        CCObject* firstIgnoredDamageObject = nullptr;
        bool isNoclip = false;

        // auto jump
        bool hasPendingJump = false;
        StartPosObject* pendingJump = nullptr; // owned by the level (m_objects)
        bool applyingJump = false;
        bool warnedMissingStartPos = false;

        // The HUD can be detached when Geometry Dash rebuilds its UI layer.
        // Retain it independently so the same label nodes can be reattached safely.
        Ref<ui::SessionHud> hud;
    };

    static void onModify(auto& self) {
        // Run before other mods (e.g. noclip) so a skipped death is still observed.
        (void)self.setHookPriorityPre("PlayLayer::destroyPlayer", Priority::First);
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        m_fields->levelKey = LevelKey::forLevel(level);
        return true;
    }

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        m_fields->startPositions = collectStartPositions(this);
        m_fields->setupDone = true;
        debugLog("level '{}' ready: {} start position(s), timeBased={}", m_fields->levelKey, m_fields->startPositions.size(),
                 usesTimeBasedPercent(this));
        // Initial alignment with the current session (applied on the first reset / start).
        if (ZetStore::get()->autoJumpEnabled()) this->queueJumpToCursor(nullptr);
        this->createOverlays();
    }

    void togglePracticeMode(bool practiceMode) {
        PlayLayer::togglePracticeMode(practiceMode);
        // The bottom-right HUD moves above the checkpoint buttons in practice mode.
        if (m_fields->hud) m_fields->hud->applySettings(m_isPracticeMode);
    }

    void update(float dt) {
        PlayLayer::update(dt);
        if (!m_fields->setupDone) return;

        // Completion detection is independent from HUD creation/visibility.
        // Sample after GD updates player movement so a frame that jumps over a
        // target still produces a below -> at/above crossing.
        this->observeSessionProgress(this->currentProgressPercent());
        if (!m_fields->hud) return;

        // Geometry Dash may clear or replace m_uiLayer's children on a restart
        // or start-position switch. Keep the existing HUD/labels alive and
        // reattach only when its actual parent changes; no per-frame rebuild.
        if (this->reattachHudIfNeeded()) {
            auto* profile = ZetStore::get()->profileForKey(m_fields->levelKey);
            m_fields->hud->refresh(profile);
            m_fields->hud->applySettings(m_isPracticeMode);
        }
        m_fields->hud->relayoutIfWindowSizeChanged();
    }

    // ------------------------------------------------------------------
    // Overlays: session info HUD + progress bar markers
    // ------------------------------------------------------------------
    bool reattachHudIfNeeded() {
        if (!m_fields->hud) return false;
        auto* desiredParent = m_uiLayer ? static_cast<CCNode*>(m_uiLayer) : static_cast<CCNode*>(this);
        if (m_fields->hud->getParent() == desiredParent) return false;
        if (m_fields->hud->getParent()) m_fields->hud->removeFromParent();
        desiredParent->addChild(m_fields->hud, 100);
        return true;
    }

    void createOverlays() {
        if (!m_fields->hud) {
            auto* hud = ui::SessionHud::create();
            if (!hud) return;
            m_fields->hud = hud;
        }
        this->reattachHudIfNeeded();
        this->refreshOverlays();
        m_fields->hud->applySettings(m_isPracticeMode);
    }

    void refreshOverlays() {
        this->reattachHudIfNeeded();
        auto* profile = ZetStore::get()->profileForKey(m_fields->levelKey);
        if (m_fields->hud) m_fields->hud->refresh(profile);
        ui::ProgressMarkers::rebuild(this, profile, m_fields->startPositions);
    }

    void applyDisplaySettings() {
        this->reattachHudIfNeeded();
        if (m_fields->hud) m_fields->hud->applySettings(m_isPracticeMode);
        ui::ProgressMarkers::rebuild(this, ZetStore::get()->profileForKey(m_fields->levelKey), m_fields->startPositions);
    }

    void startGame() {
        PlayLayer::startGame();
        m_fields->gameStarted = true;
        // The initial reset may have happened before the jump was queued. Do
        // not count that zero-progress setup reset as a played attempt; the
        // selected start position begins the first tracked attempt instead.
        if (m_fields->hasPendingJump && !m_fields->applyingJump) {
            if (m_fields->hasRespawned) {
                m_fields->hasRespawned = false;
                this->clearSessionProgressTracking();
            }
            this->applyPendingJump();
            if (!m_fields->hasRespawned) this->onAttemptStarted();
        }
    }

    void resetLevel() {
        if (!m_fields->applyingJump && m_fields->hasRespawned) this->finishActiveAttemptForTransition();
        if (!m_fields->applyingJump && m_fields->hasPendingJump) {
            // Replace this reset by a full start position switch (between attempts).
            if (this->applyPendingJump()) return;
        }
        PlayLayer::resetLevel();
        this->onAttemptStarted();
    }

    void levelComplete() {
        // Sample the terminal boundary before GD tears down player state.
        if (!m_isPlatformer && m_fields->hasRespawned) this->observeSessionProgress(100.f);
        PlayLayer::levelComplete();
        if (!m_fields->hasRespawned) return;
        m_fields->hasRespawned = false;
        if (!m_isPlatformer) {
            float const endTime = this->timeForPos({m_levelLength, 0.f}, 0, 0, true, 0);
            this->onAttemptFinished(100.f, endTime);
        }
        this->resetAttemptState();
    }

    void destroyPlayer(PlayerObject* player, GameObject* obj) {
        PlayLayer::destroyPlayer(player, obj);

        if (!m_fields->firstIgnoredDamageObject) m_fields->firstIgnoredDamageObject = obj;
        if (!m_fields->isNoclip && m_fields->firstIgnoredDamageObject != obj && !player->m_isDead && !m_levelEndAnimationStarted) {
            m_fields->isNoclip = true;
        }

        if (!player->m_isDead || !m_fields->hasRespawned || m_isPlatformer) return;

        float const endPercent = this->getCurrentPercent();
        this->observeSessionProgress(this->currentProgressPercent());
        m_fields->hasRespawned = false;

        float const endTime = m_player1 ? this->timeForPos(m_player1->getPosition(), 0, 0, true, 0) : m_fields->attStartTime;
        this->onAttemptFinished(endPercent, endTime);
    }

    void onQuit() {
        auto* store = ZetStore::get();
        auto* profile = store->profileForKey(m_fields->levelKey);
        if (m_fields->pendingRunRecap && profile && m_fields->hasRespawned && !m_isPlatformer) {
            // A run may become complete at a target while the player is still
            // alive. Count that active attempt before delivering its snapshot.
            float const endPercent = this->currentProgressPercent();
            float const endTime = m_player1 ? this->timeForPos(m_player1->getPosition(), 0, 0, true, 0) : m_fields->attStartTime;
            this->observeSessionProgress(endPercent);
            m_fields->hasRespawned = false;
            this->onAttemptFinished(endPercent, endTime);
        }
        if (profile) this->dispatchPendingRunRecap(*profile);
        // Leaving the level: write pending progression to disk.
        store->flush();
        PlayLayer::onQuit();
    }

    // ------------------------------------------------------------------
    // Start position switching
    // ------------------------------------------------------------------
    bool applyPendingJump() {
        auto* target = m_fields->pendingJump;
        m_fields->hasPendingJump = false;
        m_fields->pendingJump = nullptr;
        if (target == m_startPosObject) return false; // already aligned: normal reset
        this->switchStartPos(target, false);
        return true;
    }

    // Same sequence as PlayLayer::switchToStartPosObject (GD's own switch).
    void switchStartPos(StartPosObject* target, bool forceFromStart) {
        if (forceFromStart && m_fields->gameStarted && m_fields->hasRespawned) {
            this->finishActiveAttemptForTransition();
            // Finishing the attempt can complete the current session and move
            // the cursor. Jump to the post-completion cursor, not the stale
            // target resolved before the attempt was recorded.
            StartPosObject* updatedTarget = nullptr;
            if (this->resolveTarget(updatedTarget, nullptr)) target = updatedTarget;
            m_fields->hasPendingJump = false;
            m_fields->pendingJump = nullptr;
        }
        m_fields->applyingJump = true;
        if (target == m_startPosObject) {
            if (forceFromStart) this->resetLevelFromStart();
            else this->resetLevel();
        } else {
            this->setActiveStartPosObject(target);
            this->resetLevelFromStart(); // rebuilds the level state for the new start position
            this->updateVisibility(0.f); // activate the objects around the new camera position now
            this->updateCamera(0.f);
            this->updateTestModeLabel();
        }
        // GD restarts the music after every start position change. Before the
        // level has started, startGame() starts it at the right offset itself.
        if (m_fields->gameStarted) this->startMusic();
        m_fields->applyingJump = false;
        // resetLevelFromStart is the vanilla switch path and does not reliably
        // pass through this hook's resetLevel override on every platform.
        // Start tracking here only if that reset did not already do so.
        if (!m_fields->hasRespawned) this->onAttemptStarted();
        debugLog("start position switched -> {} (music restarted: {})", static_cast<void*>(target), m_fields->gameStarted);
    }

    // ------------------------------------------------------------------
    // Attempt handling
    // ------------------------------------------------------------------
    void finishActiveAttemptForTransition() {
        if (!m_fields->hasRespawned || m_isPlatformer) return;
        float const endPercent = this->getCurrentPercent();
        float const progress = this->currentProgressPercent();
        float const endTime = m_player1 ? this->timeForPos(m_player1->getPosition(), 0, 0, true, 0) : m_fields->attStartTime;
        this->observeSessionProgress(progress);
        m_fields->hasRespawned = false;
        this->onAttemptFinished(endPercent, endTime);
    }

    void onAttemptStarted() {
        this->resetAttemptState();
        m_fields->hasRespawned = true;
        m_fields->attStartPercent = this->getCurrentPercent();
        m_fields->attStartTime = m_player1 ? this->timeForPos(m_player1->getPosition(), 0, 0, true, 0) : 0.f;
        this->beginSessionProgressTracking();
    }

    float currentProgressPercent() {
        if (!m_player1 || !m_level || m_isPlatformer) return this->getCurrentPercent();
        if (usesTimeBasedPercent(this)) {
            float totalTime = static_cast<float>(m_level->m_timestamp) / 240.f;
            if (totalTime <= 0.f) totalTime = this->timeForPos({std::max(m_levelLength, 1.f), 0.f}, 0, 0, true, 0);
            float const currentTime = this->timeForPos(m_player1->getPosition(), 0, 0, true, 0);
            if (totalTime > 0.f && std::isfinite(totalTime) && std::isfinite(currentTime))
                return std::clamp(currentTime / totalTime * 100.f, 0.f, 100.f);
        }
        float const levelLength = std::max(m_levelLength, 1.f);
        float const x = m_player1->getPositionX();
        if (!std::isfinite(x)) return this->getCurrentPercent();
        return std::clamp(x / levelLength * 100.f, 0.f, 100.f);
    }

    bool resolveSessionTargetPercent(core::Session const& session, float& out) const {
        // A start position very close to 100% can replace the synthetic level
        // endpoint during normalization. Prefer an exact configured target in
        // that case; otherwise the final session ends at 100%, not at the prior
        // Start Position that merely happens to be nearby.
        if (session.to >= 100.f - core::EPS) {
            for (auto const& info : m_fields->startPositions) {
                if (info.object && std::fabs(info.percent - session.to) <= core::EPS) {
                    out = info.percent;
                    return true;
                }
            }
            out = 100.f;
            return true;
        }

        StartPosInfo const* best = nullptr;
        float bestDistance = 0.3f;
        for (auto const& info : m_fields->startPositions) {
            if (!info.object) continue;
            float const distance = std::fabs(info.percent - session.to);
            if (distance <= bestDistance) {
                bestDistance = distance;
                best = &info;
            }
        }
        if (!best) return false;
        out = best->percent;
        return true;
    }

    void beginSessionProgressTracking() {
        m_fields->hasProgressSample = false;
        m_fields->trackedRunIndex = -1;
        m_fields->trackedSessionIndex = -1;
        m_fields->trackedTargetPercent = 0.f;
        m_fields->completedDuringAttempt = false;

        float const initialProgress = this->currentProgressPercent();
        if (std::isfinite(initialProgress)) {
            m_fields->lastProgressPercent = initialProgress;
            m_fields->hasProgressSample = true;
        }

        auto* store = ZetStore::get();
        if ((store->ignorePracticeMode() && m_isPracticeMode) || m_fields->isNoclip || m_isPlatformer) return;
        auto* profile = store->profileForKey(m_fields->levelKey);
        if (!profile) return;

        int const runIndex = core::firstOpenRunIndex(profile->runs);
        if (runIndex < 0) return;
        auto const& run = profile->runs[static_cast<std::size_t>(runIndex)];

        float activeStart = m_fields->attStartPercent;
        if (!m_startPosObject) {
            activeStart = 0.f;
        } else {
            for (auto const& info : m_fields->startPositions) {
                if (info.object == m_startPosObject) {
                    activeStart = info.percent;
                    break;
                }
            }
        }

        int sessionIndex = core::sessionIndexForStart(run, activeStart);
        if (sessionIndex < 0) {
            auto const cursor = store->cursorOf(*profile);
            if (cursor.runIndex == runIndex && core::cursorExists(profile->runs, cursor)) {
                auto const& selected = run.sessions[static_cast<std::size_t>(cursor.sessionIndex)];
                if (selected.consider && !selected.checked && activeStart >= selected.from - 0.3f && activeStart < selected.to)
                    sessionIndex = cursor.sessionIndex;
            }
        }
        if (sessionIndex < 0) return;

        float target = 0.f;
        if (!this->resolveSessionTargetPercent(run.sessions[static_cast<std::size_t>(sessionIndex)], target)) {
            debugLog("session {} target {}% has no matching active Start Position", sessionIndex + 1,
                     run.sessions[static_cast<std::size_t>(sessionIndex)].to);
            return;
        }

        m_fields->trackedRunIndex = runIndex;
        m_fields->trackedSessionIndex = sessionIndex;
        m_fields->trackedTargetPercent = target;
        debugLog("tracking run {} session {} target {:.4f}% from {:.4f}%", run.number, sessionIndex + 1, target,
                 activeStart);
    }

    void observeSessionProgress(float current) {
        if (!std::isfinite(current)) return;
        current = std::clamp(current, 0.f, 100.f);
        if (!m_fields->hasProgressSample) {
            m_fields->lastProgressPercent = current;
            m_fields->hasProgressSample = true;
            return;
        }

        float const previous = m_fields->lastProgressPercent;
        m_fields->lastProgressPercent = current;
        if (!m_fields->hasRespawned || m_fields->trackedRunIndex < 0 || m_fields->trackedSessionIndex < 0 ||
            (ZetStore::get()->ignorePracticeMode() && m_isPracticeMode) || m_fields->isNoclip)
            return;
        if (!core::crossedProgressTarget(previous, current, m_fields->trackedTargetPercent)) return;

        auto* store = ZetStore::get();
        auto* profile = store->profileForKey(m_fields->levelKey);
        if (!profile) return;
        auto const completion = store->completeSession(*profile,
                                                       core::Cursor{m_fields->trackedRunIndex, m_fields->trackedSessionIndex},
                                                       core::CompletionSource::Automatic, std::time(nullptr));
        if (!completion.completedNow) return;

        m_fields->completedDuringAttempt = true;
        if (store->showNotifications()) {
            Notification::create(fmt::format("Session {} Completed!", m_fields->trackedSessionIndex + 1),
                                 NotificationIcon::Success, 2.5f)
                ->show();
            if (completion.runCompleted) {
                int const runNumber = profile->runs[static_cast<std::size_t>(m_fields->trackedRunIndex)].number;
                Notification::create(fmt::format("Run {} completed!", runNumber), NotificationIcon::Success, 2.5f)->show();
            }
        }
        if (completion.runCompleted) {
            m_fields->pendingRunRecap = true;
            m_fields->pendingRunIndex = m_fields->trackedRunIndex;
            m_fields->pendingSessionIndex = m_fields->trackedSessionIndex;
        }
    }

    void dispatchPendingRunRecap(Profile& profile) {
        if (!m_fields->pendingRunRecap) return;
        DiscordRecap::get()->onRunCompleted(profile, m_fields->pendingRunIndex, m_fields->pendingSessionIndex);
        m_fields->pendingRunRecap = false;
        m_fields->pendingRunIndex = -1;
        m_fields->pendingSessionIndex = -1;
    }

    void clearSessionProgressTracking() {
        m_fields->hasProgressSample = false;
        m_fields->trackedRunIndex = -1;
        m_fields->trackedSessionIndex = -1;
        m_fields->trackedTargetPercent = 0.f;
        m_fields->completedDuringAttempt = false;
    }

    void resetAttemptState() {
        m_fields->isNoclip = false;
        m_fields->firstIgnoredDamageObject = nullptr;
    }

    void onAttemptFinished(float endPercent, float endTime) {
        auto* store = ZetStore::get();
        auto* profile = store->profileForKey(m_fields->levelKey);
        if (!profile) {
            this->clearSessionProgressTracking();
            return; // level without a profile is not tracked
        }

        if (store->ignorePracticeMode() && m_isPracticeMode) {
            debugLog("attempt ignored: practice mode");
            this->dispatchPendingRunRecap(*profile);
            this->clearSessionProgressTracking();
            return;
        }
        if (m_fields->isNoclip) {
            debugLog("attempt ignored: noclip detected");
            if (store->showNotifications()) Notification::create("Zetkrieg: attempt ignored (noclip)", NotificationIcon::Warning)->show();
            this->dispatchPendingRunRecap(*profile);
            this->clearSessionProgressTracking();
            return;
        }

        float const timePlayed = std::max(0.f, endTime - m_fields->attStartTime);
        AttemptRecord const rec = store->recordAttempt(*profile, m_fields->attStartPercent, endPercent, timePlayed, std::time(nullptr),
                                                       m_fields->trackedRunIndex, m_fields->trackedSessionIndex,
                                                       m_fields->completedDuringAttempt);
        this->notifyAttempt(*profile, rec);
        DiscordRecap::get()->onAttemptRecorded(*profile, rec);
        this->dispatchPendingRunRecap(*profile);
        this->clearSessionProgressTracking();

        // Keep the start position aligned with the (possibly new) current session.
        if (store->autoJumpEnabled()) this->queueJumpToCursor(nullptr);
    }

    void notifyAttempt(Profile& profile, AttemptRecord const& rec) {
        if (!ZetStore::get()->showNotifications()) return;
        auto const& res = rec.result;
        if (res.runIndex < 0 || res.sessionIndex < 0) return;
        if (static_cast<std::size_t>(res.runIndex) >= profile.runs.size()) return;
        auto const& run = profile.runs[res.runIndex];
        if (static_cast<std::size_t>(res.sessionIndex) >= run.sessions.size()) return;
        auto const& s = run.sessions[res.sessionIndex];

        if (res.outcome == core::AttemptOutcome::RunCompleted) {
            if (res.firstPass)
                Notification::create(fmt::format("Session {} Completed!", res.sessionIndex + 1), NotificationIcon::Success, 2.5f)
                    ->show();
            Notification::create(fmt::format("Run {} completed!", run.number), NotificationIcon::Success, 2.5f)->show();
        } else if (res.outcome == core::AttemptOutcome::SessionPassed && res.firstPass) {
            Notification::create(fmt::format("Session {} Completed!", res.sessionIndex + 1), NotificationIcon::Success, 2.5f)
                ->show();
        } else if (rec.cursorMoved) {
            if (auto const* next = ZetStore::get()->currentSession(profile)) {
                Notification::create(fmt::format("Next session: {} - {}", core::formatPercent(next->from), core::formatPercent(next->to)),
                                     NotificationIcon::Info)
                    ->show();
            }
        }
    }

    // ------------------------------------------------------------------
    // Auto Jump target resolution
    // ------------------------------------------------------------------
    bool resolveTarget(StartPosObject*& out, std::string* error) {
        auto* store = ZetStore::get();
        auto* profile = store->profileForKey(m_fields->levelKey);
        if (!profile) {
            if (error) *error = "No Zetkrieg profile for this level";
            return false;
        }
        if (!m_fields->setupDone) {
            if (error) *error = "The level is still loading";
            return false;
        }
        auto const* session = store->currentSession(*profile);
        if (!session) {
            if (error) *error = "No current session";
            return false;
        }
        if (!findStartPosFor(m_fields->startPositions, session->from, out)) {
            if (error) *error = fmt::format("No start position found at {}", core::formatPercent(session->from));
            if (!m_fields->warnedMissingStartPos) {
                m_fields->warnedMissingStartPos = true;
                log::warn("Zetkrieg: no start position matches {}% (start positions changed?)", session->from);
                if (store->showNotifications())
                    Notification::create(fmt::format("Zetkrieg: no start position at {}", core::formatPercent(session->from)),
                                         NotificationIcon::Warning, 2.5f)
                        ->show();
            }
            return false;
        }
        return true;
    }

    // Queues a switch to the start position of the profile's current session.
    bool queueJumpToCursor(std::string* error) {
        StartPosObject* target = nullptr;
        if (!this->resolveTarget(target, error)) {
            m_fields->hasPendingJump = false;
            m_fields->pendingJump = nullptr;
            return false;
        }
        if (target == m_startPosObject) {
            // Already aligned: drop any stale request (prevents duplicate transitions).
            m_fields->hasPendingJump = false;
            m_fields->pendingJump = nullptr;
            return true;
        }
        m_fields->hasPendingJump = true;
        m_fields->pendingJump = target;
        debugLog("auto jump queued -> object {}", static_cast<void*>(target));
        return true;
    }
};

// ---------------------------------------------------------------------------
// gameplay API
// ---------------------------------------------------------------------------
namespace zetkrieg::gameplay {

std::vector<StartPosInfo> startPositionsOfCurrentLevel() {
    auto* pl = PlayLayer::get();
    if (!pl) return {};
    auto* zpl = static_cast<ZetPlayLayer*>(pl);
    if (zpl->m_fields->setupDone) return zpl->m_fields->startPositions;
    return collectStartPositions(pl);
}

bool currentLevelUsesTimeBasedPercent() {
    auto* pl = PlayLayer::get();
    return pl ? usesTimeBasedPercent(pl) : false;
}

bool queueJumpToCurrentSession(std::string* error) {
    auto* pl = PlayLayer::get();
    if (!pl) {
        if (error) *error = "Not in a level";
        return false;
    }
    return static_cast<ZetPlayLayer*>(pl)->queueJumpToCursor(error);
}

bool canJumpNow(std::string* error) {
    auto* pl = PlayLayer::get();
    if (!pl) {
        if (error) *error = "Open the level to jump";
        return false;
    }
    StartPosObject* target = nullptr;
    return static_cast<ZetPlayLayer*>(pl)->resolveTarget(target, error);
}

void refreshOverlays() {
    if (auto* pl = PlayLayer::get()) static_cast<ZetPlayLayer*>(pl)->refreshOverlays();
}

void applyDisplaySettings() {
    if (auto* pl = PlayLayer::get()) static_cast<ZetPlayLayer*>(pl)->applyDisplaySettings();
}

JumpResult jumpNow(std::string* error) {
    auto* pl = PlayLayer::get();
    if (!pl) {
        if (error) *error = "Not in a level";
        return JumpResult::Failed;
    }
    auto* zpl = static_cast<ZetPlayLayer*>(pl);
    StartPosObject* target = nullptr;
    if (!zpl->resolveTarget(target, error)) return JumpResult::Failed;
    zpl->m_fields->hasPendingJump = false;
    zpl->m_fields->pendingJump = nullptr;

    auto* scene = CCScene::get();
    Ref<PauseLayer> pause = scene ? scene->getChildByType<PauseLayer>(0) : nullptr;
    if (!pause || !zpl->m_fields->gameStarted) {
        // Never reset the level underneath the end screen: apply on the next reset.
        if (target != zpl->m_startPosObject) {
            zpl->m_fields->hasPendingJump = true;
            zpl->m_fields->pendingJump = target;
        }
        return JumpResult::Queued;
    }
    // Vanilla resume (removes the pause menu, resumes the paused audio), then
    // the vanilla switch sequence restarts the level and its music.
    pause->onResume(pause);
    zpl->switchStartPos(target, true);
    return JumpResult::Switched;
}

} // namespace zetkrieg::gameplay
