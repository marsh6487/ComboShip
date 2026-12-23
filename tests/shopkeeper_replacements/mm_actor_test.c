#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "overlays/actors/ovl_En_Sob1/z_en_sob1.h"
#include "overlays/actors/ovl_En_Fsn/z_en_fsn.h"
#include "2s2h/BenPort.h"
#include "2s2h/Enhancements/Graphics/TradingPostShopkeeper.h"

#include "shopkeeper_paths.inc"

typedef enum { STOCK, LEGACY, BLINKING, MODEL_COUNT } Model;

static bool sAltEnabled;
static bool sRigExists[MODEL_COUNT];
static bool sRigValid[MODEL_COUNT];
static bool sWalkValid;
static unsigned sFileQueries;
static unsigned sRigLoads;
static unsigned sWalkLoads;
static unsigned sWalkReleases;
static unsigned sWalkingUpdates;
static EnSob1* sActor;
static FlexSkeletonHeader sRig[MODEL_COUNT];
static FlexSkeletonHeader* sSelectedRig;
static const char* sDrawPath;
static const char* sDrawTexture;
static GraphicsContext sGfx;
static Gfx sOpaque[8], sTranslucent[8], sScroll[1];
static JointIndex sIndices[BOMB_SHOPKEEPER_LIMB_MAX];
static JointIndex sStaticIndices[BOMB_SHOPKEEPER_LIMB_MAX];
static s16 sWalkFrames[31];
static s16 sSitFrames[] = { 900 };
static AnimationHeader sWalk = { { 30 }, sWalkFrames, sIndices, 1 };
static AnimationHeader sSitStart = { { 35 }, sSitFrames, sStaticIndices, 1 };
static AnimationHeader sSitLoop = { { 26 }, sSitFrames, sStaticIndices, 1 };
static AnimationHeader sStockWalk = { { 30 }, sWalkFrames, sStaticIndices, 1 };
static f32 sActorMovementScale = 1.5f;
static EnFsn* sCuriosity;
static TradingPostShopkeeperModel sPurahModel;
static bool sPurahAvailable;
static unsigned sPurahLoads;
static Vec3s sPurahDrawnHand;
static bool sPurahDrawnWithNativeJoints;
f32 gChampionSlowFactor = 1.0f;
f32 gFramerateDivisorThird = 1.0f;

void EnSob1_Blink(EnSob1* actor);
void EnSob1_BombShopkeeper_Draw(Actor* actor, PlayState* play);
static void EnSob1_BombShopkeeper_DrawNayru(Actor* actor, PlayState* play);
static void EnSob1_BombShopkeeper_DrawBlinkingNayru(Actor* actor, PlayState* play);
s32 SkelAnime_LoopFull(SkelAnime* skelAnime);
s32 SkelAnime_LoopPartial(SkelAnime* skelAnime);
s32 SkelAnime_Once(SkelAnime* skelAnime);

static Model RigModel(const char* path) {
    if (strcmp(path, sNayruBlinkingBombShopkeeperSkeleton) == 0) {
        return BLINKING;
    }
    assert(strcmp(path, sNayruBombShopkeeperSkeleton) == 0);
    return LEGACY;
}

bool ResourceMgr_IsAltAssetsEnabled(void) {
    return sAltEnabled;
}

uint8_t ResourceMgr_FileExists(const char* path) {
    ++sFileQueries;
    return sRigExists[RigModel(path)];
}

FlexSkeletonHeader* EnSob1_LoadNayruSkeleton(const char* path) {
    Model model = RigModel(path);
    assert(sRigExists[model]);
    ++sRigLoads;
    return sRigValid[model] ? &sRig[model] : NULL;
}

AnimationHeader* EnSob1_LoadNayruWalk(void** owner) {
    assert(sAltEnabled && sRigValid[BLINKING]);
    ++sWalkLoads;
    *owner = sWalkValid ? &sWalk : NULL;
    return *owner;
}

void EnSob1_ReleaseNayruWalk(void* owner) {
    if (owner != NULL) {
        assert(owner == &sWalk);
        ++sWalkReleases;
    }
}

s32 Collider_DestroyCylinder(PlayState* play, ColliderCylinder* cylinder) {
    return true;
}

