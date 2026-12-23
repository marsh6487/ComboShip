#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "din_fire_sword.h"
#include "soh/src/overlays/actors/ovl_En_Viewer/kakariko_purah.c"

#define MEDALLION_COLLISION_FIXTURE_EXTERNAL
#include "tests/fixtures/medallion_collision_inactive.h"
#undef MEDALLION_COLLISION_FIXTURE_EXTERNAL

SaveContext gSaveContext;
static PlayState sPlay;
static Player sPlayer;
static EnViewer sViewer;
static bool sAltAssets;
static bool sWorkbenchAvailable;
static bool sCutscene;
static unsigned sSpawns;
static unsigned sOffers;
static unsigned sGreetings;
static unsigned sModelReleases;

bool ResourceMgr_IsAltAssetsEnabled(void) {
    return sAltAssets;
}

uint8_t ResourceMgr_FileExists(const char* path) {
    assert(strcmp(path, "__OTR__custom/cor/kakariko_purah/Props/Workbench") == 0);
    return sWorkbenchAvailable;
}

Actor* Actor_Spawn(ActorContext* actorCtx, PlayState* play, s16 id, f32 x, f32 y, f32 z,
                   s16 pitch, s16 yaw, s16 roll, s16 params) {
    assert(id == ACTOR_EN_VIEWER && params == KAKARIKO_PURAH_PARAMS);
    assert(x == 988.0f && y == 80.0f && z == 1606.0f);
    assert(pitch == 0 && yaw == 0x0C00 && roll == 0);
    Actor* actor = &sViewer.actor;
    actor->id = id;
    actor->params = params;
    actor->room = play->roomCtx.curRoom.num;
    actor->world.pos = (Vec3f){ x, y, z };
    actor->home.rot.y = yaw;
    actor->shape.rot.y = yaw;
    actor->update = KakarikoPurah_Update;
    actor->next = actorCtx->actorLists[ACTORCAT_ITEMACTION].head;
    actorCtx->actorLists[ACTORCAT_ITEMACTION].head = actor;
    ++sSpawns;
    return actor;
}

s32 Player_InCsMode(PlayState* play) {
    return sCutscene;
}

u32 Actor_ProcessTalkRequest(Actor* actor, PlayState* play) {
    const bool accepted = (actor->flags & ACTOR_FLAG_TALK) != 0;
    actor->flags &= ~ACTOR_FLAG_TALK;
    return accepted;
}

s32 Actor_OfferTalk(Actor* actor, PlayState* play, f32 range) {
    assert(!sCutscene && range == 70.0f && actor->xzDistToPlayer <= range);
    ++sOffers;
    return true;
}

void SOHTradingPostVoice_Play(MMTradingPostVoiceCue cue) {
    assert(cue == MM_TRADING_POST_PURAH_GREETING);
    ++sGreetings;
}

void SOHFittedShopkeeper_Release(const TradingPostShopkeeperModel* model) {
    assert(model == sViewer.staticState.kakarikoPurah.model);
    ++sModelReleases;
}

void Actor_SetFocus(Actor* actor, f32 height) {}
void DinFireSword_FinishTeardown(PlayState* play) {}
uint8_t GameInteractor_SecondCollisionUpdate(void) { return false; }
s32 FrameAdvance_IsEnabled(PlayState* play) { return false; }

// The native collision object's attack tables also reference these services when instrumented.
Vec3f gSfxDefaultPos;
f32 gSfxDefaultFreqAndVolScale;
s8 gSfxDefaultReverb;
void lusprintf(const char* file, int32_t line, int32_t level, const char* fmt, ...) {}
void Effect_Add(PlayState* play, s32* index, s32 type, u8 arg3, u8 arg4, void* params) { assert(false); }
void EffectSsSibuki_SpawnBurst(PlayState* play, Vec3f* pos) { assert(false); }
void EffectSsHitMark_SpawnFixedScale(PlayState* play, s32 type, Vec3f* pos) { assert(false); }
void Audio_PlaySfxGeneral(u16 cue, Vec3f* pos, u8 token, f32* freq, f32* vol, s8* reverb) { assert(false); }
uint8_t DinFireSword_DamageEntry(PlayState* play, Actor* actor, const ColliderInfo* hit, uint32_t flags,
                                 uint8_t entry) {
    assert(false);
    return entry;
}

