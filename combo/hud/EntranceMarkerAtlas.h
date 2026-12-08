#pragma once

#include "MarkerAtlasTexture.h"
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>

namespace ComboRando::EntranceMarkers::Atlas {

struct Region {
    int x, y, width, height;

    ImVec2 Uv(float across, float down) const;
};

struct Icon {
    Region region;
    Region glint;
};

struct Alias {
    std::string_view label;
    std::size_t icon;
};

struct Glyph {
    uint32_t codepoint;
    int left, top, advance;
    Region outline;
    Region face;
};

struct Kerning {
    uint16_t pair;
    int adjust;
};

#include "EntranceMarkerAtlasData.inc"

inline ImVec2 Region::Uv(float across, float down) const {
    return ImVec2((x + width * across) / kAtlasWidth, (y + height * down) / kAtlasHeight);
}

inline ImTextureID GetTexture(Fast::Fast3dGui& gui, Fast::Interpreter& interpreter) {
    return WorldHud::LoadMarkerAtlas(gui, interpreter, "combo/ui/entrance-marker-glyphs", kAtlasWidth, kAtlasHeight,
                                     kEncodedPng);
}

inline const Icon* FindIcon(std::string_view destinationLabel) {
    std::string key;
    key.reserve(destinationLabel.size());
    for (char ch : destinationLabel) {
        if (ch >= 'A' && ch <= 'Z')
            key.push_back(ch + ('a' - 'A'));
        else if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))
            key.push_back(ch);
    }

    const auto lookup = [](std::string_view name) -> const Icon* {
        const auto match =
            std::lower_bound(std::begin(kAliases), std::end(kAliases), name,
                             [](const Alias& alias, std::string_view label) { return alias.label < label; });
        return match != std::end(kAliases) && match->label == name ? &kIcons[match->icon] : nullptr;
    };
    if (const auto* icon = lookup(key))
        return icon;
    constexpr std::string_view suffix = "entrance";
    const std::string_view name = key;
    return name.ends_with(suffix) ? lookup(name.substr(0, name.size() - suffix.size())) : nullptr;
}

inline uint32_t ReadCodepoint(std::string_view& text) {
    const auto first = static_cast<uint8_t>(text.front());
    text.remove_prefix(1);
    if (first < 0x80)
        return first == '\'' ? 0x2019 : first;

    uint32_t codepoint;
    unsigned continuation;
    if (first >= 0xC2 && first <= 0xDF) {
        codepoint = first & 0x1F;
        continuation = 1;
    } else if (first >= 0xE0 && first <= 0xEF) {
        codepoint = first & 0x0F;
        continuation = 2;
    } else if (first >= 0xF0 && first <= 0xF4) {
        codepoint = first & 0x07;
        continuation = 3;
    } else {
        return '?';
    }
    if (text.size() < continuation)
        return '?';
    for (unsigned i = 0; i < continuation; ++i) {
        const auto byte = static_cast<uint8_t>(text[i]);
        if ((byte & 0xC0) != 0x80)
            return '?';
        codepoint = (codepoint << 6) | (byte & 0x3F);
    }
    text.remove_prefix(continuation);
    return codepoint;
}

inline const Glyph& FindGlyph(uint32_t codepoint) {
    const auto glyph = std::lower_bound(std::begin(kGlyphs), std::end(kGlyphs), codepoint,
                                        [](const Glyph& entry, uint32_t code) { return entry.codepoint < code; });
    if (glyph != std::end(kGlyphs) && glyph->codepoint == codepoint)
        return *glyph;
    static_assert(kGlyphs['?' - ' '].codepoint == '?');
    return kGlyphs['?' - ' '];
}

inline int KerningOffset(uint32_t previous, uint32_t next) {
    if (previous > 127 || next > 127)
        return 0;
    const auto pair = static_cast<uint16_t>((previous << 8) | next);
    const auto kerning = std::lower_bound(std::begin(kKerning), std::end(kKerning), pair,
                                          [](const Kerning& entry, uint16_t key) { return entry.pair < key; });
    return kerning != std::end(kKerning) && kerning->pair == pair ? kerning->adjust : 0;
}

template <typename Visit> inline void VisitLabel(std::string_view text, Visit&& visit) {
    uint32_t previous = 0;
    int pen = 0;
    while (!text.empty()) {
        const auto& glyph = FindGlyph(ReadCodepoint(text));
        pen += KerningOffset(previous, glyph.codepoint);
        if (glyph.outline.width > 0)
            visit(glyph, pen / 64.0f + glyph.left);
        pen += glyph.advance;
        previous = glyph.codepoint;
    }
}

struct LabelBounds {
    float left = std::numeric_limits<float>::infinity();
    float right = -std::numeric_limits<float>::infinity();
    int top = std::numeric_limits<int>::max();
    int bottom = std::numeric_limits<int>::min();
};

inline LabelBounds MeasureLabel(std::string_view text) {
    LabelBounds bounds;
    VisitLabel(text, [&](const Glyph& glyph, float x) {
        bounds.left = std::min(bounds.left, x);
        bounds.right = std::max(bounds.right, x + glyph.outline.width);
        bounds.top = std::min(bounds.top, glyph.top);
        bounds.bottom = std::max(bounds.bottom, glyph.top + glyph.outline.height);
    });
    return bounds;
}

inline float LabelWidth(std::string_view text) {
    const auto bounds = MeasureLabel(text);
    return std::max(0.0f, bounds.right - bounds.left);
}

inline void DrawLabel(ImDrawList* draw, ImTextureID texture, std::string_view text, float x, float centerY, float texel,
                      float alpha) {
    const auto bounds = MeasureLabel(text);
    if (bounds.right <= bounds.left)
        return;
    const float baseline = centerY - (bounds.top + bounds.bottom) * texel * 0.5f;
    const auto opacity = static_cast<unsigned>(255.f * std::clamp(alpha, 0.f, 1.f) + 0.5f);
    const ImU32 tint = IM_COL32(255, 255, 255, opacity);
    for (const auto layer : { &Glyph::outline, &Glyph::face }) {
        VisitLabel(text, [&](const Glyph& glyph, float inkX) {
            const Region& region = glyph.*layer;
            const ImVec2 topLeft(x + (inkX - bounds.left) * texel, baseline + glyph.top * texel);
            draw->AddImage(texture, topLeft,
                           ImVec2(topLeft.x + region.width * texel, topLeft.y + region.height * texel),
                           region.Uv(0.f, 0.f), region.Uv(1.f, 1.f), tint);
        });
    }
}

} // namespace ComboRando::EntranceMarkers::Atlas
