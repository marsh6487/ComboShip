#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include "global.h"
#include <fast/resource/type/DisplayList.h>
#ifdef PLAYER_SKIN_MM
#include "2s2h/resource/type/PlayerAnimation.h"
#else
#include "soh/resource/type/PlayerAnimation.h"
#endif

namespace Ship {
IResource::IResource(std::shared_ptr<ResourceInitData>) {}
IResource::~IResource() = default;
}
namespace SOH {
int16_t* PlayerAnimation::GetPointer() { return limbRotData.data(); }
size_t PlayerAnimation::GetPointerSize() { return limbRotData.size() * sizeof(int16_t); }
}
namespace Fast {
DisplayList::DisplayList() : Resource(nullptr) {}
DisplayList::~DisplayList() = default;
Gfx* DisplayList::GetPointer() { return Instructions.data(); }
size_t DisplayList::GetPointerSize() { return Instructions.size() * sizeof(Gfx); }
}

static std::map<std::string, std::shared_ptr<Ship::IResource>> resources;
static bool hostEligible = true, alt = false;
static const char* active;
static const char* routed;
static void** loadedSkeleton;
static Gfx openLeft[1], openRight[1];
static s32 loads;
PlayState* gPlayState;
static bool PlayerFlexSkin_SeasonalIdleHostEligible(const Player&) { return hostEligible; }
extern "C" const char* PakLoader_GetSeasonalSkeletonPath(void) { return active; }
extern "C" const char* PakLoader_GetSkinSkeletonPath(void** skeleton) {
    return skeleton == loadedSkeleton ? routed : nullptr;
}
extern "C" Gfx* PakLoader_GetSeasonalOpenHand(u8 left) { return left ? openLeft : openRight; }
extern "C" int ResourceMgr_OTRSigCheck(char* name) { return std::strncmp(name, "__OTR__", 7) == 0; }
static std::shared_ptr<Ship::IResource> PlayerFlexSkin_Load(const std::string& path) {
    ++loads;
    if (alt && resources.contains("alt/" + path))
        return resources.at("alt/" + path);
    return resources.contains(path) ? resources.at(path) : nullptr;
}
#include "combo/actors/SeasonalIdleBridge.inc"

