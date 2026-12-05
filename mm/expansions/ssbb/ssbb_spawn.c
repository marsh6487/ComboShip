#include "expansions/ssbb/ssbb_spawn.h"
#include "../../../combo/gameplay/CrossoverMeshInterpolation.h"
#include "expansions/ssbb/actors/ssbb_thunder_jolt.h"
#include "expansions/ssbb/ssbb_action_defs.h"
#include "expansions/ssbb/ssbb_anim.h"
#include "expansions/ssbb/characters/pikachu_ssbb_all_anims.h"
#include "expansions/ssbb/characters/pikachu_ssbb_register.h"
#include "expansions/ssbb/characters/pikachu_ssbb_tex.h"

#define PIKACHU_MODEL_SCALE 0.014f

static SSBBCharacterInstance sPikachu;
static s32 sPikachuDefinition = -1;
static SSBBActionId sPikachuAttack = SSBB_ACT_MAX;
static f32 sPikachuAttackFrame;
static ColliderCylinder sPikachuStrike;
static s32 sPikachuStrikeReady;
static s32 sPikachuStrikeConnected;

static ColliderCylinderInit sPikachuStrikeInit = {
    { COL_MATERIAL_NONE, AT_ON | AT_TYPE_PLAYER, AC_NONE, OC1_NONE, OC2_NONE, COLSHAPE_CYLINDER },
    { ELEM_MATERIAL_UNK0, { DMG_SWORD, 0, 4 }, { 0, 0, 0 }, ATELEM_ON | ATELEM_SFX_WOOD, ACELEM_NONE, OCELEM_NONE },
    { 15, 18, 0, { 0, 0, 0 } },
};

bool Player_IsZTargeting(Player* player);

s32 PikachuForm_IsSelected(void) {
    return CVarGetInteger("gBrokenItems.Enabled", 0) && CVarGetInteger("gPikachuMode", 0) &&
           !CVarGetInteger("gSm64Mario", 0) && Nei_Save()->pokeballOwned && PikachuForm_HasAnimations();
}

void PikachuForm_Destroy(PlayState* play) {
    if (sPikachuStrikeReady) {
        Collider_DestroyCylinder(play, &sPikachuStrike);
        sPikachuStrikeReady = false;
    }
    sPikachuAttack = SSBB_ACT_MAX;
    if (sPikachu.initialized) {
        SSBBSkin_Destroy(sPikachu.def->skinMesh);
        if (sPikachu.jointTable != NULL) {
            ZELDA_ARENA_FREE_DEBUG(sPikachu.jointTable);
        }
        memset(&sPikachu, 0, sizeof(sPikachu));
    }
}

static s32 PikachuForm_Init(PlayState* play) {
    if (!sPikachu.initialized) {
        if (sPikachuDefinition < 0) {
            sPikachuDefinition = pikachu_ssbb_Register();
        }
        SSBBChar_Init(&sPikachu, sPikachuDefinition, play);
        if (!sPikachu.initialized) {
            return false;
        }
        sPikachu.def->scale = PIKACHU_MODEL_SCALE;
        sPikachu.def->skinMesh->useDefinitionScale = true;
        sPikachu.def->skinMesh->materialDL = pikachu_ssbb_mat_main;
        sPikachu.ssbbAnim = PikachuForm_GetAnimation(PIKA_ANIM_WAIT1);
    }
    return true;
}

static s32 PikachuForm_CanReplacePlayer(PlayState* play, Player* player) {
    return player != NULL && player == GET_PLAYER(play) && player->transformation == PLAYER_FORM_HUMAN &&
           PikachuForm_IsSelected() && gSaveContext.gameMode == GAMEMODE_NORMAL &&
           !(player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_FIRST_PERSON)) && !Player_InCsMode(play);
}

