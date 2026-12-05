#ifndef SSBB_SPAWN_H
#define SSBB_SPAWN_H

#include "z64.h"

#ifdef __cplusplus
extern "C" {
#endif

s32 PikachuForm_IsSelected(void);
s32 PikachuForm_HasAnimations(void);
u16 PikachuForm_FilterInput(PlayState* play, Player* player, Input* input);
void PikachuForm_Update(PlayState* play, Player* player, u16 attackPress);
void PikachuForm_Destroy(PlayState* play);
s32 PikachuForm_Draw(PlayState* play, Player* player);
s32 PikachuForm_DrawPause(PlayState* play);

struct SSBBAnim;
const struct SSBBAnim* PikachuForm_GetAnimation(s32 index);

#ifdef __cplusplus
}
#endif

#endif // SSBB_SPAWN_H
