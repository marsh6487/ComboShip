// Majora's Mask's Bad Bat (En_Bat) as an Unbound custom enemy, drawn from mm.o2r.
// One bat per spawn: MM's group spawning and Graveyard switch flag belong to its own scenes.
// Actor behavior adapted from Skijer's NEI Store port (Shipwright 45597bd).
#include "mods/partners/MmEnemySupport.h"

#include <math.h>

#include "functions.h"
#include "macros.h"
#include "variables.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"

#define OBJ_BAT "objects/object_bat/"

#define COLORFILTER_BLUE 0x0000
#define COLORFILTER_RED 0x4000
#define COLORFILTER_OPA 0x0000
#define BGCHECK_UPDATE_WALL (1 << 0)
#define BGCHECK_UPDATE_FLOOR (1 << 2)

#define MM_SE_EN_FFLY_ATTACK 0x3840
#define MM_SE_EN_FFLY_FLY 0x3841
#define MM_SE_EN_FFLY_DEAD 0x3842
#define MM_SE_EN_COMMON_FREEZE 0x389E

#define BAD_BAT_FLAP_FRAME 5
#define BAD_BAT_WING_FRAMES 9
#define BAD_BAT_MAX_ATTACKING 3
#define BAD_BAT_DIVE_RANGE 300.0f
#define BAD_BAT_ROOST_RADIUS 300.0f
#define BAD_BAT_BODY_HEIGHT 2000.0f

typedef enum {
    BAD_BAT_DMGEFF_NONE,
    BAD_BAT_DMGEFF_STUN,
    BAD_BAT_DMGEFF_FIRE,
    BAD_BAT_DMGEFF_ICE,
    BAD_BAT_DMGEFF_LIGHT
} BadBatDamageEffect;

struct EnBadBat;

typedef void (*EnBadBatActionFunc)(struct EnBadBat*, PlayState*);

typedef struct EnBadBat {
    Actor actor;
    EnBadBatActionFunc actionFunc;
    s16 timer;
    s16 pitchTarget;
    s16 yawTarget;
    s16 wingFrame;
    ColliderJntSph collider;
    ColliderJntSphElement colliderElements[1];
} EnBadBat;

static Gfx* sSetupDL;
static Gfx* sBodyDL;
static Gfx* sWingDLs[BAD_BAT_WING_FRAMES];

static const char* const sWingPaths[BAD_BAT_WING_FRAMES] = {
    OBJ_BAT "gBadBatWingsFrame0DL", OBJ_BAT "gBadBatWingsFrame1DL", OBJ_BAT "gBadBatWingsFrame2DL",
    OBJ_BAT "gBadBatWingsFrame3DL", OBJ_BAT "gBadBatWingsFrame4DL", OBJ_BAT "gBadBatWingsFrame5DL",
    OBJ_BAT "gBadBatWingsFrame6DL", OBJ_BAT "gBadBatWingsFrame7DL", OBJ_BAT "gBadBatWingsFrame8DL",
};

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
    { COLTYPE_HIT3, AT_NONE | AT_TYPE_ENEMY, AC_ON | AC_TYPE_PLAYER, OC1_ON | OC1_TYPE_ALL, OC2_TYPE_1,
      COLSHAPE_JNTSPH },
    1,
    sElementsInit,
};

