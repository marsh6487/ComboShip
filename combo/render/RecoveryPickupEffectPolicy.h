#pragma once

#include "../../soh/soh/Enhancements/randomizer/NeiElementalGiColors.h"
#include "../../soh/soh/Enhancements/randomizer/NeiGiEffectPolicy.h"
#include <algorithm>
#include <cmath>

namespace RecoveryPickupEffect {
enum class Kind { Heart, Magic };

// Native gameplay advances at 20 ticks per second.
constexpr uint32_t kPeakFrame = 5;
constexpr uint32_t kAbsorbFrame = 20;
constexpr uint32_t kDuration = 31;

inline float Ease(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

struct Current {
    float angle, sweep, base, rise, radius, width, strength, delay, pulseOffset;
};

inline void DrawCurrent(NeiGi::Mesh& mesh, const Current& current, float frame, float absorption, float height,
                        uint32_t rgb, uint32_t core, const NeiGi::Basis& camera) {
    const float build = Ease((frame + 1.f - current.delay) / kPeakFrame);
    const float envelope = build * (1.f - Ease((absorption - .12f) / .88f));
    if (envelope <= 0.f)
        return;

    // Light runs along each open curl while the curl itself turns around Link.
    constexpr int segments = 12;
    const float gather = Ease(absorption);
    const float spread = build * (1.f - gather);
    const float drift = frame * .065f + .56f * gather;
    const float pulseHead = std::fmod(current.pulseOffset + frame * .066f, 1.62f) - .13f;
    std::array<NeiGi::Point, segments + 1> centers;
    for (int i = 0; i <= segments; ++i) {
        const float u = float(i) / segments;
        const float ripple = std::sin(current.angle + u * 8.5f - drift * 2.2f);
        const float angle = current.angle + u * current.sweep + drift + ripple * .28f;
        const float radius = (current.radius + ripple * .065f) * (.71f + .29f * build) * (1.f - .77f * gather);
        const float y = current.base + current.rise * u + ripple * .054f;
        centers[i] =
            NeiGi::Point{ std::cos(angle) * radius, std::lerp(.51f + .22f * u, y, spread), std::sin(angle) * radius } *
            height;
    }

    // Narrow centers carry the light, with a softer edge on each side.
    constexpr std::array lateral{ -1.f, -.21f, 0.f, .24f, 1.f };
    constexpr std::array falloff{ 0.f, .48f, 1.f, .55f, 0.f };
    std::array<NeiGi::EffectVertex, lateral.size()> previous;
    for (int i = 0; i <= segments; ++i) {
        const float u = float(i) / segments;
        const float taper = Ease(u * 5.f) * Ease((1.f - u) * 5.f);
        const float lag = pulseHead - u;
        const float pulse = Ease((lag + .10f) / .10f) * (1.f - Ease((lag - .02f) / .42f));
        const float ripple = std::sin(current.angle + u * 16.f - drift * 4.8f);
        const float width = height * current.width * (.66f + .12f * ripple + .22f * pulse) * (.65f + .35f * spread);
        const float alpha = (73.f + 169.f * pulse) * current.strength * envelope * taper * (.89f + .11f * ripple);
        const auto tangent = centers[std::min(i + 1, segments)] - centers[std::max(i - 1, 0)];
        const auto side = NeiGi::Unit(NeiGi::Cross(tangent, camera.forward)) * width;
        std::array<NeiGi::EffectVertex, lateral.size()> row;
        for (size_t j = 0; j < row.size(); ++j) {
            row[j] = { centers[i] + side * lateral[j], j == 2 ? core : rgb, uint8_t(alpha * falloff[j]) };
        }
        if (i > 0) {
            for (size_t j = 1; j < row.size(); ++j) {
                mesh.Tri(previous[j - 1], previous[j], row[j]);
                mesh.Tri(previous[j - 1], row[j], row[j - 1]);
            }
        }
        previous = row;
    }
}

struct Glint {
    float angle, radius, y, delay, life, size;
};

inline NeiGi::Point GlintPosition(const Glint& glint, float phase) {
    const float travel = phase * (.52f + .48f * phase);
    const float angle = glint.angle + travel * .95f + std::sin(phase * NeiGi::Tau * .5f) * .19f;
    const float radius = std::lerp(glint.radius, .042f, travel);
    const float y = std::lerp(glint.y, .60f, travel) + .049f * std::sin(travel * NeiGi::Tau * .5f);
    return { std::cos(angle) * radius, y, std::sin(angle) * radius };
}

inline void DrawGlint(NeiGi::Mesh& mesh, const Glint& glint, float absorption, float height, uint32_t rgb,
                      uint32_t core, const NeiGi::Basis& camera) {
    const float phase = (absorption - glint.delay) / glint.life;
    if (phase <= 0.f || phase >= 1.f)
        return;

    const float flash =
        Ease(phase / .18f) * (.46f + .54f * Ease((phase - .18f) / .32f)) * (1.f - Ease((phase - .72f) / .28f));
    const float size = height * glint.size * (.67f + .33f * flash);
    const auto point = GlintPosition(glint, phase) * height;
    if (glint.size >= .013f)
        NeiGi::Glow(mesh, point, size * 2.65f, rgb, uint8_t(92.f * flash), camera);

    // A small, soft streak points along the incoming path, disappearing inside Link at the end.
    const auto travel = point - GlintPosition(glint, std::max(0.f, phase - .06f)) * height;
    const auto side = NeiGi::Unit(NeiGi::Cross(travel, camera.forward)) * size;
    const auto direction = NeiGi::Unit(NeiGi::Cross(camera.forward, side)) * size;
    const NeiGi::EffectVertex center{ point, core, uint8_t(235.f * flash) };
    const NeiGi::EffectVertex tip{ point + direction * 1.15f, rgb, 0 };
    const NeiGi::EffectVertex tail{ point - direction * 3.45f, rgb, 0 };
    const NeiGi::EffectVertex left{ point - side * .78f, rgb, 0 };
    const NeiGi::EffectVertex right{ point + side * .78f, rgb, 0 };
    mesh.Tri(center, tip, left);
    mesh.Tri(center, left, tail);
    mesh.Tri(center, tail, right);
    mesh.Tri(center, right, tip);
}

inline NeiGi::Mesh Sample(uint32_t age, float height, uint32_t rgb, const NeiGi::Basis& camera) {
    if (age >= kDuration || !(height > 0.f && height <= 200.f))
        return {};

    NeiGi::Mesh mesh;
    const float frame = float(age);
    const float absorption = (frame - kAbsorbFrame) / (kDuration - kAbsorbFrame);
    const uint32_t light = NeiElementalGi::Mix(rgb, 0xFFFFFF, .66f);
    const uint32_t core = NeiElementalGi::Mix(rgb, 0xFFFFFF, .78f);
    constexpr std::array currents{
        Current{ .15f, 3.12f, .02f, 1.10f, .39f, .112f, 1.f, 0.f, .35f },
        Current{ 2.77f, 2.88f, .13f, 1.05f, .34f, .100f, .93f, .85f, .98f },
        Current{ 4.58f, 2.62f, -.04f, .94f, .37f, .097f, .88f, 1.55f, .12f },
    };
    constexpr std::array glints{
        Glint{ .19f, .53f, .16f, .03f, .61f, .016f },  Glint{ 2.78f, .49f, .42f, .07f, .65f, .018f },
        Glint{ 4.92f, .54f, .32f, .09f, .64f, .015f }, Glint{ 1.32f, .45f, .99f, .17f, .62f, .011f },
        Glint{ 3.72f, .48f, .84f, .23f, .63f, .017f }, Glint{ 5.77f, .54f, .12f, .29f, .64f, .010f },
        Glint{ .77f, .57f, .41f, .11f, .57f, .009f },  Glint{ 2.18f, .55f, .21f, .22f, .62f, .008f },
        Glint{ 5.40f, .45f, .64f, .31f, .67f, .009f },
    };
    for (const auto& current : currents)
        DrawCurrent(mesh, current, frame, absorption, height, rgb, light, camera);
    for (const auto& glint : glints)
        DrawGlint(mesh, glint, absorption, height, rgb, core, camera);
    return mesh;
}
} // namespace RecoveryPickupEffect
