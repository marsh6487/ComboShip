#include "global.h"
#include "variables.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <array>
#include <map>
#include <memory>
#include <vector>
#ifdef ZELDA_TEST_MM
#include "mods/forms/custom_forms.h"
#include "mods/extended_player.h"
#endif
#include "combo/actors/ZeldaRunPolicy.h"

PlayState *gPlayState;
SaveContext gSaveContext;
static PlayState play;
static Player player, other;
static bool enabled, transformed, wolf, mario;
static int ages = ZeldaRun::Both, form = -1;
static bool adultMode;
extern "C" s32 AdultLink_IsActive() { return adultMode; }
extern "C" s32 CustomForms_ActiveForm() { return form; }
extern "C" u8 TransformMasks_IsTransformedAny() { return transformed; }
extern "C" u8 WolfLinkForm_IsSelected() { return wolf; }
extern "C" u8 Sm64Mario_ShouldHideLink() { return mario; }
extern "C" int32_t CVarGetInteger(const char *key, int32_t fallback) {
  if (!std::strcmp(key, ZELDA_RUN_CVAR))
    return enabled;
  if (!std::strcmp(key, ZELDA_RUN_AGES_CVAR))
    return ages;
  return fallback;
}
extern "C" int ResourceMgr_OTRSigCheck(char *path) {
  return path && !std::strncmp(path, "__OTR__", 7);
}
static bool gerudoAsset, gerudoFighter;
static const char* forcedForm;
static LinkAnimationHeader gerudoRun = { { 20 }, { nullptr } };
#ifdef ZELDA_TEST_MM
extern "C" u8 CustomForms_GerudoPoc14() { return form == CUSTOM_FORM_GERUDO && gerudoAsset; }
extern "C" u8 CustomForms_GerudoMovesetActive(Player* who) { return who == &player && gerudoFighter; }
#else
extern "C" const char* O2rLoader_GetForcedName() { return forcedForm; }
extern "C" u8 GerudoMhr_ForcesFighter(Player* who) { return who == &player && gerudoFighter; }
extern "C" uint8_t ResourceMgr_FileExists(const char* path) {
  return gerudoAsset && std::strstr(path, "/POC14/FreeRun");
}
#endif
extern "C" LinkAnimationHeader* ResourceMgr_LoadPlayerAnimAsHeader(const char* path) {
  assert(gerudoAsset && std::strstr(path, "/POC14/FreeRun"));
  return &gerudoRun;
}
#include "combo/actors/DinSwordArms.h"
static const char *activeOutfit;
static const char *PakLoader_GetSeasonalSkeletonPath() { return activeOutfit; }
static FlexSkeletonHeader overlay;
#ifdef ZELDA_TEST_MM
static FlexSkeletonHeader *sSkel = &overlay;
static bool sReady, sIsForm, sIsSeasonalRig, sIsChildRig;
#else
static int sForcedModelIndex = -1;
static bool remoteDraw;
static bool PakLoader_IsRemoteRenderActive() { return remoteDraw; }
static bool sBodySelectionEnabled() { return activeOutfit != nullptr; }
static int sGetActiveIndex() { return 0; }
constexpr int PAK_SOURCE_O2R = 2;
struct PakModel {
  int source;
  FlexSkeletonHeader *o2rAdultSkel;
  FlexSkeletonHeader *o2rChildSkel;
};
static std::array<PakModel, 1> sModels{{{PAK_SOURCE_O2R, &overlay, &overlay}}};
#endif
#include "draw_rig.inc"
#include "native_eligibility.inc"

#include "combo/actors/ZeldaRunBridge.inc"

