#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    bool adult;
    int16_t joints[6][3];
} DinTwoHandRig;

// Exact limb translations of the two accepted Din baselines and the eight
// seasonal rigs. Baseline resource names are shared with stock Link.
// clang-format off
static const DinTwoHandRig sDinTwoHandRigs[] = {
    { false, { {692, -88, 435}, {588, 0, 0}, {483, 0, 0},
               {778, 12, -370}, {594, 27, 1}, {454, -17, 19} } }, // Young baseline
    { true,  { {1235, 139, 552}, {734, 151, -89}, {725, -55, 18},
               {1254, -85, -467}, {828, -245, -25}, {679, 67, 27} } }, // Adult baseline
    { false, { {726, -74, 317}, {592, -61, 41}, {540, -47, -4},
               {726, -74, -317}, {592, -57, -41}, {565, -60, 0} } }, // Young Spring
    { false, { {817, -112, 334}, {643, -85, 46}, {546, -44, 7},
               {817, -112, -334}, {646, -62, -46}, {556, -71, -9} } }, // Young Summer
    { false, { {802, -56, 317}, {669, -69, 30}, {533, -44, 0},
               {802, -56, -317}, {669, -67, -30}, {567, -59, -3} } }, // Young Fall
    { false, { {820, -112, 336}, {629, -65, 45}, {561, -63, -28},
               {820, -112, -336}, {630, -60, -45}, {591, -80, 26} } }, // Young Winter
    { true,  { {1204, -161, 428}, {877, -91, 62}, {777, -85, -10},
               {1204, -161, -428}, {878, -85, -61}, {805, -101, 7} } }, // Adult Spring
    { true,  { {1257, -80, 455}, {823, -112, 30}, {760, -43, 3},
               {1257, -80, -455}, {824, -109, -32}, {789, -52, -4} } }, // Adult Summer
    { true,  { {1152, -80, 429}, {827, -85, 29}, {741, -52, 5},
               {1152, -80, -429}, {827, -82, -29}, {771, -73, -3} } }, // Adult Fall
    { true,  { {1124, -134, 482}, {824, -112, 29}, {718, -93, -19},
               {1124, -134, -482}, {824, -109, -32}, {770, -110, 8} } }, // Adult Winter
};
// clang-format on

static inline int DinTwoHand_RigIndex(const int16_t offsets[6][3]) {
    for (size_t i = 0; i < sizeof(sDinTwoHandRigs) / sizeof(sDinTwoHandRigs[0]); i++) {
        if (memcmp(offsets, sDinTwoHandRigs[i].joints, sizeof(sDinTwoHandRigs[i].joints)) == 0)
            return (int)i;
    }
    return -1;
}
