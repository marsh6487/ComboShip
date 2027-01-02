#include "rando/SharedItems.h"
#include "rando/CrossWorldRando.h"
#include "rando/CrossDungeonCoordinator.h"
#include "rando/CrossRupeeReward.h"
#include "rando/RpgStats.h"
#include <mutex>
#include <atomic>
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <algorithm>
#include <string_view>
static int g_comboCompletionSlot = -1, g_MmSaveInMemorySlot = -1;
static bool Combo_PreserveStartupMmState() {
    return true;
}
static void Combo_CompleteStartupReceipt(int, bool) {
}
static uint32_t g_sharedMask = 0;
static bool g_sharedReconcilePending = false;
static int tiers[2][ComboRando::SF_COUNT] = {}, raises = 0;
static bool ComboIsValidSlot(int slot) {
    return slot >= 0 && slot < 3;
}
static int getOot(int f) {
    return tiers[0][f];
}
static int getMm(int f) {
    return tiers[1][f];
}
static void raiseOot(int f, int tier) {
    ++raises;
    tiers[0][f] = tier;
}
static void raiseMm(int f, int tier) {
    ++raises;
    tiers[1][f] = std::min(tier, ComboRando::SharedFamilyByIndex(f).mmTierCap);
}
static auto SOH_GetSharedTier = getOot;
static auto MM_GetSharedTier = getMm;
static auto SOH_RaiseSharedTier = raiseOot;
static auto MM_RaiseSharedTier = raiseMm;
static int ootMagicLevel = 0, mmMagicLevel = 0;
static bool getRpgMagicProgress(int slot, ComboRpgState* progress) {
    assert(slot == g_comboCompletionSlot);
    progress->level[COMBO_RPG_MAGIC] = ootMagicLevel;
    return ootMagicLevel != 0;
}
static void applyRpgMagicProgress(int slot, const ComboRpgState* progress) {
    assert(slot == g_MmSaveInMemorySlot);
    mmMagicLevel = progress->level[COMBO_RPG_MAGIC];
}
static auto SOH_GetRpgMagicProgress = getRpgMagicProgress;
static auto MM_ApplyRpgMagicProgress = applyRpgMagicProgress;
static void (*SOH_GetCurrentPlayerName)(unsigned char*) = nullptr;
static void (*MM_SetCheckPrices)(const char*) = nullptr;
static nlohmann::json mmSettings = { { "menuSetting", 9 } }, settingsAtSave;
static int ritoPreference = 0;
static int readRitoPreference() {
    return ritoPreference;
}
static const char* dumpSettings() {
    static std::string snapshot;
    snapshot = mmSettings.dump();
    return snapshot.c_str();
}
static void restoreSettings(const char* settings) {
    mmSettings = nlohmann::json::parse(settings);
}
static auto MM_DumpRandoSettings = dumpSettings;
static auto MM_RestoreRandoSettings = restoreSettings;
static int saveResult = -1;
static int saveCalls = 0;
static int initSave(int, const char*, const unsigned char*) {
    ++saveCalls;
    settingsAtSave = mmSettings;
    return saveResult;
}
static auto MM_InitRandoSaveFile = initSave;
// Exercise the real launcher's new save-binding dependency with the production coordinator.
// This fixture owns no graph/oracle host; only the seed-bound runtime setter is needed here.
static ComboRando::CrossDungeon::Coordinator g_CrossDungeons;
static nlohmann::json runtimeSeeds[2];
static int runtimeCalls = 0;
static int setRuntimeSeed(int game, const char* raw) {
    auto seed = nlohmann::json::parse(raw);
    ComboRando::CrossDungeon::Decode(seed);
    runtimeSeeds[game] = std::move(seed);
    ++runtimeCalls;
    return 1;
}
static int crossGrants = 0;
static void grantOot(const char* item) {
    ++crossGrants;
    if (std::string_view(item) == "Magic Stat Upgrade")
        ++ootMagicLevel;
    else
        tiers[0][ComboRando::SF_GORON_MASK] = 1;
}
static void grantMm(const char*) {
    ++crossGrants;
}
static void (*SOH_GrantCrossItem)(const char*) = grantOot;
static void (*MM_GrantCrossItem)(const char*) = grantMm;
// Currency delivery has dedicated wallet/bank tests. Leave the optional DLL seams
// unbound here to exercise the existing shared-item delivery paths.
static int (*SOH_CreditCrossRupees)(int, int) = nullptr;
static int (*MM_CreditCrossRupees)(int, int) = nullptr;
static void (*MM_DepositCrossRupees)(int, int, bool) = nullptr;
static void Combo_OnTriforceProgress(int, int) {
}
namespace ComboAnchor {
static std::atomic<bool> sResyncPending{ false };
static std::atomic<int> sActiveGame{ 0 };
} // namespace ComboAnchor
static int bossRewardDrains = 0;
// The boss reward transaction itself is exercised by boss_launcher_behavior_test.py.
static void Combo_DrainBossWarpReward(int slot, int foreground) {
    assert(slot == g_comboCompletionSlot && foreground == ComboAnchor::sActiveGame.load());
    ++bossRewardDrains;
}
static void (*SOH_Anchor_RequestResync)() = nullptr;
static void (*MM_Anchor_RequestResync)() = nullptr;
static int pumpFamily = ComboRando::SF_GORON_MASK;
static void pumpOot() {
    tiers[0][pumpFamily] = 1;
}
static void pumpMm() {
    tiers[1][pumpFamily] = 1;
}
static void (*SOH_Anchor_PumpDormant)() = pumpOot;
static void (*MM_Anchor_PumpDormant)() = pumpMm;
// This file is produced from the real launcher functions at test execution; no implementation copy.
#include "combo_shared_runtime_functions.h"
static void check(bool ok, const char* what) {
    if (!ok)
        throw std::runtime_error(what);
}
int main() {
    g_comboCompletionSlot = 1;
    g_sharedMask = 1u << ComboRando::SF_BOW;
    for (int slot : { -1, 0, 2, 3, 0xFE, 0xFF }) {
        Combo_OnSharedChanged(0, slot);
        check(!g_sharedReconcilePending, "foreign slot or sentinel must not schedule shared reconcile");
    }
    Combo_OnSharedChanged(2, 1);
    check(!g_sharedReconcilePending, "unknown game must not schedule shared reconcile");
    Combo_OnSharedChanged(0, 1);
    check(g_sharedReconcilePending, "loaded-slot pickup schedules shared reconcile");
    tiers[0][ComboRando::SF_BOW] = 1;
    g_MmSaveInMemorySlot = 0;
    Combo_SharedReconcileNow();
    Combo_SharedTick();
    check(raises == 0 && bossRewardDrains == 0, "stale dormant slot must never receive an item or boss reward");
    g_MmSaveInMemorySlot = 1;
    Combo_SharedTick();
    check(bossRewardDrains == 1, "matching dormant slot allows the boss reward queue to drain");
    check(raises == 1 && tiers[1][ComboRando::SF_BOW] == 1, "matching dormant slot receives exactly one missing tier");
    Combo_SharedReconcileNow();
    check(raises == 1, "repeated reconciliation cannot add a progressive tier");
    g_sharedMask = 1u << ComboRando::SF_BOMBCHU_BAG;
    tiers[1][ComboRando::SF_BOMBCHU_BAG] = 1;
    Combo_SharedReconcileNow();
    check(raises == 1 && tiers[0][ComboRando::SF_BOMBCHU_BAG] == 0, "one-way family never raises OOT from MM");
    const auto userSettings = mmSettings;
    nlohmann::json seed = {
        { "mm", { { "placements", nlohmann::json::object() }, { "settings", { { "seedSetting", 7 } } } } }
    };
    g_MmSaveInMemorySlot = -1;
    check(!Combo_WriteMMSaveForSlot(1, seed) && g_MmSaveInMemorySlot == -1,
          "failed MM creation must not claim residency");
    check(settingsAtSave == seed["mm"]["settings"] && mmSettings == userSettings,
          "failed MM creation must use seed settings and restore the user's menu");
    saveResult = 0;
    check(Combo_WriteMMSaveForSlot(1, seed) && g_MmSaveInMemorySlot == 1, "successful MM creation binds the real slot");
    check(settingsAtSave == seed["mm"]["settings"] && mmSettings == userSettings,
          "successful MM creation must use seed settings and restore the user's menu");
    SOH_ReadComboRitoMaskPreference = readRitoPreference;
    SOH_ReadComboMagicMirrorPreference = [] { return 1; };
    check(Combo_UserRandoSettingsSnapshot(nullptr).empty(), "preference readers must preserve an absent native dump");
    for (int preference : { 0, 1 }) {
        ritoPreference = preference;
        auto expectedSettings = userSettings;
        expectedSettings[ComboRando::RitoMaskSettings::SharedCvar] = preference;
        expectedSettings[ComboRando::MagicMirrorSettings::SharedCvar] = 1;
        auto preferenceSeed = seed;
        preferenceSeed["mm"]["settings"][ComboRando::RitoMaskSettings::SharedCvar] = 1 - preference;
        for (int result : { -1, 0 }) {
            mmSettings = userSettings;
            saveResult = result;
            check(Combo_WriteMMSaveForSlot(1, preferenceSeed) == (result == 0),
                  "Rito preference restoration must preserve native save success and failure");
            check(settingsAtSave == preferenceSeed["mm"]["settings"],
                  "MM save creation must use frozen seed settings when the Rito menu choice differs");
            check(mmSettings == expectedSettings,
                  "MM save creation must restore the current Rito choice and independent Mirror preference");
        }
    }
    SOH_ReadComboRitoMaskPreference = nullptr;
    SOH_ReadComboMagicMirrorPreference = nullptr;
    mmSettings = userSettings;
    check(runtimeCalls == 0, "legacy MM creation must require no cross-dungeon host exports");
    g_CrossDungeons.hosts[0].SetRuntimeSeed = [](const char* raw) { return setRuntimeSeed(0, raw); };
    g_CrossDungeons.hosts[1].SetRuntimeSeed = [](const char* raw) { return setRuntimeSeed(1, raw); };
    auto routedSeed = seed;
    routedSeed["crossDungeonEntrances"] = ComboRando::CrossDungeon::GenerateSeed(
        { { "oot:test", { 0, 1 }, { 0, 2 }, { 0, 3 } }, { "mm:test", { 1, 4 }, { 1, 5 }, { 1, 6 } } }, 42);
    check(Combo_WriteMMSaveForSlot(1, routedSeed), "cross-dungeon seed must remain usable by MM save creation");
    check(runtimeSeeds[0] == routedSeed["crossDungeonEntrances"] && runtimeSeeds[1] == runtimeSeeds[0],
          "MM creation binds both runtime hosts to the seed passed to the real writer");
    auto malformedSeed = routedSeed;
    malformedSeed["crossDungeonEntrances"]["version"] = 999;
    const int savesBeforeRejection = saveCalls;
    check(!Combo_WriteMMSaveForSlot(1, malformedSeed) && saveCalls == savesBeforeRejection,
          "invalid bound routing must reject MM creation before native save mutation");
    check(runtimeSeeds[0].is_null() && runtimeSeeds[1].is_null(),
          "rejected slot binding clears the previous slot's routing in both hosts");
    check(Combo_WriteMMSaveForSlot(1, routedSeed) && Combo_WriteMMSaveForSlot(1, seed),
          "valid routed and legacy seeds remain usable after a rejected bind");
    check(runtimeSeeds[0].is_null() && runtimeSeeds[1].is_null(),
          "legacy MM creation clears a previously enabled slot's routing");
    g_sharedMask = 1u << ComboRando::SF_GORON_MASK;
    g_sharedReconcilePending = false;
    ResetCrossItemDedupForSeed(42);
    DeliverCrossItem(0, "Goron Mask", "mm:Mask Chest");
    check(crossGrants == 1 && g_sharedReconcilePending,
          "save-direct foreign native mask grant must queue shared reconcile for the launcher slot");
    Combo_SharedTick();
    check(tiers[1][ComboRando::SF_GORON_MASK] == 1, "foreign native mask reaches MM without a game transition");
    g_sharedReconcilePending = false;
    DeliverCrossItem(0, "Goron Mask", "mm:Mask Chest");
    check(crossGrants == 1 && !g_sharedReconcilePending, "duplicate cross delivery grants and schedules nothing");
    SOH_GrantCrossItem = nullptr;
    DeliverCrossItem(0, "Goron Mask", "mm:Retry Chest");
    check(crossGrants == 1 && !g_sharedReconcilePending,
          "missing grant callback must not schedule shared reconciliation");
    SOH_GrantCrossItem = grantOot;
    DeliverCrossItem(0, "Goron Mask", "mm:Retry Chest");
    check(crossGrants == 2 && g_sharedReconcilePending,
          "unavailable grant callback must not consume the check dedup key");
    tiers[0][ComboRando::SF_GORON_MASK] = tiers[1][ComboRando::SF_GORON_MASK] = 0;
    g_sharedReconcilePending = false;
    ComboAnchor::sActiveGame = 1;
    PumpDormant();
    check(g_sharedReconcilePending, "Anchor pump must schedule native shared items received by dormant OOT");
    Combo_SharedTick();
    check(tiers[1][ComboRando::SF_GORON_MASK] == 1, "dormant OOT network mask reaches active MM");
    pumpFamily = ComboRando::SF_ZORA_MASK;
    g_sharedMask = 1u << pumpFamily;
    g_sharedReconcilePending = false;
    ComboAnchor::sActiveGame = 0;
    PumpDormant();
    check(g_sharedReconcilePending, "Anchor pump must schedule native shared items received by dormant MM");
    Combo_SharedTick();
    check(tiers[0][pumpFamily] == 1, "dormant MM network mask reaches active OOT");
    g_sharedReconcilePending = false;
    MM_Anchor_PumpDormant = nullptr;
    PumpDormant();
    check(!g_sharedReconcilePending, "absent dormant pump must not schedule shared reconcile");
    g_sharedMask = 0;
    ComboAnchor::sActiveGame = 1;
    const int slot = g_comboCompletionSlot;
    g_MmSaveInMemorySlot = 0;
    DeliverCrossItem(0, "Magic Stat Upgrade", "mm:Magic Chest");
    Combo_SharedTick();
    check(ootMagicLevel == 1 && mmMagicLevel == 0 && g_sharedReconcilePending,
          "dormant OoT grants one stat and a stale MM slot cannot receive it");
    g_MmSaveInMemorySlot = slot;
    Combo_SharedTick();
    check(mmMagicLevel == 1 && !g_sharedReconcilePending,
          "MM-first receives its magic without a switch or any optional shared families");
    DeliverCrossItem(0, "Magic Stat Upgrade", "mm:Magic Chest");
    Combo_SharedTick();
    check(ootMagicLevel == 1 && mmMagicLevel == 1, "a duplicate check cannot advance either magic stat");
    mmMagicLevel = 0;
    Combo_SharedReconcileNow();
    check(mmMagicLevel == 1, "slot binding repairs saves with unmirrored RPG magic");
    std::cout << "combo shared launcher slot and cross-delivery checks passed\n";
}
