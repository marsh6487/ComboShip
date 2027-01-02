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

// Compare replay reuse with a fresh grid through invalidation, truncation,
// reordered geometry, the cache size limit, and fallback to uncached scenes.
static void CoverReplayTest() {
    CoverGrid replay;
    GroundGrid<24, 2, true> reference;
    auto compare = [&]() {
        for (int z = -4; z <= 4; ++z) {
            for (int x = -5; x <= 6; ++x) {
                assert(replay.CoverBands(x, z) == reference.CoverBands(x, z));
                for (float y : { -1.f, 0.f, .25f, 1.f, 6.f }) {
                    V p{ x + .1f, y, z + .1f };
                    assert(replay.NearHeight(p, .22f) == reference.NearHeight(p, .22f));
                }
            }
        }
    };
    auto run = [&](V eye, float height, int distance, int count, int change, bool cache) {
        replay.Begin(eye, distance, height, cache);
        reference.Begin(eye, distance, height);
        for (int j = 0; j < count; ++j) {
            int index = j == change ? 5 : j % 6;
            float x = float(index - 3), y = index < 3 ? 0.f : 1.f;
            V a{ x, y, -1 }, b{ x + .8f, y, -1 }, c{ x, y, 2 };
            // Extra degenerate triangles count toward the cap without filling the grid.
            if (j >= 6 && j < count - 1)
                b = a;
            replay.Add(a, b, c);
            reference.Add(a, b, c);
        }
        compare();
    };
    for (bool cache : { true, false, true }) {
        for (int n : { 6, 6, 2, 4, 0, 6, 16384, 16385, 3, 6 }) {
            run({}, 0, 6, n, -1, cache);
            run({}, 0, 6, n, 1, cache);
        }
        run({ -15, 0, 0 }, 0, 6, 6, -1, cache);
        run({ -15, 0, 0 }, 0, 20, 6, -1, cache);
        run({ -15, 0, 0 }, 1, 20, 6, -1, cache);
    }
}

static void CoverRollbackTest() {
    CoverGrid replay;
    GroundGrid<24, 2, true> raw;
    // Use the exact same acceleration origin for band comparisons. Also
    // compare live queries against a fresh grid anchored on the moving player.
    GroundGrid<24, 2, true> moving;
    const CoverKey context{ 0x10037, 0xff00, 1u << 8, 0 };
    float anchor = 0.f;
    auto check = [&](float playerY, bool reuse, int count, int edited, bool saturated) {
        assert(replay.Begin({}, 20, playerY, true, context) == reuse);
        if (!reuse) anchor = playerY;
        raw.Begin({}, 20, anchor);
        moving.Begin({}, 20, playerY);
        for (int i = 0; i < count; ++i) {
            float x = float((i * 13) % 17 - 8);
            float z = float((i * 7) % 13 - 6);
            float y = i == edited ? 6.2f : ((i % 5) - 2) * .31f;
            V a{ x, y, z }, b{ x + 3.f, y, z }, c{ x, y, z + 3.f };
            if (saturated) {
                a = { -30, y, -30 };
                b = { 40, y, -30 };
                c = { -30, y, 40 };
            }
            if (i % 13 == 3) b = a; // no cells appended
            replay.Add(a, b, c);
            raw.Add(a, b, c);
            moving.Add(a, b, c);
        }
        if (saturated && count > 100) assert(raw.EntryCount() == 32768);
        for (int z = -10; z <= 10; ++z) {
            for (int x = -10; x <= 10; ++x) {
                assert(replay.CoverBands(x, z) == raw.CoverBands(x, z));
                for (float y : { -.62f, -.21f, 0.f, .21f, .62f, 6.2f }) {
                    V point{ x + .11f, y, z + .13f };
                    bool hit = replay.NearHeight(point, .22f);
                    assert(hit == raw.NearHeight(point, .22f));
                    assert(hit == moving.NearHeight(point, .22f));
                    assert(!hit || replay.CanCover(replay.CoverBands(x, z), y));
                }
            }
        }
    };
    check(0, false, 1200, -1, false);
    check(.01f, true, 1200, 1198, false);
    check(-.25f, true, 1199, 1198, false);
    check(.25f, true, 1187, -1, false);
    check(.26f, false, 1187, -1, false);
    check(.26f, true, 150, -1, true);
    check(.21f, true, 150, 98, true);
    check(.21f, true, 52, -1, true);
    check(.21f, true, 51, 48, true);
    check(.21f, true, 105, 48, true);
    check(.21f, true, 0, -1, false);
    check(.21f, false, 3, -1, false);
}

