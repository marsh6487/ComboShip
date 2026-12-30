#pragma once

#include "fast/FieldWater.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Fast::FieldRain {
// These transparent overlays use the existing light-mode GPU path, depth
// test and receiver scissor. Lens beads use bounded local color snapshots;
// eave overlays do not need one.
inline constexpr float EaveDrop = 13.f, LensDrop = 14.f;
inline constexpr unsigned LensSites = 8, LensSpecks = 5;
using Point = std::array<float, 3>;
inline uint32_t Hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
inline float Random(uint32_t x) {
    return float(Hash(x) & 65535u) / 65535.f;
}
inline float Fract(float x) {
    return x - std::floor(x);
}
inline float Dot(const Point& a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
inline FieldWater::Vertex Project(const FieldWater::Uniforms& u, Point world, Point local, bool flip, bool d3d) {
    const Point p{ world[0] - u.eyeTime[0], world[1] - u.eyeTime[1], world[2] - u.eyeTime[2] };
    const float w = Dot(p, u.forwardLight), z = u.depthMode[0] * w + u.depthMode[1];
    return { { Dot(p, u.rightX) * u.rightX[3], Dot(p, u.upY) * u.upY[3] * (flip ? -1.f : 1.f), d3d ? .5f * (w + z) : z,
               w },
             { local[0], local[1], local[2] },
             EaveDrop };
}
inline void Quad(FieldWater::Batch& b, const std::array<FieldWater::Vertex, 4>& v,
                 const FieldWater::ReceiverScissor& scissor) {
    const size_t first = b.vertices.size();
    for (unsigned i : { 0u, 1u, 2u, 0u, 2u, 3u })
        b.vertices.push_back(v[i]);
    b.RecordReceiverScissor(first, scissor);
}
struct Edge {
    std::array<int32_t, 6> key{};
    Point a{}, b{};
    FieldWater::ReceiverScissor scissor{};
    bool lower = false;
    uint32_t Seed() const {
        uint32_t seed = 0x71b311u;
        for (auto x : key)
            seed = Hash(seed ^ uint32_t(x));
        return seed;
    }
};
struct Eaves {
    static constexpr size_t MaxEdges = 4096, MaxDrops = 72;
    std::vector<Edge> edges;
    bool flip = false, d3d = false;
    void Reset() {
        edges.clear();
    }
    template <class V>
    void Add(const V& a, const V& b, const V& c, const FieldWater::ReceiverScissor& r, bool inverted, bool dx) {
        if (edges.size() + 3 > MaxEdges)
            return;
        flip = inverted;
        d3d = dx;
        auto point = [](const V& v) { return Point{ v.wx / 60.f, -v.wz / 60.f, v.wy / 60.f }; };
        const Point p[] = { point(a), point(b), point(c) };
        for (const auto& v : p)
            for (float x : v)
                if (!std::isfinite(x) || std::abs(x) > 1.e6f)
                    return;
        for (int i = 0; i < 3; ++i) {
            Edge e;
            e.a = p[i];
            e.b = p[(i + 1) % 3];
            const auto& top = p[(i + 2) % 3];
            // Only the low, approximately level edge of a pitched surface.
            e.lower = std::abs(e.a[2] - e.b[2]) < .12f && std::max(e.a[2], e.b[2]) + .12f < top[2] &&
                      std::hypot(e.a[0] - e.b[0], e.a[1] - e.b[1]) > .25f;
            if (e.b < e.a)
                std::swap(e.a, e.b);
            for (int j = 0; j < 3; ++j) {
                e.key[j] = int32_t(std::lround(e.a[j] * 120.f));
                e.key[j + 3] = int32_t(std::lround(e.b[j] * 120.f));
            }
            e.scissor = r;
            edges.push_back(e);
        }
    }
    void Build(const FieldWater::Uniforms& u, FieldWater::Batch& out) {
        out.vertices.clear();
        out.receiverRanges.clear();
        out.lightMode = true;
        out.params = u;
        out.params.fog[3] = -1.f;
        const float rain = u.wetness[1], wet = u.wetness[0];
        if (rain < .06f || wet < .09f || edges.empty() || edges.size() >= MaxEdges - 2)
            return;
        // Right-facing billboard axis is camera-constant, not per-drop.
        Point right{ u.rightX[0], u.rightX[1], 0.f };
        const float l = std::hypot(right[0], right[1]);
        if (l < .001f)
            return;
        right[0] /= l;
        right[1] /= l;
        std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.key < b.key; });
        for (size_t i = 0, j = 0; i < edges.size() && out.vertices.size() / 6 < MaxDrops; i = j) {
            j = i + 1;
            while (j < edges.size() && edges[i].key == edges[j].key)
                ++j;
            const auto& e = edges[i];
            // Shared triangle seams/ridges are not eaves.
            if (j - i != 1 || !e.lower)
                continue;
            const uint32_t seed = e.Seed();
            const float length = std::hypot(e.a[0] - e.b[0], e.a[1] - e.b[1]);
            const unsigned count = std::clamp(unsigned(length * 2.2f), 1u, 12u);
            for (unsigned n = 0; n < count && out.vertices.size() / 6 < MaxDrops; ++n) {
                const uint32_t id = Hash(seed + n * 8191u);
                const float t = (n + .18f + .64f * Random(id)) / count;
                // Different collection intervals, with a fixed acceleration after release.
                // Rain varies the volume without moving the clock or teleporting a drop.
                const float rate = .75f + .05f * float(Hash(id + 4) % 10u);
                const float phase = Fract(u.eyeTime[3] * rate + Random(id + 1));
                if (phase > .84f || Random(id + 2) > .22f + .78f * rain)
                    continue;
                Point p{};
                for (unsigned k = 0; k < 3; ++k)
                    p[k] = e.a[k] + t * (e.b[k] - e.a[k]);
                const Point delta{ p[0] - u.eyeTime[0], p[1] - u.eyeTime[1], p[2] - u.eyeTime[2] };
                const float depth = Dot(delta, u.forwardLight);
                if (depth < .4f || depth > 42.f)
                    continue;
                const float flight = .41f;
                const float age = std::max(0.f, (phase - .84f) / rate + flight) / flight;
                const float fill = std::min(1.f, phase / (.84f - flight * rate));
                const float size = (.62f + .38f * Random(id + 3)) * (.55f + .45f * rain);
                p[2] -= .009f + age * age * 2.8f;
                const float halfWidth = size * (.012f + .031f * fill) * (1.f - .54f * age);
                const float dropLength = size * (.018f + .097f * fill * fill + .18f * age);
                const float fade = std::min(1.f, (1.f - age) * 5.f) * fill * wet * rain;
                std::array<FieldWater::Vertex, 4> v;
                for (int k = 0; k < 4; ++k) {
                    const float x = (k == 0 || k == 3) ? -1.f : 1.f, y = k < 2 ? 0.f : 1.f;
                    Point q = p;
                    q[0] += x * halfWidth * right[0];
                    q[1] += x * halfWidth * right[1];
                    q[2] -= y * dropLength;
                    v[k] = Project(u, q, { x, y, fade }, flip, d3d);
                }
                Quad(out, v, e.scissor);
            }
        }
    }
};
inline FieldWater::Batch Lens(const FieldWater::ReceiverScissor& viewport, float rain, float seconds, bool flip,
                              bool d3d, float cutoff = -1.f) {
    FieldWater::Batch b;
    b.lightMode = true;
    b.params.fog[3] = -2.f;
    b.params.viewport[0] = float(viewport.x);
    b.params.viewport[1] = float(viewport.y);
    b.params.viewport[2] = float(viewport.width);
    b.params.viewport[3] = float(viewport.height);
    if (rain < .06f || viewport.width <= 0 || viewport.height <= 0)
        return b;
    b.vertices.reserve((LensSites + LensSpecks) * 6);
    const float aspect = float(viewport.width) / viewport.height;
    // Rain adheres to the lens. Randomized arrival/clearing times, but
    // the center, shape and size of each bead remain pinned throughout
    // its lifetime. No falling streaks, pulsing size or drifting sprites.
    // Distribute the sites over both sides without obscuring the center.
    auto ease = [](float t) {
        t = std::clamp(t, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };
    auto add = [&](float x, float y, float halfWidth, float halfHeight, float opacity, float material) {
        std::array<FieldWater::Vertex, 4> v;
        for (int k = 0; k < 4; ++k) {
            const float u = (k == 0 || k == 3) ? -1.f : 1.f, q = k < 2 ? -1.f : 1.f;
            v[k] = { { x + u * halfWidth / aspect, (y + q * halfHeight) * (flip ? -1.f : 1.f), d3d ? 0.f : -1.f, 1.f },
                     { u, q, opacity },
                     material };
        }
        Quad(b, v, viewport);
    };
    for (unsigned n = 0; n < LensSites + LensSpecks; ++n) {
        const bool speck = n >= LensSites;
        const float rate = speck ? .28f + .13f * Random(n + 19) : .15f + .10f * Random(n + 19);
        const float cycle = seconds * rate + Random(n + 31);
        const float phase = Fract(cycle);
        if (cutoff >= 0.f && seconds - phase / rate > cutoff)
            continue;
        const uint32_t seed = Hash(n * 2137u + uint32_t(std::floor(cycle)) * 8191u);
        const float hold = .75f + .14f * Random(seed + 7);
        if (phase > hold || Random(seed + 5) > .12f + .88f * rain)
            continue;
        const float age = phase / hold;
        const float side = n % 2 ? 1.f : -1.f;
        const float radius = speck ? .008f + .012f * Random(seed + 3) : .021f + .032f * Random(seed + 3);
        const float height = radius * (.79f + .43f * Random(seed + 6));
        const float x = side * (.43f + .45f * Random(seed + 1));
        // Four staggered vertical bands per side; small droplets fill
        // gaps more sparsely. Locations change only after a bead clears.
        const float y = speck ? .84f - 1.68f * Random(seed + 2) : .79f - .45f * float(n / 2) - .21f * Random(seed + 2);
        const float opacity = rain * ease(age * 20.f) * ease((1.f - age) * 5.f);
        add(x, y, radius, height, opacity, LensDrop);
    }
    return b;
}
} // namespace Fast::FieldRain
