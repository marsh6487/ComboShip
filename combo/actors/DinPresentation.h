#pragma once

#include <stdbool.h>
#include <string.h>

static inline bool DinPresentation_Seasonal(const char* path) {
    return path && strstr(path, "objects/seasonal_outfits/din/") != NULL;
}

// Palm centers in local wrist coordinates. The thumb points along weapon +X.
// The grip meshes curl toward -Z on the left, +Z on the right.
static inline float DinPresentation_GripY(bool adult) {
    return adult ? 505.0f : 380.0f;
}
static inline float DinPresentation_GripZ(bool adult) {
    return adult ? -130.0f : -105.0f;
}
