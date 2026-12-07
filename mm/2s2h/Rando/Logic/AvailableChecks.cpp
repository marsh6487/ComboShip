#include "Logic.h"

#include <algorithm>
#include <bit>
#include <queue>
#include <tuple>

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

constexpr int MM_GAME = 1;

struct CheckExit {
    s32 destination;
    int game = MM_GAME;
    s32 source = -1;
    bool discovered = true;
};

using ResolveCheckExit = std::function<CheckExit(s32, RandoRegionId)>;

#ifdef COMBO_BUILD
CheckExit ResolveCheckRoute(const ComboRando::CrossDungeon::RuntimeState& runtime, std::span<const uint16_t> discovered,
                            bool includeUnvisited, s32 index, RandoRegionId region) {
    using namespace ComboRando::CrossDungeon;
    if (region == RR_MAX || !runtime.Enabled()) {
        return { index };
    }
    const auto grottoExit = ComboCrossMmCatalogue::GrottoExitForRegion(region);
    const auto original = grottoExit >= 0 ? grottoExit : index;
    const auto source = gComboGameMode == COMBO_GAME_MM ? ComboSoloMmOverworld::Canonicalize(original) : original;
    auto route = runtime.Lookup(Phase::BeforeNative, source);
    if (!route) {
        route = runtime.Lookup(Phase::AfterNative, source);
    }
    if (!route) {
        return { index };
    }
    // Use the directional discovery key recorded by the player transition.
    const bool known = std::find(discovered.begin(), discovered.end(), route->source) != discovered.end();
    if (!known && !includeUnvisited) {
        return { -1 };
    }
    return { route->to.index, route->to.game, route->source, known };
}

#endif

uint64_t CheckTimes(const std::function<bool()>& condition, uint64_t times) {
    uint64_t allowed = 0;
    while (times != 0) {
        const uint64_t time = TIME_BIT_ONE << std::countr_zero(times);
        gCurrentRegionTime = time;
        if (condition()) {
            allowed |= time;
        }
        times &= ~time;
    }
    return allowed;
}

uint8_t HoneyDays(uint64_t times) {
    const auto shop = Regions.find(RR_HONEY_AND_DARLING);
    if (shop == Regions.end()) {
        return 0;
    }

    // Use the same event rules that power the checks, including owned clocks,
    // the entrance's opening hours, and the equipment used by each minigame.
    uint8_t days = 0;
    for (const auto& [event, requirement] : shop->second.events) {
        const int day = event == RE_HONEY_DARLING_REWARD_DAY1   ? 0
                        : event == RE_HONEY_DARLING_REWARD_DAY2 ? 1
                        : event == RE_HONEY_DARLING_REWARD_DAY3 ? 2
                                                                : -1;
        if (day >= 0 && CheckTimes(requirement, times)) {
            days |= 1 << day;
        }
    }
    return days;
}

struct GuideNode {
    RandoRegionId region;
    uint64_t times;
    size_t hops = 0;
    size_t unvisited = 0;
    std::vector<AvailableCheckStep> entrances{};
};

