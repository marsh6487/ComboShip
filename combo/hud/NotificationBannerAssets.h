#pragma once
#include "NotificationBannerDraw.h"
#include "NotificationPickupIcons.h"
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
    for (const char* candidate : { name, fallback }) {
        if (!candidate || !*candidate)
            continue;
        std::string clean = candidate;
        const bool mm = clean.ends_with(" (MM)");
        const bool oot = clean.ends_with(" (OOT)");
        const int game = owner >= 0 ? owner : mm ? 1 : oot ? 0 : host;
        if (mm || oot)
            clean.resize(clean.size() - (mm ? 5 : 6));
        if (auto icon = PickupIcon(game, clean); !icon.path.empty())
            return icon;
#ifdef COMBO_BUILD
        auto fn = reinterpret_cast<Fn_GetItemIconInfo>(Combo_ResolveSym(
            game == 0 ? "soh" : "2ship", game == 0 ? "OOT_GetSeedItemIconInfo" : "MM_GetSeedItemIconInfo"));
        CwItemIconInfo info{};
        if (fn && fn(clean.c_str(), &info) == 1 && info.path)
            return FromInfo(info, game);
#endif
    }
    return {};
}
inline bool Usable(const Texture& texture) {
    return texture.id && texture.size.x > 0 && texture.size.y > 0;
}

inline bool HasGuiPixels(const Fast::Texture& texture) {
    if (!texture.ImageData || !texture.Width || !texture.Height)
        return false;
    const size_t pixels = size_t(texture.Width) * texture.Height;
    size_t bytes = 0;
    if (texture.Flags & TEX_FLAG_LOAD_AS_RAW) {
        if (texture.Type == Fast::TextureType::Palette8bpp)
            return false;
        bytes = pixels * 4;
    } else {
        switch (texture.Type) {
            case Fast::TextureType::RGBA32bpp:
                bytes = pixels * 4;
                break;
            case Fast::TextureType::RGBA16bpp:
            case Fast::TextureType::GrayscaleAlpha16bpp:
                bytes = pixels * 2;
                break;
            case Fast::TextureType::GrayscaleAlpha8bpp:
            case Fast::TextureType::Grayscale8bpp:
                bytes = pixels;
                break;
            case Fast::TextureType::GrayscaleAlpha4bpp:
            case Fast::TextureType::Grayscale4bpp:
                if (pixels % 2)
                    return false;
                bytes = pixels / 2;
                break;
            default:
                return false;
        }
    }
    return bytes <= texture.ImageDataSize;
}

inline const char* PickupFallback(std::string_view path) {
    if (path.ends_with("/gRupeeCounterIconTex"))
        return "RUPEE";
    if (path.ends_with("/gHeartFullTex") || path.ends_with("/gQuestIconHeartContainerTex") ||
        path.ends_with("/gQuestIconHeartPieceTex") || path.ends_with("/gQuestIconPieceOfHeartTex"))
        return "HEART";
    if (path.ends_with("/gItemIconDekuSeedsTex"))
        return "SEEDS";
    return nullptr;
}

