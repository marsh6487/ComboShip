#include <cassert>
#include <cmath>
#include <cstdio>
#include <memory>
#include <fast/lus_gbi.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
#include "global.h"
#include "combo/emotes/EmoteBridge.h"
#ifdef PLAYER_SKIN_MM
#include "2s2h/resource/type/Array.h"
#else
#include "soh/resource/type/Array.h"
#endif

namespace Ship {
IResource::IResource(std::shared_ptr<ResourceInitData>) {}
IResource::~IResource() = default;
} // namespace Ship
namespace SOH {
void* Array::GetPointer() { return nullptr; }
size_t Array::GetPointerSize() { return 0; }
} // namespace SOH

static ComboEmotePoseGrounding groundPose;
static bool PlayerFlexSkin_SeasonalIdleHostEligible(const Player&) { return true; }
static std::shared_ptr<Ship::IResource> PlayerFlexSkin_Load(const std::string&) { return {}; }
extern "C" const char* PakLoader_GetSeasonalSkeletonPath(void);
extern "C" const char* PakLoader_GetSkinSkeletonPath(void**);
extern "C" ComboEmotePoseGrounding ComboEmotes_GroundPose() { return groundPose; }
extern "C" int ResourceMgr_OTRSigCheck(char* name) { return std::string_view(name).starts_with("__OTR__"); }
extern "C" f32 Math_SinS(s16 value) { return std::sin(value * (3.14159265f / 32768.f)); }
extern "C" f32 Math_CosS(s16 value) { return std::cos(value * (3.14159265f / 32768.f)); }

#include "combo/actors/SeasonalRootBridge.inc"

int main() {
    PlayState play{};
    Player player{};
#ifdef PLAYER_SKIN_MM
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
#else
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &player.actor;
#endif
    LodLimb limb{};
    void* skeleton[9];
    std::fill(std::begin(skeleton), std::end(skeleton), &limb);
    Vec3s joints[22]{};
    player.skelAnime.limbCount = PLAYER_LIMB_MAX;
    player.skelAnime.jointTable = joints;
    player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    auto setAnimation = [&player](const char* path) { player.skelAnime.animation = const_cast<char*>(path); };
    auto offset = [&](float nativeY) {
        const Vec3f pos{ 0.f, nativeY, 0.f };
        return PlayerFlexSkin_SeasonalGroundOffset(&play, skeleton, joints, &pos);
    };
    constexpr auto idle = "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_wait_free";
    constexpr auto stretch = "__OTR__objects/gameplay_keep/gPlayerAnim_link_waitF_typeD_20f";
    constexpr auto heat = "__OTR__objects/gameplay_keep/gPlayerAnim_link_wait_heat2_20f";
    constexpr auto look = "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_waitF_typeA_20f";
    constexpr auto run = "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_run_free";
    constexpr auto held = "__OTR__objects/gameplay_keep/gPlayerAnim_link_fighter_wait_long";
    seasonalRootCache.route = "__OTR__objects/seasonal_outfits/din/child/autumn/gLinkChildSkel";
    seasonalRootCache.solePoints = { { 5, 4, 0, {}, {} } };

    setAnimation(idle);
    assert(offset(100.f) == 0.f);
    setAnimation(stretch);
    assert(offset(185.f) == -183.5f);
    setAnimation(idle);
    player.skelAnime.morphWeight = .75f;
    assert(offset(2.f) == -.5f); // ground is crossed before the transition completes
    ++play.gameplayFrames;
    player.skelAnime.morphWeight = .25f;
    assert(offset(-31.f) == 32.5f);
    player.skelAnime.morphWeight = 0.f;
    ++play.gameplayFrames;
    assert(offset(13.5f) == -12.f);
    assert(offset(13.5f) == -12.f); // repeated draw in the same update
    play.gameplayFrames += 3;
    assert(offset(13.5f) == -6.f);
    play.gameplayFrames += 3;
    assert(offset(13.5f) == 0.f);
    ++play.gameplayFrames;
    assert(offset(13.5f) == 0.f);

    setAnimation(heat);
    assert(offset(60.f) == -58.5f);
    setAnimation(held);
    player.skelAnime.morphWeight = .5f;
    assert(offset(12.f) == -10.5f);
    player.actor.bgCheckFlags = 0;
    assert(offset(12.f) == 0.f);
    player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    assert(offset(12.f) == 0.f);
    setAnimation(look);
    assert(offset(25.f) == -23.5f);
    groundPose = COMBO_EMOTE_AIR_POSE;
    assert(offset(25.f) == 0.f);
    groundPose = COMBO_EMOTE_NO_POSE;
    setAnimation(idle);
    assert(offset(25.f) == 0.f);
    setAnimation(stretch);
    assert(offset(100.f) == -98.5f);
    setAnimation(run);
    assert(offset(100.f) == 0.f);
    setAnimation(idle);
    assert(offset(100.f) == 0.f);
    setAnimation(stretch);
    player.csAction = 1;
    assert(offset(100.f) == 0.f);
    player.csAction = PLAYER_CSACTION_NONE;

    seasonalRootCache.route = "__OTR__objects/seasonal_outfits/din/adult/autumn/gLinkAdultSkel";
    setAnimation(stretch);
    assert(offset(100.f) == 0.f);
    setAnimation(look);
    assert(offset(100.f) == -98.5f);
    setAnimation(idle);
    assert(offset(2.f) == -.5f);
    assert(offset(100.f) == 0.f);
    std::puts("PASS seasonal root: child fidgets, contact through the morph, smooth release, and airborne, motion, cutscene and adult guards");
}
