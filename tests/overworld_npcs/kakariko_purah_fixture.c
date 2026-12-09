#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "soh/src/overlays/actors/ovl_En_Viewer/kakariko_purah.c"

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
static s16 sTrackingMode;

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
    assert(x == 1007.0f && y == 80.0f && z == 1558.0f);
    assert(pitch == 0 && yaw == -0x5000 && roll == 0);
    Actor* actor = &sViewer.actor;
    actor->id = id;
    actor->params = params;
    actor->room = play->roomCtx.curRoom.num;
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

void Npc_TrackPoint(Actor* actor, NpcInteractInfo* info, s16 preset, s16 mode) {
    assert(preset == 2 && info->trackPos.x == sPlayer.actor.focus.pos.x);
    sTrackingMode = mode;
    if (mode == NPC_TRACKING_FULL_BODY) {
        info->torsoRot = (Vec3s){ 100, 200, 0 };
        info->headRot = (Vec3s){ 300, 400, 0 };
        actor->shape.rot.y = 0x1000;
    }
}

s16 Math_SmoothStepToS(s16* value, s16 target, s16 scale, s16 stepMax, s16 stepMin) {
    *value = target;
    return 0;
}

void Actor_SetFocus(Actor* actor, f32 height) {}
void Collider_UpdateCylinder(Actor* actor, ColliderCylinder* collider) {}
s32 CollisionCheck_SetOC(PlayState* play, CollisionCheckContext* context, Collider* collider) { return 0; }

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

    static const s16 samples[2][PURAH_JOINT_COUNT * 3];
    static const TradingPostShopkeeperModel model = { .idle = { samples[0], 2, PURAH_JOINT_COUNT } };
    KakarikoPurah* purah = &sViewer.staticState.kakarikoPurah;
    Actor* actor = &sViewer.actor;
    purah->model = &model;
    sPlay.actorCtx.actorLists[ACTORCAT_PLAYER].head = &sPlayer.actor;
    sPlayer.actor.focus.pos.x = 50.0f;
    actor->home.rot.y = -0x5000;
    actor->xzDistToPlayer = 120.0f;
    KakarikoPurah_Update(actor, &sPlay);
    assert(sTrackingMode == NPC_TRACKING_FULL_BODY && sOffers == 0 && sGreetings == 0);
    assert(actor->shape.rot.y == 0x1000);
    Vec3s joints[PURAH_JOINT_COUNT];
    KakarikoPurah_SamplePose(purah, joints);
    assert(joints[PURAH_HEAD_JOINT].x == 400 && joints[PURAH_HEAD_JOINT].z == -300);
    assert(joints[PURAH_TORSO_JOINT].x == 200 && joints[PURAH_TORSO_JOINT].z == -100);

    actor->xzDistToPlayer = 60.0f;
    actor->yDistToPlayer = 50.0f;
    KakarikoPurah_Update(actor, &sPlay);
    assert(sOffers == 0 && sGreetings == 0);
    actor->yDistToPlayer = 0.0f;
    sCutscene = true;
    KakarikoPurah_Update(actor, &sPlay);
    assert(sTrackingMode == NPC_TRACKING_NONE && sOffers == 0 && sGreetings == 0);
    sCutscene = false;
    KakarikoPurah_Update(actor, &sPlay);
    assert(sOffers == 1 && sGreetings == 0);

    for (unsigned conversation = 1; conversation <= 2; ++conversation) {
        sCutscene = true;
        sPlayer.talkActor = actor;
        sPlayer.stateFlags1 = PLAYER_STATE1_TALKING;
        actor->flags |= ACTOR_FLAG_TALK;
        KakarikoPurah_Update(actor, &sPlay);
        KakarikoPurah_Update(actor, &sPlay);
        assert(sTrackingMode == NPC_TRACKING_FULL_BODY && sGreetings == conversation);
        sCutscene = false;
        sPlayer.stateFlags1 = 0;
        KakarikoPurah_Update(actor, &sPlay);
        assert(sOffers == conversation + 1 && sGreetings == conversation);
    }

    actor->xzDistToPlayer = 200.0f;
    KakarikoPurah_Update(actor, &sPlay);
    assert(sTrackingMode == NPC_TRACKING_NONE && actor->shape.rot.y == actor->home.rot.y);
    assert(sWorkbenchYaw == -30623);
    puts("PASS Purah scene and asset guards, all scene-layer indices, repeat entry, full tracking, and one Bazaar cue per accepted talk");
}
