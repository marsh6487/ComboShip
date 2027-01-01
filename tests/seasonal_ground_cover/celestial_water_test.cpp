#include "fast/FieldSky.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    using namespace Fast;
    FieldWater::CelestialFrame frame;
    FieldWater::Batch sky, water;
    const unsigned flags = 512 | 90;
    water.Begin(flags, 12, 0.f);
    frame.Apply(water);
    assert(water.params.wetness[0] == 0.f);
    for (bool mm : { false, true }) {
        for (bool dx : { false, true }) {
            for (unsigned clock : { 0u, 0x4000u, 0x8000u, 0xc000u }) {
                sky = {};
                FieldSky::Build(sky, FieldSkyHost_Flags(255, 2, mm, 0), 410, clock, 0xFE3399, false, dx, 35, 72);
                frame.Capture(sky.params, 0xFE3399);
                water.Begin(flags, 12, 0.f);
                water.params.wetness[1] = .37f;
                water.params.wetness[2] = 1.f;
                water.params.lightPosition[2][3] = 2.5f;
                water.params.lightColor[2][1] = .7f;
                frame.Apply(water);
                const auto& w = water.params;
                assert(w.wetness[1] == .37f && w.wetness[2] == 1.f);
                assert(w.lightPosition[2][3] == 2.5f && w.lightColor[2][1] == .7f);
                if (clock == 0x8000u) {
                    assert(w.wetness[0] == 0.f && w.lightColor[2][3] == 0.f);
                    continue;
                }
                assert(clock == 0 ? w.wetness[0] == 1.f : w.wetness[0] > 0.f && w.wetness[0] < 1.f);
                assert(w.lightColor[0][3] == (mm ? -1.f : float(0xFE3399)));
                assert(w.lightColor[1][3] == .72f && w.lightColor[2][3] == 20.5f && w.lightColor[3][3] == .35f);
            }
        }
    }
    for (unsigned mode : { 0u, flags | 2048u, flags | unsigned(FIELD_SURFACE_ICE) }) {
        water.Begin(mode, 12, 0.f);
        frame.Apply(water);
        assert(water.params.wetness[0] == 0.f && water.params.lightColor[1][3] == 0.f);
    }
    frame = {};
    water.Begin(flags, 12, 0.f);
    frame.Apply(water);
    assert(water.params.wetness[0] == 0.f);
    std::puts("PASS celestial water frame, clock, MM, RGB, lamps, rain, ice and water quality controls");
}
