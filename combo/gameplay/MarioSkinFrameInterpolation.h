#pragma once

#include <fast/types.h>

#include "CrossoverMeshInterpolation.h"

#ifdef __cplusplus
extern "C" {
#endif

// Record the local player's submitted body and, if present, the cap in hand.
void FrameInterpolation_RecordMarioSkin(const CrossoverMeshPose* pose, Mtx* destination, float matrices[][4][4],
                                        float headingX, float headingZ, unsigned heldCap);

#ifdef __cplusplus
}
#endif
