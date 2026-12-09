#include "z_en_viewer.h"
#include "align_asset_macro.h"
#include "audio/TradingPostVoice.h"
#include "static_story_dialogue.h"
#include "soh/Enhancements/cosmetics/FittedShopkeepers.h"
#include "soh/ResourceManagerHelpers.h"

enum {
    PURAH_JOINT_COUNT = 18,
};

static const Vec3f sPurahPosition = { 988.0f, 80.0f, 1606.0f };
// The fitted idle faces local -Z. This yaw points her toward the well and the Mountain Trail.
static const s16 sPurahYaw = 0x0C00;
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

static void KakarikoPurah_InitWorkbenchColliders(KakarikoPurah* purah, Actor* actor, PlayState* play) {
    ColliderCylinderInit init = sPurahCollider;
    init.dim.radius = 22.0f;
    init.dim.height = 38.0f;
    const f32 yaw = BINANG_TO_RAD(sWorkbenchYaw);
    const f32 axisX = cosf(yaw);
    const f32 axisZ = -sinf(yaw);

    // Overlap the cylinders along the 90-by-40 tabletop, using the same yaw as the display list.
    for (s32 i = 0; i < ARRAY_COUNT(purah->workbenchColliders); ++i) {
        const f32 offset = 23.0f * (i - 1);
        init.dim.pos = (Vec3f){ sWorkbenchPosition.x + offset * axisX, sWorkbenchPosition.y,
                                sWorkbenchPosition.z + offset * axisZ };
        Collider_InitCylinder(play, &purah->workbenchColliders[i]);
        Collider_SetCylinder(play, &purah->workbenchColliders[i], actor, &init);
    }
}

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

    Actor_Spawn(&play->actorCtx, play, ACTOR_EN_VIEWER, sPurahPosition.x, sPurahPosition.y, sPurahPosition.z, 0,
                sPurahYaw, 0, KAKARIKO_PURAH_PARAMS);
}

static void KakarikoPurah_Update(Actor* actor, PlayState* play) {
    KakarikoPurah* purah = &((EnViewer*)actor)->staticState.kakarikoPurah;
    const bool inCutscene = Player_InCsMode(play);
    const f32 verticalDistance = fabsf(actor->yDistToPlayer);

    if (Actor_ProcessTalkRequest(actor, play)) {
        SOHTradingPostVoice_Play(MM_TRADING_POST_PURAH_GREETING);
    } else if (!inCutscene && actor->xzDistToPlayer <= sTalkDistance && verticalDistance <= 40.0f) {
        Actor_OfferTalk(actor, play, sTalkDistance);
    }

    purah->idleFrame = (purah->idleFrame + 1) % purah->model->idle.frameCount;
    Actor_SetFocus(actor, sFocusHeight);
    if (!inCutscene) {
        Collider_UpdateCylinder(actor, &purah->collider);
        CollisionCheck_SetOC(play, &play->colChkCtx, &purah->collider.base);
        for (s32 i = 0; i < ARRAY_COUNT(purah->workbenchColliders); ++i) {
            CollisionCheck_SetOC(play, &play->colChkCtx, &purah->workbenchColliders[i].base);
        }
    }
}

static void KakarikoPurah_SamplePose(const KakarikoPurah* purah, Vec3s* joints) {
    const s16* frame = purah->model->idle.samples + purah->idleFrame * PURAH_JOINT_COUNT * 3;
    for (s32 i = 0; i < PURAH_JOINT_COUNT; ++i, frame += 3) {
        joints[i] = (Vec3s){ frame[0], frame[1], frame[2] };
    }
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

    // The workbench has a separate scene transform aligned with the wall.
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
        for (s32 i = 0; i < ARRAY_COUNT(purah->workbenchColliders); ++i) {
            Collider_DestroyCylinder(play, &purah->workbenchColliders[i]);
        }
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
    actor->floorHeight =
        BgCheck_EntityRaycastFloor5(play, &play->colCtx, &actor->floorPoly, &actor->floorBgId, actor, &probe);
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
    KakarikoPurah_InitWorkbenchColliders(purah, actor, play);
}
