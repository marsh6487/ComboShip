#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "soh/src/overlays/actors/ovl_En_Viewer/waterfall_irene.c"
#include "soh/frame_interpolation.h"

SaveContext gSaveContext;

void* GameState_Alloc(GameState* state, size_t size, char* file, s32 line) {
    static MtxF stack[20];
    assert(size == sizeof(stack));
    return stack;
}

f32 Math_CosS(s16 angle) { return cosf(BINANG_TO_RAD(angle)); }
f32 Math_SinS(s16 angle) { return sinf(BINANG_TO_RAD(angle)); }
f32 Math_FAtan2F(f32 y, f32 x) { return atan2f(y, x); }
void FrameInterpolation_RecordMatrixPush(void) {}
void FrameInterpolation_RecordMatrixPop(void) {}
void FrameInterpolation_RecordMatrixScale(f32 x, f32 y, f32 z, u8 mode) {}
void FrameInterpolation_RecordMatrixTranslateRotateZYX(Vec3f* position, Vec3s* rotation) {}
void FrameInterpolation_RecordMatrixSetTranslateRotateYXZ(f32 x, f32 y, f32 z, Vec3s* rotation) {}

s32 CVarGetInteger(const char* name, s32 defaultValue) { return 0; }
void WorldLighting_ApplyFlameFlicker(LightInfo* info, u8* r, u8* g, u8* b) {}


static bool inCutscene;
static s32 talkOffers;
static s32 greetings;
static bool talkOccluded;
static bool archiveAvailable;
static unsigned spawns;
static EnViewer placedIrene;
static Player player;

uint8_t ResourceMgr_FileExists(const char* path) {
    assert(strcmp(path, "custom/cor/kokiri_graveyard_passage/Irene/Props/Lantern") == 0);
    return archiveAvailable;
}

Actor* Actor_Spawn(ActorContext* actorCtx, PlayState* play, s16 id, f32 x, f32 y, f32 z,
                   s16 pitch, s16 yaw, s16 roll, s16 params) {
    assert(id == ACTOR_EN_VIEWER && params == WATERFALL_IRENE_PARAMS);
    assert(x == 475.0f && y == 6.0f && z == -516.0f);
    assert(pitch == 0 && yaw == -2048 && roll == 0);
    Actor* actor = &placedIrene.actor;
    actor->id = id;
    actor->params = params;
    actor->room = play->roomCtx.curRoom.num;
    actor->update = WaterfallIrene_Update;
    actor->next = actorCtx->actorLists[ACTORCAT_ITEMACTION].head;
    actorCtx->actorLists[ACTORCAT_ITEMACTION].head = actor;
    ++spawns;
    return actor;
}

static void CheckIrenePlacement(void) {
    static PlayState play;
    Actor bakedIrene = {
        .id = ACTOR_EN_VIEWER, .params = WATERFALL_IRENE_PARAMS, .room = 0, .update = WaterfallIrene_Update,
    };

    WaterfallIrene_Spawn(NULL);
    play.sceneNum = SCENE_KOKIRI_FOREST;
    WaterfallIrene_Spawn(&play);
    archiveAvailable = true;
    play.sceneNum = SCENE_GRAVEYARD;
    WaterfallIrene_Spawn(&play);
    play.sceneNum = SCENE_KOKIRI_FOREST;
    play.roomCtx.curRoom.num = 1;
    WaterfallIrene_Spawn(&play);
    assert(spawns == 0);

    play.roomCtx.curRoom.num = 0;
    for (s32 layer = SCENE_LAYER_CHILD_DAY; layer < SCENE_LAYER_CUTSCENE_FIRST + 16; ++layer) {
        gSaveContext.sceneLayer = layer;
        inCutscene = layer >= SCENE_LAYER_CUTSCENE_FIRST;
        const unsigned before = spawns;

        // The fallback stays idempotent when the room already supplies its own entry.
        play.actorCtx.actorLists[ACTORCAT_ITEMACTION].head = &bakedIrene;
        WaterfallIrene_Spawn(&play);
        assert(spawns == before);

        play.actorCtx.actorLists[ACTORCAT_ITEMACTION].head = NULL;
        WaterfallIrene_Spawn(&play);
        WaterfallIrene_Spawn(&play);
        assert(spawns == before + 1);
    }
    inCutscene = false;
}

s32 Player_InCsMode(PlayState* play) {
    return inCutscene;
}

