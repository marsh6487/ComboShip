#pragma once

#include <string>

namespace SOH::Unbound {

template <typename Preloader> void PreloadTempleSagesDrawResources(Preloader& preload) {
    if (!preload.Has("custom/temple_sages/annex_opa")) {
        return;
    }

    // Start with the pedestal itself, then the largest textures. Do not import a room header or
    // advance any scene command, even when a warp lands directly in room 0.
    constexpr const char* paths[] = {
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128",
        "custom/temple_sages/host_opa",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_vtx_0",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_vtx_1",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_vtx_6",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_vtx_10",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_tri_0",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_tri_1",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_tri_6",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_tri_10",
        "custom/temple_sages/chamber/rm_kja_mark_01_C000",
        "custom/temple_sages/poc13/texture/field",
        "custom/temple_sages/poc13/texture/detail",
        "custom/temple_sages/poc10/texture/clouds",
        "custom/temple_sages/texture/tunnel_stone",
        "custom/temple_sages/texture/arcane_stone",
        "custom/temple_sages/texture/veil",
        "custom/temple_sages/chamber/rm_kja_water_02_13C00",
        "custom/temple_sages/chamber/rm_kja_yuka_01_16C00",
        "custom/temple_sages/pillar_texture_0",
        "custom/temple_sages/poc24/texture_water",
        "custom/temple_sages/annex_opa",
        "custom/temple_sages/annex_xlu",
        "custom/temple_sages/enclosure_geometry_vtx",
        "custom/temple_sages/door_veil_geometry_vtx",
        "custom/temple_sages/stone_tunnel_vtx",
        "custom/temple_sages/chamber/kenjyanoma_room_0DL_001608",
        "custom/temple_sages/chamber/kenjyanoma_room_0DL_010CD8",
        "custom/temple_sages/chamber/kenjyanoma_room_0DL_001608_tri_0",
        "custom/temple_sages/chamber/kenjyanoma_room_0DL_001608_vtx_0",
    };
    for (const char* path : paths) {
        preload.Queue(path);
    }

    // Only these five translucent groups own the split geometry. Queue parents, never fan out
    // into hundreds of independent part jobs. The optional visual layer replaces some groups.
    const std::string chamber = "custom/temple_sages/chamber/kenjyanoma_room_0DL_010CD8_";
    for (int i = 0; i < 5; ++i) {
        preload.Queue(chamber + "tri_" + std::to_string(i));
        preload.Queue(chamber + "vtx_" + std::to_string(i));
    }

    for (const char* route : { "forest", "fire", "water", "spirit", "shadow" }) {
        const std::string base = std::string("custom/temple_sages/portals/") + route + "/";
        if (preload.Has(base + "effect")) {
            for (const char* part : { "geometry_vtx", "geometry", "texture_flow", "texture_detail" }) {
                preload.Queue(base + part);
            }
        }
    }
}

} // namespace SOH::Unbound
