#include "fast/FieldWetness.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

using namespace Fast;
struct Native {
    float wx, wy, wz;
};
static Native P(float x, float y, float z) {
    return { x * 60.f, z * 60.f, -y * 60.f };
}
static void Roof(FieldRain::Eaves& e, bool flip = false, bool dx = false) {
    const FieldWater::ReceiverScissor area{ 0, 0, 960, 540 };
    const auto a = P(-3.6f, -2.25f, 3.12f), b = P(3.6f, -2.25f, 3.12f), c = P(3.6f, 0.f, 4.75f),
               d = P(-3.6f, 0.f, 4.75f);
    e.Add(a, b, c, area, flip, dx);
    e.Add(a, c, d, area, flip, dx);
}
// Use native MM scene namespaces, but deliberately offset-style fixture
// texture names: scene assets are often numeric, not named "wall" or "roof".
// Verify the actual capture gate, slope routing, independent options and
// replay scissor ranges, including roofs well above the player.
static void ClockTownBuildings() {
    struct V {
        float x, y, z, w, wx, wy, wz;
    };
    auto point = [](float x, float y, float z) { return V{ x, y, z, 1.f, 60.f * x, 60.f * z, -60.f * y }; };
    const auto a = point(0, 0, 0), b = point(2, 0, 0), c = point(0, 0, 3), floor = point(0, 2, 0);
    const auto ra = point(0, 2, 3), rb = point(2, 2, 3), rc = point(0, 4, 4);
    const FieldWater::ReceiverScissor wallScissor{ 0, 0, 1920, 1080 }, roofScissor{ 37, 61, 1846, 958 };
    for (std::string_view district : { "Z2_TOWN", "Z2_ICHIBA", "Z2_BACKTOWN", "Z2_CLOCKTOWER", "Z2_ALLEY" }) {
        for (std::string_view directory : { "scenes/", "alt/scenes/nonmq/", "scenes/nonmq/" }) {
            std::string path =
                "@mm:" + std::string(directory) + std::string(district) + "/" + std::string(district) + "Tex_fixture";
            const unsigned material = FieldWetness::Material(path, 1);
            assert(material == 2);
            auto cap = FieldWetness::Capture{};
            cap.Begin(0xffff, 1);
            cap.Floor(1 | FIELD_WET_EXPLICIT | FIELD_WET_BUILDINGS, 0);
            cap.hasCamera = true;
            cap.batch.params.eyeTime[1] = -8.f;
            cap.batch.params.eyeTime[2] = 6.f;
            assert(cap.Eligible(a, b, c, material));
            FieldWetness::Capture::Receiver roof;
            assert(cap.Eligible(ra, rb, rc, material, &roof));
            assert(roof.kind == FieldWetness::RoofFilm && roof.normal[3] > 0.f);
            assert(!cap.Eligible(a, b, floor, material));
            cap.Add(a, b, c, material, false, false, wallScissor);
            cap.Add(ra, rb, rc, material, false, false, roofScissor, &roof);
            assert(cap.batch.vertices.empty() && cap.buildings.vertices.size() == 6);
            assert(cap.eaves.edges.size() == 3);
            cap.End();
            assert(cap.Ready() && cap.batch.vertices.size() == 6);
            assert(cap.batch.vertices[0].material == FieldWetness::WallFilm);
            assert(cap.batch.vertices[3].material == FieldWetness::RoofFilm);
            assert(cap.batch.receiverRanges.size() == 2);
            assert(cap.batch.receiverRanges[0].scissor == wallScissor);
            assert(cap.batch.receiverRanges[1].scissor == roofScissor);
            cap.Begin(0xffff, 1);
            cap.Floor(1 | FIELD_WET_EXPLICIT | FIELD_WET_GROUND, 0);
            cap.hasCamera = true;
            assert(!cap.Eligible(a, b, c, material) && !cap.Eligible(ra, rb, rc, material));
            assert(cap.Eligible(a, b, floor, material));
        }
        std::printf(
            "PASS Clock Town %.*s: independent wall/roof capture, no floor puddles, native range preservation\n",
            int(district.size()), district.data());
    }
    assert(!FieldWetness::Material("@mm:scenes/nonmq/Z2_INSIDETOWER/stone_wall", 1));
    assert(!FieldWetness::Material("@mm:objects/object_door/wood_wall", 1));
    assert(!FieldWetness::Material("@mm:scenes/Z2_TOWN/skybox", 1));
    assert(!FieldWetness::Material("@oot:scenes/Z2_TOWN/stone_wall", 1));
}
// Real scene namespaces; numeric suffixes are deliberate fixture identities.
static void ExpandedBuildings() {
  struct V {
    float x, y, z, w, wx, wy, wz;
  };
  auto point = [](float x, float y, float z) {
    return V{x, y, z, 1.f, 60.f * x, 60.f * z, -60.f * y};
  };
  const auto a = point(0, 0, 0), b = point(2, 0, 0), c = point(0, 0, 3),
             floor = point(0, 2, 0);
  const auto ra = point(0, 2, 3), rb = point(2, 2, 3), rc = point(0, 4, 4);
  const FieldWater::ReceiverScissor scissor{0, 0, 1920, 1080};
  const std::pair<const char *, unsigned> scenes[] = {
      {"@oot:scenes/shared/spot12_scene/spot12Tex_fixture", 0},
      {"@oot:scenes/shared/spot16_scene/spot16Tex_fixture", 0},
      {"@oot:scenes/shared/spot11_scene/spot11Tex_fixture", 0},
      {"@mm:scenes/nonmq/Z2_KAIZOKU/Z2_KAIZOKUTex_fixture", 2},
      {"@mm:scenes/nonmq/Z2_CASTLE/Z2_CASTLETex_fixture", 2},
      {"@mm:scenes/nonmq/Z2_OKUJOU/Z2_OKUJOUTex_fixture", 2},
  };
  for (auto [path, mode] : scenes) {
    auto cap = FieldWetness::Capture{};
    cap.Begin(0xffff, 1);
    cap.Floor(mode | FIELD_WET_EXPLICIT | FIELD_WET_BUILDINGS, 0);
    cap.hasCamera = true;
    cap.batch.params.eyeTime[1] = -8.f;
    cap.batch.params.eyeTime[2] = 6.f;
    const auto material =
        FieldWetness::Material(path, mode, cap.ExtendedBuildings());
    assert(material == FieldWetness::BuildingUnknown);
    assert(FieldWetness::Material(path, mode) == 0);
    assert(cap.MaterialFamily() == mode + 9);
    assert(!cap.Eligible(a, b, floor, material));
    assert(cap.Eligible(a, b, c, material) &&
           cap.Eligible(ra, rb, rc, material));
    FieldWetness::Capture::Receiver face;
    assert(cap.Eligible(a,b,c,material,&face) && face.kind==FieldWetness::WallFilm);
    cap.Add(a,b,c,material,false,false,scissor,&face);
    assert(cap.Eligible(ra,rb,rc,material,&face) && face.kind==FieldWetness::RoofFilm);
    cap.Add(ra,rb,rc,material,false,false,scissor,&face);
    assert(!cap.Eligible(a,a,a,material,&face) && !face.kind);
    assert(cap.eaves.edges.size() == 3 && cap.buildings.vertices.size() == 6 &&
           cap.batch.vertices.empty());
    cap.End();
    assert(cap.Ready() && cap.batch.vertices.size() == 6);
    assert(cap.batch.vertices[0].material == FieldWetness::WallFilm);
    assert(cap.batch.vertices[3].material == FieldWetness::RoofFilm);
    cap.Begin(0xffff, 1);
    cap.Floor(mode | FIELD_WET_EXPLICIT | FIELD_WET_GROUND, 0);
    assert(cap.MaterialFamily() == mode + 17 && cap.ExposedGround() &&
           !cap.Eligible(a, b, c, material));
    const auto exposed = FieldWetness::Material(
        path, mode, cap.ExtendedBuildings(), cap.ExposedGround());
    assert(exposed == FieldWetness::OutdoorUnknown);
    assert(cap.ExteriorReceiver(a, b, floor, exposed) == 3);
    assert(cap.Eligible(a, b, floor, exposed));
    assert(!cap.Eligible(a, b, c, exposed));
    assert(!cap.Eligible(ra, rb, rc, exposed));
    std::printf("PASS expanded exterior %s: wall, roof, eave, ground/toggle "
                "isolation\n",
                path);
  }
  assert(FieldWetness::Material("@mm:scenes/nonmq/Z2_CASTLE/stone_floor", 2,
                                false, true) == 2);
  assert(FieldWetness::Material("@mm:scenes/Z2_KAIZOKU/texture_road", 2, false,
                                true) == 3);
  assert(FieldWetness::Material("@oot:scenes/shared/ganon_tou_scene/yuka", 0,
                                false, true) == 2);
  for (auto name : {"actors/stone_floor", "wall_water", "skybox", "props/brick",
                    "background", "flower_banner"}) {
    assert(!FieldWetness::Material(
        std::string("@mm:scenes/nonmq/Z2_CASTLE/") + name, 2, false, true));
  }
  assert(!FieldWetness::Material("@mm:objects/obj_castle/stone_floor", 2, true,
                                 true));
  for (std::string_view scene :
       {"market_day_scene", "market_night_scene", "market_alley_scene",
        "market_alley_n_scene", "entra_scene", "entra_n_scene"}) {
    const std::string path =
        "@oot:scenes/shared/" + std::string(scene) + "/hairal_kabe_01_fixture";
    assert(FieldWetness::Material(path, 3, true) == FieldWetness::WallFilm);
  }
  assert(
      !FieldWetness::Material("@mm:objects/object_door/stone_wall", 2, true));
  assert(!FieldWetness::Material(
      "@mm:scenes/nonmq/Z2_KAIZOKU/skybox_background", 2, true));
  assert(FieldWetness::Material(
             "@oot:scenes/shared/spot12_scene/s12_yuka_floor", 0, true) == 2);
  assert(!FieldWetness::Material("@oot:scenes/shared/spot12_scene/stone_wall",
                                 2, true));
  assert(FieldWetness::Material("@mm:scenes/nonmq/Z2_31MISAKI/stone_roof", 6,
                                true) == FieldWetness::RoofFilm);
  assert(FieldWetness::Material("@mm:scenes/nonmq/Z2_31MISAKI/stone_roof", 6,
                                false) == 0);
  puts("PASS six Market wall namespaces, damp outdoor named roof, path "
       "exclusions");
}
static void Emit(const FieldWater::Batch& b) {
    auto count = uint32_t(b.vertices.size());
    std::cout.write(reinterpret_cast<const char*>(&count), sizeof(count));
    std::cout.write(reinterpret_cast<const char*>(b.vertices.data()), count * sizeof(FieldWater::Vertex));
}
int main(int argc, char** argv) {
    FieldWater::Uniforms u{};
    if (argc == 2) {
        // Read the exact fixture camera. Generate the production CPU overlay
        // geometry for every frame; the preview does not draw imitation drops.
        std::cin.read(reinterpret_cast<char*>(&u), sizeof(u));
        FieldRain::Eaves edges;
        Roof(edges);
        for (int i = 0; i < std::atoi(argv[1]); ++i) {
            u.eyeTime[3] = i / 24.f;
            FieldWater::Batch drops;
            edges.Build(u, drops);
            Emit(drops);
            Emit(FieldRain::Lens({ 0, 0, 960, 540 }, u.wetness[1], u.eyeTime[3], false, false));
        }
        return 0;
    }
    ClockTownBuildings();
    ExpandedBuildings();
    auto cap = FieldWetness::Capture{};
    cap.Begin(0xffff, 1);
    cap.Floor(3 | FIELD_WET_EXPLICIT | FIELD_WET_BUILDINGS, 0);
    assert(cap.explicitReceivers && cap.buildingsEnabled && !cap.groundEnabled);
    cap.hasCamera = true;
    const auto ea = P(-3.6f, -2.25f, 3.12f), eb = P(3.6f, -2.25f, 3.12f), ec = P(3.6f, 0.f, 4.75f);
    cap.RecordEave(ea, eb, ec, FieldWetness::RoofFilm, false, false, { 0, 0, 960, 540 });
    assert(cap.eaves.edges.size() == 3);
    assert(FieldWetness::Material("alt/scenes/shared/market_day_scene/hairal_kabe_01_4880", 3) ==
           FieldWetness::WallFilm);
    assert(FieldWetness::Material("alt/scenes/shared/market_day_scene/hairal_yane_01_35100", 3) ==
           FieldWetness::RoofFilm);
    assert(!FieldWetness::Material("objects/object_door/wood", 3));
    assert(FieldWetness::Material("scenes/Z2_ICHIBA/Z2_ICHIBATex_003000", 1) == 2);
    const auto a = P(0, 0, 0), b = P(2, 0, 0), c = P(0, 0, 3), f = P(0, 2, 0);
    assert(!cap.EnabledReceiver(cap.ExteriorReceiver(a, b, f, 2)));
    assert(cap.EnabledReceiver(cap.ExteriorReceiver(a, b, c, 2)));
    assert(cap.ExteriorReceiver(P(0, 0, 3), P(2, 0, 3), P(0, 2, 5), FieldWetness::BuildingUnknown) ==
           FieldWetness::RoofFilm);
    assert(cap.ExteriorReceiver(a, b, f, FieldWetness::BuildingUnknown) == 0);
    cap.groundEnabled = true;
    cap.buildingsEnabled = false;
    assert(cap.EnabledReceiver(cap.ExteriorReceiver(a, b, f, 2)));
    assert(!cap.EnabledReceiver(cap.ExteriorReceiver(a, b, c, 2)));
    u.eyeTime[1] = -10;
    u.eyeTime[2] = 4;
    u.forwardLight[1] = 1;
    u.rightX[0] = u.rightX[3] = u.upY[2] = u.upY[3] = 1;
    u.depthMode[0] = 1.002f;
    u.depthMode[1] = -.2f;
    u.wetness[0] = u.wetness[1] = 1;
    FieldRain::Eaves edges, dxEdges;
    Roof(edges);
    Roof(dxEdges, true, true);
    assert(edges.edges.size() == 6);
    size_t maxDrops = 0, maxLens = 0, pinnedPairs = 0, observedPairs = 0;
    std::vector<std::array<float, 4>> lastBeads;
    int64_t maxCopy = 0;
    for (int i = 0; i < 120; ++i) {
        u.eyeTime[3] = i / 24.f;
        FieldWater::Batch gl, dx;
        edges.Build(u, gl);
        dxEdges.Build(u, dx);
        assert(gl.vertices.size() == dx.vertices.size());
        assert(gl.vertices.size() <= 12 * 6); // only the single distinct low edge
        assert(gl.vertices.size() <= FieldRain::Eaves::MaxDrops * 6);
        maxDrops = std::max(maxDrops, gl.vertices.size() / 6);
        for (size_t j = 0; j < gl.vertices.size(); ++j) {
            // Clip Y and depth conversion exact (x and w invariant).
            auto& v = gl.vertices[j];
            auto& d = dx.vertices[j];
            assert(v.clip[0] == d.clip[0] && v.clip[1] == -d.clip[1] && v.clip[3] == d.clip[3]);
            assert(std::abs(d.clip[2] - .5f * (v.clip[2] + v.clip[3])) < .0001f);
        }
        auto lens = FieldRain::Lens({ 0, 0, 960, 540 }, 1, u.eyeTime[3], false, false);
        auto lensDX = FieldRain::Lens({ 0, 0, 960, 540 }, 1, u.eyeTime[3], true, true);
        assert(lens.vertices.size() <= (FieldRain::LensSites + FieldRain::LensSpecks) * 6);
        assert(lens.vertices.size() == lensDX.vertices.size());
        size_t beads = 0;
        std::vector<std::array<float, 4>> currentBeads;
        for (size_t j = 0; j < lens.vertices.size(); ++j) {
            const auto& v = lens.vertices[j];
            const auto& dxv = lensDX.vertices[j];
            assert(std::abs(v.clip[0]) > .40f && std::abs(v.clip[0]) < 1.f);
            assert(v.clip[0] == dxv.clip[0] && v.clip[1] == -dxv.clip[1] && v.clip[2] == -1.f && dxv.clip[2] == 0.f);
            assert(v.material == dxv.material && v.world[2] >= 0.f && v.world[2] <= 1.f);
            assert(v.material == FieldRain::LensDrop);
            if (j % 6 == 0) {
                ++beads;
                const auto& opposite = lens.vertices[j + 2];
                currentBeads.push_back({ v.clip[0], v.clip[1], opposite.clip[0], opposite.clip[1] });
            }
        }
        assert(beads <= FieldRain::LensSites + FieldRain::LensSpecks);
        // A droplet which is present in consecutive frames holds exactly
        // the same quad, not a rising/falling radius or translated sprite.
        if (!lastBeads.empty()) {
            observedPairs += std::min(currentBeads.size(), lastBeads.size());
            for (const auto& q : currentBeads)
                if (std::find(lastBeads.begin(), lastBeads.end(), q) != lastBeads.end())
                    ++pinnedPairs;
        }
        lastBeads = currentBeads;
        const auto glCopies = FieldWater::LensSnapshotRects(lens, 960, 540, false);
        const auto dxCopies = FieldWater::LensSnapshotRects(lensDX, 960, 540, true);
        assert(glCopies.count == dxCopies.count && glCopies.pixels == dxCopies.pixels);
        for (unsigned j = 0; j < glCopies.count; ++j) {
            const auto& a = glCopies.rects[j];
            const auto& d = dxCopies.rects[j];
            assert(a.x0 == d.x0 && a.x1 == d.x1 && std::abs(a.y0 - d.y0) <= 1 && std::abs(a.y1 - d.y1) <= 1);
            assert(!a.Full(960, 540));
        }
        maxCopy = std::max(maxCopy, glCopies.pixels);
        maxLens = std::max(maxLens, beads);
        assert(FieldRain::Lens({ 0, 0, 960, 540 }, 0, u.eyeTime[3], false, false).vertices.empty());
    }
    assert(maxDrops > 0 && maxLens > 0 && pinnedPairs * 100 > observedPairs * 95 && maxCopy > 0 &&
           maxCopy < 960 * 540 / 10);
    // Validate actual 1080p viewport offsets in both framebuffer origins.
    const FieldWater::ReceiverScissor inset{ 37, 61, 1920, 1080 };
    const auto insetGL = FieldRain::Lens(inset, 1.f, 1.0f, false, false);
    const auto insetDX = FieldRain::Lens(inset, 1.f, 1.0f, true, true);
    const auto gl1080 = FieldWater::LensSnapshotRects(insetGL, 2112, 1220, false);
    const auto dx1080 = FieldWater::LensSnapshotRects(insetDX, 2112, 1220, true);
    assert(gl1080.count > 0 && gl1080.count == dx1080.count);
    for (unsigned i = 0; i < gl1080.count; ++i) {
        const auto& g = gl1080.rects[i];
        const auto& d = dx1080.rects[i];
        assert(g.x0 == d.x0 && g.x1 == d.x1);
        assert(std::abs(d.y0 - g.y0 - 18) <= 1 && std::abs(d.y1 - g.y1 - 18) <= 1);
        assert(g.x0 >= 0 && g.y0 >= 0 && g.x1 <= 2112 && g.y1 <= 1220);
        assert(d.x0 >= 0 && d.y0 >= 0 && d.x1 <= 2112 && d.y1 <= 1220);
    }
    auto invalid = insetGL;
    for (auto& v : invalid.vertices)
        if (v.material == FieldRain::LensDrop)
            v.clip[3] = 0.f;
    assert(FieldWater::LensSnapshotRects(invalid, 2112, 1220, false).count == 0);
    auto fallback = insetGL;
    fallback.params.fog[3] = -1.f;
    assert(FieldWater::LensSnapshotRects(fallback, 2112, 1220, false).count == 0);
    std::printf("PASS 1920x1080 offset GL/DX lens-copy coordinates, invalid/fallback exclusion\n");
    std::printf("PASS bounded lens copies: maximum %lld pixels, no full-screen or depth copy\n", (long long)maxCopy);
    u.wetness[1] = 0;
    FieldWater::Batch dry;
    edges.Build(u, dry);
    assert(dry.vertices.empty());
    std::printf("PASS independent receiver routing, shared-edge rejection, dry exclusion, GL/DX clip parity: %zu eave "
                "drops, %zu lens beads max; %zu/%zu consecutive bead positions identical\n",
                maxDrops, maxLens, pinnedPairs, observedPairs);
}
