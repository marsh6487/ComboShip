#include "BanjoEggVisual.inc"

#define BANJO_EGG_MODEL "objects/object_banjo_grenade_egg/gBanjoGrenadeEggDL"
static const char sBanjoEggModel[] = "__OTR__" BANJO_EGG_MODEL;
#ifdef COMBO_BUILD
static const char sBanjoEggDrawPath[] = "__OTR__@" BANJO_EGG_RESOURCE_OWNER ":" BANJO_EGG_MODEL;
#else
static const char sBanjoEggDrawPath[] = "__OTR__" BANJO_EGG_MODEL;
#endif
#undef BANJO_EGG_MODEL

int ResourceMgr_IsGiModelAvailableForGame(const char* game, const char* path);

static bool BanjoEgg_Draw(PlayState* play, const EnBom* egg) {
    if (BanjoEgg_DrawNative(play, egg)) {
        return true;
    }
    // The host resource manager resolves extensionless egg archives and their alternate entries.
    if (!ResourceMgr_IsGiModelAvailableForGame(BANJO_EGG_RESOURCE_OWNER, sBanjoEggModel)) {
        return false;
    }

    GraphicsContext* gfx = play->state.gfxCtx;
    const uintptr_t begin = (uintptr_t)gfx->polyOpa.p;
    const uintptr_t end = (uintptr_t)gfx->polyOpa.d;
    if (begin >= end || end - begin < ALIGN16(sizeof(Mtx)) + 8 * sizeof(Gfx)) {
        return true; // The bomb fallback would also overrun the graphics arena.
    }

    OPEN_DISPS(gfx);
    BANJO_EGG_SETUP_OPA(gfx);
    gSPGrayscale(POLY_OPA_DISP++, false);
    gSPMatrix(POLY_OPA_DISP++, BANJO_EGG_FINALIZE_MATRIX(gfx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gDma1p(POLY_OPA_DISP++, G_DL_OTR_FILEPATH, sBanjoEggDrawPath, 0, G_DL_PUSH);
    BANJO_EGG_SETUP_OPA(gfx);
    CLOSE_DISPS(gfx);
    return true;
}

static void BanjoEgg_UpdateSparkles(PlayState* play, EnBom* egg) {
    const unsigned ticks = BanjoEgg_UpdateRate();
    egg->banjoEggVisualTicks += ticks;
    if (egg->actor.bgCheckFlags & BGCHECKFLAG_WATER) {
        return;
    }

    if (BanjoEgg_HasNativeSprite()) {
        const bool forward = egg->banjoEggSpawnParam == BOMB_SPAWN_BANJO_FORWARD_EGG;
        const float duration = forward ? 120.0f : 180.0f;
        const float spacing = 2.0f + 4.0f * fminf(egg->banjoEggVisualTicks / duration, 1.0f);
        float until = egg->banjoEggSparkleTicks - ticks;
        while (until <= 0.0f) {
            BanjoEgg_SpawnNativeSparkle(play, &egg->actor);
            until += spacing;
        }
        egg->banjoEggSparkleTicks = until;
        return;
    }
    if (play->gameplayFrames & 1) {
        return;
    }

    const s16 angle = (s16)(play->gameplayFrames * 0x278Du);
    const f32 x = Math_SinS(angle);
    const f32 z = Math_CosS(angle);
    Vec3f pos = { egg->actor.world.pos.x + 4.0f * x, egg->actor.world.pos.y + 4.0f, egg->actor.world.pos.z + 4.0f * z };
    Vec3f velocity = { 0.35f * x, -0.6f, 0.35f * z };
    Vec3f accel = { 0.0f, -0.14f, 0.0f };
    Color_RGBA8 core = { 222, 247, 255, 255 };
    Color_RGBA8 glow = { 45, 134, 255, 255 };
    BANJO_EGG_SPAWN_SPARKLE(play, &pos, &velocity, &accel, &core, &glow, 540, 12);
}

static Actor* BanjoEgg_Spawn(PlayState* play, const Player* player, BanjoEggDirection direction) {
    const bool forward = direction == BANJO_EGG_FORWARD;
    Vec3f origin = player->actor.world.pos;
    origin.y += forward ? 34.0f : 17.0f;
    const s16 yaw = forward ? player->actor.shape.rot.y : (s16)(player->actor.shape.rot.y + 0x8000);
    const f32 forwardOffset = forward ? 29.75f : 10.0f;
    // Match Kazooie's beak position over Banjo's lowered head at release.
    const f32 right = forward ? 7.25f : 0.0f;
    const f32 sinYaw = Math_SinS(yaw);
    const f32 cosYaw = Math_CosS(yaw);
    const f32 offsetX = sinYaw * forwardOffset + cosYaw * right;
    const f32 offsetZ = cosYaw * forwardOffset - sinYaw * right;
    Vec3f spawn = { origin.x + offsetX, origin.y, origin.z + offsetZ };
    Vec3f hit;
    CollisionPoly* hitPoly;
    s32 bgId;
    if (BgCheck_EntityLineTest1(&play->colCtx, &origin, &spawn, &hit, &hitPoly, true, false, false, false, &bgId)) {
        if (forward) {
            // Start on Banjo's side of the obstruction so the shot can hit
            // the wall instead of vanishing during the release animation.
            const f32 distance = hypotf(hit.x - origin.x, hit.z - origin.z);
            const f32 fraction = CLAMP((distance - 8.0f) / hypotf(offsetX, offsetZ), 0.0f, 1.0f);
            spawn.x = origin.x + offsetX * fraction;
            spawn.z = origin.z + offsetZ * fraction;
        } else {
            spawn = origin;
        }
    }
    if (forward) {
        // The bomb's native shape offset lifts the egg center seven units above its actor position.
        spawn.y -= 7.0f;
    }
    const s16 params = forward ? BOMB_SPAWN_BANJO_FORWARD_EGG : BOMB_SPAWN_BANJO_EGG;
    return Actor_Spawn(&play->actorCtx, play, ACTOR_EN_BOM, spawn.x, spawn.y, spawn.z, 0, yaw, 0, params);
}

static s32 BanjoEgg_CountActive(const PlayState* play) {
    s32 count = 0;
    for (const Actor* actor = BANJO_EGG_FIRST(play); actor != NULL; actor = actor->next) {
        if (actor->id == ACTOR_EN_BOM && actor->update != NULL && ((const EnBom*)actor)->banjoEggSpawnParam != 0) {
            ++count;
        }
    }
    return count;
}

#undef BANJO_EGG_FIRST
#undef BANJO_EGG_SPAWN_SPARKLE
#undef BANJO_EGG_ALLOC_GFX
#undef BANJO_EGG_SETUP_XLU
