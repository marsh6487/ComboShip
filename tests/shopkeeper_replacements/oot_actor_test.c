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
static StandardLimb sLimbs[9];
static void* sSegments[ARRAY_COUNT(sLimbs)];
static FlexSkeletonHeader sRig = {
    .sh = { .segment = sSegments, .limbCount = ARRAY_COUNT(sLimbs), .skeletonType = SKELANIME_TYPE_FLEX },
    .dListCount = ARRAY_COUNT(sLimbs),
};
static s16 sFrames[1];
static JointIndex sJoints[ARRAY_COUNT(sLimbs) + 1];
static AnimationHeader sIdle = {
    .common.frameCount = 108,
    .frameData = sFrames,
    .jointIndices = sJoints,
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
static f32 sModelYaw;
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
    ++sMatrixDepth;
}

void Matrix_Pop(void) {
    assert(sMatrixDepth == 1);
    --sMatrixDepth;
    sModelYaw = 0.0f;
}

void Matrix_Scale(f32 x, f32 y, f32 z, u8 mode) {
    assert(sMatrixDepth == 1 && mode == MTXMODE_APPLY && x > 0.0f && x == y && x == z);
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
    assert(sMatrixDepth == 1 && skeleton == sFittedSkeleton && count == 1);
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

s32 SkelAnime_InitFlex(PlayState* play, SkelAnime* skelAnime, FlexSkeletonHeader* skeleton, AnimationHeader* animation,
                       Vec3s* joint, Vec3s* morph, s32 count) {
    assert(joint == NULL && morph == NULL && count == 0);
    sSelectedRig = skeleton;
    sSelectedAnimation = animation;
    return 0;
}

void EnOssan_DrawBombchuShopkeeper(Actor* actor, PlayState* play) {}
static void EnOssan_DrawNayruBombchuShopkeeper(Actor* actor, PlayState* play) {}
static void SetObjectSegment(EnOssan* actor, PlayState* play) {}

#include "shopkeeper_init.inc"

static void ExpectFittedYaw(s16 scene, s16 params, bool altAssets, bool fitted, f32 yaw) {
    static PlayState play;
    EnOssan actor = { .actor = { .params = params, .shape = { .rot = { .y = 1234 } } }, .fittedNoticeFrame = -1 };
    play.sceneNum = scene;
    sAltAssets = altAssets;
    sFittedDraws = 0;
    assert(EnOssan_DrawFittedShopkeeper(&actor, &play) == fitted);
    assert(sFittedDraws == fitted && actor.actor.shape.rot.y == 1234 && sMatrixDepth == 0);
    if (fitted) {
        assert(sDrawnYaw == yaw);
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

int main(void) {
    for (size_t i = 0; i < ARRAY_COUNT(sLimbs); ++i) {
        sLimbs[i].dList = &sBodyDisplayList;
        sSegments[i] = &sLimbs[i];
    }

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

    ExpectFittedYaw(SCENE_BAZAAR, OSSAN_TYPE_BAZAAR, true, true, (f32)M_PI);
    ExpectFittedYaw(SCENE_BAZAAR, OSSAN_TYPE_ADULT, true, true, (f32)M_PI);
    ExpectFittedYaw(SCENE_POTION_SHOP_MARKET, OSSAN_TYPE_MARKET_POTION, true, true, 0.0f);
    ExpectFittedYaw(SCENE_POTION_SHOP_KAKARIKO, OSSAN_TYPE_KAKARIKO_POTION, true, true, 0.0f);
    ExpectFittedYaw(SCENE_BAZAAR, OSSAN_TYPE_BAZAAR, false, false, 0.0f);
    ExpectFittedYaw(SCENE_STABLE, OSSAN_TYPE_BAZAAR, true, false, 0.0f);
    puts("PASS fitted Purah faces the counter in both Bazaar roles");
    puts("PASS Bombchu Shop selects a complete private rig and idle, and falls back for missing or invalid assets");
    return 0;
}