static s32 PikachuForm_CanFight(PlayState* play, Player* player) {
    // Native states for ledge climb/hang, item get, and damage knockback.
    const u32 blocking = PLAYER_STATE1_4 | PLAYER_STATE1_200000 | PLAYER_STATE1_400 | PLAYER_STATE1_4000000;
    return !Player_InBlockingCsMode(play, player) && Message_GetState(&play->msgCtx) == TEXT_STATE_NONE &&
           !(play->actorCtx.flags & ACTORCTX_FLAG_PICTO_BOX_ON) && player->rideActor == NULL &&
           CustomForms_ActiveForm() == CUSTOM_FORM_NONE &&
           !(player->stateFlags1 &
             (PLAYER_STATE1_INPUT_DISABLED | PLAYER_STATE1_TALKING | PLAYER_STATE1_CARRYING_ACTOR |
              PLAYER_STATE1_IN_WATER | PLAYER_STATE1_SHIELDING | blocking));
}

static SSBBActionId PikachuForm_AttackForButton(Player* player, u16 button) {
    const s32 grounded = (player->actor.bgCheckFlags & BGCHECKFLAG_GROUND) != 0;
    if (button & BTN_B) {
        return grounded ? SSBB_ACT_SPECIAL_N : SSBB_ACT_SPECIAL_N_AIR;
    }
    return grounded ? SSBB_ACT_ATTACK_JAB : SSBB_ACT_ATTACK_NAIR;
}

static const struct SSBBAnim* PikachuForm_AttackClip(Player* player, u16 button) {
    const SSBBActionDef* attack = SSBBAction_Get(PikachuForm_AttackForButton(player, button));
    return PikachuForm_GetAnimation(attack->animId);
}

u16 PikachuForm_FilterInput(PlayState* play, Player* player, Input* input) {
    const u16 attackButtons = BTN_A | BTN_B;
    if (!((input->cur.button | input->press.button) & attackButtons) || !PikachuForm_CanReplacePlayer(play, player) ||
        !PikachuForm_CanFight(play, player)) {
        return 0;
    }

    u16 owned = 0;
    const u16 doAction = play->interfaceCtx.aButtonDoAction;
    const u32 interactFlags =
        PLAYER_STATE2_CAN_ACCEPT_TALK_OFFER | PLAYER_STATE2_1 | PLAYER_STATE2_4 | PLAYER_STATE2_10000;
    // Keep stock A prompts for talking, checking, holding, climbing and opening doors.
    if ((doAction == DO_ACTION_NONE || doAction == DO_ACTION_ATTACK) && player->doorType == PLAYER_DOORTYPE_NONE &&
        !(player->stateFlags2 & interactFlags) &&
        !(player->interactRangeActor != NULL && player->getItemId < GI_NONE) &&
        PikachuForm_AttackClip(player, BTN_A) != NULL) {
        owned |= BTN_A;
    }
    if (PikachuForm_AttackClip(player, BTN_B) != NULL) {
        owned |= BTN_B;
    }

    const u16 pressed = input->press.button & owned;
    input->cur.button &= ~owned;
    input->press.button &= ~owned;
    input->rel.button &= ~owned;
    return pressed;
}

static const struct SSBBAnim* PikachuForm_RestClip(void) {
    const struct SSBBAnim* idle = PikachuForm_GetAnimation(PIKA_ANIM_WAIT2);
    if (idle == NULL) {
        idle = PikachuForm_GetAnimation(PIKA_ANIM_WAIT3);
    }
    return idle != NULL ? idle : PikachuForm_GetAnimation(PIKA_ANIM_WAIT1);
}

static f32 PikachuForm_FrameAdvance(const struct SSBBAnim* clip) {
    return (clip->frameRate / 20.0f) * (R_UPDATE_RATE / 3.0f);
}

static const struct SSBBAnim* PikachuForm_IdleClip(Player* player) {
    if (Player_IsZTargeting(player)) {
        return PikachuForm_GetAnimation(PIKA_ANIM_WAIT1);
    }
    const struct SSBBAnim* rest = PikachuForm_RestClip();
    const struct SSBBAnim* other = PikachuForm_GetAnimation(PIKA_ANIM_WAIT3);
    if (other == NULL || rest == other) {
        return rest;
    }
    const struct SSBBAnim* current = sPikachu.ssbbAnim;
    if (current == rest || current == other) {
        if (sPikachu.curFrame + PikachuForm_FrameAdvance(current) < current->numFrames) {
            return current;
        }
        return current == rest ? other : rest;
    }
    return rest;
}

