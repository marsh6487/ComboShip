#include "audio/PickupSfx.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <string_view>

namespace ComboRando {
enum GameId { GAME_OOT, GAME_MM };
struct ForeignItem {
    GameId itemGame;
    std::string itemName;
    bool trap = false;
};
} // namespace ComboRando

static PickupSfxCue sCue = PICKUP_SFX_COUNT;
static bool sClipAvailable = true;
static bool sDonorLoaded = true;

bool PickupSfx_TryPlay(PickupSfxCue cue) {
    sCue = cue;
    return sClipAvailable;
}

static int MmCue(const char* name) {
    return std::string_view(name) == "Silver Rupee" ? PICKUP_SFX_RUPEE_SILVER : -1;
}

static int OotCue(const char* name) {
    const std::string_view item(name);
    if (item == "Piece of Heart")
        return PICKUP_SFX_HEART;
    if (item == "Gold Skulltula Token" || item == "Goron Tunic")
        return PICKUP_SFX_AMMO;
    return PICKUP_SFX_COUNT;
}

static void* Combo_ResolveSym(std::string_view library, std::string_view symbol) {
    if (!sDonorLoaded)
        return nullptr;
    if (library == "2ship" && symbol == "MM_GetPickupSfxCue")
        return reinterpret_cast<void*>(MmCue);
    if (library == "soh" && symbol == "SOH_GetPickupSfxCue")
        return reinterpret_cast<void*>(OotCue);
    return nullptr;
}

#include "foreign_pickup_production.inc"

int main() {
    using namespace ComboRando;
    const ForeignItem silver{ GAME_MM, "Silver Rupee" };
    assert(PickupSfx_TryPlayForeign(silver) && sCue == PICKUP_SFX_RUPEE_SILVER);
    assert(PickupSfx_TryPlayForeign({ GAME_OOT, "Piece of Heart" }) && sCue == PICKUP_SFX_HEART);
    assert(PickupSfx_TryPlayForeign({ GAME_OOT, "Gold Skulltula Token" }) && sCue == PICKUP_SFX_AMMO);
    assert(PickupSfx_TryPlayForeign({ GAME_OOT, "Goron Tunic" }) && sCue == PICKUP_SFX_AMMO);
    assert(PickupSfx_TryPlayForeign({ GAME_OOT, "Small Key" }, true) && sCue == PICKUP_SFX_AMMO);

    sCue = PICKUP_SFX_COUNT;
    assert(!PickupSfx_TryPlayForeign({ GAME_OOT, "Small Key" }));
    assert(!PickupSfx_TryPlayForeign({ GAME_MM, "Silver Rupee", true }, true));
    assert(!PickupSfx_TryPlayForeign({ GAME_MM, "Unknown Item" }, true));
    assert(sCue == PICKUP_SFX_COUNT);

    sClipAvailable = false;
    assert(!PickupSfx_TryPlayForeign(silver, true) && sCue == PICKUP_SFX_RUPEE_SILVER);
    sCue = PICKUP_SFX_COUNT;
    sDonorLoaded = false;
    assert(!PickupSfx_TryPlayForeign(silver, true) && sCue == PICKUP_SFX_COUNT);
    std::puts("PASS: both cross-game directions, specific and generic cues, and stock fallback");
}
