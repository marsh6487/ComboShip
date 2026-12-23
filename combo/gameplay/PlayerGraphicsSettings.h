#ifndef COMBO_PLAYER_GRAPHICS_SETTINGS_H
#define COMBO_PLAYER_GRAPHICS_SETTINGS_H

#define SWORD_BEAM_LEGACY_CVAR "gEnhancements.SwordBeam"
#define SHADOW_PLAYER_LEGACY_CVAR "gEnhancements.ShadowPlayer"

#define SWORD_BEAM_OOT_CVAR "gEnhancements.Graphics.SwordBeamOoT"
#define SWORD_BEAM_MM_CVAR "gEnhancements.Graphics.SwordBeamMM"
#define SHADOW_PLAYER_OOT_CVAR "gEnhancements.Graphics.ShadowPlayerOoT"
#define SHADOW_PLAYER_MM_CVAR "gEnhancements.Graphics.ShadowPlayerMM"
#define SPIRITUAL_STONE_VFX_OOT_CVAR "gEnhancements.Graphics.SpiritualStoneVfxOoT"
#define SPIRITUAL_STONE_VFX_MM_CVAR "gEnhancements.Graphics.SpiritualStoneVfxMM"
#define SPIRITUAL_STONE_VFX_LABEL "Spiritual Stone VFX"
#define SPIRITUAL_STONE_VFX_TOOLTIP                                                                            \
    "Show the elemental shimmer only while an owned Spiritual Stone passive is enabled; intensifies when the " \
    "corresponding speed bonus is used."
#define HYDROMANCER_PREVIEW_OOT_CVAR "gEnhancements.Graphics.HydromancerPreviewOoT"
#define HYDROMANCER_PREVIEW_MM_CVAR "gEnhancements.Graphics.HydromancerPreviewMM"
#define HYDROMANCER_PREVIEW_LABEL "Hydromancer Material Preview"
#define HYDROMANCER_PREVIEW_TOOLTIP                                                                                  \
    "Visual-only flowing water material with luminous aqua eyes. No scene copy or extra draw pass. Does not change " \
    "SW97 spells."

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