static void UpdatePurah(Actor* actor) {
    CollisionCheck_ClearContext(&sPlay, &sPlay.colChkCtx);
    KakarikoPurah_Update(actor, &sPlay);
    assert(sPlay.colChkCtx.colOCCount == (sCutscene ? 0 : 4));
}

static void UpdateFixturePlayer(Actor* actor, PlayState* play) {}

static Vec3f WorkbenchPush(Actor* actor, f32 x, f32 y, f32 z) {
    const f32 yaw = BINANG_TO_RAD(-30623);
    const f32 sine = sinf(yaw);
    const f32 cosine = cosf(yaw);
    sPlayer.actor.world.pos = (Vec3f){ 930.0f + x * cosine + z * sine, 80.0f + y,
                                       1624.0f - x * sine + z * cosine };
    sPlayer.actor.colChkInfo.displacement = (Vec3f){ 0 };
    Collider_UpdateCylinder(&sPlayer.actor, &sPlayer.cylinder);

    UpdatePurah(actor);
    assert(CollisionCheck_SetOC(&sPlay, &sPlay.colChkCtx, &sPlayer.cylinder.base) == 4);
    CollisionCheck_OC(&sPlay, &sPlay.colChkCtx);
    assert(actor->colChkInfo.displacement.x == 0.0f && actor->colChkInfo.displacement.z == 0.0f);

    const Vec3f push = sPlayer.actor.colChkInfo.displacement;
    return (Vec3f){ push.x * cosine - push.z * sine, push.y, push.x * sine + push.z * cosine };
}

static void CheckWorkbench(Actor* actor, const KakarikoPurah* purah) {
    for (s32 i = 0; i < ARRAY_COUNT(purah->workbenchColliders); ++i) {
        const ColliderCylinder* collider = &purah->workbenchColliders[i];
        const f32 benchToPurah = hypotf(collider->dim.pos.x - actor->world.pos.x,
                                        collider->dim.pos.z - actor->world.pos.z);
        assert(collider->base.actor == actor && collider->base.atFlags == AT_NONE && collider->base.acFlags == AC_NONE);
        assert(collider->dim.pos.y == 80.0f && collider->dim.height == 38.0f);
        assert(benchToPurah > collider->dim.radius + purah->collider.dim.radius);
    }

    const f32 playerRadius = 12.0f; // OoT's player cylinder radius in both hosts.
    ColliderCylinderInit playerCollider = sPurahCollider;
    playerCollider.base.ocFlags1 = OC1_ON | OC1_TYPE_ALL;
    playerCollider.base.ocFlags2 = OC2_TYPE_PLAYER;
    playerCollider.dim.radius = playerRadius;
    playerCollider.dim.height = 60.0f;
    sPlayer.actor.update = UpdateFixturePlayer;
    sPlayer.actor.colChkInfo.mass = 50;
    Collider_InitCylinder(&sPlay, &sPlayer.cylinder);
    Collider_SetCylinder(&sPlay, &sPlayer.cylinder, &sPlayer.actor, &playerCollider);

    for (s32 x = -45; x <= 45; x += 5) {
        assert(WorkbenchPush(actor, x, 0.0f, 20.0f).z > 0.0f);
        assert(WorkbenchPush(actor, x, 0.0f, -20.0f).z < 0.0f);
        assert(WorkbenchPush(actor, x, 0.0f, 38.0f).z == 0.0f);
    }
    assert(WorkbenchPush(actor, -45.0f, 0.0f, 0.0f).x < 0.0f);
    assert(WorkbenchPush(actor, 45.0f, 0.0f, 0.0f).x > 0.0f);
    const Vec3f above = WorkbenchPush(actor, 0.0f, 39.0f, 0.0f);
    assert(above.x == 0.0f && above.z == 0.0f);

    // Keep walking against the seam between neighboring colliders.
    f32 laneZ = 52.0f;
    for (s32 frame = 0; frame < 30; ++frame) {
        laneZ -= 4.0f;
        laneZ += WorkbenchPush(actor, 11.5f, 0.0f, laneZ).z;
        assert(laneZ > 30.0f);
    }
    Collider_DestroyCylinder(&sPlay, &sPlayer.cylinder);
}

