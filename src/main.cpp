// Zetkrieg - Blitzkrieg-style run & session tracker for Geometry Dash (Geode).
//
// Source layout:
//   include/zetkrieg/core/  pure progression + recap model (unit tested, no Geode)
//   src/store/              persistence (Geode saved values) and settings access
//   src/hooks/              PlayLayer / PauseLayer / EndLevelLayer / LevelInfoLayer hooks
//   src/net/                Discord webhook recaps (async)
//   src/ui/                 popup and progression bar
//   src/utils/              level keys, start position detection

#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>

#include "hooks/ZetGameplay.hpp"
#include "store/ZetStore.hpp"

using namespace geode::prelude;

$on_mod(Loaded) {
    // Load profiles early so the first pause menu / level info page is instant.
    auto* store = zetkrieg::ZetStore::get();
    log::info("Zetkrieg loaded with {} profile(s)", store->profileCount());

    // Gameplay overlays follow every profile / cursor change.
    store->setChangeCallback([] { zetkrieg::gameplay::refreshOverlays(); });

    // Display settings apply immediately, also while the game is paused.
    // (Geode derives the callback type from operator(), so the lambdas must
    // have explicit parameter types - a generic lambda does not compile.)
    listenForSettingChanges<bool>("show-hud", [](bool) { zetkrieg::gameplay::applyDisplaySettings(); });
    listenForSettingChanges<std::string>("hud-position", [](std::string) { zetkrieg::gameplay::applyDisplaySettings(); });
    listenForSettingChanges<ccColor3B>("hud-color", [](ccColor3B) { zetkrieg::gameplay::applyDisplaySettings(); });
    listenForSettingChanges<double>("hud-scale", [](double) { zetkrieg::gameplay::applyDisplaySettings(); });
    listenForSettingChanges<bool>("show-indicators", [](bool) { zetkrieg::gameplay::applyDisplaySettings(); });
    listenForSettingChanges<ccColor3B>("indicator-color", [](ccColor3B) { zetkrieg::gameplay::applyDisplaySettings(); });
    listenForSettingChanges<std::string>("goal-label", [](std::string) { zetkrieg::gameplay::applyDisplaySettings(); });
}
