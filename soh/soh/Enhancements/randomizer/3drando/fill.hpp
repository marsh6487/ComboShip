#pragma once

#include "../location_access.h"
#include "../entrance.h"

#include <map>
#include <vector>

// RANDOTODO merge into Logic once Logic is a class passed to logic funtions
struct AvailableCheckEntrance {
    int16_t source;
    RandomizerRegion destination;
    bool discovered;
};

struct AvailableCheckRoute {
    RandomizerRegion region;
    RandoAgeTime ageTime;
    std::vector<AvailableCheckEntrance> entrances;
};

struct AvailableCheckForeignExit {
    int32_t source;
    int32_t targetGame;
    int32_t targetIndex;
    bool discovered;
};

struct GetAccessibleLocationsStruct {
    std::vector<RandomizerCheck> accessibleLocations;
    std::vector<RandomizerRegion> regionPool;
    // Variables for playthrough
    int gsCount;
    int maxGsCount;
    std::vector<LogicVal> buyIgnores;
    std::vector<RandomizerCheck> lateLocations;

    // Variables for search
    std::vector<Rando::ItemLocation*> newItemLocations;
    bool logicUpdated;
    bool resetSphere;

    // Variables For Validating Entrences
    bool haveTimeAccess;
    bool foundTempleOfTime;
    bool validatedStartingRegion;
    bool sphereZeroComplete;
    bool timePassChildDay;
    bool timePassChildNight;
    bool timePassAdultDay;
    bool timePassAdultNight;

    std::vector<RandomizerCheck> itemSphere;
    std::list<Rando::Entrance*> entranceSphere;

    bool checkTrackerSearch = false;
    bool trackerAllowUnvisited = false;
    RandoAgeTime trackerStartingAgeTime = RAT_NONE;
    std::map<const Region*, int16_t> trackerRegionEntrances;
    std::map<RandomizerCheck, int16_t>* trackerCheckEntrances = nullptr;
    std::map<std::pair<const Region*, RandoAgeTime>, std::vector<AvailableCheckEntrance>> trackerRegionRoutes;
    std::map<RandomizerCheck, AvailableCheckRoute>* trackerCheckRoutes = nullptr;
    std::vector<AvailableCheckForeignExit>* trackerForeignExits = nullptr;
#ifdef COMBO_BUILD
    std::map<int16_t, int16_t> trackerNativeOverrides;
#endif

    GetAccessibleLocationsStruct(int _maxGsCount) {
        regionPool = { RR_ROOT };
        gsCount = 0;
        maxGsCount = _maxGsCount;
        logicUpdated = false;
        resetSphere = false;
    }

    void InitLoop() {
        logicUpdated = false;
        for (Rando::ItemLocation* location : newItemLocations) {
            location->ApplyPlacedItemEffect();
        }
        newItemLocations.clear();
        itemSphere.clear();
        entranceSphere.clear();
    }
};

void ClearProgress();
void VanillaFill();
int Fill();
void SetAreas();

#ifdef COMBO_BUILD
// ComboShip: run only Fill()'s confined-placement prefix, leaving free items in itemPool for the
// cross-world fill. See fill.cpp / docs/UPSTREAM_MERGES.md.
void ComboFillConfined();
#endif

std::vector<RandomizerCheck> GetEmptyLocations(std::vector<RandomizerCheck> allowedLocations);

void ProcessRegion(Region* region, GetAccessibleLocationsStruct& gals, RandomizerGet ignore = RG_NONE,
                   bool stopOnBeatable = false, bool addToPlaythrough = false);

std::vector<RandomizerCheck> ReachabilitySearch(const std::vector<RandomizerCheck>& allowedLocations,
                                                RandomizerGet ignore = RG_NONE, bool calculatingAvailableChecks = false,
                                                RandomizerRegion startingRegion = RR_ROOT,
                                                RandoAgeTime startingAgeTime = RAT_NONE);
std::vector<RandomizerCheck> FindAvailableChecks(const std::vector<RandomizerCheck>& allowedLocations,
                                                 RandomizerRegion startingRegion, RandoAgeTime startingAgeTime,
                                                 std::map<RandomizerCheck, int16_t>& discoveredEntrances,
                                                 std::map<RandomizerCheck, AvailableCheckRoute>* routes = nullptr,
                                                 bool allowUnvisited = false,
                                                 std::vector<AvailableCheckForeignExit>* foreignExits = nullptr);

std::vector<RandomizerCheck> GeneratePlaythrough();

bool CheckBeatable(RandomizerGet ignore = RG_NONE);

void ValidateEntrances(bool checkOtherEntranceAccess);

void ValidateEntrances(bool checkPoeCollectorAccess, bool checkOtherEntranceAccess);
