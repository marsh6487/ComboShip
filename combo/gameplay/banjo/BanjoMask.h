#ifndef COMBO_BANJO_MASK_H
#define COMBO_BANJO_MASK_H

#include <stdbool.h>

#define BANJO_MASK_ICON "__OTR__textures/icon_item_custom/gItemIconBanjoMaskTex"
#define BANJO_MASK_NAME "__OTR__textures/item_name_custom/gBanjoMaskNameTex"
#define BANJO_MODE_CVAR "gCrossover.BanjoMode"

#ifdef __cplusplus
extern "C" {
#endif

struct PlayState;
struct Player;

bool BanjoMask_Prepare(void);
bool BanjoMask_DrawPlayer(struct PlayState* play, struct Player* player);
bool BanjoMask_DrawGetItem(struct PlayState* play);

#ifdef __cplusplus
}
#endif

#endif
