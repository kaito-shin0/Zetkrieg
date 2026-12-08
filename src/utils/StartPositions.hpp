#pragma once

#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/StartPosObject.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/binding/GJGameLevel.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace zetkrieg {

inline constexpr int START_POS_OBJECT_ID = 31;

struct StartPosInfo {
    StartPosObject* object = nullptr; // nullptr == level start (0%)
    float percent = 0.f;
};

// Whether the game reports time-based percentages for this level.
// GD 2.2 uses the level timestamp (frames at 240 fps) when available and the
// player X position otherwise; platformer levels have no percentage at all.
inline bool usesTimeBasedPercent(PlayLayer* pl) {
    if (!pl || !pl->m_level) return false;
    if (pl->m_isPlatformer) return false;
    return pl->m_level->m_timestamp > 0;
}

// Collects every enabled StartPosObject of the level with its percentage,
// computed with the same method the game uses for the progress percentage.
inline std::vector<StartPosInfo> collectStartPositions(PlayLayer* pl) {
    std::vector<StartPosInfo> out;
    if (!pl || !pl->m_objects) return out;

    float const levelLength = std::max(pl->m_levelLength, 1.f);
    bool const timeBased = usesTimeBasedPercent(pl);
    float totalTime = 0.f;
    if (timeBased) {
        totalTime = static_cast<float>(pl->m_level->m_timestamp) / 240.f;
        if (totalTime <= 0.f) totalTime = pl->timeForPos({levelLength, 0.f}, 0, 0, true, 0);
    }

    for (auto obj : geode::cocos::CCArrayExt<GameObject*>(pl->m_objects)) {
        // Object ID 31 = start position. The integer check avoids a dynamic_cast
        // for every object of the level (100k+ in big levels, slow on Android).
        if (!obj || obj->m_objectID != START_POS_OBJECT_ID) continue;
        auto sp = geode::cast::typeinfo_cast<StartPosObject*>(obj);
        if (!sp) continue;
        if (sp->m_startSettings && sp->m_startSettings->m_disableStartPos) continue;

        float const x = sp->getPositionX();
        float percent = 0.f;
        if (timeBased && totalTime > 0.f) {
            percent = pl->timeForPos({x, 0.f}, 0, 0, true, 0) / totalTime * 100.f;
        } else {
            percent = x / levelLength * 100.f;
        }
        if (!std::isfinite(percent)) continue;
        out.push_back({sp, std::clamp(percent, 0.f, 100.f)});
    }
    std::sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return a.percent < b.percent; });
    return out;
}

// Finds the start position object for a session start. 0% maps to the level
// start (nullptr). Returns false when no start position is close enough,
// which happens when start positions were deleted or moved after the profile
// was generated.
inline bool findStartPosFor(std::vector<StartPosInfo> const& list, float percent, StartPosObject*& outObj,
                            float tolerance = 0.3f) {
    if (percent <= tolerance) {
        outObj = nullptr;
        return true;
    }
    StartPosInfo const* best = nullptr;
    float bestDist = tolerance;
    for (auto const& info : list) {
        float const d = std::fabs(info.percent - percent);
        if (d <= bestDist) {
            bestDist = d;
            best = &info;
        }
    }
    if (!best) return false;
    outObj = best->object;
    return true;
}

} // namespace zetkrieg
