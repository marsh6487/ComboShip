#pragma once
#include "DinPresentation.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float x, y, z;
} DinGripVec;

typedef struct {
    DinGripVec axis[3];
} DinGripMat;

typedef struct {
    int16_t x, y, z;
} DinGripRotation;

typedef struct {
    bool leadActive;
    bool supportActive;
    DinGripRotation arm[6];
} DinTwoHandDraw;

typedef struct {
    DinGripVec elbow;
    DinGripVec wrist;
    DinGripMat upper;
    DinGripMat forearm;
    DinGripMat hand;
} DinGripArm;

static inline DinGripVec DinGrip_Add(DinGripVec a, DinGripVec b) {
    return (DinGripVec){ a.x + b.x, a.y + b.y, a.z + b.z };
}

static inline DinGripVec DinGrip_Sub(DinGripVec a, DinGripVec b) {
    return (DinGripVec){ a.x - b.x, a.y - b.y, a.z - b.z };
}

static inline DinGripVec DinGrip_Scale(DinGripVec v, float s) {
    return (DinGripVec){ v.x * s, v.y * s, v.z * s };
}

static inline float DinGrip_Dot(DinGripVec a, DinGripVec b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline DinGripVec DinGrip_Cross(DinGripVec a, DinGripVec b) {
    return (DinGripVec){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

static inline float DinGrip_Length(DinGripVec v) {
    return sqrtf(DinGrip_Dot(v, v));
}

static inline DinGripVec DinGrip_Transform(DinGripMat m, DinGripVec v) {
    return DinGrip_Add(DinGrip_Add(DinGrip_Scale(m.axis[0], v.x), DinGrip_Scale(m.axis[1], v.y)),
                       DinGrip_Scale(m.axis[2], v.z));
}

static inline DinGripMat DinGrip_Compose(DinGripMat a, DinGripMat b) {
    return (DinGripMat){ { DinGrip_Transform(a, b.axis[0]), DinGrip_Transform(a, b.axis[1]),
                           DinGrip_Transform(a, b.axis[2]) } };
}

static inline DinGripMat DinGrip_Relative(DinGripMat parent, DinGripMat child) {
    DinGripMat local;
    for (int i = 0; i < 3; i++) {
        local.axis[i] =
            (DinGripVec){ DinGrip_Dot(child.axis[i], parent.axis[0]), DinGrip_Dot(child.axis[i], parent.axis[1]),
                          DinGrip_Dot(child.axis[i], parent.axis[2]) };
    }
    return local;
}

static inline DinGripMat DinGrip_Matrix(DinGripRotation rotation) {
    const float unit = 0.00009587379924f;
    const float sx = sinf(rotation.x * unit), cx = cosf(rotation.x * unit);
    const float sy = sinf(rotation.y * unit), cy = cosf(rotation.y * unit);
    const float sz = sinf(rotation.z * unit), cz = cosf(rotation.z * unit);
    return (DinGripMat){ { { cz * cy, sz * cy, -sy },
                           { cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, cy * sx },
                           { cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx } } };
}

static inline DinGripRotation DinGrip_Angles(DinGripMat m) {
    const float unit = 10430.37835047f;
    const float cosPitch = hypotf(m.axis[0].x, m.axis[0].y);
    const float roll = cosPitch > 0.0001f ? atan2f(m.axis[1].z, m.axis[2].z) : 0.0f;
    const float yaw = atan2f(-m.axis[0].z, cosPitch);
    const float facing = cosPitch > 0.0001f ? atan2f(m.axis[0].y, m.axis[0].x) : atan2f(-m.axis[1].x, m.axis[1].y);
    return (DinGripRotation){ (int16_t)lroundf(roll * unit), (int16_t)lroundf(yaw * unit),
                              (int16_t)lroundf(facing * unit) };
}

static inline DinGripArm DinGrip_Forward(const DinGripVec joints[3], const DinGripRotation rotations[3]) {
    DinGripArm arm;
    arm.upper = DinGrip_Matrix(rotations[0]);
    arm.forearm = DinGrip_Compose(arm.upper, DinGrip_Matrix(rotations[1]));
    arm.hand = DinGrip_Compose(arm.forearm, DinGrip_Matrix(rotations[2]));
    arm.elbow = DinGrip_Add(joints[0], DinGrip_Transform(arm.upper, joints[1]));
    arm.wrist = DinGrip_Add(arm.elbow, DinGrip_Transform(arm.forearm, joints[2]));
    return arm;
}

static inline float DinGrip_Smooth(float value) {
    const float x = fmaxf(0.0f, fminf(value, 1.0f));
    return x * x * (3.0f - 2.0f * x);
}

static inline DinGripVec DinGrip_Perpendicular(DinGripVec value, DinGripVec axis) {
    return DinGrip_Sub(value, DinGrip_Scale(axis, DinGrip_Dot(value, axis)));
}

typedef struct {
    float w, x, y, z;
} DinGripQuat;

static inline DinGripQuat DinGrip_Quat(DinGripRotation rotation) {
    const float half = 0.00004793689962f;
    const float sx = sinf(rotation.x * half), cx = cosf(rotation.x * half);
    const float sy = sinf(rotation.y * half), cy = cosf(rotation.y * half);
    const float sz = sinf(rotation.z * half), cz = cosf(rotation.z * half);
    return (DinGripQuat){ cx * cy * cz + sx * sy * sz, sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz,
                          cx * cy * sz - sx * sy * cz };
}

static inline DinGripRotation DinGrip_BlendRotation(DinGripRotation from, DinGripRotation to, float weight) {
    if (weight >= 1.0f)
        return to;
    const DinGripQuat a = DinGrip_Quat(from), b = DinGrip_Quat(to);
    const float dot = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    const float first = 1.0f - weight;
    const float second = dot < 0.0f ? -weight : weight;
    const float w = a.w * first + b.w * second, x = a.x * first + b.x * second;
    const float y = a.y * first + b.y * second, z = a.z * first + b.z * second;
    const float k = 2.0f / (w * w + x * x + y * y + z * z);
    const DinGripMat result = { { { 1.0f - k * (y * y + z * z), k * (x * y + w * z), k * (x * z - w * y) },
                                  { k * (x * y - w * z), 1.0f - k * (x * x + z * z), k * (y * z + w * x) },
                                  { k * (x * z + w * y), k * (y * z - w * x), 1.0f - k * (x * x + y * y) } } };
    return DinGrip_Angles(result);
}

static inline DinGripVec DinGrip_Unit(DinGripVec v) {
    return DinGrip_Scale(v, 1.0f / DinGrip_Length(v));
}

// Map the measured bone (not an idealized local +X segment) onto its solved
// direction. Control axial twist separately so the elbow follows its hinge
// and the bracelet follows its palm.
static inline DinGripMat DinGrip_Frame(DinGripVec direction, DinGripVec normal) {
    DinGripVec x = DinGrip_Unit(direction);
    DinGripVec y = DinGrip_Unit(DinGrip_Cross(normal, x));
    return (DinGripMat){ { x, y, DinGrip_Cross(x, y) } };
}

static inline DinGripMat DinGrip_Segment(DinGripVec bone, DinGripVec direction, DinGripVec normal) {
    const DinGripMat bind = DinGrip_Frame(bone, (DinGripVec){ 0, 0, 1 });
    const DinGripMat identity = { { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
    return DinGrip_Compose(DinGrip_Frame(direction, normal), DinGrip_Relative(bind, identity));
}

static inline bool DinGrip_SolveArm(const DinGripVec joints[3], DinGripVec wrist, DinGripMat hand, float outward,
                                    float weight, DinGripRotation rotations[3]) {
    const float u = DinGrip_Length(joints[1]), v = DinGrip_Length(joints[2]);
    const DinGripVec offset = DinGrip_Sub(wrist, joints[0]);
    const float d = DinGrip_Length(offset);
    if (d <= fabsf(u - v) + 1.0f || d >= u + v || weight <= 0.0f)
        return false;
    const DinGripVec axis = DinGrip_Scale(offset, 1.0f / d);
    const DinGripVec pole = DinGrip_Perpendicular((DinGripVec){ -0.34f, 0.08f, 0.9f * outward }, axis);
    if (DinGrip_Length(pole) < 0.05f)
        return false;
    const float along = (d * d + u * u - v * v) / (2.0f * d);
    const DinGripVec upperDir = DinGrip_Add(
        DinGrip_Scale(axis, along), DinGrip_Scale(DinGrip_Unit(pole), sqrtf(fmaxf(0.0f, u * u - along * along))));
    const DinGripVec foreDir = DinGrip_Sub(offset, upperDir);
    const DinGripVec hinge = DinGrip_Unit(DinGrip_Cross(axis, pole));
    const DinGripVec cuff = DinGrip_Perpendicular(hand.axis[2], DinGrip_Unit(foreDir));
    if (DinGrip_Length(cuff) < 0.1f)
        return false;
    // Distribute palm roll over both segments instead of forcing all of it
    // through a single joint. Stay on the hinge side of an opposed normal.
    const DinGripVec palmNormal = DinGrip_Unit(cuff);
    const DinGripVec upperNormal = DinGrip_Add(hinge, DinGrip_Scale(palmNormal, 0.45f));
    const DinGripVec foreNormal = DinGrip_Add(palmNormal, DinGrip_Scale(hinge, 0.3f));
    const DinGripMat upper = DinGrip_Segment(joints[1], upperDir, upperNormal);
    const DinGripMat fore = DinGrip_Segment(joints[2], foreDir, foreNormal);
    const DinGripMat local[3] = { upper, DinGrip_Relative(upper, fore), DinGrip_Relative(fore, hand) };
    for (int i = 0; i < 3; ++i)
        rotations[i] = DinGrip_BlendRotation(rotations[i], DinGrip_Angles(local[i]), weight);
    return true;
}

// The shared Din contact clips all end on the same six rotations. Approach
// that pose continuously during draw and stow, including wrapped angles.
static inline float DinGrip_ContactWeight(const DinGripRotation pose[6]) {
    static const DinGripRotation contact[6] = {
        { 5449, -184, 25613 },  { 2617, 6490, -6736 },  { 9572, -11591, -18170 },
        { -4751, 396, -31947 }, { 3650, 4169, -11665 }, { -1005, -2788, -13181 },
    };
    float delta = 0.0f;
    for (int i = 0; i < 6; ++i) {
        const DinGripQuat a = DinGrip_Quat(pose[i]), b = DinGrip_Quat(contact[i]);
        const float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        delta += 1.0f - dot * dot;
    }
    // Release early on stow. Ignore quaternion roundoff at the exact contact pose.
    const float distance = sqrtf(fmaxf(0.0f, delta / 6.0f));
    return distance < 0.001f ? 1.0f : 1.0f - DinGrip_Smooth(sqrtf(distance / 0.33f));
}

// Measured centers of the curled sword grips. Test the resulting pose instead
// of keeping a last-frame flag across morphs, scene loads or player changes.
static inline bool DinGrip_HasSwordContact(const DinGripVec joints[6], bool adult, const DinGripRotation arm[6]) {
    // Both elbows in the fitted clips are hinges with under 7 degrees of
    // off-axis rotation. Legacy ready poses can also have aligned palms.
    for (int i = 1; i <= 4; i += 3) {
        if (arm[i].x < -1536 || arm[i].x > 1536 || arm[i].y < -1536 || arm[i].y > 1536)
            return false;
    }
    const DinGripArm left = DinGrip_Forward(joints, arm);
    const DinGripArm right = DinGrip_Forward(joints + 3, arm + 3);
    if (DinGrip_Dot(left.hand.axis[0], right.hand.axis[0]) < 0.98f)
        return false;
    const DinGripVec handle = adult ? (DinGripVec){ -424, 455, -165 } : (DinGripVec){ -326, 313, -120 };
    const DinGripVec palm = adult ? (DinGripVec){ 0, 470, 160 } : (DinGripVec){ 0, 340, 123 };
    const DinGripVec target = DinGrip_Add(left.wrist, DinGrip_Transform(left.hand, handle));
    const DinGripVec grip = DinGrip_Add(right.wrist, DinGrip_Transform(right.hand, palm));
    // Allow the small arc between sampled frames during native angle interpolation.
    return DinGrip_Length(DinGrip_Sub(target, grip)) < (adult ? 100.0f : 76.0f);
}

static inline void DinGrip_Retarget(const DinGripVec joints[6], bool adult, bool swing, DinTwoHandDraw* draw) {
    const DinGripArm lead = DinGrip_Forward(joints, draw->arm);
    const DinGripArm support = DinGrip_Forward(joints + 3, draw->arm + 3);
    const float reach = DinGrip_Length(joints[1]) + DinGrip_Length(joints[2]);
    if (reach < 1.0f)
        return;
    const float spacing = adult ? 424.0f : 326.0f;
    const float y = DinPresentation_GripY(adult), z = DinPresentation_GripZ(adult);
    const DinGripVec primary = { 0, y, z }, secondary = { 0, y, -z };
    // Only acquire a shared grip once the animation brings both hands together.
    // Preserve the attacking wrist, including its weapon roll, on active swings.
    const DinGripVec original = DinGrip_Add(lead.wrist, DinGrip_Transform(lead.hand, primary));
    const DinGripVec other = DinGrip_Add(support.wrist, DinGrip_Transform(support.hand, secondary));
    const DinGripVec expected = DinGrip_Sub(original, DinGrip_Scale(lead.hand.axis[0], spacing));
    const float miss = DinGrip_Length(DinGrip_Sub(other, expected)) / reach;
    const float contact = swing ? 0.0f : DinGrip_ContactWeight(draw->arm);
    const float follow = contact > 0.0f ? contact : 1.0f - DinGrip_Smooth((miss - 0.19f) / 0.32f);
    if (follow <= 0.0f)
        return;

    const DinGripVec shoulders = DinGrip_Scale(DinGrip_Add(joints[0], joints[3]), 0.5f);
    const DinGripVec ready = DinGrip_Add(shoulders, DinGrip_Scale((DinGripVec){ -0.50f, 0.83f, 0.0f }, reach));
    const DinGripVec center = DinGrip_Sub(original, DinGrip_Scale(lead.hand.axis[0], 0.5f * spacing));
    const float settle = contact > 0.0f ? 1.0f
                         : swing        ? 0.0f
                                        : DinGrip_Smooth((lead.hand.axis[0].y - 0.20f) / 0.45f) *
                                       DinGrip_Smooth((lead.hand.axis[0].x - 0.15f) / 0.48f);
    const DinGripMat basis = contact > 0.0f ? DinGrip_Matrix((DinGripRotation){ -711, -2091, 8276 }) : lead.hand;
    const DinGripVec grip = contact > 0.0f ? DinGrip_Add(ready, DinGrip_Scale(basis.axis[0], spacing * 0.5f))
                                           : DinGrip_Add(original, DinGrip_Scale(DinGrip_Sub(ready, center), settle));
    // Roll each wrist around the same shaft in opposite directions. Copying
    // the primary hand matrix to the support hand kinks both forearms.
    const DinGripMat left =
        DinGrip_Compose(basis, DinGrip_Matrix((DinGripRotation){ (int16_t)(-7100 * settle), 0, 0 }));
    const DinGripMat right = DinGrip_Compose(basis, DinGrip_Matrix((DinGripRotation){ 7100, 0, 0 }));
    if (settle > 0.0f) {
        draw->leadActive = DinGrip_SolveArm(joints, DinGrip_Sub(grip, DinGrip_Transform(left, primary)), left, 1.0f,
                                            follow, draw->arm);
        if (!draw->leadActive)
            return;
    }
    const DinGripVec lower = DinGrip_Sub(grip, DinGrip_Scale(basis.axis[0], spacing));
    draw->supportActive = DinGrip_SolveArm(joints + 3, DinGrip_Sub(lower, DinGrip_Transform(right, secondary)), right,
                                           -1.0f, follow, draw->arm + 3);
    if (!draw->supportActive)
        draw->leadActive = false;
}
