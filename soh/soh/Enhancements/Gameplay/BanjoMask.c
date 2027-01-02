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
#define BANJO_CAN_USE_FORM(player) (!TransformMasks_IsTransformedAny())
#define BANJO_CAN_DRAW_INTERACTION(player)                                                   \
    ((player)->csAction == 0 && (player)->unk_6AD == 0 && (player)->meleeWeaponState == 0 && \
     !((player)->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_ON_HORSE)) &&             \
     !((player)->stateFlags2 & (PLAYER_STATE2_DISABLE_DRAW | PLAYER_STATE2_FROZEN | PLAYER_STATE2_CRAWLING)))
#define BANJO_CAN_USE_BASE_BODY(player) \
    (BANJO_CAN_DRAW_INTERACTION(player) && !((player)->stateFlags1 & PLAYER_STATE1_IN_CUTSCENE))
#define BANJO_CAN_USE_BODY(player) (BANJO_CAN_USE_BASE_BODY(player) && !(player)->heldActor)
#define BANJO_CAN_DRAW_BODY(play, player) \
    (BANJO_CAN_USE_BASE_BODY(player) &&   \
     ((player)->heldActor == NULL || BanjoMask_GetCarryPose((play), (player), NULL) != BANJO_ACTION_NONE))

#include "combo/gameplay/banjo/BanjoHdMotion.h"

void Player_Action_Talk(Player* player, PlayState* play);
void Player_Action_WaitForPutAway(Player* player, PlayState* play);
void Player_SetupTalk(PlayState* play, Player* player);
void Player_Action_80845EF8(Player* player, PlayState* play);
void Player_Action_8084E6D4(Player* player, PlayState* play);
extern Vec3f sGetItemRefPos;
#define BANJO_GET_ITEM_REFERENCE sGetItemRefPos

static BanjoActionPose BanjoHostInteraction(const Player* player, float* phase) {
    if (!BANJO_CAN_DRAW_INTERACTION(player)) {
        return BANJO_ACTION_NONE;
    }
    if (player->actionFunc == Player_Action_80845EF8) {
        *phase = BanjoInteractionPhase(player->skelAnime.curFrame, player->skelAnime.animLength - 1.0f);
        return player->doorDirection < 0 ? BANJO_ACTION_DOOR_LEFT : BANJO_ACTION_DOOR_RIGHT;
    }
    if (player->actionFunc == Player_Action_8084E6D4) {
        if (player->av2.actionVar2 == 0) {
            return BANJO_ACTION_WAIT;
        }
        *phase = BanjoInteractionPhase(player->skelAnime.curFrame, 21.0f);
        return BANJO_ACTION_PRESENT_ITEM;
    }
    if (player->actionFunc == Player_Action_Talk ||
        (player->actionFunc == Player_Action_WaitForPutAway && player->afterPutAwayFunc == Player_SetupTalk)) {
        return BANJO_ACTION_WAIT;
    }
    return BANJO_ACTION_NONE;
}

#include "combo/gameplay/banjo/BanjoMask.inc"
