#pragma once

#include "CurrentSeasonHud.h"
#include <fast/Fast3dGui.h>
#include <fast/Fast3dWindow.h>
#include <fast/interpreter.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/Archive.h>
#include <ship/resource/archive/ArchiveManager.h>
#include <ship/window/gui/resource/GuiTexture.h>

namespace CurrentSeasonHud {
inline std::shared_ptr<Ship::GuiTexture> DecodeWeatherAtlas(const std::shared_ptr<Ship::File>& file, const char* path) {
    constexpr std::array<stbi_uc, 8> pngSignature{ 137, 80, 78, 71, 13, 10, 26, 10 };
    constexpr size_t maxEncodedBytes = 2 * kAtlasWidth * kAtlasHeight * STBI_rgb_alpha;
    if (!file || !file->Buffer || file->Buffer->size() < pngSignature.size() ||
        file->Buffer->size() > maxEncodedBytes) {
        return {};
    }
    const auto* bytes = reinterpret_cast<const stbi_uc*>(file->Buffer->data());
    const auto length = static_cast<int>(file->Buffer->size());
    int width = 0;
    int height = 0;
    if (!std::equal(pngSignature.begin(), pngSignature.end(), bytes) ||
        !stbi_info_from_memory(bytes, length, &width, &height, nullptr) || width != kAtlasWidth ||
        height != kAtlasHeight) {
        return {};
    }
    auto initData = std::make_shared<Ship::ResourceInitData>();
    initData->Path = path;
    auto texture = std::make_shared<Ship::GuiTexture>(initData);
    texture->Data = stbi_load_from_memory(bytes, length, &texture->Metadata.Width, &texture->Metadata.Height, nullptr,
                                          STBI_rgb_alpha);
    if (!texture->Data || texture->Metadata.Width != kAtlasWidth || texture->Metadata.Height != kAtlasHeight) {
        return {};
    }
    texture->DataSize = kAtlasWidth * kAtlasHeight * STBI_rgb_alpha;
    return texture;
}

inline ImTextureID LoadWeatherTexture(const std::shared_ptr<Fast::Fast3dGui>& gui, int season) {
    if (!gui || !HasGraphic(season)) {
        return {};
    }
    auto* context = Ship::Context::GetRawInstance();
    auto resources = context ? context->GetResourceManager() : nullptr;
    auto archives = resources ? resources->GetArchiveManager() : nullptr;
    if (!archives) {
        return {};
    }
    static struct {
        std::weak_ptr<Fast::Fast3dGui> gui;
        std::weak_ptr<Ship::ArchiveManager> archives;
        uint64_t revision;
        std::array<bool, kSeasons.size()> loaded;
    } cache{};
    const auto revision = archives->GetMountRevision();
    if (cache.gui.lock() != gui || cache.archives.lock() != archives || cache.revision != revision) {
        for (const auto& art : kSeasons) {
            gui->UnloadTexture(art.archivePath);
        }
        cache = { gui, archives, revision, {} };
    }

    const auto* path = kSeasons[season].archivePath;
    if (!cache.loaded[season]) {
        auto window = std::dynamic_pointer_cast<Fast::Fast3dWindow>(context->GetWindow());
        auto renderer = window ? window->GetInterpreterWeak().lock() : nullptr;
        if (!renderer) {
            return {};
        }
        cache.loaded[season] = true;
        // Later mounts override the packaged art. A malformed replacement can fall back to the next layer.
        const auto layers = archives->GetArchives();
        for (auto layer = layers->rbegin(); layer != layers->rend(); ++layer) {
            if (!(*layer)->HasFile(path)) {
                continue;
            }
            if (const auto texture = DecodeWeatherAtlas((*layer)->LoadFile(path), path)) {
                gui->LoadTextureFromResource(path, texture);
                renderer->GetCurrentRenderingAPI()->SetSamplerParameters(0, true, 0, 0);
                break;
            }
        }
    }
    return gui->GetTextureByName(path);
}
} // namespace CurrentSeasonHud
