// Majora's Mask's Boe (En_Mkk) as an Unbound custom enemy, drawn from mm.o2r. Params 1 is the white Boe.
// Snowhead's respawning and delayed Boes belong to their scenes: here each one fades in once and stays dead.
// Actor behavior adapted from Skijer's NEI Store port (Shipwright 45597bd).
#include "mods/partners/MmEnemySupport.h"

#include <math.h>

#include "functions.h"
#include "macros.h"
#include "variables.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"

#define OBJ_BOE "objects/object_mkk/"

#define BGCHECK_UPDATE_WALL_FLOOR ((1 << 0) | (1 << 2))

#define MM_SE_EN_KUROSUKE_MOVE 0x38BC
#define MM_SE_EN_KUROSUKE_ATTACK 0x38BD
#define MM_SE_EN_PO_DEAD 0x3876
#define MM_SE_EN_EXTINCT 0x3878

#define BOE_TYPE_BLACK 0
#define BOE_TYPE_WHITE 1
#define BOE_POUNCE_RANGE 120.0f

typedef struct {
    Gfx* material;
    Gfx* body;
    Gfx* end;
    Gfx* eyes;
} BoeDisplayLists;

struct EnBoe;

typedef void (*EnBoeActionFunc)(struct EnBoe*, PlayState*);

typedef struct EnBoe {
    Actor actor;
    EnBoeActionFunc actionFunc;
    u8 eyeColorIndex;
    u8 pounceCooldown;
    u8 alpha;
    bool isTrailFollowing;
    s16 timer;
    s16 heading;
    Vec3f tailPos[2];
    Vec3f vanishPos;
    ColliderJntSph collider;
    ColliderJntSphElement colliderElements[1];
} EnBoe;

static BoeDisplayLists sBoeDisplayLists[2];

static const char* const sBoeDisplayListPaths[2][4] = {
    { OBJ_BOE "gBlackBoeBodyMaterialDL", OBJ_BOE "gBlackBoeBodyModelDL", OBJ_BOE "gBlackBoeEndDL",
      OBJ_BOE "gBlackBoeEyesDL" },
    { OBJ_BOE "gWhiteBoeBodyMaterialDL", OBJ_BOE "gWhiteBoeBodyModelDL", OBJ_BOE "gWhiteBoeEndDL",
      OBJ_BOE "gWhiteBoeEyesDL" },
};

static const Color_RGBA8 sEyeColors[] = {
    { 255, 255, 255, 255 }, { 128, 128, 128, 255 }, { 0, 0, 0, 255 },
    { 0, 0, 0, 255 },       { 128, 128, 128, 255 }, { 255, 255, 255, 255 },
};
static const Color_RGBA8 sVanishPrimColors[] = { { 50, 50, 50, 255 }, { 255, 255, 255, 255 } };
static const Color_RGBA8 sVanishEnvColors[] = { { 200, 200, 200, 255 }, { 255, 255, 255, 255 } };

static ColliderJntSphElementInit sElementsInit[1] = {
    {
        { ELEMTYPE_UNK0,
          { 0xFFCFFFFF, HIT_SPECIAL_EFFECT_NONE, 0x04 },
          { 0xFFCFFFFF, 0x00, 0x00 },
          TOUCH_ON | TOUCH_SFX_HARD,
          BUMP_ON,
          OCELEM_ON },
        { 0, { { 0, 0, 0 }, 15 }, 100 },
    },
};

static ColliderJntSphInit sColliderInit = {
    { COLTYPE_HIT3, AT_NONE | AT_TYPE_ENEMY, AC_NONE | AC_TYPE_PLAYER, OC1_ON | OC1_TYPE_ALL, OC2_TYPE_1,
      COLSHAPE_JNTSPH },
    1,
    sElementsInit,
};

