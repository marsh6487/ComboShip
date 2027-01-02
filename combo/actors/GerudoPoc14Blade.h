#pragma once
// Coordinates of the straight Din-style blade, generated from the native asset fit.
// The small-age presentation scales uniformly; blade damage/equipment state is untouched.
static inline void GerudoPoc14_BladePoints(bool adult, bool right, Vec3f* tip, Vec3f* base) {
    const float scale = adult ? 1.0f : 0.7036f;
    const float y = 460.9988f * scale;
    const float z = (right ? 118.7421f : -118.7421f) * scale;
    tip->x = 3038.4012f * scale;
    tip->y = y;
    tip->z = z;
    base->x = 426.0746f * scale;
    base->y = y;
    base->z = z;
}
