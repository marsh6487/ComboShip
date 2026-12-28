#pragma once

// These public spaces retain indoor lighting even with 3D floor geometry.
// The entrance and alley use type-1 image rooms with separate opaque meshes.
// Keep shops, ruins, shrine scenes and the native sky settings unchanged.
static inline int MarketWeather_IsExterior(const PlayState* play) {
    if (!play)
        return 0;
    switch (play->sceneNum) {
        case SCENE_MARKET_ENTRANCE_DAY:
        case SCENE_MARKET_ENTRANCE_NIGHT:
        case SCENE_MARKET_DAY:
        case SCENE_MARKET_NIGHT:
        case SCENE_BACK_ALLEY_DAY:
        case SCENE_BACK_ALLEY_NIGHT:
            return 1;
        default:
            return 0;
    }
}
