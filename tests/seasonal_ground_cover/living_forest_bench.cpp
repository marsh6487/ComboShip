// Optional CPU microbenchmark. Supply terrain as one row per triangle,
// texturePath ax ay az bx by bz cx cy cz (positions in 60-game-unit space).
// With no file, use a flat controlled turf patch. No renderer or GPU timing.
#include "fast/FieldGrass.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>
#include <ctime>

using namespace Fast::FieldGrass;
struct Terrain {
    V a, b, c;
    bool cover;
};

struct Stats {
    std::vector<double> times;
    double checksum = 0;
    int count = 0;
    void Report(const char* label) {
        std::sort(times.begin(), times.end());
        std::printf("%s: median %.3f ms, p95 %.3f ms, mean %.1f triangles, checksum %.3f\n", label,
                    times[times.size() / 2], times[times.size() * 95 / 100], double(count) / times.size(), checksum);
    }
};

static double CpuMs() {
#if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return double(t.tv_sec) * 1000. + t.tv_nsec * .000001;
#else
    return double(std::clock()) * 1000. / CLOCKS_PER_SEC;
#endif
}

int main(int argc, char** argv) {
    std::vector<Terrain> surface;
    if (argc > 1) {
        std::ifstream input(argv[1]);
        if (!input)
            return 1;
        std::string name;
        V a, b, c;
        while (input >> name >> a.x >> a.y >> a.z >> b.x >> b.y >> b.z >> c.x >> c.y >> c.z) {
            if (IsGround(name))
                surface.push_back({ a, b, c, false });
            else if (IsKokiriRoad(name) || IsGroundCover(name, false))
                surface.push_back({ a, b, c, true });
        }
        if (!input.eof() || surface.empty())
            return 1;
    } else {
        surface.push_back({ { -20, 0, -20 }, { 20, 0, -20 }, { 20, 0, 20 }, false });
        surface.push_back({ { -20, 0, -20 }, { 20, 0, 20 }, { -20, 0, 20 }, false });
    }
    for (int season : { 0, 3, 1, 2 }) {
        Stats stats[2];
        Meadow m;
        // The synthetic/default terrain represents the open Kokiri treatment.
        m.scene = 0x55u;
        m.settings.season = season;
        int samples = 0, trees = 0, ferns = 0;
        for (int frame = -10; frame < 200; ++frame) {
            const float t = frame * .05f, k = Smooth((t - 2.f) / 6.f), yaw = .489f - .202f * k;
            const V ahead{ std::sin(yaw), 0, -std::cos(yaw) };
            const Camera camera{ { std::cos(yaw), 0, std::sin(yaw) },
                                 ahead * .09983342f + V{ 0, .99500416f, 0 },
                                 ahead * .99500416f - V{ 0, .09983342f, 0 },
                                 1.0264f,
                                 .57735f };
            m.input.eye = { 1.26f + k * 2.3f, 2.36f, 6.93f - 1.18f * k };
            m.input.player = { 1.8f + k * 2.4f, 0.f, 4.1f - .4f * k };
            m.input.feet[0] = m.input.player + V{ .12f, 0, 0 };
            m.input.feet[1] = m.input.player - V{ .12f, 0, 0 };
            m.input.tick = frame + 50;
            m.trail.Push(m.input);
            m.BeginGround(m.input.eye);
            for (auto& tri : surface) {
                if (tri.cover)
                    m.AddKokiriRoad(tri.a, tri.b, tri.c);
                else
                    m.AddGround(tri.a, tri.b, tri.c);
            }
            for (int cmp = 0; cmp < 2; ++cmp) {
                int enabled = cmp ^ (frame & 1);
                m.settings.livingForest = enabled;
                double sum = 0;
                double begin = CpuMs();
                int n = m.Draw(camera, 1.f, [&](Vertex a, Vertex b, Vertex c) {
                    sum += a.p.x + b.p.y + c.p.z + a.color.x + b.color.y + c.color.z;
                });
                double elapsed = CpuMs() - begin;
                if (n > m.Budget())
                    return 2;
                if (frame >= 0) {
                    stats[enabled].times.push_back(elapsed);
                    stats[enabled].checksum += sum;
                    stats[enabled].count += n;
                }
            }
            m.settings.livingForest = true;
            auto emit = [&](Vertex a, Vertex b, Vertex c) {
                if (a.p.y > 1.1f)
                    ++trees;
                if (a.p.y > .1f && a.p.y <= 1.1f)
                    ++ferns;
            };
            if (frame >= 0)
                samples += m.DrawForest(camera, m.input, (m.input.tick + 1.f) * .05f, 1.f, emit);
        }
        if (!samples || !std::isfinite(stats[1].checksum))
            return 3;
        std::printf("season %d, mean %.1f extra plant triangles (in budget), upper %d, lower %d\n", season,
                    samples / 200., trees / 200, ferns / 200);
        stats[0].Report("off");
        stats[1].Report("on");
    }
}