int ResourceMgr_OTRSigCheck(char* path) {
    return path == gBombShopkeeperWalkAnim || path == gBombShopkeeperSitAtCounterStartAnim ||
           path == gBombShopkeeperSitAtCounterLoopAnim;
}

AnimationHeaderCommon* ResourceMgr_LoadAnimByName(const char* path) {
    if (path == gBombShopkeeperWalkAnim) {
        return &sStockWalk.common;
    }
    if (path == gBombShopkeeperSitAtCounterStartAnim) {
        return &sSitStart.common;
    }
    assert(path == gBombShopkeeperSitAtCounterLoopAnim);
    return &sSitLoop.common;
}

void SkelAnime_InitFlex(PlayState* play, SkelAnime* skelAnime, FlexSkeletonHeader* skeleton, AnimationHeader* animation,
                        Vec3s* joint, Vec3s* morph, s32 count) {
    assert(skelAnime == &sActor->skelAnime);
    assert(joint == sActor->jointTable && morph == sActor->morphTable && count == BOMB_SHOPKEEPER_LIMB_MAX);
    assert(animation == NULL || animation == (AnimationHeader*)gBombShopkeeperWalkAnim);
    skelAnime->jointTable = joint;
    skelAnime->morphTable = morph;
    skelAnime->limbCount = count;
    if (animation != NULL) {
        Animation_PlayLoop(skelAnime, animation);
    }
    sSelectedRig = skeleton;
}

static void ChangeObject(EnSob1* actor, PlayState* play) {}
s32 TimeCtl_IsActorExempt(Actor* actor) { return false; }
void EnSob1_Walking(EnSob1* actor, PlayState* play) { ++sWalkingUpdates; }
void EnSob1_Idle(EnSob1* actor, PlayState* play) {}
s16 CutsceneManager_IsNext(s16 id) { return false; }
s16 CutsceneManager_StartWithPlayerCsAndSetFlag(s16 id, Actor* actor) { assert(false); }
void CutsceneManager_Queue(s16 id) { assert(false); }

f32 Rand_ZeroOne(void) { return 0.5f; }

void Gfx_SetupDL25_Opa(GraphicsContext* gfx) { assert(gfx == &sGfx); }
void Gfx_SetupDL25_Xlu(GraphicsContext* gfx) { assert(gfx == &sGfx); }
void* Lib_SegmentedToVirtual(void* ptr) { return ptr; }
void Matrix_ReplaceRotation(MtxF* matrix) {}
void Matrix_Scale(f32 x, f32 y, f32 z, MatrixMode mode) {}
static void EnSob1_DrawCursor(PlayState* play, EnSob1* actor, f32 x, f32 y, f32 z, u8 draw) {}
static void EnSob1_DrawStickDirectionPrompt(PlayState* play, EnSob1* actor) {}
static s32 EnSob1_BombShopkeeper_OverrideLimbDraw(PlayState* play, s32 limb, Gfx** dl, Vec3f* pos, Vec3s* rot,
                                                Actor* actor) { return false; }
static void EnSob1_BombShopkeeper_PostLimbDraw(PlayState* play, s32 limb, Gfx** dl, Vec3s* rot, Actor* actor) {}
s32 EnFsn_OverrideLimbDraw(PlayState* play, s32 limb, Gfx** dl, Vec3f* pos, Vec3s* rot, Actor* actor) { return false; }
void EnFsn_PostLimbDraw(PlayState* play, s32 limb, Gfx** dl, Vec3s* rot, Actor* actor) {}

const TradingPostShopkeeperModel* TradingPostShopkeeper_LoadModel(bool partTimer) {
    assert(!partTimer && sCuriosity != NULL);
    sPurahLoads++;
    return sPurahAvailable ? &sPurahModel : NULL;
}

Gfx* Gfx_TwoTexScrollEx(GraphicsContext* gfx, s32 tile1, u32 x1, u32 y1, s32 width1, s32 height1, s32 tile2, u32 x2,
                        u32 y2, s32 width2, s32 height2, s32 xStep1, s32 yStep1, s32 xStep2, s32 yStep2) {
    assert(gfx == &sGfx);
    return sScroll;
}