inline Texture ResolveTexture(const std::shared_ptr<Fast::Fast3dGui>& gui, const Icon& icon, const char* legacy,
                              int host) {
    std::string path = icon.path.empty() ? (legacy ? legacy : "") : icon.path;
    if (path.empty())
        return {};
    const ImVec4 tint(icon.tint[0], icon.tint[1], icon.tint[2], icon.tint[3]);
    int owner = icon.owner < 0 ? host : icon.owner;
    auto cached = [&](const std::string& key) -> Texture {
        if (!gui->HasTextureByName(key))
            return {};
        return { gui->GetTextureByName(key), gui->GetTextureSize(key), tint };
    };
    const std::string original = path;
    if (path.starts_with("__OTR__"))
        path.erase(0, 7);
    if (path.starts_with("@oot:")) {
        owner = 0;
        path.erase(0, 5);
    } else if (path.starts_with("@mm:")) {
        owner = 1;
        path.erase(0, 4);
    } else if (path.starts_with("textures/icon_item_static/") || path.starts_with("textures/icon_item_24_static/") ||
               path.starts_with("textures/parameter_static/")) {
        owner = 0;
    } else if (path.starts_with("icon_item_static_yar/") || path.starts_with("icon_item_24_static_yar/") ||
               path.starts_with("parameter_static/")) {
        owner = 1;
    }

    // A borrowed GUI name is optional. Membership does not guarantee a live
    // texture, and the owner can differ from the foreground game's archive.
    if (owner == host) {
        auto result = cached(original);
        if (Usable(result))
            return result;
    }
    const char* fallback = PickupFallback(path);
    const bool resourcePath = original.starts_with("__OTR__") || original.starts_with("@oot:") ||
                              original.starts_with("@mm:") || path.find('/') != std::string::npos;
    if (!resourcePath)
        return {};
    auto load = [&](const std::string& resource, int bank) -> Texture {
        const std::string key = "ComboReceipt:" + std::to_string(bank) + ":" + resource;
        auto ready = cached(key);
        if (Usable(ready))
            return ready;
        // Only delete entries owned by this loader. An invalid borrowed name
        // belongs to its original GUI owner.
        if (gui->HasTextureByName(key))
            gui->UnloadTexture(key);
        auto local = Ship::Context::GetRawInstance()->GetResourceManager();
        auto manager = local;
#ifdef COMBO_BUILD
        if (bank != host)
            manager = Ship::CrossRMRegistry::Get(bank == 0 ? "oot" : "mm");
#endif
        // The normal lookup honors Alt and mod load order. A malformed or
        // unsupported Alt must not permanently hide a valid native icon.
        auto tryManager = [&](const auto& rm) -> Texture {
            if (!rm)
                return {};
            for (bool exact : { false, true }) {
                try {
                    auto tex = std::dynamic_pointer_cast<Fast::Texture>(rm->LoadResource(resource, exact));
                    if (tex && HasGuiPixels(*tex)) {
                        gui->LoadGuiTexture(key, *tex);
                        auto result = cached(key);
                        if (Usable(result))
                            return result;
                        if (gui->HasTextureByName(key))
                            gui->UnloadTexture(key);
                    }
                } catch (...) {
                    if (gui->HasTextureByName(key))
                        gui->UnloadTexture(key);
                }
            }
            return {};
        };
        if (auto result = tryManager(manager); Usable(result))
            return result;
        // A compatible bank may have been mounted under the local manager.
        if (local != manager)
            return tryManager(local);
        return {};
    };
    if (auto result = load(path, owner); Usable(result))
        return result;
    // Identical native collectible symbols in each game. Keep their receipt
    // tint but permit the other installed bank if the primary one is absent.
    if (fallback && std::string_view(fallback) != "SEEDS") {
        const auto leaf = path.substr(path.rfind('/') + 1);
        const bool hud = leaf == "gHeartFullTex" || leaf == "gRupeeCounterIconTex";
        const int other = 1 - owner;
        std::string alternate = hud ? (other ? "parameter_static/" : "textures/parameter_static/")
                                    : (other ? "icon_item_24_static_yar/" : "textures/icon_item_24_static/");
        if (leaf == "gQuestIconPieceOfHeartTex" || leaf == "gQuestIconHeartPieceTex")
            alternate += other ? "gQuestIconPieceOfHeartTex" : "gQuestIconHeartPieceTex";
        else
            alternate += leaf;
        if (auto result = load(alternate, other); Usable(result))
            return result;
    }
    return { {}, { 0, 0 }, tint, fallback };
}

template <typename Option>
Texture ResolveReceiptTexture(const std::shared_ptr<Fast::Fast3dGui>& gui, const Option& n, int host) {
    auto result = ResolveTexture(gui, n.icon, n.itemIcon, host);
    if (Usable(result) || n.kind != Kind::Item)
        return result;
    // Some native receipts only carry the canonical grant name. Resolve the
    // named pickup explicitly if the direct icon failed or was absent.
    const auto named = FindIcon(host, n.icon.owner, n.suffix.c_str(), n.message.c_str());
    if (!named.path.empty() && named.path != n.icon.path) {
        auto resolved = ResolveTexture(gui, named, nullptr, host);
        if (Usable(resolved) || resolved.fallback)
            return resolved;
    }
    return result;
}
} // namespace ComboNotification
