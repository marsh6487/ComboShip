#pragma once

#include <math.h>

typedef struct ZoraCascadeBounds {
    float min[3], max[3], lowMin[3], lowMax[3], highMin[3], highMax[3];
} ZoraCascadeBounds;

static inline int ZoraCascade_Bounds(const Vtx* vertices, unsigned count, ZoraCascadeBounds* b) {
    if (!vertices || !count || !b)
        return 0;
    for (int k = 0; k < 3; ++k) {
        b->min[k] = b->max[k] = vertices[0].v.ob[k];
        b->lowMin[k] = b->highMin[k] = 1.e9f;
        b->lowMax[k] = b->highMax[k] = -1.e9f;
    }
    for (unsigned i = 0; i < count; ++i) {
        for (int k = 0; k < 3; ++k) {
            if (!(fabsf(vertices[i].v.ob[k]) <= 26000.f))
                return 0;
            b->min[k] = fminf(b->min[k], vertices[i].v.ob[k]);
            b->max[k] = fmaxf(b->max[k], vertices[i].v.ob[k]);
        }
    }
    const float h = b->max[1] - b->min[1];
    if (h < 10.f || h > 24000.f)
        return 0;
    for (unsigned i = 0; i < count; ++i) {
        const int low = vertices[i].v.ob[1] <= b->min[1] + h * .15f;
        const int high = vertices[i].v.ob[1] >= b->max[1] - h * .15f;
        for (int k = 0; k < 3; ++k) {
            if (low) {
                b->lowMin[k] = fminf(b->lowMin[k], vertices[i].v.ob[k]);
                b->lowMax[k] = fmaxf(b->lowMax[k], vertices[i].v.ob[k]);
            }
            if (high) {
                b->highMin[k] = fminf(b->highMin[k], vertices[i].v.ob[k]);
                b->highMax[k] = fmaxf(b->highMax[k], vertices[i].v.ob[k]);
            }
        }
    }
    return 1;
}
