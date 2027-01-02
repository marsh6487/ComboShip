#pragma once

#include "LivingFileSelectIcons.h"
#include <string_view>
#include <string>
#include <unordered_map>

#ifdef COMBO_BUILD
#include <ship/resource/CrossRMRegistry.h>
#include <ship/resource/ResourceManager.h>
#endif

namespace LivingFileIcons {
// G_SETTIMG checks OTR signatures only on even addresses. Literal string
// merging is not guaranteed to preserve that alignment, and a temporary
// std::string would expire before deferred Fast3D draws the frame.
inline const char* StableTexturePath(std::string_view path) {
    struct alignas(2) StoredPath {
        char text[512] = {};
    };
    if (path.size() >= sizeof(StoredPath::text))
        return nullptr;
    // References to mapped values survive unordered_map rehash. All paths
    // are process-lifetime aligned storage, including native and routed keys.
    static std::unordered_map<std::string, StoredPath> paths;
    auto [entry, inserted] = paths.try_emplace(std::string(path));
    if (inserted)
        std::memcpy(entry->second.text, path.data(), path.size());
    return entry->second.text;
}

// Prefer the native owner for companion-game textures, so an OoT/MM pack is
// looked up with that owner's current Alt asset mode. The other game may be
// dormant: this query touches only mounted resource archives, never gameplay.
template <typename Available> void ResolveIcons(Icons& icons, bool ootHost, Available local) {
#ifdef COMBO_BUILD
    auto routed = [](const char* owner, const char* path) -> const char* {
        const auto manager = Ship::CrossRMRegistry::Get(owner);
        if (!manager || !manager->GetArchiveManager())
            return nullptr;
        const auto archives = manager->GetArchiveManager();
        const std::string key(path + 7);
        const auto exists = [&](const std::string& name) {
            return archives->HasFile(name) || archives->HasFile(name + ".meta");
        };
        if (!exists(key) && !(manager->IsAltAssetsEnabled() && exists("alt/" + key)))
            return nullptr;
        return StableTexturePath(std::string("__OTR__@") + owner + ":" + key);
    };
#endif
    for (auto& icon : icons) {
        if (!icon.path)
            continue;
        const std::string_view path(icon.path);
#ifdef COMBO_BUILD
        const bool ootPath = path.starts_with("__OTR__textures/icon_item_static/") ||
                             path.starts_with("__OTR__textures/icon_item_24_static/");
        const bool mmPath =
            path.starts_with("__OTR__icon_item_static_yar/") || path.starts_with("__OTR__icon_item_24_static_yar/");
        if ((ootHost && mmPath) || (!ootHost && ootPath) ||
            path == "__OTR__textures/icon_item_custom/gItemIconShieldOfIkanaTex") {
            if (const char* ownerPath = routed(ootPath ? "oot" : "mm", icon.path)) {
                icon.path = ownerPath;
                continue;
            }
        }
#endif
        if (local(icon.path)) {
            icon.path = StableTexturePath(path);
            continue;
        }
#ifdef COMBO_BUILD
        // Shared custom art can be present only in the peer's pack or newer
        // shipped archive. Fall back only by exact resource identity.
        if (const char* ownerPath = routed(ootHost ? "mm" : "oot", icon.path)) {
            icon.path = ownerPath;
            continue;
        }
#endif
        // Ikana's dedicated key is the native MM Mirror Shield art, not
        // OoT's different Mirror Shield. Older archives predate its alias.
        if (path == "__OTR__textures/icon_item_custom/gItemIconShieldOfIkanaTex") {
            constexpr char fallback[] = "__OTR__icon_item_static_yar/gItemIconMirrorShieldTex";
#ifdef COMBO_BUILD
            if (const char* ownerPath = routed("mm", fallback)) {
                icon.path = ownerPath;
                continue;
            }
#endif
            if (local(fallback)) {
                icon.path = StableTexturePath(fallback);
                continue;
            }
        }
        icon.path = nullptr;
    }
    icons.erase(std::remove_if(icons.begin(), icons.end(), [](const auto& icon) { return !icon.path; }), icons.end());
}
} // namespace LivingFileIcons
