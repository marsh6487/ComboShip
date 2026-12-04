#ifndef COMBO_MARIO_SKIN_ROOT_H
#define COMBO_MARIO_SKIN_ROOT_H

#include <float.h>

#include "MarioSkinAnimation.h"

// The stock libsm64 high-poly body emits the same pelvis triangles first
// for each cap variant. Fit the posed pelvis using the first four corners,
// then check both remaining corners before using the result.
static inline bool MarioSkin_RecoverRoot(const float* positions, uint16_t triangleCount,
                                         const MarioSkinTransform* pelvis, MarioSkinTransform* root) {
    if (positions == NULL || triangleCount < 2 || pelvis == NULL || root == NULL) {
        return false;
    }

    MarioSkinTransform recovered;
    for (size_t axis = 0; axis < 3; ++axis) {
        const float first = positions[axis];
        // In joint space, the edges from the first corner are (0, 0, 68),
        // (31, 9, 8) and (82, -62, 34).
        const float z = (positions[3 + axis] - first) / 68.f;
        const float edgeX = positions[6 + axis] - first - 8.f * z;
        const float edgeY = positions[9 + axis] - first - 34.f * z;
        const float x = (62.f * edgeX + 9.f * edgeY) / 2660.f;
        const float y = (82.f * edgeX - 31.f * edgeY) / 2660.f;
        // Remove the first corner's local position (-9, 73, -34).
        const float origin = first + 9.f * x - 73.f * y + 34.f * z;
        // Stock positions are floats in SM64 world units, so subtraction
        // loses precision as Mario gets farther from the scene origin.
        const float tolerance = 0.002f + 8.f * FLT_EPSILON * fabsf(first);
        if (!(fabsf(55.f * x - 61.f * y - 36.f * z + origin - positions[12 + axis]) <= tolerance) ||
            !(fabsf(44.f * x - 10.f * y - 92.f * z + origin - positions[15 + axis]) <= tolerance)) {
            return false;
        }

        // Strip the sampled pelvis pose. Its rotation is orthonormal.
        float* row = recovered.m[axis];
        for (size_t jointAxis = 0; jointAxis < 3; ++jointAxis) {
            const float* local = pelvis->m[jointAxis];
            row[jointAxis] = x * local[0] + y * local[1] + z * local[2];
        }
        row[3] = origin - row[0] * pelvis->m[0][3] - row[1] * pelvis->m[1][3] - row[2] * pelvis->m[2][3];
        if (!isfinite(row[3])) {
            return false;
        }
    }

    const float* x = recovered.m[0];
    const float* y = recovered.m[1];
    const float* z = recovered.m[2];
    // The stock model scale is 0.25. Leave room for nonuniform poses,
    // including the 0.05 actor scale on the squished vertical axis.
    for (size_t axis = 0; axis < 3; ++axis) {
        const float scaleSquared = x[axis] * x[axis] + y[axis] * y[axis] + z[axis] * z[axis];
        if (!(scaleSquared >= 0.01f * 0.01f && scaleSquared <= 2.f * 2.f)) {
            return false;
        }
    }
    const float determinant =
        x[0] * (y[1] * z[2] - y[2] * z[1]) - x[1] * (y[0] * z[2] - y[2] * z[0]) + x[2] * (y[0] * z[1] - y[1] * z[0]);
    if (!(determinant > 0.f)) {
        return false;
    }

    *root = recovered;
    return true;
}

#endif
