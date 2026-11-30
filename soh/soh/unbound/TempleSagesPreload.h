#pragma once

#include <string>
#include <ship/resource/ResourceManager.h>

namespace SOH::Unbound {

inline void PreloadTempleSagesDrawResources(Ship::ResourceManager& resources) {
    // The annex and the Temple share one room. These are the largest cold reads from the first draw
    // of that room, including the optional Chamber of Sages visual pack and the Alt Temple mesh.
    constexpr const char* paths[] = {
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
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_vtx_0",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_vtx_1",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_vtx_6",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_vtx_10",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_tri_0",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_tri_1",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_tri_6",
        "scenes/shared/tokinoma_scene/tokinoma_room_0DL_008128_tri_10",
    };
    auto archives = resources.GetArchiveManager();
    if (!archives->HasFile("custom/temple_sages/annex_opa")) {
        return;
    }
    const bool altEnabled = resources.IsAltAssetsEnabled();
    for (const char* path : paths) {
        std::string selected = path;
        if (altEnabled) {
            const std::string alt = "alt/" + selected;
            if (archives->HasFile(alt) || archives->HasFile(alt + ".meta")) {
                selected = alt;
            }
        }
        if (archives->HasFile(selected) || archives->HasFile(selected + ".meta")) {
            // Read the exact active variant on a worker. A pending request never gates entry or draw.
            resources.LoadResourceAsync(selected, true, BS::pr::low);
        }
    }
}

} // namespace SOH::Unbound
