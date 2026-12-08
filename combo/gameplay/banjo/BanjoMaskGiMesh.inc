#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bk_mesh.h"

enum {
    BANJO_MASK_NATIVE_TRIANGLES = 1031,
    BANJO_MASK_FACE_FIRST = 590,
    BANJO_MASK_FACE_END = 843,
    BANJO_MASK_FACE_TRIANGLES = 257,
    BANJO_MASK_HALF_RIM = 18,
    BANJO_MASK_RIM_POINTS = 2 * BANJO_MASK_HALF_RIM,
    BANJO_MASK_STRAP_SEGMENTS = 24,
    BANJO_MASK_RIVET_SEGMENTS = 8,
    BANJO_MASK_GI_TRIANGLES =
        BANJO_MASK_FACE_TRIANGLES + BANJO_MASK_RIM_POINTS * 11 + BANJO_MASK_STRAP_SEGMENTS * 8 +
        BANJO_MASK_RIVET_SEGMENTS * 2,
    // Clipping a triangle by three planes can add up to three corners.
    BANJO_MASK_CLIP_CORNERS = 6,
};

#define BANJO_MASK_REAR_Z 8.3
#define BANJO_MASK_CHIN_Y 85.2
#define BANJO_MASK_PIVOT_Y 103.7
#define BANJO_MASK_STRAP_RADIUS 13.16923
#define BANJO_MASK_PI 3.14159265358979323846

typedef struct {
    double x, y, z;
} BanjoMaskGiPoint;

typedef struct {
    double r, g, b;
} BanjoMaskGiColor;

typedef struct {
    BanjoMaskGiPoint point;
    double uv[2];
    double color[4];
} BanjoMaskGiVertex;

typedef struct {
    BanjoMaskGiPoint normal;
    double boundary;
} BanjoMaskGiPlane;

static const BanjoMaskGiPlane sBanjoMaskCutPlanes[] = {
    { { 0, 0, 1 }, BANJO_MASK_REAR_Z },
    { { .24, 1, 0 }, BANJO_MASK_CHIN_Y },
    { { -.24, 1, 0 }, BANJO_MASK_CHIN_Y },
};

// The approved rim follows the clipped jaw up past the temple to the crown.
// Mirror it at the two centerline points to keep the leather trim symmetrical.
static const BanjoMaskGiPoint sBanjoMaskHalfRim[BANJO_MASK_HALF_RIM + 1] = {
    { 0, BANJO_MASK_CHIN_Y, 16.0 },
    { 1.39535, 85.53488, 15.76744 },
    { 5.10638, 86.42553, 15.57447 },
    { 10.71429, 87.77143, 16.02857 },
    { 11.31356, 87.91525, 15.68644 },
    { 13.16547, 88.35971, 13.64029 },
    { 14.68666, 88.72480, BANJO_MASK_REAR_Z },
    { 17.74286, 93.70000, BANJO_MASK_REAR_Z },
    { 17.73000, 93.91000, BANJO_MASK_REAR_Z },
    { 17.80000, 94.03333, BANJO_MASK_REAR_Z },
    { 17.81250, 94.26250, BANJO_MASK_REAR_Z },
    { 17.60000, 95.20000, BANJO_MASK_REAR_Z },
    { BANJO_MASK_STRAP_RADIUS, 104.96154, BANJO_MASK_REAR_Z },
    { 10.62500, 110.05000, BANJO_MASK_REAR_Z },
    { 8.78333, 112.86667, BANJO_MASK_REAR_Z },
    { 5.98571, 116.67143, BANJO_MASK_REAR_Z },
    { 4.71250, 117.86250, BANJO_MASK_REAR_Z },
    { 3.35714, 118.64286, BANJO_MASK_REAR_Z },
    { 0, 120.23750, BANJO_MASK_REAR_Z },
};

static BanjoMaskGiPoint BanjoMaskGi_LerpPoint(BanjoMaskGiPoint from, BanjoMaskGiPoint to, double t) {
    return (BanjoMaskGiPoint){ from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t,
                               from.z + (to.z - from.z) * t };
}

static double BanjoMaskGi_PlaneDistance(BanjoMaskGiPoint point, BanjoMaskGiPlane plane) {
    return point.x * plane.normal.x + point.y * plane.normal.y + point.z * plane.normal.z - plane.boundary;
}

