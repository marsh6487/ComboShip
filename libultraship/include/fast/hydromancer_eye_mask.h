#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace Fast {
// Separate material-only atlas: R retains native face luminance, G is the
// accepted eyelid aperture, B is a small symmetric soft edge. Alpha retains
// native coverage aside from filling the calibrated eye sprite aperture.
// No copied red-flare mask, and no changes to the actual resource.
inline bool PackHydromancerEyes(std::span<uint8_t> result, std::span<const uint8_t> original,
                                std::span<const uint8_t> mask, uint16_t width, uint16_t height,
                                bool maskInAlpha, bool fillSpriteAperture, int blurRadius = 0) {
    const size_t count = size_t(width) * height;
    if (!width || !height || result.size() != count * 4 || original.size() != result.size() ||
        mask.size() != result.size()) return false;
    const auto aperture = [&](size_t pixel) -> uint8_t {
        const auto* m = mask.data() + pixel * 4;
        return maskInAlpha ? m[3] : static_cast<uint8_t>(std::max(0, int(m[1]) - m[0]));
    };
    const int radius = blurRadius > 0 ? std::clamp(blurRadius, 2, 20) : std::clamp<int>(width / 128, 2, 8);
    // Tiny separable box blur once, only when the variant is created. The
    // shader consumes a single already-needed texture sample.
    std::vector<uint8_t> horizontal(count);
    for (int y = 0; y < height; ++y) {
        unsigned running = 0;
        for (int x = -radius; x < radius; ++x) {
            running += aperture(size_t(y) * width + std::clamp(x, 0, int(width)-1));
        }
        for (int x = 0; x < width; ++x) {
            running += aperture(size_t(y) * width + std::min(x+radius, int(width)-1));
            horizontal[size_t(y)*width+x] = running / (2*radius+1);
            running -= aperture(size_t(y) * width + std::max(x-radius, 0));
        }
    }
    for (int x = 0; x < width; ++x) {
        unsigned running = 0;
        for (int y = -radius; y < radius; ++y) {
            running += horizontal[size_t(std::clamp(y, 0, int(height)-1))*width+x];
        }
        for (int y = 0; y < height; ++y) {
            running += horizontal[size_t(std::min(y+radius, int(height)-1))*width+x];
            const size_t index = size_t(y)*width+x;
            const auto* src = original.data()+index*4;
            auto* dst = result.data()+index*4;
            dst[0] = static_cast<uint8_t>((77u*src[0]+150u*src[1]+29u*src[2]+128u)>>8);
            dst[1] = aperture(index);
            dst[2] = running / (2*radius+1);
            dst[3] = fillSpriteAperture ? std::max(src[3], dst[1]) : src[3];
            running -= horizontal[size_t(std::max(y-radius, 0))*width+x];
        }
    }
    return true;
}
} // namespace Fast