static void PikachuForm_UpdateStrike(PlayState* play, Player* player) {
    if (!sPikachuStrikeReady) {
        Collider_InitCylinder(play, &sPikachuStrike);
        Collider_SetCylinder(play, &sPikachuStrike, &player->actor, &sPikachuStrikeInit);
        sPikachuStrikeReady = true;
    }
    if (sPikachuStrike.base.atFlags & AT_HIT) {
        sPikachuStrikeConnected = true;
        return;
    }
    if (!sPikachuStrikeConnected) {
        const s16 yaw = player->actor.shape.rot.y;
        const f32 reach = 17.0f;
        Collider_UpdateCylinder(&player->actor, &sPikachuStrike);
        sPikachuStrike.dim.pos.x += (s16)(reach * Math_SinS(yaw));
        sPikachuStrike.dim.pos.z += (s16)(reach * Math_CosS(yaw));
        CollisionCheck_SetAT(play, &play->colChkCtx, &sPikachuStrike.base);
    }
}

static s32 PikachuForm_UpdateAttack(PlayState* play, Player* player, u16 attackPress) {
    if ((sPikachuAttack == SSBB_ACT_MAX && attackPress == 0) || !PikachuForm_CanFight(play, player)) {
        sPikachuAttack = SSBB_ACT_MAX;
        return false;
    }

    if (sPikachuAttack == SSBB_ACT_MAX) {
        const struct SSBBAnim* clip = PikachuForm_AttackClip(player, attackPress);
        if (clip == NULL) {
            return false;
        }
        sPikachuAttack = PikachuForm_AttackForButton(player, attackPress);
        sPikachu.ssbbAnim = clip;
        sPikachuAttackFrame = 0.0f;
        sPikachuStrikeConnected = false;
        sPikachuStrike.base.atFlags &= ~AT_HIT;
    }

    const SSBBActionDef* attack = SSBBAction_Get(sPikachuAttack);
    const struct SSBBAnim* clip = sPikachu.ssbbAnim;
    const f32 previousFrame = sPikachuAttackFrame;
    const f32 nextFrame = previousFrame + PikachuForm_FrameAdvance(clip);
    const f32 hitStart = fminf(attack->hitboxStartFrame, clip->numFrames - 1);
    sPikachuAttackFrame = nextFrame;
    sPikachu.curFrame = fminf(nextFrame, clip->numFrames - 1);

    if (sPikachuAttack == SSBB_ACT_SPECIAL_N || sPikachuAttack == SSBB_ACT_SPECIAL_N_AIR) {
        if (previousFrame <= hitStart && nextFrame > hitStart) {
            SSBBThunderJolt_Spawn(play, player);
        }
    } else if (previousFrame <= attack->hitboxEndFrame && nextFrame >= hitStart) {
        PikachuForm_UpdateStrike(play, player);
    }
    if (nextFrame >= clip->numFrames) {
        sPikachuAttack = SSBB_ACT_MAX;
    }
    return true;
}

void PikachuForm_Update(PlayState* play, Player* player, u16 attackPress) {
    // Keep the buffers until player teardown for queued draw commands.
    if (player != GET_PLAYER(play)) {
        return;
    }
    if (!PikachuForm_CanReplacePlayer(play, player) || !PikachuForm_Init(play)) {
        sPikachuAttack = SSBB_ACT_MAX;
        return;
    }
    if (PikachuForm_UpdateAttack(play, player, attackPress)) {
        return;
    }

    const struct SSBBAnim* clip;
    if (player->stateFlags1 & PLAYER_STATE1_8000000) {
        clip = PikachuForm_GetAnimation(PIKA_ANIM_SWIMF);
    } else if (!(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND)) {
        clip = PikachuForm_GetAnimation(player->actor.velocity.y > 0.0f ? PIKA_ANIM_JUMPF : PIKA_ANIM_FALL);
    } else if (fabsf(player->actor.speed) > 4.0f) {
        clip = PikachuForm_GetAnimation(PIKA_ANIM_RUN);
    } else if (fabsf(player->actor.speed) > 0.1f) {
        clip = PikachuForm_GetAnimation(PIKA_ANIM_WALKMIDDLE);
    } else {
        clip = PikachuForm_IdleClip(player);
    }

    if (clip == NULL) {
        return;
    }
    if (sPikachu.ssbbAnim != clip) {
        sPikachu.ssbbAnim = clip;
        sPikachu.curFrame = 0.0f;
    }
    sPikachu.animLength = (f32)clip->numFrames;
    sPikachu.playSpeed = clip->frameRate / 20.0f;
    SSBBChar_Update(&sPikachu);
}

