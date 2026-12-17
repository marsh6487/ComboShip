#include "z_en_viewer.h"
#include "align_asset_macro.h"
#include "audio/TradingPostVoice.h"
#include "static_story_dialogue.h"
#include "soh/Enhancements/cosmetics/FittedShopkeepers.h"
#include "soh/ResourceManagerHelpers.h"

enum {
    IRENE_JOINT_COUNT = 16,
    IRENE_NOTICE_BLEND = 8,
};

static const ALIGN_ASSET(2) char sLanternDL[] = "__OTR__custom/cor/kokiri_graveyard_passage/Irene/Props/Lantern";
static const ALIGN_ASSET(2) char sLanternGlassDL[] =
    "__OTR__custom/cor/kokiri_graveyard_passage/Irene/Props/LanternGlass";
static const Vec3f sIrenePosition = { 475.0f, 6.0f, -516.0f };
static const s16 sIreneYaw = -0x0800;
// Includes the shop-side end of the curved stone approach.
static const f32 sTalkDistance = 290.0f;
static const f32 sTalkHeight = 40.0f;
// Irene's fitted rig uses this root-to-hand path. The root is sampled separately.
static const u8 sRightArmLimbs[] = { 7, 11, 12, 13 };

void WaterfallIrene_Spawn(PlayState* play) {
    if (play == NULL || play->sceneNum != SCENE_KOKIRI_FOREST || play->roomCtx.curRoom.num != 0 ||
        !ResourceMgr_FileExists(sLanternDL + 7)) {
        return;
    }

    // The shortcut archive already places Irene in several regular room headers.
    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_ITEMACTION].head; actor != NULL; actor = actor->next) {
        if (actor->id == ACTOR_EN_VIEWER && actor->params == WATERFALL_IRENE_PARAMS && actor->room == 0) {
            return;
        }
    }

    Actor_Spawn(&play->actorCtx, play, ACTOR_EN_VIEWER, sIrenePosition.x, sIrenePosition.y, sIrenePosition.z, 0,
                sIreneYaw, 0, WATERFALL_IRENE_PARAMS);
}

static s16 WaterfallIrene_Blend(s16 from, s16 to, s32 frame, bool translation) {
    const s32 delta = translation ? (s32)to - from : (s16)((s32)to - from);
    return (s16)(from + delta * frame / IRENE_NOTICE_BLEND);
}

static void WaterfallIrene_SamplePose(const WaterfallIrene* irene, Vec3s* joints) {
    const s32 stride = IRENE_JOINT_COUNT * 3;
    const s16* idle = irene->model->idle.samples + irene->idleFrame * stride;
    const s32 noticeFrame = irene->noticeFrame;
    const s16* current = noticeFrame < 0 ? idle : irene->model->notice.samples + noticeFrame * stride;
    for (s32 i = 0; i < IRENE_JOINT_COUNT; ++i, idle += 3, current += 3) {
        if (noticeFrame >= 0 && noticeFrame < IRENE_NOTICE_BLEND) {
            joints[i] = (Vec3s){ WaterfallIrene_Blend(idle[0], current[0], noticeFrame, i == 0),
                                 WaterfallIrene_Blend(idle[1], current[1], noticeFrame, i == 0),
                                 WaterfallIrene_Blend(idle[2], current[2], noticeFrame, i == 0) };
        } else {
            joints[i] = (Vec3s){ current[0], current[1], current[2] };
        }
    }
}

static void WaterfallIrene_UpdateLantern(Actor* actor, WaterfallIrene* irene) {
    Vec3s joints[IRENE_JOINT_COUNT];
    WaterfallIrene_SamplePose(irene, joints);
    void** skeleton = irene->model->eyes[TRADING_POST_EYE_OPEN].skeleton;
    Vec3f root = { joints[0].x, joints[0].y, joints[0].z };

    // Evaluate the same hand chain as the flex draw before the scene binds its lights.
    Matrix_Push();
    Matrix_SetTranslateRotateYXZ(actor->world.pos.x, actor->world.pos.y + actor->shape.yOffset * actor->scale.y,
                                 actor->world.pos.z, &actor->shape.rot);
    Matrix_Scale(actor->scale.x, actor->scale.y, actor->scale.z, MTXMODE_APPLY);
    Matrix_TranslateRotateZYX(&root, &joints[1]);
    for (s32 i = 0; i < ARRAY_COUNT(sRightArmLimbs); ++i) {
        const u8 index = sRightArmLimbs[i];
        const StandardLimb* limb = SEGMENTED_TO_VIRTUAL(skeleton[index]);
        Vec3f offset = { limb->jointPos.x, limb->jointPos.y, limb->jointPos.z };
        Matrix_TranslateRotateZYX(&offset, &joints[index + 1]);
    }
    Vec3f grip = { 315.0f, 4.0f, 145.0f };
    Vec3f gripEnd = { 315.0f, 104.0f, 145.0f };
    Vec3f endWorld;
    Matrix_MultVec3f(&grip, &irene->gripPosition);
    Matrix_MultVec3f(&gripEnd, &endWorld);
    Matrix_Pop();

    // The crossbar follows the hand's lateral axis, with the body hanging vertically.
    irene->lanternYaw = Math_FAtan2F(irene->gripPosition.z - endWorld.z, endWorld.x - irene->gripPosition.x);
    const Vec3f* position = &irene->gripPosition;
    const bool night = IS_NIGHT;
    Lights_PointGlowSetInfo(&irene->light, position->x, position->y - 7.25f, position->z, night ? 255 : 213,
                            night ? 172 : 138, night ? 78 : 65, night ? 93 : 62);
}

