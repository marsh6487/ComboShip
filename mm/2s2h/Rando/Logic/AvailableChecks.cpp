#include "Logic.h"

#include <algorithm>

#ifdef COMBO_BUILD
#include "Rando/EntranceTrackerDiscovery.h"
#include "combo/rando/CrossDungeonRuntime.h"
#include "combo/rando/CrossEntranceMmCatalogue.h"
#include "combo/rando/CrossForeign.h"
#include "combo/rando/SoloEntranceMmOverworld.h"
#include "combo/rando/SoloEntranceMmRuntime.h"
#endif

namespace Rando::Logic {
namespace {

struct AvailableCheckSearch {
    EventFlags events{};
    EventFlags* previousEvents = eventFlagsOverride;
    uint64_t previousTime = gCurrentRegionTime;

    AvailableCheckSearch() {
        eventFlagsOverride = &events;
        events[RE_CLEARED_WOODFALL_TEMPLE] = CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_WOODFALL_TEMPLE) != 0;
        events[RE_CLEARED_SNOWHEAD_TEMPLE] = CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_SNOWHEAD_TEMPLE) != 0;
        events[RE_CLEARED_GREAT_BAY_TEMPLE] = CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_GREAT_BAY_TEMPLE) != 0;
        events[RE_CLEARED_STONE_TOWER_TEMPLE] = CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_STONE_TOWER_TEMPLE) != 0;
    }

    ~AvailableCheckSearch() {
        eventFlagsOverride = previousEvents;
        gCurrentRegionTime = previousTime;
    }
};

bool IsTempleClearEvent(RandoEvent event) {
    return event == RE_CLEARED_WOODFALL_TEMPLE || event == RE_CLEARED_SNOWHEAD_TEMPLE ||
           event == RE_CLEARED_GREAT_BAY_TEMPLE || event == RE_CLEARED_STONE_TOWER_TEMPLE;
}

struct AvailableCheckRegions {
    std::set<RandoRegionId> reached{ RR_MAX };
    std::unordered_map<RandoRegionId, RegionTimeState> times = InitializeRegionTimeStates(RR_MAX);

    void AddArrival(int32_t entrance) {
        const auto region = GetRegionIdFromEntrance(entrance);
        if (region != RR_MAX && Regions.contains(region)) {
            reached.insert(region);
            EnsureRegionTimeState(times, region);
        }
    }
};

#ifdef COMBO_BUILD
s32 ResolveDiscoveredExit(const ComboRando::CrossDungeon::RuntimeState& runtime, std::span<const uint16_t> discovered,
                          s32 index, RandoRegionId region) {
    using namespace ComboRando::CrossDungeon;
    if (region == RR_MAX || !runtime.Enabled()) {
        return index;
    }
    const auto grottoExit = ComboCrossMmCatalogue::GrottoExitForRegion(region);
    const auto original = grottoExit >= 0 ? grottoExit : index;
    const auto source = gComboGameMode == COMBO_GAME_MM ? ComboSoloMmOverworld::Canonicalize(original) : original;
    auto route = runtime.Lookup(Phase::BeforeNative, source);
    if (!route) {
        route = runtime.Lookup(Phase::AfterNative, source);
    }
    if (!route) {
        return index;
    }
    // Use the directional discovery key recorded by the player transition.
    if (route->to.game != ComboRando::GAME_MM ||
        std::find(discovered.begin(), discovered.end(), route->source) == discovered.end()) {
        return -1;
    }
    return route->to.index;
}

#endif

} // namespace

std::set<RandoCheckId> GetAvailableChecks() {
    if (!IS_RANDO || gSaveContext.fileNum < 0 || gSaveContext.fileNum > 2 || !Regions.contains(RR_MAX)) {
        return {};
    }

    AvailableCheckSearch scratch;
    AvailableCheckRegions regions;
    regions.AddArrival(gSaveContext.save.entrance);
#ifdef COMBO_BUILD
    uint64_t revision;
    const auto& runtime = Rando::EntranceTracker::GetRuntime(revision);
    const auto discovered = Rando::EntranceTracker::Discovered(gSaveContext.save.shipSaveInfo.rando);
    const ResolveLogicExit resolveExit = [&runtime, discovered](s32 index, RandoRegionId region) {
        return ResolveDiscoveredExit(runtime, discovered, index, region);
    };
    const bool shuffledBosses = runtime.HasPool(ComboRando::CrossDungeon::Pool::Boss);
#else
    const ResolveLogicExit resolveExit = [](s32 index, RandoRegionId) { return index; };
    const bool shuffledBosses = false;
#endif

    // Multiple events may share an ID, for example collecting seven Zora eggs.
    std::set<const std::pair<RandoEvent, std::function<bool()>>*> appliedEvents;
    bool changed;
    do {
        changed = false;
        const auto previousTimes = regions.times;
        for (const auto region : regions.reached) {
            FindReachableRegionsWithExits(region, regions.reached, regions.times, resolveExit);
        }

        for (const auto region : regions.reached) {
            SetCurrentRegionTime(regions.times, region);
            for (const auto& event : Regions.at(region).events) {
                // A boss shuffle uses the live weekly flag of the source temple.
                if ((shuffledBosses && IsTempleClearEvent(event.first)) || appliedEvents.contains(&event) ||
                    !event.second()) {
                    continue;
                }
                ++scratch.events[event.first];
                appliedEvents.insert(&event);
                changed = true;
            }
        }

        changed |= std::any_of(regions.times.begin(), regions.times.end(), [&](const auto& entry) {
            const auto before = previousTimes.find(entry.first);
            return before == previousTimes.end() || before->second.timeSlices != entry.second.timeSlices;
        });
    } while (changed);

    std::set<RandoCheckId> available;
    for (const auto region : regions.reached) {
        SetCurrentRegionTime(regions.times, region);
        for (const auto& [check, condition] : Regions.at(region).checks) {
            if (check != RC_UNKNOWN && condition.first()) {
                available.insert(check);
            }
        }
    }
    return available;
}

} // namespace Rando::Logic
