#ifndef COMBO_DOUBLE_DEFENSE_SHIMMER_H
#define COMBO_DOUBLE_DEFENSE_SHIMMER_H

#include <stdbool.h>
#include "ComboCollectibleShimmer.h"

#ifdef __cplusplus
extern "C" {
#endif
/* The model always receives a color. Return the optional shimmer mode. */
int OOT_SampleDoubleDefenseGiColor(uint8_t color[4], bool foreign);
int MM_SampleDoubleDefenseGiColor(uint8_t color[4], bool foreign);
#ifdef __cplusplus
}
#endif

#endif
