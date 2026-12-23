#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <future>
#include <vector>

namespace Fast::MedallionField {
inline constexpr int Size = 96;
namespace Detail {
// Periodic value noise and nearest-cell distance from the R3 reference.
// Cache the lattice points so the 96^3 samples only have to interpolate.
inline float Random(int x, int y, int z, int seed, int m) {
    uint32_t h = (((x + m) % m) * 19260817u) ^ (((y + m) % m) * 2654435761u) ^ (((z + m) % m) * 2246822519u) ^
                 (uint32_t(seed) * 3266489917u);
    h ^= h >> 16;
    h *= 0x7feb352d;
    h ^= h >> 15;
    h *= 0x846ca68b;
    h ^= h >> 16;
    return (h >> 8) * (1.f / 16777216.f);
}
inline float Smooth(float v) {
    return v * v * (3 - 2 * v);
}
struct Lattice {
    int m;
    std::vector<float> values;
    Lattice(int width, int seed) : m(width), values((width + 1) * (width + 1) * (width + 1) * 3) {
        for (int z = 0; z <= m; z++)
            for (int y = 0; y <= m; y++)
                for (int x = 0; x <= m; x++)
                    for (int l = 0; l < 3; l++)
                        values[Index(x, y, z) + l] = Random(x, y, z, l + seed, m);
    }
    int Index(int x, int y, int z) const {
        return 3 * (x + (m + 1) * (y + (m + 1) * z));
    }
    void Sample(float x, float y, float z, float* out) const {
        x *= m;
        y *= m;
        z *= m;
        int i = int(x), j = int(y), k = int(z);
        float a = Smooth(x - i), b = Smooth(y - j), c = Smooth(z - k);
        for (int t = 0; t < 8; t++) {
            const auto index = Index(i + (t & 1), j + ((t >> 1) & 1), k + (t >> 2));
            for (int l = 0; l < 3; l++)
                out[l] += values[index + l] * (t & 1 ? a : 1 - a) * (t & 2 ? b : 1 - b) * (t & 4 ? c : 1 - c);
        }
    }
};

struct Cells {
    struct Point {
        float x, y, z;
    };
    Point points[7][7][7];
    Cells() {
        for (int i = -1; i <= 5; ++i)
            for (int j = -1; j <= 5; ++j)
                for (int k = -1; k <= 5; ++k)
                    points[i + 1][j + 1][k + 1] = { .8f * Random(i, j, k, 13, 5), .8f * Random(i, j, k, 17, 5),
                                                    .8f * Random(i, j, k, 22, 5) };
    }
    float Sample(float x, float y, float z) const {
        x *= 5;
        y *= 5;
        z *= 5;
        float a = 5, b = 5;
        for (int i = int(x) - 1; i <= int(x) + 1; i++)
            for (int j = int(y) - 1; j <= int(y) + 1; j++)
                for (int k = int(z) - 1; k <= int(z) + 1; k++) {
                    const auto& p = points[i + 1][j + 1][k + 1];
                    const float u = x - i - .1f - p.x, v = y - j - .1f - p.y, w = z - k - .1f - p.z;
                    float d = u * u + v * v + w * w;
                    if (d < a) {
                        b = a;
                        a = d;
                    } else if (d < b)
                        b = d;
                }
        return std::sqrt(b) - std::sqrt(a);
    }
};
} // namespace Detail

inline std::vector<uint8_t> Generate() {
    const Detail::Lattice low(5, 1), mid(10, 10), high(20, 20);
    const Detail::Cells cells;
    std::vector<uint8_t> bytes(Size * Size * Size * 4);
    auto* out = bytes.data();
    for (int z = 0; z < Size; z++)
        for (int y = 0; y < Size; y++)
            for (int x = 0; x < Size; x++) {
                float a = x / float(Size), b = y / float(Size), c = z / float(Size);
                float f[3]{}, g[3]{}, h[3]{};
                low.Sample(a, b, c, f);
                mid.Sample(a, b, c, g);
                high.Sample(a, b, c, h);
                for (int l = 0; l < 3; l++) {
                    float n = .64f * f[l] + .25f * g[l] + .11f * h[l];
                    *out++ = uint8_t(std::clamp((n - .5f) * 1.24f + .5f, 0.f, 1.f) * 255 + .5f);
                }
                *out++ = uint8_t((std::min)(255, int(cells.Sample(a, b, c) * 255.f + .5f)));
            }
    return bytes;
}

// One shared volume for both games and all six forms. Allow deferred work on
// targets where a worker thread is unavailable.
inline const std::shared_future<std::vector<uint8_t>>& Preload() {
    static const auto field = std::async(std::launch::async | std::launch::deferred, Generate).share();
    return field;
}
inline const std::vector<uint8_t>& Data() {
    return Preload().get();
}
} // namespace Fast::MedallionField
