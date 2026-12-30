#include "fast/FieldDynamicRain.h"
#include "fast/FieldIceStrata.h"
#include "fast/FieldWaterShader.h"
#include "fast/FieldWetness.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
using namespace Fast;
int main() {
    auto strata = FieldWater::PreviewStrata();
    assert(strata == FieldWater::PreviewStrata() && strata->size == 256 && strata->rg.size() == 131072);
    std::ofstream("strata.bin", std::ios::binary)
        .write(reinterpret_cast<const char*>(strata->rg.data()), strata->rg.size());
    FieldWater::Batch packet;
    packet.active = true;
    packet.Policy(FIELD_CAVERN_SHEETS);
    assert(packet.policy == FIELD_CAVERN_SHEETS);
    packet.shelter.Begin(-3, 1);
    packet.shelter.Column(48, 180);
    packet.shelter.Column(49, 180);
    assert(packet.shelter.origin[0] == -4.5f && packet.shelter.top[48] == 3.f && packet.shelter.top[49] < 0);
    packet.Reset();
    assert(!packet.policy && !packet.shelter.origin[2]);
    struct Point {
        float wx, wy, wz;
    };
    auto flat = [](float y, std::string_view path) {
        return FieldWetness::CavernSheet(Point{ 0, y, 0 }, Point{ 100, y, 0 }, Point{ 0, y, 100 }, path);
    };
    assert(FieldWetness::CavernFloor(Point{ -1305, 280, 722 }, Point{ -1319, 280, 708 }, Point{ -1361, 280, 750 }));
    assert(FieldWetness::CavernFloor(Point{ 473, 172, -785 }, Point{ 501, 172, -624 }, Point{ 611, 172, -642 }));
    assert(FieldWetness::CavernFloor(Point{ 50, -4, -50 }, Point{ 300, -4, -200 }, Point{ 500, -4, -200 }));
    assert(!FieldWetness::CavernFloor(Point{ -1305, 280, 722 }, Point{ -1319, 280, 708 }, Point{ -1361, 80, 750 }));
    const auto atlas = "scenes/nonmq/ice_doukutu_scene/ice_doukutu_cor_room_3_baked_ice";
    const auto sheet = "scenes/nonmq/ice_doukutu_scene/ice_doukutu_room_7Tex_0050E8";
    assert(flat(-4, atlas) && !flat(180, atlas) && flat(280, sheet) && !flat(280, "objects/ice"));
    assert(!FieldWetness::CavernSheet(Point{ 0, 0, 0 }, Point{ 100, 0, 0 }, Point{ 0, 100, 0 }, sheet));
    std::cout << "PASS cavern sheet selection, atlas height, wall exclusion and shelter reset\n";
    FieldRain::WeatherColumns rain;
    rain.Begin(255, 100);
    for (int z = -6; z <= 0; ++z)
        for (int x = -3; x <= 3; ++x)
            rain.Add(0, (uint32_t(uint16_t(x * 90)) << 16) | uint16_t(z * 90));
    assert(rain.count == 49);
    rain.Add(120, 0);
    assert(rain.count == 49);
    rain.Begin(511, 101);
    assert(std::abs(rain.LensCutoff(101) - 5.05f) < .001f && rain.LensRain(101, 1) == 1);
    rain.Begin(511, 230);
    assert(rain.LensRain(230, 1) == 0);
    rain.Begin(255, 231);
    assert(rain.LensCutoff(231) < 0);
    for (int z = -6; z <= 0; ++z)
        for (int x = -3; x <= 3; ++x)
            rain.Add(0, (uint32_t(uint16_t(x * 90)) << 16) | uint16_t(z * 90));
    rain.batch.lightMode = true;
    auto& u = rain.batch.params;
    u.eyeTime[2] = 1.5f;
    u.rightX[0] = 1;
    u.rightX[3] = 1;
    u.upY[2] = 1;
    u.upY[3] = 1;
    u.forwardLight[1] = 1;
    u.depthMode[0] = 1.001f;
    u.depthMode[1] = -.1f;
    u.viewport[2] = 1920;
    u.viewport[3] = 1080;
    u.fog[3] = -1;
    FieldWater::Uniforms lamps{};
    lamps.lightPosition[0][3] = 9.f;
    lamps.lightColor[0][0] = 1.f;
    rain.Lamps(lamps, { 3, 0, 0, 0 });
    assert(u.lightPosition[0][3] == 0.f);
    rain.Lamps(lamps, { 7, 0, 0, 0 });
    assert(u.lightPosition[0][3] == 9.f);
    rain.Lamps(lamps, { 7, 0, 0, 0 }, 1.6f);
    assert(rain.batch.light == 1.6f);
    assert(FieldRain::WeatherColumns::StreakMaterial(0.f, 0.f) == FieldRain::Streak);
    const float warm = FieldRain::WeatherColumns::StreakMaterial(.8f, .8f);
    const float cool = FieldRain::WeatherColumns::StreakMaterial(.8f, -.8f);
    assert(warm > cool && cool > FieldRain::Streak && warm < 17.5f);
    rain.ClearLamps();
    assert(u.lightPosition[0][3] == 0.f && rain.batch.light == 1.f);
    unsigned maxVerts = 0, streaks = 0, mist = 0, nearDrops = 0, copies = 0;
    auto start = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < 1000; ++i) {
        u.eyeTime[3] = i * .05f;
        rain.Build(40, 18, false, true, { 0, 0, 1920, 1080 });
        maxVerts = std::max(maxVerts, unsigned(rain.batch.vertices.size()));
        assert(rain.batch.receiverRanges.size() <= 1);
        unsigned nearVertices = 0;
        for (auto& v : rain.batch.vertices) {
            assert(std::isfinite(v.clip[0] + v.clip[1] + v.clip[2] + v.clip[3]));
            assert(v.clip[3] > 0);
            streaks += v.material == FieldRain::Streak;
            mist += v.material >= FieldRain::Mist && v.material < FieldRain::Foreground;
            nearVertices += v.material >= FieldRain::Foreground;
        }
        assert(nearVertices % 6 == 0 && nearVertices / 6 <= rain.MaxForeground);
        nearDrops += nearVertices;
        assert(rain.batch.LensMode() == (nearVertices != 0));
        const auto regions = FieldWater::LensSnapshotRects(rain.batch, 1920, 1080, false);
        assert(regions.count <= rain.MaxForeground && regions.pixels * 32 <= 1920LL * 1080);
        copies += regions.count;
        if (nearVertices == 0) {
            assert(regions.count == 0);
        }
    }
    assert(streaks && mist && nearDrops && copies && maxVerts <= rain.MaxQuads * 6);
    std::cout << "PASS foreground rain: capped optical quads and bounded local color copies\n";
    auto micros = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / 1000;
    std::cout << "max vertices " << maxVerts << " / " << rain.MaxQuads * 6 << ", CPU build+checks mean " << micros
              << " us\n";
    // Overhead stress view with both lattices fully in the frustum.
    u.eyeTime[2] = 9;
    u.eyeTime[1] = 4.5f;
    u.forwardLight[1] = 0;
    u.forwardLight[2] = -1;
    u.upY[2] = 0;
    u.upY[1] = 1;
    u.upY[3] = u.rightX[3] = .15f;
    unsigned peak = 0;
    for (unsigned i = 0; i < 40; ++i) {
        u.eyeTime[3] = i * .03f;
        rain.Build(200, -200, false, true, { 0, 0, 1920, 1080 });
        assert(rain.batch.receiverRanges.size() <= 1);
        peak = std::max(peak, unsigned(rain.batch.vertices.size()));
        assert(peak <= rain.MaxQuads * 6);
    }
    assert(peak == rain.MaxQuads * 6);
    std::cout << "PASS full visible volume stayed within " << peak / 3 << " triangles, one range\n";
    rain.rain = 0;
    rain.Build(0, 0, false, true, { 0, 0, 1920, 1080 });
    assert(rain.batch.vertices.empty());
    const auto tile = FieldWater::Waves();
    std::ofstream("waves.bin", std::ios::binary).write(reinterpret_cast<const char*>(tile.data()), tile.size());
    std::ofstream("rain_gl.vert") << FieldWater::GLVertex;
    std::ofstream("rain_gl.frag") << FieldWater::Source(false, false, false);
    std::ofstream("rain_dx.hlsl") << FieldWater::Source(true, false, false);
    std::ofstream("rain_dx_ms.hlsl") << FieldWater::Source(true, true, false);
}
