#include "rando/RpgStatsJson.h"
#include "mods/nei_save.h"
#include "mods/combo_rpg.h"
#include <cmath>
#include <cassert>
#include <cstring>
#include <iostream>

using nlohmann::json;
#define ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))
#include "rpg_nei_json_production.inc"
struct TestMagicData {
    uint8_t magic;
    uint8_t magicLevel, isMagicAcquired, isDoubleMagicAcquired;
};
struct TestSave {
    struct {
        TestMagicData playerData;
    } saveInfo;
    struct {
        NeiSaveData nei;
    } shipSaveInfo;
};
static struct {
    TestSave save;
    int16_t magicFillTarget;
    uint8_t fileNum;
} gSaveContext;
static auto& liveSave = gSaveContext.save.shipSaveInfo.nei;
extern "C" NeiSaveData* Nei_Save(void) {
    return &liveSave;
}
static int saves = 0;
static void SaveManager_SaveCurrentForCombo() {
    ++saves;
}
#define IS_RANDO true
#define MM_PD gSaveContext.save.saveInfo.playerData
#define MAGIC_NORMAL_METER 48
#define MAGIC_DOUBLE_METER 96
#define SET_WEEKEVENTREG(x) ((void)0)
enum { RI_PROGRESSIVE_MAGIC, RI_SINGLE_MAGIC, RI_DOUBLE_MAGIC, RI_JUNK };
#include "rpg_mm_sync_production.inc"
#include "rpg_mm_native_magic_production.inc"

static int failures;
static void check(bool ok, const char* name) {
    if (!ok) {
        std::cerr << "FAIL: " << name << '\n';
        ++failures;
    }
}
static bool near(float a, float b) {
    return std::fabs(a - b) < 0.0001f;
}

