#include "combo/render/RecoveryPickupGlow.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace {
namespace Glow = RecoveryPickupEffect::Glow;
constexpr size_t kGlowVertices = (24 + 16) * 7 * 3;
constexpr NeiGi::Basis kPitchedCamera{ { 1, 0, 0 }, { 0, .8f, .6f }, { 0, -.6f, .8f } };

NeiGi::Point PackPosition(NeiGi::Point point) {
    // The native world particle renderer stores positions at 1/16-unit precision.
    return { float(std::lround(point.x * 16.f)), float(std::lround(point.y * 16.f)),
             float(std::lround(point.z * 16.f)) };
}

void CheckGeometry() {
    for (const float height : { 36.f, 68.f, 200.f }) {
        for (const auto camera : { NeiGi::Basis{}, kPitchedCamera }) {
            size_t peakGlints = 0;
            for (uint32_t age = 0; age < Glow::kDuration; ++age) {
                const auto mesh = Glow::Sample(float(age), height, 0x4285FFu, camera);
                assert(mesh.count >= kGlowVertices && mesh.count < mesh.vertices.size());
                assert((mesh.count - kGlowVertices) % 12 == 0);
                peakGlints = std::max(peakGlints, (mesh.count - kGlowVertices) / 12);
                for (size_t i = 0; i < mesh.count; ++i) {
                    const auto& vertex = mesh.vertices[i];
                    const auto packed = PackPosition(vertex.p);
                    for (const float axis : { packed.x, packed.y, packed.z })
                        assert(std::isfinite(axis) && std::abs(axis) < 32767.f);
                    if (i < kGlowVertices && vertex.alpha >= 8) {
                        const auto waist = NeiGi::Point{ 0.f, Glow::kCenterY * height, 0.f };
                        const auto offset = vertex.p - waist;
                        const float y = waist.y + offset.x * camera.up.x + offset.y * camera.up.y + offset.z * camera.up.z;
                        assert(y > .16f * height);
                    }
                }
                for (size_t i = kGlowVertices; i < mesh.count; i += 3) {
                    const auto a = PackPosition(mesh.vertices[i].p);
                    const auto b = PackPosition(mesh.vertices[i + 1].p);
                    const auto c = PackPosition(mesh.vertices[i + 2].p);
                    const auto area = NeiGi::Cross(b - a, c - a);
                    assert(area.x != 0 || area.y != 0 || area.z != 0);
                }
            }
            assert(peakGlints >= 32);
        }
    }
    assert(Glow::Sample(0.f, 0.f, 0xFFFFFFu, {}).count == 0);
    assert(Glow::Sample(float(Glow::kDuration), 68.f, 0xFFFFFFu, {}).count == 0);
}

void CheckTint() {
    const auto white = Glow::Sample(9.f, 68.f, 0xFFFFFFu, {});
    constexpr std::array colors{ 0x000000u, 0xFF0000u, 0x00FF00u, 0x0000FFu, 0x4285FFu, 0xFFB341u };
    for (const auto color : colors) {
        const auto tinted = Glow::Sample(9.f, 68.f, color, {});
        assert(tinted.count == white.count && tinted.count > kGlowVertices);
        assert(tinted.vertices.front().rgb == NeiElementalGi::Mix(color, 0xFFF5FAu, .89f));
        for (size_t i = kGlowVertices; i < tinted.count; i += 3) {
            assert(tinted.vertices[i].rgb == NeiElementalGi::Mix(color, 0xFFFBFFu, .94f));
            assert(tinted.vertices[i + 1].rgb == NeiElementalGi::Mix(color, 0xFFFBFFu, .67f));
        }
        for (size_t i = 0; i < tinted.count; ++i) {
            const auto& a = tinted.vertices[i];
            const auto& b = white.vertices[i];
            assert(a.p.x == b.p.x && a.p.y == b.p.y && a.p.z == b.p.z && a.alpha == b.alpha);
        }
    }
}

unsigned GlowAlpha(const NeiGi::Mesh& mesh) {
    unsigned total = 0;
    for (size_t i = 0; i < kGlowVertices; ++i)
        total += mesh.vertices[i].alpha;
    return total;
}

void CheckFade() {
    const auto peak = Glow::Sample(6.f, 68.f, 0xFF339Du, {});
    const auto middle = Glow::Sample(11.f, 68.f, 0xFF339Du, {});
    const auto tail = Glow::Sample(19.f, 68.f, 0xFF339Du, {});
    assert(middle.count > kGlowVertices && tail.count > kGlowVertices);
    assert(GlowAlpha(middle) * 2 > GlowAlpha(peak));
    assert(GlowAlpha(tail) > 0 && GlowAlpha(tail) < GlowAlpha(middle));
    assert(Glow::Sample(Glow::kFadeEnd, 68.f, 0xFF339Du, {}).count == 0);
}
} // namespace

int main() {
    CheckGeometry();
    CheckTint();
    CheckFade();
}
