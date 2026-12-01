#pragma once

#include <string.h>

#define DARUNIAS_JOY_MUSIC_PREFIX "custom/music/darunias-joy/"
#define DARUNIAS_JOY_ENABLED_CVAR "gAudioEditor.DaruniasJoy"
#define DARUNIAS_JOY_OOT_FONT_PREFIX "custom/fonts/darunias-joy/"
#define DARUNIAS_JOY_OOT_FONT_COUNT 38

static inline int DaruniasJoy_IsTrack(const char* path) {
    return strncmp(path, DARUNIAS_JOY_MUSIC_PREFIX, sizeof(DARUNIAS_JOY_MUSIC_PREFIX) - 1) == 0;
}

static inline int DaruniasJoy_IsOotFont(const char* path) {
    return strncmp(path, DARUNIAS_JOY_OOT_FONT_PREFIX, sizeof(DARUNIAS_JOY_OOT_FONT_PREFIX) - 1) == 0;
}

static inline int DaruniasJoy_CompareCustomTracks(const void* a, const void* b) {
    const char* left = *(char* const*)a;
    const char* right = *(char* const*)b;
    // Keep existing custom IDs when the built-in pack is added.
    int packOrder = DaruniasJoy_IsTrack(left) - DaruniasJoy_IsTrack(right);
    return packOrder != 0 ? packOrder : strcmp(left, right);
}

#ifdef __cplusplus
namespace DaruniasJoy {
inline constexpr char kCreditsLabel[] = "Sequences by Darunia's Joy contributors";
inline constexpr char kCreditsUrl[] = "https://github.com/DaruniasJoy/OoT-Custom-Sequences#credits";

template <typename Pool> Pool VisiblePool(const Pool& pool, bool enabled) {
    if (enabled) {
        return pool;
    }
    Pool visible;
    for (auto* sequence : pool) {
        if (!sequence->daruniasJoy) {
            visible.insert(visible.end(), sequence);
        }
    }
    return visible;
}
} // namespace DaruniasJoy
#endif