// One hit of anything pops a Boe, so every column only has to deal damage.
static DamageTable sDamageTable = {
    /* Deku nut      */ DMG_ENTRY(1, 0x0),
    /* Deku stick    */ DMG_ENTRY(2, 0x0),
    /* Slingshot     */ DMG_ENTRY(1, 0x0),
    /* Explosive     */ DMG_ENTRY(2, 0x0),
    /* Boomerang     */ DMG_ENTRY(1, 0x0),
    /* Normal arrow  */ DMG_ENTRY(2, 0x0),
    /* Hammer swing  */ DMG_ENTRY(2, 0x0),
    /* Hookshot      */ DMG_ENTRY(2, 0x0),
    /* Kokiri sword  */ DMG_ENTRY(1, 0x0),
    /* Master sword  */ DMG_ENTRY(2, 0x0),
    /* Giant's Knife */ DMG_ENTRY(4, 0x0),
    /* Fire arrow    */ DMG_ENTRY(4, 0x0),
    /* Ice arrow     */ DMG_ENTRY(4, 0x0),
    /* Light arrow   */ DMG_ENTRY(4, 0x0),
    /* Unk arrow 1   */ DMG_ENTRY(2, 0x0),
    /* Unk arrow 2   */ DMG_ENTRY(2, 0x0),
    /* Unk arrow 3   */ DMG_ENTRY(2, 0x0),
    /* Fire magic    */ DMG_ENTRY(2, 0x0),
    /* Ice magic     */ DMG_ENTRY(2, 0x0),
    /* Light magic   */ DMG_ENTRY(2, 0x0),
    /* Shield        */ DMG_ENTRY(0, 0x0),
    /* Mirror Ray    */ DMG_ENTRY(0, 0x0),
    /* Kokiri spin   */ DMG_ENTRY(2, 0x0),
    /* Giant spin    */ DMG_ENTRY(8, 0x0),
    /* Master spin   */ DMG_ENTRY(4, 0x0),
    /* Kokiri jump   */ DMG_ENTRY(2, 0x0),
    /* Giant jump    */ DMG_ENTRY(8, 0x0),
    /* Master jump   */ DMG_ENTRY(4, 0x0),
    /* Unknown 1     */ DMG_ENTRY(0, 0x0),
    /* Unblockable   */ DMG_ENTRY(0, 0x0),
    /* Hammer jump   */ DMG_ENTRY(4, 0x0),
    /* Unknown 2     */ DMG_ENTRY(0, 0x0),
};

static CollisionCheckInfoInit sColChkInfoInit = { 1, 15, 30, 10 };

static Vec3f sZeroVec = { 0.0f, 0.0f, 0.0f };
static Vec3f sDustAccel = { 0.0f, 0.45f, 0.0f };
static Color_RGBA8 sDustPrim = { 250, 250, 250, 255 };
static Color_RGBA8 sDustEnv = { 180, 180, 180, 255 };

static void Boe_FadeIn(EnBoe* this, PlayState* play);
static void Boe_Wait(EnBoe* this, PlayState* play);
static void Boe_Scurry(EnBoe* this, PlayState* play);
static void Boe_Pounce(EnBoe* this, PlayState* play);
static void Boe_Knockback(EnBoe* this, PlayState* play);
static void Boe_Vanish(EnBoe* this, PlayState* play);
static void EnBoe_Draw(Actor* thisx, PlayState* play);
static void Boe_DrawVanishing(Actor* thisx, PlayState* play);

static void Boe_SetupWait(EnBoe* this) {
    this->timer = (s32)(Rand_ZeroOne() * 20.0f) + 10;
    if (this->pounceCooldown != 0) {
        this->pounceCooldown--;
    }
    this->actionFunc = Boe_Wait;
}

static void Boe_FadeIn(EnBoe* this, PlayState* play) {
    s32 alpha = this->alpha + 5;

    if (alpha < 255) {
        this->alpha = alpha;
        return;
    }
    this->eyeColorIndex = 3;
    this->collider.base.acFlags |= AC_ON;
    this->alpha = 255;
    this->actor.flags |= ACTOR_FLAG_ATTENTION_ENABLED;
    this->actor.shape.rot.y = this->actor.yawTowardsPlayer;
    Boe_SetupWait(this);
}

static void Boe_SetupScurry(EnBoe* this) {
    this->timer = 30;
    this->heading = this->actor.shape.rot.y;
    this->isTrailFollowing = false;
    this->actionFunc = Boe_Scurry;
}

static void Boe_Wait(EnBoe* this, PlayState* play) {
    this->timer--;
    if (this->timer == 0) {
        Boe_SetupScurry(this);
    }
}

static void Boe_SpawnDust(EnBoe* this, PlayState* play) {
    Vec3f pos = { this->actor.world.pos.x, this->actor.world.pos.y + 15.0f, this->actor.world.pos.z };

    func_8002829C(play, &pos, &sZeroVec, &sDustAccel, &sDustPrim, &sDustEnv, 350, 20);
}