void FillAvailableCheckGuide(const AvailableCheckRegions& start, const AvailableCheckRegions& reached,
                             const std::set<RandoCheckId>& available, const ResolveCheckExit& resolve,
                             AvailableCheckGuide& guide) {
    // A route through a known door is more useful than an unseen shortcut.
    // Preserve a separate witness for each arrival time; other paths to the
    // same region may work on a different day or while a shop is open.
    const auto lowerPriority = [](const GuideNode& a, const GuideNode& b) {
        return std::tuple{ a.unvisited, a.entrances.size(), a.hops, a.region } >
               std::tuple{ b.unvisited, b.entrances.size(), b.hops, b.region };
    };
    std::priority_queue<GuideNode, std::vector<GuideNode>, decltype(lowerPriority)> queue(lowerPriority);
    std::unordered_map<RandoRegionId, uint64_t> checkedTimes;
    std::set<s32> foreignSources;
    // EnFu records these wins per cycle for the three-day streak.
    guide.honeyDaysCompleted = (CHECK_WEEKEVENTREG(WEEKEVENTREG_22_10) ? 1 : 0) |
                               (CHECK_WEEKEVENTREG(WEEKEVENTREG_22_20) ? 2 : 0) |
                               (CHECK_WEEKEVENTREG(WEEKEVENTREG_22_40) ? 4 : 0);
    for (const auto root : start.reached) {
        queue.push({ root, start.times.at(root).timeSlices });
    }

    while (!queue.empty()) {
        auto current = queue.top();
        queue.pop();
        auto& checked = checkedTimes[current.region];
        auto times = current.times & reached.times.at(current.region).timeSlices & ~checked;
        if (!times) {
            continue;
        }
        const auto& region = Regions.at(current.region);
        const auto& state = reached.times.at(current.region);
        // Honey & Darling close overnight. A witnessed visit on one day
        // cannot establish a visit on the next day by waiting in the shop.
        if (state.canStayOverTime && current.region != RR_HONEY_AND_DARLING) {
            gCurrentRegionTime = times;
            times = TimeLogic::ExpandTimeForward(times, region) & state.timeSlices & ~checked;
        }
        checked |= times;

        const uint8_t honeyDays = current.region == RR_HONEY_AND_DARLING ? HoneyDays(times) : 0;
        for (const auto& [check, requirement] : region.checks) {
            if (!available.contains(check)) {
                continue;
            }
            const bool allHoneyDays = check == RC_CLOCK_TOWN_EAST_HONEY_DARLING_ALL_DAYS;
            const bool honey = current.region == RR_HONEY_AND_DARLING &&
                               (check == RC_CLOCK_TOWN_EAST_HONEY_DARLING_ANY_DAY || allHoneyDays);
            uint8_t playableDays = honey ? honeyDays : 0;
            if (honey && allHoneyDays) {
                playableDays &= ~guide.honeyDaysCompleted;
            }
            if (const auto found = guide.checks.find(check); found != guide.checks.end()) {
                if (honey && found->second.region == current.region && found->second.entrances == current.entrances) {
                    found->second.honeyDays |= playableDays;
                }
                continue;
            }
            if ((honey && !playableDays) || !CheckTimes(requirement.first, times)) {
                continue;
            }
            guide.checks.try_emplace(check, AvailableCheckDirection{ current.region, current.entrances, playableDays });
        }

        auto visit = [&](RandoRegionId target, uint64_t allowed, const AvailableCheckStep* step) {
            if (!allowed || !reached.reached.contains(target) || !(allowed & ~checkedTimes[target])) {
                return;
            }
            auto next = current;
            next.region = target;
            next.times = allowed;
            ++next.hops;
            if (step) {
                next.entrances.push_back(*step);
                next.unvisited += !step->discovered;
            }
            queue.push(std::move(next));
        };

        for (const auto& [target, requirement] : region.connections) {
            visit(target, CheckTimes(requirement.first, times), nullptr);
        }
        for (const auto& [index, exit] : region.exits) {
            const auto resolved = resolve(index, current.region);
            if (resolved.destination < 0) {
                continue;
            }
            const auto allowed = CheckTimes(exit.condition, times);
            if (!allowed) {
                continue;
            }
            AvailableCheckStep step{ current.region, resolved.source, resolved.destination, resolved.game,
                                     resolved.discovered };
            if (resolved.game != MM_GAME) {
                // The local route stops at this authored shuffled door. A
                // destination in the peer game is not a local region index.
                if (resolved.source >= 0 && foreignSources.insert(resolved.source).second) {
                    auto entrances = current.entrances;
                    entrances.push_back(step);
                    guide.crossGameEntrances.push_back({ current.region, std::move(entrances) });
                }
                continue;
            }
            const auto target = GetRegionIdFromEntrance(resolved.destination);
            if (target == RR_MAX) {
                continue;
            }
            if (current.region == RR_MAX && resolved.source < 0) {
                step.kind = index == ENTRANCE(SOUTH_CLOCK_TOWN, 0) ? AvailableCheckStep::Kind::SaveWarp
                                                                   : AvailableCheckStep::Kind::OwlWarp;
                step.source = index;
            }
            visit(target, allowed, step.source >= 0 ? &step : nullptr);
        }
    }
}

} // namespace

std::set<RandoCheckId> GetAvailableChecks(AvailableCheckGuide* guide, [[maybe_unused]] bool includeUnvisited) {
    if (guide) {
        *guide = {};
    }
    if (!IS_RANDO || gSaveContext.fileNum < 0 || gSaveContext.fileNum > 2 || !Regions.contains(RR_MAX)) {
        return {};
    }

    AvailableCheckSearch scratch;
    AvailableCheckRegions start;
    start.AddArrival(gSaveContext.save.entrance);
    auto regions = start;
#ifdef COMBO_BUILD
    uint64_t revision;
    const auto& runtime = Rando::EntranceTracker::GetRuntime(revision);
    const auto discovered = Rando::EntranceTracker::Discovered(gSaveContext.save.shipSaveInfo.rando);
    const ResolveCheckExit resolve = [&runtime, discovered, reveal = guide && includeUnvisited](s32 index,
                                                                                                RandoRegionId region) {
        return ResolveCheckRoute(runtime, discovered, reveal, index, region);
    };
    const bool shuffledBosses = runtime.HasPool(ComboRando::CrossDungeon::Pool::Boss);
#else
    const ResolveCheckExit resolve = [](s32 index, RandoRegionId) { return CheckExit{ index }; };
    const bool shuffledBosses = false;
#endif
    const ResolveLogicExit resolveExit = [&resolve](s32 index, RandoRegionId region) {
        const auto exit = resolve(index, region);
        return exit.game == MM_GAME ? exit.destination : -1;
    };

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
    if (guide) {
        FillAvailableCheckGuide(start, regions, available, resolve, *guide);
    }
    return available;
}

} // namespace Rando::Logic
