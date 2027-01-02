#pragma once

/*
 * These native lifetime fixtures never activate SW97 spells, but must still
 * execute every real Player_Init / Player_Destroy reset call. Record each
 * request and owner without inventing active spell state.
 */
static unsigned sMedallionFixtureResetCount[6];
static Player *sMedallionFixtureResetOwner[6];

#define MEDALLION_RESET_INACTIVE(name, slot)                                   \
  static inline void name(Player *p) {                                         \
    ++sMedallionFixtureResetCount[slot];                                       \
    sMedallionFixtureResetOwner[slot] = p;                                     \
  }
MEDALLION_RESET_INACTIVE(PyrebornReset, 0)
MEDALLION_RESET_INACTIVE(NightstalkerReset, 1)
MEDALLION_RESET_INACTIVE(ZephyrReset, 2)
MEDALLION_RESET_INACTIVE(SoulweaverReset, 3)
MEDALLION_RESET_INACTIVE(LuminaryReset, 4)
MEDALLION_RESET_INACTIVE(HydroReset, 5)
#undef MEDALLION_RESET_INACTIVE
