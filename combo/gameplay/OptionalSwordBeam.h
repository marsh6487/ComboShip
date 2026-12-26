#ifndef COMBO_OPTIONAL_SWORD_BEAM_H
#define COMBO_OPTIONAL_SWORD_BEAM_H

#include "PlayerGraphicsPreferences.h"

#define OPTIONAL_BEAM_SPEED 28.0f
#define OPTIONAL_BEAM_FADE_STEP 0.085f
#define OPTIONAL_BEAM_SCALE 6
#define OPTIONAL_BEAM_MAX_TARGET_DISTANCE 320.0f
#define OPTIONAL_BEAM_HEIGHT 36

// Native beam growth places the collider one radius ahead of its center. Check
// the leading edge of the next cylinder so the swing cannot hit through a wall.
static inline s32 OptionalBeam_Move(PlayState* play, Actor* beam) {
    const f32 dx = -Math_SinS(beam->shape.rot.y);
    const f32 dz = -Math_CosS(beam->shape.rot.y);
    const f32 horizontalSpeed = Math_CosS(beam->world.rot.x) * OPTIONAL_BEAM_SPEED;
    Vec3f next = { beam->world.pos.x + dx * horizontalSpeed,
                   beam->world.pos.y - Math_SinS(beam->world.rot.x) * OPTIONAL_BEAM_SPEED,
                   beam->world.pos.z + dz * horizontalSpeed };
    // The native cylinder can grow by up to two scale units on this tick.
    f32 nextScale = beam->scale.x + 2.0f;
    if (nextScale > OPTIONAL_BEAM_SCALE) {
        nextScale = OPTIONAL_BEAM_SCALE;
    }
    Vec3f leadingEdge = { next.x + dx * 10.0f * nextScale, next.y, next.z + dz * 10.0f * nextScale };
    Vec3f hit;
    CollisionPoly* poly;
    s32 bgId;
    if (BgCheck_EntityLineTest1(&play->colCtx, &beam->world.pos, &leadingEdge, &hit, &poly, true, true, true, false,
                                &bgId)) {
        Actor_Kill(beam);
        return false;
    }
    beam->world.pos = next;
    return true;
}

static inline s32 OptionalBeam_TrySpawn(PlayState* play, Player* player, s32 style, s16 fierceParams,
                                        s16 shadowParams) {
    if ((style != SWORD_BEAM_FIERCE_DEITY && style != SWORD_BEAM_SHADOW) ||
        !SwordElement_IsRegularSword(play, player) || Play_InCsMode(play)) {
        return false;
    }
    // Limb draw caches may be stale on the first swing after a scene load.
    Vec3f origin = player->actor.world.pos;
    origin.y += Player_GetHeight(player) * 0.55f;
    s16 pitch = 0;
    s16 yaw = player->actor.shape.rot.y;
    Actor* target = player->focusActor;
    if (target != NULL && target->update != NULL && Player_CheckHostileLockOn(player) &&
        (target->category == ACTORCAT_ENEMY || target->category == ACTORCAT_BOSS) &&
        Math_Vec3f_DistXYZ(&origin, &target->focus.pos) <= OPTIONAL_BEAM_MAX_TARGET_DISTANCE) {
        pitch = Math_Vec3f_Pitch(&origin, &target->focus.pos);
        yaw = Math_Vec3f_Yaw(&origin, &target->focus.pos);
    }
    return Actor_Spawn(&play->actorCtx, play, ACTOR_EN_M_THUNDER, origin.x, origin.y, origin.z, pitch, yaw, 0,
                       style == SWORD_BEAM_SHADOW ? shadowParams : fierceParams) != NULL;
}

static inline Color_RGBA8 OptionalBeam_PrimColor(s32 shadow) {
    return shadow ? (Color_RGBA8){ 255, 38, 57, 255 } : (Color_RGBA8){ 170, 255, 255, 255 };
}

static inline Color_RGBA8 OptionalBeam_EnvColor(s32 shadow) {
    return shadow ? (Color_RGBA8){ 12, 0, 4, 128 } : (Color_RGBA8){ 0, 100, 255, 128 };
}

static inline void OptionalBeam_DrawColors(Gfx** disp, u16 alpha, s32 shadow) {
    Color_RGBA8 prim = OptionalBeam_PrimColor(shadow);
    Color_RGBA8 env = OptionalBeam_EnvColor(shadow);
    Gfx* gfx = *disp;
    gDPSetPrimColor(gfx++, 0, 0x80, prim.r, prim.g, prim.b, alpha);
    gDPSetEnvColor(gfx++, env.r, env.g, env.b, env.a);
    *disp = gfx;
}

static inline void OptionalBeam_Pulse(PlayState* play, Actor* beam, LightInfo* light, f32 fade, s32 shadow,
                                      void (*spawnSpark)(PlayState*, Vec3f*, Vec3f*, Vec3f*, Color_RGBA8*,
                                                         Color_RGBA8*)) {
    Color_RGBA8 prim = OptionalBeam_PrimColor(shadow);
    Color_RGBA8 env = OptionalBeam_EnvColor(shadow);
    const s16 phase = (s16)(s32)((1.0f - fade) * 0x10000);
    const f32 lightRadius = (96.0f + 16.0f * Math_SinS(phase)) * fade;
    Lights_PointNoGlowSetInfo(light, beam->world.pos.x, beam->world.pos.y, beam->world.pos.z, prim.r * fade,
                              prim.g * fade, prim.b * fade, lightRadius);

    // Emit at the middle of the just-traveled segment. Small particles carry
    // forward momentum and trace a continuous ribbon instead of jumping sides.
    const Vec3f travel = { beam->world.pos.x - beam->prevPos.x, beam->world.pos.y - beam->prevPos.y,
                           beam->world.pos.z - beam->prevPos.z };
    Vec3f velocity = { travel.x * 0.13f, travel.y * 0.13f + 0.45f, travel.z * 0.13f };
    Vec3f accel = { 0.0f, -0.025f, 0.0f };
    const f32 sweep = Math_SinS(phase) * beam->scale.y * 1.2f;
    Vec3f pos = { beam->prevPos.x + travel.x * 0.5f, beam->prevPos.y + travel.y * 0.5f + sweep,
                  beam->prevPos.z + travel.z * 0.5f };
    spawnSpark(play, &pos, &velocity, &accel, &prim, &env);
}

#endif