void gSPSegment(void* packet, int seg, uintptr_t target) {
    if (sCuriosity != NULL) {
        assert(seg == 8 || seg == 9);
        return;
    }
    assert(seg == 8);
    if (packet == sOpaque) {
        sDrawTexture = (const char*)target;
        assert((target & 1) == 0);
    } else {
        assert(packet == sTranslucent + 1 && target == (uintptr_t)sScroll);
    }
}

void SkelAnime_DrawFlexOpa(PlayState* play, void** skeleton, Vec3s* jointTable, s32 count,
                          OverrideLimbDrawOpa override, PostLimbDrawOpa post, Actor* actor) {
    if (sCuriosity != NULL) {
        assert(actor == &sCuriosity->actor && jointTable == sCuriosity->jointTable);
        sDrawPath = NULL;
        return;
    }
    assert(actor == &sActor->actor && jointTable == sActor->jointTable);
    assert(override == EnSob1_BombShopkeeper_OverrideLimbDraw && post == EnSob1_BombShopkeeper_PostLimbDraw);
    assert(sDrawTexture != NULL);
}

void SkelAnime_DrawFlexOpaWithNpcSkin(PlayState* play, void** skeleton, Vec3s* jointTable, s32 count,
                                     OverrideLimbDrawOpa override, PostLimbDrawOpa post, Actor* actor,
                                     const char* skeletonPath) {
    if (sCuriosity != NULL) {
        assert(actor == &sCuriosity->actor && count == sPurahModel.dListCount);
        sPurahDrawnWithNativeJoints = jointTable == sCuriosity->jointTable;
        assert(override == (sPurahDrawnWithNativeJoints ? EnFsn_OverrideLimbDraw : NULL));
        assert(post == EnFsn_PostLimbDraw);
        sPurahDrawnHand = jointTable[FSN_LIMB_LEFT_HAND];
        sDrawPath = skeletonPath;
        return;
    }
    SkelAnime_DrawFlexOpa(play, skeleton, jointTable, count, override, post, actor);
    sDrawPath = skeletonPath;
}

#undef OPEN_DISPS_PORT_HELPERS
#define OPEN_DISPS_PORT_HELPERS(gfx) ((void)0)
#undef CLOSE_DISPS_PORT_HELPERS
#define CLOSE_DISPS_PORT_HELPERS(gfx) ((void)0)
#undef MATRIX_FINALIZE_AND_LOAD
#define MATRIX_FINALIZE_AND_LOAD(packet, gfx) ((void)(packet))

#include "shopkeeper_native_motion.inc"
#include "shopkeeper_init.inc"
#define gSPSegment(packet, segment, address) gSPSegment(packet, segment, (uintptr_t)(address))
#include "curiosity_purah.inc"
#undef gSPSegment

