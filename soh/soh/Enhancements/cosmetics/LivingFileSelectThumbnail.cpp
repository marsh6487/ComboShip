#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"
#include "soh/frame_interpolation.h"
#include "soh/unbound/SceneDB.h"
#include <ship/Context.h>
#include <libultraship/bridge/consolevariablebridge.h>

extern "C" {
#include "functions.h"
#include "macros.h"
#include "variables.h"
#include "soh/framebuffer_effects.h"
extern PlayState* gPlayState;
s32 Sram_ResolveResumeEntrance(s16 savedScene, s32 entrance, s32 age, s32 remember);
}

#include "menu/LivingFileSelectThumbnailCache.h"
#include "ComboGameMode.h"
#include "ComboExport.h"
#include "menu/LivingFileSelectThumbnailArt.inc"

#ifdef COMBO_BUILD
bool Combo_OotIsForeground(void);
static int (*sLastGame)(int) = nullptr;
extern "C" COMBO_EXPORT void SOH_SetLivingFileSelectLastGame(int (*callback)(int)) {
    sLastGame = callback;
}
#endif

namespace {
LivingFileSelectThumbnailCache& Cache() {
    static LivingFileSelectThumbnailCache cache(
        Ship::Context::GetPathRelativeToAppDirectory("file-select-thumbnails/oot"));
    return cache;
}

alignas(8) std::array<uint8_t, 320 * 240 * 2> sCapture{};
int sPendingScene = -1;
uint32_t sPendingFrame = 0;
uint32_t sRetryFrame = 0;
int sLastScene = -1;
} // namespace

// OPEN_DISPS/CLOSE_DISPS declare the native C interpolation hooks in block scope.
// Keep this helper at file scope so those declarations resolve to the C exports.
static void CaptureThumbnail() {
    auto* play = gPlayState;
#ifdef COMBO_BUILD
    if (!Combo_OotIsForeground()) {
        return;
    }
#endif
    if (!play || !play->state.running || !play->state.gfxCtx ||
        !CVarGetInteger(CVAR_ENHANCEMENT("FileSelect.LivingMenus"), 1)) {
        return;
    }
    const int scene = play->sceneNum;
    const auto frame = play->state.frames;
    if (scene != sLastScene || frame < sPendingFrame) {
        sLastScene = scene;
        sPendingScene = -1;
        sRetryFrame = 0;
        sPendingFrame = 0;
    }
    // Numeric IDs are stable only for native maps; custom map IDs may change across mod mounts.
    if (scene < 0 || scene >= SCENE_ID_MAX || !SceneDB_IsValid(scene)) {
        return;
    }
    if (sPendingScene == scene && frame >= sPendingFrame + 3) {
        Cache().Store(scene, sCapture.data());
        sPendingScene = -1;
    }
    if (frame < 75 || frame < sRetryFrame || sPendingScene >= 0 || Cache().Find(scene) || play->pauseCtx.state != 0 ||
        play->pauseCtx.debugState != 0 || play->csCtx.state != CS_STATE_IDLE ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF ||
        gReusableFrameBuffer < 0 || gN64ResFrameBuffer < 0) {
        return;
    }
    // One deferred readback per visited scene; retries only after several seconds if the first frame was empty.
    sCapture.fill(0);
    sPendingScene = scene;
    sPendingFrame = frame;
    sRetryFrame = frame + 300;
    OPEN_DISPS(play->state.gfxCtx);
    Gfx* cursor = OVERLAY_DISP;
    FB_WriteFramebufferSliceToCPU(&cursor, sCapture.data(), true);
    OVERLAY_DISP = cursor;
    CLOSE_DISPS(play->state.gfxCtx);
}

extern "C" int32_t OOT_LivingFileSelect_Destination(int32_t savedScene, int32_t entrance, int32_t age,
                                                    int32_t remember) {
    if (!SceneDB_IsValid(savedScene)) {
        return -1;
    }
    const int index = Sram_ResolveResumeEntrance(savedScene, entrance, age, remember);
    return EntranceDB_IsIndexValid(index, 0) ? gEntranceTable[index].scene : -1;
}

extern "C" const uint8_t* OOT_LivingFileSelect_GetThumbnail(int32_t scene) {
    if (scene < 0 || scene >= SCENE_ID_MAX) {
        return nullptr;
    }
    // Retain the approved Lake Hylia view; the other authored cold-cache
    // thumbnails are native map-select views, not fabricated placeholders.
    if (scene == SCENE_LAKE_HYLIA) {
        return kThumb_LakeHylia;
    }
    if (auto* pixels = Cache().Find(scene)) {
        return pixels;
    }
    switch (scene) {
        case SCENE_KAKARIKO_VILLAGE:
            return kThumb_kakariko_village;
        case SCENE_DEATH_MOUNTAIN_TRAIL:
            return kThumb_death_mountain;
        case SCENE_BOTTOM_OF_THE_WELL:
            return kThumb_bottom_of_the_well;
        case SCENE_GERUDOS_FORTRESS:
            return kThumb_gerudo_fortress;
        case SCENE_FOREST_TEMPLE:
            return kThumb_forest_temple;
        case SCENE_ZORAS_RIVER:
            return kThumb_zora_river;
        case SCENE_DODONGOS_CAVERN:
            return kThumb_dodongo_cavern;
        case SCENE_INSIDE_GANONS_CASTLE:
            return kThumb_ganon_castle;
        case SCENE_KOKIRI_FOREST:
            return kThumb_kokiri_forest;
        case SCENE_DESERT_COLOSSUS:
            return kThumb_desert_colossus;
        case SCENE_GORON_CITY:
            return kThumb_goron_city;
        case SCENE_ZORAS_DOMAIN:
            return kThumb_zora_domain;
        default:
            return nullptr;
    }
}

extern "C" const uint8_t* OOT_LivingFileSelect_GetSlotThumbnail(int32_t slot, int32_t savedScene, int32_t entrance,
                                                                int32_t age, int32_t remember, int32_t mmEntrance) {
#ifdef COMBO_BUILD
    if (Combo_IsCombinedGame() && sLastGame && sLastGame(slot) == 1) {
        if (mmEntrance < 0 || mmEntrance > 0xFFFF || (mmEntrance >> 9) >= 0x6E) {
            return nullptr;
        }
        // Stable native MM entrance families (see MM EntranceSceneId), not OoT scene IDs.
        const int family = mmEntrance >> 9;
        if (family == 0x69) {
            return kThumb_EastClockTown;
        }
        static LivingFileSelectThumbnailCache mmCache(
            Ship::Context::GetPathRelativeToAppDirectory("file-select-thumbnails/mm"));
        if (auto* pixels = mmCache.Find(family)) {
            return pixels;
        }
        return family == 0x6C ? kThumb_clocktown : nullptr;
    }
#endif
    return OOT_LivingFileSelect_GetThumbnail(OOT_LivingFileSelect_Destination(savedScene, entrance, age, remember));
}

static RegisterShipInitFunc thumbnailInit([] {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawEnd>(CaptureThumbnail);
});
