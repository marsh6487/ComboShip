#include "rando/RpgStatsJson.h"
#include "rando/RpgMagicConfig.h"
#include <array>
#include <cmath>
#include <iostream>
#include <map>

#define RANDO_ENUM_BEGIN(name) enum name {
#define RANDO_ENUM_ITEM(name, ...) name,
#define RANDO_ENUM_END(name) \
    }                        \
    ;
#include "soh/Enhancements/randomizer/randomizerEnums/RandomizerSettingKey.h"
#include "soh/Enhancements/randomizer/randomizerEnums/RandomizerGet.h"
#undef RANDO_ENUM_BEGIN
#undef RANDO_ENUM_ITEM
#undef RANDO_ENUM_END

enum { RO_ITEM_POOL_PLENTIFUL, RO_ITEM_POOL_BALANCED, RO_ITEM_POOL_SCARCE, RO_ITEM_POOL_MINIMAL };

struct TestOption {
    uint8_t value = 0;
    uint8_t Get() {
        return value;
    }
    operator bool() const {
        return value != 0;
    }
};
namespace Rando {
struct Context {
    TestOption options[RSK_MAX];
    TestOption& GetOption(RandomizerSettingKey key) {
        return options[key];
    }
    static Context* GetInstance() {
        static Context context;
        return &context;
    }
};
} // namespace Rando
struct PlayState {};
struct StatSave {
    uint8_t quarterHearts, defenseUpgrades, speedUpgrades, powerUpgrades, magicStatUpgrades;
    uint8_t crawlSpeedUpgrades, climbSpeedUpgrades, pushSpeedUpgrades;
    uint8_t comboNativeMagicLevel;
};
static struct {
    struct {
        struct {
            struct {
                StatSave randomizer;
            } data;
        } quest;
    } ship;
    int16_t health = 0x30, healthCapacity = 0x30, magicFillTarget = 0;
    uint8_t magic = 0, magicLevel = 0, isMagicAcquired = 0, isDoubleMagicAcquired = 0, fileNum = 0;
} gSaveContext;
using s16 = int16_t;
using u8 = uint8_t;
static bool isRando = true;
#define IS_RANDO isRando
#define RAND_GET_OPTION(key) Rando::Context::GetInstance()->GetOption(key)
#define FULL_HEART_HEALTH 16
#define MAGIC_NORMAL_METER 48
#define MAGIC_DOUBLE_METER 96
#define MIN(a, b) ((a) < (b) ? (a) : (b))
static int fills;
void ApplyRpgFillTarget(bool* should, int16_t* target);
static void Magic_Fill(PlayState*) {
    ++fills;
    bool nativeTarget = true;
    if (IS_RANDO && RAND_GET_OPTION(RSK_MAGIC_STAT_UPGRADE)) {
        ApplyRpgFillTarget(&nativeTarget, &gSaveContext.magicFillTarget);
    }
    if (nativeTarget) {
        gSaveContext.magicFillTarget = (gSaveContext.isDoubleMagicAcquired + 1) * MAGIC_NORMAL_METER;
    }
}
static std::map<RandomizerGet, std::array<int, 4>> pool;
static void AddItemToPool(RandomizerGet item, int plentiful, int balanced, int scarce, int minimal, bool) {
    pool[item] = { plentiful, balanced, scarce, minimal };
}
#include "rpg_soh_bridge_production.inc"

