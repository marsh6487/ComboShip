#include "global.h"
#include "audio/PickupSfx.h"
#include "libultraship/bridge/consolevariablebridge.h"
#include "tests/test_require.h"

SaveContext gSaveContext;
static PlayState sPlay;
static bool sCueAvailable = true;
static PickupSfxCue sLastCue;
static unsigned sCueCalls;
static unsigned sGiveCalls;
static unsigned sHealCalls;
static unsigned sStockReceiptCalls;
static u16 sFanfare;

bool PickupSfx_TryPlay(PickupSfxCue cue) {
    sLastCue = cue;
    ++sCueCalls;
    return sCueAvailable;
}

void Breastplate_OnHealthChangeBefore(PlayState* play, int16_t* amount) {
}

int32_t CVarGetInteger(const char* name, int32_t fallback) {
    return fallback;
}

void Audio_PlayFanfare(u16 id) {
    sFanfare = id;
}

#ifdef MM_BUILD_DLL
#define MAGIC_AMOUNT gSaveContext.save.saveInfo.playerData.magic
#define HAS_METER gSaveContext.save.saveInfo.playerData.isMagicAcquired
#define HEALTH gSaveContext.save.saveInfo.playerData.health
#define HEALTH_CAPACITY gSaveContext.save.saveInfo.playerData.healthCapacity
#define HEART_ITEM ITEM_RECOVERY_HEART
#define MAJOR_ITEM ITEM_BOMB_BAG_20
#define JAR_SMALL ITEM_MAGIC_JAR_SMALL
#define JAR_LARGE ITEM_MAGIC_JAR_BIG
static const int sAmmoRefills[] = { ITEM_ARROWS_10, ITEM_DEKU_NUTS_5, ITEM_BOMBS_5, ITEM_BOMBCHUS_10 };

int16_t ComboRpg_ApplyDefense(int16_t healthChange) {
    return healthChange;
}

void Audio_PlaySfx(u16 id) {
    REQUIRE(id == NA_SE_SY_HP_RECOVER);
    ++sHealCalls;
}
#else
#include "soh/Enhancements/game-interactor/GameInteractor.h"

void lusprintf(const char* file, int32_t line, int32_t level, const char* fmt, ...) {
}

#define MAGIC_AMOUNT gSaveContext.magic
#define HAS_METER gSaveContext.isMagicAcquired
#define HEALTH gSaveContext.health
#define HEALTH_CAPACITY gSaveContext.healthCapacity
#define HEART_ITEM ITEM_HEART
#define MAJOR_ITEM ITEM_BOW
#define JAR_SMALL ITEM_MAGIC_SMALL
#define JAR_LARGE ITEM_MAGIC_LARGE
static const int sAmmoRefills[] = { ITEM_ARROWS_SMALL, ITEM_NUTS_5, ITEM_BOMBS_5, ITEM_BOMBCHU, ITEM_SEEDS };

s32 Flags_GetRandomizerInf(RandomizerInf flag) {
    return false;
}

void Audio_PlaySfxGeneral(u16 id, Vec3f* pos, u8 token, f32* freq, f32* vol, s8* reverb) {
    if (id == NA_SE_SY_HP_RECOVER) {
        ++sHealCalls;
    } else {
        REQUIRE(id == NA_SE_SY_GET_BOXITEM);
        ++sStockReceiptCalls;
    }
}
Vec3f gSfxDefaultPos;
f32 gSfxDefaultFreqAndVolScale;
s8 gSfxDefaultReverb;

void Sm64Mario_QueueOotHeal(s16 healthChangeQuarters) {
}

uint8_t GameInteractor_OneHitKOActive(void) {
    return false;
}

int32_t GameInteractor_DefenseModifier(void) {
    return 0;
}

bool GameInteractor_Should(GIVanillaBehavior flag, bool result, ...) {
    return result;
}

void GameInteractor_ExecuteOnPlayerHealthChange(s16 healthChange) {
}
#endif

u8 Item_Give(PlayState* play, u8 item) {
    ++sGiveCalls;
    if (item == HEART_ITEM) {
        Health_ChangeBy(play, 0x10);
    }
    return item;
}

#include "pickup_sfx_production.inc"

static void TestJar(s16 magic, int item, bool available) {
    gSaveContext = (SaveContext){ 0 };
    gSaveContext.magicCapacity = MAGIC_NORMAL_METER;
    MAGIC_AMOUNT = magic;
    HAS_METER = true;
    sCustomJarRefill = NULL;
    sCueAvailable = available;
    sCueCalls = 0;

    Magic_AddFromJar(&sPlay, item == JAR_SMALL ? 12 : 24);
    REQUIRE(sCueCalls == 1 && sLastCue == PICKUP_SFX_MAGIC_REFILL);
    REQUIRE(PickupSfx_TryPlayReceivedItem(&sPlay, item, true) == available);
    REQUIRE(sCueCalls == 1);

    Magic_AddFromJar(NULL, 12);
    REQUIRE(sCueCalls == 1);
}

