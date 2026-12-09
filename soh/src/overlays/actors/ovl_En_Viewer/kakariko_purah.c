#include "z_en_viewer.h"
#include "align_asset_macro.h"
#include "audio/TradingPostVoice.h"
#include "static_story_dialogue.h"
#include "soh/Enhancements/cosmetics/FittedShopkeepers.h"
#include "soh/ResourceManagerHelpers.h"

enum {
    PURAH_JOINT_COUNT = 18,
    PURAH_TORSO_JOINT = 8,
    PURAH_HEAD_JOINT = 16,
};

static const Vec3f sPurahPosition = { 1007.0f, 80.0f, 1558.0f };
static const s16 sPurahYaw = -0x5000;
static const Vec3f sWorkbenchPosition = { 930.0f, 80.0f, 1624.0f };
// Local X follows the wall between (241, 1800) and (1200, 1600) in XZ.
static const s16 sWorkbenchYaw = -30623;
static const ALIGN_ASSET(2) char sWorkbenchDL[] = "__OTR__custom/cor/kakariko_purah/Props/Workbench";
static const f32 sTalkDistance = 70.0f;
static const f32 sFocusHeight = 46.0f;

static ColliderCylinderInit sPurahCollider = {
    { COLTYPE_NONE, AT_NONE, AC_NONE, OC1_ON | OC1_TYPE_PLAYER, OC2_TYPE_2, COLSHAPE_CYLINDER },
    { ELEMTYPE_UNK0, { 0 }, { 0 }, TOUCH_NONE, BUMP_NONE, OCELEM_ON },
    { 14, 48, 0, { 0, 0, 0 } },
};

void KakarikoPurah_Spawn(PlayState* play) {
    if (play == NULL || play->sceneNum != SCENE_KAKARIKO_VILLAGE || play->roomCtx.curRoom.num != 0 ||
        !ResourceMgr_FileExists(sWorkbenchDL)) {
        return;
    }

    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_ITEMACTION].head; actor != NULL; actor = actor->next) {
        if (actor->id == ACTOR_EN_VIEWER && actor->params == KAKARIKO_PURAH_PARAMS && actor->room == 0) {
            return;
        }
    }

    Actor_Spawn(&play->actorCtx, play, ACTOR_EN_VIEWER, sPurahPosition.x, sPurahPosition.y, sPurahPosition.z,
                0, sPurahYaw, 0, KAKARIKO_PURAH_PARAMS);
}

static void KakarikoPurah_Update(Actor* actor, PlayState* play) {
    KakarikoPurah* purah = &((EnViewer*)actor)->staticState.kakarikoPurah;
    Player* player = GET_PLAYER(play);
    const bool inCutscene = Player_InCsMode(play);
    const f32 verticalDistance = fabsf(actor->yDistToPlayer);

    if (Actor_ProcessTalkRequest(actor, play)) {
        SOHTradingPostVoice_Play(MM_TRADING_POST_PURAH_GREETING);
    } else if (!inCutscene && actor->xzDistToPlayer <= sTalkDistance && verticalDistance <= 40.0f) {
        Actor_OfferTalk(actor, play, sTalkDistance);
    }

    const bool talking = player->talkActor == actor && (player->stateFlags1 & PLAYER_STATE1_TALKING);
    const bool tracking = talking || (!inCutscene && actor->xzDistToPlayer <= 170.0f && verticalDistance <= 65.0f);
    purah->tracking.trackPos = player->actor.focus.pos;
    Npc_TrackPoint(actor, &purah->tracking, 2, tracking ? NPC_TRACKING_FULL_BODY : NPC_TRACKING_NONE);
    if (!tracking) {
        Math_SmoothStepToS(&actor->shape.rot.y, actor->home.rot.y, 6, 2000, 1);
    }

    purah->idleFrame = (purah->idleFrame + 1) % purah->model->idle.frameCount;
    Actor_SetFocus(actor, sFocusHeight);
    if (!inCutscene) {
        Collider_UpdateCylinder(actor, &purah->collider);
        CollisionCheck_SetOC(play, &play->colChkCtx, &purah->collider.base);
    }
}

