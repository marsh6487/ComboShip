#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "objects/object_rs/object_rs.h"
#include "overlays/actors/ovl_En_Ossan/z_en_ossan.h"
#include "soh/Enhancements/cosmetics/FittedShopkeepers.h"
#include "soh/ResourceManagerHelpers.h"
#include <libultraship/bridge/resourcebridge.h>

#include "shopkeeper_paths.inc"

// Model the O2R inventory at the resource-manager boundary.
#define SHOPKEEPER_ROOT "objects/object_rs/NayruShopkeeper/"
static Gfx sBodyDisplayList;
static StandardLimb sLimbs[NAYRU_BOMBCHU_SWAY_LIMB_COUNT];
static void* sSegments[ARRAY_COUNT(sLimbs)];
static FlexSkeletonHeader sRig = {
    .sh = { .segment = sSegments, .limbCount = NAYRU_BOMBCHU_LEGACY_LIMB_COUNT, .skeletonType = SKELANIME_TYPE_FLEX },
    .dListCount = NAYRU_BOMBCHU_LEGACY_LIMB_COUNT,
};
static s16 sFrames[1 + 2 * NAYRU_BOMBCHU_SWAY_FRAME_COUNT];
static Vec3s sNativeJoints[NAYRU_BOMBCHU_SWAY_LIMB_COUNT + 1], sMorphJoints[NAYRU_BOMBCHU_SWAY_LIMB_COUNT + 1];
static EnOssan* sNativeActor;
static GraphicsContext sGfx;
static Gfx sOpaque[2];
static const char* sDrawTexture;
static s16 sDrawnTorso;
static s16 sDrawnLastJoint;
static unsigned sNativeDraws;
static unsigned sStockDraws;
static JointIndex sJoints[ARRAY_COUNT(sLimbs) + 1];
static AnimationHeader sIdle = {
    .common.frameCount = 108,
    .frameData = sFrames,
    .jointIndices = sJoints,
    .staticIndexMax = 1,
};
static struct {
    const char* path;
    size_t size;
    void* data;
    bool present;
} sResources[] = {
    { SHOPKEEPER_ROOT "Skel", sizeof(sRig), &sRig, true },
    { SHOPKEEPER_ROOT "IdleAnim", sizeof(sIdle), &sIdle, true },
    { SHOPKEEPER_ROOT "BodyDL", sizeof(Gfx), NULL, true },
    { SHOPKEEPER_ROOT "BodyVertices", sizeof(Vtx), NULL, true },
    { SHOPKEEPER_ROOT "AnchorDL", sizeof(Gfx), NULL, true },
    { SHOPKEEPER_ROOT "EyeOpen", sizeof(u16), NULL, true },
    { SHOPKEEPER_ROOT "EyeHalf", sizeof(u16), NULL, true },
    { SHOPKEEPER_ROOT "EyeClosed", sizeof(u16), NULL, true },
};
static unsigned sFileQueries;
static FlexSkeletonHeader* sSelectedRig;
static AnimationHeader* sSelectedAnimation;
static bool sAltAssets;
static int sMatrixDepth;
static f32 sActorScale;
static f32 sModelScale;
static f32 sModelZ;
static f32 sModelYaw;
static f32 sDrawnScale;
static f32 sDrawnZ;
static f32 sDrawnYaw;
static unsigned sFittedDraws;
static s16 sIdleSamples[3];
static void* sFittedSkeleton[1];
static TradingPostShopkeeperModel sFittedModel = {
    .eyes = { { sFittedSkeleton, "Test" } },
    .idle = { sIdleSamples, 1, 1 },
    .dListCount = 1,
};

bool ResourceMgr_IsAltAssetsEnabled(void) {
    return sAltAssets;
}

void Matrix_Push(void) {
    assert(sMatrixDepth == 0);
    sModelScale = sActorScale;
    sModelZ = 0.0f;
    ++sMatrixDepth;
}