static void CheckCuriosityPurah(void) {
    static const s16 idle[2][ENFSN_LIMB_MAX * 3] = {
        { [FSN_LIMB_LEFT_HAND * 3] = 100, [FSN_LIMB_LEFT_HAND * 3 + 1] = -300 },
        { [FSN_LIMB_LEFT_HAND * 3] = 210, [FSN_LIMB_LEFT_HAND * 3 + 1] = -500 },
    };
    static void* skeleton[] = { NULL };
    static PlayState play;
    EnFsn actor = { .animIndex = FSN_ANIM_SCRATCH_BACK };
    actor.skelAnime.jointTable = actor.jointTable;
    actor.jointTable[FSN_LIMB_LEFT_HAND] = (Vec3s){ 765, 60, -14 };
    sCuriosity = &actor;
    sPurahModel = (TradingPostShopkeeperModel){ .eyes = { { skeleton, "open" } },
                                                .idle = { idle[0], ARRAY_COUNT(idle), ENFSN_LIMB_MAX },
                                                .dListCount = 16 };
    sGfx.polyOpa.p = sOpaque;
    play.state.gfxCtx = &sGfx;
    play.state.framerateDivisor = 2;
    play.sceneId = SCENE_AYASHIISHOP;

    sAltEnabled = true;
    actor.actor.params = 1;
    EnFsn_UpdatePurahPresentation(&actor, &play);
    assert(sPurahLoads == 0 && !EnFsn_HasPurahModel(&actor, &play));

    actor.actor.params = 0;
    EnFsn_UpdatePurahPresentation(&actor, &play);
    EnFsn_DrawShopkeeper(&actor, &play);
    assert(sPurahLoads == 1 && sDrawPath == NULL);

    sAltEnabled = false;
    EnFsn_UpdatePurahPresentation(&actor, &play);
    sAltEnabled = true;
    sPurahAvailable = true;
    EnFsn_UpdatePurahPresentation(&actor, &play);
    assert(EnFsn_HasPurahModel(&actor, &play) && sPurahLoads == 2);
    EnFsn_DrawShopkeeper(&actor, &play);
    assert(strcmp(sDrawPath, "open") == 0 && !sPurahDrawnWithNativeJoints);
    assert(sPurahDrawnHand.x == 100 && sPurahDrawnHand.y == -300);

    actor.animIndex = FSN_ANIM_HANDS_ON_COUNTER_LOOP;
    EnFsn_UpdatePurahPresentation(&actor, &play);
    EnFsn_UpdatePurahPresentation(&actor, &play);
    EnFsn_DrawShopkeeper(&actor, &play);
    assert(sPurahDrawnHand.x == 210 && sPurahDrawnHand.y == -500);
    EnFsn_UpdatePurahPresentation(&actor, &play);
    EnFsn_DrawShopkeeper(&actor, &play);
    assert(actor.purahIdleTicks == 0 && sPurahDrawnHand.x == 100);

    actor.animIndex = FSN_ANIM_MAKE_OFFER;
    EnFsn_DrawShopkeeper(&actor, &play);
    assert(!sPurahDrawnWithNativeJoints && sPurahDrawnHand.x == 100);
    assert(actor.animIndex == FSN_ANIM_MAKE_OFFER && actor.jointTable[FSN_LIMB_LEFT_HAND].x == 765);
    actor.animIndex = FSN_ANIM_IDLE;
    sPurahModel.idle.samples = NULL;
    EnFsn_DrawShopkeeper(&actor, &play);
    assert(sPurahDrawnWithNativeJoints);
    sCuriosity = NULL;
    puts("PASS Curiosity Purah draws the fitted pose through haggling and leaves the native shop state intact");
}

static void ExpectFrame(PlayState* play, const char* skeleton, const char* texture) {
    sGfx.polyOpa.p = sOpaque;
    sGfx.polyXlu.p = sTranslucent;
    play->state.gfxCtx = &sGfx;
    sDrawPath = NULL;
    sDrawTexture = NULL;
    sActor->actor.draw(&sActor->actor, play);
    assert(sDrawPath == skeleton && sDrawTexture == texture);
}

