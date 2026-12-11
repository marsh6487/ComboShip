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
#define BANJO_CAN_DRAW_INTERACTION(player)                                            \
    ((player)->csAction == PLAYER_CSACTION_NONE && (player)->meleeWeaponState == 0 && \
     !((player)->stateFlags1 & PLAYER_STATE1_DEAD) && !((player)->stateFlags2 & PLAYER_STATE2_4000))
#define BANJO_CAN_USE_BASE_BODY(player) \
    (BANJO_CAN_DRAW_INTERACTION(player) && !((player)->stateFlags1 & PLAYER_STATE1_TALKING))
#define BANJO_CAN_USE_BODY(player) (BANJO_CAN_USE_BASE_BODY(player) && !(player)->heldActor)
#define BANJO_CAN_DRAW_BODY(play, player) \
    (BANJO_CAN_USE_BASE_BODY(player) &&   \
     ((player)->heldActor == NULL || BanjoMask_GetCarryPose((play), (player), NULL) != BANJO_ACTION_NONE))

#include "combo/gameplay/banjo/BanjoHdMotion.h"

void Player_Action_Talk(Player* player, PlayState* play);
void Player_Action_WaitForPutAway(Player* player, PlayState* play);
void Player_SetupTalk(PlayState* play, Player* player);
void Player_Action_36(Player* player, PlayState* play);
void Player_Action_65(Player* player, PlayState* play);
extern Vec3f sPlayerGetItemRefPos;
#define BANJO_GET_ITEM_REFERENCE sPlayerGetItemRefPos

static BanjoActionPose BanjoHostInteraction(const Player* player, float* phase) {
    if (!BANJO_CAN_DRAW_INTERACTION(player)) {
        return BANJO_ACTION_NONE;
    }
    if (player->actionFunc == Player_Action_36) {
        *phase = BanjoInteractionPhase(player->skelAnime.curFrame, player->skelAnime.animLength - 1.0f);
        return player->doorDirection < 0 ? BANJO_ACTION_DOOR_LEFT : BANJO_ACTION_DOOR_RIGHT;
    }
    if (player->actionFunc == Player_Action_65) {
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
