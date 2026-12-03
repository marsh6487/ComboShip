#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <vector>

enum RandomizerRegion { RR_NONE, RR_ROOT, RR_NATIVE, RR_DISPLACED, RR_COMPOSED, RR_FOREIGN, RR_MAX };
constexpr auto RR_GANONS_TOWER_STAIRS_1 = RR_NONE;
enum RandomizerCheck {
    RC_UNKNOWN_CHECK, RC_REWARD, RC_NEEDS_ITEM, RC_STOCK, RC_NEEDS_STOCK, RC_NATIVE, RC_DISPLACED,
    RC_COMPOSED, RC_FOREIGN, RC_MAX
};
enum RandomizerGet { RG_NONE, RG_TRIFORCE, RG_GOLD_SKULLTULA_TOKEN, RG_REWARD, RG_REFILL };
enum RandomizerCheckQuest { RCQUEST_BOTH, RCQUEST_VANILLA, RCQUEST_MQ };
enum RandoAgeTime { RAT_NONE, RAT_CHILD_DAY, RAT_CHILD_NIGHT, RAT_ADULT_DAY, RAT_ADULT_NIGHT };
enum ItemType { ITEMTYPE_ITEM, ITEMTYPE_SHOP, ITEMTYPE_TOKEN };
enum LogicVal { LV_NONE, LV_REFILL };
enum { RCSHOW_UNCHECKED, RCSHOW_IDENTIFIED, RCSHOW_COLLECTED };
enum { RSK_NO_LOGIC, RSK_SHUFFLE_ENTRANCES, RSK_SHUFFLE_GANONS_TOWER_ENTRANCE,
       RSK_SHUFFLE_DUNGEON_ENTRANCES, RSK_SHUFFLE_BOSS_ENTRANCES };
enum { RO_GENERIC_OFF, RO_GENERIC_ON };
enum { PT_TOD_ACCESS, PT_LOCATION_LOGIC };

struct SaveContext {
    bool ownsItem = false;
} gSaveContext;

struct Region;
Region* RegionTable(RandomizerRegion region);
struct Option {
    int setting = RO_GENERIC_OFF;
    int Get() const { return setting; }
    bool Is(int value) const { return setting == value; }
    explicit operator bool() const { return setting != 0; }
    void Set(int value) { setting = value; }
};

