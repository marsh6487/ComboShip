#include "fast/FieldDynamicRain.h"
#include "fast/FieldIceStrata.h"
#include "fast/FieldWaterShader.h"
#include "fast/FieldWetness.h"
#include <cassert>
#include <chrono>
#include <cstring>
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
    {
      FieldRain::WeatherColumns deck;
      deck.Begin(255, 5);
      auto hit = [&](int x, int z, int y) {
        deck.Add(uint16_t(y), (uint32_t(uint16_t(x)) << 16) | uint16_t(z));
      };
      hit(0, 0, 36);
      hit(-90, 0, -60);
      hit(90, 0, -1);
      hit(0, -90, -60);
      hit(0, 90, 36);
      assert(!deck.SplashSurface(0));
      hit(0, 0, -32768);
      assert(!deck.SplashSurface(0));
      hit(0, 0, -1);
      hit(0, 90, -13);
      assert(deck.SplashSurface(0));
      std::cout << "PASS isolated rail intercepts drops without projecting "
                   "airborne spray, deck impacts retained\n";
    }
    FieldRain::WeatherColumns rain;
    rain.Begin(255 | (23u << FIELD_STORM_SHIFT), 100);
    assert(rain.strike > .74f);
    rain.Begin(255, 100);
    assert(rain.strike == 0.f);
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
    unsigned mixedOptics = 0, compact = 0, split = 0;
    auto start = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < 1000; ++i) {
        rain.rain = i < 700 ? 1.f : .35f;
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
        size_t drops = 0;
        if (!rain.batch.vertices.empty())
            assert(rain.batch.receiverRanges.at(0).count == rain.batch.vertices.size());
        for (size_t start = 0; start < rain.batch.vertices.size();) {
            auto* v = &rain.batch.vertices[start];
            if (v->material < FieldRain::Foreground) {
                start += 6;
                continue;
            }
            ++drops;
            const size_t stride = FieldWater::RainVertexCount(*v);
            assert(start + stride <= rain.batch.vertices.size());
            assert(v[0].world[1] == -1.f && v[stride - 1].world[1] == 1.f);
            if (stride == 6) {
                assert(v[0].world[0] == -1.f && v[1].world[0] == 1.f);
                assert(rain.batch.vertices.size() + 6 * (FieldWater::RainSections - 1) > rain.MaxQuads * 6);
                ++compact;
                start += stride;
                continue;
            }
            ++split;
            assert(v[2].world[0] > v[1].world[0] && v[2].world[0] > v[stride - 2].world[0]);
            for (unsigned j = 6; j < stride; j += 6) {
                assert(v[j].material == v[0].material);
                assert(!std::memcmp(&v[j], &v[j - 1], sizeof(*v)));
                assert(!std::memcmp(&v[j + 1], &v[j - 2], sizeof(*v)));
            }
            start += stride;
        }
        assert(drops <= rain.MaxForeground);
        nearDrops += drops;
        assert(rain.batch.LensMode() == (nearVertices != 0));
        const auto regions = FieldWater::LensSnapshotRects(rain.batch, 1920, 1080, false);
        assert(regions.count <= rain.MaxForeground && regions.pixels * 32 <= 1920LL * 1080);
        const auto dx =
            FieldWater::LensSnapshotRects(rain.batch, 1920, 1080, true);
        assert(dx.pixels * 32 <= 1920LL * 1080);
        bool analytic = false, optical = false;
        for (const auto &v : rain.batch.vertices) {
          analytic |= v.material >= 19.5f;
          optical |= v.material >= 19.f && v.material < 19.5f;
        }
        if (optical)
          assert(regions.count && dx.count);
        if (optical && analytic)
          ++mixedOptics;
        copies += regions.count;
        if (nearVertices == 0) {
            assert(regions.count == 0);
        }
    }
    std::cout << "PASS counts " << split << " split and " << compact << " compact drops\n";
    assert(mixedOptics > 0 && split > 0 && compact > 0);
    rain.rain = 1.f;
    std::cout << "PASS individual GL/DX drop fallback, retained refraction on "
              << mixedOptics << " mixed frames\n";
    auto farDrops = [&]() {
      unsigned count = 0;
      for (size_t i = 0; i < rain.batch.vertices.size(); i += 6) {
        const auto &v = rain.batch.vertices[i];
        if (v.clip[3] > 10.f) {
          assert(v.material >= FieldRain::Streak && v.material < 17.5f);
          assert(v.clip[3] <= 15.5f);
          ++count;
        }
      }
      return count;
    };
    u.eyeTime[3] = 1.23f;
    rain.Build(40, 18, false, true, {0, 0, 1920, 1080});
    const auto far = farDrops();
    assert(far > 0);
    auto frame = rain.batch.vertices;
    rain.Build(40, 18, false, true, {0, 0, 1920, 1080});
    assert(frame.size() == rain.batch.vertices.size() &&
           !std::memcmp(frame.data(), rain.batch.vertices.data(),
                        frame.size() * sizeof(frame[0])));
    rain.sheltered = true;
    rain.Build(40, 18, false, true, {0, 0, 1920, 1080});
    assert(!farDrops());
    rain.sheltered = false;
    std::cout << "PASS world-space background rain, paused replay, native "
                 "flash reset and shelter gate, "
              << far << " beyond old limit\n";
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