namespace Ship {
struct ClipResource {
  virtual ~ClipResource() = default;
};
struct ArchiveManager {
  std::map<std::string, std::shared_ptr<ClipResource>> files;
  uint64_t revision = 0;
  uint64_t GetMountRevision() const { return revision; }
  bool HasFile(const std::string &name) const { return files.contains(name); }
};
struct ResourceManager {
  std::shared_ptr<ArchiveManager> archives = std::make_shared<ArchiveManager>();
  bool alt = false;
  std::shared_ptr<ArchiveManager> GetArchiveManager() { return archives; }
  bool IsAltAssetsEnabled() const { return alt; }
  std::shared_ptr<ClipResource> LoadResource(const std::string &name) {
    const auto key = alt && archives->HasFile("alt/" + name) ? "alt/" + name : name;
    return archives->files.at(key);
  }
};
struct Context {
  std::shared_ptr<ResourceManager> manager = std::make_shared<ResourceManager>();
  static Context *GetRawInstance() {
    static Context context;
    return &context;
  }
  std::shared_ptr<ResourceManager> GetResourceManager() { return manager; }
};
}
namespace SOH {
struct PlayerAnimation : Ship::ClipResource {
  std::vector<int16_t> data;
  PlayerAnimation(size_t words, int16_t marker) : data(words, marker) {}
  int16_t *GetPointer() { return data.data(); }
  size_t GetPointerSize() const { return data.size() * sizeof(data[0]); }
};
}
using PrivateLinkAnimationHeader = LinkAnimationHeader;
static std::array<s16, 20 * (3 * PLAYER_LIMB_MAX + 1)> stockRunFrames;
static PrivateLinkAnimationHeader stockRun = { { 20 }, { stockRunFrames.data() } };
static AnimationHeaderCommon* ResourceMgr_LoadAnimByName(const char* path) {
  assert(LinkLocomotion::IsFreeCycle(path, true));
  return &stockRun.common;
}
#include "private_locomotion.inc"

