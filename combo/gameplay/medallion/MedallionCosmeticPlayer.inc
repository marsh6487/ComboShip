/* Included after the six spell implementations in each native player TU.
 * These read-only queries deliberately never activate or update a spell. */
static int MedallionCosmeticAppearance(PlayState* play, Player* p) {
    if (!play || !p || p != GET_PLAYER(play) || gSaveContext.gameMode != GAMEMODE_NORMAL ||
        (unsigned)gSaveContext.fileNum >= 3u || !HydroHuman(p)) {
        return MEDALLION_APPEARANCE_NONE;
    }

    /* Gameplay forms own their presentation, including the activation phase.
     * Leave the saved cosmetic alone so it resumes automatically on exit. */
    if (Hydromancer_IsActive(p) || LuminaryActive(p) || SoulweaverActive(p) ||
        ZephyrActive(p) || NightstalkerActive(p) || PyrebornActive(p)) {
        return MEDALLION_APPEARANCE_NONE;
    }

    const int selected = Nei_Save()->medallionAppearance;
    unsigned ownership = 0;
    switch (selected) {
        case MEDALLION_APPEARANCE_WATER:  if (HydroOwned()) ownership = MedallionAppearance_MaskFor(selected); break;
        case MEDALLION_APPEARANCE_LIGHT:  if (LuminaryOwned()) ownership = MedallionAppearance_MaskFor(selected); break;
        case MEDALLION_APPEARANCE_SPIRIT: if (SoulweaverOwned()) ownership = MedallionAppearance_MaskFor(selected); break;
        case MEDALLION_APPEARANCE_WIND:   if (ZephyrOwned()) ownership = MedallionAppearance_MaskFor(selected); break;
        case MEDALLION_APPEARANCE_SHADOW: if (NightstalkerOwned()) ownership = MedallionAppearance_MaskFor(selected); break;
        case MEDALLION_APPEARANCE_FIRE:   if (PyrebornOwned()) ownership = MedallionAppearance_MaskFor(selected); break;
        default: break;
    }
    return MedallionAppearance_Resolve(selected, ownership);
}

static int MedallionCosmeticWaterSteps(Player* p) {
    return MedallionAppearance_UsesWaterFootsteps(MedallionCosmeticAppearance(gPlayState, p),
                                                 Nei_Save()->medallionCosmeticFlags);
}