static s32 PikachuForm_DrawMesh(PlayState* play, Vec3f* pos, s16 yaw) {
    GraphicsContext* gfxCtx = play->state.gfxCtx;
    // The SSBB mesh is in Brawl's coordinate space with its Z axis vertical.
    Vec3s rot = { 0x4000, yaw, 0 };
    static Gfx* eyeMaterials[] = {
        pikachu_ssbb_mat_eyes_00,
        pikachu_ssbb_mat_eyes_01,
        pikachu_ssbb_mat_eyes_02,
        pikachu_ssbb_mat_eyes_03,
    };
    s32 blink = play->gameplayFrames % 50;
    s32 eyes = blink < 41 ? 0 : 1 + (blink - 41) / 3;

    // Allow the skin pass plus the caller's OPA/XLU continuation, including
    // the sublist terminators for the equipment framebuffer.
    const SSBBSkinDrawReserve reserve = { 3 * sizeof(Gfx), 3 * sizeof(Gfx), 0 };
    if (!SSBBSkin_ArenaHasSpace(&gfxCtx->polyOpa, 16 * sizeof(Gfx) + ALIGN16(sizeof(Mtx))) ||
        !SSBBSkin_ArenaHasSpace(&gfxCtx->polyXlu, 7 * sizeof(Gfx)) ||
        !SSBBSkin_ArenaHasSpace(&gfxCtx->overlay, 4 * sizeof(Gfx))) {
        return false;
    }
    s32 drawn;
    OPEN_DISPS(gfxCtx);
    Matrix_Push();
    gSPSegment(POLY_OPA_DISP++, 0x09, (uintptr_t)eyeMaterials[eyes]);
    drawn = SSBBSkin_DrawWithReserve(&sPikachu, play, pos, &rot, &reserve);
    Matrix_Pop();
    CLOSE_DISPS(gfxCtx);
    return drawn;
}

s32 PikachuForm_Draw(PlayState* play, Player* player) {
    if (!PikachuForm_CanReplacePlayer(play, player) || !sPikachu.initialized) {
        return false;
    }
    Vec3f pos = player->actor.world.pos;
    if (!PikachuForm_DrawMesh(play, &pos, player->actor.shape.rot.y)) {
        return false;
    }
    const SSBBSkinMesh* skin = sPikachu.def->skinMesh;
    const CrossoverMeshPose pose = {
        player,
        play->state.frames,
        play->sceneId,
        play->roomCtx.curRoom.num,
        { pos.x, pos.y, pos.z },
        CVarGetInteger("gExpansions.SSBB.SkinDebug", 0) == 1,
    };
    FrameInterpolation_RecordCrossoverMesh(CROSSOVER_MESH_PIKACHU, &pose, skin->vtxBuf[skin->bufIndex ^ 1],
                                           skin->vertexCount);
    return true;
}

s32 PikachuForm_DrawPause(PlayState* play) {
    Player* player = GET_PLAYER(play);
    if (player == NULL || player->transformation != PLAYER_FORM_HUMAN || !PikachuForm_IsSelected() ||
        !PikachuForm_Init(play)) {
        return false;
    }
    // Preview inside the same framebuffer and projection as the native Link doll.
    Vec3f pos = { 0.0f, -22.0f, 0.0f };
    const SSBBCharacterInstance gameplayAnimation = sPikachu;
    const f32 gameplayScale = sPikachu.def->scale;
    sPikachu.def->scale = 0.034f;
    sPikachu.ssbbAnim = PikachuForm_RestClip();
    sPikachu.curFrame = 0.0f;
    s32 drawn = PikachuForm_DrawMesh(play, &pos, 32300);
    sPikachu.def->scale = gameplayScale;
    sPikachu = gameplayAnimation;
    return drawn;
}