// MM entries multiply the weapon's own damage; OoT's are absolute. One hit of anything kills it either way.
static DamageTable sDamageTable = {
    /* Deku nut      */ DMG_ENTRY(0, BAD_BAT_DMGEFF_STUN),
    /* Deku stick    */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Slingshot     */ DMG_ENTRY(1, BAD_BAT_DMGEFF_NONE),
    /* Explosive     */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Boomerang     */ DMG_ENTRY(1, BAD_BAT_DMGEFF_NONE),
    /* Normal arrow  */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Hammer swing  */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Hookshot      */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Kokiri sword  */ DMG_ENTRY(1, BAD_BAT_DMGEFF_NONE),
    /* Master sword  */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Giant's Knife */ DMG_ENTRY(4, BAD_BAT_DMGEFF_NONE),
    /* Fire arrow    */ DMG_ENTRY(4, BAD_BAT_DMGEFF_FIRE),
    /* Ice arrow     */ DMG_ENTRY(4, BAD_BAT_DMGEFF_ICE),
    /* Light arrow   */ DMG_ENTRY(4, BAD_BAT_DMGEFF_LIGHT),
    /* Unk arrow 1   */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Unk arrow 2   */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Unk arrow 3   */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Fire magic    */ DMG_ENTRY(2, BAD_BAT_DMGEFF_FIRE),
    /* Ice magic     */ DMG_ENTRY(2, BAD_BAT_DMGEFF_ICE),
    /* Light magic   */ DMG_ENTRY(2, BAD_BAT_DMGEFF_LIGHT),
    /* Shield        */ DMG_ENTRY(0, BAD_BAT_DMGEFF_NONE),
    /* Mirror Ray    */ DMG_ENTRY(0, BAD_BAT_DMGEFF_NONE),
    /* Kokiri spin   */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Giant spin    */ DMG_ENTRY(8, BAD_BAT_DMGEFF_NONE),
    /* Master spin   */ DMG_ENTRY(4, BAD_BAT_DMGEFF_NONE),
    /* Kokiri jump   */ DMG_ENTRY(2, BAD_BAT_DMGEFF_NONE),
    /* Giant jump    */ DMG_ENTRY(8, BAD_BAT_DMGEFF_NONE),
    /* Master jump   */ DMG_ENTRY(4, BAD_BAT_DMGEFF_NONE),
    /* Unknown 1     */ DMG_ENTRY(0, BAD_BAT_DMGEFF_NONE),
    /* Unblockable   */ DMG_ENTRY(0, BAD_BAT_DMGEFF_NONE),
    /* Hammer jump   */ DMG_ENTRY(4, BAD_BAT_DMGEFF_NONE),
    /* Unknown 2     */ DMG_ENTRY(0, BAD_BAT_DMGEFF_NONE),
};

static CollisionCheckInfoInit sColChkInfoInit = { 1, 15, 30, 10 };

static Vec3f sZeroVec = { 0.0f, 0.0f, 0.0f };

static s32 sNumberAttacking;

static void BadBat_FlyIdle(EnBadBat* this, PlayState* play);
static void BadBat_DiveAttack(EnBadBat* this, PlayState* play);
static void BadBat_Die(EnBadBat* this, PlayState* play);
static void BadBat_Stunned(EnBadBat* this, PlayState* play);

static void BadBat_StepWings(EnBadBat* this, s32 frameStep) {
    s32 previousFrame = this->wingFrame;

    this->wingFrame = (this->wingFrame + frameStep) % BAD_BAT_WING_FRAMES;
    if (previousFrame < BAD_BAT_FLAP_FRAME && this->wingFrame >= BAD_BAT_FLAP_FRAME) {
        MmEnemy_PlaySound(&this->actor, MM_SE_EN_FFLY_FLY, NA_SE_EN_FFLY_FLY);
    }
}

static void BadBat_SetupFlyIdle(EnBadBat* this) {
    this->timer = 100;
    this->collider.base.acFlags |= AC_ON;
    this->actor.speedXZ = 3.5f;
    this->actionFunc = BadBat_FlyIdle;
}

static void BadBat_SetupDiveAttack(EnBadBat* this) {
    this->collider.base.atFlags |= AT_ON;
    this->timer = 300;
    this->actor.speedXZ = 4.0f;
    sNumberAttacking++;
    this->actionFunc = BadBat_DiveAttack;
}

static void BadBat_StopDiving(EnBadBat* this) {
    this->collider.base.atFlags &= ~AT_ON;
    sNumberAttacking--;
}

