#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool SOHTwilightPrincessTargeting_TryPlayCamera(void);
bool MMTwilightPrincessTargeting_TryPlayCamera(void);

#ifdef __cplusplus
}

void SOHTwilightPrincessTargeting_Init();
void SOHTwilightPrincessTargeting_Mix(int16_t* output, size_t frames);
void SOHTwilightPrincessTargeting_Reset();
#endif