static bool GiveRandomizedReceipt(u8 item) {
#ifdef MM_BUILD_DLL
    const PickupSfxCheckHeart heart = PickupSfx_BeginCheckHeart(&sPlay, item);
    Item_Give(&sPlay, item);
    PickupSfx_EndCheckHeart(heart);
    return heart.played || PickupSfx_TryPlayCheckReceipt(&sPlay, item);
#else
    if (PickupSfx_GiveCheckReceipt(&sPlay, item)) {
        return true;
    }
    Audio_PlayFanfare_Rando((GetItemEntry){ .itemId = item, .modIndex = MOD_NONE });
    return false;
#endif
}

static void TestRandomizedReceipt(u8 item, PickupSfxCue cue, bool available) {
    sCueAvailable = available;
    sGiveCalls = sCueCalls = sHealCalls = sStockReceiptCalls = sFanfare = 0;
    HEALTH = 0x20;
    HEALTH_CAPACITY = 0x50;

    REQUIRE(GiveRandomizedReceipt(item) == available);
    REQUIRE(sGiveCalls == 1 && sCueCalls == 1 && sLastCue == cue);
    REQUIRE(sHealCalls == (unsigned)(item == HEART_ITEM && !available));
    REQUIRE(sFanfare == 0);
    if (item == HEART_ITEM) {
        REQUIRE(HEALTH == 0x30);
        Health_ChangeBy(&sPlay, 0x10);
        REQUIRE(HEALTH == 0x40 && sHealCalls == (available ? 1u : 2u));
    }
#ifndef MM_BUILD_DLL
    REQUIRE(sStockReceiptCalls == (available ? 0u : 1u));
#endif
}

int main(void) {
    TestJar(0, JAR_SMALL, true);
    TestJar(MAGIC_NORMAL_METER, JAR_LARGE, true);
    TestJar(MAGIC_NORMAL_METER, JAR_SMALL, false);
    sCueAvailable = true;
    sCueCalls = 0;
    for (size_t i = 0; i < sizeof(sAmmoRefills) / sizeof(*sAmmoRefills); ++i) {
        REQUIRE(PickupSfx_TryPlayReceivedItem(&sPlay, sAmmoRefills[i], false));
        REQUIRE(sCueCalls == i + 1 && sLastCue == PICKUP_SFX_AMMO);
    }
    REQUIRE(!PickupSfx_TryPlayReceivedItem(&sPlay, ITEM_NONE, true));
    REQUIRE(PickupSfx_TryPlayReceivedItem(&sPlay, ITEM_SKULL_TOKEN, true) && sLastCue == PICKUP_SFX_AMMO);
    REQUIRE(PickupSfx_TryPlayReceivedItem(&sPlay, ITEM_HEART_PIECE, true) && sLastCue == PICKUP_SFX_HEART);
    REQUIRE(PickupSfx_TryPlayReceivedItem(&sPlay, ITEM_HEART_PIECE_2, true) && sLastCue == PICKUP_SFX_HEART);
#ifdef MM_BUILD_DLL
    REQUIRE(PickupSfx_ItemCue(ITEM_RUPEE_SILVER) == PICKUP_SFX_RUPEE_SILVER);
#else
    REQUIRE(PickupSfx_TryPlayReceivedItem(&sPlay, ITEM_TUNIC_GORON, true) && sLastCue == PICKUP_SFX_AMMO);
    REQUIRE(PickupSfx_TryPlayReceivedItem(&sPlay, ITEM_TUNIC_ZORA, true) && sLastCue == PICKUP_SFX_AMMO);
#endif
    for (unsigned available = 0; available <= 1; ++available) {
        TestRandomizedReceipt(ITEM_RUPEE_GREEN, PICKUP_SFX_RUPEE_GREEN, available);
        TestRandomizedReceipt(ITEM_RUPEE_BLUE, PICKUP_SFX_RUPEE_BLUE, available);
        TestRandomizedReceipt(ITEM_RUPEE_RED, PICKUP_SFX_RUPEE_RED, available);
        TestRandomizedReceipt(ITEM_RUPEE_PURPLE, PICKUP_SFX_RUPEE_SILVER, available);
        TestRandomizedReceipt(HEART_ITEM, PICKUP_SFX_HEART, available);
    }
    sCueCalls = 0;
    REQUIRE(!GiveRandomizedReceipt(MAJOR_ITEM) && sCueCalls == 0);
#ifndef MM_BUILD_DLL
    REQUIRE(sFanfare == (NA_BGM_ITEM_GET | 0x900));
#endif
    puts("PASS: randomized rupee and heart cues, stock fallback, major-item fanfare, and one cue per ammo or jar refill");
    return 0;
}
