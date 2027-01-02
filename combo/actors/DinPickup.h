#pragma once
#include "DinPresentation.h"
#include <math.h>

typedef struct {
    float lower;
    float scale;
} DinPickupFit;

// Signed distance to the upper safe edge in clip space. Keep the spinning
// model and its glow below the tracker area, regardless of FOV or pitch.
// The usual 0.20/0.21 GI matrices put the authored top at 9.6/10.1 units.
// Prefer retaining the original model size while there is room over the hands.
static inline DinPickupFit DinPickup_Fit(const MtxF* m, float x, float y, float z) {
    DinPickupFit fit = { 0.0f, 1.0f };
    const float limit = 0.76f;
    const float w = m->wx * x + m->wy * y + m->wz * z + m->ww;
    const float a = m->yx - limit * m->wx, b = m->yy - limit * m->wy, c = m->yz - limit * m->wz;
    const float norm = sqrtf(a * a + b * b + c * c);
    if (!(w > 0.01f && b > 0.01f && norm > 0.01f))
        return fit;
    const float gap = limit * m->ww - m->yw - a * x - b * y - c * z;
    const float radius = 11.5f * norm;
    if (gap >= radius)
        return fit;
    fit.lower = fminf(4.0f, (radius - gap) / b);
    fit.scale = fminf(1.0f, fmaxf(0.6f, (gap + b * fit.lower) / radius));
    // Bound corrections on extreme cutaways so the item stays above the palms.
    fit.lower = fminf(9.0f, fmaxf(fit.lower, (radius * fit.scale - gap) / b));
    return fit;
}