void Matrix_Pop(void) {
    assert(sMatrixDepth == 1);
    --sMatrixDepth;
    sModelYaw = 0.0f;
    sModelScale = sActorScale;
    sModelZ = 0.0f;
}

void Matrix_Scale(f32 x, f32 y, f32 z, u8 mode) {
    assert(sMatrixDepth == 1 && mode == MTXMODE_APPLY && x > 0.0f && x == y && x == z);
    sModelScale *= x;
}

void Matrix_Translate(f32 x, f32 y, f32 z, u8 mode) {
    assert(sMatrixDepth == 1 && mode == MTXMODE_APPLY && x == 0.0f && y == 0.0f);
    sModelZ += z * sModelScale;
}

void Matrix_RotateY(f32 y, u8 mode) {
    assert(sMatrixDepth == 1 && mode == MTXMODE_APPLY);
    sModelYaw += y;
}

const TradingPostShopkeeperModel* SOHFittedShopkeeper_Load(bool irene) {
    return &sFittedModel;
}

void SkelAnime_DrawFlexOpaWithNpcSkin(PlayState* play, void** skeleton, Vec3s* joints, s32 count,
                                      OverrideLimbDrawOpa override, PostLimbDrawOpa post, Actor* actor,
                                      const char* skeletonPath) {
    if (sNativeActor != NULL) {
        assert(actor == &sNativeActor->actor && skeleton == sNativeActor->skelAnime.skeleton);
        assert(joints == sNativeActor->skelAnime.jointTable && count == sRig.sh.limbCount);
        assert(override == NULL && post == NULL && strcmp(skeletonPath, sNayruBombchuSkel) == 0);
        assert(sMatrixDepth == 1);
        assert(sModelScale > 0.011549f && sModelScale < 0.011551f);
        assert(sModelZ > -21.001f && sModelZ < -20.999f);
        sDrawnTorso = joints[3].x;
        sDrawnLastJoint = joints[count].z;
        ++sNativeDraws;
        return;
    }
    assert(sMatrixDepth == 1 && skeleton == sFittedSkeleton && count == 1);
    sDrawnScale = sModelScale;
    sDrawnZ = sModelZ;
    sDrawnYaw = sModelYaw;
    ++sFittedDraws;
}

static size_t FindResource(const char* path) {
    if (strncmp(path, "__OTR__", 7) == 0) {
        path += 7;
    }
    for (size_t i = 0; i < ARRAY_COUNT(sResources); ++i) {
        if (strcmp(sResources[i].path, path) == 0) {
            return i;
        }
    }
    return ARRAY_COUNT(sResources);
}

uint8_t ResourceMgr_FileExists(const char* path) {
    ++sFileQueries;
    size_t index = FindResource(path);
    return index < ARRAY_COUNT(sResources) && sResources[index].present;
}

size_t ResourceGetSizeByName(const char* path) {
    size_t index = FindResource(path);
    assert(index < ARRAY_COUNT(sResources) && sResources[index].present);
    return sResources[index].size;
}

void* ResourceGetDataByName(const char* path) {
    size_t index = FindResource(path);
    assert(index < ARRAY_COUNT(sResources) && sResources[index].present);
    return sResources[index].data;
}

s32 SkelAnime_LoopFull(SkelAnime* skelAnime);
s32 SkelAnime_InitFlex(PlayState* play, SkelAnime* skelAnime, FlexSkeletonHeader* skeleton, AnimationHeader* animation,
                       Vec3s* joint, Vec3s* morph, s32 count) {
    assert(joint == NULL && morph == NULL && count == 0);
    sSelectedRig = skeleton;
    sSelectedAnimation = animation;
    if (sNativeActor != NULL) {
        assert(skeleton == (FlexSkeletonHeader*)sNayruBombchuSkel);
        assert(animation == (AnimationHeader*)sNayruBombchuIdle);
        // The actual InitFlex starts a full loop via Animation_PlayLoop. Model its
        // resulting state here so the native per-frame update can be tested below.
        skelAnime->skeleton = sSegments;
        skelAnime->jointTable = sNativeJoints;
        skelAnime->morphTable = sMorphJoints;
        skelAnime->limbCount = sRig.sh.limbCount + 1;
        skelAnime->dListCount = sRig.dListCount;
        skelAnime->animation = animation;
        skelAnime->animLength = sIdle.common.frameCount;
        skelAnime->playSpeed = 1.0f;
        skelAnime->update.normal = SkelAnime_LoopFull;
    }
    return 0;
}

