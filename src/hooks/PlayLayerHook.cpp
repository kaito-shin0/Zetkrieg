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

#include <ctime>

using namespace geode::prelude;
using namespace zetkrieg;

// ---------------------------------------------------------------------------
// PlayLayer hook: attempt tracking (Blitzkrieg workflow) + Auto Jump.
//
// Attempt lifecycle:
//   resetLevel()      -> attempt starts at getCurrentPercent()
//   destroyPlayer()   -> attempt ends at getCurrentPercent() (player dead)
//   levelComplete()   -> attempt ends at 100%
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
        if (!m_fields->setupDone || !m_fields->hud) return;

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
        // The initial reset may have happened before the jump was queued.
        if (m_fields->hasPendingJump && !m_fields->applyingJump) this->applyPendingJump();
    }

    void resetLevel() {
        if (!m_fields->applyingJump && m_fields->hasPendingJump) {
            // Replace this reset by a full start position switch (between attempts).
            if (this->applyPendingJump()) return;
        }
        PlayLayer::resetLevel();
        this->onAttemptStarted();
    }

    void levelComplete() {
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
        m_fields->hasRespawned = false;

        float const endPercent = this->getCurrentPercent();
        float const endTime = this->timeForPos(m_player1->getPosition(), 0, 0, true, 0);
        this->onAttemptFinished(endPercent, endTime);
    }

    void onQuit() {
        // Leaving the level: write pending progression to disk.
        ZetStore::get()->flush();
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
        debugLog("start position switched -> {} (music restarted: {})", static_cast<void*>(target), m_fields->gameStarted);
    }

    // ------------------------------------------------------------------
    // Attempt handling
    // ------------------------------------------------------------------
    void onAttemptStarted() {
        this->resetAttemptState();
        m_fields->hasRespawned = true;
        m_fields->attStartPercent = this->getCurrentPercent();
        m_fields->attStartTime = m_player1 ? this->timeForPos(m_player1->getPosition(), 0, 0, true, 0) : 0.f;
    }

    void resetAttemptState() {
        m_fields->isNoclip = false;
        m_fields->firstIgnoredDamageObject = nullptr;
    }

    void onAttemptFinished(float endPercent, float endTime) {
        auto* store = ZetStore::get();
        auto* profile = store->profileForKey(m_fields->levelKey);
        if (!profile) return; // level without a profile is not tracked

        if (store->ignorePracticeMode() && m_isPracticeMode) {
            debugLog("attempt ignored: practice mode");
            return;
        }
        if (m_fields->isNoclip) {
            debugLog("attempt ignored: noclip detected");
            if (store->showNotifications()) Notification::create("Zetkrieg: attempt ignored (noclip)", NotificationIcon::Warning)->show();
            return;
        }

        float const timePlayed = std::max(0.f, endTime - m_fields->attStartTime);
        AttemptRecord const rec = store->recordAttempt(*profile, m_fields->attStartPercent, endPercent, timePlayed, std::time(nullptr));
        this->notifyAttempt(*profile, rec);
        DiscordRecap::get()->onAttemptRecorded(*profile, rec);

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

        // ASCII only: GD's bitmap fonts have no unicode arrows.
        if (res.outcome == core::AttemptOutcome::RunCompleted) {
            Notification::create(fmt::format("Run {} completed!", run.number), NotificationIcon::Success, 2.5f)->show();
        } else if (res.outcome == core::AttemptOutcome::SessionPassed && res.firstPass) {
            Notification::create(fmt::format("Session {} passed: {} - {}", res.sessionIndex + 1, core::formatPercent(s.from),
                                             core::formatPercent(s.to)),
                                 NotificationIcon::Success, 2.f)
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
