#pragma once

#include <Geode/Geode.hpp>
#include <string>

namespace zetkrieg::LevelKey {

// Stable key for a level. Online levels use their ID; local (editor) levels
// have no ID, so the level name is used (documented limitation: two local
// levels with the same name share a profile).
inline std::string forLevel(GJGameLevel* level) {
    if (!level) return "";
    int const id = level->m_levelID.value();
    if (id > 0) return "online:" + geode::utils::numToString(id);
    std::string name = level->m_levelName;
    for (auto& c : name) {
        if (c == '"' || c == '\\' || c == '\n' || c == '\r') c = '_';
    }
    return "local:" + name;
}

inline std::string displayName(GJGameLevel* level) {
    if (!level) return "Unknown level";
    std::string name = level->m_levelName;
    return name.empty() ? "Unnamed level" : name;
}

} // namespace zetkrieg::LevelKey