static void Boe_SetupPounce(EnBoe* this) {
    this->isTrailFollowing = true;
    this->actor.speedXZ = 3.0f;
    this->actor.velocity.y = 5.0f;
    MmEnemy_PlaySound(&this->actor, MM_SE_EN_KUROSUKE_ATTACK, NA_SE_EN_FFLY_ATTACK);
    this->collider.base.atFlags |= AT_ON;
    Math_ScaledStepToS(&this->actor.shape.rot.y, this->actor.yawTowardsPlayer, 0x800);
    this->actionFunc = Boe_Pounce;
}

static bool Boe_CanPounce(EnBoe* this) {
    return this->pounceCooldown == 0 && (this->actor.bgCheckFlags & BGCHECKFLAG_GROUND) &&
           Actor_IsFacingPlayer(&this->actor, 0x1800) && this->actor.xzDistToPlayer < BOE_POUNCE_RANGE &&
           fabsf(this->actor.yDistToPlayer) < 100.0f;
}

// Darts toward Link in short wobbling bursts, then stops to wait.
static void Boe_Scurry(EnBoe* this, PlayState* play) {
    bool isWhiteKickingUpDust = this->actor.params == BOE_TYPE_WHITE &&
                                (this->actor.bgCheckFlags & BGCHECKFLAG_GROUND) && this->actor.speedXZ > 2.5f;
    bool hasStopped = false;

    this->timer--;
    if (isWhiteKickingUpDust && (play->gameplayFrames % 3) == 0) {
        Boe_SpawnDust(this, play);
    }
    if (this->timer > 0) {
        Math_StepToF(&this->actor.speedXZ, 5.0f, 0.7f);
    } else {
        hasStopped = Math_StepToF(&this->actor.speedXZ, 0.0f, 0.7f);
    }
    Math_ScaledStepToS(&this->heading, this->actor.yawTowardsPlayer, 0x400);
    this->actor.shape.rot.y =
        (s32)(Math_SinF(this->timer * ((2 * M_PI) / 15)) * (614.4f * this->actor.speedXZ)) + this->heading;
    MmEnemy_PlaySound(&this->actor, MM_SE_EN_KUROSUKE_MOVE - SFX_FLAG, NA_SE_EN_FFLY_FLY - SFX_FLAG);
    if (hasStopped) {
        Boe_SetupWait(this);
    } else if (Boe_CanPounce(this)) {
        Boe_SetupPounce(this);
    }
}

static void Boe_Pounce(EnBoe* this, PlayState* play) {
    if (this->collider.base.atFlags & AT_HIT) {
        this->collider.base.atFlags &= ~(AT_ON | AT_HIT);
    }
    if (this->actor.velocity.y < 0.0f && (this->actor.bgCheckFlags & BGCHECKFLAG_GROUND)) {
        this->pounceCooldown = 2;
        this->collider.base.atFlags &= ~AT_ON;
        Boe_SetupScurry(this);
    }
}

static void Boe_SetupKnockback(EnBoe* this) {
    Actor* attacker = this->collider.base.ac;

    this->isTrailFollowing = true;
    this->actor.flags &= ~ACTOR_FLAG_ATTENTION_ENABLED;
    this->collider.base.acFlags &= ~AC_ON;
    this->actor.flags |= ACTOR_FLAG_UPDATE_CULLING_DISABLED;
    MmEnemy_PlaySound(&this->actor, MM_SE_EN_PO_DEAD, NA_SE_EN_PO_DEAD);
    this->alpha = 254;
    if (attacker != NULL) {
        this->actor.world.rot.y = Actor_WorldYawTowardActor(attacker, &this->actor);
    }
    this->actor.speedXZ = 7.0f;
    this->actor.shape.rot.y = this->actor.world.rot.y;
    this->actor.velocity.y = 5.0f;
    this->actor.gravity = -1.3f;
    this->actor.bgCheckFlags &= ~BGCHECKFLAG_GROUND;
    this->actionFunc = Boe_Knockback;
}

static void Boe_SetupVanish(EnBoe* this) {
    this->vanishPos = this->actor.world.pos;
    this->tailPos[0] = this->actor.world.pos;
    this->tailPos[1] = this->actor.world.pos;
    Actor_SetScale(&this->actor, 0.005f);
    this->actor.draw = Boe_DrawVanishing;
    this->actionFunc = Boe_Vanish;
}