namespace Rando {
struct Logic {
    SaveContext* save = &gSaveContext;
    bool IsChild = false, IsAdult = false, AtDay = false, AtNight = false;
    bool CalculatingAvailableChecks = false, ACProcessUndiscoveredExits = false;
    bool knowsRefill = false;
    RandomizerCheck CurrentCheckKey = RC_UNKNOWN_CHECK;
    RandomizerRegion CurrentRegionKey = RR_NONE;
    void SetSaveContext(SaveContext* context) { save = context; }
    void Reset(bool) {
        CurrentCheckKey = RC_UNKNOWN_CHECK;
        knowsRefill = false;
    }
    bool ShopItemNotForSale(RandomizerCheck) const { return false; }
};

enum class EntranceType { BlueWarp, Interior };
struct Entrance {
    int16_t index;
    RandomizerRegion parent, connected;
    bool shuffled = false, pooled = false;
    int16_t GetIndex() const { return index; }
    RandomizerRegion GetConnectedRegionKey() const { return connected; }
    RandomizerRegion GetOriginalConnectedRegionKey() const { return connected; }
    Region* GetParentRegion() const { return RegionTable(parent); }
    bool IsShuffled() const { return shuffled; }
    bool IsAddedToPool() const { return pooled; }
    void AddToPool() { pooled = true; }
    EntranceType GetType() const { return EntranceType::Interior; }
    RandomizerRegion GetParentRegionKey() const { return parent; }
    Entrance* GetReverse() const { return nullptr; }
    Entrance* GetReplacement() const { return nullptr; }
    bool IsDecoupled() const { return false; }
    bool CheckConditionAtAgeTime(bool&, bool&) const { return true; }
};
struct Item {
    RandomizerGet id;
    ItemType GetItemType() const { return id == RG_REFILL ? ITEMTYPE_SHOP : ITEMTYPE_ITEM; }
    LogicVal GetLogicVal() const { return id == RG_REFILL ? LV_REFILL : LV_NONE; }
};
struct ItemLocation {
    Item placed{RG_NONE};
    bool pooled = false;
    int status = RCSHOW_UNCHECKED;
    int GetCheckStatus() const { return status; }
    bool HasObtained() const { return status == RCSHOW_COLLECTED; }
    bool IsAddedToPool() const { return pooled; }
    void AddToPool() { pooled = true; }
    RandomizerGet GetPlacedRandomizerGet() const { return placed.id; }
    const Item& GetPlacedItem() const { return placed; }
    void ApplyPlacedItemEffect() const;
};
struct EntranceShuffler {
    struct Override { int type, index, destination, override, overrideDestination; };
    std::array<Override, 2> entranceOverrides{{ { 1, 30, 0, 40, 0 }, {} }};
    static const Entrance* GetEntranceByIndex(int32_t id) {
        static const Entrance remapped{50, RR_ROOT, RR_COMPOSED};
        return id == remapped.index ? &remapped : nullptr;
    }
    bool HasNoRandomEntrances() const { return false; }
};
struct Context {
    std::shared_ptr<Logic> current = std::make_shared<Logic>();
    std::array<ItemLocation, RC_MAX> checks;
    std::array<Option, 5> rules;
    EntranceShuffler entrances;
    bool playthroughBeatable = false;
    static std::shared_ptr<Context> GetInstance() { static auto instance = std::make_shared<Context>(); return instance; }
    std::shared_ptr<Logic> GetLogic() const { return current; }
    Option& GetOption(int index) { return rules[index]; }
    ItemLocation* GetItemLocation(RandomizerCheck check) { return &checks[check]; }
    bool IsQuestOfLocationActive(RandomizerCheck) const { return true; }
    EntranceShuffler* GetEntranceShuffler() { return &entrances; }
    void LocationReset() { for (auto& check : checks) check.pooled = false; }
    struct Dungeon {
        bool IsVanilla() const { return true; }
        bool IsMQ() const { return false; }
    };
    const Dungeon* GetDungeonFromScene(int) const { static const Dungeon dungeon; return &dungeon; }
};
namespace StaticData {
struct Location { RandomizerCheckQuest GetQuest() const { return RCQUEST_BOTH; } };
const Location* GetLocation(RandomizerCheck) { static const Location location; return &location; }
std::array<Item, 5> items{};
const auto& GetItemTable() { return items; }
}
}
using namespace Rando;
std::shared_ptr<Logic> logic = std::make_shared<Logic>();

void ItemLocation::ApplyPlacedItemEffect() const {
    if (placed.id == RG_REFILL)
        logic->knowsRefill = true;
    if (placed.id == RG_REWARD)
        logic->save->ownsItem = true;
}
struct LocationAccess {
    RandomizerCheck check;
    bool ConditionsMet(Region*, bool) const;
    RandomizerCheck GetLocation() const { return check; }
};
struct Region {
    int scene = 0;
    bool childDay = false, childNight = false, adultDay = false, adultNight = false, addedToPool = false;
    std::list<Entrance> exits;
    std::vector<LocationAccess> checks;
    bool TimePass() const { return false; }
    void ResetVariables() {
        childDay = childNight = adultDay = adultNight = addedToPool = false;
        for (auto& exit : exits)
            exit.pooled = false;
    }
};
std::array<Region, RR_MAX> map;
Region* RegionTable(RandomizerRegion region) { return region == RR_NONE ? nullptr : &map[region]; }
bool LocationAccess::ConditionsMet(Region* region, bool) const {
    if (!region->childDay)
        return false;
    switch (check) {
        case RC_NEEDS_ITEM:
            return logic->save->ownsItem || Context::GetInstance()->GetOption(RSK_NO_LOGIC).Get();
        case RC_NEEDS_STOCK:
            return logic->knowsRefill;
        default:
            return true;
    }
}

