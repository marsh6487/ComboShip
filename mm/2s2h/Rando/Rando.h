#ifndef RANDO_H
#define RANDO_H

#include "../../../combo/ComboGameMode.h"

#include "StaticData/StaticData.h"
#ifdef COMBO_BUILD
#include "../../../combo/rando/StartupCheckReceipt.h"
#endif
#include "Types.h"
#include "variables.h"

#define IS_RANDO (gSaveContext.save.shipSaveInfo.saveType == SAVETYPE_RANDO)
#define RANDO_SAVE_CHECKS gSaveContext.save.shipSaveInfo.rando.randoSaveChecks
#define RANDO_SAVE_OPTIONS gSaveContext.save.shipSaveInfo.rando.randoSaveOptions
#define RANDO_EVENTS (::Rando::Logic::CurrentEventFlags())

// Sheikah Sensor rune: the five wished-for items, consulted in slot order. Each CVar holds a
// RandoItemId outright, so the menu writes exactly what the rune reads.
#define SENSOR_DESIRE_SLOTS 5
#define CVAR_SENSOR_DESIRE_PREFIX "gNei.SensorDesire"

namespace Rando {

namespace Logic {
using EventFlags = u8[RE_MAX];
inline thread_local EventFlags* eventFlagsOverride = nullptr;

inline EventFlags& CurrentEventFlags() {
    return eventFlagsOverride ? *eventFlagsOverride : gSaveContext.save.shipSaveInfo.rando.randoEvents;
}
} // namespace Logic

inline constexpr bool IsStartingRewardCheck(RandoCheckId check) {
    return check == RC_STARTING_ITEM_DEKU_MASK || check == RC_STARTING_ITEM_SONG_OF_HEALING;
}

// Scoped native inventory probes must not emit real acquisition side effects.
extern thread_local bool gItemGrantSimulation;

void Init();
void DrawItem(RandoItemId randoItemId, RandoCheckId randoCheckId = RC_UNKNOWN, Actor* actor = nullptr);
// CheckQueue has already resolved/frozen this award; do not consult changed inventory again.
void DrawResolvedItem(RandoItemId randoItemId, RandoCheckId randoCheckId, Actor* actor);
// randoCheckId is only for naming: junk, traps and (in combo) foreign items resolve their display
// name from the CHECK, so a give that omits it toasts the sentinel's name instead of the real one.
void GiveItem(RandoItemId randoItemId, RandoCheckId randoCheckId = RC_UNKNOWN);
#ifdef COMBO_BUILD
// ComboShip: freeze a foreign check's model at the tier it grants, before the cross-grant that
// follows mutates OOT's dormant save and a live re-resolve flips the held-up model next frame.
void LatchComboForeign(RandoCheckId randoCheckId);
// A durable receipt names its already-awarded concrete owner tier; no check or conversion.
void DrawFrozenForeignItem(const CwStartupReceipt& receipt, Actor* actor);
uint8_t ComboForeignMessageIcon(RandoCheckId randoCheckId);
// ComboShip: junk rotation pool minus RI_NONE, dumped for the combo generator's junk bake.
std::vector<RandoItemId> ComboJunkPool();
// ComboShip: resolved tier name for a latched (frozen) / live-previewed foreign check, or NULL.
const char* ComboForeignLatchedName(RandoCheckId randoCheckId);
const char* ComboForeignLiveName(RandoCheckId randoCheckId);
#endif
// ComboShip: a small key lives in TWO counters — inventory.dungeonKeys and the rando mirror that
// logic's KEY_COUNT reads — and both are -1 when fresh. Normalize each sentinel independently before
// bumping, so a pre-existing desync heals instead of leaving the mirror permanently one behind.
inline void AddSmallKey(s32 dungeonSceneIndex) {
    s8& inventory = DUNGEON_KEY_COUNT(dungeonSceneIndex);
    s8& mirror = gSaveContext.save.shipSaveInfo.rando.foundDungeonKeys[dungeonSceneIndex];
    inventory = (s8)((inventory < 0 ? 0 : inventory) + 1);
    mirror = (s8)((mirror < 0 ? 0 : mirror) + 1);
}
// ComboShip: Skeleton Key's per-dungeon small-key maxima, shared with the headless oracle give.
struct SkeletonKeyCount {
    s32 dungeonSceneIndex;
    s8 count;
};
inline constexpr SkeletonKeyCount skeletonKeyCounts[] = {
    { DUNGEON_SCENE_INDEX_WOODFALL_TEMPLE, 1 },
    { DUNGEON_SCENE_INDEX_SNOWHEAD_TEMPLE, 3 },
    { DUNGEON_SCENE_INDEX_GREAT_BAY_TEMPLE, 1 },
    { DUNGEON_SCENE_INDEX_STONE_TOWER_TEMPLE, 4 },
};
#ifdef COMBO_BUILD
// ComboShip: set while GiveItem delivers into a dormant MM save (gPlayState==NULL).
extern bool gComboDormantGive;
#endif
void RemoveItem(RandoItemId randoItemId);
RandoItemId CurrentJunkItem(RandoCheckId randoCheckId = RC_UNKNOWN);
RandoItemId CurrentTrapItem(RandoCheckId randoCheckId = RC_UNKNOWN);
bool IsItemObtainable(RandoItemId randoItemId, RandoCheckId randoCheckId = RC_UNKNOWN);
RandoItemId ConvertItem(RandoItemId randoItemId, RandoCheckId randoCheckId = RC_UNKNOWN);
// Visual container category after ConvertItem resolves owned/unavailable items.
// Door keys use SMALL_KEY without changing native gameplay types. A ComboShip
// foreign check resolves its real cross-game category behind the junk sentinel.
RandoItemType GetItemTypeForCheck(RandoItemId randoItemId, RandoCheckId randoCheckId = RC_UNKNOWN);
RandoCheckId FindItemPlacement(RandoItemId randoItemId);
// Like GetLocationNameForHint(FindItemPlacement(id)); on ComboShip builds, falls back to the combo
// foreign map when the item was cross-placed into OOT instead of an MM check.
std::string GetItemLocationHintName(RandoItemId randoItemId, bool exact);

// Same answer when the caller already knows the check. Use this in EVERY hint that shows a place,
// rather than calling StaticData::GetLocationNameForHint directly.
std::string GetHintLocationText(RandoItemId randoItemId, RandoCheckId randoCheckId, bool exact = false);
void RegisterMenu();

std::vector<RandoItemId> GetComputedStartingItems(RandoSaveInfo& randoSaveInfo);
void GrantStartingItems();
std::vector<RandoItemId> GetStartingItemsFromSpoiler(nlohmann::json& spoiler);
void SetStartingItemsInSpoiler(nlohmann::json& spoiler, std::vector<RandoItemId>& startingItems);
std::vector<RandoItemId> GetStartingItemsFromSave(RandoSaveInfo& randoSaveInfo);
void SetStartingItemsInSave(RandoSaveInfo& randoSaveInfo, std::vector<RandoItemId>& startingItems);
std::vector<RandoItemId> GetStartingItemsFromConfig();
void SetStartingItemsInConfig(std::vector<RandoItemId>& startingItems);

std::vector<RandoItemId> GetDefaultSariaPriorityItems();
std::vector<RandoItemId> GetSariaPriorityItemsFromSpoiler(nlohmann::json& spoiler);
void SetSariaPriorityItemsInSpoiler(nlohmann::json& spoiler, std::vector<RandoItemId>& priorityItems);
std::vector<RandoItemId> GetSariaPriorityItemsFromSave(RandoSaveInfo& randoSaveInfo);
void SetSariaPriorityItemsInSave(RandoSaveInfo& randoSaveInfo, std::vector<RandoItemId>& priorityItems);
std::vector<RandoItemId> GetSariaPriorityItemsFromConfig();
void SetSariaPriorityItemsInConfig(std::vector<RandoItemId>& priorityItems);
std::vector<RandoItemId> GetSariaPriorityItemCandidates();

std::vector<RandoCheckId> GetExcludedChecksFromConfig();
void SetExcludedChecksInConfig(std::vector<RandoCheckId>& excludedChecks);

std::vector<RandoCheckId> FindMultiItemPlacement(RandoItemId randoItemId);

} // namespace Rando

#endif