u32 Actor_ProcessTalkRequest(Actor* actor, PlayState* play) {
    const bool accepted = (actor->flags & ACTOR_FLAG_TALK) != 0;
    actor->flags &= ~ACTOR_FLAG_TALK;
    return accepted;
}

s32 Actor_OfferTalk(Actor* actor, PlayState* play, f32 distance) {
    assert(!inCutscene && !talkOccluded && distance == 290.0f && actor->xzDistToPlayer <= distance);
    ++talkOffers;
    return true;
}

s32 BgCheck_AnyLineTest1(CollisionContext* colCtx, Vec3f* start, Vec3f* end, Vec3f* hit, CollisionPoly** poly,
                         s32 chkOneFace) {
    assert(start == &player.actor.focus.pos && !chkOneFace);
    return talkOccluded;
}

void SOHTradingPostVoice_Play(MMTradingPostVoiceCue cue) {
    assert(cue == MM_TRADING_POST_IRENE_GREETING);
    ++greetings;
}

int main(void) {
    CheckIrenePlacement();
    static EnViewer viewer;
    static PlayState play;
    static s16 idle[64][48];
    static s16 notice[72][48];
    static TradingPostShopkeeperModel model;
    model.idle = (TradingPostShopkeeperMotion){ &idle[0][0], 64, 16 };
    model.notice = (TradingPostShopkeeperMotion){ &notice[0][0], 72, 16 };
    WaterfallIrene* irene = &viewer.waterfallIrene;
    Actor* actor = &viewer.actor;
    *irene = (WaterfallIrene){ .model = &model, .noticeFrame = -1, .armed = true };
    static StandardLimb limbs[15];
    static void* skeleton[15];
    for (s32 i = 0; i < 15; ++i) {
        skeleton[i] = &limbs[i];
    }
    limbs[7].jointPos.x = 100;
    limbs[11].jointPos.y = 100;
    limbs[12].jointPos.z = 300;
    limbs[13].jointPos.x = 50;
    model.eyes[TRADING_POST_EYE_OPEN].skeleton = skeleton;
    for (s32 f = 0; f < 64; ++f) {
        idle[f][14 * 3] = 0x4000;
    }
    for (s32 f = 0; f < 72; ++f) {
        notice[f][14 * 3] = 0x4000;
    }
    Matrix_Init(&play.state);
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &player.actor;
    talkOccluded = true;
    actor->scale = (Vec3f){ .01f, .01f, .01f };
    actor->world.pos = (Vec3f){ 10.f, 20.f, 30.f };
    actor->xzDistToPlayer = 200.0f;
    WaterfallIrene_Update(actor, &play);
    assert(irene->idleFrame == 1 && irene->noticeFrame == -1 && irene->armed);
    assert(irene->light.type == LIGHT_POINT_GLOW && irene->light.params.point.radius == 62);
    assert(fabsf(irene->gripPosition.x - 14.65f) < .002f);
    assert(fabsf(irene->gripPosition.y - 19.55f) < .002f);
    assert(fabsf(irene->gripPosition.z - 33.04f) < .002f);
    assert(fabsf(irene->lanternYaw + M_PI_2) < .002f);
    assert(fabsf(irene->light.params.point.y - 12.30f) < .002f);

    irene->lightNode = LightContext_InsertLight(&play, &play.lightCtx, &irene->light);
    assert(irene->lightNode != NULL);
    gSaveContext.nightFlag = 1;
    actor->shape.rot.y = 0x4000;
    WaterfallIrene_UpdateLantern(actor, irene);
    assert(irene->light.type == LIGHT_POINT_GLOW && irene->light.params.point.radius == 93);
    assert(irene->light.params.point.color[0] == 255 && irene->light.params.point.color[1] == 172);
    assert(fabsf(irene->gripPosition.x - 13.04f) < .002f);
    assert(fabsf(irene->gripPosition.z - 25.35f) < .002f);
    assert(fabsf(irene->lanternYaw) < .002f);
    assert(fabsf(irene->light.params.point.y - 12.30f) < .002f);
    Lights nearby = { 0 };
    Vec3f nearbyPos = { 18.04f, 12.30f, 25.35f };
    Lights_BindAll(&nearby, play.lightCtx.listHead, &nearbyPos);
    assert(nearby.numLights == 1 && nearby.l.l[0].l.col[0] > nearby.l.l[0].l.col[1]);
    Lights distant = { 0 };
    Vec3f distantPos = { 200.0f, 12.30f, 25.35f };
    Lights_BindAll(&distant, play.lightCtx.listHead, &distantPos);
    assert(distant.numLights == 0);
    actor->xzDistToPlayer = 100.0f;
    actor->yDistToPlayer = 65.0f;
    WaterfallIrene_Update(actor, &play);
    assert(irene->noticeFrame == -1);
    actor->yDistToPlayer = 0.0f;
    inCutscene = true;
    WaterfallIrene_Update(actor, &play);
    assert(irene->noticeFrame == -1);
    inCutscene = false;
    WaterfallIrene_Update(actor, &play);
    assert(irene->noticeFrame == 0 && !irene->armed && irene->idleFrame == 3);

    Vec3s sample[16];
    idle[3][0] = -32000;
    notice[4][0] = 32000;
    idle[3][3] = 32000;
    notice[4][3] = -32000;
    for (int i=0; i<4; ++i) {
        WaterfallIrene_Update(actor, &play);
    }
    WaterfallIrene_SamplePose(irene, sample);
    assert(sample[0].x == 0 && sample[1].x == -32768);

    for (int i=4; i<72; ++i) {
        WaterfallIrene_Update(actor, &play);
    }
    assert(irene->noticeFrame == -1 && irene->idleFrame == 1 && !irene->armed);
    for (int i=0; i<100; ++i) {
        WaterfallIrene_Update(actor, &play);
    }
    assert(irene->noticeFrame == -1 && !irene->armed);
    actor->xzDistToPlayer = 152.0f;
    WaterfallIrene_Update(actor, &play);
    assert(!irene->armed);
    actor->xzDistToPlayer = 156.0f;
    WaterfallIrene_Update(actor, &play);
    assert(irene->armed);
    actor->xzDistToPlayer = 104.0f;
    WaterfallIrene_Update(actor, &play);
    assert(irene->noticeFrame == 0 && !irene->armed);
    assert(talkOffers == 0 && greetings == 0);

    // Stand on the authored stone approach near the shop end, then accept twice.
    actor->world.pos = sIrenePosition;
    actor->focus.pos = (Vec3f){ 475.0f, 53.0f, -516.0f };
    player.actor.world.pos = (Vec3f){ 671.0f, 4.0f, -349.0f };
    player.actor.focus.pos = (Vec3f){ 671.0f, 34.0f, -349.0f };
    const f32 stoneDistance = hypotf(player.actor.world.pos.x - actor->world.pos.x,
                                     player.actor.world.pos.z - actor->world.pos.z);
    assert(stoneDistance > 250.0f);
    actor->xzDistToPlayer = stoneDistance;
    actor->yDistToPlayer = -2.0f;
    WaterfallIrene_Update(actor, &play);
    assert(talkOffers == 0 && greetings == 0);

    talkOccluded = false;
    actor->xzDistToPlayer = 291.0f;
    actor->isTargeted = true;
    WaterfallIrene_Update(actor, &play);
    assert(talkOffers == 0 && greetings == 0);
    actor->isTargeted = false;
    actor->xzDistToPlayer = stoneDistance;
    actor->yDistToPlayer = -41.0f;
    WaterfallIrene_Update(actor, &play);
    assert(talkOffers == 0 && greetings == 0);
    actor->yDistToPlayer = -2.0f;
    inCutscene = true;
    WaterfallIrene_Update(actor, &play);
    assert(talkOffers == 0 && greetings == 0);
    inCutscene = false;
    WaterfallIrene_Update(actor, &play);
    assert(talkOffers == 1 && greetings == 0);
    inCutscene = true;
    actor->flags |= ACTOR_FLAG_TALK;
    WaterfallIrene_Update(actor, &play);
    assert(talkOffers == 1 && greetings == 1 && !(actor->flags & ACTOR_FLAG_TALK));
    WaterfallIrene_Update(actor, &play);
    assert(talkOffers == 1 && greetings == 1);
    inCutscene = false;
    WaterfallIrene_Update(actor, &play);
    assert(talkOffers == 2 && greetings == 1);
    inCutscene = true;
    actor->flags |= ACTOR_FLAG_TALK;
    WaterfallIrene_Update(actor, &play);
    assert(talkOffers == 2 && greetings == 2);

    LightContext_RemoveLight(&play, &play.lightCtx, irene->lightNode);
    assert(play.lightCtx.listHead == NULL);
    puts("PASS Irene scene-layer deduplication, lantern, stone step Talk reach, occlusion, and repeated greetings");
}
