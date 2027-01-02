#pragma once
#include "DinPresentation.h"

// Included after the host's equip_helper.h. Use the actual selected rig,
// including during an age transition. Keep foreign and remote poses intact.
static inline bool DinHeld_Palm(const char* path, float* y, float* z) {
    if (!DinPresentation_Seasonal(path))
        return false;
    const bool adult = strstr(path, "/din/adult/") != NULL;
    *y = DinPresentation_GripY(adult);
    *z = DinPresentation_GripZ(adult);
    return true;
}

// All six modes have the same authored shaft. Map +Y to wrist +X and
// move the model's -45.5 grip center to the mirrored right palm. The
// equip helper applies the offset in the rotated frame before scaling.
static inline void DinHeld_Wand(const char* path, float bodyScale, ItemHandPose* pose) {
    float y, z;
    if (!DinHeld_Palm(path, &y, &z))
        return;
    pose->offsetX = -y * bodyScale;
    pose->offsetY = 45.5f * pose->scale;
    pose->offsetZ = -z * bodyScale;
    pose->rotX = pose->rotY = 0.0f;
    pose->rotZ = -90.0f;
}
