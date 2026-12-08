#pragma once

#include "MarkerAtlasTexture.h"

namespace ComboRando::SongEvents::Atlas {

struct Region {
    int x, y, width, height;

    ImVec2 Uv(float across, float down) const;
};

#include "SongEventGlyphAtlasData.inc"

inline ImVec2 Region::Uv(float across, float down) const {
    return ImVec2((x + width * across) / kAtlasWidth, (y + height * down) / kAtlasHeight);
}

inline ImTextureID GetTexture(Fast::Fast3dGui& gui, Fast::Interpreter& interpreter) {
    return WorldHud::LoadMarkerAtlas(gui, interpreter, "combo/ui/song-event-glyphs", kAtlasWidth, kAtlasHeight,
                                     kEncodedPng);
}

} // namespace ComboRando::SongEvents::Atlas
