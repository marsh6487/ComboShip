#pragma once

#include "../../soh/soh/Enhancements/randomizer/NeiGiEffectPolicy.h"

namespace NeiGi {
inline Mesh SampleMagicJarEnergy(uint32_t frame, const Basis& camera, float rimY, bool large, const uint8_t color[4]) {
    Mesh mesh;
    const float time = (frame % 160u) * (Tau / 160.f);
    const float height = large ? 20.f : 15.f;
    const uint32_t core =
        (uint32_t((color[0] + 405) / 3) << 16) | (uint32_t((color[1] + 480) / 3) << 8) | uint32_t((color[2] + 435) / 3);
    const uint32_t glow =
        (uint32_t((color[0] + 690) / 4) << 16) | (uint32_t((color[1] + 765) / 4) << 8) | uint32_t((color[2] + 720) / 4);
    constexpr float opacity[] = { .10f, .75f, 1.f, .73f, .46f, .18f, 0.f };
    std::array<std::array<EffectVertex, 3>, 7> ribbon{};
    // The center of the narrow ribbon curls as it rises from inside the rim.
    // Its alpha fades toward both edges and at the tip.
    for (size_t i = 0; i < ribbon.size(); ++i) {
        const float lift = float(i) / float(ribbon.size() - 1);
        const float turn = time + lift * 3.9f;
        const float drift = lift * (2.f + 4.f * lift);
        const float width = (.55f + 2.25f * std::sin(lift * Tau * .5f)) * (large ? 1.15f : 1.f);
        const Point center{ std::cos(turn) * drift, rimY - 1.5f + lift * height * (1.f + .065f * std::sin(time * 2.f)),
                            std::sin(turn) * drift };
        const Point side = camera.right * width;
        const auto alpha = static_cast<uint8_t>(opacity[i] * (82.f + 10.f * std::sin(time * 3.f)));
        ribbon[i] = { EffectVertex{ center - side, core, 0 }, EffectVertex{ center, core, alpha },
                      EffectVertex{ center + side, core, 0 } };
    }
    for (size_t i = 1; i < ribbon.size(); ++i) {
        for (size_t side = 0; side < 2; ++side) {
            mesh.Tri(ribbon[i - 1][side], ribbon[i][side], ribbon[i][side + 1]);
            mesh.Tri(ribbon[i - 1][side], ribbon[i][side + 1], ribbon[i - 1][side + 1]);
        }
    }

    // Three small embers detach at different points in the rise. A zero-alpha
    // boundary on each lifetime keeps the repeat invisible.
    for (uint32_t i = 0; i < 3; ++i) {
        const float age = float((frame + i * 27u) % 80u) / 80.f;
        const float angle = time + i * (Tau / 3.f) + age * 2.5f;
        const float drift = 1.4f + age * (large ? 7.5f : 5.5f);
        const float life = 4.f * age * (1.f - age);
        const auto alpha = static_cast<uint8_t>(145.f * life * life);
        const Point p{ std::cos(angle) * drift, rimY + 1.5f + age * (height + 6.f), std::sin(angle) * drift };
        const float radius = (1.3f - .45f * age) * (large ? 1.15f : 1.f);
        const EffectVertex spark{ p, glow, alpha };
        const EffectVertex edge[] = { { p + Plane(camera, radius, 0.f), core, 0 },
                                      { p + Plane(camera, 0.f, 1.35f * radius), core, 0 },
                                      { p + Plane(camera, -radius, 0.f), core, 0 },
                                      { p + Plane(camera, 0.f, -1.35f * radius), core, 0 } };
        for (size_t j = 0; j < 4; ++j)
            mesh.Tri(spark, edge[j], edge[(j + 1) % 4]);
    }
    return mesh;
}
} // namespace NeiGi
