#pragma once

/*
 * Boundary doubles for extracted Player_UseItem tests which never activate
 * alternate SW97 spells. Returning zero preserves normal item dispatch.
 * Active-form handling remains covered by the dedicated medallion suites.
 */
#define MEDALLION_ITEM_INACTIVE(name)                                          \
  static inline int name(PlayState *play, Player *p, s32 item) {               \
    (void)play;                                                                \
    (void)p;                                                                   \
    (void)item;                                                                \
    return 0;                                                                  \
  }

MEDALLION_ITEM_INACTIVE(FormChoice_Request)
MEDALLION_ITEM_INACTIVE(PyrebornUseItem)
MEDALLION_ITEM_INACTIVE(NightstalkerUseItem)
MEDALLION_ITEM_INACTIVE(ZephyrUseItem)
MEDALLION_ITEM_INACTIVE(SoulweaverUseItem)
MEDALLION_ITEM_INACTIVE(LuminaryUseItem)
MEDALLION_ITEM_INACTIVE(HydroUseItem)
#undef MEDALLION_ITEM_INACTIVE