static void ExpectSelection(s16 scene, s16 path, Model model, unsigned queries, unsigned loads, bool privateWalk) {
    static PlayState play;
    EnSob1 actor = { .changeObjectFunc = ChangeObject, .blinkFunc = EnSob1_WaitForBlink, .blinkTimer = 20 };
    EnGirlA items[ARRAY_COUNT(actor.items)] = { 0 };
    for (size_t i = 0; i < ARRAY_COUNT(actor.items); i++) {
        actor.items[i] = &items[i];
    }
    play.sceneId = scene;
    actor.actor.params = BOMB_SHOP | (path << 5);
    sActor = &actor;
    sSelectedRig = NULL;
    sFileQueries = 0;
    sRigLoads = 0;
    sWalkLoads = 0;
    EnSob1_BombShopkeeper_Init(&actor, &play);

    assert(sSelectedRig == (model == STOCK ? (FlexSkeletonHeader*)gBombShopkeeperSkel : &sRig[model]));
    assert(sFileQueries == queries && sRigLoads == loads);
    assert(actor.changeObjectFunc == NULL);
    assert(sWalkLoads == (model == BLINKING && path == 0));
    assert(actor.nayruWalkResource == (privateWalk ? &sWalk : NULL));
    assert(actor.skelAnime.animation == (privateWalk ? &sWalk : (AnimationHeader*)gBombShopkeeperWalkAnim));
    assert(actor.skelAnime.playSpeed == (privateWalk ? 0.0f : 2.0f));
    if (model == BLINKING) {
        for (int i = 0; i < 20; ++i) {
            actor.blinkFunc(&actor);
            assert(actor.eyeTexIndex == 0);
        }
        ExpectFrame(&play, sNayruBlinkingBombShopkeeperSkeleton, sNayruEyeOpen);
        actor.blinkFunc(&actor);
        ExpectFrame(&play, sNayruBlinkingBombShopkeeperSkeleton, sNayruEyeHalf);
        actor.blinkFunc(&actor);
        ExpectFrame(&play, sNayruBlinkingBombShopkeeperSkeleton, sNayruEyeClosed);
        actor.blinkFunc(&actor);
        ExpectFrame(&play, sNayruBlinkingBombShopkeeperSkeleton, sNayruEyeOpen);
        assert(actor.blinkTimer == 50 && actor.blinkFunc == EnSob1_WaitForBlink);
        actor.eyeTexIndex = -1;
        ExpectFrame(&play, sNayruBlinkingBombShopkeeperSkeleton, sNayruEyeOpen);
    } else {
        actor.eyeTexIndex = 2;
        ExpectFrame(&play, model == STOCK ? NULL : sNayruBombShopkeeperSkeleton, gBombShopkeeperEyeTex);
    }
    sWalkReleases = 0;
    EnSob1_Destroy(&actor.actor, &play);
    assert(sWalkReleases == privateWalk);
    sActor = NULL;
}

static void ConfigureRoute(EnSob1* actor, PlayState* play, bool privateWalk) {
    static Vec3s waypoints[] = { { 100, -30, -140 }, { 160, -30, -111 }, { 189, -30, -21 }, { 186, -30, -8 } };
    static Path path = { .count = ARRAY_COUNT(waypoints), .points = waypoints };

    actor->actor.world.pos = (Vec3f){ 100.0f, -30.0f, -139.0f };
    actor->path = &path;
    actor->actionFunc = EnSob1_SetupWalk;
    play->sceneId = SCENE_BOMYA;
    sWalkValid = privateWalk;
    sActor = actor;
    EnSob1_BombShopkeeper_Init(actor, play);
}

static void Step(EnSob1* actor, PlayState* play) {
    actor->actionFunc(actor, play);
    SkelAnime_Update(&actor->skelAnime);
}

static void ExpectRoute(void) {
    static PlayState play;
    static Player player;
    EnSob1 stock = { 0 }, nayru = { 0 };

    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    ConfigureRoute(&stock, &play, false);
    ConfigureRoute(&nayru, &play, true);
    for (int tick = 0; tick < 35; ++tick) {
        Step(&nayru, &play);
        assert(nayru.skelAnime.curFrame == 0.0f && nayru.actionFunc == EnSob1_SetupWalk);
    }
    player.actor.world.pos = (Vec3f){ 135.0f, -30.0f, 80.0f };
    Step(&stock, &play);
    Step(&nayru, &play);
    int moving = 0;
    for (int tick = 0; nayru.actionFunc == EnSob1_Walk; ++tick) {
        assert(tick < 74);
        Step(&stock, &play);
        Step(&nayru, &play);
        assert(memcmp(&stock.actor.world.pos, &nayru.actor.world.pos, sizeof(Vec3f)) == 0);
        if (nayru.actor.speed > 0.0f) {
            ++moving;
            assert(nayru.skelAnime.curFrame == (2*moving) % 30);
            assert(nayru.jointTable[0].x == sWalkFrames[(2*moving) % 30 + 1]);
        }
        assert(moving <= 73);
    }
    assert(moving == 73 && nayru.actionFunc == EnSob1_EndWalk);
    assert(nayru.skelAnime.curFrame == 26.0f);
    assert(fabsf(nayru.actor.world.pos.x - 186.215f) < .005f);
    assert(fabsf(nayru.actor.world.pos.z + 10.260f) < .005f);
    const Vec3f atCounter = nayru.actor.world.pos;
    for (int frame = 0; frame < 110; ++frame) {
        Step(&stock, &play);
        Step(&nayru, &play);
        assert(memcmp(&nayru.actor.world.pos, &atCounter, sizeof(atCounter)) == 0);
    }
    assert(nayru.actionFunc == EnSob1_Idle && stock.actionFunc == EnSob1_Idle);
    assert(nayru.actor.shape.rot.y == -1182);
    assert(nayru.skelAnime.animation == gBombShopkeeperSitAtCounterLoopAnim);
    assert(stock.skelAnime.animation == gBombShopkeeperSitAtCounterLoopAnim);
    assert(nayru.jointTable[0].x == sSitFrames[0]);
    EnSob1_Destroy(&nayru.actor, &play);
    sActor = NULL;
}

