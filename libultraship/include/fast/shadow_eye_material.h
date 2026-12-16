#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Fast {
inline bool IsPlayerEyeTexture(std::string_view path) {
    // Models that bind player eye segment 8 bypass the filename test. A model
    // with its own eye material can also identify it by its texture basename.
    const auto separator = path.find_last_of("/\\");
    const auto name = path.substr(separator == std::string_view::npos ? 0 : separator + 1);
    return name.find("Eyes") != std::string_view::npos || name.find("eyes") != std::string_view::npos ||
           name.ends_with("EyeTex") || name.ends_with("_eye") ||
           name.find("Iris") != std::string_view::npos || name.find("iris") != std::string_view::npos ||
           name.starts_with("Eye") || name.starts_with("eye");
}

inline std::string ShadowEyeAperturePath(std::span<const uint8_t> rgba) {
    // Match the exact expression atlas, including tint variants and layout changes.
    uint64_t hash = UINT64_C(14695981039346656037);
    for (uint8_t value : rgba) {
        hash = (hash ^ value) * UINT64_C(1099511628211);
    }
    return "shadow_eyes/" + std::to_string(hash) + "EyeTex";
}

inline bool HasSparseIrisAlpha(std::span<const uint8_t> rgba) {
    // Packed HD face charts retain face color in RGB and put the cosmetic iris
    // coverage in alpha. The mask is sparse, including an all-zero closed blink.
    constexpr size_t sampleStride = 4 * 16;
    size_t clear = 0;
    size_t opaque = 0;
    size_t samples = 0;
    for (size_t alpha = 3; alpha < rgba.size(); alpha += sampleStride) {
        clear += rgba[alpha] == 0;
        opaque += rgba[alpha] == 255;
        ++samples;
    }
    // A cutout atlas can also be sparse, but its occupied UV islands are opaque.
    return samples != 0 && clear >= samples - samples / 4 && opaque <= samples / 64;
}
} // namespace Fast