std::set<int> discovered;
bool Entrance_GetIsEntranceDiscovered(uint16_t entrance) { return discovered.contains(entrance); }
#ifdef COMBO_BUILD
bool Combo_IsCombinedGame() { return true; }
int Combo_SOH_GetTrackerDestination(int32_t source, int32_t nativeIndex, int* game, int32_t* index,
                                    const char**, int*, int32_t*, int*) {
    if (source == 30) {
        assert(nativeIndex == 40);
        *game = 0;
        *index = 50;
        return 1;
    }
    if (source == 60) {
        *game = 1;
        *index = 4;
        return 1;
    }
    return 0;
}
#endif
void StartPerformanceTimer(int) {}
void StopPerformanceTimer(int) {}
void ApplyStartingInventory() { assert(false); }
bool IsBombchus(RandomizerGet, bool) { return false; }
void ValidateOtherEntrance(struct GetAccessibleLocationsStruct&) {}
void ValidateSphereZero(struct GetAccessibleLocationsStruct&) {}
void AddToPlaythrough(LocationAccess&, struct GetAccessibleLocationsStruct&) {}
void ProcessRegion(Region*, struct GetAccessibleLocationsStruct&, RandomizerGet, bool = false, bool = false);
namespace Regions {
void AccessReset() { for (auto& region : map) region.ResetVariables(); }
}

#include "production.inc"

void ProcessRegion(Region* region, GetAccessibleLocationsStruct& search, RandomizerGet ignore, bool, bool) {
    ProcessExits(region, search, ignore);
    for (auto& check : region->checks)
        AddCheckToLogic(check, search, ignore, false, region);
}

int main() {
    auto ctx = Context::GetInstance();
    auto previouslyActiveLogic = logic;
    map[RR_ROOT].exits = { {20, RR_ROOT, RR_NATIVE, true, true}, {30, RR_ROOT, RR_DISPLACED},
                           {60, RR_ROOT, RR_FOREIGN} };
    map[RR_ROOT].checks = { {RC_REWARD}, {RC_NEEDS_ITEM}, {RC_STOCK}, {RC_NEEDS_STOCK} };
    map[RR_ROOT].adultNight = true;
    map[RR_ROOT].addedToPool = true;
    map[RR_NATIVE].checks = { {RC_NATIVE} };
    map[RR_DISPLACED].checks = { {RC_DISPLACED} };
    map[RR_COMPOSED].checks = { {RC_COMPOSED} };
    map[RR_FOREIGN].checks = { {RC_FOREIGN} };
    ctx->checks[RC_REWARD].placed.id = RG_REWARD;
    ctx->checks[RC_STOCK].placed.id = RG_REFILL;
    ctx->checks[RC_NEEDS_ITEM].pooled = true;
    ctx->rules[RSK_NO_LOGIC].Set(RO_GENERIC_ON);
    const std::vector<RandomizerCheck> targets = { RC_REWARD, RC_NEEDS_ITEM, RC_STOCK, RC_NEEDS_STOCK, RC_NATIVE,
                                                   RC_DISPLACED, RC_COMPOSED, RC_FOREIGN };
    auto search = [&] {
        const auto results = FindAvailableChecks(targets, RR_ROOT, RAT_CHILD_DAY);
        return std::set(results.begin(), results.end());
    };
    auto checks = search();
    assert(checks.contains(RC_REWARD) && checks.contains(RC_STOCK));
    assert(!checks.contains(RC_NEEDS_ITEM) && !checks.contains(RC_NEEDS_STOCK) && !checks.contains(RC_NATIVE));
    assert(!gSaveContext.ownsItem);
    assert(ctx->rules[RSK_NO_LOGIC].Get() == RO_GENERIC_ON && logic == previouslyActiveLogic);
    assert(map[RR_ROOT].adultNight && !map[RR_ROOT].childDay && map[RR_ROOT].addedToPool &&
           map[RR_ROOT].exits.front().pooled && ctx->checks[RC_NEEDS_ITEM].pooled);
#ifdef COMBO_BUILD
    assert(!checks.contains(RC_DISPLACED) && !checks.contains(RC_COMPOSED) && !checks.contains(RC_FOREIGN));
#else
    assert(checks.contains(RC_DISPLACED) && checks.contains(RC_FOREIGN));
#endif

    discovered = {20, 30, 60};
    ctx->checks[RC_STOCK].status = RCSHOW_IDENTIFIED;
    gSaveContext.ownsItem = true;
    checks = search();
    assert(checks.contains(RC_NEEDS_ITEM) && checks.contains(RC_NEEDS_STOCK) && checks.contains(RC_NATIVE));
#ifdef COMBO_BUILD
    assert(checks.contains(RC_COMPOSED) && !checks.contains(RC_DISPLACED) && !checks.contains(RC_FOREIGN));
#endif
    assert(!ctx->GetLogic()->knowsRefill);
    puts("OoT live inventory, known stock, discovery, composed local destinations and isolated search state passed.");
}
