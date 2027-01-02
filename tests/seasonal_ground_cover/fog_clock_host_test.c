#include "combo/render/FieldFogHost.h"

#include <assert.h>
#include <stdio.h>

static uint16_t Clock(unsigned hour) {
    return (uint16_t)(hour * 65536u / 24u);
}

int main(void) {
    assert(FieldFogHost_DensityAtTime(100, Clock(0), false) == 255);
    assert(FieldFogHost_DensityAtTime(100, Clock(6), false) == 255);
    assert(FieldFogHost_DensityAtTime(100, Clock(7), false) == 255);
    assert(FieldFogHost_DensityAtTime(100, Clock(11), false) == 46);
    assert(FieldFogHost_DensityAtTime(100, Clock(12), false) == 46);
    assert(FieldFogHost_DensityAtTime(100, Clock(17), false) == 46);
    assert(FieldFogHost_DensityAtTime(100, Clock(20), false) == 255);
    assert(FieldFogHost_DensityAtTime(100, 65535u, false) == 255);
    unsigned prev = 255;
    for (unsigned clock = 0; clock < 65536u; ++clock) {
        const unsigned current = FieldFogHost_DensityAtTime(100, (uint16_t)clock, false);
        assert(current >= 46u && current <= 255u);
        assert(current <= prev + 2u && prev <= current + 2u);
        if (clock >= Clock(7) && clock < Clock(11)) {
            assert(current <= prev);
        } else if (clock >= Clock(17) && clock < Clock(20)) {
            assert(current >= prev);
        }
        assert(FieldFogHost_DensityAtTime(100, (uint16_t)clock, true) == 255);
        assert(FieldFogHost_DensityAtTime(0, (uint16_t)clock, false) == 0);
        assert(FieldFogHost_DensityAtTime(0, (uint16_t)clock, true) == 0);
        assert(FieldFogHost_DensityAtTime(1, (uint16_t)clock, false) >= 1);
        prev = current;
    }
    assert(FieldFogHost_DensityAtTime(85, Clock(6), false) == FieldFogHost_Density(85));
    assert(FieldFogHost_DensityAtTime(85, Clock(12), true) == FieldFogHost_Density(85));
    assert(FieldFogHost_DensityAtTime(-1, Clock(12), false) == 0);
    assert(FieldFogHost_DensityAtTime(150, Clock(12), false) == 46);
    puts("PASS native fog clock: dawn/night plateaus, smooth transitions, cavern independence and disabled density");
    return 0;
}