static unsigned BanjoMaskGi_Clip(const BanjoMaskGiVertex* input, unsigned count, BanjoMaskGiPlane plane,
                                 BanjoMaskGiVertex* output) {
    unsigned clipped = 0;
    for (unsigned i = 0; i < count; ++i) {
        const BanjoMaskGiVertex* a = &input[i];
        const BanjoMaskGiVertex* b = &input[(i + 1) % count];
        const double da = BanjoMaskGi_PlaneDistance(a->point, plane);
        const double db = BanjoMaskGi_PlaneDistance(b->point, plane);
        if (da >= 0.0) {
            output[clipped++] = *a;
        }
        if ((da < 0.0 && db > 0.0) || (db < 0.0 && da > 0.0)) {
            const double t = da / (da - db);
            BanjoMaskGiVertex* vertex = &output[clipped++];
            vertex->point = BanjoMaskGi_LerpPoint(a->point, b->point, t);
            for (unsigned c = 0; c < 2; ++c) {
                vertex->uv[c] = a->uv[c] + (b->uv[c] - a->uv[c]) * t;
            }
            for (unsigned c = 0; c < 4; ++c) {
                vertex->color[c] = a->color[c] + (b->color[c] - a->color[c]) * t;
            }
        }
    }
    return clipped;
}

static BanjoMaskGiPoint BanjoMaskGi_ViewPoint(BanjoMaskGiPoint p) {
    return (BanjoMaskGiPoint){ p.x * .68, (p.y - BANJO_MASK_PIVOT_Y) * .68,
                               (p.z - BANJO_MASK_REAR_Z) * .43 - 5.6 };
}