static void BadBat_WanderYaw(EnBadBat* this) {
    bool isTurnDone = Math_ScaledStepToS(&this->actor.shape.rot.y, this->yawTarget, 0x300);

    if (this->actor.bgCheckFlags & BGCHECKFLAG_WALL) {
        this->actor.bgCheckFlags &= ~BGCHECKFLAG_WALL;
        this->yawTarget = this->actor.wallYaw;
    } else if (Math3D_Dist2DSq(this->actor.world.pos.x, this->actor.world.pos.z, this->actor.home.pos.x,
                               this->actor.home.pos.z) > SQ(BAD_BAT_ROOST_RADIUS)) {
        this->yawTarget = Actor_WorldYawTowardPoint(&this->actor, &this->actor.home.pos);
    } else if (isTurnDone && Rand_ZeroOne() < 0.015f) {
        s16 turn = (s32)(0x1000 * Rand_ZeroOne()) + 0x1000;

        this->yawTarget = this->actor.shape.rot.y + (Rand_ZeroOne() < 0.5f ? -turn : turn);
    }
}

// Stays within 100 units of its roost height and pulls up off the floor and water.
static void BadBat_WanderPitch(EnBadBat* this) {
    bool isTiltDone = Math_ScaledStepToS(&this->actor.shape.rot.x, this->pitchTarget, 0x100);

    if ((this->actor.bgCheckFlags & BGCHECKFLAG_GROUND) || this->actor.yDistToWater > -40.0f) {
        this->pitchTarget = -0x1000;
    } else if (this->actor.world.pos.y < this->actor.home.pos.y - 100.0f) {
        this->pitchTarget = -((s32)(0x800 * Rand_ZeroOne()) + 0x800);
    } else if (this->actor.world.pos.y > this->actor.home.pos.y + 100.0f) {
        this->pitchTarget = (s32)(0x800 * Rand_ZeroOne()) + 0x800;
    } else if (isTiltDone && Rand_ZeroOne() < 0.015f) {
        s16 tilt = (s32)(0x400 * Rand_ZeroOne()) + 0x400;

        this->pitchTarget += Rand_ZeroOne() < 0.5f ? -tilt : tilt;
        this->pitchTarget = CLAMP(this->pitchTarget, -0x1000, 0x1000);
    }
}

static void BadBat_FlyIdle(EnBadBat* this, PlayState* play) {
    BadBat_StepWings(this, 1);
    BadBat_WanderYaw(this);
    BadBat_WanderPitch(this);
    if (this->timer != 0) {
        this->timer--;
    }
    bool canDive =
        this->actor.xzDistToPlayer < BAD_BAT_DIVE_RANGE && this->timer == 0 && sNumberAttacking < BAD_BAT_MAX_ATTACKING;

    if (canDive) {
        BadBat_SetupDiveAttack(this);
    }
}

static bool BadBat_ShouldAbortDive(EnBadBat* this, PlayState* play) {
    Player* player = GET_PLAYER(play);

    return this->timer == 0 || (this->collider.base.atFlags & AT_HIT) ||
           (this->actor.bgCheckFlags & BGCHECKFLAG_GROUND) || (player->stateFlags1 & PLAYER_STATE1_ON_HORSE) ||
           this->actor.yDistToWater > -40.0f;
}

