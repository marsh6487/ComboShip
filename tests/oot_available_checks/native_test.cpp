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

enum RandomizerRegion {
    RR_NONE, RR_ROOT, RR_NATIVE, RR_DISPLACED, RR_DOMAIN_ENTRY, RR_DOMAIN, RR_DOMAIN_SHOP, RR_FOREIGN, RR_MAX
};
constexpr auto RR_GANONS_TOWER_STAIRS_1 = RR_NONE;
enum RandomizerCheck {
    RC_UNKNOWN_CHECK, RC_REWARD, RC_NEEDS_ITEM, RC_STOCK, RC_NEEDS_STOCK, RC_NATIVE, RC_DISPLACED,
    RC_DOMAIN_ENTRY, RC_DOMAIN, RC_DOMAIN_SHOP, RC_FOREIGN, RC_NEEDS_SCARECROW, RC_MAX
};
enum RandomizerGet {
    RG_NONE, RG_TRIFORCE, RG_GOLD_SKULLTULA_TOKEN, RG_REWARD, RG_REFILL, RG_SCARECROWS_SONG, RG_FAIRY_OCARINA
};
enum RandomizerCheckQuest { RCQUEST_BOTH, RCQUEST_VANILLA, RCQUEST_MQ };
enum RandoAgeTime { RAT_NONE, RAT_CHILD_DAY, RAT_CHILD_NIGHT, RAT_ADULT_DAY, RAT_ADULT_NIGHT };
enum ItemType { ITEMTYPE_ITEM, ITEMTYPE_SHOP, ITEMTYPE_TOKEN };
enum LogicVal { LV_NONE, LV_REFILL, LOGIC_CHILD_SCARECROW, LOGIC_ADULT_SCARECROW };
enum { RCSHOW_UNCHECKED, RCSHOW_IDENTIFIED, RCSHOW_COLLECTED };
enum { RSK_NO_LOGIC, RSK_SHUFFLE_ENTRANCES, RSK_SHUFFLE_GANONS_TOWER_ENTRANCE,
       RSK_SHUFFLE_DUNGEON_ENTRANCES, RSK_SHUFFLE_BOSS_ENTRANCES, RSK_SHUFFLE_SCARECROWS_SONG, RSK_MAX };
enum { RO_GENERIC_OFF, RO_GENERIC_ON };
enum { PT_TOD_ACCESS, PT_LOCATION_LOGIC };
constexpr int EVENTCHKINF_PLAYED_SONG_FOR_SCARECROW_AS_ADULT = 0x9C;
constexpr int16_t ENTR_ZORAS_RIVER_WEST_EXIT = 20, ENTR_ZORAS_RIVER_3 = 21,
                  ENTR_HYRULE_FIELD_RIVER_EXIT = 22, ENTR_HYRULE_FIELD_14 = 23;
constexpr int16_t ENTR_POTION_SHOP_MARKET_0 = 30, ENTR_ZORAS_DOMAIN_SHOP = 70;
using s16 = int16_t;

#define CVAR_ENHANCEMENT(name) name
bool instantScarecrow = false;
int CVarGetInteger(const char*, int) { return instantScarecrow; }

