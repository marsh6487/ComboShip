#pragma once

#include <string>
#include <string_view>

namespace SOH::Unbound {

// Room 8 is the only approach to the authored stump in both age setups. Warm draw data only.
// Room parsing, actor creation and the pedestal sequence remain on the ordinary room request.
template <typename Preloader>
void PreloadLostWoodsDrawResources(Preloader& preload, int approachingRoom, const char* room10Path) {
    constexpr const char* room = "custom/prelude/spot10_scene/added/room0";
    if (approachingRoom != 8 || !room10Path || std::string_view(room10Path) != room || !preload.Has(room)) {
        return;
    }

    const std::string root = "custom/prelude/spot10_scene/";
    const std::string authored = root + "reauthorPOC1/room10/" + root;
    const std::string opaque = std::string(room) + "OpaDL";
    const std::string translucent = std::string(room) + "XluDL";
    const bool hasEntryLists = preload.Has(opaque) && preload.Has(translucent);
    // The Five Frogs overlay supplies leaves. Require the matching parent vertex data as well.
    const bool hasAuthoredLeaves = preload.Has(authored + "moved0") && preload.Has(authored + "moved0Vtx");
    if (!hasEntryLists && !hasAuthoredLeaves) {
        return;
    }

    if (hasEntryLists) {
        preload.Queue(opaque);
        preload.Queue(translucent);
    }

    // The reauthoring pass moved only some dependencies. Resolve each independently and let
    // the common selector handle Alt, overrides and .meta aliases on the owning OoT manager.
    const auto local = [&](const char* name) {
        if (hasAuthoredLeaves && preload.Has(authored + name)) {
            return authored + name;
        }
        return root + name;
    };

    // Keep a fixed budget (at most 18 requests). The room has hundreds of small display lists.
    for (const char* part : { "moved0", "moved0Vtx", "paste7Vtx", "paste33Vtx", "paste224Vtx" }) {
        preload.Queue(local(part));
    }
    for (const char* texture :
         { "scenes/shared/spot10_scene/sp10_kabe_02r_35800", "scenes/shared/spot10_scene/sp10_kabe_03r_46300",
           "scenes/shared/spot10_scene/s04_kusa_04_0", "scenes/shared/spot10_scene/s04_kusa_05_2A00" }) {
        preload.Queue(texture);
    }
    for (const char* layer :
         { "cuboid29_tex0", "layer_moved1791_416_0Tex", "layer_extrude0_416_0Tex", "layer_extrude1_416_0Tex" }) {
        preload.Queue(local(layer));
    }

    // These are the largest cold reads. Only request them for layouts with their consumers.
    if (preload.Has(local("moved1790"))) {
        preload.Queue(local("recipe17_tex0"));
        preload.Queue(local("recipe17_tex1"));
    }
    if (preload.Has(local("paste259")) && preload.Has(local("paste260"))) {
        preload.Queue("objects/object_spot06_objects/gLakeHyliaWaterTex");
    }
}

} // namespace SOH::Unbound
