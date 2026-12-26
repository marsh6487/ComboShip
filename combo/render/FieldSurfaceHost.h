#pragma once

#include "fast/FieldSurfaceMaterial.h"
#include "libultraship/bridge/consolevariablebridge.h"

// Included after the native global.h. Bracket only an explicitly known ice
// or waterfall display list. Native geometry and collision are never edited.
static inline int FieldSurface_BeginActor(Gfx** cursor, unsigned mode, unsigned brightness, unsigned tick,
                                          int paused) {
    const char* setting = (mode & FIELD_SURFACE_ICE) ? FIELD_SURFACE_ICE_CVAR : FIELD_SURFACE_FALL_CVAR;
    if (!cursor || !*cursor || !CVarGetInteger(setting, 0))
        return 0;
    unsigned flags = (brightness > 511 ? 511 : brightness) | FIELD_SURFACE_ACTOR | FIELD_SURFACE_ONLY | mode;
    if (paused)
        flags |= 1024;
    gSPFieldGrass((*cursor)++, 7, flags, tick);
    return 1;
}

static inline void FieldSurface_EndActor(Gfx** cursor, int active) {
    if (active)
        gSPFieldGrass((*cursor)++, 8, 0, 0);
}
