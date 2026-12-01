#pragma once

#include <math.h>
#include <stdbool.h>

static inline float PlayerSkinVolume_Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static inline void PlayerSkinVolume_Cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

// Remove some of the axis compression of a two-bone linear blend. Three
// polar iterations recover the rotation for the normal range of joint angles.
// Keep the hinge fixed in bind space, so the result also retains any spring
// translation that was applied to the linear matrix by the caller.
static inline bool PlayerSkinVolume_Correct(float matrix[16], float scale, const float pivot[3], float strength) {
    if (!(scale > .00001f && scale < 10.f && strength > 0.f && strength <= 1.f))
        return false;
    float basis[3][3];
    for (int col = 0; col < 3; ++col)
        for (int row = 0; row < 3; ++row)
            basis[col][row] = matrix[col * 4 + row] / scale;
    for (int iteration = 0; iteration < 3; ++iteration) {
        float inverseTranspose[3][3];
        PlayerSkinVolume_Cross(basis[1], basis[2], inverseTranspose[0]);
        PlayerSkinVolume_Cross(basis[2], basis[0], inverseTranspose[1]);
        PlayerSkinVolume_Cross(basis[0], basis[1], inverseTranspose[2]);
        const float det = PlayerSkinVolume_Dot(basis[0], inverseTranspose[0]);
        // Degenerate blends and mirrored transforms keep the established path.
        if (!(det > .08f && det < 4.f))
            return false;
        for (int col = 0; col < 3; ++col)
            for (int row = 0; row < 3; ++row)
                basis[col][row] = .5f * (basis[col][row] + inverseTranspose[col][row] / det);
    }
    for (int col = 0; col < 3; ++col) {
        for (int row = 0; row < 3; ++row) {
            const int at = col * 4 + row;
            const float correction = strength * (scale * basis[col][row] - matrix[at]);
            matrix[at] += correction;
            matrix[12 + row] -= correction * pivot[col];
        }
    }
    return true;
}
