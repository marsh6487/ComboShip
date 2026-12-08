#pragma once

#include <fast/Fast3dGui.h>
#include <fast/interpreter.h>
#include <ship/window/gui/resource/GuiTexture.h>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace WorldHud {

inline ImTextureID LoadMarkerAtlas(Fast::Fast3dGui& gui, Fast::Interpreter& interpreter, const char* name, int width,
                                   int height, std::span<const std::string_view> encoded) {
    if (!gui.HasTextureByName(name)) {
        constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::vector<stbi_uc> png;
        png.reserve(encoded.size() * 72);
        uint32_t accumulated = 0;
        unsigned bits = 0;
        for (const auto line : encoded) {
            for (char c : line) {
                const auto index = alphabet.find(c);
                if (index == std::string_view::npos) {
                    continue;
                }
                accumulated = (accumulated << 6) | static_cast<uint32_t>(index);
                bits += 6;
                if (bits >= 8) {
                    bits -= 8;
                    png.push_back(static_cast<stbi_uc>(accumulated >> bits));
                }
            }
        }

        auto texture = std::make_shared<Ship::GuiTexture>();
        texture->Data = stbi_load_from_memory(png.data(), static_cast<int>(png.size()), &texture->Metadata.Width,
                                              &texture->Metadata.Height, nullptr, STBI_rgb_alpha);
        if (!texture->Data || texture->Metadata.Width != width || texture->Metadata.Height != height) {
            return {};
        }
        texture->DataSize = width * height * 4;
        gui.LoadTextureFromResource(name, texture);
        // The upload leaves the atlas selected. Linear sampling smooths its movement between pixels.
        interpreter.GetCurrentRenderingAPI()->SetSamplerParameters(0, true, 0, 0);
    }
    return gui.GetTextureByName(name);
}

} // namespace WorldHud