static void Boe_Pop(EnBoe* this, PlayState* play) {
    Color_RGBA8 prim = sVanishPrimColors[this->actor.params];
    Color_RGBA8 env = sVanishEnvColors[this->actor.params];
    Vec3f pos = { this->actor.world.pos.x, this->actor.world.pos.y + 15.0f, this->actor.world.pos.z };

    EffectSsDeadDb_Spawn(play, &pos, &sZeroVec, &sZeroVec, 70, 4, prim.r, prim.g, prim.b, prim.a, env.r, env.g, env.b,
                         1, 12, false);
    MmEnemy_PlaySound(&this->actor, MM_SE_EN_EXTINCT, NA_SE_EN_EXTINCT);
    Item_DropCollectibleRandom(play, &this->actor, &this->actor.world.pos, 0x10);
    GameInteractor_ExecuteOnEnemyDefeat(&this->actor);
    Boe_SetupVanish(this);
}

// Bounces on the floor until it settles, then bursts into soot.
static void Boe_Knockback(EnBoe* this, PlayState* play) {
    if (!(this->actor.bgCheckFlags & BGCHECKFLAG_GROUND)) {
        return;
    }
    if (this->actor.velocity.y > -1.0f) {
        Boe_Pop(this, play);
        return;
    }
    this->actor.velocity.y *= -0.8f;
    this->actor.bgCheckFlags &= ~BGCHECKFLAG_GROUND;
}

static void Boe_Vanish(EnBoe* this, PlayState* play) {
    s32 alpha = this->alpha - 20;

    if (alpha <= 0) {
        Actor_Kill(&this->actor);
        return;
    }
    this->alpha = alpha;
    this->actor.world.pos.x += 0.3f + 3.0f * Rand_ZeroOne();
    this->actor.world.pos.y += 0.5f + 3.5f * Rand_ZeroOne();
    this->vanishPos.x -= 0.3f + 3.0f * Rand_ZeroOne();
    this->vanishPos.y += 0.5f + 3.5f * Rand_ZeroOne();
    this->tailPos[0].z += 0.3f + 3.0f * Rand_ZeroOne();
    this->tailPos[0].y += 0.5f + 3.5f * Rand_ZeroOne();
    this->tailPos[1].z -= 0.3f + 3.0f * Rand_ZeroOne();
    this->tailPos[1].y += 0.5f + 3.5f * Rand_ZeroOne();
}

static void Boe_PlaceTailBehind(Vec3f* tail, Vec3f* leader, Vec3f* from, f32 spacing) {
    f32 distance = Math_Vec3f_DistXYZ(leader, from);

    if (distance < 0.001f) {
        *tail = *from;
        return;
    }
    f32 scale = spacing / distance;

    tail->x = (from->x - leader->x) * scale + leader->x;
    tail->y = (from->y - leader->y) * scale + leader->y;
    tail->z = (from->z - leader->z) * scale + leader->z;
}

// The black Boe's two trailing puffs: a wavy tail while it scurries, a straight trail while airborne.
static void Boe_UpdateTail(EnBoe* this) {
    if (this->isTrailFollowing) {
        Vec3f previousFirst = this->tailPos[0];

        Boe_PlaceTailBehind(&this->tailPos[0], &this->actor.world.pos, &this->actor.prevPos, 10.0f);
        Boe_PlaceTailBehind(&this->tailPos[1], &this->tailPos[0], &previousFirst, 12.0f);
        return;
    }
    s16 wave = (s32)(1228.8f * this->actor.speedXZ * Math_SinF(this->timer * (M_PI / 5)));

    this->tailPos[1].y = this->tailPos[0].y;
    this->tailPos[0].y = this->actor.world.pos.y;
    this->tailPos[0].x = this->actor.world.pos.x - 10.0f * Math_SinS(this->actor.shape.rot.y + wave);
    this->tailPos[0].z = this->actor.world.pos.z - 10.0f * Math_CosS(this->actor.shape.rot.y + wave);
    this->tailPos[1].x = this->tailPos[0].x - 12.0f * Math_SinS(this->actor.shape.rot.y - wave);
    this->tailPos[1].z = this->tailPos[0].z - 12.0f * Math_CosS(this->actor.shape.rot.y - wave);
}

static void Boe_CheckDamage(EnBoe* this, PlayState* play) {
    if (!(this->collider.base.acFlags & AC_HIT)) {
        return;
    }
    this->collider.base.acFlags &= ~AC_HIT;
    Actor_SetDropFlag(&this->actor, &this->collider.elements[0].info, false);
    Enemy_StartFinishingBlow(play, &this->actor);
    Boe_SetupKnockback(this);
}

