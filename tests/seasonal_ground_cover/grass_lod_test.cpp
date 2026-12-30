// Standalone CPU fixture for FieldGrass LOD:
// c++ -std=c++20 -O2 -Ilibultraship/include tests/seasonal_ground_cover/grass_lod_test.cpp -o /tmp/grass-lod-test
#include "fast/FieldGrass.h"

#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

using namespace Fast::FieldGrass;

struct Result {
    unsigned triangles = 0;
    unsigned closeTriangles = 0;
    unsigned coveredTiles = 0;
    unsigned aheadTriangles = 0;
    double checksum = 0;
};

static Result DrawField(int tier, int season, int distant, bool near, bool mm = false) {
    Meadow g;
    g.scene = mm ? 0x10049 : 73;
    g.settings = { tier, near ? 6 : 20, season, false, 1.f, distant };
    g.input.eye = { 0, near ? .65f : 1.8f, -.5f };
    g.input.player = { 0, 0, 1 };
    g.input.feet[0] = { 0, 0, 1 };
    g.input.feet[1] = { .1f, 0, 1 };
    g.BeginGround(g.input.eye);
    for (int x = near ? -2 : -40; x < (near ? 2 : 40); x += 4) {
        for (int z = near ? 0 : -40; z < (near ? 4 : 40); z += 4) {
            V a{ float(x), 0, float(z) }, b{ float(x + 4), 0, float(z) };
            V c{ float(x + 4), 0, float(z + 4) }, d{ float(x), 0, float(z + 4) };
            g.AddGround(a, b, c);
            g.AddGround(a, c, d);
        }
    }
    for (unsigned k = 0; k < 34; ++k) {
        g.input.tick = k;
        g.trail.Push(g.input);
    }
    Camera camera{ { 1, 0, 0 }, { 0, .98387f, .17889f }, { 0, -.17889f, .98387f }, .93f, .52f };
    Result result;
    std::array<bool, 1200> hit{};
    int reported = g.Draw(camera, 1.f, [&](Vertex a, Vertex b, Vertex c) {
        ++result.triangles;
        const auto finite = [](V v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
        assert(finite(a.p) && finite(b.p) && finite(c.p) && finite(a.color) && finite(b.color) && finite(c.color));
        const V p = (a.p + b.p + c.p) * (1.f / 3.f);
        const int x = int(std::floor(p.x)) + 20;
        const int z = int(std::floor(p.z)) + 20;
        if (x >= 0 && x < 40 && z >= 0 && z < 30)
            hit[z * 40 + x] = true;
        result.closeTriangles += Sq(p - g.input.eye) < 4.f;
        result.aheadTriangles += p.z>9.f && p.z<15.f && std::abs(p.x)<3.f;
        result.checksum += a.p.x * .1 + b.p.z * .2 + c.color.y;
    });
    assert(unsigned(reported) == result.triangles);
    assert(reported <= g.Budget());
    for (bool b : hit)
        result.coveredTiles += b;
    return result;
}

static void KokiriRoadTest() {
    assert(IsKokiriRoad("__OTR__@oot:alt/scenes/shared/spot04_scene/s04_01_road_01r_5400"));
    assert(!IsKokiriRoad("@mm:scenes/shared/spot04_scene/s04_01_road_01r_5400"));
    for (const char* name : {"spot04_sceneTex_00F218", "spot04_room_0Tex_019290",
                             "spot04_room_0Tex_019A90", "spot04_room_1Tex_007D78"}) {
        const auto path=std::string("scenes/shared/spot04_scene/")+name;
        assert(IsKokiriRoad(path) && IsKokiriRoad("__OTR__@oot:alt/"+path));
        assert(!IsKokiriRoad("@mm:"+path) && !IsGround(path));
    }
    assert(!IsKokiriRoad("scenes/shared/spot04_scene/spot04_sceneTex_00FA18"));
    // OPA collects turf, then suspends until the translucent room draws.
    Meadow split;
    split.Command(20u<<16,85);
    split.Command(0,1);
    for (unsigned i=1;i<=4;++i) split.Command(i<<16,0);
    split.Command((5u<<16)|205,0);
    assert(split.active && !split.roadOnly);
    split.AddGround({-2,0,0},{2,0,0},{0,0,2});
    assert(!split.Command(FIELD_GRASS_WAIT_ROAD<<16,0));
    assert(!split.active && split.waitingForRoad);
    assert(!split.RoadReceiver(true,true,false,false,false));
    assert(!split.Command(FIELD_GRASS_ROAD_BEGIN<<16,0));
    assert(split.active && split.roadOnly && !split.waitingForRoad);
    assert(split.RoadReceiver(true,true,false,false,false));
    assert(!split.RoadReceiver(true,false,false,false,false));
    assert(!split.RoadReceiver(false,true,false,false,false));
    assert(!split.RoadReceiver(true,true,true,false,false));
    assert(!split.RoadReceiver(true,true,false,true,false));
    assert(!split.RoadReceiver(true,true,false,false,true));
    split.AddKokiriRoad({-2,.01f,0},{2,.01f,0},{0,.01f,2});
    assert(split.KokiriRoadExcluded({0,0,1}));
    assert(split.Command(FIELD_GRASS_ROAD_END<<16,0));
    assert(!split.active && !split.waitingForRoad && !split.roadOnly);
    assert(!split.Command(FIELD_GRASS_ROAD_END<<16,0));
    assert(!split.Command(FIELD_GRASS_ROAD_BEGIN<<16,0));
    assert(!split.active);
    // Malformed or interrupted packets cannot carry the deferred scope.
    split.Command(20u<<16,85);
    split.Command(0,2);
    for (unsigned i=1;i<=4;++i) split.Command(i<<16,0);
    split.Command((5u<<16)|205,0);
    split.Command(FIELD_GRASS_WAIT_ROAD<<16,0);
    split.ResetScope();
    assert(!split.Command(FIELD_GRASS_ROAD_BEGIN<<16,0) && !split.active);
    std::puts("PASS Kokiri actual dirt-decal identities, depth-compare-only receiver and OPA/XLU lifecycle");
    assert(!IsKokiriRoad("scenes/shared/spot04_scene/s04_yuka_01r_46800"));
    assert(!IsGround("scenes/shared/spot04_scene/s04_01_road_01r_5400"));
    assert(IsGround("scenes/shared/spot04_scene/s04_yuka_01r_46800"));
    for (int season : {0,1,2,3}) {
        Meadow g;
        g.settings = {3,20,season,false,1.f,2};
        g.input.eye={0,1.8f,-1};
        g.input.player={0,0,0};
        g.BeginGround(g.input.eye);
        g.AddGround({-10,0,0},{10,0,0},{10,0,30});
        g.AddGround({-10,0,0},{10,0,30},{-10,0,30});
        // The road covers still-eligible underlying grass. Equal-height and
        // a slight authored offset are both valid no-growth receivers.
        g.AddKokiriRoad({-2,.01f,0},{2,.01f,0},{2,.01f,30});
        g.AddKokiriRoad({-2,.01f,0},{2,.01f,30},{-2,.01f,30});
        assert(g.KokiriRoadExcluded({0,0,10}));
        assert(!g.KokiriRoadExcluded({4,0,10}));
        assert(!g.KokiriRoadExcluded({0,2,10}));
        g.trail.Push(g.input);
        Camera camera{{1,0,0},{0,.98387f,.17889f},{0,-.17889f,.98387f},.93f,.52f};
        int emitted=0, left=0, right=0;
        g.Draw(camera,1.f,[&](Vertex a,Vertex b,Vertex c) {
            for (auto v : {a,b,c}) {
                // Check road interior, allowing vegetation to lean naturally
                // over the outermost edge above its eligible ground.
                assert(std::abs(v.p.x) >= 1.55f);
                left += v.p.x < -2.f;
                right += v.p.x > 2.f;
            }
            ++emitted;
        });
        assert(emitted>0 && left>0 && right>0);
        g.BeginGround(g.input.eye);
        assert(!g.KokiriRoadExcluded({0,0,10}));
    }
    std::puts("PASS Kokiri authored road mask: four seasons, near and distant, turf retained, height separation and reset");
}

int main() {
    KokiriRoadTest();
    assert(IsGroundCover("scenes/shared/spot00_scene/stone_paver",false));
    assert(IsGroundCover("@mm:scenes/nonmq/Z2_F01/Z2_F01Tex_ABCDEFG",true));
    assert(!IsGroundCover("@oot:scenes/shared/spot00_scene/s00_yuka_04_85D00",false));
    assert(!IsGroundCover("objects/object_foo/stone",false));
    assert(!IsGroundCover("@mm:scenes/nonmq/Z2_F01/Z2_F01Tex_00A540",true));
    using LOD = Meadow::BloomLOD;
    assert(Meadow::FlowerLOD(2.f, 9.f) == LOD::Detailed);
    assert(Meadow::FlowerLOD(6.f, .5f) == LOD::Detailed);
    assert(Meadow::FlowerLOD(4.f, 9.f) == LOD::Medium);
    assert(Meadow::FlowerLOD(7.f, 9.f) == LOD::Distant);
    assert(Meadow::FlowerTriangles(LOD::Detailed) == 40);
    assert(Meadow::FlowerTriangles(LOD::Medium) == 14);
    assert(Meadow::FlowerTriangles(LOD::Distant) == 8);
    for (int blade = 0; blade < 7; ++blade)
        assert(Meadow::BladeCoverage(7, blade, 0.f, 42) == 1.f);
    for (int blade = 0; blade < 3; ++blade)
        assert(Meadow::BladeCoverage(7, blade, 1.f, 42) == 1.f);
    for (int blade = 3; blade < 7; ++blade)
        assert(Meadow::BladeCoverage(7, blade, 1.f, 42) == 0.f);

    // Broad flat-field source fixture on the max user radius. Prior density-3
    // outputs were 26,083/26,433 near tris, summer/spring, and 29,236/29,586
    // with light distant cover. The old near tile coverage was 133/127.
    const Result summer = DrawField(3, 0, 0, false);
    const Result spring = DrawField(3, 3, 0, false);
    const Result springDistant = DrawField(3, 3, 1, false);
    std::printf("Forward corridor: %u summer, %u spring, %u spring+far triangles\n",summer.aheadTriangles,spring.aheadTriangles,springDistant.aheadTriangles);
    // Previous candidate forward counts: 328 summer, 147 spring,
    // 172 spring with distant cover, on this exact camera and fixture.
    assert(summer.aheadTriangles >= 600 && spring.aheadTriangles >= 320);
    assert(springDistant.aheadTriangles >= 420);
    assert(summer.triangles < 23500 && summer.coveredTiles >= 125);
    assert(spring.triangles < 15500 && spring.coveredTiles >= 120);
    assert(springDistant.triangles > spring.triangles && springDistant.triangles < 19500);
    const Result mmSpring = DrawField(3, 3, 1, false, true);
    assert(mmSpring.triangles == springDistant.triangles && mmSpring.checksum == springDistant.checksum);
    const Result repeat = DrawField(3, 3, 1, false);
    assert(repeat.triangles == springDistant.triangles && repeat.checksum == springDistant.checksum);

    // Camera lowered to the foreground. Preserve the prior game's highest
    // detail triangle population within 2 local units (120 game units) of eye.
    // Allow a small floating-point boundary difference across compilers.
    const Result closeSummer = DrawField(3, 0, 0, true);
    const Result closeSpring = DrawField(3, 3, 0, true);
    assert(std::abs(int(closeSummer.closeTriangles) - 8813) <= 10);
    assert(std::abs(int(closeSpring.closeTriangles) - 11135) <= 10);

    std::printf("field grass LOD: summer %u near tris (%u tiles); spring %u near tris (%u tiles); "
                "spring + light far %u tris (%u tiles). Foreground %u/%u summer/spring unchanged.\n",
                summer.triangles, summer.coveredTiles, spring.triangles, spring.coveredTiles,
                springDistant.triangles, springDistant.coveredTiles, closeSummer.closeTriangles,
                closeSpring.closeTriangles);
}