static void BadBat_DiveAttack(EnBadBat* this, PlayState* play) {
    Player* player = GET_PLAYER(play);
    bool isFacingPlayer = Actor_IsFacingPlayer(&this->actor, 0x2800);

    BadBat_StepWings(this, 2);
    if (isFacingPlayer) {
        Vec3f prey = { player->actor.world.pos.x, player->actor.world.pos.y + 20.0f, player->actor.world.pos.z };
        s16 pitchTarget = CLAMP(Actor_WorldPitchTowardPoint(&this->actor, &prey), -0x3000, 0x3000);

        Math_SmoothStepToS(&this->actor.shape.rot.x, pitchTarget, 2, 0x400, 0x40);
    } else {
        Math_SmoothStepToS(&this->actor.shape.rot.x, -0x800, 2, 0x100, 0x10);
    }
    if (isFacingPlayer || this->actor.xzDistToPlayer > 80.0f) {
        Math_SmoothStepToS(&this->actor.shape.rot.y, this->actor.yawTowardsPlayer, 4, 0xC00, 0xC0);
    }
    this->timer--;
    if (BadBat_ShouldAbortDive(this, play)) {
        if (this->collider.base.atFlags & AT_HIT) {
            this->collider.base.atFlags &= ~AT_HIT;
            MmEnemy_PlaySound(&this->actor, MM_SE_EN_FFLY_ATTACK, NA_SE_EN_FFLY_ATTACK);
        }
        BadBat_StopDiving(this);
        BadBat_SetupFlyIdle(this);
        return;
    }
    s16 wallOffPlayer = this->actor.wallYaw - this->actor.yawTowardsPlayer;

    if ((this->actor.bgCheckFlags & BGCHECKFLAG_WALL) && ABS(wallOffPlayer) > 0x6800) {
        BadBat_StopDiving(this);
        this->actor.bgCheckFlags &= ~BGCHECKFLAG_WALL;
        this->yawTarget = this->actor.wallYaw;
        BadBat_SetupFlyIdle(this);
    }
}

static void BadBat_SetupDie(EnBadBat* this, PlayState* play) {
    this->actor.flags &= ~ACTOR_FLAG_ATTENTION_ENABLED;
    Enemy_StartFinishingBlow(play, &this->actor);
    this->actor.speedXZ *= Math_CosS(this->actor.world.rot.x);
    this->actor.bgCheckFlags &= ~BGCHECKFLAG_GROUND;
    this->actor.velocity.y = 0.0f;
    MmEnemy_PlaySound(&this->actor, MM_SE_EN_FFLY_DEAD, NA_SE_EN_FFLY_DEAD);
    Actor_SetColorFilter(&this->actor, COLORFILTER_RED, 255, COLORFILTER_OPA, 40);
    if (this->actor.flags & ACTOR_FLAG_ATTACHED_TO_ARROW) {
        this->actor.speedXZ = 0.0f;
    }
    this->collider.base.acFlags &= ~AC_ON;
    this->actor.flags |= ACTOR_FLAG_UPDATE_CULLING_DISABLED;
    this->actionFunc = BadBat_Die;
}

static void BadBat_Vanish(EnBadBat* this, PlayState* play) {
    EffectSsDeadDb_Spawn(play, &this->actor.world.pos, &sZeroVec, &sZeroVec, 100, 0, 255, 255, 255, 255, 255, 0, 0, 1,
                         9, true);
    Item_DropCollectibleRandom(play, &this->actor, &this->actor.world.pos, 0xE0);
    GameInteractor_ExecuteOnEnemyDefeat(&this->actor);
    Actor_Kill(&this->actor);
}

// An arrow that pierced it carries it along; it only tumbles down once it is free.
static void BadBat_Die(EnBadBat* this, PlayState* play) {
    Math_StepToF(&this->actor.speedXZ, 0.0f, 0.5f);
    this->actor.colorFilterTimer = 40;
    if (this->actor.flags & ACTOR_FLAG_ATTACHED_TO_ARROW) {
        return;
    }
    Math_ScaledStepToS(&this->actor.shape.rot.x, 0x4000, 0x200);
    this->actor.shape.rot.z += 0x1780;
    if ((this->actor.bgCheckFlags & BGCHECKFLAG_GROUND) || this->actor.floorHeight == BGCHECK_Y_MIN) {
        BadBat_Vanish(this, play);
    }
}

static void BadBat_SetupStunned(EnBadBat* this) {
    if (this->actionFunc != BadBat_Stunned) {
        this->actor.shape.yOffset = 700.0f;
        this->actor.velocity.y = 0.0f;
        this->actor.speedXZ = 0.0f;
        this->actor.world.pos.y += 13.0f;
    }
    MmEnemy_PlaySound(&this->actor, MM_SE_EN_COMMON_FREEZE, NA_SE_EN_GOMA_JR_FREEZE);
    Actor_SetColorFilter(&this->actor, COLORFILTER_BLUE, 255, COLORFILTER_OPA, this->timer);
    this->actionFunc = BadBat_Stunned;
}

