// Included by each game's native FlexLOD drawing code.
#include "DinTwoHandPose.h"

#include "DinTwoHandRigs.h"

static void DinTwoHand_Prepare(PlayState* play, const void* actor, void** skeleton, const Vec3s* table,
                               DinTwoHandDraw* draw) {
    if (play == NULL || skeleton == NULL || table == NULL || actor == NULL || actor != GET_PLAYER(play))
        return;

    const Player* player = actor;
    if (table != player->skelAnime.jointTable || player->skelAnime.limbCount != PLAYER_LIMB_MAX ||
        player->csAction != PLAYER_CSACTION_NONE || play->csCtx.state != CS_STATE_IDLE ||
        player->actor.scale.y <= 0.0f || player->heldItemAction != player->itemAction ||
        player->rightHandType != PLAYER_MODELTYPE_RH_CLOSED || (player->stateFlags1 & PLAYER_STATE1_CARRYING_ACTOR) ||
        !DIN_TWO_HAND_HUMAN(player))
        return;

    const s16 action = player->heldItemAction;
    if (action != DIN_TWO_HAND_SWORD && action != PLAYER_IA_HAMMER && action != PLAYER_IA_DEKU_STICK &&
        action != PLAYER_IA_ROD_FIRE && action != PLAYER_IA_ROD_ICE && action != PLAYER_IA_ROD_LIGHT)
        return;

    // Both arm chains are siblings and use the same upper-body matrix.
    s16 offsets[6][3];
    for (int i = 0; i < 6; i++) {
        const LodLimb* limb = DIN_TWO_HAND_LIMB(skeleton[SEASONAL_IDLE_FIRST_ARM - 1 + i]);
        if (limb == NULL)
            return;
        offsets[i][0] = limb->jointPos.x;
        offsets[i][1] = limb->jointPos.y;
        offsets[i][2] = limb->jointPos.z;
    }

    const int index = DinTwoHand_RigIndex(offsets);
    if (index < 0)
        return;
    const DinTwoHandRig* rig = &sDinTwoHandRigs[index];

    DinGripVec joints[6];
    for (int i = 0; i < 6; i++) {
        const Vec3s rot = table[SEASONAL_IDLE_FIRST_ARM + i];
        draw->arm[i] = (DinGripRotation){ rot.x, rot.y, rot.z };
        joints[i] = (DinGripVec){ offsets[i][0], offsets[i][1], offsets[i][2] };
    }

    // Fitted sword frames have already passed through the native walk/run mixer.
    // A second reach solve can alternate between a straight elbow and a rejected
    // solution. Keep the mixed pose intact, including the loop boundary.
    if (action == DIN_TWO_HAND_SWORD && !player->meleeWeaponState &&
        DinGrip_HasSwordContact(joints, rig->adult, draw->arm))
        return;

    DinGrip_Retarget(joints, rig->adult, player->meleeWeaponState != 0, draw);
}
