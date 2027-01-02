#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>

extern "C" {
#include "2s2h/framebuffer_effects.h"
#include "functions.h"
#include "macros.h"
#include "variables.h"
extern SceneEntranceTableEntry sSceneEntranceTable[];
extern s32 gSceneEntranceTableCount;
}

#include "menu/LivingFileSelectThumbnailArt.inc"
#include "menu/LivingFileSelectThumbnailCache.h"

#ifdef COMBO_BUILD
bool Combo_MmIsForeground(void);
#endif

namespace {
LivingFileSelectThumbnailCache& Cache() {
    static LivingFileSelectThumbnailCache cache(
        Ship::Context::GetPathRelativeToAppDirectory("file-select-thumbnails/mm"));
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
    if (!Combo_MmIsForeground()) {
        return;
    }
#endif
    if (!play || !play->state.running || !play->state.gfxCtx ||
        !CVarGetInteger("gEnhancements.FileSelect.LivingMenus", 1)) {
        return;
    }
    const int entrance = gSaveContext.save.entrance;
    const int scene = play->sceneId;
    // Key by native entrance family so the shared OoT launcher can read the same
    // cache.
    if (MM_LivingFileSelect_Destination(entrance) != scene) {
        return;
    }
    const int key = entrance >> 9;
    const auto frame = play->state.frames;
    if (key != sLastScene || frame < sPendingFrame) {
        sLastScene = key;
        sPendingScene = -1;
        sRetryFrame = 0;
        sPendingFrame = 0;
    }
    if (scene < 0 || scene >= SCENE_MAX) {
        return;
    }
    if (sPendingScene == key && frame >= sPendingFrame + 3) {
        Cache().Store(key, sCapture.data());
        sPendingScene = -1;
    }
    if (frame < 75 || frame < sRetryFrame || sPendingScene >= 0 || Cache().Find(key) || IS_PAUSED(&play->pauseCtx) ||
        play->csCtx.state != CS_STATE_IDLE || play->transitionTrigger != TRANS_TRIGGER_OFF ||
        play->transitionMode != TRANS_MODE_OFF || R_PICTO_PHOTO_STATE != PICTO_PHOTO_STATE_OFF ||
        gReusableFrameBuffer < 0 || gN64ResFrameBuffer < 0) {
        return;
    }
    sCapture.fill(0);
    sPendingScene = key;
    sPendingFrame = frame;
    sRetryFrame = frame + 300;
    OPEN_DISPS(play->state.gfxCtx);
    Gfx* cursor = OVERLAY_DISP;
    FB_WriteFramebufferSliceToCPU(&cursor, sCapture.data(), true);
    OVERLAY_DISP = cursor;
    CLOSE_DISPS(play->state.gfxCtx);
}

extern "C" int32_t MM_LivingFileSelect_Destination(int32_t entrance) {
    if (entrance < 0 || entrance > 0xFFFF) {
        return -1;
    }
    const unsigned index = entrance >> 9;
    const unsigned spawn = (entrance >> 4) & 0x1F;
    if (index >= static_cast<unsigned>(gSceneEntranceTableCount)) {
        return -1;
    }
    const auto& entry = sSceneEntranceTable[index];
    if (!entry.table || spawn >= entry.tableCount || !entry.table[spawn]) {
        return -1;
    }
    const int scene = Entrance_GetSceneIdAbsolute(entrance & ~0xF);
    return scene >= 0 && scene < SCENE_MAX ? scene : -1;
}

extern "C" const uint8_t* MM_LivingFileSelect_GetThumbnail(int32_t entrance) {
    const int scene = MM_LivingFileSelect_Destination(entrance);
    if (scene < 0) {
        return nullptr;
    }
    if (scene == SCENE_TOWN) {
        return kThumb_EastClockTown;
    }
    if (auto* pixels = Cache().Find(entrance >> 9)) {
        return pixels;
    }
    return scene == SCENE_CLOCKTOWER ? kThumb_clocktown : nullptr;
}

static RegisterShipInitFunc thumbnailInit([] {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawWorldEnd>(CaptureThumbnail);
});
