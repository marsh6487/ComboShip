#ifndef COMBO_PLAYER_GRAPHICS_PREFERENCES_H
#define COMBO_PLAYER_GRAPHICS_PREFERENCES_H

#include "PlayerGraphicsSettings.h"
#include <libultraship/bridge/consolevariablebridge.h>

// Existing configurations supply the default for each game until its own
// preference is set. Explicit Off values override the legacy setting.
static inline int SwordBeam_GetLegacyStyle(void) {
    const int style = CVarGetInteger(SWORD_BEAM_LEGACY_CVAR, SWORD_BEAM_OFF);
    return style >= SWORD_BEAM_OFF && style <= SWORD_BEAM_SHADOW ? style : SWORD_BEAM_OFF;
}

static inline int SwordBeam_GetStyle(const char* cvar) {
    const int style = CVarGetInteger(cvar, SwordBeam_GetLegacyStyle());
    return style >= SWORD_BEAM_OFF && style <= SWORD_BEAM_SHADOW ? style : SWORD_BEAM_OFF;
}

static inline int ShadowPlayer_GetLegacyEnabled(void) {
    return CVarGetInteger(SHADOW_PLAYER_LEGACY_CVAR, 0) != 0;
}

#endif