static void Boe_UpdateEyeBlink(EnBoe* this) {
    if (this->eyeColorIndex > 0) {
        this->eyeColorIndex--;
    } else if (Rand_ZeroOne() < 0.075f && this->actor.params != BOE_TYPE_WHITE) {
        this->eyeColorIndex = ARRAY_COUNT(sEyeColors);
    }
}

static void Boe_LookAtPlayer(EnBoe* this, PlayState* play) {
    if (!Actor_IsFacingPlayer(&this->actor, 0x3000)) {
        return;
    }
    s16 pitch = Actor_WorldPitchTowardPoint(&this->actor, &GET_PLAYER(play)->actor.focus.pos);

    this->actor.shape.rot.x = CLAMP(pitch, -0x1800, 0x1800);
}

static void EnBoe_Init(Actor* thisx, PlayState* play) {
    EnBoe* this = (EnBoe*)thisx;

    this->actor.params = this->actor.params & 1;
    this->actor.gravity = -0.5f;
    this->actor.minVelocityY = -5.0f;
    this->actor.targetArrowOffset = 3000.0f;
    Collider_InitJntSph(play, &this->collider);
    Collider_SetJntSph(play, &this->collider, &this->actor, &sColliderInit, this->colliderElements);
    this->collider.elements[0].dim.worldSphere.radius = sElementsInit[0].dim.modelSphere.radius;
    CollisionCheck_SetInfo(&this->actor.colChkInfo, &sDamageTable, &sColChkInfoInit);
    ActorShape_Init(&this->actor.shape, 1000.0f, NULL, 0.0f);
    this->tailPos[0] = this->actor.world.pos;
    this->tailPos[1] = this->actor.world.pos;
    this->isTrailFollowing = true;
    this->alpha = 0;
    this->actor.flags &= ~ACTOR_FLAG_ATTENTION_ENABLED;
    this->actionFunc = Boe_FadeIn;
}

static void EnBoe_Destroy(Actor* thisx, PlayState* play) {
    EnBoe* this = (EnBoe*)thisx;

    MmSfx_StopAtPos(MM_SE_EN_KUROSUKE_MOVE - SFX_FLAG, &thisx->projectedPos);
    MmSfx_StopAtPos(MM_SE_EN_KUROSUKE_ATTACK, &thisx->projectedPos);
    MmSfx_StopAtPos(MM_SE_EN_PO_DEAD, &thisx->projectedPos);
    MmSfx_StopAtPos(MM_SE_EN_EXTINCT, &thisx->projectedPos);
    Collider_DestroyJntSph(play, &this->collider);
}

static void EnBoe_Update(Actor* thisx, PlayState* play) {
    EnBoe* this = (EnBoe*)thisx;

    if (this->actionFunc == Boe_Vanish) {
        this->actionFunc(this, play);
        return;
    }
    Boe_UpdateEyeBlink(this);
    Boe_CheckDamage(this, play);
    this->actionFunc(this, play);
    if (this->actionFunc == Boe_Vanish) {
        return;
    }
    this->actor.world.rot.y = this->actor.shape.rot.y;
    Actor_MoveXZGravity(&this->actor);
    Actor_UpdateBgCheckInfo(play, &this->actor, 20.0f, 20.0f, 20.0f, BGCHECK_UPDATE_WALL_FLOOR);
    if (this->actor.params == BOE_TYPE_BLACK) {
        Boe_UpdateTail(this);
    }
    Boe_LookAtPlayer(this, play);
    Actor_SetFocus(&this->actor, 10.0f);
    this->collider.elements[0].dim.worldSphere.center = this->actor.focus.pos;
    if (this->collider.base.atFlags & AT_ON) {
        CollisionCheck_SetAT(play, &play->colChkCtx, &this->collider.base);
    }
    if (this->collider.base.acFlags & AC_ON) {
        CollisionCheck_SetAC(play, &play->colChkCtx, &this->collider.base);
    }
    CollisionCheck_SetOC(play, &play->colChkCtx, &this->collider.base);
}

static void Boe_DrawPuff(PlayState* play, Vec3f* pos, f32 yOffset, f32 scale, Gfx* bodyDL) {
    MtxF billboard;

    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Get(&billboard);
    billboard.xw = pos->x;
    billboard.yw = pos->y + yOffset;
    billboard.zw = pos->z;
    Matrix_Put(&billboard);
    Matrix_Scale(scale, scale, scale, MTXMODE_APPLY);
    gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_XLU_DISP++, bodyDL);
    CLOSE_DISPS(play->state.gfxCtx);
}

