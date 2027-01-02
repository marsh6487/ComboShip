#include "soh/soh/Enhancements/randomizer/NeiElementalSpellGi.h"
#include <cassert>
#include <cstdio>

static void CheckMesh(const NeiGi::Mesh& mesh, bool casing = false) {
    assert(mesh.count % 3 == 0 && mesh.count < mesh.vertices.size());
    for (size_t i = 0; i < mesh.count; ++i) {
        const auto& p = mesh.vertices[i].p;
        assert(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
        if (casing)
            assert((std::abs(p.x) + std::abs(p.z)) / 22.f + std::abs(p.y) / 37.f <= 1.01f);
    }
}
int main() {
    using namespace NeiGi;
    const Basis cameras[] = { {}, { { 0, 0, -1 }, { 0, 1, 0 }, { 1, 0, 0 } },
                              { { -.8f, 0, -.6f }, { 0, 1, 0 }, { .6f, 0, -.8f } } };
    for (const auto& camera : cameras) {
        for (uint32_t frame = 0; frame < 360; frame += 3) {
            for (int profile = 1; profile <= 3; ++profile) {
                const auto spell = NeiSpellGi::Sample(profile, frame, camera);
                const auto arrow = NeiArrowGi::Sample(profile, frame, camera);
                assert(spell.energy.count >= 286 * 3);
                CheckMesh(spell.energy, true);
                CheckMesh(spell.front);
                CheckMesh(spell.back);
                CheckMesh(arrow.energy);
                CheckMesh(arrow.veil);
                CheckMesh(arrow.shimmer);
                const auto tinted = NeiElementalGi::Palette{ 0xFF8080, 0x102040, 0x123456 };
                const auto shop = NeiSpellGi::Sample(profile, frame, camera, &tinted, true);
                assert(shop.energy.vertices[0].rgb != spell.energy.vertices[0].rgb);
                CheckMesh(shop.energy, true);
            }
            for (const auto kind : { Kind::Hylia, Kind::Zonai, Kind::Demise }) {
                const auto core = SampleEnergy(kind, frame, camera);
                CheckMesh(core, true);
                assert(core.count >= 286 * 3);
                if (kind == Kind::Demise) {
                    // Dark centre, independent of pulse. Rim/specular can still be bright.
                    const auto rgb = core.vertices[0].rgb;
                    assert(((rgb >> 16) & 255) < 60 && ((rgb >> 8) & 255) < 60 && (rgb & 255) < 60);
                }
            }
        }
    }
    std::puts("PASS: six volatile cores and three receipt accents, bounds, picker, dark centre, fixed mesh budget");
}