static void BadBat_Stunned(EnBadBat* this, PlayState* play) {
    Math_ScaledStepToS(&this->actor.shape.rot.x, 0, 0x100);
    if (!(this->actor.bgCheckFlags & BGCHECKFLAG_GROUND) && this->actor.floorHeight != BGCHECK_Y_MIN) {
        this->actor.colorFilterTimer = 40;
        return;
    }
    if (this->timer != 0) {
        this->timer--;
    }
    if (this->timer == 0) {
        BadBat_SetupFlyIdle(this);
    }
}

static void BadBat_UpdateDamage(EnBadBat* this, PlayState* play) {
    if (!(this->collider.base.acFlags & AC_HIT)) {
        return;
    }
    this->collider.base.acFlags &= ~AC_HIT;
    Actor_SetDropFlag(&this->actor, &this->collider.elements[0].info, false);
    if (this->actionFunc == BadBat_DiveAttack) {
        BadBat_StopDiving(this);
    }
    this->collider.base.atFlags &= ~AT_ON;
    if (this->actor.colChkInfo.damageEffect == BAD_BAT_DMGEFF_STUN) {
        this->timer = 40;
        BadBat_SetupStunned(this);
        return;
    }
    Actor_ApplyDamage(&this->actor);
    BadBat_SetupDie(this, play);
}

// MM's Actor_MoveWithoutGravity: flies along its pitch as well as its yaw.
static void BadBat_Fly(EnBadBat* this) {
    f32 speedXZ = Math_CosS(this->actor.world.rot.x) * this->actor.speedXZ;

    this->actor.velocity.x = Math_SinS(this->actor.world.rot.y) * speedXZ;
    this->actor.velocity.y = Math_SinS(this->actor.world.rot.x) * this->actor.speedXZ;
    this->actor.velocity.z = Math_CosS(this->actor.world.rot.y) * speedXZ;
    Actor_UpdatePos(&this->actor);
}

static void BadBat_Move(EnBadBat* this, PlayState* play) {
    this->actor.world.rot.y = this->actor.shape.rot.y;
    this->actor.world.rot.x = -this->actor.shape.rot.x;
    if (this->actor.colChkInfo.health != 0 && this->actionFunc != BadBat_Stunned) {
        BadBat_Fly(this);
    } else {
        Actor_MoveXZGravity(&this->actor);
    }
    // MM skips the wall check while wandering; placed in any room, the bat must not drift through walls.
    Actor_UpdateBgCheckInfo(play, &this->actor, 12.0f, 15.0f, 50.0f, BGCHECK_UPDATE_WALL | BGCHECK_UPDATE_FLOOR);
    Actor_SetFocus(&this->actor, this->actor.shape.yOffset * 0.01f);
    this->collider.elements[0].dim.worldSphere.center = this->actor.focus.pos;
}

static void EnBadBat_Init(Actor* thisx, PlayState* play) {
    EnBadBat* this = (EnBadBat*)thisx;

    this->actor.gravity = -0.5f;
    this->actor.targetArrowOffset = 2000.0f;
    this->actor.uncullZoneForward = 3000.0f;
    Collider_InitJntSph(play, &this->collider);
    Collider_SetJntSph(play, &this->collider, &this->actor, &sColliderInit, this->colliderElements);
    this->collider.elements[0].dim.worldSphere.radius = sElementsInit[0].dim.modelSphere.radius;
    CollisionCheck_SetInfo(&this->actor.colChkInfo, &sDamageTable, &sColChkInfoInit);
    ActorShape_Init(&this->actor.shape, BAD_BAT_BODY_HEIGHT, ActorShadow_DrawCircle, 25.0f);
    this->wingFrame = Rand_ZeroOne() * BAD_BAT_WING_FRAMES;
    this->actor.yDistToWater = BGCHECK_Y_MIN;
    Actor_SetFocus(&this->actor, 20.0f);
    BadBat_SetupFlyIdle(this);
}

