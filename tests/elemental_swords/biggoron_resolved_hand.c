#include "global.h"
#include "../../combo/render/sword_element_aura_identity.h"
#include "biggoron_aliases.h"
#include "din_fire_sword.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef BIGGORON_TEST_MM
#include "mods/nei_oot_compat.h"
#include "objects/object_link_child/object_link_child.h"
#else
#include "mods/pak_loader/pak_loader.h"
#include "overlays/actors/ovl_Bg_Toki_Swd/z_bg_toki_swd.h"
#endif

#define REQUIRE(check)                                                  \
    do {                                                                \
        if (!(check)) {                                                 \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #check); \
            exit(1);                                                    \
        }                                                               \
    } while (0)
static Gfx* resolved = sModernNative;
static Gfx* sizeOwner = sModernNative;
static size_t reportedBytes = sizeof(sModernNative);
static int registeredModel = -1;
static void* registeredHand;
Gfx* ResourceMgr_LoadGfxByName(const char* path) {
    return resolved;
}
size_t ResourceGetSizeByName(const char* path) {
    REQUIRE(strstr(path, "gLinkAdultLeftHandHoldingBgsNearDL") != NULL);
    return reportedBytes;
}
void* ResourceGetDataByName(const char* path) {
    REQUIRE(strstr(path, "gLinkAdultLeftHandHoldingBgsNearDL") != NULL);
    return sizeOwner;
}
void DinFireSword_SetHandModel(Player* player, void* hand, int model) {
    if (hand == NULL)
        return;
    registeredModel = model;
    registeredHand = hand;
}
#ifdef BIGGORON_TEST_MM
static int sPlayerLod;
u8 WeaponUpgrade_HasGreatFairy(void) {
    return 0;
}
u8 ResourceMgr_FileExists(const char* path) {
    return resolved != NULL;
}
void ResourceMgr_PatchGfxByName(const char* path, const char* name, int index, Gfx value) {
}
#else
static Gfx spring[] = {
    {.words={.w0=0x33000000,.w1=0xbeefbeef}},
    {.words={.w0=0x0c873d05,.w1=0xa0843f05}},
    {.words={.w0=0x31000000,.w1=0x00000000}},
    {.words={.w0=0xa6f4ae8e,.w1=0x1ea16e3d}},
    {.words={.w0=0x31000000,.w1=0x00000000}},
    {.words={.w0=0x43daf361,.w1=0x4f61338e}},
    {.words={.w0=0xdf000000,.w1=0x00000000}},
};
static Gfx winter[] = {
    {.words={.w0=0x33000000,.w1=0xbeefbeef}},
    {.words={.w0=0x96f902d8,.w1=0x172e4e26}},
    {.words={.w0=0x36380000,.w1=0x00000000}},
    {.words={.w0=0x117a1f60,.w1=0x5f72485d}},
    {.words={.w0=0x31000000,.w1=0x00000000}},
    {.words={.w0=0x7fd7d652,.w1=0x812539af}},
    {.words={.w0=0xd8380002,.w1=0x00000040}},
    {.words={.w0=0x31000000,.w1=0x00000000}},
    {.words={.w0=0x248275d0,.w1=0x10987144}},
    {.words={.w0=0xdf000000,.w1=0x00000000}},
};
static Gfx din[] = {
    {.words={.w0=0x33000000,.w1=0xbeefbeef}},
    {.words={.w0=0xd51a0caa,.w1=0x237744f0}},
    {.words={.w0=0x31000000,.w1=0x00000000}},
    {.words={.w0=0x6e7fc6eb,.w1=0xa7a61435}},
    {.words={.w0=0x31000000,.w1=0x00000000}},
    {.words={.w0=0x67d50132,.w1=0x9cc72b1d}},
    {.words={.w0=0xdf000000,.w1=0x00000000}},
};
static Gfx* seasonal;
static size_t seasonalBytes;
void* MmForm_KafeiWhistleHandDL(const char* path) {
    return NULL;
}
void* HarpoonSkinSync_ResolvePlayerLimbDL(const char* path) {
    return NULL;
}
void* CustomForms_ResolveVanillaResource(const char* path) {
    return NULL;
}
Gfx* PakLoader_GetSeasonalDLOverride(const char* path, size_t* size) {
    if (size != NULL)
        *size = seasonalBytes;
    return seasonal;
}
#endif
#include "biggoron_native_production.inc"

