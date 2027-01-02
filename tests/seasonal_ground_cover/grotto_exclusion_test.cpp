// Exercise the actual FieldGrass geometry and optional wire packet, with no
// native assets or actor state needed by the renderer.
#include "fast/FieldGrass.h"
#include <cstdlib>
#include <iostream>
using namespace Fast::FieldGrass;

static void Require(bool value, const char* message) {
    if (!value) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

static void Point(Meadow& m, unsigned slot, int x, int y, int z) {
    const uint32_t w0 = (slot << 16) | uint16_t(x);
    const uint32_t w1 = (uint32_t(uint16_t(y)) << 16) | uint16_t(z);
    Require(!m.Command(w0, w1), "point packet never terminates the meadow");
}

static void Begin(Meadow& m, int variant, bool mm, uint32_t tick, bool distant = true) {
    m.Command(20u << 16 | unsigned(mm), 73);
    m.Command(2 | (14 << 2) | (variant << 7), tick);
    Point(m, 1, 0, 60, 120);
    Point(m, 2, 10, 0, 0);
    Point(m, 3, 10, 0, 3);
    Point(m, 4, 5, 0, -3);
    m.Command(5u << 16 | 205, distant ? 1 : 0);
    Require(m.active && m.slot == 6 && m.grottoCount == 0, "new room scope clears all previous exclusions");
}

static float XZSq(V v) {
    return Square(v.x) + Square(v.z);
}

static float Cross(V u, V v) {
    return u.x * v.z - u.z * v.x;
}

// Check intersection of the complete projected triangle, not just vertices.
static bool HitsCircle(V a, V b, V c, V center) {
    const V verts[] = { a - center, b - center, c - center };
    const float r2 = Square(Meadow::GrottoRadius - .002f);
    for (int i = 0; i < 3; ++i) {
        const V p = verts[i], q = verts[(i + 1) % 3], d = q - p;
        const float k = Sat(-(p.x * d.x + p.z * d.z) / std::max(1.e-9f, XZSq(d)));
        if (XZSq(p + d * k) < r2) return true;
    }
    const float area = Cross(verts[1] - verts[0], verts[2] - verts[0]);
    if (std::abs(area) < 1.e-9f) return false;
    const float x = Cross(verts[0], verts[1]), y = Cross(verts[1], verts[2]), z = Cross(verts[2], verts[0]);
    return (x >= 0 && y >= 0 && z >= 0) || (x <= 0 && y <= 0 && z <= 0);
}

struct Counts {
    int total = 0, nearMouth = 0, distantMouth = 0, farFromMouths = 0;
};

static Counts Render(int variant, bool mm, bool holes, bool distantOnly, int hour = 25, float floor = 0.f) {
    Meadow meadow;
    Begin(meadow, variant, mm, hour);
    if (holes) {
        Point(meadow, 21, -30, 0, -20);
        Point(meadow, 21, 120, 0, -960);
    }
    meadow.AddGround({-32, floor, -35}, {32, floor, -35}, {-32, floor, 7});
    meadow.AddGround({32, floor, -35}, {32, floor, 7}, {-32, floor, 7});
    Require(meadow.Command(6u << 16, 0), "field 6 closes the optional mouth sequence normally");
    Require(!meadow.active, "end clears scope");
    const Camera camera{{1,0,0}, {0,1,0}, {0,0,-1}, 1.4f, 1.15f};
    Counts count;
    auto emit = [&](Vertex a, Vertex b, Vertex c) {
        ++count.total;
        const bool hitNear = HitsCircle(a.p,b.p,c.p,{-0.5f,0,-1.f/3.f});
        const bool hitDistant = HitsCircle(a.p,b.p,c.p,{2,0,-16});
        count.nearMouth += hitNear;
        count.distantMouth += hitDistant;
        if (XZSq(a.p-V{-0.5f,0,-1.f/3.f}) > 16.f && XZSq(a.p-V{2,0,-16}) > 16.f) {
            ++count.farFromMouths;
        }
    };
    const int produced = distantOnly
        ? meadow.DrawDistant(camera, meadow.trail.Current(1.f), hour*.05f, emit)
        : meadow.Draw(camera,1.f,emit);
    Require(count.total == produced && produced > 0, "budgets count emitted triangles");
    Require(count.farFromMouths > 20, "ground cover remains outside localized holes");
    return count;
}

int main() {
    Meadow meadow;
    Point(meadow,21,-30,-60,120); // cannot modify inactive or incomplete scope
    Require(meadow.grottoCount == 0, "inactive packet ignored");
    Begin(meadow,0,false,10);
    Point(meadow,21,-30,-60,120);
    Require(meadow.grottoCount == 1 && meadow.GrottoExcluded({-.5f,-1,2}), "signed coordinate decoding");
    Require(!meadow.GrottoExcluded({-.5f,0.1f,2}), "vertically separated terrain is unaffected");
    for (int i = 0; i < 50; ++i) Point(meadow,21,i,0,-i);
    Require(meadow.grottoCount == 32, "bounded mouth list");
    meadow.Command(6u << 16,0);
    Require(meadow.grottoCount == 32, "keep original frame exclusions for its actual draw");
    Point(meadow,21,-1,1,1);
    Begin(meadow,0,true,11);
    Require(meadow.grottoCount == 0, "same coordinate in other game's scene does not leak");
    Point(meadow,21,-30,-60,120);
    meadow.ResetScope();
    Require(!meadow.grottoCount, "renderer frame reset clears transient mouths");

    for (bool mm : {false, true}) {
        for (int variant = 0; variant < 4; ++variant) {
            for (int tick : {25, 39, 93}) {
                const auto original = Render(variant,mm,false,false,tick);
                const auto excluded = Render(variant,mm,true,false,tick);
                Require(original.nearMouth > 0, "baseline has cover crossing the actual mouth");
                Require(excluded.nearMouth == 0 && excluded.distantMouth == 0,
                        "summer, spring flowers, autumn leaves and winter blades never cross the mouth");
                Require(excluded.farFromMouths >= original.farFromMouths,
                        "drawing elsewhere is preserved; only local cover is removed");
            }
        }
        const auto original = Render(0,mm,false,true);
        const auto excluded = Render(0,mm,true,true);
        Require(original.distantMouth > 0 && excluded.distantMouth == 0,
                "separate distance layer also leaves the grotto clear");
        const auto stackedOriginal = Render(0,mm,false,false,25,1.8f);
        const auto stackedExcluded = Render(0,mm,true,false,25,1.8f);
        Require(stackedOriginal.total == stackedExcluded.total &&
                stackedOriginal.nearMouth == stackedExcluded.nearMouth,
                "upper floor keeps exactly its original geometry");
    }
    std::cout << "PASS both games: scoped grotto packets, full seasonal geometry, distant layer and separate floors\n";
}
