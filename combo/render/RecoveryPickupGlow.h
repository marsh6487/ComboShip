#pragma once

#include "RecoveryPickupEffectPolicy.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace RecoveryPickupEffect::Glow {
using NeiElementalGi::Mix;
using NeiGi::EffectVertex;
using NeiGi::Mesh;
using NeiGi::Point;
using NeiGi::Tau;

inline constexpr uint32_t kDuration = 24;
inline constexpr float kFadeStart = 5.8f;
inline constexpr float kFadeEnd = 23.6f;
inline constexpr float kCenterY = .55f;

struct Shape {
    Point center;
    float width, height, tilt, time, opacity;

    Point PointAt(float angle, float radius) const {
        const float sinAngle = std::sin(angle);
        const float ripple =
            1.f + .027f * std::sin(angle * 3.f + time * .12f) + .014f * std::sin(angle * 5.f - time * .17f);
        const float along = width * std::cos(angle) * radius * ripple * (1.f + .07f * sinAngle);
        const float up = height * sinAngle * radius * ripple;
        return center + Point{ along + tilt * up, up, 0.f };
    }
};

inline uint8_t Alpha(float value) {
    return static_cast<uint8_t>(std::clamp(value, 0.f, 255.f));
}

inline EffectVertex GlowVertex(const Shape& glow, float angle, float radius, uint32_t color, bool front) {
    const float falloff = 1.f - Ease((radius - .15f) / .91f);
    const float core = 1.f - Ease((radius - .10f) / .68f);
    const float drift = .86f + .14f * std::sin(angle * 3.f + glow.time * .27f);
    const float unevenness = std::lerp(1.f, drift, Ease(radius / .66f));
    Point position = glow.PointAt(angle, radius);
    const float legFade = Ease((position.y - .145f) / .135f);
    const float density = front ? 86.f * (.37f + .63f * core) : 252.f;
    const float alpha = density * falloff * unevenness * glow.opacity * legFade;
    const uint32_t lit = Mix(color, 0xFFF5FA, .15f + .74f * core);
    // Let the opaque model and shield occlude the rear bloom.
    position.z = front ? .23f : -.18f;
    return { position, lit, Alpha(alpha) };
}

inline void DrawGlow(Mesh& mesh, const Shape& glow, uint32_t color, bool front) {
    const int sectors = front ? 16 : 24;
    constexpr std::array rings{ .0f, .39f, .67f, .88f, 1.06f };
    for (int sector = 0; sector < sectors; ++sector) {
        const float left = Tau * sector / sectors;
        const float right = Tau * (sector + 1) / sectors;
        for (size_t i = 1; i < rings.size(); ++i) {
            const auto innerLeft = GlowVertex(glow, left, rings[i - 1], color, front);
            const auto outerLeft = GlowVertex(glow, left, rings[i], color, front);
            const auto outerRight = GlowVertex(glow, right, rings[i], color, front);
            mesh.Tri(innerLeft, outerLeft, outerRight);
            if (i != 1) {
                const auto innerRight = GlowVertex(glow, right, rings[i - 1], color, front);
                mesh.Tri(innerLeft, outerRight, innerRight);
            }
        }
    }
}

struct Glint {
    Point origin;
    Point velocity;
    float birth, hold, size, aspect, brightness, phase;
};

inline std::array<Glint, 50> MakeGlints() {
    std::array<Glint, 50> glints;
    uint32_t seed = 0x26C98AF1u;
    const auto scatter = [&seed] {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) / 16777216.f;
    };
    for (size_t i = 0; i < glints.size(); ++i) {
        const bool lower = i % 3 == 0;
        const float angle = float(i) * 2.39996323f + .72f * (scatter() - .5f);
        const float across = std::cos(angle);
        const float up = std::sin(angle);
        const float radius = std::lerp(.14f, .49f, std::sqrt(scatter()));
        const float delay = scatter();
        // The lower group starts underneath the shield and fades near the legs.
        glints[i] = {
            { .023f + across * radius, lower ? .38f + up * radius * .46f : .61f + up * radius * .76f,
              std::lerp(-.16f, .36f, scatter()) },
            { .077f * across + .068f * (scatter() - .5f), .062f * up - (lower ? .069f : .026f), 0.f },
            .75f + 8.7f * delay * delay + (lower ? 1.05f : 0.f),
            std::lerp(5.0f, 10.6f, scatter()),
            i % 11 == 0 ? .0122f : std::lerp(.0057f, .0092f, scatter()),
            std::lerp(.71f, .98f, scatter()),
            std::lerp(177.f, 250.f, scatter()),
            Tau * scatter(),
        };
    }
    return glints;
}

inline void DrawGlint(Mesh& mesh, const Glint& glint, float frame, float dissipation, uint32_t rgb) {
    const float age = frame - glint.birth;
    const float lifetime = Ease(age / 1.65f) * (1.f - Ease((age - glint.hold) / 5.4f));
    const float twinkle = .82f + .18f * std::sin(age * .64f + glint.phase);
    const uint8_t opacity = Alpha(glint.brightness * lifetime * dissipation * twinkle);
    if (!opacity)
        return;

    const auto position = glint.origin + glint.velocity * (age / 20.f);
    const float width = glint.size * glint.aspect;
    const std::array tips{ Point{ width, 0, 0 }, Point{ 0, glint.size, 0 }, Point{ -width, 0, 0 },
                           Point{ 0, -glint.size, 0 } };
    const auto white = Mix(rgb, 0xFFFBFF, .94f);
    const auto tint = Mix(rgb, 0xFFFBFF, .67f);
    for (size_t i = 0; i < tips.size(); ++i) {
        mesh.Tri({ position, white, opacity }, { position + tips[i], tint, 0 },
                 { position + tips[(i + 1) % tips.size()], tint, 0 });
    }
}

inline Mesh Sample(float frame, float height, uint32_t rgb, const NeiGi::Basis& camera) {
    if (!(frame >= 0.f && frame < kFadeEnd && height > 0.f && height <= 200.f))
        return {};

    Mesh mesh;
    const float dissipation = 1.f - Ease((frame - kFadeStart) / (kFadeEnd - kFadeStart));
    const float swell = Ease((frame + .45f) / 5.0f);
    const float bloom = Ease((frame + .40f) / 2.9f);
    const float radius = (.365f + .101f * Ease(frame / 4.8f)) * (1.f - .13f * Ease((frame - 13.8f) / 9.2f));
    const Shape volume{ { .043f + .010f * std::sin(frame * .23f), kCenterY + .025f * swell, 0.f },
                        radius,
                        radius * .97f,
                        -.024f,
                        frame,
                        bloom * dissipation };
    DrawGlow(mesh, volume, rgb, false);
    auto spill = volume;
    spill.width *= .79f;
    spill.height *= .85f;
    spill.center.x += .026f;
    DrawGlow(mesh, spill, rgb, true);

    static const auto glints = MakeGlints();
    for (const auto& glint : glints)
        DrawGlint(mesh, glint, frame, dissipation, rgb);

    // Billboard around the waist so a pitched camera cannot pull the glow away from Link.
    const Point waist{ 0.f, kCenterY, 0.f };
    for (size_t i = 0; i < mesh.count; ++i) {
        auto& position = mesh.vertices[i].p;
        position = (waist + NeiGi::Plane(camera, position.x, position.y - kCenterY, position.z)) * height;
    }
    return mesh;
}
} // namespace RecoveryPickupEffect::Glow
