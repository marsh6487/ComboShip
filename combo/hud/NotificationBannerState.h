#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace ComboNotification {
enum class Kind { Generic, Music, Item };
inline constexpr char kItemBannerCvar[] = "gCombo.Hud.ItemNotificationBanners";
inline constexpr char kMusicBannerCvar[] = "gAudioEditor.SeqNameNotification";
inline constexpr bool BannerEnabled(Kind kind, bool showItems, bool showMusic) {
    return kind == Kind::Generic || (kind == Kind::Item ? showItems : showMusic);
}
struct Icon {
    std::string path;
    int owner = -1; // -1 = current game's archive, 0 = OoT, 1 = MM
    std::array<float, 4> tint = { 1, 1, 1, 1 };
};
struct Placement {
    float x, y, width, height, scale;
    int offsetX, offsetY;
};
inline const char* OffsetX(int host, Kind kind) {
    if (kind == Kind::Music)
        return host == 0 ? "gCombo.Hud.Notifications.Oot.Music.X" : "gCombo.Hud.Notifications.Mm.Music.X";
    return host == 0 ? "gCombo.Hud.Notifications.Oot.Item.X" : "gCombo.Hud.Notifications.Mm.Item.X";
}
inline const char* OffsetY(int host, Kind kind) {
    if (kind == Kind::Music)
        return host == 0 ? "gCombo.Hud.Notifications.Oot.Music.Y" : "gCombo.Hud.Notifications.Mm.Music.Y";
    return host == 0 ? "gCombo.Hud.Notifications.Oot.Item.Y" : "gCombo.Hud.Notifications.Mm.Item.Y";
}
inline int Corner(int configured, Kind kind) {
    return configured >= 0 && configured < 4 && kind == Kind::Music ? configured ^ 2 : configured;
}
// Reserve two modern cards so the saved placement does not jump as receipts arrive.
inline Placement Place(float x, float y, float width, float height, int corner, float size, int dx, int dy, Kind kind) {
    const float scale = std::clamp(size / 1.8f, .55f, 2.8f);
    const float margin = std::min(30.0f, width * .045f);
    const float w = std::max(0.f, std::min(410.f * scale, width - 2 * margin));
    const float h = std::max(0.f, std::min((kind == Kind::Item    ? 145.f
                                            : kind == Kind::Music ? 70.f
                                                                  : 42.f) *
                                               scale,
                                           height - 2 * margin));
    const float ax = corner % 2 ? width - margin - w : margin;
    const float ay = corner >= 2 ? height - margin - h : margin;
    const float px = std::clamp(ax + width * dx / 1000.f, 0.f, std::max(0.f, width - w));
    const float py = std::clamp(ay + height * dy / 1000.f, 0.f, std::max(0.f, height - h));
    return { x + px,
             y + py,
             w,
             h,
             scale,
             width > 0 ? int(std::round((px - ax) * 1000.f / width)) : 0,
             height > 0 ? int(std::round((py - ay) * 1000.f / height)) : 0 };
}
inline bool Visible(Kind kind, bool hidden) {
    return !hidden || kind == Kind::Music || kind == Kind::Item;
}
inline float Unit(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}
inline float Ease(float v) {
    v = Unit(v);
    return v * v * (3.0f - 2.0f * v);
}
inline float Alpha(float age, float remaining) {
    return Ease(age / 0.46f) * Ease(remaining / 0.87f);
}
inline float BarTarget(int i, float t) {
    const float center = 1.0f - std::abs(i - 5) / 7.5f;
    const float surge = .5f + .5f * std::sin(4.25f * t - .62f * i + .48f * std::sin(t * 2.1f));
    const float detail = .5f + .5f * std::sin((6.3f + i * .29f) * t + i * 1.1f);
    const float ripple = .5f + .5f * std::sin(10.7f * t + i * 2.03f + std::sin(t * 2.7f + i));
    const float pulse = std::pow(.5f + .5f * std::sin(t * 3.8f - .21f * i), 3.0f);
    return Unit(.13f + center * (.22f + .28f * surge + .19f * detail + .14f * ripple + .17f * pulse));
}
inline void StepBars(std::array<float, 11>& levels, float age, float delta) {
    for (int i = 0; i < 11; ++i) {
        const float target = BarTarget(i, age);
        const float rate = target > levels[i] ? 15.0f : 8.0f;
        levels[i] += (target - levels[i]) * (1.0f - std::exp(-rate * std::clamp(delta, 0.0f, .06f)));
    }
}
} // namespace ComboNotification