struct SaveContext {
    bool ownsItem = false;
    bool ownsOcarina = true;
    bool ownsScarecrowSong = false;
    bool scarecrowSpawnSongSet = false;
    bool playedForScarecrowAsAdult = false;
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
struct Context;
struct Logic {
    Context* ctx = nullptr;
    SaveContext* save = &gSaveContext;
    bool IsChild = false, IsAdult = false, AtDay = false, AtNight = false;
    bool CalculatingAvailableChecks = false, ACProcessUndiscoveredExits = false;
    bool knowsRefill = false;
    bool canVisitScarecrowAsBothAges = true;
    RandomizerCheck CurrentCheckKey = RC_UNKNOWN_CHECK;
    RandomizerRegion CurrentRegionKey = RR_NONE;
    void SetSaveContext(SaveContext* context) { save = context; }
    SaveContext* GetSaveContext() { return save; }
    bool HasItem(RandomizerGet item) const {
        return item == RG_FAIRY_OCARINA ? save->ownsOcarina : save->ownsScarecrowSong;
    }
    int OcarinaButtons() const { return 2; }
    bool Get(LogicVal) const { return canVisitScarecrowAsBothAges; }
    bool CheckEventChkInf(int) const { return save->playedForScarecrowAsAdult; }
    bool ScarecrowsSong();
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
    bool requiresItem = false;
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
    bool CheckConditionAtAgeTime(bool&, bool&, bool = false) const;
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
    std::array<Override, 2> entranceOverrides{{ { 1, ENTR_POTION_SHOP_MARKET_0, 0, 40, 0 }, {} }};
    static const Entrance* GetEntranceByIndex(int32_t id) {
        static const Entrance remapped{50, RR_ROOT, RR_DOMAIN_ENTRY};
        return id == remapped.index ? &remapped : nullptr;
    }
    bool HasNoRandomEntrances() const { return false; }
};
struct Context {
    std::shared_ptr<Logic> current = std::make_shared<Logic>();
    std::array<ItemLocation, RC_MAX> checks;
    std::array<Option, RSK_MAX> rules;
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

bool Entrance::CheckConditionAtAgeTime(bool&, bool&, bool passAnyway) const {
    return (connected != RR_NONE || passAnyway) && (!requiresItem || logic->save->ownsItem);
}

void ItemLocation::ApplyPlacedItemEffect() const {
    if (placed.id == RG_REFILL)
        logic->knowsRefill = true;
    if (placed.id == RG_REWARD)
        logic->save->ownsItem = true;
}
struct LocationAccess {
    RandomizerCheck check;
    bool ConditionsMet(Region*, bool) const;
    bool CheckConditionAtAgeTime(bool&, bool&) const;
    RandomizerCheck GetLocation() const { return check; }
};
struct Region {
    int scene = 0;
    RandomizerRegion randomizerRegionKey = RR_NONE;
    bool childDay = false, childNight = false, adultDay = false, adultNight = false, addedToPool = false;
    bool timePass = false;
    std::list<Entrance> exits;
    std::vector<LocationAccess> checks;
    bool TimePass() const { return timePass; }
    void ApplyTimePass() {
        if (TimePass() && (childDay || childNight)) {
            childDay = childNight = true;
            RegionTable(RR_ROOT)->childDay = RegionTable(RR_ROOT)->childNight = true;
        }
    }
    void ResetVariables() {
        childDay = childNight = adultDay = adultNight = addedToPool = false;
        for (auto& exit : exits)
            exit.pooled = false;
    }
};
std::array<Region, RR_MAX> map;
Region* RegionTable(RandomizerRegion region) { return region == RR_NONE ? nullptr : &map[region]; }
bool LocationAccess::ConditionsMet(Region* region, bool) const {
    return (region->childDay && CheckConditionAtAgeTime(logic->IsChild, logic->AtDay)) ||
           (region->childNight && CheckConditionAtAgeTime(logic->IsChild, logic->AtNight)) ||
           (region->adultDay && CheckConditionAtAgeTime(logic->IsAdult, logic->AtDay)) ||
           (region->adultNight && CheckConditionAtAgeTime(logic->IsAdult, logic->AtNight));
}
bool LocationAccess::CheckConditionAtAgeTime(bool& age, bool& time) const {
    logic->IsChild = logic->IsAdult = logic->AtDay = logic->AtNight = false;
    age = time = true;
    switch (check) {
        case RC_DOMAIN:
            return logic->IsChild && logic->AtNight;
        case RC_NEEDS_ITEM:
            return logic->save->ownsItem || Context::GetInstance()->GetOption(RSK_NO_LOGIC).Get();
        case RC_NEEDS_STOCK:
            return logic->knowsRefill;
        case RC_NEEDS_SCARECROW:
            return logic->ScarecrowsSong();
        default:
            return true;
    }
}

std::set<int> discovered;
bool Entrance_GetIsEntranceDiscovered(uint16_t entrance) { return discovered.contains(entrance); }
namespace EntranceTracker {
bool IsEntranceDiscovered(s16 index);
}
#ifdef COMBO_BUILD
bool Combo_IsCombinedGame() { return true; }
int Combo_SOH_GetTrackerDestination(int32_t source, int32_t nativeIndex, int* game, int32_t* index,
                                    const char**, int*, int32_t*, int*) {
    if (source == ENTR_POTION_SHOP_MARKET_0) {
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
    region->ApplyTimePass();
    TrackWaiting(search, region);
    ProcessExits(region, search, ignore);
    for (auto& check : region->checks)
        AddCheckToLogic(check, search, ignore, false, region);
}

int main() {
    auto ctx = Context::GetInstance();
    ctx->GetLogic()->ctx = ctx.get();
    assert(ctx->GetLogic()->ScarecrowsSong());
    auto previouslyActiveLogic = logic;
    for (size_t region = 0; region < map.size(); ++region) {
        map[region].randomizerRegionKey = static_cast<RandomizerRegion>(region);
    }
    map[RR_ROOT].exits = { {ENTR_ZORAS_RIVER_WEST_EXIT, RR_ROOT, RR_NATIVE, true, true, true},
                           {ENTR_POTION_SHOP_MARKET_0, RR_ROOT, RR_DISPLACED},
                           {60, RR_ROOT, RR_FOREIGN, false, false, true} };
    map[RR_ROOT].checks = { {RC_REWARD}, {RC_NEEDS_ITEM}, {RC_STOCK}, {RC_NEEDS_STOCK}, {RC_NEEDS_SCARECROW} };
    map[RR_ROOT].adultNight = true;
    map[RR_ROOT].addedToPool = true;
    map[RR_NATIVE].checks = { {RC_NATIVE} };
    map[RR_DISPLACED].checks = { {RC_DISPLACED} };
    map[RR_DOMAIN_ENTRY].exits = { {-1, RR_DOMAIN_ENTRY, RR_DOMAIN} };
    map[RR_DOMAIN_ENTRY].checks = { {RC_DOMAIN_ENTRY} };
    map[RR_DOMAIN].timePass = true;
    map[RR_DOMAIN].exits = { {ENTR_ZORAS_DOMAIN_SHOP, RR_DOMAIN, RR_DOMAIN_SHOP, true} };
    map[RR_DOMAIN].checks = { {RC_DOMAIN} };
    map[RR_DOMAIN_SHOP].checks = { {RC_DOMAIN_SHOP} };
    map[RR_FOREIGN].checks = { {RC_FOREIGN} };
    ctx->checks[RC_REWARD].placed.id = RG_REWARD;
    ctx->checks[RC_STOCK].placed.id = RG_REFILL;
    ctx->checks[RC_NEEDS_ITEM].pooled = true;
    ctx->rules[RSK_NO_LOGIC].Set(RO_GENERIC_ON);
    const std::vector<RandomizerCheck> targets = { RC_REWARD, RC_NEEDS_ITEM, RC_STOCK, RC_NEEDS_STOCK, RC_NATIVE,
                                                   RC_DISPLACED, RC_DOMAIN_ENTRY, RC_DOMAIN, RC_DOMAIN_SHOP, RC_FOREIGN,
                                                   RC_NEEDS_SCARECROW };
    std::map<RandomizerCheck, int16_t> discoveredAccess;
    std::map<RandomizerCheck, AvailableCheckRoute> routes;
    std::vector<AvailableCheckForeignExit> foreignExits;
    auto search = [&](bool unvisited = false) {
        const auto results = FindAvailableChecks(targets, RR_ROOT, RAT_CHILD_DAY, discoveredAccess, &routes, unvisited,
                                                &foreignExits);
        return std::set(results.begin(), results.end());
    };
    auto checks = search();
    assert(checks.contains(RC_REWARD) && checks.contains(RC_STOCK));
    assert(!checks.contains(RC_NEEDS_ITEM) && !checks.contains(RC_NEEDS_STOCK) && !checks.contains(RC_NATIVE));
    assert(!checks.contains(RC_NEEDS_SCARECROW));
    assert(discoveredAccess.empty());
    assert(!gSaveContext.ownsItem);
    assert(ctx->rules[RSK_NO_LOGIC].Get() == RO_GENERIC_ON && logic == previouslyActiveLogic);
    assert(map[RR_ROOT].adultNight && !map[RR_ROOT].childDay && map[RR_ROOT].addedToPool &&
           map[RR_ROOT].exits.front().pooled && ctx->checks[RC_NEEDS_ITEM].pooled);
#ifdef COMBO_BUILD
    assert(!checks.contains(RC_DISPLACED) && !checks.contains(RC_DOMAIN_ENTRY) && !checks.contains(RC_FOREIGN));
#else
    assert(checks.contains(RC_DISPLACED) && !checks.contains(RC_FOREIGN));
#endif

    discovered = {ENTR_ZORAS_RIVER_3, ENTR_POTION_SHOP_MARKET_0, ENTR_ZORAS_DOMAIN_SHOP, 60};
    ctx->checks[RC_STOCK].status = RCSHOW_IDENTIFIED;
    assert(!search().contains(RC_NATIVE));
    assert(!discoveredAccess.contains(RC_NATIVE));
    assert(foreignExits.empty());
    gSaveContext.ownsItem = true;
    checks = search();
    assert(checks.contains(RC_NEEDS_ITEM) && checks.contains(RC_NEEDS_STOCK) && checks.contains(RC_NATIVE));
    assert(discoveredAccess.at(RC_NATIVE) == ENTR_ZORAS_RIVER_WEST_EXIT);
    assert(routes.at(RC_NATIVE).entrances.front().source == ENTR_ZORAS_RIVER_WEST_EXIT);
#ifdef COMBO_BUILD
    assert(checks.contains(RC_DOMAIN_ENTRY) && checks.contains(RC_DOMAIN) && checks.contains(RC_DOMAIN_SHOP));
    assert(!checks.contains(RC_DISPLACED) && !checks.contains(RC_FOREIGN));
    assert(discoveredAccess.at(RC_DOMAIN_ENTRY) == ENTR_POTION_SHOP_MARKET_0);
    const auto& domain = routes.at(RC_DOMAIN);
    assert(domain.region == RR_DOMAIN && domain.ageTime == RAT_CHILD_NIGHT && domain.entrances.size() == 1);
    const auto& potionShop = domain.entrances.front();
    assert(potionShop.source == ENTR_POTION_SHOP_MARKET_0 && potionShop.destination == RR_DOMAIN_ENTRY &&
           potionShop.discovered);
    const auto& shop = routes.at(RC_DOMAIN_SHOP);
    assert(shop.entrances.size() == 2 && shop.entrances.front().source == ENTR_POTION_SHOP_MARKET_0 &&
           shop.entrances.back().source == ENTR_ZORAS_DOMAIN_SHOP && shop.entrances.back().discovered);
    assert(foreignExits.size() == 1 && foreignExits.front().source == 60 && foreignExits.front().targetGame == 1 &&
           foreignExits.front().targetIndex == 4 && foreignExits.front().discovered);
#endif
    assert(!discoveredAccess.contains(RC_FOREIGN));
    assert(!ctx->GetLogic()->knowsRefill);

    gSaveContext.scarecrowSpawnSongSet = true;
    assert(!search().contains(RC_NEEDS_SCARECROW));
    instantScarecrow = true;
    assert(search().contains(RC_NEEDS_SCARECROW));
    instantScarecrow = false;
    gSaveContext.playedForScarecrowAsAdult = true;
    ctx->GetLogic()->canVisitScarecrowAsBothAges = false;
    assert(search().contains(RC_NEEDS_SCARECROW));
    ctx->rules[RSK_SHUFFLE_SCARECROWS_SONG].Set(RO_GENERIC_ON);
    assert(!search().contains(RC_NEEDS_SCARECROW));
    gSaveContext.ownsScarecrowSong = true;
    assert(search().contains(RC_NEEDS_SCARECROW));
    gSaveContext.ownsOcarina = false;
    assert(!search().contains(RC_NEEDS_SCARECROW));

    discovered.clear();
    assert(!search().contains(RC_NATIVE));
    assert(discoveredAccess.empty());
    assert(!routes.contains(RC_NATIVE) && foreignExits.empty());
    checks = search(true);
    assert(checks.contains(RC_NATIVE) && !routes.at(RC_NATIVE).entrances.front().discovered);
#ifdef COMBO_BUILD
    assert(checks.contains(RC_DOMAIN_SHOP) && !checks.contains(RC_FOREIGN));
    assert(!routes.at(RC_DOMAIN_SHOP).entrances.front().discovered &&
           !routes.at(RC_DOMAIN_SHOP).entrances.back().discovered);
    assert(foreignExits.size() == 1 && !foreignExits.front().discovered);
#endif
    assert(!search().contains(RC_NATIVE) && !routes.contains(RC_DOMAIN_SHOP) && foreignExits.empty());
    puts("OoT live inventory, Scarecrow's Song, shuffled route witnesses, and isolated search state passed.");
}
