/* The bottle flame, using the MM gameplay-keep flame and ice collider conventions. */
#include "global.h"
#include "objects/gameplay_keep/gameplay_keep.h"
#include "z_en_blue_fire.h"

typedef struct EnBlueFire {
    Actor actor;
    ColliderCylinder heat;
    LightInfo light;
    LightNode* lightNode;
    s16 timer;
    u8 spreading;
    u8 alpha;
    f32 sparkHeight;
} EnBlueFire;

// Ice surfaces already accept this fire damage flag. AT_TYPE_OTHER prevents the
// bottle from acting like a projectile against normal player-only targets.
static ColliderCylinderInit sHeatInit = {
    { COL_MATERIAL_NONE, AT_ON | AT_TYPE_OTHER, AC_NONE, OC1_NONE, OC2_NONE, COLSHAPE_CYLINDER },
    {
        ELEM_MATERIAL_UNK0,
        { DMG_FIRE_ARROW, 0, 0 },
        { 0, 0, 0 },
        ATELEM_ON | ATELEM_SFX_NONE,
        ACELEM_NONE,
        OCELEM_NONE,
    },
    { 12, 60, 0, { 0, 0, 0 } },
};

static void EnBlueFire_Init(Actor* actor, PlayState* play) {
    EnBlueFire* fire = (EnBlueFire*)actor;

    fire->alpha = 255;
    actor->cullingVolumeDistance = 1000.0f;
    actor->cullingVolumeScale = 400.0f;
    actor->cullingVolumeDownward = 1000.0f;
    actor->gravity = -0.3f;
    actor->terminalVelocity = -4.0f;
    actor->shape.rot.x = 0;
    actor->world.rot.x = 0;

    if (actor->params == BLUE_FIRE_SOURCE || actor->params == BLUE_FIRE_RELEASED) {
        Lights_PointNoGlowSetInfo(&fire->light, actor->world.pos.x, actor->world.pos.y + 10.0f, actor->world.pos.z, 65,
                                  90, 125, 0);
        fire->lightNode = LightContext_InsertLight(play, &play->lightCtx, &fire->light);
    }

    switch (actor->params) {
        case BLUE_FIRE_SOURCE:
            Actor_SetScale(actor, 0.0074f);
            actor->shape.yOffset = -1000.0f;
            actor->flags |= ACTOR_FLAG_ATTENTION_ENABLED;
            Actor_SetFocus(actor, 10.0f);
            break;
        case BLUE_FIRE_RELEASED:
            Actor_SetScale(actor, 0.00002f);
            Collider_InitAndSetCylinder(play, &fire->heat, actor, &sHeatInit);
            fire->timer = 200;
            break;
        case BLUE_FIRE_SPARK:
        case BLUE_FIRE_SMALL_SPARK:
            Actor_SetScale(actor, 0.0008f);
            fire->timer = 44;
            fire->sparkHeight = (Rand_ZeroOne() * 0.005f) + (actor->params == BLUE_FIRE_SPARK ? 0.004f : 0.003f);
            actor->speed = (Rand_ZeroOne() * 1.6f) + 0.5f;
            break;
        default:
            Actor_Kill(actor);
            break;
    }
}

static void EnBlueFire_Destroy(Actor* actor, PlayState* play) {
    EnBlueFire* fire = (EnBlueFire*)actor;

    if (fire->lightNode != NULL) {
        LightContext_RemoveLight(play, &play->lightCtx, fire->lightNode);
    }
    if (actor->params == BLUE_FIRE_RELEASED) {
        Collider_DestroyCylinder(play, &fire->heat);
    }
}

static void EnBlueFire_Scatter(Actor* actor, PlayState* play, s32 count, BlueFireType sparkType) {
    for (s32 i = 0; i < count; i++) {
        s16 yaw = i * (0x10000 / count) + (s32)(Rand_ZeroOne() * 1000.0f) - 500;
        Actor_Spawn(&play->actorCtx, play, ACTOR_EN_BLUE_FIRE, actor->world.pos.x, actor->world.pos.y,
                    actor->world.pos.z, 0, yaw, 0, sparkType);
    }
}

static void EnBlueFire_SetScale(Actor* actor, f32 xz, f32 y, f32 xzStep, f32 yStep) {
    Math_StepToF(&actor->scale.x, xz, xzStep);
    Math_StepToF(&actor->scale.y, y, yStep);
    actor->scale.z = actor->scale.x;
}

