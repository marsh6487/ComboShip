#pragma once
// Included after the six private form implementations in each player's translation unit.
// A cosmetic material, reflected model or echo skeleton cannot create a second body light.
#include "FieldEmitter.h"

static void MedallionLighting_Draw(PlayState* play, Player* p, int localBody) {
    if (!play || !p || p != GET_PLAYER(play) || !(p->actor.scale.y > 0.f) ||
        !CVarGetInteger(FIELD_ENV_CVAR("Enabled"), 0))
        return;
    const int room = play->roomCtx.curRoom.num;
    if (room < 0)
        return;
    unsigned color = 0;
    float gain = .56f;
    const float wave = Math_SinS((s16)(play->gameplayFrames * 0x650u));

    if (sHydro.play == play && sHydro.room == room && Hydromancer_IsActive(p)) {
        if (localBody && !sHydro.firstPerson && HydroBodyReady(p))
            color = FIELD_AQUA;
        for (unsigned i = 0; i < sizeof(sHydro.shots) / sizeof(sHydro.shots[0]); ++i) {
            const HydroShot* shot = &sHydro.shots[i];
            if (shot->life && shot->kind == HYDRO_BOLT)
                FieldEmitter_Write(play, FIELD_EMITTER_MAGIC, shot->pos, NULL, FIELD_AQUA, 154,
                                   shot->life == 1 ? .43f : .86f);
        }
    } else if (sLuminary.play == play && sLuminary.room == room && LuminaryActive(p)) {
        if (localBody && !sLuminary.firstPerson && LuminaryBodyReady(p)) {
            color = FIELD_RADIANCE;
            gain = .72f;
        }
        if (sLuminary.actions.phase == LUMINARY_FLIGHT && sLuminary.dartTicks)
            FieldEmitter_Write(play, FIELD_EMITTER_MAGIC, sLuminary.dart, NULL, FIELD_RADIANCE, 185, 1.f);
        if (sLuminary.actions.phase == LUMINARY_DISCHARGE)
            FieldEmitter_Write(play, FIELD_EMITTER_MAGIC, sLuminary.beamEnd, NULL, FIELD_RADIANCE, 220, 1.f);
    } else if (!localBody) {
        return;
    } else if (sSoulweaver.play == play && sSoulweaver.room == room && !sSoulweaver.firstPerson &&
               SoulweaverActive(p)) {
        if (SoulweaverBodyReady(p))
            color = FIELD_SOUL;
        gain *= SoulweaverBodyOpacity(p) / 255.f;
        // Both actual bolts carry light. The skeleton emitting the second bolt stays translucent.
        for (unsigned i = 0; i < sizeof(sSoulweaver.bolts) / sizeof(sSoulweaver.bolts[0]); ++i) {
            const SoulweaverBolt* bolt = &sSoulweaver.bolts[i];
            if (bolt->life || bolt->registered)
                FieldEmitter_Write(play, FIELD_EMITTER_MAGIC, bolt->pos, &bolt->prev, i ? 0xFFAB42 : FIELD_SOUL,
                                   bolt->charged ? 210 : 148, .86f);
        }
    } else if (sZephyr.play == play && sZephyr.room == room && ZephyrBodyReady(p)) {
        color = FIELD_WIND;
        if (sZephyr.actions.phase == ZEPHYR_VORTEX && sZephyr.vortexValid) {
            Vec3f center = sZephyr.vortex;
            center.y += 25.f;
            FieldEmitter_Write(play, FIELD_EMITTER_MAGIC, center, NULL, FIELD_WIND, 165, .72f);
        }
    } else if (sNightstalker.play == play && sNightstalker.room == room && NightstalkerBodyReady(p)) {
        if (NightstalkerMaterialPhase(p) == 0) {
            color = FIELD_CRIMSON;
            gain = .39f;
        }
        if (sNightstalker.actions.phase == NIGHTSTALKER_SLASH && sNightstalker.actions.ticks >= 9 &&
            sNightstalker.trailCount >= 2 &&
            sNightstalker.trailCount <= sizeof(sNightstalker.trail) / sizeof(sNightstalker.trail[0])) {
            const unsigned tip = sNightstalker.trailCount - 1;
            FieldEmitter_Write(play, FIELD_EMITTER_MAGIC, sNightstalker.trail[tip], &sNightstalker.trail[tip - 1],
                               FIELD_CRIMSON, 122, .75f);
        }
    } else if (PyrebornRoomReady(play) && PyrebornActive(p) && !sPyreborn.firstPerson) {
        if (PyrebornBodyReady(p))
            color = FIELD_FLAME;
        gain = .67f + wave * .06f;
        // Use a single real fire anchor for the field, even in long cinder trails.
        if (sPyreborn.eruptionLife) {
            Vec3f center = sPyreborn.eruption;
            center.y += 38.f;
            FieldEmitter_Write(play, FIELD_EMITTER_MAGIC, center, NULL, FIELD_FLAME, 248, sPyreborn.eruptionLife / 6.f);
        } else {
            const PyrebornFire* fire = &sPyreborn.wall[PYREBORN_WALL_MAX / 2];
            if (!fire->life) {
                for (unsigned i = 0; i < PYREBORN_CINDER_MAX; ++i)
                    if (sPyreborn.trail[i].life > fire->life)
                        fire = &sPyreborn.trail[i];
            }
            if (fire->life) {
                Vec3f center = fire->pos;
                center.y += 17.f;
                FieldEmitter_Write(play, FIELD_EMITTER_MAGIC, center, NULL, FIELD_FLAME, 139, fire->life / 16.f);
            }
        }
    }

    if (color) {
        Vec3f center = p->actor.world.pos, previous = p->actor.prevPos;
        const float height = StoneVfx_Height(p) * .60f;
        center.y += height;
        previous.y += height;
        FieldEmitter_Write(play, FIELD_EMITTER_FORM, center, &previous, color, color == FIELD_CRIMSON ? 115 : 164,
                           gain * (.94f + .06f * wave));
    }
}
