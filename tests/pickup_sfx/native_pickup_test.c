#include "global.h"
#include "audio/PickupSfx.h"
#include "tests/test_require.h"

SaveContext gSaveContext;
static PlayState sPlay;
static bool sCueAvailable = true;
static PickupSfxCue sLastCue;
static unsigned sCueCalls;

bool PickupSfx_TryPlay(PickupSfxCue cue) {
    sLastCue = cue;
    ++sCueCalls;
    return sCueAvailable;
}

#ifdef MM_BUILD_DLL
#define MAGIC_AMOUNT gSaveContext.save.saveInfo.playerData.magic
#define HAS_METER gSaveContext.save.saveInfo.playerData.isMagicAcquired
#define JAR_SMALL ITEM_MAGIC_JAR_SMALL
#define JAR_LARGE ITEM_MAGIC_JAR_BIG
static const int sAmmoRefills[] = { ITEM_ARROWS_10, ITEM_DEKU_NUTS_5, ITEM_BOMBS_5, ITEM_BOMBCHUS_10 };
#else
#define MAGIC_AMOUNT gSaveContext.magic
#define HAS_METER gSaveContext.isMagicAcquired
#define JAR_SMALL ITEM_MAGIC_SMALL
#define JAR_LARGE ITEM_MAGIC_LARGE
static const int sAmmoRefills[] = { ITEM_ARROWS_SMALL, ITEM_NUTS_5, ITEM_BOMBS_5, ITEM_BOMBCHU, ITEM_SEEDS };

s32 Flags_GetRandomizerInf(RandomizerInf flag) {
    return false;
}

void Audio_PlaySfxGeneral(u16 id, Vec3f* pos, u8 token, f32* freq, f32* vol, s8* reverb) {
    REQUIRE(false);
}
Vec3f gSfxDefaultPos;
f32 gSfxDefaultFreqAndVolScale;
s8 gSfxDefaultReverb;
#endif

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
    puts("PASS: ammo refills and one jar cue per pickup, including a full meter and stock fallback");
    return 0;
}