static void Age(bool adult) {
  adultMode = adult;
#ifndef ZELDA_TEST_MM
  gSaveContext.linkAge = adult ? LINK_AGE_ADULT : LINK_AGE_CHILD;
#endif
}
int main() {
  gPlayState = &play;
#ifdef ZELDA_TEST_MM
  play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
  player.transformation = PLAYER_FORM_HUMAN;
#else
  play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &player.actor;
#endif
  char run[] = "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_run_free";
  char walk[] =
      "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_walk_free";
  char sword[] = "__OTR__objects/gameplay_keep/gPlayerAnim_link_fighter_run";
  assert(LinkLocomotion::Frames(false) == 29 && LinkLocomotion::Frames(true) == 20);
  assert(LinkLocomotion::IsFreeCycle(walk, false) && !LinkLocomotion::IsFreeCycle(walk, true));
  assert(LinkLocomotion::IsFreeCycle(run, true) && !LinkLocomotion::IsFreeCycle(sword, true));
  assert(LinkLocomotion::ClipPath(false, false, nullptr) == "custom/link_locomotion/child/FreeWalk");
  assert(LinkLocomotion::ClipPath(false, true, nullptr) == "custom/link_locomotion/child/FreeRun");
  assert(LinkLocomotion::ClipPath(true, false, nullptr) == "custom/link_locomotion/adult/FreeWalk");
  assert(LinkLocomotion::ClipPath(true, true, nullptr) == "custom/link_locomotion/adult/FreeRun");
  assert(LinkLocomotion::ClipPath(true, false, "__OTR__objects/seasonal_outfits/din/adult/autumn/gLinkAdultSkel") ==
         "objects/seasonal_outfits/din/adult/autumn/Animations/FreeWalk");
  assert(LinkLocomotion::ClipPath(false, true, "__OTR__objects/seasonal_outfits/din/child/summer/gLinkChildSkel") ==
         "objects/seasonal_outfits/din/child/summer/Animations/FreeRun");
  player.skelAnime.limbCount = PLAYER_LIMB_MAX;
  player.csAction = PLAYER_CSACTION_NONE;
  play.csCtx.state = CS_STATE_IDLE;
  auto manager = Ship::Context::GetRawInstance()->manager;
  auto archives = manager->archives;
  constexpr size_t words = 3 * PLAYER_LIMB_MAX + 1;
  const auto childWalk = LinkLocomotion::ClipPath(false, false, nullptr);
  const auto adultRun = LinkLocomotion::ClipPath(true, true, nullptr);
  Age(false);
  assert(LinkLocomotion_SelectPrivate(&player, walk, false) == walk);
  archives->files[childWalk] = std::make_shared<SOH::PlayerAnimation>(29 * words, 1);
  archives->files[adultRun] = std::make_shared<SOH::PlayerAnimation>(20 * words, 2);
  ++archives->revision;
  auto *privateWalk = static_cast<PrivateLinkAnimationHeader *>(LinkLocomotion_SelectPrivate(&player, walk, false));
  assert(privateWalk != reinterpret_cast<PrivateLinkAnimationHeader *>(walk) && privateWalk->common.frameCount == 29);
  assert(LinkLocomotion_SelectPrivate(&player, run, true) == run);
  Age(true);
  assert(LinkLocomotion_SelectPrivate(&player, walk, false) == walk);
  auto *privateRun = static_cast<PrivateLinkAnimationHeader *>(LinkLocomotion_SelectPrivate(&player, run, true));
  assert(privateRun != reinterpret_cast<PrivateLinkAnimationHeader *>(run) && privateRun->common.frameCount == 20);
  const char outfit[] = "__OTR__objects/seasonal_outfits/din/adult/autumn/gLinkAdultSkel";
  activeOutfit = outfit;
  assert(LinkLocomotion_SelectPrivate(&player, run, true) == run);
  const auto outfitRun = LinkLocomotion::ClipPath(true, true, activeOutfit);
  archives->files[outfitRun] = std::make_shared<SOH::PlayerAnimation>(20 * words - 1, 3);
  ++archives->revision;
  assert(LinkLocomotion_SelectPrivate(&player, run, true) == run);
  archives->files["alt/" + outfitRun] = std::make_shared<SOH::PlayerAnimation>(20 * words, 4);
  manager->alt = true;
  assert(LinkLocomotion_SelectPrivate(&player, run, true) != run);
  assert(LinkLocomotion_SelectPrivate(&other, run, true) == run);
  assert(LinkLocomotion_SelectPrivate(&player, sword, true) == sword);
  activeOutfit = nullptr;
  manager->alt = false;
  archives->files.erase(adultRun);
  ++archives->revision;
  assert(LinkLocomotion_SelectPrivate(&player, run, true) == run && privateRun->common.frameCount == 20);
  Age(true);
  char idle[] = "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_wait_free";
  char alternateIdle[] = "__OTR__alt/objects/gameplay_keep/gPlayerAnim_link_normal_wait_free";
  Vec3s joints[PLAYER_LIMB_MAX + 1] {}, morph[PLAYER_LIMB_MAX + 1] {}, unrelated[PLAYER_LIMB_MAX + 1] {};
  player.skelAnime.jointTable = joints;
  player.skelAnime.morphTable = morph;
  const char summer[] = "__OTR__objects/seasonal_outfits/din/adult/summer/gLinkAdultSkel";
  const char winter[] = "__OTR__objects/seasonal_outfits/din/adult/winter/gLinkAdultSkel";
  const auto summerIdle = LinkLocomotion::SeasonalClipPath(summer, true, "FreeIdle3DS");
  const auto winterIdle = LinkLocomotion::SeasonalClipPath(winter, true, "FreeIdle3DS");
  assert(summerIdle == "objects/seasonal_outfits/din/adult/summer/Animations/FreeIdle3DS");
  assert(winterIdle == "objects/seasonal_outfits/din/adult/winter/Animations/FreeIdle3DS");
  assert(LinkLocomotion::SeasonalClipPath(outfit, true, "FreeIdle3DS") ==
         "objects/seasonal_outfits/din/adult/autumn/Animations/FreeIdle3DS");
  const char childSpring[] = "__OTR__objects/seasonal_outfits/din/child/spring/gLinkChildSkel";
  const auto springIdle = LinkLocomotion::SeasonalClipPath(childSpring, false, "FreeIdle3DS");
  assert(springIdle == "objects/seasonal_outfits/din/child/spring/Animations/FreeIdle3DS");
  assert(LinkLocomotion::SeasonalClipPath(childSpring, true, "FreeIdle3DS").empty());
  assert(LinkLocomotion::SeasonalClipPath(
             "__OTR__objects/seasonal_outfits/din/adult/off/gLinkAdultSkel", true, "FreeIdle3DS").empty());
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints) == idle);
  activeOutfit = summer;
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints) == idle);
  archives->files[summerIdle] = std::make_shared<SOH::PlayerAnimation>(89 * words, 5);
  archives->files[winterIdle] = std::make_shared<SOH::PlayerAnimation>(88 * words, 6);
  ++archives->revision;
  auto* fittedIdle = static_cast<PrivateLinkAnimationHeader*>(
      LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints));
  assert(fittedIdle != reinterpret_cast<PrivateLinkAnimationHeader*>(idle) && fittedIdle->common.frameCount == 89);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, alternateIdle, 88, PLAYER_LIMB_MAX, morph) == fittedIdle);
  char leftStop[] = "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_walk_endL_free";
  char rightStop[] = "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_walk_endR_free";
  const auto summerStop = LinkLocomotion::SeasonalClipPath(summer, true, "FreeStopL3DS");
  archives->files[summerStop] = std::make_shared<SOH::PlayerAnimation>(11 * words, 9);
  ++archives->revision;
  auto* fittedStop = static_cast<PrivateLinkAnimationHeader*>(
      LinkLocomotion_SelectSeasonalFrame(&play, leftStop, 10, PLAYER_LIMB_MAX, joints));
  assert(fittedStop != reinterpret_cast<PrivateLinkAnimationHeader*>(leftStop) && fittedStop->common.frameCount == 11);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, leftStop, 11, PLAYER_LIMB_MAX, joints) == leftStop);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, rightStop, 0, PLAYER_LIMB_MAX, joints) == rightStop);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 89, PLAYER_LIMB_MAX, joints) == idle);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, -1, PLAYER_LIMB_MAX, joints) == idle);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, unrelated) == idle);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, sword, 0, PLAYER_LIMB_MAX, joints) == sword);
  Age(false);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints) == idle);
  const char childSummer[] = "__OTR__objects/seasonal_outfits/din/child/summer/gLinkChildSkel";
  const auto childSummerIdle = LinkLocomotion::SeasonalClipPath(childSummer, false, "FreeIdle3DS");
  assert(childSummerIdle == "objects/seasonal_outfits/din/child/summer/Animations/FreeIdle3DS");
  activeOutfit = childSummer;
  archives->files[childSummerIdle] = std::make_shared<SOH::PlayerAnimation>(89 * words, 8);
  ++archives->revision;
  auto* fittedChildIdle = LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints);
  assert(fittedChildIdle != idle && fittedChildIdle != fittedIdle);
  activeOutfit = childSpring;
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints) == idle);
  archives->files[springIdle] = std::make_shared<SOH::PlayerAnimation>(89 * words, 10);
  ++archives->revision;
  auto* fittedSpringIdle = LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints);
  assert(fittedSpringIdle != idle && fittedSpringIdle != fittedChildIdle);
  char heldRun[] = "__OTR__objects/gameplay_keep/gPlayerAnim_link_fighter_run_long";
  char heldAttack[] = "__OTR__objects/gameplay_keep/gPlayerAnim_link_fighter_Lpower_long";
  const auto springHeld = LinkLocomotion::SeasonalClipPath(childSpring, false, "HeldRun");
  const auto springHeldWalk = LinkLocomotion::SeasonalClipPath(childSpring, false, "HeldWalk");
  archives->files[springHeld] = std::make_shared<SOH::PlayerAnimation>(20 * words, 11);
  ++archives->revision;
  assert(LinkLocomotion_SelectSeasonalFrame(&play, heldRun, 1, PLAYER_LIMB_MAX, joints) == heldRun);
  player.itemAction = PLAYER_IA_DEKU_STICK;
  player.heldItemAction = PLAYER_IA_DEKU_STICK;
  player.modelAnimType = PLAYER_ANIMTYPE_3;
  assert(!LinkLocomotion_UsesFittedHeldCycles(&play, &player));
  archives->files[springHeldWalk] = std::make_shared<SOH::PlayerAnimation>(29 * words, 12);
  ++archives->revision;
  assert(LinkLocomotion_UsesFittedHeldCycles(&play, &player));
  assert(!LinkLocomotion_UsesFittedHeldCycles(&play, &other));
  assert(!LinkLocomotion_UsesFittedHeldCycles(nullptr, &player));
  auto* fittedHeld = LinkLocomotion_SelectSeasonalFrame(&play, heldRun, 19, PLAYER_LIMB_MAX, joints);
  assert(fittedHeld != heldRun);
