#pragma once

namespace RecoveryPickupEffect {
inline constexpr char kEnabledCvar[] = "gEnhancements.Graphics.RecoveryPickupEffects";
inline constexpr bool kEnabledByDefault = true;
inline constexpr char kStyleCvar[] = "gEnhancements.Graphics.RecoveryPickupEffectStyle";
inline constexpr int kRemakeGlow = 0;
inline constexpr int kEnergyStrands = 1;
inline constexpr int kOff = 2;
inline constexpr char kRemakeGlowLabel[] = "Remake Glow";
inline constexpr char kEnergyStrandsLabel[] = "Energy Strands";
inline constexpr char kTooltip[] = "Show a visual effect around Link when he collects a recovery heart or magic jar. "
                                   "Uses the Hearts and Magic colors from the Cosmetic Editor.";
inline constexpr char kStyleTooltip[] = "Choose Remake Glow, Energy Strands, or Off.";
} // namespace RecoveryPickupEffect