void EnOssan_DrawBombchuShopkeeper(Actor* actor, PlayState* play);
static void EnOssan_DrawNayruBombchuShopkeeper(Actor* actor, PlayState* play);

int ResourceMgr_OTRSigCheck(char* path) { return path == sNayruBombchuIdle; }
AnimationHeaderCommon* ResourceMgr_LoadAnimByName(const char* path) {
    assert(path == sNayruBombchuIdle);
    return &sIdle.common;
}
AnimationHeader* NativeNpcPose_ResolveAnimation(const SkelAnime* skelAnime, AnimationHeader* animation) {
    return animation;
}

void EnOssan_UpdateJoystickInputState(PlayState* play, EnOssan* actor) {}
void EnOssan_UpdateItemSelectedProperty(EnOssan* actor) {}
void EnOssan_UpdateStickDirectionPromptAnim(EnOssan* actor) {}
void EnOssan_UpdateCursorAnim(EnOssan* actor) {}
static void CheckShopState(EnOssan* actor, PlayState* play, Player* player) {}
static EnOssanStateFunc sStateFunc[] = { CheckShopState };
s32 Math_StepToS(s16* value, s16 target, s16 step) { return true; }
void Actor_MoveXZGravity(Actor* actor) {}
void Actor_UpdateBgCheckInfo(PlayState* play, Actor* actor, f32 h, f32 r, f32 c, s32 flags) {}
void Actor_SetFocus(Actor* actor, f32 offset) {}
void Actor_SetScale(Actor* actor, f32 scale) { actor->scale = (Vec3f){ scale, scale, scale }; }
void EnOssan_DrawCursor(PlayState* play, EnOssan* actor, f32 x, f32 y, f32 z, u8 draw) {
    assert(sMatrixDepth == 0 && sModelScale == sActorScale && sModelZ == 0.0f);
}
void EnOssan_DrawStickDirectionPrompts(PlayState* play, EnOssan* actor) {
    assert(sMatrixDepth == 0 && sModelScale == sActorScale && sModelZ == 0.0f);
}
void Gfx_SetupDL_25Opa(GraphicsContext* gfx) { assert(gfx == &sGfx); }
void gSPSegment(void* packet, int seg, uintptr_t target) {
    assert(packet == sOpaque && seg == 8);
    sDrawTexture = (const char*)target;
}
void SkelAnime_DrawSkeletonOpa(PlayState* play, SkelAnime* skelAnime, OverrideLimbDrawOpa override,
                               PostLimbDrawOpa post, void* arg) {
    assert(sNativeActor != NULL && arg == sNativeActor && skelAnime == &sNativeActor->skelAnime);
    assert(override == NULL && post == NULL && sMatrixDepth == 0);
    assert(sModelScale == sActorScale && sModelZ == 0.0f);
    ++sStockDraws;
}

#undef OPEN_DISPS
#undef CLOSE_DISPS
#define OPEN_DISPS(gfxCtx) { GraphicsContext* __gfxCtx = (gfxCtx);
#define CLOSE_DISPS(gfxCtx) }
#undef R_UPDATE_RATE
#define R_UPDATE_RATE 3
#undef LOG_ADDRESS
#define LOG_ADDRESS(name, value) assert(false)
#define ANIM_INTERP 1
#include "shopkeeper_oot_native_motion.inc"
static void SetObjectSegment(EnOssan* actor, PlayState* play) {}

