#pragma once

#include "global.h"

#ifdef __cplusplus
extern "C" {
#endif

// Only the submitted water list is tagged. Preserve the actor's transform,
// animation and existing setup (including the generic XLU helper for Jabu).
void SceneWater_DrawSurface(PlayState* play, const void* displayList, bool setupXlu);
void SceneWater_DrawDomainPool(PlayState* play, const void* displayList);
void SceneWater_DrawCascade(PlayState* play, const void* displayList, bool setupXlu);

#ifdef __cplusplus
}
#endif