static void Resolve(void) {
    registeredModel = -1;
    registeredHand = NULL;
#ifdef BIGGORON_TEST_MM
    Player player = { 0 };
    player.heldItemId = ITEM_SWORD_BGS;
    player.transformation = PLAYER_FORM_HUMAN;
    Gfx* selected = NULL;
    BiggoronNativeImportedHand(&player, &selected);
    REQUIRE(selected == resolved);
#else
    REQUIRE(Player_ResolveLimbDLForDummyOrLocal("__OTR__objects/object_link_boy/"
                                                "gLinkAdultLeftHandHoldingBgsNearDL") == resolved);
#endif
    REQUIRE(registeredHand == resolved);
}

#ifndef BIGGORON_TEST_MM
static Gfx flexCommands[4], *flexOut;
static float wristX;
static Gfx* drawnHand;
static Gfx* capturedHand;
static Gfx* postLimbHand;
static int sLeftHandType = PLAYER_MODELTYPE_LH_SWORD;

#undef OPEN_DISPS
#undef CLOSE_DISPS
#undef POLY_OPA_DISP
#define OPEN_DISPS(ctx) ((void)(ctx))
#define CLOSE_DISPS(ctx) ((void)(ctx))
#define POLY_OPA_DISP flexOut

void Matrix_Push(void) {}
void Matrix_Pop(void) {}
void Matrix_TranslateRotateZYX(Vec3f* translation, Vec3s* rotation) { wristX = translation->x; }
Mtx* Matrix_ToMtx(Mtx* dest, char* file, s32 line) { return dest; }
static void PlayerFlexSkin_AddIdleArmRotation(s32 limb, Vec3s* rotation) {}
static Gfx* PlayerFlexSkin_SelectDraw(s32 limb, Gfx* selected, Gfx* original, Gfx** rigid) {
    *rigid = selected;
    return selected;
}
static void PlayerFlexSkin_RecordDraw(Gfx* command, Gfx* selected, Gfx* rigid) {}
void gSPDisplayList(Gfx* command, Gfx* dl) { drawnHand = dl; }
void DinFireSword_DrawHand(PlayState* play, Player* player, void* hand) {
    REQUIRE(wristX == 123.0f);
    capturedHand = hand;
}
s32 BgTokiSwd_GetTimePedestalHandState(PlayState* play, Player* player) { return BG_TOKI_SWD_HAND_UNCHANGED; }
void Player_PostLimbDrawGameplay(PlayState* play, s32 limb, Gfx** dl, Vec3s* rotation, void* player) {
    postLimbHand = *dl;
}
#include "sword_aura_flex_production.inc"

static s32 SelectFixtureHand(PlayState* play, s32 limb, Gfx** dl, Vec3f* pos, Vec3s* rot, void* player) {
    REQUIRE(*dl == spring);
    *dl = winter;
    pos->x = 123.0f;
    return false;
}

static void CheckFinalDrawHand(void) {
    Player local = { 0 };
    PlayState play = { 0 };
    local.actor.scale.y = .01f;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &local.actor;
    LodLimb wrist = { .dLists = { spring, spring }, .child = LIMB_DONE, .sibling = LIMB_DONE };
    void* skeleton[PLAYER_LIMB_MAX] = { 0 };
    Vec3s joints[PLAYER_LIMB_MAX] = { 0 };
    Mtx handMatrix, *allocated = &handMatrix;
    skeleton[PLAYER_LIMB_L_HAND - 1] = &wrist;
    flexOut = flexCommands;
    SkelAnime_DrawFlexLimbLod(&play, PLAYER_LIMB_L_HAND - 1, skeleton, joints, SelectFixtureHand,
                             Player_PostLimbDrawGameplay, &local, 0, &allocated);
    REQUIRE(drawnHand == winter && capturedHand == winter && postLimbHand == spring);
}

