#include <assert.h>
#include <stdio.h>
#include "mods/surface_wetness_state.h"
int main(void) {
    OotSurfaceWetnessState state = { 0 };
    for (unsigned i = 0; i < 90; ++i)
        OotSurfaceWetness_Update(&state, i, true, false, 255);
    assert(state.film == 65535 && state.tick == 90 && OotSurfaceWetness_Packet(&state) == 65535);
    OotSurfaceWetness_Update(&state, 89, true, false, 0);
    assert(state.film == 65535 && state.tick == 90);
    OotSurfaceWetness_Update(&state, 90, true, true, 0);
    assert(state.film == 65535 && state.rain == 255 && state.tick == 90);
    OotSurfaceWetness_Update(&state, 91, true, false, 0);
    assert(state.film == 65443 && state.rain == 0 && state.tick == 91);
    for (unsigned i = 92; i < 900; ++i)
        OotSurfaceWetness_Update(&state, i, true, false, 0);
    assert(state.film == 0 && !(OotSurfaceWetness_Packet(&state) & 255));
    OotSurfaceWetness_Update(&state, 901, true, false, 20);
    assert(state.film > 0 && state.film < 736);
    OotSurfaceWetness_Update(&state, 902, false, false, 255);
    assert(!state.film && !state.initialized && !state.tick);
    puts("PASS OoT wetness accumulation, per-frame update, pause, drying, disable/reset");
}