#ifdef ZELDA_TEST_MM
  const void* locomotionBlend = reinterpret_cast<const void*>(ALIGN16(reinterpret_cast<uintptr_t>(player.blendTableBuffer)));
#else
  const void* locomotionBlend = reinterpret_cast<const void*>(ALIGN16(reinterpret_cast<uintptr_t>(player.blendTable)));
#endif
  assert(LinkLocomotion_SelectSeasonalFrame(&play, heldRun, 1, PLAYER_LIMB_MAX, locomotionBlend) == fittedHeld);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, heldRun, 20, PLAYER_LIMB_MAX, locomotionBlend) == heldRun);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, heldRun, 1, PLAYER_LIMB_MAX, unrelated) == heldRun);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 1, PLAYER_LIMB_MAX, joints) == idle);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, heldAttack, 1, PLAYER_LIMB_MAX, joints) == heldAttack);
  player.meleeWeaponState = 1;
  assert(LinkLocomotion_SelectSeasonalFrame(&play, heldRun, 1, PLAYER_LIMB_MAX, joints) == heldRun);
  assert(!LinkLocomotion_UsesFittedHeldCycles(&play, &player));
  player.meleeWeaponState = 0;
  activeOutfit = nullptr;
  assert(LinkLocomotion_SelectSeasonalFrame(&play, heldRun, 1, PLAYER_LIMB_MAX, joints) == heldRun);
  assert(!LinkLocomotion_UsesFittedHeldCycles(&play, &player));
  player.modelAnimType = 0;
  player.itemAction = PLAYER_IA_NONE;
  player.heldItemAction = PLAYER_IA_NONE;
  Age(true);
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints) == idle);
  activeOutfit = winter;
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints) == idle);
  archives->files[winterIdle] = std::make_shared<SOH::PlayerAnimation>(89 * words, 7);
  ++archives->revision;
  auto* fittedWinter = LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints);
  assert(fittedWinter != idle && fittedWinter != fittedIdle);
  player.stateFlags1 |= PLAYER_STATE1_CARRYING_ACTOR;
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints) == idle);
  player.stateFlags1 &= ~PLAYER_STATE1_CARRYING_ACTOR;
  activeOutfit = nullptr;
  assert(LinkLocomotion_SelectSeasonalFrame(&play, idle, 0, PLAYER_LIMB_MAX, joints) == idle);
  // The normal run supplies the lower body and upper pivot at the weapon clip's phase.
  // Held arms, motion translation and expression remain in the weapon pose.
  auto checkStride = [&](void* clip, int frame, s16 expected, bool changed = true) {
    for (auto& joint : joints) joint = {99, 99, 99};
    LinkLocomotion_CopyArmedStride(&play, clip, frame, PLAYER_LIMB_MAX, joints);
    for (int i = 0; i <= PLAYER_LIMB_MAX; ++i) {
      const s16 value = changed && i >= PLAYER_LIMB_ROOT && i <= kLinkLocomotionUpperPivot ? expected : 99;
      assert(joints[i].x == value && joints[i].y == value && joints[i].z == value);
    }
  };
  player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
  player.modelAnimType = PLAYER_ANIMTYPE_1;
  player.itemAction = player.heldItemAction = PLAYER_IA_SWORD_KOKIRI;
  std::fill_n(stockRunFrames.begin() + 7 * words, words, 42);
  checkStride(sword, 7, 42);
  checkStride(sword, 20, 0, false);
  checkStride(run, 7, 0, false);
  checkStride(heldAttack, 7, 0, false);
  for (bool adult : {false, true}) {
    Age(adult);
    for (const auto* season : {"spring", "summer", "autumn", "winter"}) {
      std::string path = std::string("__OTR__objects/seasonal_outfits/din/") + (adult ? "adult/" : "child/") +
                         season + (adult ? "/gLinkAdultSkel" : "/gLinkChildSkel");
      activeOutfit = path.c_str();
      const auto gait = LinkLocomotion::ClipPath(adult, true, activeOutfit);
      auto resource = std::make_shared<SOH::PlayerAnimation>(20 * words, 0);
      std::fill_n(resource->data.begin() + 7 * words, words, 63);
      archives->files[gait] = resource;
      ++archives->revision;
      checkStride(sword, 7, 63);
      player.modelAnimType = PLAYER_ANIMTYPE_3;
      checkStride(heldRun, 7, 63);
      player.modelAnimType = PLAYER_ANIMTYPE_1;
      archives->files.erase(gait);
      ++archives->revision;
      checkStride(sword, 7, 42);
      activeOutfit = nullptr;
    }
  }
  Age(false);
  activeOutfit = childSpring;
  player.modelAnimType = PLAYER_ANIMTYPE_3;
  const auto heldIdlePath = LinkLocomotion::SeasonalClipPath(childSpring, false, "HeldIdle");
  archives->files[heldIdlePath] = std::make_shared<SOH::PlayerAnimation>(89 * words, 17);
  const auto freePath = LinkLocomotion::ClipPath(false, true, childSpring);
  archives->files[freePath] = std::make_shared<SOH::PlayerAnimation>(20 * words, 73);
  ++archives->revision;
  for (const int item : {int(PLAYER_IA_DEKU_STICK), int(PLAYER_IA_ROD_FIRE), int(PLAYER_IA_ROD_ICE),
                         int(PLAYER_IA_ROD_LIGHT)}) {
    player.itemAction = player.heldItemAction = item;
    assert(ZeldaRun_UsesDinGrip(&player));
    for (const int f : {0, 7, 19}) {
      for (auto& joint : joints) joint = {99, 99, 99};
      LinkLocomotion_CopyArmedStride(&play, heldRun, f, PLAYER_LIMB_MAX, joints);
      assert(joints[PLAYER_LIMB_HEAD].x == 73 && joints[PLAYER_LIMB_HEAD].z == 73);
      for (int j = 14; j <= 19; ++j)
        assert(joints[j].x == 17 && joints[j].y == 17 && joints[j].z == 17);
    }
  }
  archives->files.erase(heldIdlePath);
  archives->files.erase(freePath);
  ++archives->revision;
  activeOutfit = nullptr;
  player.itemAction = player.heldItemAction = PLAYER_IA_SWORD_KOKIRI;
  player.modelAnimType = PLAYER_ANIMTYPE_1;
  std::puts("PASS seasonal stick/rod stable grip and same-phase head, unmatched rig fallback");
  player.meleeWeaponState = 1;
  checkStride(sword, 7, 0, false);
  player.meleeWeaponState = 0;
  player.actor.bgCheckFlags = BGCHECKFLAG_GROUND | BGCHECKFLAG_WATER;
  checkStride(sword, 7, 0, false);
  player.actor.bgCheckFlags = 0;
  checkStride(sword, 7, 0, false);
  player.itemAction = player.heldItemAction = PLAYER_IA_NONE;
  // The game can keep a stock animation skeleton while drawing Din.
  // Exercise the real local rig lookups and all three animation destinations.
  {
    void *limbs[21]{};
    LodLimb arm[6]{};
    for (int j = 0; j < 6; ++j)
      limbs[13 + j] = &arm[j];
    overlay.sh.segment = limbs;
    overlay.sh.limbCount = 21;
    player.modelAnimType = PLAYER_ANIMTYPE_3;
#ifdef ZELDA_TEST_MM
    player.itemAction = player.heldItemAction = PLAYER_IA_SWORD_TWO_HANDED;
    sReady = true;
#else
    player.itemAction = player.heldItemAction = PLAYER_IA_SWORD_BIGGORON;
#endif
    const char *cycles[] = {"wait_long", "walk_long", "run_long",
                            "walk_endL_long", "walk_endR_long"};
    int frames[] = {89, 29, 20, 11, 11};
    int start[] = {0, 1, 30, 50, 61};
    auto *blend = static_cast<Vec3s *>(const_cast<void *>(locomotionBlend));
    for (size_t rig = 0; rig < std::size(sDinTwoHandRigs); ++rig) {
      const auto &spec = sDinTwoHandRigs[rig];
      Age(spec.adult);
      for (int j = 0; j < 6; ++j)
        std::memcpy(&arm[j].jointPos, spec.joints[j], sizeof(Vec3s));
      activeOutfit = rig < 2 ? nullptr : spec.adult ? summer : childSpring;
      player.skelAnime.skeleton = rig < 2 ? limbs : nullptr;
#ifdef ZELDA_TEST_MM
      sIsForm = sIsSeasonalRig = rig >= 2;
      sIsChildRig = !spec.adult;
      if (spec.adult)
        player.skelAnime.skeleton = nullptr;
#endif
      assert(ZeldaRun_UsesDinGrip(&player));
      for (int c = 0; c < 5; ++c) {
        std::string path =
            (rig == 1 && c < 3
                 ? "__OTR__objects/object_link_boy/AdultDinV6/SwordContact/"
                 : "__OTR__objects/gameplay_keep/gPlayerAnim_link_fighter_") +
            std::string(cycles[c]);
        for (int f = 0; f < frames[c]; ++f) {
          for (auto *dest : {joints, morph, blend}) {
            std::memset(dest, 0, sizeof(Vec3s) * PLAYER_LIMB_MAX);
            LinkLocomotion_CopyArmedStride(&play, path.data(), f,
                                           PLAYER_LIMB_MAX, dest);
            const auto &expected =
                DinSwordArms::sDinSwordArms[rig][start[c] + (c ? f : 0)];
            assert(!std::memcmp(dest + 14, expected, sizeof(expected)));
            assert(dest[0].x == 0 && dest[13].z == 0 && dest[20].x == 0 &&
                   dest[21].z == 0);
          }
        }
        assert(DinSwordArms::Sample(LinkLocomotion::CanonicalPath(path),
                                    frames[c]) == -1);
      }
      player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
      // Exercise mounted Alt Assets, malformed clips and the stock leg
      // fallback with the real two-handed sword, including the wrap.
      const auto gait =
          LinkLocomotion::ClipPath(spec.adult, true, activeOutfit);
      const auto *upright = rig == 1 ? DinSwordArms::kAdultRunPivot
                                     : DinSwordArms::kOutfitRunPivot;
      manager->alt = true;
      archives->files.erase(gait);
      for (int mode = 0; mode < 3; ++mode) {
        auto resource = std::make_shared<SOH::PlayerAnimation>(
            20 * words - (mode == 1), 73);
        if (mode == 2)
          archives->files.erase("alt/" + gait);
        else
          archives->files["alt/" + gait] = resource;
        ++archives->revision;
        char standalone[] =
            "__OTR__objects/object_link_boy/AdultDinV6/SwordContact/run_long";
        for (int f = 0; f < 20; ++f) {
          for (auto *dest : {joints, morph, blend}) {
            LinkLocomotion_CopyArmedStride(&play,
                                           rig == 1 ? standalone : heldRun, f,
                                           PLAYER_LIMB_MAX, dest);
            const auto &pivot = dest[kLinkLocomotionUpperPivot];
            if (mode == 0) {
              assert(pivot.x == 73 && pivot.y == 73 && pivot.z == 73);
            } else {
              assert(!std::memcmp(&pivot, &upright[f], sizeof(Vec3s)));
              assert(pivot.y > -1900 && pivot.y < -500);
              assert(dest[PLAYER_LIMB_ROOT].x == (f == 7 ? 42 : 0));
            }
            assert(!std::memcmp(dest + 14,
                                DinSwordArms::sDinSwordArms[rig][30 + f],
                                6 * sizeof(Vec3s)));
          }
        }
      }
      manager->alt = false;
      ++arm[0].jointPos.x;
      checkStride(heldRun, 7, 42);
      --arm[0].jointPos.x;
      player.actor.bgCheckFlags = 0;
      auto unchanged = [&](char *name, Vec3s *dst) {
        std::memset(dst, 0, sizeof(Vec3s) * PLAYER_LIMB_MAX);
        LinkLocomotion_CopyArmedStride(&play, name, 3, PLAYER_LIMB_MAX, dst);
        assert(dst[14].x == 0 && dst[18].z == 0);
      };
      unchanged(heldAttack, joints);
      unchanged(heldRun, unrelated);
      player.meleeWeaponState = 1;
      unchanged(heldRun, joints);
      player.meleeWeaponState = 0;
      ++arm[0].jointPos.x;
      unchanged(heldRun, joints);
    }
    activeOutfit = nullptr;
    player.skelAnime.skeleton = nullptr;
    player.itemAction = player.heldItemAction = PLAYER_IA_NONE;
    std::puts("PASS native sword frames, standalone and seasonal rigs, "
              "live/morph/blend, attack and foreign rig exclusions");
  }
  player.modelAnimType = 0;
  assert(ZeldaRun_Select(&player, run) == run);
  enabled = true;
  auto *selected =
      static_cast<LinkAnimationHeader *>(ZeldaRun_Select(&player, run));
  assert(selected != reinterpret_cast<LinkAnimationHeader *>(run));
  assert(selected->common.frameCount ==
         20); // caller sees new range before native helpers
