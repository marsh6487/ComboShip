#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace Fast {

struct ShadowEyeFlareChart {
    int left, top, right, bottom;
    float outwardX, outwardY;
};

template <typename Point>
ShadowEyeFlareChart MakeShadowEyeFlareChart(std::span<const Point> outline, int margin, float dx, float dy) {
    const auto [left, right] =
        std::minmax_element(outline.begin(), outline.end(), [](Point a, Point b) { return a.x < b.x; });
    const auto [top, bottom] =
        std::minmax_element(outline.begin(), outline.end(), [](Point a, Point b) { return a.y < b.y; });
    return { left->x - margin, top->y - margin, right->x + margin + 1, bottom->y + margin + 1, dx, dy };
}

// Sweep only from the authored aperture. The offsets are the projection of
// up and outward onto each eye chart, including rotated seasonal UV islands.
// Red holds the resulting envelope. Adding it equally to the RGB atlas
// channels preserves both differences used by the aperture and its scroll.
inline void PackShadowEyeFlare(std::span<uint8_t> pixels, int width, int height, ShadowEyeFlareChart chart,
                              bool spriteAlpha) {
    constexpr std::array<float, 8> distance = { 0.08f, 0.18f, 0.28f, 0.38f, 0.48f, 0.58f, 0.68f, 0.80f };
    const auto coverage = [&](int x, int y) {
        if (x < std::max(0, chart.left) || x >= std::min(width, chart.right) ||
            y < std::max(0, chart.top) || y >= std::min(height, chart.bottom)) {
            return 0.0f;
        }
        const auto* sample = pixels.data() + (y * width + x) * 4;
        return static_cast<float>(spriteAlpha ? sample[3] : sample[1] - sample[0]);
    };
    const auto sample = [&](float x, float y) {
        const auto x0 = static_cast<int>(std::floor(x));
        const auto y0 = static_cast<int>(std::floor(y));
        const float u = x - x0;
        const float v = y - y0;
        return std::lerp(std::lerp(coverage(x0, y0), coverage(x0 + 1, y0), u),
                         std::lerp(coverage(x0, y0 + 1), coverage(x0 + 1, y0 + 1), u), v);
    };
    const int endX = static_cast<int>(std::ceil(chart.outwardX * distance.back()));
    const int endY = static_cast<int>(std::ceil(chart.outwardY * distance.back()));
    const int left = std::max(chart.left + std::min(0, endX) - 1, 0);
    const int right = std::min(chart.right + std::max(0, endX) + 1, width);
    const int top = std::max(chart.top + std::min(0, endY) - 1, 0);
    const int bottom = std::min(chart.bottom + std::max(0, endY) + 1, height);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            float flare = 0.0f;
            for (float t : distance) {
                const float sx = x - chart.outwardX * t;
                const float sy = y - chart.outwardY * t;
                const float reach = 1.0f + 1.5f * t;
                const float spread = (2.0f * sample(sx, sy) + sample(sx - reach, sy) + sample(sx + reach, sy) +
                                      sample(sx, sy - reach) + sample(sx, sy + reach)) / 6.0f;
                flare += spread * (1.0f - t);
            }
            auto* pixel = pixels.data() + (y * width + x) * 4;
            const int aperture = spriteAlpha ? pixel[3] : pixel[1] - pixel[0];
            const int headroom = spriteAlpha ? 255 : 255 - std::max(pixel[1], pixel[2]);
            const float envelope = std::min(flare * 0.35f, 255.0f);
            const int value = std::min(static_cast<int>(envelope * (1.0f - aperture / 255.0f)), headroom + pixel[0]);
            const int added = std::max(value - pixel[0], 0);
            pixel[0] += added;
            if (!spriteAlpha) {
                pixel[1] += added;
                pixel[2] += added;
            }
        }
    }
}

} // namespace Fast