static void EnBadBat_Destroy(Actor* thisx, PlayState* play) {
    EnBadBat* this = (EnBadBat*)thisx;

    if (this->actionFunc == BadBat_DiveAttack) {
        sNumberAttacking--;
    }
    MmSfx_StopAtPos(MM_SE_EN_FFLY_ATTACK, &thisx->projectedPos);
    MmSfx_StopAtPos(MM_SE_EN_FFLY_FLY, &thisx->projectedPos);
    MmSfx_StopAtPos(MM_SE_EN_FFLY_DEAD, &thisx->projectedPos);
    MmSfx_StopAtPos(MM_SE_EN_COMMON_FREEZE, &thisx->projectedPos);
    Collider_DestroyJntSph(play, &this->collider);
}

static void EnBadBat_Update(Actor* thisx, PlayState* play) {
    EnBadBat* this = (EnBadBat*)thisx;

    BadBat_UpdateDamage(this, play);
    this->actionFunc(this, play);
    if (this->actionFunc != BadBat_Stunned) {
        Math_StepToF(&this->actor.shape.yOffset, BAD_BAT_BODY_HEIGHT, 200.0f);
    }
    BadBat_Move(this, play);
    if (this->collider.base.atFlags & AT_ON) {
        CollisionCheck_SetAT(play, &play->colChkCtx, &this->collider.base);
    }
    if (this->actionFunc == BadBat_DiveAttack) {
        CollisionCheck_SetOC(play, &play->colChkCtx, &this->collider.base);
    }
    if (this->collider.base.acFlags & AC_ON) {
        CollisionCheck_SetAC(play, &play->colChkCtx, &this->collider.base);
    }
}

static void EnBadBat_Draw(Actor* thisx, PlayState* play) {
    EnBadBat* this = (EnBadBat*)thisx;

    if (this->actor.projectedPos.z <= 0.0f) {
        return;
    }
    MmAssets_EnsureStrictTextureBindings();
    OPEN_DISPS(play->state.gfxCtx);
    Gfx_SetupDL_25Opa(play->state.gfxCtx);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, sSetupDL);
    gSPDisplayList(POLY_OPA_DISP++, sBodyDL);
    gSPDisplayList(POLY_OPA_DISP++, sWingDLs[this->wingFrame]);
    CLOSE_DISPS(play->state.gfxCtx);
}

static int sActorId = -1;

int NativeMmBadBat_Register(void) {
    if (sActorId >= 0) {
        return sActorId;
    }
    if (!MmAssets_IsAvailable()) {
        return -1;
    }
    sSetupDL = MmAssets_LoadDisplayListGraphStrict(OBJ_BAT "gBadBatSetupDL");
    sBodyDL = MmAssets_LoadDisplayListGraphStrict(OBJ_BAT "gBadBatBodyDL");
    if (!sSetupDL || !sBodyDL) {
        return -1;
    }
    for (s32 frame = 0; frame < BAD_BAT_WING_FRAMES; frame++) {
        sWingDLs[frame] = MmAssets_LoadDisplayListGraphStrict(sWingPaths[frame]);
        if (!sWingDLs[frame]) {
            return -1;
        }
    }
    sActorId = Partners_RegisterActor(
        "En_NeiMmBadBat", "Bad Bat (Majora's Mask)", ACTORCAT_ENEMY,
        ACTOR_FLAG_ATTENTION_ENABLED | ACTOR_FLAG_HOSTILE | ACTOR_FLAG_IGNORE_QUAKE | ACTOR_FLAG_CAN_ATTACH_TO_ARROW,
        sizeof(EnBadBat), EnBadBat_Init, EnBadBat_Destroy, EnBadBat_Update, EnBadBat_Draw);
    return sActorId;
}

int NativeMmBadBat_Id(void) {
    return sActorId;
}