static bool BanjoMaskGi_Triangle(BkMesh* mesh, uint8_t material, const BanjoMaskGiVertex* a,
                                const BanjoMaskGiVertex* b, const BanjoMaskGiVertex* c) {
    const BanjoMaskGiVertex* corners[] = { a, b, c };
    const BanjoMaskGiPoint p = BanjoMaskGi_ViewPoint(a->point);
    const BanjoMaskGiPoint q = BanjoMaskGi_ViewPoint(b->point);
    const BanjoMaskGiPoint r = BanjoMaskGi_ViewPoint(c->point);
    const BanjoMaskGiPoint u = { q.x - p.x, q.y - p.y, q.z - p.z };
    const BanjoMaskGiPoint v = { r.x - p.x, r.y - p.y, r.z - p.z };
    const BanjoMaskGiPoint normal = { u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
    if (normal.x * normal.x + normal.y * normal.y + normal.z * normal.z < 1e-10) {
        return true;
    }
    if (mesh->triangleCount == mesh->capacity) {
        return false;
    }
    BkTriangle* triangle = &mesh->triangles[mesh->triangleCount++];
    triangle->material = material;
    const BanjoMaskGiPoint positions[] = { p, q, r };
    for (unsigned i = 0; i < 3; ++i) {
        BkVertex* out = &triangle->corners[i];
        out->position[0] = (float)positions[i].x;
        out->position[1] = (float)positions[i].y;
        out->position[2] = (float)positions[i].z;
        out->uv[0] = (float)corners[i]->uv[0];
        out->uv[1] = (float)corners[i]->uv[1];
        for (unsigned j = 0; j < 4; ++j) {
            out->color[j] = (uint8_t)fmin(255.0, fmax(0.0, corners[i]->color[j]));
        }
    }
    return true;
}

static bool BanjoMaskGi_Face(BkMesh* mesh, const BkMesh* source, const BkModel* model) {
    uint8_t materials[BK_MATERIAL_MAX];
    memset(materials, UINT8_MAX, sizeof(materials));

    // The draw order of asset 0x34E isolates the ears, eyes, muzzle and jaw.
    // Abort if the decoded range no longer matches a head in the bind pose.
    for (unsigned i = BANJO_MASK_FACE_FIRST; i < BANJO_MASK_FACE_END; ++i) {
        const BkTriangle* triangle = &source->triangles[i];
        if (triangle->material >= source->materialCount) {
            return false;
        }
        const BkMaterial* material = &source->materials[triangle->material];
        if (material->texture < BK_NO_TEXTURE || material->texture >= model->textureCount) {
            return false;
        }
        if (material->texture != BK_NO_TEXTURE) {
            const BkTexture* texture = &model->textures[material->texture];
            if (texture->format != BK_TEXTURE_CI4 || !texture->width || !texture->height ||
                texture->width > 32 || texture->height > 32 || !texture->pixels || !texture->palette) {
                return false;
            }
        }

        BanjoMaskGiVertex polygon[2][BANJO_MASK_CLIP_CORNERS];
        for (unsigned j = 0; j < 3; ++j) {
            const BkVertex* vertex = &triangle->corners[j];
            const BanjoMaskGiPoint point = { vertex->position[0], vertex->position[1], vertex->position[2] };
            if (!(fabs(point.x) < 19.0 && point.y > 81.0 && point.y < 123.0 && point.z > -13.0 && point.z < 58.0 &&
                  fabsf(vertex->uv[0]) < 33.0f && fabsf(vertex->uv[1]) < 33.0f)) {
                return false;
            }
            polygon[0][j] = (BanjoMaskGiVertex){ point, { vertex->uv[0], vertex->uv[1] },
                                                { vertex->color[0], vertex->color[1], vertex->color[2],
                                                  vertex->color[3] } };
        }
        unsigned count = 3;
        unsigned buffer = 0;
        for (unsigned plane = 0; plane < sizeof(sBanjoMaskCutPlanes) / sizeof(sBanjoMaskCutPlanes[0]); ++plane) {
            count = BanjoMaskGi_Clip(polygon[buffer], count, sBanjoMaskCutPlanes[plane], polygon[buffer ^ 1]);
            buffer ^= 1;
        }
        if (count < 3) {
            continue;
        }

        uint8_t* materialIndex = &materials[triangle->material];
        if (*materialIndex == UINT8_MAX) {
            if (mesh->materialCount == BK_MATERIAL_MAX) {
                return false;
            }
            *materialIndex = (uint8_t)mesh->materialCount++;
            mesh->materials[*materialIndex] = *material;
        }
        const BanjoMaskGiVertex* clipped = polygon[buffer];
        for (unsigned j = 1; j + 1 < count; ++j) {
            if (!BanjoMaskGi_Triangle(mesh, *materialIndex, &clipped[0], &clipped[j], &clipped[j + 1])) {
                return false;
            }
        }
    }
    return mesh->triangleCount == BANJO_MASK_FACE_TRIANGLES;
}

static BanjoMaskGiColor BanjoMaskGi_Shade(BanjoMaskGiColor color, double light) {
    return (BanjoMaskGiColor){ color.r * light, color.g * light, color.b * light };
}

static BanjoMaskGiVertex BanjoMaskGi_Paint(BanjoMaskGiPoint point, BanjoMaskGiColor color) {
    return (BanjoMaskGiVertex){ point, { 0, 0 }, { color.r, color.g, color.b, 255 } };
}

static bool BanjoMaskGi_Quad(BkMesh* mesh, uint8_t material, const BanjoMaskGiVertex corners[4]) {
    return BanjoMaskGi_Triangle(mesh, material, &corners[0], &corners[1], &corners[2]) &&
           BanjoMaskGi_Triangle(mesh, material, &corners[0], &corners[2], &corners[3]);
}

static bool BanjoMaskGi_Band(BkMesh* mesh, uint8_t material, BanjoMaskGiPoint a, BanjoMaskGiPoint b, BanjoMaskGiPoint c,
                             BanjoMaskGiPoint d, BanjoMaskGiColor outer, BanjoMaskGiColor inner) {
    const BanjoMaskGiVertex corners[] = {
        BanjoMaskGi_Paint(a, outer), BanjoMaskGi_Paint(b, outer), BanjoMaskGi_Paint(c, inner), BanjoMaskGi_Paint(d, inner),
    };
    return BanjoMaskGi_Quad(mesh, material, corners);
}

static BanjoMaskGiPoint BanjoMaskGi_RimPoint(unsigned index) {
    if (index <= BANJO_MASK_HALF_RIM) {
        return sBanjoMaskHalfRim[index];
    }
    BanjoMaskGiPoint point = sBanjoMaskHalfRim[BANJO_MASK_RIM_POINTS - index];
    point.x = -point.x;
    return point;
}

static BanjoMaskGiPoint BanjoMaskGi_InnerPoint(BanjoMaskGiPoint point) {
    return (BanjoMaskGiPoint){ point.x * .94, BANJO_MASK_PIVOT_Y + (point.y - BANJO_MASK_PIVOT_Y) * .94, point.z - 1.9 };
}

static BanjoMaskGiPoint BanjoMaskGi_LinerPoint(BanjoMaskGiPoint center, BanjoMaskGiPoint edge, double radius,
                                              double depth) {
    BanjoMaskGiPoint point = BanjoMaskGi_LerpPoint(center, edge, radius);
    point.z = center.z + (edge.z - center.z) * depth;
    return point;
}

static BanjoMaskGiVertex BanjoMaskGi_LinerVertex(BanjoMaskGiPoint point, double radial) {
    const double angle = atan2(point.y - BANJO_MASK_PIVOT_Y, point.x);
    const double light = (.43 + .57 * radial) * (1 + .18 * sin(angle));
    return BanjoMaskGi_Paint(point, BanjoMaskGi_Shade((BanjoMaskGiColor){ 112, 69, 45 }, light));
}

static bool BanjoMaskGi_Trim(BkMesh* mesh, uint8_t material) {
    const BanjoMaskGiPoint center = { 0, 104.0, 19.5 };
    const double radius[] = { 1.0, .77, .49, .24 };
    const double depth[] = { 1.0, .66, .27, .09 };
    const BanjoMaskGiColor edge = { 149, 94, 54 }, bevel = { 184, 121, 73 }, inside = { 101, 59, 38 };
    const BanjoMaskGiVertex liningCenter = BanjoMaskGi_LinerVertex(center, 0.0);

    for (unsigned i = 0; i < BANJO_MASK_RIM_POINTS; ++i) {
        const BanjoMaskGiPoint a = BanjoMaskGi_RimPoint(i);
        const BanjoMaskGiPoint b = BanjoMaskGi_RimPoint((i + 1) % BANJO_MASK_RIM_POINTS);
        const BanjoMaskGiPoint ai = BanjoMaskGi_InnerPoint(a), bi = BanjoMaskGi_InnerPoint(b);
        BanjoMaskGiPoint am = BanjoMaskGi_LerpPoint(a, ai, .5), bm = BanjoMaskGi_LerpPoint(b, bi, .5);
        am.z -= .45;
        bm.z -= .45;
        if (!BanjoMaskGi_Band(mesh, material, a, b, bm, am, edge, bevel) ||
            !BanjoMaskGi_Band(mesh, material, am, bm, bi, ai, bevel, inside)) {
            return false;
        }

        BanjoMaskGiVertex lastA = BanjoMaskGi_LinerVertex(ai, radius[0]);
        BanjoMaskGiVertex lastB = BanjoMaskGi_LinerVertex(bi, radius[0]);
        for (unsigned ring = 1; ring < sizeof(radius) / sizeof(radius[0]); ++ring) {
            const BanjoMaskGiVertex nextA =
                BanjoMaskGi_LinerVertex(BanjoMaskGi_LinerPoint(center, ai, radius[ring], depth[ring]), radius[ring]);
            const BanjoMaskGiVertex nextB =
                BanjoMaskGi_LinerVertex(BanjoMaskGi_LinerPoint(center, bi, radius[ring], depth[ring]), radius[ring]);
            const BanjoMaskGiVertex corners[] = { lastA, lastB, nextB, nextA };
            if (!BanjoMaskGi_Quad(mesh, material, corners)) {
                return false;
            }
            lastA = nextA;
            lastB = nextB;
        }
        if (!BanjoMaskGi_Triangle(mesh, material, &lastA, &lastB, &liningCenter)) {
            return false;
        }
    }
    return true;
}

static BanjoMaskGiPoint BanjoMaskGi_StrapPoint(double angle, double outward, double top) {
    const double curve = sin(angle);
    return (BanjoMaskGiPoint){ (BANJO_MASK_STRAP_RADIUS + outward) * cos(angle), 104.0 + top * 1.35 - 1.8 * curve,
                               BANJO_MASK_REAR_Z + .15 - (25.0 + outward) * curve };
}

static bool BanjoMaskGi_Strap(BkMesh* mesh, uint8_t material) {
    for (unsigned i = 0; i < BANJO_MASK_STRAP_SEGMENTS; ++i) {
        const double a = i * BANJO_MASK_PI / BANJO_MASK_STRAP_SEGMENTS;
        const double b = (i + 1) * BANJO_MASK_PI / BANJO_MASK_STRAP_SEGMENTS;
        const double light = .88 + .12 * cos((a + b) * .5);
        const BanjoMaskGiColor leather = BanjoMaskGi_Shade((BanjoMaskGiColor){ 113, 64, 38 }, light);
        for (unsigned wall = 0; wall < 2; ++wall) {
            const double outward = wall * .78;
            const BanjoMaskGiColor shade = BanjoMaskGi_Shade(leather, wall ? 1.0 : .73);
            if (!BanjoMaskGi_Band(mesh, material, BanjoMaskGi_StrapPoint(a, outward, -1),
                                 BanjoMaskGi_StrapPoint(b, outward, -1), BanjoMaskGi_StrapPoint(b, outward, 1),
                                 BanjoMaskGi_StrapPoint(a, outward, 1), BanjoMaskGi_Shade(shade, .84),
                                 BanjoMaskGi_Shade(shade, 1.1))) {
                return false;
            }
        }
        const BanjoMaskGiColor edge = BanjoMaskGi_Shade(leather, 1.37);
        for (int top = -1; top <= 1; top += 2) {
            if (!BanjoMaskGi_Band(mesh, material, BanjoMaskGi_StrapPoint(a, 0, top), BanjoMaskGi_StrapPoint(b, 0, top),
                                 BanjoMaskGi_StrapPoint(b, .78, top), BanjoMaskGi_StrapPoint(a, .78, top), edge, edge)) {
                return false;
            }
        }
    }

    for (int side = -1; side <= 1; side += 2) {
        const double pad = side * (BANJO_MASK_STRAP_RADIUS + .78);
        const BanjoMaskGiPoint center = { pad + side * .55, 104.0, BANJO_MASK_REAR_Z + .05 };
        const BanjoMaskGiVertex rivet = BanjoMaskGi_Paint(center, (BanjoMaskGiColor){ 235, 174, 86 });
        for (unsigned i = 0; i < BANJO_MASK_RIVET_SEGMENTS; ++i) {
            const double a = i * 2.0 * BANJO_MASK_PI / BANJO_MASK_RIVET_SEGMENTS;
            const double b = (i + 1) * 2.0 * BANJO_MASK_PI / BANJO_MASK_RIVET_SEGMENTS;
            const BanjoMaskGiVertex start =
                BanjoMaskGi_Paint((BanjoMaskGiPoint){ pad, center.y + 1.55 * cos(a), center.z + 1.55 * sin(a) },
                                  (BanjoMaskGiColor){ 129, 77, 38 });
            const BanjoMaskGiVertex end =
                BanjoMaskGi_Paint((BanjoMaskGiPoint){ pad, center.y + 1.55 * cos(b), center.z + 1.55 * sin(b) },
                                  (BanjoMaskGiColor){ 173, 112, 52 });
            if (!BanjoMaskGi_Triangle(mesh, material, &rivet, &start, &end)) {
                return false;
            }
        }
    }
    return true;
}

// Called with the loaded Banjo player model from a supported ROM and an initialized output mesh.
static bool BanjoMask_BuildGiMesh(BkMesh* mesh, const BkModel* model) {
    if (!mesh || !model || !model->data || !model->textures || model->textureCount != 24 || !model->boneCount ||
        model->boneCount > BK_BONE_MAX || model->size < 8 || !model->geoOffset || model->geoOffset > model->size - 8 ||
        !model->gfxOffset || model->gfxOffset > model->size - 8 || model->verticesOffset >= model->size ||
        !model->bonesOffset || model->bonesOffset > model->size ||
        model->size - model->bonesOffset < 8u + 16u * model->boneCount ||
        !isfinite(model->boneScale)) {
        return false;
    }

    BkBoneChannels channels[BK_BONE_MAX] = { 0 };
    BkMatrix bones[BK_BONE_MAX];
    int16_t selectors[BK_SELECTOR_COUNT] = { 0 };
    for (unsigned i = 0; i < BK_BONE_MAX; ++i) {
        channels[i].values[3] = channels[i].values[4] = channels[i].values[5] = 1.0f;
    }
    for (unsigned i = 0x12; i <= 0x29; ++i) {
        selectors[i] = 1;
    }
    BkModel_ComputeBoneMatrices(model, channels, bones);
    BkMesh native = { 0 };
    BkMesh_Build(&native, model, bones, selectors);
    if (native.triangleCount != BANJO_MASK_NATIVE_TRIANGLES || !native.materialCount ||
        native.materialCount > BK_MATERIAL_MAX) {
        BkMesh_Free(&native);
        return false;
    }

    BkMesh shape = { 0 };
    shape.capacity = BANJO_MASK_GI_TRIANGLES;
    shape.triangles = malloc(shape.capacity * sizeof(*shape.triangles));
    const bool face =
        shape.triangles && BanjoMaskGi_Face(&shape, &native, model) && shape.materialCount < BK_MATERIAL_MAX;
    BkMesh_Free(&native);
    if (face) {
        const uint8_t trim = (uint8_t)shape.materialCount++;
        shape.materials[trim] = (BkMaterial){ .texture = BK_NO_TEXTURE };
        if (BanjoMaskGi_Trim(&shape, trim) && BanjoMaskGi_Strap(&shape, trim) &&
            shape.triangleCount == BANJO_MASK_GI_TRIANGLES) {
            BkMesh_Free(mesh);
            *mesh = shape;
            return true;
        }
    }
    BkMesh_Free(&shape);
    return false;
}

#undef BANJO_MASK_REAR_Z
#undef BANJO_MASK_CHIN_Y
#undef BANJO_MASK_PIVOT_Y
#undef BANJO_MASK_STRAP_RADIUS
#undef BANJO_MASK_PI
