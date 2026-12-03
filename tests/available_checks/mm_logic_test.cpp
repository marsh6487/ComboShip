#include "Rando/EntranceTrackerDiscovery.h"
#include "Rando/Logic/Logic.h"
#include "combo/rando/CrossDungeonRuntime.h"
#include "combo/rando/SoloEntranceMmRuntime.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>

using namespace Rando::Logic;
using namespace ComboRando::CrossDungeon;

extern "C" {
SaveContext gSaveContext{};
int gComboGameMode = COMBO_GAME_MM;
int Combo_MM_CrossDungeonEntranceFromRegion(int index, int) {
    return index;
}
s32 Flags_GetRandoInf(s32 flag) {
    return gSaveContext.save.shipSaveInfo.rando.randoInf[flag >> 4] & (1 << (flag & 0xF));
}
}

namespace Rando::SoloEntrances {
int ResolveEntrance(int index, int) {
    return index;
}
} // namespace Rando::SoloEntrances

namespace {

RuntimeState runtime(1);
constexpr int kTownEntry = 0x6700;
constexpr int kShopEntry = 0x6701;
constexpr int kFieldEntry = 0x6702;
constexpr int kFieldExit = 0x6703;
constexpr int kOtherExit = 0x6704;
constexpr int kLaundryEntry = 0x6705;
constexpr int kUnshuffledEntry = 0x6706;

const Dungeon kTownDoor = { "mm:fixture-shop", { 1, kShopEntry }, { 1, kOtherExit }, { 1, kTownEntry } };
const Dungeon kFieldDoor = { "mm:fixture-field", { 1, kFieldEntry }, { 1, kFieldExit }, { 1, kTownEntry } };

void Require(bool pass, const char* description) {
    if (!pass) {
        std::cerr << "FAIL: " << description << '\n';
        std::exit(1);
    }
}

void SetClockFlag(int flag) {
    gSaveContext.save.shipSaveInfo.rando.randoInf[flag >> 4] |= 1 << (flag & 0xF);
}

std::set<RandoCheckId> ReadChecks() {
    auto saved = std::make_unique<SaveContext>(gSaveContext);
    constexpr uint64_t originalTime = 0x3492;
    gCurrentRegionTime = originalTime;
    const auto available = GetAvailableChecks();
    Require(std::memcmp(saved.get(), &gSaveContext, sizeof(SaveContext)) == 0, "query preserves all save bytes");
    Require(gCurrentRegionTime == originalTime, "query restores logic time");
    Require(eventFlagsOverride == nullptr, "query releases scratch events");
    return available;
}

void InitGraph() {
    auto yes = [] { return true; };
    Regions[RR_MAX].exits[kTownEntry] = { -1, yes, "save warp" };
    auto& town = Regions[RR_CLOCK_TOWN_SOUTH];
    town.oneWayEntrances.insert(kTownEntry);
    town.checks[RC_CLOCK_TOWN_SOUTH_CHEST_LOWER] = { yes, "check holds Hookshot" };
    town.checks[RC_CLOCK_TOWN_SOUTH_CHEST_UPPER] = {
        [] { return (gCurrentRegionTime & (TIME_BIT_ONE << TIME_DAY2_AM_06_00)) != 0; }, "day two"
    };
    town.events.push_back({ RE_CLEARED_WOODFALL_TEMPLE, yes });
    town.checks[RC_CLOCK_TOWN_SOUTH_OWL_STATUE] = { [] { return RANDO_EVENTS[RE_CLEARED_WOODFALL_TEMPLE] != 0; },
                                                    "requires clear in source temple" };
    town.exits[kShopEntry] = {
        -1, [] { return gSaveContext.save.saveInfo.inventory.items[SLOT_HOOKSHOT] == ITEM_HOOKSHOT; },
        "requires owned Hookshot"
    };
    town.exits[kUnshuffledEntry] = { -1, yes, "unshuffled door" };
    town.oneWayEntrances.insert(kFieldExit);

    auto& easternTown = Regions[RR_CLOCK_TOWN_EAST];
    easternTown.oneWayEntrances.insert(kUnshuffledEntry);
    easternTown.checks[RC_CLOCK_TOWN_EAST_UPPER_CHEST] = { yes, "unshuffled check" };
    easternTown.checks[RC_CLOCK_TOWN_EAST_HONEY_DARLING_ALL_DAYS] = {
        [] { return RANDO_EVENTS[RE_ACCESS_ZORA_EGG] >= 2; }, "two different events share a counter"
    };

    auto& shop = Regions[RR_CURIOSITY_SHOP_FRONT];
    shop.oneWayEntrances.insert(kShopEntry);
    shop.checks[RC_CURIOSITY_SHOP_SPECIAL_ITEM] = { yes, "vanilla destination check" };

    auto& field = Regions[RR_TERMINA_FIELD];
    field.oneWayEntrances.insert(kFieldEntry);
    field.exits[kFieldExit] = { -1, yes, "separate reverse source" };
    field.checks[RC_TERMINA_FIELD_GROTTO_SCRUB] = { yes, "shuffled destination check" };
    field.events.push_back({ RE_ACCESS_ZORA_EGG, yes });
    field.events.push_back({ RE_ACCESS_ZORA_EGG, yes });

    auto& laundry = Regions[RR_CLOCK_TOWN_LAUNDRY];
    laundry.oneWayEntrances.insert(kLaundryEntry);
    laundry.checks[RC_CLOCK_TOWN_LAUNDRY_GURU_GURU] = { yes, "known reverse destination" };
}

} // namespace

