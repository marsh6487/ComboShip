#pragma once
#include "NotificationBannerDraw.h"
#include <fast/Fast3dGui.h>
#include <fast/resource/type/Texture.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#ifdef COMBO_BUILD
#include "../ComboResolve.h"
#include "../menu/ComboItemDrawABI.h"
#include <ship/resource/CrossRMRegistry.h>
#endif

namespace ComboNotification {
#ifdef COMBO_BUILD
inline Icon FromInfo(const CwItemIconInfo& info, int owner) {
    Icon result{ info.path ? info.path : "", owner };
    if (info.hasColor)
        for (int i = 0; i < 4; ++i)
            result.tint[i] = info.color[i] / 255.f;
    return result;
}
#endif
inline Icon FindIcon(int host, int owner, const char* name, const char* fallback) {
#ifdef COMBO_BUILD
    if (owner < 0) {
        const std::string s = name ? name : "";
        owner = s.ends_with(" (MM)") ? 1 : s.ends_with(" (OOT)") ? 0 : host;
    }
    auto fn = reinterpret_cast<Fn_GetItemIconInfo>(Combo_ResolveSym(
        owner == 0 ? "soh" : "2ship", owner == 0 ? "OOT_GetSeedItemIconInfo" : "MM_GetSeedItemIconInfo"));
    if (fn) {
        for (const char* candidate : { name, fallback }) {
            if (!candidate || !*candidate)
                continue;
            std::string clean = candidate;
            if (clean.ends_with(" (MM)"))
                clean.resize(clean.size() - 5);
            else if (clean.ends_with(" (OOT)"))
                clean.resize(clean.size() - 6);
            CwItemIconInfo info{};
            if (fn(clean.c_str(), &info) == 1 && info.path)
                return FromInfo(info, owner);
        }
    }
#endif
    return {};
}
inline Texture ResolveTexture(const std::shared_ptr<Fast::Fast3dGui>& gui, const Icon& icon, const char* legacy,
                              int host) {
    std::string path = icon.path.empty() ? (legacy ? legacy : "") : icon.path;
    if (path.empty())
        return {};
    const ImVec4 tint(icon.tint[0], icon.tint[1], icon.tint[2], icon.tint[3]);
    int owner = icon.owner < 0 ? host : icon.owner;
    if (owner == host && gui->HasTextureByName(path))
        return { gui->GetTextureByName(path), gui->GetTextureSize(path), tint };
    if (!path.starts_with("__OTR__"))
        return {};
    path.erase(0, 7);
    if (path.starts_with("@oot:")) {
        owner = 0;
        path.erase(0, 5);
    } else if (path.starts_with("@mm:")) {
        owner = 1;
        path.erase(0, 4);
    }
    const std::string key = "ComboReceipt:" + std::to_string(owner) + ":" + path;
    if (!gui->HasTextureByName(key)) {
        auto manager = Ship::Context::GetRawInstance()->GetResourceManager();
#ifdef COMBO_BUILD
        if (owner != host)
            manager = Ship::CrossRMRegistry::Get(owner == 0 ? "oot" : "mm");
#endif
        if (!manager)
            return {};
        try {
            auto tex = std::dynamic_pointer_cast<Fast::Texture>(manager->LoadResource(path, false));
            if (tex && tex->ImageData && tex->Width > 0 && tex->Height > 0)
                gui->LoadGuiTexture(key, *tex);
        } catch (...) { return {}; }
    }
    return { gui->GetTextureByName(key), gui->GetTextureSize(key), tint };
}
} // namespace ComboNotification
