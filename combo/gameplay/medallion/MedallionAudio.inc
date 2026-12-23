/* Included once by each native player TU, before the six alternative forms.
 * A private, stable projection and volume per effect: native audio stores
 * their addresses until the request or channel is stopped. Never use locals
 * or the player's projectedPos for a held world effect. */
#ifdef HYDRO_HOST_MM
#include "z64sound_source.h"
#endif

typedef struct MedallionLoop {
    PlayState* play;
    Vec3f projected;
    f32 volume;
    u16 activeId;
} MedallionLoop;

static void MedallionLoop_Stop(MedallionLoop* loop) {
    if (loop->activeId) {
#ifdef HYDRO_HOST_MM
        AudioSfx_StopByPos(&loop->projected);
#else
        Audio_StopSfxByPos(&loop->projected);
#endif
    }
    loop->activeId = 0;
    loop->play = NULL;
}

static void MedallionLoop_Update(PlayState* play, MedallionLoop* loop, const Vec3f* world, u16 sfx, f32 volume) {
    if (!play || !world || !(sfx & SFX_FLAG) || volume <= 0.0f) {
        MedallionLoop_Stop(loop);
        return;
    }
    /* A refresh-only native request expires if the player stops updating
     * (pause, scene teardown); explicit cancellation also removes requests
     * before this stable storage can be reused. */
    const u16 id = sfx - SFX_FLAG;
    if (loop->activeId && (loop->activeId != id || loop->play != play)) {
        MedallionLoop_Stop(loop);
    }
    loop->activeId = id;
    loop->play = play;
    loop->volume = volume > 1.0f ? 1.0f : volume;
    Vec3f position = *world;
    SkinMatrix_Vec3fMtxFMultXYZ(&play->viewProjectionMtxF, &position, &loop->projected);
#ifdef HYDRO_HOST_MM
    AudioSfx_PlaySfx(id, &loop->projected, 4, &gSfxDefaultFreqAndVolScale, &loop->volume, &gSfxDefaultReverb);
#else
    Audio_PlaySfxGeneral(id, &loop->projected, 4, &gSfxDefaultFreqAndVolScale, &loop->volume, &gSfxDefaultReverb);
#endif
}
