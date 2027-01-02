#pragma once

#include <stdbool.h>

typedef enum HudLayoutId {
    HUD_LAYOUT_HEARTS,
    HUD_LAYOUT_MAGIC,
    HUD_LAYOUT_A,
    HUD_LAYOUT_B,
    HUD_LAYOUT_C_UP,
    HUD_LAYOUT_C_LEFT,
    HUD_LAYOUT_C_DOWN,
    HUD_LAYOUT_C_RIGHT,
    HUD_LAYOUT_DPAD,
    HUD_LAYOUT_START,
    HUD_LAYOUT_MINIMAP,
    HUD_LAYOUT_RUPEES,
    HUD_LAYOUT_KEYS,
    HUD_LAYOUT_TIMER,
    HUD_LAYOUT_HAZARD_TIMER,
    HUD_LAYOUT_MINIGAME,
    HUD_LAYOUT_CARROTS,
    HUD_LAYOUT_CLOCK,
    HUD_LAYOUT_SKULLTULAS,
    HUD_LAYOUT_STONE_OF_AGONY,
    HUD_LAYOUT_GAMEPLAY_TIMER,
    HUD_LAYOUT_MAP_TITLE,
    HUD_LAYOUT_BOSS_TITLE,
    HUD_LAYOUT_ENEMY_HEALTH,
    HUD_LAYOUT_CURRENT_SEASON,
    HUD_LAYOUT_MUSIC_NOTIFICATION,
    HUD_LAYOUT_ITEM_NOTIFICATION,
    HUD_LAYOUT_COUNT,
} HudLayoutId;

#ifdef __cplusplus
extern "C" {
#endif

// Record the rectangle in native HUD units after its anchor has been applied.
bool OotHudLayout_IsEditing(void);
void OotHudLayout_BeginFrame(void);
void OotHudLayout_Record(HudLayoutId id, float x, float y, float width, float height);

bool MmHudLayout_IsEditing(void);
void MmHudLayout_BeginFrame(void);
void MmHudLayout_Record(HudLayoutId id, float x, float y, float width, float height);

#ifdef __cplusplus
}
#endif
