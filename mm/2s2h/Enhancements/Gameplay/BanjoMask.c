#include "global.h"
#include "mods/forms/custom_forms.h"
#include "mods/nei_save.h"

#define BANJO_ALLOC_GFX(gfx, size) GRAPH_ALLOC(gfx, size)
#define BANJO_FINALIZE_MATRIX(gfx) Matrix_Finalize(gfx)
#define BANJO_SETUP_OPA(gfx) Gfx_SetupDL25_Opa(gfx)
#define BANJO_RESOURCE_OWNER "mm"
#define BANJO_SCENE_ID(play) ((play)->sceneId)
#define BANJO_PLAYER_SPEED(player) ((player)->speedXZ)
#define BANJO_SWIMMING_FLAG PLAYER_STATE1_8000000
#define BANJO_MASK_OWNED() Nei_Save()->banjoMaskOwned
#define BANJO_CAN_USE_FORM(player) \
    ((player)->transformation == PLAYER_FORM_HUMAN && CustomForms_ActiveForm() == CUSTOM_FORM_NONE)
#define BANJO_CAN_USE_BASE_BODY(player)                                                                    \
    ((player)->csAction == PLAYER_CSACTION_NONE && (player)->meleeWeaponState == 0 &&                      \
     !((player)->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_TALKING)) &&                            \
     !((player)->stateFlags2 & PLAYER_STATE2_4000))
#define BANJO_CAN_USE_BODY(player) (BANJO_CAN_USE_BASE_BODY(player) && !(player)->heldActor)
#define BANJO_CAN_DRAW_BODY(play, player) \
    (BANJO_CAN_USE_BASE_BODY(player) &&   \
     ((player)->heldActor == NULL || BanjoMask_GetCarryPose((play), (player), NULL) != BANJO_ACTION_NONE))

#include "combo/gameplay/banjo/BanjoMask.inc"