static void ExpectEndPhases(void) {
    static PlayState play;
    for (int phase = 0; phase < 30; ++phase) {
        EnSob1 nayru = { 0 };
        ConfigureRoute(&nayru, &play, true);
        nayru.actor.world.pos = (Vec3f){ 189.8f, -30.0f, -8.0f };
        nayru.actionFunc = EnSob1_EndWalk;
        nayru.waypoint = nayru.path->count;
        Animation_Change(&nayru.skelAnime, &sWalk, 2.0f, phase, 29.0f, ANIMMODE_LOOP_INTERP, 0.0f);
        Step(&nayru, &play);
        assert(nayru.skelAnime.animation == &sWalk && nayru.actionFunc == EnSob1_EndWalk);
        assert(nayru.actor.speed == 0.1f && nayru.skelAnime.playSpeed == nayru.actor.speed);
        nayru.actor.world.pos.x = 186.2f;
        Step(&nayru, &play);
        assert(nayru.actionFunc == EnSob1_NayruSettle && nayru.actor.speed == 0.0f);
        assert(nayru.skelAnime.animation == gBombShopkeeperSitAtCounterStartAnim);
        assert(nayru.skelAnime.curFrame == 0.0f && nayru.skelAnime.morphWeight < 1.0f);
        const unsigned dialogueBefore = sWalkingUpdates;
        for (int tick = 0; tick < 7; ++tick) {
            Step(&nayru, &play);
            assert(nayru.actor.world.pos.x == 186.2f);
        }
        assert(sWalkingUpdates - dialogueBefore == 7);
        assert(nayru.actionFunc == EnSob1_SetupIdle && nayru.skelAnime.curFrame > 0.0f);
        assert(nayru.jointTable[0].x == sSitFrames[0]);
        EnSob1_Destroy(&nayru.actor, &play);
    }
    sActor = NULL;
}

int main(void) {
    CheckCuriosityPurah();
    sIndices[0].x = 1;
    for (size_t location = 0; location < ARRAY_COUNT(sWalkFrames); ++location) {
        sWalkFrames[location] = location * 9;
    }
    sAltEnabled = true;
    sRigExists[LEGACY] = true;
    sRigValid[LEGACY] = true;
    ExpectSelection(0, 0, STOCK, 0, 0, false);

    sAltEnabled = false;
    ExpectSelection(SCENE_BOMYA, 0, STOCK, 0, 0, false);

    sAltEnabled = true;
    sRigExists[LEGACY] = false;
    ExpectSelection(SCENE_BOMYA, 0, STOCK, 2, 0, false);

    sRigExists[LEGACY] = true;
    sRigValid[LEGACY] = false;
    ExpectSelection(SCENE_BOMYA, 0, STOCK, 2, 1, false);

    sRigValid[LEGACY] = true;
    ExpectSelection(SCENE_BOMYA, 0, LEGACY, 2, 1, false);

    sRigExists[BLINKING] = true;
    ExpectSelection(SCENE_BOMYA, 0, LEGACY, 2, 2, false);

    sRigValid[BLINKING] = true;
    ExpectSelection(SCENE_BOMYA, 0, BLINKING, 1, 1, false);
    sWalkValid = true;
    ExpectSelection(SCENE_BOMYA, 1, BLINKING, 1, 1, false);
    ExpectSelection(SCENE_BOMYA, 0, BLINKING, 1, 1, true);
    ExpectRoute();
    ExpectEndPhases();

    puts("PASS Bomb Shop model fallbacks, blink, native prop, unchanged route, and sit morph from all 30 walk phases");
    return 0;
}