f32 Rand_ZeroOne(void) {
    return 0.5f;
}

void EnOssan_Blink(EnOssan* this);
#include "shopkeeper_init.inc"

static void CheckNayruNativeMotion(void) {
    unsigned initialDraws = sNativeDraws;
    unsigned initialStock = sStockDraws;
    const s32 frameCount = sIdle.common.frameCount;
    const s32 limbCount = sRig.sh.limbCount;
    static PlayState play;
    EnOssan actor = { .actor = { .params = OSSAN_TYPE_BOMBCHUS,
                                  .world = { .pos = { 0.0f, 0.0f, -9.0f } } },
                      .blinkFunc = EnOssan_WaitForBlink, .blinkTimer = 20, .eyeTextureIdx = 0 };
    play.sceneNum = SCENE_BOMBCHU_SHOP;
    play.state.gfxCtx = &sGfx;
    sNativeActor = &actor;
    memset(sJoints, 0, sizeof(sJoints));
    memset(sNativeJoints, 0, sizeof(sNativeJoints));
    sJoints[3].x = 1;
    sJoints[limbCount].z = 1 + frameCount; // Prove the extended table reads its final joint.
    for (s32 i = 0; i < frameCount; ++i) {
        sFrames[1 + i] = (s16)(100 + i);
        sFrames[1 + frameCount + i] = (s16)(-200 - i);
    }
    EnOssan_InitBombchuShopkeeper(&actor, &play);
    for (s32 i = 1; i <= frameCount; ++i) {
        const s32 expectedFrame = i % frameCount;
        EnOssan_MainActionFunc(&actor, &play);
        assert(actor.skelAnime.curFrame == expectedFrame);
        sGfx.polyOpa.p = sOpaque;
        sDrawTexture = NULL;
        sActorScale = actor.actor.scale.x;
        sModelScale = sActorScale;
        actor.actor.draw(&actor.actor, &play);
        assert(sDrawnTorso == (100 + expectedFrame));
        assert(sDrawnLastJoint == (-200 - expectedFrame));
        assert(sMatrixDepth == 0 && actor.actor.scale.x == 0.0105f &&
               actor.actor.scale.y == 0.0105f && actor.actor.scale.z == 0.0105f);
        assert(actor.actor.world.pos.x == 0.0f && actor.actor.world.pos.y == 0.0f &&
               actor.actor.world.pos.z == -9.0f);
        const char* expectedEye[] = {sNayruBombchuEyeOpen, sNayruBombchuEyeHalf, sNayruBombchuEyeClosed};
        assert(sDrawTexture == expectedEye[actor.eyeTextureIdx]);
        if (i >= 21 && i <= 23)
            assert(actor.eyeTextureIdx == (i - 20) % 3);
    }
    assert(sNativeDraws == initialDraws + frameCount);
    // Stock draw shares the helper but never receives the private draw fit.
    sGfx.polyOpa.p = sOpaque;
    sDrawTexture = NULL;
    actor.eyeTextureIdx = 0;
    EnOssan_DrawBombchuShopkeeper(&actor.actor, &play);
    assert(sStockDraws == initialStock + 1 && sDrawTexture == gBombchuShopkeeperEyeOpenTex &&
           sNativeDraws == initialDraws + frameCount);
    assert(sMatrixDepth == 0 && actor.actor.scale.x == 0.0105f && actor.actor.world.pos.z == -9.0f);
    sNativeActor = NULL;
    printf("PASS Nayru consumes all %d native loop frames and %d joint channels, binds each blink atlas\n",
           frameCount, limbCount);
    puts("PASS Nayru private draw 110% and 21-unit setback, balanced matrix, "
         "stock body and shop UI unaffected");
}