static void Boe_DrawBody(EnBoe* this, PlayState* play, const BoeDisplayLists* lists) {
    OPEN_DISPS(play->state.gfxCtx);
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
    gDPSetEnvColor(POLY_XLU_DISP++, 255, 255, 255, this->alpha);
    gSPDisplayList(POLY_XLU_DISP++, lists->material);
    Matrix_ReplaceRotation(&play->billboardMtxF);
    gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_XLU_DISP++, lists->body);
    CLOSE_DISPS(play->state.gfxCtx);
}

static void Boe_DrawEnd(PlayState* play, const BoeDisplayLists* lists) {
    OPEN_DISPS(play->state.gfxCtx);
    gSPDisplayList(POLY_XLU_DISP++, lists->end);
    CLOSE_DISPS(play->state.gfxCtx);
}

// The eyes sit on the opaque pass; D_80116280 + 2 is OoT's empty list for their render-mode segment.
static void Boe_DrawEyes(EnBoe* this, PlayState* play, const BoeDisplayLists* lists) {
    Color_RGBA8 eyeColor = sEyeColors[this->eyeColorIndex % ARRAY_COUNT(sEyeColors)];

    OPEN_DISPS(play->state.gfxCtx);
    Gfx_SetupDL_25Opa(play->state.gfxCtx);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0xFF, eyeColor.r, eyeColor.g, eyeColor.b, eyeColor.a);
    gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)(D_80116280 + 2));
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, lists->eyes);
    CLOSE_DISPS(play->state.gfxCtx);
}

static void EnBoe_Draw(Actor* thisx, PlayState* play) {
    EnBoe* this = (EnBoe*)thisx;
    const BoeDisplayLists* lists = &sBoeDisplayLists[this->actor.params];

    if (this->actor.projectedPos.z <= 0.0f) {
        return;
    }
    MmAssets_EnsureStrictTextureBindings();
    if (this->alpha == 255) {
        Boe_DrawEyes(this, play, lists);
    }
    Boe_DrawBody(this, play, lists);
    if (this->actor.params == BOE_TYPE_BLACK) {
        Boe_DrawPuff(play, &this->tailPos[0], 8.5f, 0.85f, lists->body);
        Boe_DrawPuff(play, &this->tailPos[1], 7.225f, 0.85f, lists->body);
    }
    Boe_DrawEnd(play, lists);
}

static void Boe_DrawVanishing(Actor* thisx, PlayState* play) {
    EnBoe* this = (EnBoe*)thisx;
    const BoeDisplayLists* lists = &sBoeDisplayLists[this->actor.params];

    MmAssets_EnsureStrictTextureBindings();
    Boe_DrawBody(this, play, lists);
    Boe_DrawPuff(play, &this->tailPos[0], 5.0f, 1.0f, lists->body);
    Boe_DrawPuff(play, &this->tailPos[1], 5.0f, 1.0f, lists->body);
    Boe_DrawPuff(play, &this->vanishPos, 5.0f, 1.0f, lists->body);
    Boe_DrawEnd(play, lists);
}

static int sActorId = -1;

int NativeMmBoe_Register(void) {
    if (sActorId >= 0) {
        return sActorId;
    }
    if (!MmAssets_IsAvailable()) {
        return -1;
    }
    for (s32 variant = 0; variant < ARRAY_COUNT(sBoeDisplayLists); variant++) {
        const char* const* paths = sBoeDisplayListPaths[variant];
        BoeDisplayLists lists = { MmAssets_LoadDisplayListGraphStrict(paths[0]),
                                  MmAssets_LoadDisplayListGraphStrict(paths[1]),
                                  MmAssets_LoadDisplayListGraphStrict(paths[2]),
                                  MmAssets_LoadDisplayListGraphStrict(paths[3]) };
        if (!lists.material || !lists.body || !lists.end || !lists.eyes) {
            return -1;
        }
        sBoeDisplayLists[variant] = lists;
    }
    sActorId = Partners_RegisterActor("En_NeiMmBoe", "Boe (Majora's Mask)", ACTORCAT_ENEMY,
                                      ACTOR_FLAG_ATTENTION_ENABLED | ACTOR_FLAG_HOSTILE, sizeof(EnBoe), EnBoe_Init,
                                      EnBoe_Destroy, EnBoe_Update, EnBoe_Draw);
    return sActorId;
}

int NativeMmBoe_Id(void) {
    return sActorId;
}
