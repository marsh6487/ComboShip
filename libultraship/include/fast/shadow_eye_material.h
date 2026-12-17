#pragma once

#include <cstdint>
#include <span>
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

inline bool IsYoungDinEyeCutout(std::string_view path) {
    // The accepted baseline Young Din packs draw the aperture as its own
    // F3DEX2 material. The alpha in these raw RGBA textures is the eye mask.
    const auto separator = path.find_last_of('/');
    if (separator == std::string_view::npos || !path.substr(separator + 1).starts_with("eye_")) {
        return false;
    }
    const auto directory = path.substr(0, separator);
    return directory.ends_with("/YoungDinV4SoftEyesPOC1_OOT/Textures") ||
           directory.ends_with("/YoungDinV4SoftEyesPOC1_MM/Textures");
}

inline bool IsBaselineYoungDinHairTexture(std::string_view path) {
    return path.ends_with("/YoungDinV4SoftEyesPOC1_OOT/Cosmetics/Textures/Hair") ||
           path.ends_with("/YoungDinV4SoftEyesPOC1_MM/Cosmetics/Textures/Hair");
}

enum class ShadowHairLayout : uint8_t { None, YoungBaseline, AdultBaseline, YoungSeasonal, AdultSeasonal };

inline ShadowHairLayout FindShadowHairLayout(std::string_view path, uint16_t width, uint16_t height) {
    if (width == 2048 && height == 2048) {
        if (IsBaselineYoungDinHairTexture(path)) {
            return ShadowHairLayout::YoungBaseline;
        }
        if (path.ends_with("/AdultDinV6/Cosmetics/Textures/hair")) {
            return ShadowHairLayout::AdultBaseline;
        }
    }
    if (width == 1024 && height == 1024 && path.ends_with("/SeasonalHead/Textures/Hair")) {
        if (path.find("objects/seasonal_outfits/din/child/") != std::string_view::npos) {
            return ShadowHairLayout::YoungSeasonal;
        }
        if (path.find("objects/seasonal_outfits/din/adult/") != std::string_view::npos) {
            return ShadowHairLayout::AdultSeasonal;
        }
    }
    return ShadowHairLayout::None;
}

inline bool IsDedicatedDinHairTexture(std::string_view path) {
    if (path.ends_with("/AdultDinV6/Cosmetics/Textures/hair")) {
        return true;
    }
    if (path.find("objects/seasonal_outfits/din/") == std::string_view::npos) {
        return false;
    }
    return path.ends_with("/SeasonalHead/Textures/Hair") || path.ends_with("/SeasonalHead/Textures/HairTail") ||
           path.ends_with("/SeasonalHead/Textures/Ponytail") || path.ends_with("/Cosmetics/Textures/0/hair");
}

enum class ShadowEyeLayout : uint8_t { None, Closed, YoungOpen, YoungHalf, AdultOpen, AdultHalf, AdultSquint };
ShadowEyeLayout FindShadowEyeLayout(std::span<const uint8_t> rgba, uint16_t width, uint16_t height);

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