int main(void) {
    KakarikoPurah_Spawn(NULL);
    sPlay.sceneNum = SCENE_KAKARIKO_VILLAGE;
    KakarikoPurah_Spawn(&sPlay);
    assert(sSpawns == 0);
    sWorkbenchAvailable = true;
    sPlay.sceneNum = SCENE_GRAVEYARD;
    KakarikoPurah_Spawn(&sPlay);
    sPlay.sceneNum = SCENE_KAKARIKO_VILLAGE;
    sPlay.roomCtx.curRoom.num = 1;
    KakarikoPurah_Spawn(&sPlay);
    assert(sSpawns == 0);
    sPlay.roomCtx.curRoom.num = 0;

    Actor otherViewer = { .id = ACTOR_EN_VIEWER, .params = 0x7FF0, .room = 0 };
    for (s32 layer = SCENE_LAYER_CHILD_DAY; layer < SCENE_LAYER_CUTSCENE_FIRST + 16; ++layer) {
        gSaveContext.sceneLayer = layer;
        sCutscene = layer >= SCENE_LAYER_CUTSCENE_FIRST;
        for (unsigned alt = 0; alt < 2; ++alt) {
            sAltAssets = alt != 0;
            sPlay.actorCtx.actorLists[ACTORCAT_ITEMACTION].head = &otherViewer;
            const unsigned expected = sSpawns + 1;
            KakarikoPurah_Spawn(&sPlay);
            KakarikoPurah_Spawn(&sPlay);
            assert(sSpawns == expected);
        }
    }
    sCutscene = false;

    static const s16 samples[2][PURAH_JOINT_COUNT * 3] = {
        { [8 * 3 + 2] = -120, [16 * 3] = 80 },
        { [8 * 3 + 2] = -150, [16 * 3] = 90 },
    };
    static const TradingPostShopkeeperModel model = { .idle = { samples[0], 2, PURAH_JOINT_COUNT } };
    KakarikoPurah* purah = &sViewer.staticState.kakarikoPurah;
    Actor* actor = &sViewer.actor;
    purah->model = &model;
    actor->colChkInfo.mass = MASS_IMMOVABLE;
    Collider_InitCylinder(&sPlay, &purah->collider);
    Collider_SetCylinder(&sPlay, &purah->collider, actor, &sPurahCollider);
    KakarikoPurah_InitWorkbenchColliders(purah, actor, &sPlay);
    sPlay.actorCtx.actorLists[ACTORCAT_PLAYER].head = &sPlayer.actor;
    sPlayer.actor.focus.pos.x = 50.0f;
    actor->xzDistToPlayer = 120.0f;
    UpdatePurah(actor);
    assert(sOffers == 0 && sGreetings == 0);
    assert(actor->shape.rot.y == 0x0C00);
    Vec3s joints[PURAH_JOINT_COUNT];
    KakarikoPurah_SamplePose(purah, joints);
    assert(joints[8].z == -150 && joints[16].x == 90);

    sPlayer.actor.focus.pos.x = -50.0f;
    actor->xzDistToPlayer = 60.0f;
    actor->yDistToPlayer = 50.0f;
    UpdatePurah(actor);
    assert(actor->shape.rot.y == 0x0C00 && sOffers == 0 && sGreetings == 0);
    KakarikoPurah_SamplePose(purah, joints);
    assert(joints[8].z == -120 && joints[16].x == 80);
    actor->yDistToPlayer = 0.0f;
    sCutscene = true;
    UpdatePurah(actor);
    assert(sOffers == 0 && sGreetings == 0);
    sCutscene = false;
    UpdatePurah(actor);
    assert(sOffers == 1 && sGreetings == 0);

    for (unsigned conversation = 1; conversation <= 2; ++conversation) {
        sCutscene = true;
        sPlayer.talkActor = actor;
        sPlayer.stateFlags1 = PLAYER_STATE1_TALKING;
        actor->flags |= ACTOR_FLAG_TALK;
        UpdatePurah(actor);
        UpdatePurah(actor);
        assert(actor->shape.rot.y == 0x0C00 && sGreetings == conversation);
        sCutscene = false;
        sPlayer.stateFlags1 = 0;
        UpdatePurah(actor);
        assert(sOffers == conversation + 1 && sGreetings == conversation);
    }

    actor->xzDistToPlayer = 200.0f;
    UpdatePurah(actor);
    assert(actor->shape.rot.y == actor->home.rot.y);
    assert(sWorkbenchYaw == -30623);
    CheckWorkbench(actor, purah);
    CollisionCheck_ClearContext(&sPlay, &sPlay.colChkCtx);
    KakarikoPurah_Destroy(actor, &sPlay);
    CollisionCheck_DestroyContext(&sPlay, &sPlay.colChkCtx);
    assert(sModelReleases == 1);
    puts("PASS Purah spawn, facing, idle, greetings, and native workbench collision");
}
