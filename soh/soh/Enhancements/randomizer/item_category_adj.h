#pragma once

#include <stdbool.h>
#include "../item-tables/ItemTableTypes.h"

#ifdef __cplusplus
extern "C" {
#endif

GetItemCategory Randomizer_AdjustItemCategory(GetItemEntry item);
bool Randomizer_IsStrayFairyReward(GetItemEntry item);

#ifdef __cplusplus
}
#endif
