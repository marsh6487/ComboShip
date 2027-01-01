#pragma once

#include "NotificationBannerState.h"
#include <imgui.h>
#include <vector>
#include <utility>

namespace ComboNotification {
struct Texture {
    ImTextureID id = {};
    ImVec2 size = { 0, 0 };
    ImVec4 tint = { 1, 1, 1, 1 };
    const char* fallback = nullptr; // Only for known items with unavailable art.
};
inline ImU32 Color(float r, float g, float b, float a) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(Unit(r), Unit(g), Unit(b), Unit(a)));
}
inline ImU32 Fade(ImVec4 color, float alpha) {
    return Color(color.x, color.y, color.z, color.w * alpha);
}
inline float Width(ImFont* font, float size, const std::string& text) {
    return font->CalcTextSizeA(size, 100000.0f, 0.0f, text.c_str()).x;
}
inline void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImVec4 col, float alpha, const std::string& text,
                 float right) {
    if (text.empty() || right <= pos.x)
        return;
    const float fit = Width(font, size, text);
    if (fit > right - pos.x)
        size *= std::max(.65f, (right - pos.x) / fit);
    const ImVec4 clip(pos.x, pos.y, right, pos.y + size + 2.0f);
    dl->AddText(font, size, ImVec2(pos.x + 1, pos.y + 1), Color(0, 0, 0, .8f * alpha), text.c_str(), nullptr, 0, &clip);
    dl->AddText(font, size, pos, Fade(col, alpha), text.c_str(), nullptr, 0, &clip);
}
// Each independently placed category draws into the non-interactive foreground list.
// Existing settings control corner, size, duration and opacity. Only explicit scene/item cards
// survive True Hidden UI; generic notices keep their original text colors and never intercept input.
template <typename Option, typename Resolve>
void Draw(const std::vector<Option>& notifications, int position, float configuredSize, float opacity, bool hidden,
          Resolve resolve, ImVec2 min, ImVec2 max, int dx, int dy, Kind kind, bool showItems = true,
          bool showMusic = true) {
    if (position < 0 || position >= 4 || notifications.empty())
        return;
    auto* vp = ImGui::GetMainViewport();
    auto* dl = ImGui::GetForegroundDrawList(vp);
    ImFont* font = ImGui::GetFont();
    const float width = max.x - min.x, height = max.y - min.y;
    const auto placement = Place(min.x, min.y, width, height, position, configuredSize, dx, dy, kind);
    const float scale = placement.scale;
    const float titleSize = 23.0f * scale, labelSize = 12.0f * scale;
    const float available = placement.width;
    if (available < 90 || height < 40)
        return;
    const float cardW = std::min(410.0f * scale, available);
    const bool right = position == 1 || position == 3;
    const bool bottom = position >= 2;
    float y = placement.y + (bottom ? placement.height : 0);
    const float end = bottom ? min.y : max.y;
    const float background = Unit(opacity);
    for (auto it = notifications.rbegin(); it != notifications.rend(); ++it) {
        const auto& n = *it;
        if ((n.kind != kind && !(kind == Kind::Item && n.kind == Kind::Generic)) || !Visible(n.kind, hidden) ||
            !BannerEnabled(n.kind, showItems, showMusic) || n.remainingTime <= 0)
            continue;
        const bool modern = n.kind != Kind::Generic;
        const bool music = n.kind == Kind::Music;
        const float alpha = Alpha(n.elapsed, n.remainingTime);
        const float h = (modern ? 70.0f : 42.0f) * scale;
        const float w =
            modern
                ? cardW
                : std::min(available, 25.0f * scale +
                                          Width(font, titleSize * .82f, n.prefix + " " + n.message + " " + n.suffix) +
                                          (n.itemIcon ? 34 * scale : 0));
        const float top = bottom ? y - h : y;
        if ((bottom && top < end) || (!bottom && top + h > end))
            break;
        y += (bottom ? -1 : 1) * (h + 5.0f * scale);
        if (alpha <= 0)
            continue;
        const float slide = (right ? 1 : -1) * 12 * scale * (1 - Ease(n.elapsed / .46f));
        const float left = std::clamp(placement.x + (right ? placement.width - w : 0) + slide, min.x, max.x - w);
        const float x2 = left + w, y2 = top + h;
        dl->PushClipRect(min, max, true);
        if (!modern) {
            dl->AddRectFilled(ImVec2(left, top), ImVec2(x2, y2), Color(0, 0, 0, background * alpha), 4);
            float x = left + 10 * scale;
            if (n.itemIcon) {
                auto tex = resolve(n);
                if (tex.id) {
                    dl->AddImage(tex.id, ImVec2(x, top + 5 * scale), ImVec2(x + 32 * scale, top + 37 * scale),
                                 ImVec2(0, 0), ImVec2(1, 1), Fade(tex.tint, alpha));
                    x += 36 * scale;
                }
            }
            const float fs = titleSize * .82f;
            for (const auto& part : { std::pair{ &n.prefix, n.prefixColor }, std::pair{ &n.message, n.messageColor },
                                      std::pair{ &n.suffix, n.suffixColor } }) {
                if (part.first->empty())
                    continue;
                Text(dl, font, fs, ImVec2(x, top + (h - fs) / 2), part.second, alpha, *part.first, x2 - 6 * scale);
                x += Width(font, fs, *part.first) + 4 * scale;
            }
            dl->PopClipRect();
            continue;
        }
        const ImVec4 accent = music ? ImVec4(.32f, .88f, .94f, 1) : ImVec4(.961f, .820f, .608f, 1);
        const float bg = std::min(1.0f, background * (music ? 2.0f : 1.88f)) * alpha;
        const auto shade = [&](float a) {
            return Color(music ? .012f : .027f, music ? .023f : .047f, music ? .039f : .063f, a * bg);
        };
        if (music) {
            // Keep a deep, nearly opaque backdrop behind the entire title, even
            // against snow, sky, and bright effects. Retain the soft outer edge.
            const float textEdge = std::max(left, x2 - 20 * scale);
            dl->AddRectFilledMultiColor(ImVec2(left, top), ImVec2(textEdge, y2), shade(1), shade(.98f), shade(.98f),
                                        shade(1));
            dl->AddRectFilledMultiColor(ImVec2(textEdge, top), ImVec2(x2, y2), shade(.98f), shade(.76f), shade(.76f),
                                        shade(.98f));
        } else {
            const float mid = left + w * .52f, fade = left + w * .72f;
            dl->AddRectFilledMultiColor(ImVec2(left, top), ImVec2(mid, y2), shade(1), shade(.90f), shade(.90f),
                                        shade(1));
            dl->AddRectFilledMultiColor(ImVec2(mid, top), ImVec2(fade, y2), shade(.90f), shade(.54f), shade(.54f),
                                        shade(.90f));
            dl->AddRectFilledMultiColor(ImVec2(fade, top), ImVec2(x2, y2), shade(.54f), shade(0), shade(0),
                                        shade(.54f));
        }
        dl->AddRectFilledMultiColor(ImVec2(left, top), ImVec2(x2, top + scale), Color(1, 1, 1, .25f * alpha), 0, 0,
                                    Color(1, 1, 1, .25f * alpha));
        dl->AddRectFilled(ImVec2(left, top + 12 * scale), ImVec2(left + 2 * scale, y2 - 12 * scale),
                          Fade(accent, alpha), scale);
        const float line = w * Ease((n.elapsed - .12f) / .65f);
        dl->AddRectFilledMultiColor(ImVec2(left, y2 - scale), ImVec2(left + line, y2), Fade(accent, alpha * .85f), 0, 0,
                                    Fade(accent, alpha * .85f));
        const float glint = Unit((n.elapsed - .15f) / .72f);
        if (glint > 0 && glint < 1) {
            const float gx = left + line * .68f * glint, ga = alpha * std::sin(glint * 3.14159265f);
            dl->AddRectFilledMultiColor(ImVec2(gx, y2 - 2 * scale), ImVec2(gx + 27 * scale, y2), 0, Color(1, 1, 1, ga),
                                        Color(1, 1, 1, ga), 0);
            dl->AddRectFilledMultiColor(ImVec2(gx + 27 * scale, y2 - 2 * scale), ImVec2(gx + 54 * scale, y2),
                                        Color(1, 1, 1, ga), 0, 0, Color(1, 1, 1, ga));
        }
        const float tile = 44 * scale, tx = left + 12 * scale, ty = top + (h - tile) * .5f;
        dl->AddRectFilled(ImVec2(tx, ty), ImVec2(tx + tile, ty + tile), Color(1, 1, 1, .075f * alpha), 10 * scale);
        if (music) {
            for (int i = 0; i < 11; ++i) {
                const float bx = tx + tile * .5f + (i - 5) * 3.1f * scale;
                const float half = 13.5f * scale * n.bars[i], cy = ty + tile * .5f;
                dl->AddRectFilled(ImVec2(bx - 2 * scale, cy - half - scale), ImVec2(bx + 2 * scale, cy + half + scale),
                                  Fade(accent, alpha * .13f), 2 * scale);
                dl->AddRectFilled(ImVec2(bx - .9f * scale, cy - half), ImVec2(bx + .9f * scale, cy + half),
                                  Fade(accent, alpha * (.55f + .45f * n.bars[i])), scale);
            }
        } else {
            auto tex = resolve(n);
            if (tex.id && tex.size.x > 0 && tex.size.y > 0) {
                const float fit = 36 * scale / std::max(tex.size.x, tex.size.y);
                const ImVec2 size(tex.size.x * fit, tex.size.y * fit);
                const ImVec2 p(tx + (tile - size.x) * .5f, ty + (tile - size.y) * .5f);
                dl->AddImage(tex.id, p, ImVec2(p.x + size.x, p.y + size.y), ImVec2(0, 0), ImVec2(1, 1),
                             Fade(tex.tint, alpha));
            } else if (tex.fallback) {
                // Known item without a mounted texture: retain its identity and
                // denomination tint without displaying an unrelated symbol.
                const float fs = 10 * scale;
                const std::string label = tex.fallback;
                const float x = tx + (tile - Width(font, fs, label)) * .5f;
                Text(dl, font, fs, ImVec2(x, ty + (tile - fs) * .5f), tex.tint, alpha, label, tx + tile);
            } else {
                // A missing/unsupported resource must never submit a null texture or incorrect item sprite.
                const float cx = tx + tile * .5f, cy = ty + tile * .5f, d = 9 * scale;
                dl->AddQuad(ImVec2(cx, cy - d), ImVec2(cx + d, cy), ImVec2(cx, cy + d), ImVec2(cx - d, cy),
                            Fade(accent, alpha), 2 * scale);
            }
        }
        const float reveal = Ease((n.elapsed - .12f) / .44f);
        const float textX = tx + tile + 14 * scale + 6 * scale * (1 - reveal);
        const float textRight = x2 - 20 * scale;
        const float textAlpha = alpha * reveal;
        const ImVec4 white(1, 1, 1, 1), secondary(.77f, .80f, .82f, 1);
        if (music) {
            const bool subtitle = !n.suffix.empty();
            const float mainY = top + (h - titleSize - (subtitle ? labelSize + 4 * scale : 0)) * .5f;
            Text(dl, font, titleSize, ImVec2(textX, mainY), white, textAlpha, n.message, textRight);
            if (subtitle)
                Text(dl, font, labelSize, ImVec2(textX, mainY + titleSize + 4 * scale), secondary, textAlpha, n.suffix,
                     textRight);
        } else {
            const float mainY = top + (h - titleSize - labelSize - 4 * scale) * .5f;
            Text(dl, font, labelSize, ImVec2(textX, mainY), accent, textAlpha, "ITEM ACQUIRED", textRight);
            const std::string& name = n.suffix.empty() ? n.message : n.suffix;
            Text(dl, font, titleSize, ImVec2(textX, mainY + labelSize + 4 * scale), white, textAlpha, name, textRight);
        }
        dl->PopClipRect();
    }
}
} // namespace ComboNotification
