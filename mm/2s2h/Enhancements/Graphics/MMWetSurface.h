#pragma once

#include "ultra64.h"

#define MM_WET_SURFACE_CVAR "gEnhancements.Graphics.DynamicSurfaceWetness"

#ifdef __cplusplus
extern "C" {
#endif

struct PlayState;
void MMWetSurface_Update(struct PlayState* play);
void MMWetSurface_Reset(void);
// Only bracket native opaque scene and room geometry. Returning false means
// nothing was submitted; the caller must then omit the matching End and Draw.
int MMWetSurface_Begin(struct PlayState* play, Gfx** cursor);
void MMWetSurface_End(Gfx** cursor);
void MMWetSurface_Draw(Gfx** cursor);

#ifdef __cplusplus
}
#endif
