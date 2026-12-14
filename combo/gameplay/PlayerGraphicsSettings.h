#ifndef COMBO_PLAYER_GRAPHICS_SETTINGS_H
#define COMBO_PLAYER_GRAPHICS_SETTINGS_H

#define SWORD_BEAM_LEGACY_CVAR "gEnhancements.SwordBeam"
#define SHADOW_PLAYER_LEGACY_CVAR "gEnhancements.ShadowPlayer"

#define SWORD_BEAM_OOT_CVAR "gEnhancements.Graphics.SwordBeamOoT"
#define SWORD_BEAM_MM_CVAR "gEnhancements.Graphics.SwordBeamMM"
#define SHADOW_PLAYER_OOT_CVAR "gEnhancements.Graphics.ShadowPlayerOoT"
#define SHADOW_PLAYER_MM_CVAR "gEnhancements.Graphics.ShadowPlayerMM"

#define SWORD_BEAM_LABEL "Sword Beam"
#define SWORD_BEAM_TOOLTIP                                                                                         \
    "Slash with a regular sword to fire a free beam. Lock on to aim at a nearby enemy. The selected style adds a " \
    "matching shimmer."
#define SHADOW_PLAYER_LABEL "Shadow Player"
#define SHADOW_PLAYER_TOOLTIP \
    "Give the player a translucent shadow palette, red eye highlights, and a black-and-red shimmer."

typedef enum {
    SWORD_BEAM_OFF,
    SWORD_BEAM_FIERCE_DEITY,
    SWORD_BEAM_SHADOW,
} SwordBeamStyle;

#endif