static void CoverContextTest() {
    Meadow m;
    CoverGrid grid;
    auto packet = [&](unsigned game, unsigned scene, unsigned rooms, unsigned env, unsigned season, bool hit) {
        m.Command((20u << 16) | game, scene);
        m.Command((14u << 2) | (season << 7), 123);
        for (unsigned i = 1; i <= 5; ++i)
            m.Command(i << 16, 0);
        assert(!m.Command((FIELD_GRASS_CONTEXT << 16) | rooms, env));
        assert(m.active && m.hasCoverContext);
        assert(grid.Begin({}, 14, 0, true, m.coverContext) == hit);
        grid.Add({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 });
        assert(grid.NearHeight({ .1f, 0, .1f }, .1f));
        assert(m.Command(6u << 16, 0));
        assert(!m.hasCoverContext);
    };
    // Same scene number across games, then Great Bay, both Swamps and all five Clock Town districts.
    packet(0, 0x37, 0xff00, 0, 0, false);
    for (unsigned scene : { 0x37u, 0x38u, 0x45u, 0u, 0x6cu, 0x6du, 0x6eu, 0x6fu, 0x70u }) {
        packet(1, scene, 0xff00, 0, 0, false);
        packet(1, scene, 0xff00, 0, 0, true);
        packet(1, scene, 0xff01, 0, 0, false);
        packet(1, scene, 1, 0, 0, false);
        packet(1, scene, 1, 0, 3, false);
        for (unsigned bit : { 0u, 8u, 16u, 17u, 18u, 19u, 20u, 21u, 22u }) {
            packet(1, scene, 1, 1u << bit, 3, false);
            packet(1, scene, 1, 1u << bit, 3, true);
            packet(1, scene, 1, 0, 3, false);
        }
        packet(1, scene, 0xff00, 0, 0, false);
    }
    assert(!m.Command(FIELD_GRASS_CONTEXT << 16, 0) && !m.hasCoverContext);
    m.Command(0, 1);
    for (unsigned i = 1; i <= 5; ++i)
        m.Command(i << 16, 0);
    assert(!m.Command(FIELD_GRASS_CONTEXT << 16, 0) && !m.hasCoverContext);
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

static void ForestTest() {
    // The optional height list is a broad phase only. It must resolve
    // identical paving for a bridge, its ground and a player jumping past it.
    DistantGround all;
    GroundGrid<24, 2, true> split;
    all.Begin({}, 14);
    split.Begin({}, 14, 1.f);
    for (float y : { -2.f, .28f, .7f, 1.f, 1.33f, 1.53f, 2.f, 4.f }) {
        V a{ -1.f, y, -2.f }, b{ 4.f, y + .18f, 1.f }, c{ -1.f, y - .3f, 4.f };
        all.Add(a, b, c);
        split.Add(a, b, c);
    }
    for (int j = -45; j < 88; ++j)
        for (int i = 0; i < 41; ++i) {
            V p{ .11f * i, .05f * j, 1.f };
            assert(all.NearHeight(p, .22f) == split.NearHeight(p, .22f));
        }
    for (bool mm : { false, true }) {
        Meadow g;
        auto start = [&](bool enabled) {
            g.Command((20u << 16) | unsigned(mm), mm ? 100 : 85);
            g.Command(2u | (14u << 2), 100);
            for (unsigned i = 1; i <= 4; ++i)
                g.Command(i << 16, 0);
            g.Command((5u << 16) | 170u | (enabled ? FIELD_GRASS_LIVING_FOREST : 0u), 0);
            assert(g.settings.livingForest == enabled && g.IsMM() == mm);
            assert(std::abs(g.settings.light - 170.f / 205.f) < .0001f);
            g.AddGround({ -12, 0, -12 }, { 12, 0, -12 }, { 12, 0, 12 });
            g.AddGround({ -12, 0, -12 }, { 12, 0, 12 }, { -12, 0, 12 });
            assert(g.Command(6u << 16, 0));
        };
        const Camera camera{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, 1.02f, .58f };
        auto draw = [&](float t, V player) {
            Sample s{};
            s.eye = { 0.f, 1.65f, 0.f };
            s.player = player;
            s.feet[0] = s.feet[1] = player;
            int n = 0;
            double sum = 0;
            auto emit = [&](Vertex a, Vertex b, Vertex c) {
                for (V v : { a.p, b.p, c.p }) {
                    assert(std::isfinite(Sq(v)) && v.y > -.18f);
                    sum += v.x * .35 + v.y * .56 + v.z * .44;
                }
                ++n;
            };
            const int count = g.DrawForest(camera, s, t, 1.f, emit);
            assert(n == count && n <= g.NearBudget() / 10);
            return sum;
        };
        start(false);
        assert(draw(0, {}) == 0.);
        start(true);
        for (int season = 0; season < 4; ++season) {
            g.settings.season = season;
            double baseline = draw(.42f, {});
            assert(baseline != 0. && draw(.42f, {}) == baseline);
            assert(draw(.73f, {}) != baseline);
        }
        g.settings.season = 0;
        const double baseline = draw(.42f, {});
        bool touched = false;
        for (int z = 1; z < 9 && !touched; ++z)
            for (int x = -5; x < 6 && !touched; ++x)
                touched = draw(.42f, { x + .5f, 0, z + .5f }) != baseline;
        assert(touched);
        g.AddKokiriRoad({ -12, .01f, -12 }, { 12, .01f, -12 }, { 12, .01f, 12 });
        g.AddKokiriRoad({ -12, .01f, -12 }, { 12, .01f, 12 }, { -12, .01f, 12 });
        assert(draw(.42f, {}) == 0.);
        start(false);
        assert(draw(.42f, {}) == 0.);
    }
    std::puts("PASS Living Forest in both packet families, height mask, seasonal wind, contact, road and budget");
}

// Even if an entire floor/platform is submitted as turf, trees belong only
// to the reviewed planting pockets. Test the actual mesh emitter, including
// seasonal branch sway, rather than just querying the placement table.
static void ForestPlacementTest() {
    assert(ProceduralForestTrees(0x55u) && ProceduralForestTrees(0x10040u));
    for (unsigned scene : { 0x5bu, 0x56u, 0x10064u, 0x64u, 0x1005bu, 0x1bu })
        assert(!ProceduralForestTrees(scene));

    const Camera camera{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, 1.02f, .58f };
    auto render = [&](unsigned scene, V root, float extent, float heightOffset, bool paving, int season, float time,
                      float maxReach, float pavingOffset = 0.f) {
        Meadow g;
        g.scene = scene;
        g.settings.livingForest = true;
        g.settings.season = season;
        g.settings.distance = 14;
        Sample sample{};
        sample.eye = root + V{ 0, 1.65f, -3.f };
        sample.player = sample.feet[0] = sample.feet[1] = root;
        g.input = sample;
        g.BeginGround(sample.eye);
        V a = root + V{ -extent, heightOffset, -extent };
        V b = root + V{ extent, heightOffset, -extent };
        V c = root + V{ extent, heightOffset, extent };
        V d = root + V{ -extent, heightOffset, extent };
        g.AddGround(a, b, c);
        g.AddGround(a, c, d);
        if (paving) {
            const V raise{ 0, pavingOffset, 0 };
            g.AddKokiriRoad(a + raise, b + raise, c + raise);
            g.AddKokiriRoad(a + raise, c + raise, d + raise);
        }
        int count = 0;
        auto emit = [&](Vertex a, Vertex b, Vertex c) {
            // Winter has no ferns. Every emitted tree triangle must remain
            // inside its pocket, even when brushed by the player.
            if (season == 2 && maxReach > 0) {
                for (V v : { a.p, b.p, c.p }) {
                    assert(Square(v.x - root.x) + Square(v.z - root.z) <= Square(maxReach));
                }
            }
            ++count;
        };
        assert(g.DrawForest(camera, sample, time, 1.f, emit) == count);
        return count;
    };
    auto verifySites = [&](unsigned scene, const auto& sites) {
        for (const auto& site : sites) {
            const V root{ site.x / 60.f, site.y / 60.f, site.z / 60.f };
            const int ix = int(std::floor(root.x)), iz = int(std::floor(root.z));
            assert(ForestTreeAt(scene, ix, iz) == &site);
            assert(!ForestTreeAt(scene ^ 0x10000u, ix, iz));
            const float reach = ForestTreeCrownReach * site.scale;
            // The whole crown fits natural turf (including its wind sway).
            for (float time : { 0.f, .4f, 1.f, 4.f, 10.f })
                assert(render(scene, root, reach + .1f, 0, false, 2, time, reach) == 32);
            // A raised floor/replacement asset, paving, or narrow unsupported
            // bank must not move the tree or permit an overhanging sapling.
            assert(render(scene, root, reach + .1f, .5f, false, 2, 0, 0) == 0);
            assert(render(scene, root, reach + .1f, 0, true, 2, 0, 0) == 0);
            assert(render(scene, root, reach + .1f, 0, true, 2, 0, 0, .5f) == 0);
            assert(render(scene, root, reach * .5f, 0, false, 2, 0, 0) == 0);
            assert(render(scene, root, reach + .1f, 0, false, 0, 0, 0) > 32);
        }
    };
    verifySites(0x5bu, lostWoodsTrees);
    verifySites(0x56u, sacredMeadowTrees);
    verifySites(0x10064u, mysteryWoodsTrees);

    // Lost Woods room centres/crossing, the raised Sacred Forest Meadow
    // medallion/Minuet platform and MM Woods of Mystery centres stay clear,
    // even under a broad grass-only render receiver with no paving.
    assert(render(0x5bu, { 0, 0, 0 }, .90f, 0, false, 2, 0, 0) == 0);
    assert(render(0x5bu, { -1000.f / 60.f, 0, 0 }, 2.f, 0, false, 2, 0, 0) == 0);
    assert(render(0x56u, { 0, 8, -3000.f / 60.f }, 2.f, 0, false, 2, 0, 0) == 0);
    assert(render(0x10064u, { 0, 0, 0 }, .90f, 0, false, 2, 0, 0) == 0);
    std::puts("PASS Living Forest peripheral planting, no central/altar trees, and safe support/height");
}

static void CoverHeightTest() {
    GroundGrid<24, 2, true> cover;
    // Include both signs at grid seams, edge hits on adjacent tiles,
    // heights outside the mask's central range and a clean frame reset.
    for (int ix : { -3, -2, 0, 1 }) {
        for (float y : { -17.f, -2.25f, 0.f, 2.25f, 22.f }) {
            cover.Begin({}, 14);
            assert(cover.CoverBands(ix, 0) == 0);
            cover.Add({ ix + 1.1f, y, 0 }, { ix + 1.9f, y, 0 }, { ix + 1.1f, y, 1 });
            const auto bands = cover.CoverBands(ix, 0);
            assert(cover.CanCover(bands, y - .65f) && cover.CanCover(bands, y + .65f));
            assert(cover.NearHeight({ ix + 1.2f, y - .21f, .1f }, .22f));
            assert(!cover.NearHeight({ ix + 1.2f, y + .25f, .1f }, .22f));
            assert(!cover.NearHeight({ ix + .7f, y, .1f }, .22f));
            if (std::abs(y) >= 2.f)
                assert(!cover.CanCover(bands, 0.f));
        }
    }
    std::puts("PASS paving mask, cross-tile edges, stacked levels and frame reset");
}

// A hot cache must produce the same ordered bytes as a fresh cache after
// camera motion, terrain edits, tile aliasing and setting changes.
static void PlantReplayTest() {
    Meadow hot;
    const Camera camera{ { 1, 0, 0 }, { 0, .98f, .2f }, { 0, -.2f, .98f }, .94f, .57f };
    using Tri = std::array<Vertex, 3>;
    static_assert(sizeof(Tri) == 18 * sizeof(float));
    std::vector<Tri> cached, fresh;
    for (int tick = 0; tick < 24; ++tick) {
        Meadow cold;
        const float x = tick % 6 == 4 ? 32.f : 0.f;
        const float y = tick % 3 == 2 ? .17f : 0.f;
        hot.settings = { 1 + (tick / 3) % 3, 12, tick / 6, tick % 6 == 5, .8f + .01f * tick, tick % 3 };
        hot.input.tick = tick;
        hot.input.eye = { x, 1.2f, -.4f };
        hot.input.player = { x + .12f * (tick % 3), 0, 1 };
        hot.input.feet[0] = hot.input.feet[1] = hot.input.player;
        hot.trail.Push(hot.input);
        cold.settings = hot.settings;
        cold.input = hot.input;
        cold.trail = hot.trail;
        for (Meadow* m : { &hot, &cold }) {
            m->BeginGround(m->input.eye);
            const V a{ x - 9, 0, 0 }, b{ x + 9, 0, 0 }, c{ x + 9, y, 14 }, d{ x - 9, 0, 14 };
            m->AddGround(a, b, c);
            m->AddGround(a, c, d);
            if (tick % 3 == 1) m->AddGround({ x - 3, .1f, 2 }, { x, .2f, 4 }, { x + 3, .1f, 2 });
            if (tick & 1) m->AddKokiriRoad({ x - 1, 0, 1 }, { x + 1, 0, 1 }, { x, 0, 6 });
        }
        for (float f : { .33333334f, .6666667f, 1.f }) {
            auto draw = [&](Meadow& m, std::vector<Tri>& out) {
                out.clear();
                const int count = m.Draw(camera, f, [&](Vertex a, Vertex b, Vertex c) { out.push_back({ a, b, c }); });
                assert(count > 0 && size_t(count) == out.size());
            };
            draw(hot, cached);
            draw(cold, fresh);
            assert(fresh.size() == cached.size());
            assert(std::memcmp(cached.data(), fresh.data(), cached.size() * sizeof(Tri)) == 0);
        }
    }
    std::puts("PASS plant cache replay, edits, tile aliases, seasons, density, pause and fractional poses");
}

int main() {
    PlantReplayTest();
    CoverHeightTest();
    ForestTest();
    ForestPlacementTest();
    CoverReplayTest();
    CoverRollbackTest();
    CoverContextTest();
    KokiriRoadTest();
    for (const char* name : {"scene_texture_06/scene_texture_06_Tex_001C60",
                             "scene_texture_06/scene_texture_06_Tex_002460",
                             "scene_texture_06/scene_texture_06_Tex_004460",
                             "scene_texture_06/scene_texture_06_Tex_004C60",
                             "scene_texture_08/scene_texture_08_Tex_001000",
                             "scene_texture_08/scene_texture_08_Tex_004800"}) {
        const auto path = std::string("misc/") + name;
        assert(IsGround(path, true) && IsGround("__OTR__@mm:alt/" + path, true));
        assert(!IsGround(path, false) && !IsGroundCover(path, true));
    }
    assert(MMSharedCanopyTile("__OTR__@mm:alt/misc/scene_texture_06/scene_texture_06_Tex_002460"));
    assert(!MMSharedCanopyTile("misc/scene_texture_06/scene_texture_06_Tex_004460"));
    struct WorldVertex { float wx, wy, wz; };
    const WorldVertex a{0,0,0}, b{0,0,10}, c{10,0,0};
    assert(UpwardGround(a,b,c) && !UpwardGround(a,c,b));
    for (const char* suffix : {"000000", "000800", "003000", "003400", "004000"}) {
        const auto path = std::string("misc/scene_texture_08/scene_texture_08_Tex_") + suffix;
        assert(!IsGround(path, true) && IsGroundCover(path, true));
    }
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