static void WaterfallIrene_Update(Actor* thisx, PlayState* play) {
    WaterfallIrene* irene = &((EnViewer*)thisx)->waterfallIrene;
    const bool playerInCutscene = Player_InCsMode(play);
    if (thisx->xzDistToPlayer > 155.0f || fabsf(thisx->yDistToPlayer) > 100.0f) {
        irene->armed = true;
    }

    if (irene->noticeFrame >= 0) {
        if (++irene->noticeFrame >= irene->model->notice.frameCount) {
            irene->noticeFrame = -1;
            irene->idleFrame = 1;
        }
    } else if (irene->armed && thisx->xzDistToPlayer <= 104.0f && fabsf(thisx->yDistToPlayer) <= 55.0f &&
               !playerInCutscene) {
        irene->noticeFrame = 0;
        irene->armed = false;
    } else {
        irene->idleFrame = (irene->idleFrame + 1) % irene->model->idle.frameCount;
    }
    WaterfallIrene_UpdateLantern(thisx, irene);

    if (Actor_ProcessTalkRequest(thisx, play)) {
        SOHTradingPostVoice_Play(MM_TRADING_POST_IRENE_GREETING);
    } else if (!playerInCutscene && thisx->xzDistToPlayer <= sTalkDistance &&
               fabsf(thisx->yDistToPlayer) <= sTalkHeight) {
        Vec3f hit;
        CollisionPoly* poly;
        if (!BgCheck_AnyLineTest1(&play->colCtx, &GET_PLAYER(play)->actor.focus.pos, &thisx->focus.pos, &hit, &poly,
                                  false)) {
            Actor_OfferTalk(thisx, play, sTalkDistance);
        }
    }
}

static void WaterfallIrene_Draw(Actor* thisx, PlayState* play) {
    WaterfallIrene* irene = &((EnViewer*)thisx)->waterfallIrene;
    const TradingPostShopkeeperModel* model = irene->model;
    const s32 blink = play->gameplayFrames % 103;
    const s32 eye = blink == 99 || blink == 102 ? TRADING_POST_EYE_HALF
                    : blink >= 100              ? TRADING_POST_EYE_CLOSED
                                                : TRADING_POST_EYE_OPEN;
    const TradingPostShopkeeperVisual* visual = &model->eyes[eye];
    if (visual->skeleton == NULL) {
        visual = &model->eyes[TRADING_POST_EYE_OPEN];
    }

    Vec3s joints[IRENE_JOINT_COUNT];
    WaterfallIrene_SamplePose(irene, joints);
    Gfx_SetupDL_25Opa(play->state.gfxCtx);
    SkelAnime_DrawFlexOpaWithNpcSkin(play, visual->skeleton, joints, model->dListCount, NULL, NULL, thisx,
                                     visual->skeletonPath);

    const Vec3f* grip = &irene->gripPosition;
    Matrix_Push();
    Matrix_Translate(grip->x, grip->y, grip->z, MTXMODE_NEW);
    Matrix_RotateY(irene->lanternYaw, MTXMODE_APPLY);
    Matrix_Scale(0.1f, 0.1f, 0.1f, MTXMODE_APPLY);
    Mtx* lampMatrix = MATRIX_NEWMTX(play->state.gfxCtx);
    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
    OPEN_DISPS(play->state.gfxCtx);
    gSPMatrix(POLY_OPA_DISP++, lampMatrix, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)sLanternDL);
    gSPMatrix(POLY_XLU_DISP++, lampMatrix, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)sLanternGlassDL);
    CLOSE_DISPS(play->state.gfxCtx);
    Matrix_Pop();
}

static void WaterfallIrene_Destroy(Actor* thisx, PlayState* play) {
    WaterfallIrene* irene = &((EnViewer*)thisx)->waterfallIrene;
    if (irene->lightNode != NULL) {
        LightContext_RemoveLight(play, &play->lightCtx, irene->lightNode);
    }
    SOHFittedShopkeeper_Release(irene->model);
}

void WaterfallIrene_Init(EnViewer* this, PlayState* play) {
    Actor* actor = &this->actor;
    WaterfallIrene* irene = &this->waterfallIrene;
    *irene = (WaterfallIrene){ .noticeFrame = -1, .armed = true };
    actor->destroy = WaterfallIrene_Destroy;
    irene->model = SOHFittedShopkeeper_LoadWaterfallIrene();
    if (irene->model == NULL || ResourceMgr_LoadGfxByName(sLanternDL + 7) == NULL ||
        ResourceMgr_LoadGfxByName(sLanternGlassDL + 7) == NULL) {
        Actor_Kill(actor);
        return;
    }

    actor->update = WaterfallIrene_Update;
    actor->draw = WaterfallIrene_Draw;
    actor->flags |= ACTOR_FLAG_ATTENTION_ENABLED | ACTOR_FLAG_FRIENDLY;
    actor->textId = STATIC_STORY_TEXT_WATERFALL_IRENE;
    Actor_SetScale(actor, 0.01f);
    Actor_SetFocus(actor, 47.0f);
    WaterfallIrene_UpdateLantern(actor, irene);
    irene->lightNode = LightContext_InsertLight(play, &play->lightCtx, &irene->light);
}
