#pragma once

#include <stdint.h>
#include <stddef.h>

// Resource-independent MM resume projection for both title screens. These are
// the native entrance scene IDs/spawns from z64scene.h and Sram_OpenSave; the
// MM translation unit checks them against its own ENTRANCE macros.
namespace LivingMmResume {
constexpr int32_t Entrance(int scene, int spawn) {
    return (scene << 9) | (spawn << 4);
}
inline constexpr int32_t kClockTown = Entrance(0x6C, 0);
inline constexpr int32_t kCutscene = Entrance(0x0E, 0);
inline constexpr int32_t kOwlEntrances[] = {
    Entrance(0x34, 11), Entrance(0x35, 6), Entrance(0x59, 3),  Entrance(0x4D, 8), Entrance(0x6C, 9),
    Entrance(0x1F, 4),  Entrance(0x43, 4), Entrance(0x42, 10), Entrance(0x10, 4), Entrance(0x55, 3),
};

constexpr int32_t Owl(int32_t pauseEntrance, int32_t statue, bool woodfallCleared, bool snowheadCleared) {
    int32_t entrance = pauseEntrance != -1 ? pauseEntrance
                       : statue >= 0 && statue < static_cast<int32_t>(sizeof(kOwlEntrances) / sizeof(kOwlEntrances[0]))
                           ? kOwlEntrances[statue]
                           : 0;
    if (entrance == Entrance(0x42, 10) && woodfallCleared)
        entrance = Entrance(0x06, 10);
    if (entrance == Entrance(0x4D, 8) && snowheadCleared)
        entrance = Entrance(0x57, 8);
    return entrance;
}

constexpr int32_t Destination(bool owl, int32_t owlEntrance, bool firstCycle, int32_t pauseEntrance, bool combined,
                              bool rememberLocation) {
    return owl        ? owlEntrance
           : combined ? (rememberLocation && pauseEntrance != -1 ? pauseEntrance : kClockTown)
                      : (firstCycle ? kClockTown : kCutscene);
}
} // namespace LivingMmResume