static void EnBlueFire_Update(Actor* actor, PlayState* play) {
    EnBlueFire* fire = (EnBlueFire*)actor;

    if (fire->lightNode != NULL) {
        s32 brightness = fire->alpha;
        s32 flicker = 55 + (s32)(Rand_ZeroOne() * 30.0f);
        Lights_PointSetPosition(&fire->light, actor->world.pos.x, actor->world.pos.y + 10.0f, actor->world.pos.z);
        Lights_PointSetColorAndRadius(&fire->light, 65, 105, 150, flicker * brightness / 255);
    }

    if (actor->params == BLUE_FIRE_SOURCE) {
        if (Actor_HasParent(actor, play)) {
            actor->parent = NULL;
        } else {
            Actor_OfferGetItem(actor, play, GI_MAX, 60.0f, 100.0f);
        }
        Actor_PlaySfx_Flagged2(actor, NA_SE_EV_FIRE_PILLAR_S - SFX_FLAG);
        return;
    }

    if (--fire->timer <= 0) {
        Actor_Kill(actor);
        return;
    }

    if (actor->params == BLUE_FIRE_RELEASED) {
        Actor_PlaySfx_Flagged2(actor, NA_SE_IT_FLAME - SFX_FLAG);
        if (!fire->spreading) {
            EnBlueFire_SetScale(actor, 0.0017f, 0.0017f, 0.00008f, 0.00008f);
            if (actor->bgCheckFlags & BGCHECKFLAG_GROUND) {
                fire->spreading = true;
                fire->timer = 60;
                EnBlueFire_Scatter(actor, play, 8, BLUE_FIRE_SPARK);
            }
        } else {
            if (fire->timer > 20) {
                EnBlueFire_SetScale(actor, 0.011f, 0.006f, 0.00014f, 0.00012f);
            } else {
                EnBlueFire_SetScale(actor, 0.0001f, 0.0001f, 0.00015f, 0.00015f);
            }
            if (fire->timer == 46) {
                EnBlueFire_Scatter(actor, play, 10, BLUE_FIRE_SMALL_SPARK);
            }
        }
    } else {
        if (fire->timer > 20) {
            EnBlueFire_SetScale(actor, 0.006f, fire->sparkHeight * 0.667f, 0.00016f, 0.00014f);
        } else {
            EnBlueFire_SetScale(actor, 0.0001f, 0.0001f, 0.00015f, 0.00015f);
        }
        Math_StepToF(&actor->speed, 0.0f, 0.06f);
    }

    Actor_MoveWithGravity(actor);
    Actor_UpdateBgCheckInfo(play, actor, 10.0f, actor->scale.x * 3500.0f, 0.0f,
                            UPDBGCHECKINFO_FLAG_1 | UPDBGCHECKINFO_FLAG_4);
    if (fire->timer < 25) {
        fire->alpha = CLAMP_MIN((s32)fire->alpha - 10, 0);
    }
    if (actor->params == BLUE_FIRE_RELEASED && fire->spreading && fire->timer < 40 && fire->alpha > 100) {
        Collider_UpdateCylinder(actor, &fire->heat);
        fire->heat.dim.radius = actor->scale.x * 6000.0f;
        fire->heat.dim.height = actor->scale.y * 8000.0f;
        CollisionCheck_SetAT(play, &play->colChkCtx, &fire->heat.base);
    }
}

static void EnBlueFire_Draw(Actor* actor, PlayState* play) {
    EnBlueFire* fire = (EnBlueFire*)actor;

    OPEN_DISPS(play->state.gfxCtx);
    Gfx_SetupDL25_Xlu(play->state.gfxCtx);
    gSPSegment(POLY_XLU_DISP++, 0x08,
               Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, 0, 0, 32, 64, 1, 0, (play->state.frames * -20) & 0x1FF, 32,
                                  128, 0, 0, 0, -20));
    gDPSetPrimColor(POLY_XLU_DISP++, 0x80, 0x80, 170, 255, 255, fire->alpha);
    gDPSetEnvColor(POLY_XLU_DISP++, 0, 150, 255, 0);
    Matrix_RotateYS(BINANG_ROT180(Camera_GetCamDirYaw(GET_ACTIVE_CAM(play)) - actor->shape.rot.y), MTXMODE_APPLY);
    MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
    gSPDisplayList(POLY_XLU_DISP++, gEffFire1DL);
    CLOSE_DISPS(play->state.gfxCtx);
}

ActorProfile En_Blue_Fire_Profile = {
    ACTOR_EN_BLUE_FIRE, ACTORCAT_ITEMACTION, ACTOR_FLAG_UPDATE_CULLING_DISABLED,
    GAMEPLAY_KEEP,      sizeof(EnBlueFire),  EnBlueFire_Init,
    EnBlueFire_Destroy, EnBlueFire_Update,   EnBlueFire_Draw,
};
