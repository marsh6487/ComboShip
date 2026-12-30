#include "global.h"
#include "audio/PickupSfx.h"
#include "tests/test_require.h"

#ifdef MM_BUILD_DLL
#include "2s2h/GameInteractor/GameInteractor.h"
#define BALANCE gSaveContext.save.saveInfo.playerData.rupees
#else
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#define BALANCE gSaveContext.rupees
#endif

SaveContext gSaveContext;
static PlayState sPlay;
PlayState* gPlayState = &sPlay;
u32 gUpgradeMasks[8] = { [UPG_WALLET] = 3 };
u8 gUpgradeShifts[8];
u16 gUpgradeCapacities[8][4] = { [UPG_WALLET] = { 99, 200, 500, 999 } };
static bool sAvailable;
static unsigned sUpdates, sStock;
static int sBefore, sAfter, sRemaining, sCapacity;
static uint32_t sFrame;

#ifdef COMBO_BUILD
bool PickupSfx_UpdateWallet(int before, int after, int remaining, int capacity, uint32_t frame) {
    ++sUpdates;
    sBefore = before;
    sAfter = after;
    sRemaining = remaining;
    sCapacity = capacity;
    sFrame = frame;
    return sAvailable && before != after;
}
#endif

#ifdef MM_BUILD_DLL
static bool sRetain;
u8 gItemSlots[77];
bool GameInteractor_Should(GIVanillaBehavior flag, uint32_t result, ...) {
    REQUIRE(flag == VB_DISCARD_EXCESS_RUPEES);
    return sRetain;
}

void Audio_PlaySfx(u16 id) {
    REQUIRE(id == NA_SE_SY_RUPY_COUNT);
    ++sStock;
}
#else
int OotWallet_HasInstantCapacity(void) {
    return 0;
}
Vec3f gSfxDefaultPos;
f32 gSfxDefaultFreqAndVolScale;
s8 gSfxDefaultReverb;

void Audio_PlaySfxGeneral(u16 id, Vec3f* pos, u8 token, f32* freq, f32* volume, s8* reverb) {
    REQUIRE(id == NA_SE_SY_RUPY_COUNT);
    ++sStock;
}
void lusprintf(const char* file, int32_t line, int32_t level, const char* fmt, ...) {}
#endif

#include "wallet_production.inc"

static void Reset(int balance, int remaining, bool available) {
    gSaveContext = (SaveContext){ 0 };
    BALANCE = balance;
    gSaveContext.rupeeAccumulator = remaining;
    sAvailable = available;
    sUpdates = sStock = 0;
#ifdef MM_BUILD_DLL
    sRetain = false;
#endif
}

static void Tick(int before, int after, int remaining, bool stock) {
    sUpdates = sStock = 0;
    ++sPlay.state.frames;
    Interface_UpdateRupees();
    REQUIRE(BALANCE == after && gSaveContext.rupeeAccumulator == remaining);
#ifdef COMBO_BUILD
    REQUIRE(sUpdates == 1 && sBefore == before && sAfter == after && sRemaining == remaining && sCapacity == 99 &&
            sFrame == sPlay.state.frames);
#endif
    REQUIRE(sStock == (unsigned)stock);
}

int main(void) {
#ifdef COMBO_BUILD
    Reset(10, 2, true);
    Tick(10, 11, 1, false);
    Tick(11, 12, 0, false);
    Tick(12, 12, 0, false);
    Reset(80, -55, true);
    Tick(80, 70, -45, false);
    Tick(70, 69, -44, false);
    Reset(1, -50, true);
    Tick(1, 0, -40, false);
    Tick(0, 0, 0, false);
    Reset(98, 5, true);
    Tick(98, 99, 4, false);
#ifdef MM_BUILD_DLL
    sRetain = true;
    Tick(99, 99, 4, false);
    sRetain = false;
#endif
    Tick(99, 99, 0, false);

    // Accelerated hooks may consume the last delta before/after the native tick.
    Reset(10, 10, true);
    AccelerateWallet();
    REQUIRE(BALANCE == 14 && gSaveContext.rupeeAccumulator == 6);
    REQUIRE(sUpdates == 1 && sBefore == 10 && sAfter == 14 && sFrame == sPlay.state.frames);
    Reset(10, 1, true);
    AccelerateWallet();
    REQUIRE(BALANCE == 11 && gSaveContext.rupeeAccumulator == 0);
    REQUIRE(sUpdates == 1 && sBefore == 10 && sAfter == 11 && sRemaining == 0);
    Reset(98, 10, true);
    AccelerateWallet();
    REQUIRE(BALANCE == 99 && gSaveContext.rupeeAccumulator == 9);
    REQUIRE(sUpdates == 1 && sAfter == 99 && sCapacity == 99);
    Reset(21, -10, true);
    AccelerateWallet();
    REQUIRE(BALANCE == 17 && gSaveContext.rupeeAccumulator == -6);
    REQUIRE(sUpdates == 1 && sBefore == 21 && sAfter == 17 && sRemaining == -6 &&
            sFrame == sPlay.state.frames);
    Reset(20, -1, true);
    AccelerateWallet();
    REQUIRE(BALANCE == 19 && gSaveContext.rupeeAccumulator == 0);
    REQUIRE(sUpdates == 1 && sBefore == 20 && sAfter == 19 && sRemaining == 0);

#ifdef MM_BUILD_DLL
    Reset(30, -50, true);
    gSaveContext.save.shipSaveInfo.saveType = SAVETYPE_RANDO;
    gSaveContext.save.shipSaveInfo.rando.randoInf[RANDO_INF_INFINITE_WALLET / 16] |=
        1u << (RANDO_INF_INFINITE_WALLET % 16);
    Interface_UpdateRupees();
    REQUIRE(BALANCE == 30 && gSaveContext.rupeeAccumulator == 0 && sStock == 0);
    REQUIRE(sBefore == 30 && sAfter == 30);

    Reset(100, 1, true);
    Tick(99, 99, 0, false); // imported over-cap repair does not signal a purchase
#endif
#endif
    // A missing addon must preserve the original stock sound and arithmetic.
    Reset(5, 1, false);
    Tick(5, 6, 0, true);
    Tick(6, 6, 0, false);
    Reset(75, -50, false);
    Tick(75, 65, -40, true);
    Reset(98, 1, false);
    Tick(98, 99, 0, true);
    puts("PASS native wallet routing, caps, fast accumulation and original SFX fallback");
    return 0;
}
