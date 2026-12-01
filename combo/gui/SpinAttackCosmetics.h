#pragma once

#include "../render/SpinAttackStyle.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <random>

namespace Combo::SpinAttackCosmetics {

inline constexpr char kResetLabel[] = "Reset All##SpinAttack";
inline constexpr char kResetTooltip[] =
    "Restore the spin style, effects, and unlocked spin colors to their defaults and turn off scene randomization.";
inline constexpr char kReloadLabel[] = "Randomize Spin Variant on Scene Reload";
inline constexpr char kReloadCvar[] = "gEnhancements.Graphics.SpinStyleRandomizeOnSceneReload";
inline constexpr char kReloadTooltip[] = "Choose a different spin style whenever a gameplay scene loads.";

inline void ResetSettings() {
    CVarClear(CW_SPIN_STYLE_CVAR);
    CVarClear(CW_SPIN_ELEMENT_EFFECTS_CVAR);
    CVarClear(kReloadCvar);
}

inline void RandomizeOnSceneReload() {
    if (!CVarGetInteger(kReloadCvar, 0)) {
        return;
    }

    const auto current = CwSpinStyle_Resolve(CVarGetInteger(CW_SPIN_STYLE_CVAR, CW_SPIN_STYLE_NATIVE), 0, 0, 1).style;
    // Use a cosmetics-only generator. An offset excludes the currently selected style.
    static std::minstd_rand generator(std::random_device{}());
    const int offset = std::uniform_int_distribution<int>(1, CW_SPIN_STYLE_COUNT - 1)(generator);
    CVarSetInteger(CW_SPIN_STYLE_CVAR, (current + offset) % CW_SPIN_STYLE_COUNT);
}

} // namespace Combo::SpinAttackCosmetics