int main() {
    ComboRpgState state{};
    check(near(ComboRpgState_SpeedMultiplier(&state), 1.0f), "old non-RPG saves keep native speed");
    for (int i = 0; i < COMBO_RPG_COUNT; ++i) {
        state.knownMask |= 1 << i;
        state.enabledMask |= 1 << i;
        state.required[i] = 10;
        state.level[i] = 5;
    }
    state.magicTotal = 100;
    state.quarterHeartsEnabled = 1;
    check(near(ComboRpgState_SpeedMultiplier(&state) * 1.5f, 1.8f), "speed stat stacks with Kokiri Emerald");
    check(ComboRpgState_Defense(&state, -16) == -12, "partial defense reduces incoming damage");
    check(ComboRpgState_Defense(&state, 16) == 16, "defense never reduces healing");
    check(ComboRpgState_Power(&state, 140, 0.25f) == 255, "power critical saturates byte damage");
    check(ComboRpgState_Power(&state, 7, 0.75f) == 7, "failed critical preserves damage");
    check(ComboRpgState_MagicCapacity(&state, 96) == 50, "adjustable magic honors saved cap");
    ComboRpgState nativeAndRpg = state;
    nativeAndRpg.level[COMBO_RPG_MAGIC] = 1;
    ComboRpg::MergeJson(nativeAndRpg, { { "nativeMagicLevel", 1 } });
    check(ComboRpgState_MagicCapacity(&nativeAndRpg, 96) == 58,
          "first native magic tier adds to the earned RPG capacity");
    ComboRpg::MergeJson(nativeAndRpg, { { "nativeMagicLevel", 2 } });
    check(ComboRpgState_MagicCapacity(&nativeAndRpg, 96) == 106,
          "double magic stacks with the full earned RPG contribution");
    ComboRpg::MergeJson(nativeAndRpg, { { "nativeMagicLevel", 1 }, { "magic", { { "level", 2 } } } });
    check(ComboRpgState_MagicCapacity(&nativeAndRpg, 96) == 116,
          "a new stat upgrade grows the meter even with native double magic");
    check(near(ComboRpgState_CrawlMultiplier(&state), 3.0f), "crawl upgrade interpolates to donor maximum");
    check(near(ComboRpgState_MovementBonus(&state, COMBO_RPG_CLIMB) + 2, 4.5f), "climb stat stacks with Goron Ruby");
    check(near(ComboRpgState_MovementBonus(&state, COMBO_RPG_PUSH), 2.5f), "push upgrade interpolates");
    check(ComboRpgState_HeartCount(&state, 0x34) == 4, "quarter-heart capacity displays its partial heart");

    auto wire = ComboRpg::ToJson(state);
    ComboRpgState mm{};
    ComboRpg::MergeJson(mm, wire);
    check(ComboRpg::ToJson(mm) == wire, "all seven counts and saved rules arrive in MM");
    ComboRpg::MergeJson(mm, wire);
    check(ComboRpg::ToJson(mm) == wire, "duplicate handoff never grants twice");
    ApplyMmRpg({ { "rpgStats", wire } });
    check(near(ComboRpg_SpeedMultiplier(), 1.2f) && MM_PD.magic == 50 && MM_PD.isDoubleMagicAcquired,
          "real MM runtime receives speed and adjustable magic capacity");
    MM_PD.magic = 7;
    MM_PD.magicLevel = 2;
    ApplyMmRpg({ { "rpgStats", wire } });
    check(MM_PD.magic == 7 && MM_PD.magicLevel == 2, "duplicate RPG snapshot never refills spent magic");
    ApplyMmRpg({ { "rpgStats", { { "magic", { { "level", 6 } } } } } });
    check(MM_PD.magic == 60 && MM_PD.magicLevel == 0, "next magic stat grants one fill at the new cap");
    ApplyMmRpg({ { "rpgStats", { { "speed", { { "level", 6 } } } } } });
    check(MM_PD.magic == 60, "unrelated partial stat delta never resets magic");
    check(ComboRpg_ApplyDefense(-16) == -12 && ComboRpg_ApplyPower(4, 0.25f) == 8 &&
              near(ComboRpg_CrawlMultiplier(), 3.0f) && near(ComboRpg_ClimbBonus(), 2.5f) &&
              near(ComboRpg_PushBonus(), 2.5f) && ComboRpg_MagicCapacity(96) == 60 && ComboRpg_HeartCount(0x34) == 4,
          "C-facing MM adapters use the saved state for every stat family");
    ComboRpg::MergeJson(mm, { { "speed", { { "level", 1 } } } });
    check(mm.level[COMBO_RPG_SPEED] == 5, "older peer state never loses an upgrade");
    ComboRpg::MergeJson(mm, { { "speed", { { "level", 200 } } } });
    check(mm.level[COMBO_RPG_SPEED] == 10, "incoming level cannot exceed saved seed cap");
    check(mm.level[COMBO_RPG_MAGIC] == 5, "partial delta does not reset other stat families");
    ComboRpg::MergeJson(mm, { { "speed", { { "enabled", false } } } });
    check(near(ComboRpgState_SpeedMultiplier(&mm), 1.0f), "disabled saved setting wins over a retained count");
    ComboRpg::MergeJson(mm, { { "speed", { { "enabled", true }, { "required", 0 } } },
                              { "magic", { { "level", "broken" }, { "required", nullptr } } } });
    check(mm.required[COMBO_RPG_SPEED] == 1 && mm.level[COMBO_RPG_SPEED] == 1,
          "malformed zero cap cannot divide by zero");
    check(mm.level[COMBO_RPG_MAGIC] == 5 && mm.required[COMBO_RPG_MAGIC] == 10,
          "malformed stat values leave valid state intact");

    ComboRpgState partial{};
    ComboRpg::MergeJson(partial, { { "speed", { { "level", 20 } } } });
    ComboRpg::MergeJson(partial, { { "speed", { { "enabled", true }, { "required", 40 } } } });
    check(partial.level[COMBO_RPG_SPEED] == 20 && near(ComboRpgState_SpeedMultiplier(&partial), 1.2f),
          "count-before-settings deltas do not truncate adjustable progress");

    NeiSaveData save{};
    save.comboRpg = state;
    save.comboSpeedUpgrades = state.level[COMBO_RPG_SPEED];
    save.comboSpeedRequired = state.required[COMBO_RPG_SPEED];
    json disk;
    to_json(disk, save);
    NeiSaveData restored{};
    from_json(json::parse(disk.dump()), restored);
    check(ComboRpg::ToJson(restored.comboRpg) == wire, "real MM JSON save preserves RPG settings and counts");
    from_json({ { "comboSpeedUpgrades", 3 }, { "comboSpeedRequired", 10 } }, restored);
    check(near(ComboRpgState_SpeedMultiplier(&restored.comboRpg), 1.12f), "old speed-only saves migrate once");
    from_json(json::object(), restored);
    check(near(ComboRpgState_SpeedMultiplier(&restored.comboRpg), 1.0f) && restored.comboRpg.enabledMask == 0,
          "loading a legacy or new file clears the previous file's RPG state");

    liveSave = {};
    ApplyMmRpg({ { "rpgStats", wire } }); // RPG cap 50 already sets both native ownership flags.
    check(NativeMagicNext() == RI_SINGLE_MAGIC && NativeMagicObtainable(RI_PROGRESSIVE_MAGIC),
          "RPG-derived flags cannot skip the first native magic pickup");
    GiveNativeMagic(NativeMagicNext());
    check(ComboRpg_NativeMagicTier(2) == 1 && MM_PD.magic == 98 && NativeMagicNext() == RI_DOUBLE_MAGIC,
          "native first pickup retains the 50 earned RPG units and advances exactly one tier");
    GiveNativeMagic(NativeMagicNext());
    check(MM_PD.magic == 146 && ComboRpg_MagicCapacity(96) == 146 && !NativeMagicObtainable(RI_PROGRESSIVE_MAGIC),
          "native second pickup adds 96 units in total and stops the native chain");
    GiveNativeMagic(RI_SINGLE_MAGIC);
    check(MM_PD.magic == 146 && ComboRpg_NativeMagicTier(2) == 2,
          "replayed lower concrete native tier cannot demote capacity");
    liveSave = {};
    ApplyMmRpg({ { "rpgStats", wire } });
    GiveNativeMagic(RI_DOUBLE_MAGIC); // The Black Market wildcard grants this concrete item.
    check(MM_PD.magic == 146 && liveSave.comboRpg.level[COMBO_RPG_MAGIC] == 5,
          "market double magic keeps all five RPG levels and their capacity");
    MM_PD.magic = 151; // FleetSync has decoded the snapshot's remaining amount.
    ApplyMmRpg({ { "rpgStats", { { "magic", { { "level", 7 } } } } }, { "vitals", { { "magic", 151 } } } });
    check(MM_PD.magic == 151 && gSaveContext.magicFillTarget == 151 && ComboRpg_MagicCapacity(96) == 166,
          "new stats and an explicit remaining amount can arrive in the same snapshot");
    const json maximum = { { "magic", { { "level", 10 } } } };
    ApplyMmRpg({ { "rpgStats", maximum } });
    check(MM_PD.magic == 196 && ComboRpg_MagicCapacity(96) == 196,
          "later RPG pickups can extend an adjustable meter to 196 without overflowing");
    MM_PD.magic = 170;
    ApplyMmRpg({ { "rpgStats", maximum } });
    check(MM_PD.magic == 170, "replayed snapshots preserve spent magic above the old signed limit");
    to_json(disk, liveSave);
    from_json(disk, restored);
    check(restored.comboRpg.nativeMagicLevel == 2 && ComboRpgState_MagicCapacity(&restored.comboRpg, 0) == 196,
          "market tier and RPG upgrades survive the real MM JSON round trip");
    TestSave migration{};
    migration.saveInfo.playerData.isMagicAcquired = migration.saveInfo.playerData.isDoubleMagicAcquired = 1;
    MigrateMmMagic({ { "shipSaveInfo", { { "nei", { { "comboRpg", { { "nativeMagicLevel", 0 } } } } } } } }, migration);
    check(migration.shipSaveInfo.nei.comboRpg.nativeMagicLevel == 0,
          "new RPG saves never infer native magic from RPG-derived flags");
    MigrateMmMagic({ { "shipSaveInfo", { { "nei", json::object() } } } }, migration);
    check(migration.shipSaveInfo.nei.comboRpg.nativeMagicLevel == 2,
          "legacy MM save retains the native capacity it had before the RPG bridge");

    // A native-first snapshot (even with zero RPG items) must earn exactly
    // one native bar and later stack custom RPG units onto it.
    gSaveContext = {};
    ComboRpgState custom{};
    custom.knownMask = custom.enabledMask = 1 << COMBO_RPG_MAGIC;
    custom.required[COMBO_RPG_MAGIC] = 12;
    custom.magicTotal = 192; // a 240-unit cap with one 48-unit native tier
    custom.nativeMagicLevel = 1;
    MM_ApplyRpgMagicProgress(0, &custom);
    check(MM_PD.magic == 48 && ComboRpg_MagicCapacity(0) == 48, "native-first immediate mirror fills a real first bar");
    MM_PD.magic = 17;
    const int saveCount = saves;
    MM_ApplyRpgMagicProgress(0, &custom);
    check(MM_PD.magic == 17 && saves == saveCount, "native-first mirror is idempotent");
    custom.level[COMBO_RPG_MAGIC] = 12;
    MM_ApplyRpgMagicProgress(0, &custom);
    check(MM_PD.magic == 240 && ComboRpg_MagicCapacity(0) == 240,
          "maximum configured capacity fills above the old 196-unit limit");
    MM_PD.magic = 231;
    MM_ApplyRpgMagicProgress(0, &custom);
    check(MM_PD.magic == 231, "replay at 240 preserves spent magic");
    to_json(disk, liveSave);
    from_json(disk, restored);
    check(restored.comboRpg.magicTotal == 192 && ComboRpgState_MagicCapacity(&restored.comboRpg, 0) == 240,
          "custom stat contribution survives real MM save reload");
    GiveNativeMagic(RI_DOUBLE_MAGIC);
    check(MM_PD.magic == UINT8_MAX && ComboRpg_MagicCapacity(0) == UINT8_MAX,
          "unexpected second native tier saturates rather than wrapping the unsigned save byte");
    check(ComboRpgMagic_ComposeCapacity(8, 8, 0, 0) == 96,
          "zero/missing configured RPG contribution retains the old default");
    if (!failures)
        std::cout << "PASS: RPG caps, all stat formulas, partial sync, idempotency and MM save migration\n";
    return failures != 0;
}