int main() {
    PlayState play{};
    Player local{}, remote{};
    gPlayState = &play;
#ifdef PLAYER_SKIN_MM
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &local.actor;
#else
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &local.actor;
#endif
    constexpr auto adult = "__OTR__objects/seasonal_outfits/din/adult/autumn/gLinkAdultSkel";
    constexpr auto young = "__OTR__objects/seasonal_outfits/din/child/autumn/gLinkChildSkel";
    constexpr auto spring = "__OTR__objects/seasonal_outfits/din/adult/spring/gLinkAdultSkel";
    constexpr auto summer = "__OTR__objects/seasonal_outfits/din/adult/summer/gLinkAdultSkel";
    constexpr auto invalid = "__OTR__objects/seasonal_outfits/din/adult/winter/gLinkChildSkel";
    constexpr auto freeIdle = "__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_wait_free";
    const std::string adultRoot = "objects/seasonal_outfits/din/adult/autumn";
    const std::string youngRoot = "objects/seasonal_outfits/din/child/autumn";
    auto payload = std::make_shared<SOH::PlayerAnimation>();
    payload->limbRotData.resize(89 * 67);
    payload->limbRotData[42] = 111;
    payload->limbRotData[44] = 222;
    payload->limbRotData[59] = -333;
    payload->limbRotData[44 * 67 + 42] = 444; // native frame 36 of 72
    payload->limbRotData[88 * 67 + 42] = 555;
    resources[adultRoot + "/Animations/FreeIdleArms"] = payload;
    resources[youngRoot + "/Animations/FreeIdleArms"] = payload;
    auto mesh = std::make_shared<Fast::DisplayList>();
    auto weighted = std::make_shared<Fast::DisplayList>();
    auto altMesh = std::make_shared<Fast::DisplayList>();
    mesh->Instructions.resize(1);
    weighted->Instructions.resize(1);
    altMesh->Instructions.resize(1);
    resources[adultRoot + "/IdleHands/Limb15"] = mesh;
    resources["alt/" + adultRoot + "/IdleHands/Limb15"] = altMesh;
    resources[adultRoot + "/gLinkAdultSkel/Skin/IdleHands/Limb15"] = weighted;
    // Missing rigid hand on the right cannot opt into weighted drawing.
    resources[adultRoot + "/gLinkAdultSkel/Skin/IdleHands/Limb18"] = weighted;

    void* skeleton[21]{}, *other[21]{};
    loadedSkeleton = skeleton;
    Vec3s joints[22]{}, pauseJoints[22]{};
    active = routed = adult;
    auto& anim = local.skelAnime;
    anim.jointTable = joints;
    anim.limbCount = PLAYER_LIMB_MAX;
    anim.animLength = 89.f;
    anim.animation = const_cast<char*>(freeIdle);
    local.leftHandType = PLAYER_MODELTYPE_LH_OPEN;
    local.rightHandType = PLAYER_MODELTYPE_RH_OPEN;
    auto resolve = [&](const void* actor = nullptr, void** rig = nullptr, Vec3s* table = nullptr) {
        SeasonalIdleDraw data{};
        PlayerFlexSkin_LoadSeasonalIdle(&play, actor ? actor : &local.actor, rig ? rig : skeleton,
                                        table ? table : joints, &data);
        return data;
    };
    auto pass = resolve();
    assert(pass.active && pass.rotations[0].x == 111 && pass.rotations[0].z == 222 && pass.rotations[5].z == -333);
    assert(pass.rigid[0] == mesh->GetPointer() && pass.weighted[0] == weighted->GetPointer() && !pass.weighted[1]);
    assert(pass.ordinary[0][2] == openLeft);
    alt = true;
    assert(resolve().rigid[0] == altMesh->GetPointer());
    alt = false;
    anim.curFrame = 88.f;
    assert(resolve().rotations[0].x == 555);
    anim.curFrame = 36.f;
    anim.animLength = 72.f;
    assert(resolve().rotations[0].x == 444);
    active = routed = young;
    assert(resolve().active && resolve().rigid[0] == nullptr);
    anim.curFrame = 0.f;
    for (bool isAdult : { false, true }) {
        for (const int season : { 1, 3 }) {
            const std::string route = SeasonalOutfits::Skeleton("din_v6", isAdult, season);
            const std::string root = route.substr(7, route.rfind('/') - 7);
            active = routed = route.c_str();
            auto motion = std::make_shared<SOH::PlayerAnimation>(*payload);
            motion->limbRotData[42] = (isAdult ? 80 : 40) + season;
            resources[root + "/Animations/FreeIdleArms"] = motion;
            resources[root + "/IdleHands/Limb15"] = mesh;
            const auto fitted = resolve();
            assert(fitted.active && fitted.rotations[0].x == (isAdult ? 80 : 40) + season);
            assert(fitted.rigid[0] == (isAdult ? mesh->GetPointer() : nullptr));
        }
    }
    active = routed = spring;
    assert(!resolve().active); // Existing outfits without authored motion keep the stock idle.
    active = routed = adult;

    const auto prior = loads;
    assert(!resolve(&remote.actor).active);
    assert(!resolve(nullptr, other).active);
    assert(!resolve(nullptr, nullptr, pauseJoints).active);
    active = nullptr;
    assert(!resolve().active);
    active = routed = invalid;
    assert(!resolve().active);
    active = routed = adult;
    local.rightHandType = PLAYER_MODELTYPE_RH_CLOSED;
    assert(!resolve().active);
    local.rightHandType = PLAYER_MODELTYPE_RH_OPEN;
    local.itemAction = -1;
    assert(!resolve().active);
    local.itemAction = PLAYER_IA_NONE;
    local.heldItemAction = -1;
    assert(!resolve().active);
    local.heldItemAction = PLAYER_IA_NONE;
    local.stateFlags1 = PLAYER_STATE1_CARRYING_ACTOR;
    assert(!resolve().active);
    local.stateFlags1 = 0;
    local.csAction = 1;
    assert(!resolve().active);
    local.csAction = PLAYER_CSACTION_NONE;
    local.getItemId = 1;
    assert(!resolve().active);
    local.getItemId = GI_NONE;
    hostEligible = false;
    assert(!resolve().active);
    hostEligible = true;
    anim.animation = const_cast<char*>("__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_run_free");
#ifdef PLAYER_SKIN_MM
    local.actor.speed = 6.0f;
#else
    local.actor.speedXZ = 6.0f;
#endif
    local.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    anim.morphWeight = 0.5f;
    assert(resolve().keepAuthoredRunHands);
    assert(!resolve().active);
    local.actor.bgCheckFlags = 0;
    assert(!resolve().keepAuthoredRunHands);
    local.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    active = routed = young;
    assert(!resolve().keepAuthoredRunHands);
    active = routed = adult;
    local.heldItemAction = -1;
    assert(!resolve().keepAuthoredRunHands);
    local.heldItemAction = PLAYER_IA_NONE;
    local.actor.bgCheckFlags = 0;
#ifdef PLAYER_SKIN_MM
    local.actor.speed = 0.f;
#else
    local.actor.speedXZ = 0.f;
#endif
    anim.morphWeight = 0.f;
    anim.animation = const_cast<char*>("__OTR__objects/gameplay_keep/gPlayerAnim_link_normal_walk_free");
    assert(!resolve().active);
    anim.animation = const_cast<char*>(freeIdle);
    anim.morphWeight = .25f;
    assert(!resolve().active);
    anim.morphWeight = 0.f;
    anim.curFrame = std::numeric_limits<float>::quiet_NaN();
    assert(!resolve().active);
    anim.curFrame = 0.f;
    assert(loads == prior); // gates are evaluated before any optional loading
    payload->limbRotData.pop_back();
    assert(!resolve().active);
    resources[adultRoot + "/Animations/FreeIdleArms"] = mesh;
    assert(!resolve().active);

    // The loaded open hand must still be recognized without the optional
    // idle payload, including in the early morph and the native stretch.
    for (const char* route : { adult, summer }) {
        active = routed = route;
        for (const char* animation : { freeIdle, "__OTR__objects/gameplay_keep/gPlayerAnim_link_waitF_typeD_20f" }) {
            anim.animation = const_cast<char*>(animation);
            anim.morphWeight = .5f;
            const auto data = resolve();
            assert(!data.active && !data.rigid[0] && !data.rigid[1]);
            assert(data.ordinary[0][2] == openLeft && data.ordinary[1][2] == openRight);
        }
        assert(!resolve(&remote.actor).ordinary[0][2]);
        local.heldItemAction = -1;
        assert(!resolve().ordinary[0][2]);
        local.heldItemAction = PLAYER_IA_NONE;
    }
    active = routed = spring;
    assert(!resolve().ordinary[0][2]);

    // Adult Summer ships the mounted open hands without legacy idle-arm assets.
    const std::string summerRoot = "objects/seasonal_outfits/din/adult/summer";
    resources.erase(summerRoot + "/Animations/FreeIdleArms");
    resources.erase(summerRoot + "/IdleHands/Limb15");
    resources.erase(summerRoot + "/IdleHands/Limb18");
    resources[summerRoot + "/gLinkAdultLeftHandNearDL"] = mesh;
    resources["alt/" + summerRoot + "/gLinkAdultLeftHandNearDL"] = altMesh;
    resources[summerRoot + "/gLinkAdultRightHandNearDL"] = weighted;
    resources[summerRoot + "/gLinkAdultLeftHandFarDL"] = weighted;
    resources[summerRoot + "/gLinkAdultRightHandFarDL"] = mesh;
    active = routed = summer;
    anim.animation = const_cast<char*>(freeIdle);
    anim.morphWeight = 0.f;
    auto cuffs = resolve();
    assert(!cuffs.active && !cuffs.rigid[0] && !cuffs.rigid[1]);
    assert(cuffs.ordinary[0][0] == mesh->GetPointer() && cuffs.ordinary[0][1] == weighted->GetPointer());
    assert(cuffs.ordinary[1][0] == weighted->GetPointer() && cuffs.ordinary[1][1] == mesh->GetPointer());

    alt = true;
    anim.animation = const_cast<char*>("__OTR__objects/gameplay_keep/gPlayerAnim_link_waitF_typeD_20f");
    anim.morphWeight = .5f;
    local.getItemId = 1;
    cuffs = resolve();
    assert(cuffs.ordinary[0][0] == altMesh->GetPointer() && cuffs.ordinary[1][0] == weighted->GetPointer());
    assert(!cuffs.active && !cuffs.keepAuthoredRunHands && !cuffs.ordinary[0][2] && !cuffs.ordinary[1][2]);
    assert(!resolve(&remote.actor).ordinary[0][0]);
    assert(!resolve(nullptr, other).ordinary[0][0]);
    assert(!resolve(nullptr, nullptr, pauseJoints).ordinary[0][0]);
    std::puts("PASS seasonal idle resolver: authored routes, phase, Alt Assets, missing/invalid payload, exact rig, local/gear gates");
}