static void CheckNayruBlink(void) {
    EnOssan actor = { .blinkFunc = EnOssan_WaitForBlink, .blinkTimer = 20, .eyeTextureIdx = 0 };
    for (int i = 0; i < 20; ++i) {
        actor.blinkFunc(&actor);
        assert(actor.eyeTextureIdx == 0);
    }
    assert(actor.blinkFunc == EnOssan_Blink);
    actor.blinkFunc(&actor);
    assert(actor.eyeTextureIdx == 1); // Half
    actor.blinkFunc(&actor);
    assert(actor.eyeTextureIdx == 2); // Closed
    actor.blinkFunc(&actor);
    assert(actor.eyeTextureIdx == 0 && actor.blinkFunc == EnOssan_WaitForBlink && actor.blinkTimer == 50);
    puts("PASS Bombchu Shop actor blink cycles open, half, closed, open and restarts its wait");
}

static void ExpectFittedTransform(s16 scene, s16 params, bool altAssets, bool fitted, f32 yaw, f32 scale,
                                  f32 z) {
    static PlayState play;
    EnOssan actor = { .actor = {
                          .params = params, .shape = { .rot = { .y = 1234 } },
                          .world = { .pos = { 12.0f, 34.0f, 56.0f } },
                      },
                      .fittedNoticeFrame = -1 };
    play.sceneNum = scene;
    sAltAssets = altAssets;
    sActorScale = sShopkeeperScale[params];
    sFittedDraws = 0;
    assert(EnOssan_DrawFittedShopkeeper(&actor, &play) == fitted);
    assert(sFittedDraws == fitted && actor.actor.shape.rot.y == 1234 && sMatrixDepth == 0);
    assert(actor.actor.world.pos.x == 12.0f && actor.actor.world.pos.y == 34.0f && actor.actor.world.pos.z == 56.0f);
    if (fitted) {
        assert(sDrawnYaw == yaw);
        assert(sDrawnScale > scale - 0.00001f && sDrawnScale < scale + 0.00001f);
        assert(sDrawnZ > z - 0.001f && sDrawnZ < z + 0.001f);
    }
}

static void ExpectSelection(s16 scene, bool custom) {
    static PlayState play;
    EnOssan actor = { .obj3ToSeg6Func = SetObjectSegment };
    play.sceneNum = scene;
    sSelectedRig = NULL;
    sSelectedAnimation = NULL;
    EnOssan_InitBombchuShopkeeper(&actor, &play);

    assert(sSelectedRig == (FlexSkeletonHeader*)(custom ? sNayruBombchuSkel : gBombchuShopkeeperSkel));
    assert(sSelectedAnimation == (AnimationHeader*)(custom ? sNayruBombchuIdle : gBombchuShopkeeperIdleAnim));
    assert(actor.actor.draw == (custom ? EnOssan_DrawNayruBombchuShopkeeper : EnOssan_DrawBombchuShopkeeper));
    assert(actor.obj3ToSeg6Func == NULL);
}

static void SetRig(u8 count, s16 frames) {
    sRig.sh.limbCount = sRig.dListCount = count;
    sIdle.common.frameCount = frames;
    for (size_t i = 0; i < ARRAY_COUNT(sLimbs); ++i) {
        sLimbs[i].dList = &sBodyDisplayList;
        sLimbs[i].child = LIMB_DONE;
        sLimbs[i].sibling = i > 0 && i + 1 < count ? i + 1 : LIMB_DONE;
        sSegments[i] = &sLimbs[i];
    }
    sLimbs[0].child = 1;
}

