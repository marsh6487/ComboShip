#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "overlays/actors/ovl_En_Sob1/z_en_sob1.h"
#include "2s2h/BenPort.h"

#include "shopkeeper_paths.inc"

static const char sArchiveRigPath[] = "alt/objects/object_rsn/NayruShopkeeper/Skel";
static bool sAltEnabled;
static bool sRigExists;
static bool sRigValid;
static unsigned sFileQueries;
static unsigned sRigLoads;
static EnSob1* sActor;
static FlexSkeletonHeader sRig;
static FlexSkeletonHeader* sSelectedRig;

bool ResourceMgr_IsAltAssetsEnabled(void) {
    return sAltEnabled;
}

uint8_t ResourceMgr_FileExists(const char* path) {
    assert(strcmp(path, sArchiveRigPath) == 0);
    ++sFileQueries;
    return sRigExists;
}

FlexSkeletonHeader* EnSob1_LoadNayruSkeleton(const char* path) {
    assert(strcmp(path, sArchiveRigPath) == 0 && sRigExists);
    ++sRigLoads;
    return sRigValid ? &sRig : NULL;
}

void SkelAnime_InitFlex(PlayState* play, SkelAnime* skelAnime, FlexSkeletonHeader* skeleton, AnimationHeader* animation,
                        Vec3s* joint, Vec3s* morph, s32 count) {
    assert(skelAnime == &sActor->skelAnime);
    assert(joint == sActor->jointTable && morph == sActor->morphTable && count == BOMB_SHOPKEEPER_LIMB_MAX);
    assert(animation == (AnimationHeader*)gBombShopkeeperWalkAnim);
    sSelectedRig = skeleton;
}

void EnSob1_BombShopkeeper_Draw(Actor* actor, PlayState* play) {}
static void EnSob1_BombShopkeeper_DrawNayru(Actor* actor, PlayState* play) {}
static void ChangeObject(EnSob1* actor, PlayState* play) {}

#include "shopkeeper_init.inc"

static void ExpectSelection(s16 scene, bool custom) {
    static PlayState play;
    EnSob1 actor = { .changeObjectFunc = ChangeObject };
    play.sceneId = scene;
    sActor = &actor;
    sSelectedRig = NULL;
    EnSob1_BombShopkeeper_Init(&actor, &play);
    sActor = NULL;

    assert(sSelectedRig == (custom ? &sRig : (FlexSkeletonHeader*)gBombShopkeeperSkel));
    assert(actor.actor.draw == (custom ? EnSob1_BombShopkeeper_DrawNayru : EnSob1_BombShopkeeper_Draw));
    assert(actor.changeObjectFunc == NULL && actor.skelAnime.playSpeed == 2.0f);
}

int main(void) {
    sAltEnabled = true;
    sRigExists = true;
    sRigValid = true;
    ExpectSelection(0, false);
    assert(sFileQueries == 0 && sRigLoads == 0);

    sAltEnabled = false;
    ExpectSelection(SCENE_BOMYA, false);
    assert(sFileQueries == 0 && sRigLoads == 0);

    sAltEnabled = true;
    sRigExists = false;
    ExpectSelection(SCENE_BOMYA, false);
    assert(sFileQueries == 1 && sRigLoads == 0);

    sRigExists = true;
    sRigValid = false;
    ExpectSelection(SCENE_BOMYA, false);
    assert(sFileQueries == 2 && sRigLoads == 1);

    sRigValid = true;
    ExpectSelection(SCENE_BOMYA, true);
    assert(sFileQueries == 3 && sRigLoads == 2);

    puts("PASS Bomb Shop honors Alternate Assets, uses the stock animation and falls back when a rig is unavailable");
    return 0;
}