#ifdef ZELDA_TEST_MM
  auto *motion = static_cast<s16 *>(selected->segmentVoid);
#else
  auto *motion = static_cast<s16 *>(selected->segment);
#endif
  constexpr int frameBytes = 3 * PLAYER_LIMB_MAX * sizeof(s16) + sizeof(s16);
  assert(std::memcmp(motion, reinterpret_cast<char *>(motion) + 19 * frameBytes,
                     frameBytes) == 0);
  assert(std::memcmp(motion, reinterpret_cast<char *>(motion) + 9 * frameBytes,
                     frameBytes) != 0);
  char altRun[] = "__OTR__alt/objects/gameplay_keep/gPlayerAnim_link_normal_run_free";
  assert(ZeldaRun_Select(&player, altRun) == selected);
  for (bool adult : {false, true}) {
    Age(adult);
    for (int a : {ZeldaRun::Child, ZeldaRun::Adult, ZeldaRun::Both}) {
      ages = a;
      assert((ZeldaRun_Select(&player, run) != run) ==
             ZeldaRun::AgeAllowed(a, adult));
    }
  }
  ages = ZeldaRun::Both;
  Age(true);
  assert(ZeldaRun_Select(&player, walk) == walk &&
         ZeldaRun_Select(&player, sword) == sword);
  assert(ZeldaRun_Select(&other, run) == run &&
         ZeldaRun_Select(nullptr, run) == run);
  wolf = true;
