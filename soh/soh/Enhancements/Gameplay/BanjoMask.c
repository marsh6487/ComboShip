#include "global.h"
#include "mods/transformation_masks/transformation_masks.h"

#define BANJO_ALLOC_GFX(gfx, size) Graph_Alloc(gfx, size)
#define BANJO_FINALIZE_MATRIX(gfx) MATRIX_NEWMTX(gfx)
#define BANJO_SETUP_OPA(gfx) Gfx_SetupDL_25Opa(gfx)
#define BANJO_RESOURCE_OWNER "oot"
#define BANJO_SCENE_ID(play) ((play)->sceneNum)
#define BANJO_PLAYER_SPEED(player) ((player)->linearVelocity)
#define BANJO_SWIMMING_FLAG PLAYER_STATE1_IN_WATER
#define BANJO_MASK_OWNED() Flags_GetRandomizerInf(RAND_INF_OBTAINED_BANJO_MASK)
#define BANJO_CAN_USE_BODY(player)                                                                                   \
    ((player)->csAction == 0 && (player)->unk_6AD == 0 && (player)->meleeWeaponState == 0 && !(player)->heldActor && \
     !((player)->stateFlags1 &                                                                                       \
       (PLAYER_STATE1_DEAD | PLAYER_STATE1_SHIELDING | PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_IN_CUTSCENE)) &&       \
     !((player)->stateFlags2 & (PLAYER_STATE2_DISABLE_DRAW | PLAYER_STATE2_FROZEN | PLAYER_STATE2_CRAWLING)) &&      \
     !TransformMasks_IsTransformedAny())

#include "combo/gameplay/banjo/BanjoMask.inc"
