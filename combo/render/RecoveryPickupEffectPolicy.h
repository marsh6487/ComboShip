#pragma once

#include "../../soh/soh/Enhancements/randomizer/NeiGiEffectPolicy.h"
#include <algorithm>

namespace RecoveryPickupEffect {
enum class Kind { Heart, Magic };

constexpr uint32_t kDuration = 13;
constexpr uint32_t kPeakFrame = 3;

inline float Ease(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

inline NeiGi::Mesh Sample(uint32_t age, float height, uint32_t rgb, const NeiGi::Basis& camera) {
    if (age >= kDuration || !(height > 0.f && height <= 200.f))
        return {};

    NeiGi::Mesh mesh;
    const float time = float(age) / kDuration;
    const float intensity = Ease((float(age) + .7f) / kPeakFrame) * (1.f - Ease((time - .24f) / .76f));
    const float radius = height * (.33f + .15f * Ease(time / .58f));
    const NeiGi::Point center{ 0.f, height * (.46f + .08f * time), 0.f };
    auto halo = camera;
    halo.up = halo.up * 1.45f;
    // Depth separates the halo around the silhouette from the quieter wash over Link.
    NeiGi::Glow(mesh, center - camera.forward * (height * .22f), radius, rgb, uint8_t(112.f * intensity), halo);
    NeiGi::Glow(mesh, center + camera.forward * (height * .24f), radius * .86f, rgb, uint8_t(76.f * intensity), halo);

    for (int i = 0; i < 4; ++i) {
        const float phase = (time - (.32f + .105f * i)) / .32f;
        if (phase <= 0.f || phase >= 1.f)
            continue;
        const float flash = std::sin(phase * NeiGi::Tau * .5f);
        const float angle = .55f + i * 2.39996323f;
        const float distance = radius * (.63f + .29f * phase);
        const auto point = center + NeiGi::Plane(camera, std::cos(angle) * distance, std::sin(angle) * distance * 1.25f,
                                                 height * .26f);
        const size_t first = mesh.count;
        NeiGi::Star(mesh, point, height * (.013f + .017f * flash), angle * .2f, rgb, camera, rgb);
        for (size_t j = first; j < mesh.count; ++j)
            mesh.vertices[j].alpha = uint8_t(mesh.vertices[j].alpha * flash * .36f);
    }
    return mesh;
}
} // namespace RecoveryPickupEffect