#ifndef ZELDA_TEST_MM
  transformed = true;
#endif
  assert(ZeldaRun_Select(&player, run) == run);
#ifndef ZELDA_TEST_MM
  // OoT's form state has returned to human. The custom slot still remembers Wolf.
  transformed = false;
  assert(ZeldaRun_Select(&player, run) == selected);
#endif
  wolf = false;
  assert(ZeldaRun_Select(&player, run) == selected);
  mario = true;
  assert(ZeldaRun_Select(&player, run) == run);
  mario = false;
#ifdef ZELDA_TEST_MM
  player.transformation = PLAYER_FORM_GORON;
  assert(ZeldaRun_Select(&player, run) == run);
  player.transformation = PLAYER_FORM_HUMAN;
  form = CUSTOM_FORM_GERUDO;
  assert(ZeldaRun_Select(&player, run) == run);
  form = CUSTOM_FORM_NONE;
#else
  transformed = true;
  assert(ZeldaRun_Select(&player, run) == run);
  transformed = false;
#endif
  ages = 99;
  assert(ZeldaRun_Select(&player, run) == run);
  ages = ZeldaRun::Both;
  player.skelAnime.limbCount++;
  assert(ZeldaRun_Select(&player, run) == run);
  player.skelAnime.limbCount--;
  assert(ZeldaRun_Select(&player, run) == selected);
  enabled = false;
  assert(ZeldaRun_Select(&player, run) == run);
  assert(ages == ZeldaRun::Both); // Off does not erase preference
  // Cosmetic Gerudo uses her accepted free gait independently of the Zelda Run toggle.
  gerudoAsset = true;
#ifdef ZELDA_TEST_MM
  form = CUSTOM_FORM_GERUDO;
#else
  forcedForm = "gerudo";
#endif
  assert(ZeldaRun_Select(&player, run) == &gerudoRun);
  assert(ZeldaRun_Select(&other, run) == run);
  assert(ZeldaRun_Select(&player, sword) == sword);
  gerudoFighter = true;
  assert(ZeldaRun_Select(&player, run) == run);
  gerudoFighter = false;
  player.meleeWeaponState = 1;
  assert(ZeldaRun_Select(&player, run) == run);
  player.meleeWeaponState = 0;
  gerudoAsset = false;
  assert(ZeldaRun_Select(&player, run) == run);
  puts("PASS Zelda run: native ages/forms, original fallback, exact clip "
       "filter, 20-frame header, built-in clip and Alt path");
}
