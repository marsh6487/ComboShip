#ifndef COMBO_MAGIC_JAR_DRAW_H
#define COMBO_MAGIC_JAR_DRAW_H

#include <stdint.h>

struct PlayState;

#ifdef __cplusplus
extern "C" {
#endif

// The caller has drawn the jar body and still owns its model transform.
void NeiGi_DrawMagicJarEnergy(struct PlayState* play, const char* owner, const char* model, const uint8_t color[4]);

#ifdef __cplusplus
}
#endif

#endif
