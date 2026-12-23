#ifndef COMBO_MEDALLION_APPEARANCE_H
#define COMBO_MEDALLION_APPEARANCE_H

/* Save-stable cosmetic identifiers, deliberately independent of spell state. */
typedef enum {
    MEDALLION_APPEARANCE_NONE = 0,
    MEDALLION_APPEARANCE_WATER = 1,
    MEDALLION_APPEARANCE_LIGHT = 2,
    MEDALLION_APPEARANCE_SPIRIT = 3,
    MEDALLION_APPEARANCE_WIND = 4,
    MEDALLION_APPEARANCE_SHADOW = 5,
    MEDALLION_APPEARANCE_FIRE = 6
} MedallionAppearance;

#define MEDALLION_COSMETIC_NO_EYE_FLAMES 1u
#define MEDALLION_COSMETIC_NO_FOOTSTEPS 2u
#define MEDALLION_COSMETIC_FLAGS_MASK 3u

static inline unsigned MedallionAppearance_MaskFor(int form) {
    return form >= MEDALLION_APPEARANCE_WATER && form <= MEDALLION_APPEARANCE_FIRE ? 1u << (form - 1) : 0u;
}

static inline int MedallionAppearance_Resolve(int selected, unsigned ownershipMask) {
    return (ownershipMask & MedallionAppearance_MaskFor(selected)) ? selected : MEDALLION_APPEARANCE_NONE;
}

static inline int MedallionAppearance_ResolveVisible(int selected, unsigned ownershipMask, int localHuman,
                                                     int gameplayActive) {
    return localHuman && !gameplayActive ? MedallionAppearance_Resolve(selected, ownershipMask)
                                         : MEDALLION_APPEARANCE_NONE;
}

/* Existing idle/body material IDs; no cast-phase or gameplay state changes. */
static inline int MedallionAppearance_Material(int form) {
    switch (form) {
        case MEDALLION_APPEARANCE_WATER:
            return 1;
        case MEDALLION_APPEARANCE_LIGHT:
            return 2;
        case MEDALLION_APPEARANCE_SPIRIT:
            return 3;
        case MEDALLION_APPEARANCE_WIND:
            return 5;
        case MEDALLION_APPEARANCE_SHADOW:
            return 6;
        case MEDALLION_APPEARANCE_FIRE:
            return 10;
        default:
            return 0;
    }
}

static inline int MedallionAppearance_UsesWaterFootsteps(int resolved, unsigned flags) {
    return resolved == MEDALLION_APPEARANCE_WATER && !(flags & MEDALLION_COSMETIC_NO_FOOTSTEPS);
}

#endif
