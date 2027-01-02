#pragma once

#include "ultra64.h"
#include "fast/FieldSurfaceMaterial.h"

#define MM_FIELD_GRASS_CVAR(name) "gEnhancements.Graphics.FieldGrass." name
#define MM_FIELD_WATER_CVAR(name) "gEnhancements.Graphics.FieldWater." name

#ifdef __cplusplus
extern "C" {
#endif
struct PlayState;
int MMFieldEffects_IsOutdoorScene(int scene);
int MMFieldEffects_IsClockTown(int scene);
void MMFieldEffects_Reset(void);
void MMFieldEffects_Update(struct PlayState* play);
// The room scopes must remain balanced and be confined to their own display list.
int MMFieldGrass_Begin(struct PlayState* play, Gfx** cursor);
void MMFieldGrass_End(Gfx** cursor);
int MMFieldWater_IsSummerDry(const struct PlayState* play);
int MMFieldWater_BeginRoom(struct PlayState* play, Gfx** cursor, int room);
// For explicitly reviewed actor display lists containing water only.
int MMFieldWater_BeginActor(struct PlayState* play, Gfx** cursor);
int MMFieldWater_BeginWoodfall(struct PlayState* play, Gfx** cursor, int poison, int opaque);
int MMFieldSurface_BeginActor(struct PlayState* play, Gfx** cursor, unsigned mode);
void MMFieldWater_End(Gfx** cursor);
#ifdef __cplusplus
}
#endif
