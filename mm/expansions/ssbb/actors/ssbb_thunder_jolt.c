/**
 * ssbb_thunder_jolt.c — Pikachu's Thunder Jolt projectile
 *
 * Electric ball that travels forward, bouncing along the terrain.
 * Damages enemies with electric/magic damage on contact.
 * Disappears after 90 frames or on hit.
 */

#include "ssbb_thunder_jolt.h"
#include "objects/gameplay_keep/gameplay_keep.h"

#define JOLT_LIFETIME 30     // 1.5 seconds at 20 updates per second
#define JOLT_SPEED 8.0f      // Forward speed
#define JOLT_BOUNCE_VEL 4.0f // Bounce impulse
#define JOLT_GRAVITY -0.8f   // Gravity per frame
#define JOLT_RADIUS 15       // Visual/collider radius

// Collider init — sphere AT (attacks enemies)
static ColliderSphereInit sJoltColliderInit = {
    {
        COL_MATERIAL_NONE,
        AT_ON | AT_TYPE_PLAYER,
        AC_NONE,
        OC1_NONE,
        OC2_NONE,
        COLSHAPE_SPHERE,
    },
    {
        ELEM_MATERIAL_UNK0,
        { DMG_ZORA_BARRIER, 0x00, 0x04 },
        { 0x00000000, 0x00, 0x00 },
        ATELEM_ON | ATELEM_SFX_HARD,
        ACELEM_NONE,
        OCELEM_NONE,
    },
    { 0, { { 0, 0, 0 }, 15 }, 100 },
};

static void SSBBThunderJolt_Init(Actor* thisx, PlayState* play) {
    SSBBThunderJolt* this = (SSBBThunderJolt*)thisx;

    // Set initial velocity in facing direction
    thisx->speed = JOLT_SPEED;
    thisx->velocity.y = 2.0f; // slight upward arc

    thisx->gravity = JOLT_GRAVITY;
    thisx->terminalVelocity = -10.0f;

    this->timer = JOLT_LIFETIME;

    // Init collider
    Collider_InitSphere(play, &this->collider);
    Collider_SetSphere(play, &this->collider, thisx, &sJoltColliderInit);
}

static void SSBBThunderJolt_Destroy(Actor* thisx, PlayState* play) {
    SSBBThunderJolt* this = (SSBBThunderJolt*)thisx;
    Collider_DestroySphere(play, &this->collider);
}

static void SSBBThunderJolt_Update(Actor* thisx, PlayState* play) {
    SSBBThunderJolt* this = (SSBBThunderJolt*)thisx;

    // Countdown
    if (--this->timer <= 0 || (this->collider.base.atFlags & AT_HIT) || (thisx->bgCheckFlags & BGCHECKFLAG_WALL)) {
        // Spawn electric burst effect on death
        static Color_RGBA8 yellow = { 255, 230, 50, 255 };
        static Color_RGBA8 white = { 255, 255, 200, 255 };
        Vec3f zero = { 0, 0, 0 };
        EffectSsBlast_Spawn(play, &thisx->world.pos, &zero, &zero, &yellow, &white, 40, -3, 2, 6);
        Actor_Kill(thisx);
        return;
    }

    // Move
    Actor_MoveWithGravity(thisx);

    // Floor check for bouncing
    Actor_UpdateBgCheckInfo(play, thisx, 10.0f, JOLT_RADIUS, 0.0f, UPDBGCHECKINFO_FLAG_1 | UPDBGCHECKINFO_FLAG_4);

    // Bounce off floor
    if (thisx->bgCheckFlags & BGCHECKFLAG_GROUND) {
        thisx->world.pos.y = thisx->floorHeight;
        thisx->velocity.y = JOLT_BOUNCE_VEL;
    }

    // Update collider position
    this->collider.dim.worldSphere.center.x = (s16)thisx->world.pos.x;
    this->collider.dim.worldSphere.center.y = (s16)thisx->world.pos.y;
    this->collider.dim.worldSphere.center.z = (s16)thisx->world.pos.z;
    this->collider.dim.worldSphere.radius = (s16)JOLT_RADIUS;

    CollisionCheck_SetAT(play, &play->colChkCtx, &this->collider.base);

    // Electric sparkle particles
    if ((play->gameplayFrames % 3) == 0) {
        static Color_RGBA8 primYellow = { 255, 230, 50, 255 };
        static Color_RGBA8 envWhite = { 255, 255, 200, 200 };
        Vec3f sparkVel = { 0, 1.0f, 0 };
        Vec3f sparkAccel = { 0, 0, 0 };
        EffectSsBlast_Spawn(play, &thisx->world.pos, &sparkVel, &sparkAccel, &primYellow, &envWhite, 15, -2, 1, 3);
    }
}

static void SSBBThunderJolt_Draw(Actor* thisx, PlayState* play) {
    OPEN_DISPS(play->state.gfxCtx);

    Gfx_SetupDL25_Xlu(play->state.gfxCtx);

    gDPPipeSync(POLY_XLU_DISP++);
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 255, 230, 50, 180);
    gDPSetEnvColor(POLY_XLU_DISP++, 120, 180, 255, 128);

    Matrix_Translate(thisx->world.pos.x, thisx->world.pos.y, thisx->world.pos.z, MTXMODE_NEW);
    Matrix_Mult(&play->billboardMtxF, MTXMODE_APPLY);
    // Pulsing scale
    f32 pulse = 1.0f + 0.2f * sinf(play->gameplayFrames * 0.3f);
    Matrix_Scale(JOLT_RADIUS * pulse * 0.01f, JOLT_RADIUS * pulse * 0.01f, JOLT_RADIUS * pulse * 0.01f, MTXMODE_APPLY);

    MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);

    // Use gameplay_keep sphere DL (same as Navi's glow)
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)gEffFlash1DL);

    CLOSE_DISPS(play->state.gfxCtx);
}

ActorProfile SsbbThunderJolt_Profile = {
    ACTOR_SSBB_THUNDER_JOLT, ACTORCAT_ITEMACTION,     ACTOR_FLAG_UPDATE_CULLING_DISABLED,
    GAMEPLAY_KEEP,           sizeof(SSBBThunderJolt), SSBBThunderJolt_Init,
    SSBBThunderJolt_Destroy, SSBBThunderJolt_Update,  SSBBThunderJolt_Draw,
};

void SSBBThunderJolt_Spawn(PlayState* play, Player* player) {
    s16 yaw = player->actor.shape.rot.y;
    f32 spawnDist = 25.0f;

    Actor_Spawn(&play->actorCtx, play, ACTOR_SSBB_THUNDER_JOLT, player->actor.world.pos.x + Math_SinS(yaw) * spawnDist,
                player->actor.world.pos.y + 18.0f, player->actor.world.pos.z + Math_CosS(yaw) * spawnDist, 0, yaw, 0,
                0);
}