int main(void) {
    SetRig(NAYRU_BOMBCHU_LEGACY_LIMB_COUNT, 108);

    ExpectSelection(0, false);
    assert(sFileQueries == 0);
    ExpectSelection(SCENE_BOMBCHU_SHOP, true);

    for (size_t i = 0; i < ARRAY_COUNT(sResources); ++i) {
        sResources[i].present = false;
        ExpectSelection(SCENE_BOMBCHU_SHOP, false);
        sResources[i].present = true;

        size_t originalSize = sResources[i].size;
        sResources[i].size = 0;
        ExpectSelection(SCENE_BOMBCHU_SHOP, false);
        sResources[i].size = originalSize;
    }

    --sRig.dListCount;
    ExpectSelection(SCENE_BOMBCHU_SHOP, false);
    ++sRig.dListCount;
    sLimbs[3].dList = NULL;
    ExpectSelection(SCENE_BOMBCHU_SHOP, false);
    sLimbs[3].dList = &sBodyDisplayList;
    sIdle.common.frameCount = 0;
    ExpectSelection(SCENE_BOMBCHU_SHOP, false);
    sIdle.common.frameCount = 108;
    sIdle.jointIndices = NULL;
    ExpectSelection(SCENE_BOMBCHU_SHOP, false);
    sIdle.jointIndices = sJoints;
    ExpectSelection(SCENE_BOMBCHU_SHOP, true);
    CheckNayruBlink();
    CheckNayruNativeMotion();

    SetRig(NAYRU_BOMBCHU_SWAY_LIMB_COUNT, NAYRU_BOMBCHU_SWAY_FRAME_COUNT);
    ExpectSelection(SCENE_BOMBCHU_SHOP, true);
    sIdle.common.frameCount = 108; // Stale animation paired with new rig.
    ExpectSelection(SCENE_BOMBCHU_SHOP, false);
    sIdle.common.frameCount = NAYRU_BOMBCHU_SWAY_FRAME_COUNT;
    sLimbs[2].child = 2; // Cyclic table.
    ExpectSelection(SCENE_BOMBCHU_SHOP, false);
    sLimbs[2].child = LIMB_DONE;
    sLimbs[2].sibling = LIMB_DONE; // Orphaned table entries.
    ExpectSelection(SCENE_BOMBCHU_SHOP, false);
    SetRig(NAYRU_BOMBCHU_SWAY_LIMB_COUNT - 1, NAYRU_BOMBCHU_SWAY_FRAME_COUNT);
    ExpectSelection(SCENE_BOMBCHU_SHOP, false);
    SetRig(NAYRU_BOMBCHU_SWAY_LIMB_COUNT, NAYRU_BOMBCHU_SWAY_FRAME_COUNT);
    CheckNayruNativeMotion();

    ExpectFittedTransform(SCENE_BAZAAR, OSSAN_TYPE_BAZAAR, true, true, (f32)M_PI, 0.015f, 0.0f);
    ExpectFittedTransform(SCENE_BAZAAR, OSSAN_TYPE_ADULT, true, true, (f32)M_PI, 0.015f, 0.0f);
    ExpectFittedTransform(SCENE_POTION_SHOP_MARKET, OSSAN_TYPE_MARKET_POTION, true, true, 0.0f, 0.0135f, -38.0f);
    ExpectFittedTransform(SCENE_POTION_SHOP_KAKARIKO, OSSAN_TYPE_KAKARIKO_POTION, true, true, 0.0f, 0.0135f, -38.0f);
    ExpectFittedTransform(SCENE_POTION_SHOP_MARKET, OSSAN_TYPE_MARKET_POTION, false, false, 0.0f, 0.0f, 0.0f);
    ExpectFittedTransform(SCENE_POTION_SHOP_KAKARIKO, OSSAN_TYPE_MARKET_POTION, true, false, 0.0f, 0.0f, 0.0f);
    ExpectFittedTransform(SCENE_STABLE, OSSAN_TYPE_BAZAAR, true, false, 0.0f, 0.0f, 0.0f);
    puts("PASS fitted Purah faces the counter at 150% draw-only scale in both Bazaar roles");
    puts("PASS Irene draws with counter clearance in both OoT Potion Shops");
    puts("PASS Bombchu Shop selects a complete private rig and idle, and falls back for missing or invalid assets");
    return 0;
}