static int failures;
static void check(bool ok, const char* message) {
    if (!ok) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

int main() {
    auto ctx = Rando::Context::GetInstance();
    const RandomizerGet items[] = { RG_DEFENSE_UPGRADE,    RG_SPEED_UPGRADE,       RG_POWER_UPGRADE,
                                    RG_MAGIC_STAT_UPGRADE, RG_CRAWL_SPEED_UPGRADE, RG_CLIMB_SPEED_UPGRADE,
                                    RG_PUSH_SPEED_UPGRADE };
#define SET_RULES(key)                                \
    ctx->GetOption(RSK_##key).value = 1;              \
    ctx->GetOption(RSK_##key##_ADJUSTABLE).value = 1; \
    ctx->GetOption(RSK_##key##_TOTAL).value = 19;     \
    ctx->GetOption(RSK_##key##_REQUIRED).value = 24;
    SET_RULES(DEFENSE_UPGRADE)
    SET_RULES(SPEED_UPGRADE)
    SET_RULES(POWER_UPGRADE)
    SET_RULES(MAGIC_STAT_UPGRADE)
    SET_RULES(CRAWL_SPEED_UPGRADE)
    SET_RULES(CLIMB_SPEED_UPGRADE)
    SET_RULES(PUSH_SPEED_UPGRADE)
#undef SET_RULES
    ctx->GetOption(RSK_QUARTER_HEART).value = 1;
    GenerateRpgPool();
    for (auto item : items)
        check(pool[item] == std::array<int, 4>{ 20, 20, 20, 20 }, "saved totals generate all seven RPG pools");
    for (auto item : items)
        for (int i = 0; i < 3; ++i)
            GiveRpg(nullptr, item);
    GiveRpg(nullptr, RG_QUARTER_HEART);
    nlohmann::json shared;
    FleetRpg::Extract(shared);
    ComboRpgState mm{};
    ComboRpg::MergeJson(mm, shared.at("rpgStats"));
    for (int i = 0; i < COMBO_RPG_COUNT; ++i)
        check(mm.level[i] == 3 && mm.required[i] == 5 && ComboRpgState_Enabled(&mm, i),
              "production OoT pickups export saved caps and levels to MM");
    check(mm.magicTotal == 100 && mm.quarterHeartsEnabled && gSaveContext.healthCapacity == 0x34 && fills == 3,
          "adjustable magic and quarter hearts cross from the donor settings");
    FleetRpg::Apply({ { "rpgStats", ComboRpg::ToJson(mm) } });
    check(gSaveContext.ship.quest.data.randomizer.speedUpgrades == 3,
          "returning an MM snapshot does not grant a second stat item");
    for (auto item : items)
        for (int i = 0; i < 20; ++i)
            GiveRpg(nullptr, item);
    FleetRpg::Extract(shared);
    ComboRpg::MergeJson(mm, shared.at("rpgStats"));
    for (int i = 0; i < COMBO_RPG_COUNT; ++i)
        check(mm.level[i] == 5, "extra pool copies stop at the saved required cap");
    FleetRpg::Apply({ { "rpgStats", { { "speed", { { "enabled", false }, { "required", 1 }, { "level", 80 } } } } } });
    check(FleetRpg::Read().required[COMBO_RPG_SPEED] == 5 && gSaveContext.ship.quest.data.randomizer.speedUpgrades == 5,
          "MM metadata cannot override the OoT seed or exceed its cap");
    gSaveContext.ship.quest.data.randomizer.magicStatUpgrades = 1;
    FleetRpg::Apply({ { "rpgStats", { { "nativeMagicLevel", 1 } } } });
    check(gSaveContext.magic == 68 && gSaveContext.ship.quest.data.randomizer.comboNativeMagicLevel == 1,
          "MM native first magic tier adds 48 to OoT's 20 earned RPG units");
    FleetRpg::Apply({ { "rpgStats", { { "nativeMagicLevel", 2 } } } });
    check(gSaveContext.magic == 116, "MM native double magic stacks with OoT RPG capacity");
    gSaveContext.magic = 7;
    FleetRpg::Apply({ { "rpgStats", { { "nativeMagicLevel", 2 } } } });
    check(gSaveContext.magic == 7, "returning native tier snapshot cannot refill OoT twice");
    GiveRpg(nullptr, RG_MAGIC_STAT_UPGRADE);
    check(gSaveContext.magicFillTarget == 136 && gSaveContext.ship.quest.data.randomizer.magicStatUpgrades == 2,
          "real stat pickup adds exactly one RPG level to the stacked capacity");
    gSaveContext.magic = 129; // FleetSync has decoded the snapshot's remaining amount.
    FleetRpg::Apply({ { "rpgStats", { { "magic", { { "level", 3 } } } } }, { "vitals", { { "magic", 129 } } } });
    const auto received = FleetRpg::Read();
    check(gSaveContext.magic == 129 && gSaveContext.magicFillTarget == 129 &&
              ComboRpgState_MagicCapacity(&received, 0) == 156,
          "cross-game snapshot resizes the meter while carrying the peer's spent amount");
    FleetRpg::Extract(shared);
    ComboRpg::MergeJson(mm, shared.at("rpgStats"));
    check(mm.nativeMagicLevel == 2,
          "native magic tier returns from OoT without either tier or pickup increasing again");
    ctx->GetOption(RSK_SPEED_UPGRADE).value = 0;
    gSaveContext.ship.quest.data.randomizer.speedUpgrades = 0;
    FleetRpg::Apply({ { "rpgStats", { { "speed", { { "level", 5 } } } } } });
    check(gSaveContext.ship.quest.data.randomizer.speedUpgrades == 0, "disabled seed stat ignores stale peer counters");
    pool.clear();
    GenerateRpgPool();
    check(pool.count(RG_SPEED_UPGRADE) == 0, "disabled RPG setting removes items from generation");
    // Foreign/shared native grants must retain their full capacity even when
    // OoT's own pool substitutes fractional RPG magic for native magic items.
    for (int nativeFirst = 0; nativeFirst < 2; ++nativeFirst) {
        for (int tier = 1; tier <= 2; ++tier) {
            gSaveContext = {};
            if (!nativeFirst)
                GiveRpg(nullptr, RG_MAGIC_STAT_UPGRADE);
            const int priorLevel = gSaveContext.ship.quest.data.randomizer.magicStatUpgrades;
            gSaveContext.magicLevel = 1;
            GiveNativeOotMagic(nullptr, tier == 1 ? RG_MAGIC_SINGLE : RG_MAGIC_DOUBLE);
            check(gSaveContext.ship.quest.data.randomizer.comboNativeMagicLevel == tier &&
                      gSaveContext.magicLevel == 0 &&
                      gSaveContext.ship.quest.data.randomizer.magicStatUpgrades == priorLevel &&
                      gSaveContext.magicFillTarget == tier * MAGIC_NORMAL_METER + priorLevel * 20,
                  "native OoT grant resizes the meter immediately and preserves the earned RPG count");
            GiveRpg(nullptr, RG_MAGIC_STAT_UPGRADE);
            check(gSaveContext.magicFillTarget == tier * MAGIC_NORMAL_METER + (priorLevel + 1) * 20 &&
                      gSaveContext.ship.quest.data.randomizer.magicStatUpgrades == priorLevel + 1,
                  "later real RPG pickup adds to native capacity in either order");
            FleetRpg::Extract(shared);
            mm = {};
            ComboRpg::MergeJson(mm, shared.at("rpgStats"));
            check(mm.nativeMagicLevel == tier, "native OoT grant survives the cross-game snapshot");
            if (tier == 2) {
                GiveNativeOotMagic(nullptr, RG_MAGIC_SINGLE);
                check(gSaveContext.ship.quest.data.randomizer.comboNativeMagicLevel == 2,
                      "duplicate first-tier magic cannot downgrade a native double-magic pickup");
            }
        }
    }
    struct MagicCase {
        bool adjustable;
        uint8_t required, nativeTier, before, after, capacity;
    };
    const MagicCase magicCases[] = {
        { false, 8, 0, 0, 1, 12 },      { false, 8, 1, 0, 1, 60 },       { false, 8, 1, 1, 2, 72 },
        { false, 8, 1, 4, 5, 108 },     { false, 8, 1, 5, 6, 120 },      { false, 8, 2, 1, 2, 120 },
        { false, 8, 2, 7, 8, 192 },     { true, 25, 0, 1, 2, 8 },        { true, 25, 1, 0, 1, 52 },
        { true, 25, 1, 12, 13, 100 },   { true, 25, 2, 1, 2, 104 },      { true, 100, 1, 1, 2, 50 },
        { true, 100, 2, 1, 2, 98 },     { true, 3, 1, 0, 1, 81 },        { true, 1, 2, 0, 1, 196 },
        { true, 100, 2, 99, 100, 196 }, { true, 100, 2, 100, 100, 196 },
    };
    for (const auto& test : magicCases) {
        gSaveContext = {};
        ctx->GetOption(RSK_MAGIC_STAT_UPGRADE_ADJUSTABLE).value = test.adjustable;
        ctx->GetOption(RSK_MAGIC_STAT_UPGRADE_TOTAL).value = test.required - 1;
        ctx->GetOption(RSK_MAGIC_STAT_UPGRADE_REQUIRED).value = 99;
        const auto frozen = FreezeMagicRules();
        check(frozen.at("enabled") == true && frozen.at("required") == test.required &&
                  frozen.at("total") == (test.adjustable ? 100 : 96),
              "native static dump freezes the exact seed rules used by pickup capacity");
        gSaveContext.ship.quest.data.randomizer.magicStatUpgrades = test.before;
        FleetRpg::Apply({ { "rpgStats", { { "nativeMagicLevel", test.nativeTier } } } });
        check(gSaveContext.ship.quest.data.randomizer.magicStatUpgrades == test.before,
              "native tier synchronization alone never credits RPG pickups");
        const auto before = FleetRpg::Read();
        const int capacityBefore = ComboRpgState_MagicCapacity(&before, 0);
        GiveRpg(nullptr, RG_MAGIC_STAT_UPGRADE);
        check(gSaveContext.ship.quest.data.randomizer.magicStatUpgrades == test.after &&
                  gSaveContext.magicFillTarget == test.capacity && test.capacity >= capacityBefore,
              "default and adjustable pickups advance once up to the RPG cap");
        FleetRpg::Extract(shared);
        ComboRpgState reloaded{};
        ComboRpg::MergeJson(reloaded, shared.at("rpgStats"));
        const int fillsBefore = fills;
        gSaveContext.magic = 7;
        for (int repeat = 0; repeat < 3; ++repeat)
            FleetRpg::Apply({ { "rpgStats", ComboRpg::ToJson(reloaded) } });
        check(gSaveContext.ship.quest.data.randomizer.magicStatUpgrades == test.after && gSaveContext.magic == 7 &&
                  fills == fillsBefore,
              "JSON roundtrip and repeated host returns preserve the two counters and remaining magic");
    }
    // The slider's maximum is the real completed meter, inclusive of the
    // optional native tier, not the amount earned by RPG items alone.
    ctx->GetOption(RSK_MAGIC_STAT_UPGRADE_ADJUSTABLE).value = 1;
    ctx->GetOption(RSK_MAGIC_STAT_UPGRADE_TOTAL).value = 19;
    ctx->GetOption(RSK_MAGIC_STAT_UPGRADE_REQUIRED).value = 99;
    for (int finalCapacity : { 72, 150, 240 }) {
        for (bool includeNative : { false, true }) {
            ctx->GetOption(RSK_MAGIC_STAT_MAX_CAPACITY).value = finalCapacity - 71;
            ctx->GetOption(RSK_MAGIC_STAT_INCLUDE_NATIVE).value = includeNative;
            const int expectedStatTotal = finalCapacity - (includeNative ? 48 : 0);
            const auto metadata = FreezeMagicRules();
            check(metadata.at("total") == expectedStatTotal && metadata.at("includeNative") == includeNative,
                  "frozen dump uses the slider's RPG contribution, not the whole composed maximum");
            for (bool nativeFirst : { false, true }) {
                gSaveContext = {};
                if (includeNative && nativeFirst) {
                    GiveNativeOotMagic(nullptr, RG_MAGIC_SINGLE);
                    ComboRpgState first{};
                    check(SOH_GetRpgMagicProgress(0, &first) && first.nativeMagicLevel == 1 &&
                              first.level[COMBO_RPG_MAGIC] == 0 && ComboRpgState_MagicCapacity(&first, 0) == 48,
                          "native-first gain is eligible for immediate MM mirror before any RPG item");
                }
                int previous = includeNative && nativeFirst ? 48 : 0;
                for (int i = 0; i < 20; ++i) {
                    GiveRpg(nullptr, RG_MAGIC_STAT_UPGRADE);
                    check(gSaveContext.magicFillTarget > previous, "every required RPG pickup grows the meter");
                    previous = gSaveContext.magicFillTarget;
                }
                if (includeNative && !nativeFirst)
                    GiveNativeOotMagic(nullptr, RG_MAGIC_SINGLE);
                check(gSaveContext.magicFillTarget == finalCapacity,
                      "all RPG and optional native pickups reach the chosen final max in either order");
                FleetRpg::Extract(shared);
                ComboRpgState imported{};
                ComboRpg::MergeJson(imported, shared.at("rpgStats"));
                check(ComboRpgState_MagicCapacity(&imported, 0) == finalCapacity,
                      "custom composed final maximum survives host snapshot");
            }
        }
    }
    isRando = false;
    FleetRpg::Extract(shared);
    ComboRpg::MergeJson(mm, shared.at("rpgStats"));
    check(mm.enabledMask == 0 && ComboRpgState_SpeedMultiplier(&mm) == 1.0f,
          "nonrandomized state explicitly disables mirrored RPG effects");
    if (!failures)
        std::cout << "PASS: real OoT RPG pool, pickup, saved-rule export and idempotent MM return\n";
    return failures != 0;
}
