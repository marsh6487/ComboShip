#pragma once

#include <libultraship/bridge/consolevariablebridge.h>
#include "HudLayoutNative.h"

// Offsets are in native HUD pixels, independent of aspect ratio and game mode.
// Zero preserves the original card position and animation.
#define MM_MAP_TITLE_X "gCombo.Hud.Mm.MapTitle.X"
#define MM_MAP_TITLE_Y "gCombo.Hud.Mm.MapTitle.Y"
#define MM_BOSS_TITLE_X "gCombo.Hud.Mm.BossTitle.X"
#define MM_BOSS_TITLE_Y "gCombo.Hud.Mm.BossTitle.Y"

static inline const char* MmTitleCard_XKey(HudLayoutId id) {
    return id == HUD_LAYOUT_BOSS_TITLE ? MM_BOSS_TITLE_X : MM_MAP_TITLE_X;
}

static inline const char* MmTitleCard_YKey(HudLayoutId id) {
    return id == HUD_LAYOUT_BOSS_TITLE ? MM_BOSS_TITLE_Y : MM_MAP_TITLE_Y;
}

static inline int MmTitleCard_ClampOffset(int value, int limit) {
    return value < -limit ? -limit : value > limit ? limit : value;
}

static inline int MmTitleCard_OffsetX(HudLayoutId id) {
    return MmTitleCard_ClampOffset(CVarGetInteger(MmTitleCard_XKey(id), 0), 320);
}

static inline int MmTitleCard_OffsetY(HudLayoutId id) {
    return MmTitleCard_ClampOffset(CVarGetInteger(MmTitleCard_YKey(id), 0), 240);
}