const RuntimeState& Rando::EntranceTracker::GetRuntime(uint64_t& revision) {
    revision = 0;
    return runtime;
}

int main() {
    InitGraph();
    gSaveContext.fileNum = 0;
    gSaveContext.gameMode = GAMEMODE_TITLE_SCREEN;
    gSaveContext.save.shipSaveInfo.saveType = SAVETYPE_RANDO;
    gSaveContext.save.entrance = kTownEntry;
    RANDO_SAVE_OPTIONS[RO_LOGIC] = RO_LOGIC_NO_LOGIC;
    RANDO_SAVE_OPTIONS[RO_CLOCK_SHUFFLE] = true;
    SetClockFlag(RANDO_INF_OBTAINED_CLOCK_DAY_1);
    gSaveContext.save.saveInfo.inventory.items[SLOT_HOOKSHOT] = ITEM_NONE;
    RANDO_SAVE_CHECKS[RC_CLOCK_TOWN_SOUTH_CHEST_LOWER].shuffled = true;
    RANDO_SAVE_CHECKS[RC_CLOCK_TOWN_SOUTH_CHEST_LOWER].randoItemId = RI_HOOKSHOT;
    RANDO_EVENTS[RE_ACCESS_ZORA_EGG] = 99;

    const auto base = ReadChecks();
    Require(base.contains(RC_CLOCK_TOWN_SOUTH_CHEST_LOWER), "dormant save can show check that holds uncollected item");
    Require(base.contains(RC_CLOCK_TOWN_EAST_UPPER_CHEST), "available unshuffled entrance");
    Require(!base.contains(RC_CURIOSITY_SHOP_SPECIAL_ITEM), "uncollected Hookshot never enters logic");
    Require(!base.contains(RC_CLOCK_TOWN_EAST_HONEY_DARLING_ALL_DAYS), "stale saved events never enter logic");
    Require(!base.contains(RC_CLOCK_TOWN_SOUTH_CHEST_UPPER), "unowned day two never enters logic");
    Require(base.contains(RC_CLOCK_TOWN_SOUTH_OWL_STATUE), "vanilla physical boss can unlock its source-temple event");
    SetClockFlag(RANDO_INF_OBTAINED_CLOCK_DAY_2);
    Require(ReadChecks().contains(RC_CLOCK_TOWN_SOUTH_CHEST_UPPER), "newly owned day reaches its check");

    runtime.InstallValidated(nlohmann::json::object(),
                             { { Phase::AfterNative, { 1, kShopEntry }, { 1, kFieldEntry }, kTownDoor.id },
                               { Phase::BeforeNative, { 1, kFieldExit }, { 1, kLaundryEntry }, kFieldDoor.id } },
                             { kTownDoor, kFieldDoor });
    auto& save = gSaveContext.save.shipSaveInfo.rando;
    auto& hookshot = gSaveContext.save.saveInfo.inventory.items[SLOT_HOOKSHOT];
    hookshot = ITEM_HOOKSHOT;
    const auto unknown = ReadChecks();
    Require(!unknown.contains(RC_CURIOSITY_SHOP_SPECIAL_ITEM), "unknown shuffle never falls back to vanilla");
    Require(!unknown.contains(RC_TERMINA_FIELD_GROTTO_SCRUB), "unknown shuffle does not expose destination");

    Rando::EntranceTracker::Discover(save, kShopEntry);
    const auto known = ReadChecks();
    Require(known.contains(RC_TERMINA_FIELD_GROTTO_SCRUB), "discovered shuffle follows the known destination");
    Require(known.contains(RC_CLOCK_TOWN_EAST_HONEY_DARLING_ALL_DAYS), "events open repeat-check predicates");
    Require(!known.contains(RC_CLOCK_TOWN_LAUNDRY_GURU_GURU), "forward discovery does not reveal independent reverse");
    Rando::EntranceTracker::Discover(save, kFieldExit);
    Require(ReadChecks().contains(RC_CLOCK_TOWN_LAUNDRY_GURU_GURU), "discovered independent reverse is traversed");
    hookshot = ITEM_NONE;
    Require(!ReadChecks().contains(RC_TERMINA_FIELD_GROTTO_SCRUB), "old knowledge still requires current inventory");

    const Dungeon boss = { .id = "mm:fixture-boss",
                           .entrance = { 1, 0x6780 },
                           .exit = { 1, 0x6781 },
                           .returnTo = { 1, kTownEntry },
                           .pool = Pool::Boss,
                           .boss = 8,
                           .owner = kTownDoor.id,
                           .warpReturn = Endpoint{ 1, kTownEntry } };
    runtime.InstallValidated(nlohmann::json::object(),
                             { { Phase::AfterNative, { 1, kShopEntry }, { 1, kFieldEntry }, kTownDoor.id } },
                             { kTownDoor, kFieldDoor, boss });
    Require(!ReadChecks().contains(RC_CLOCK_TOWN_SOUTH_OWL_STATUE),
            "hypothetical shuffled physical boss cannot clear source");
    gSaveContext.save.saveInfo.weekEventReg[WEEKEVENTREG_CLEARED_WOODFALL_TEMPLE >> 8] |=
        WEEKEVENTREG_CLEARED_WOODFALL_TEMPLE & 0xFF;
    Require(ReadChecks().contains(RC_CLOCK_TOWN_SOUTH_OWL_STATUE), "actual weekly source clear remains usable");

    hookshot = ITEM_HOOKSHOT;
    gComboGameMode = COMBO_GAME_BOTH;
    const Dungeon foreign = { "oot:fixture", { 0, kFieldEntry }, { 0, kFieldExit }, { 0, kTownEntry } };
    runtime.Install(Encode({ kTownDoor, foreign }, { 1, 0 }));
    const auto foreignExit = ReadChecks();
    Require(!foreignExit.contains(RC_TERMINA_FIELD_GROTTO_SCRUB), "foreign index is not reinterpreted as an MM scene");
    Require(!foreignExit.contains(RC_CURIOSITY_SHOP_SPECIAL_ITEM), "foreign exit never falls back to vanilla");

    gSaveContext.save.entrance = kFieldEntry;
    Require(ReadChecks().contains(RC_TERMINA_FIELD_GROTTO_SCRUB), "actual saved arrival seeds its known location");
    gSaveContext.fileNum = 0xFF;
    Require(ReadChecks().empty(), "unloaded slots produce no results");
    std::cout << "PASS MM available checks: live inventory, clocks, events, directed entrance discovery, "
                 "cross-game boundary, dormant slots, and read-only save\n";
}