static void ResolveSeasonalMaster(void) {
    const char* path = "__OTR__objects/object_link_boy/gLinkAdultLeftHandHoldingMasterSwordNearDL";
    seasonal = spring;
    seasonalBytes = sizeof(spring);
    REQUIRE(Player_ResolveLimbDLForDummyOrLocal((void*)path) == spring);
    REQUIRE(registeredHand == spring && registeredModel >= SWORD_AURA_SEASONAL_FIRST);
    const int springFit = registeredModel;

    seasonal = winter;
    seasonalBytes = sizeof(winter);
    REQUIRE(Player_ResolveLimbDLForDummyOrLocal((void*)path) == winter);
    REQUIRE(registeredHand == winter && registeredModel >= SWORD_AURA_SEASONAL_FIRST && registeredModel != springFit);
    seasonalBytes = 5 * sizeof(Gfx); // Missing complete blade command and its target hash.
    REQUIRE(Player_ResolveLimbDLForDummyOrLocal((void*)path) == winter);
    REQUIRE(registeredModel == SWORD_AURA_NATIVE_OOT_MASTER);
    REQUIRE(SwordAura_ResourceModel(path, din, sizeof(din) / sizeof(*din)) >= SWORD_AURA_SEASONAL_FIRST);
    seasonal = NULL;
    seasonalBytes = 0;
}
#endif

int main(void) {
#ifndef BIGGORON_TEST_MM
    ResolveSeasonalMaster();
    CheckFinalDrawHand();
#endif
    // A branch-only replacement is a complete two-command resource without an
    // EndDL. Its successor after an Alt switch has a different allocation and
    // a larger size. The imported hand may never keep the old raw pointer.
    Gfx* first = malloc(2 * sizeof(Gfx));
    REQUIRE(first != NULL);
    first[0] = (Gfx){ .words = { .w0 = 0x31010000u, .w1 = 0 } };
    first[1] = (Gfx){ .words = { .w0 = 0x12345678u, .w1 = 0x9ABCDEF0u } };
    resolved = sizeOwner = first;
    reportedBytes = 2 * sizeof(Gfx);
    Resolve();
    REQUIRE(registeredModel == SWORD_AURA_NATIVE_OOT_BGS);
    resolved = sizeOwner = sModernNative;
    reportedBytes = sizeof(sModernNative);
    free(first);
    // The actual selected resource is a short alias, not the native 80-command
    // hand its public name resembles. The native boundary must inspect its
    // supplied complete commands before selecting a native sword profile.
    Resolve();
    REQUIRE(registeredModel == SWORD_AURA_MODERN_DIN_BGS);
    reportedBytes = 1;
    Resolve();
    REQUIRE(registeredModel == SWORD_AURA_NATIVE_OOT_BGS);
    reportedBytes = 0;
    Resolve();
    REQUIRE(registeredModel == SWORD_AURA_NATIVE_OOT_BGS);
    // Reload the same name into another allocation, changing its blade target.
    Gfx* reload = malloc(sizeof(sModernNative));
    REQUIRE(reload != NULL);
    memcpy(reload, sModernNative, sizeof(sModernNative));
    reload[5].words.w0 = 0x68A55E4Bu;
    reload[5].words.w1 = 0x08BD368Cu;
    resolved = sizeOwner = reload;
    reportedBytes = sizeof(sModernNative);
    Resolve();
    REQUIRE(registeredModel == SWORD_AURA_MODERN_DIN_BROKEN);

    // The pointer returned for drawing and the current named size can belong
    // to different resources after a reload/owner change. Never inspect the
    // two-command allocation using the other owner's larger command count.
    Gfx* branch = malloc(2 * sizeof(Gfx));
    REQUIRE(branch != NULL);
    branch[0] = (Gfx){ .words = { .w0 = 0x31010000u, .w1 = 0 } };
    branch[1] = (Gfx){ .words = { .w0 = 0x12345678u, .w1 = 0x9ABCDEF0u } };
    resolved = branch;
    sizeOwner = reload;
    reportedBytes = sizeof(sModernNative);
    Resolve();
    REQUIRE(registeredModel == SWORD_AURA_NATIVE_OOT_BGS);
    sizeOwner = branch;
    reportedBytes = 2 * sizeof(Gfx);
    Resolve();
    REQUIRE(registeredModel == SWORD_AURA_NATIVE_OOT_BGS);
    resolved = sizeOwner = sModernNative;
    reportedBytes = sizeof(sModernNative);
    free(branch);
    free(reload);
    Resolve();
    REQUIRE(registeredModel == SWORD_AURA_MODERN_DIN_BGS);
    resolved = sizeOwner = NULL;
    reportedBytes = 0;
    Resolve();
    REQUIRE(registeredModel == -1);
    resolved = sizeOwner = sModernNative;
    reportedBytes = sizeof(sModernNative);
    Resolve();
    REQUIRE(registeredModel == SWORD_AURA_MODERN_DIN_BGS);
    puts("PASS native Biggoron identity, Alt switches, reloads and pointer/size "
         "owner boundaries");
    return 0;
}