static void KakarikoPurah_SamplePose(const KakarikoPurah* purah, Vec3s* joints) {
    const s16* frame = purah->model->idle.samples + purah->idleFrame * PURAH_JOINT_COUNT * 3;
    for (s32 i = 0; i < PURAH_JOINT_COUNT; ++i, frame += 3) {
        joints[i] = (Vec3s){ frame[0], frame[1], frame[2] };
    }
    // In the fitted rig, local +X is up and local +Z points to her left.
    joints[PURAH_TORSO_JOINT].x += purah->tracking.torsoRot.y;
    joints[PURAH_TORSO_JOINT].z -= purah->tracking.torsoRot.x;
    joints[PURAH_HEAD_JOINT].x += purah->tracking.headRot.y;
    joints[PURAH_HEAD_JOINT].z -= purah->tracking.headRot.x;
}

static void KakarikoPurah_Draw(Actor* actor, PlayState* play) {
    const KakarikoPurah* purah = &((EnViewer*)actor)->staticState.kakarikoPurah;
    const TradingPostShopkeeperModel* model = purah->model;
    const s32 blink = play->gameplayFrames % 105;
    const s32 eye = blink == 101 || blink == 104 ? TRADING_POST_EYE_HALF
                    : blink >= 102               ? TRADING_POST_EYE_CLOSED
                                                  : TRADING_POST_EYE_OPEN;
    const TradingPostShopkeeperVisual* visual = &model->eyes[eye];
    if (visual->skeleton == NULL) {
        visual = &model->eyes[TRADING_POST_EYE_OPEN];
    }

    Vec3s joints[PURAH_JOINT_COUNT];
    KakarikoPurah_SamplePose(purah, joints);
    Gfx_SetupDL_25Opa(play->state.gfxCtx);
    SkelAnime_DrawFlexOpaWithNpcSkin(play, visual->skeleton, joints, model->dListCount, NULL, NULL, actor,
                                     visual->skeletonPath);

    // Draw the workbench in scene space so Purah's tracking never moves it.
    Matrix_Push();
    Matrix_Translate(sWorkbenchPosition.x, sWorkbenchPosition.y, sWorkbenchPosition.z, MTXMODE_NEW);
    Matrix_RotateY(BINANG_TO_RAD(sWorkbenchYaw), MTXMODE_APPLY);
    Matrix_Scale(0.1f, 0.1f, 0.1f, MTXMODE_APPLY);
    Gfx_SetupDL_25Opa(play->state.gfxCtx);
    OPEN_DISPS(play->state.gfxCtx);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)sWorkbenchDL);
    CLOSE_DISPS(play->state.gfxCtx);
    Matrix_Pop();
}

static void KakarikoPurah_Destroy(Actor* actor, PlayState* play) {
    KakarikoPurah* purah = &((EnViewer*)actor)->staticState.kakarikoPurah;
    if (purah->model != NULL) {
        Collider_DestroyCylinder(play, &purah->collider);
        SOHFittedShopkeeper_Release(purah->model);
    }
}

void KakarikoPurah_Init(EnViewer* viewer, PlayState* play) {
    Actor* actor = &viewer->actor;
    KakarikoPurah* purah = &viewer->staticState.kakarikoPurah;
    *purah = (KakarikoPurah){ 0 };
    actor->destroy = KakarikoPurah_Destroy;

    Vec3f probe = actor->world.pos;
    probe.y += 24.0f;
    actor->floorHeight = BgCheck_EntityRaycastFloor5(play, &play->colCtx, &actor->floorPoly, &actor->floorBgId,
                                                   actor, &probe);
    if (actor->floorPoly == NULL || fabsf(actor->floorHeight - sPurahPosition.y) > 4.0f) {
        Actor_Kill(actor);
        return;
    }

    const TradingPostShopkeeperModel* model = SOHFittedShopkeeper_Load(false);
    if (model == NULL || model->idle.jointCount != PURAH_JOINT_COUNT) {
        SOHFittedShopkeeper_Release(model);
        Actor_Kill(actor);
        return;
    }

    purah->model = model;
    purah->tracking.yOffset = sFocusHeight;
    actor->world.pos.y = actor->floorHeight;
    actor->update = KakarikoPurah_Update;
    actor->draw = KakarikoPurah_Draw;
    actor->flags |= ACTOR_FLAG_ATTENTION_ENABLED | ACTOR_FLAG_FRIENDLY;
    actor->textId = STATIC_STORY_TEXT_KAKARIKO_PURAH;
    actor->targetMode = 6;
    actor->colChkInfo.mass = MASS_IMMOVABLE;
    ActorShape_Init(&actor->shape, 0.0f, ActorShadow_DrawCircle, 18.0f);
    Actor_SetFocus(actor, sFocusHeight);
    Collider_InitCylinder(play, &purah->collider);
    Collider_SetCylinder(play, &purah->collider, actor, &sPurahCollider);
}
