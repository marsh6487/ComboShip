#pragma once
#include "fast/FieldWater.h"

namespace Fast::FieldWater {
// Slot 3 is an RG8 mipmapped, wrapping sampler on both desktop renderers.
// Ice and falling liquid never share a draw. Decode once, without requiring
// the Lake Hylia geometry add-on, a filesystem lookup or a per-frame bake.
inline const std::shared_ptr<const IceLayers>& CascadeTile() {
    static const std::shared_ptr<const IceLayers> tile = [] {
        static constexpr char rows[][129] = {
#include "fast/FieldCascadeTile.inc"
        };
        static_assert(sizeof(rows) / sizeof(rows[0]) == 2048);
        constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        uint8_t table[128]{};
        for (unsigned i = 0; i < 64; ++i)
            table[unsigned(alphabet[i])] = uint8_t((i * 255 + 31) / 63);
        auto data = std::make_shared<IceLayers>();
        data->size = 512;
        data->rg.reserve(2 * 512 * 512);
        for (const auto& row : rows) {
            for (int i = 0; i < 128; ++i) {
                const uint8_t weight = table[unsigned(row[i])];
                data->rg.push_back(weight);
                // A second, sharper foam mask. The GPU filters both levels together.
                data->rg.push_back(uint8_t(std::clamp((int(weight) - 193) * 5, 0, 255)));
            }
        }
        return data;
    }();
    return tile;
}

// These are the crest and foot elevations of the actual room and actor
// meshes. Native actor coordinates use the settled 0.1 scale. Offset them
// by the current actor transform so a relocated actor retains its gradient.
// The sign of speed selects the across-sheet projection, not flow direction.
using Cascade = std::array<float, 4>;
inline Cascade CascadeFor(const Batch& batch, std::string_view path, float y, float z, float originY) {
    const auto sheet = [](float top, float bottom, float period, float speed) -> Cascade {
        return { top / 60.f, 60.f / (top - bottom), -60.f / period, speed / 60.f };
    };
    if (batch.actor) {
        if (batch.policy & FIELD_RIVER_CURTAIN)
            return sheet(originY + 835.1f, originY, 285.f, -38.4f);
        if (batch.policy & FIELD_RIVER_STREAM)
            return sheet(originY + 240.f, originY, 168.f, -38.4f);
        if (batch.policy & FIELD_DOMAIN_POOL_ONLY)
            return sheet(originY, originY - 124.7f, 148.f, 38.4f);
        if (batch.policy & FIELD_DOMAIN_CURTAIN)
            return y < originY - 60.f ? sheet(originY - 126.1f, originY - 216.1f, 122.f, 74.f)
                                      : sheet(originY + 882.f, originY, 271.f, 74.f);
        return {};
    }
    const auto role = Role(path);
    if (role != WaterRole::Fall && role != WaterRole::Mixed)
        return {};
    path = WaterPath(path);
    // The perimeter is already textured with this same master. Keep its
    // authored station colors, custom UVs and long-range overlay intact.
    if (path == "custom/cor/lake_hylia_great_bay_curtain/curtain_tex")
        return sheet(-1088.f, -1308.f, 158.f, -38.4f);
    if (path == "custom/cor/kokiri_graveyard_passage/waterfall_tex")
        return sheet(325.f, -17.f, 185.f, 38.4f);
    if (path.starts_with("scenes/shared/spot04_scene/"))
        return sheet(270.f, -12.f, 136.f, 38.4f);
    if (path.starts_with("scenes/shared/spot09_scene/")) {
        if (y > -500.f)
            return sheet(89.f, -166.f, 130.f, 38.4f);
        if (z < -1300.f)
            return sheet(-1030.f, -2200.f, 465.f, 38.4f);
        if (z < 900.f)
            return sheet(-2185.f, -2800.f, 357.f, 38.4f);
        return sheet(-2785.f, -3200.f, 320.f, 38.4f);
    }
    return {};
}
} // namespace Fast::FieldWater
