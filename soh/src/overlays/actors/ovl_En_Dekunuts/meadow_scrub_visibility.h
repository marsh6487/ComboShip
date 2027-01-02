#ifndef MEADOW_SCRUB_VISIBILITY_H
#define MEADOW_SCRUB_VISIBILITY_H

// Only full, opaque spans of the original spot05 maze, verified against the fitted-wall Alt mesh.
// Keep the doorway gaps separate. A different visual layout can retain collision, so this is opt-in.
typedef struct {
    s16 z;
    s16 left;
    s16 right;
    s16 facing;
    u16 firstPoly;
} MeadowScrubWall;

static inline bool MeadowScrub_WallMatches(const CollisionHeader* scene, const MeadowScrubWall* wall) {
    if (scene->numPolygons <= (u32)wall->firstPoly + 1u) {
        return false;
    }

    // Confirm that the live polygons still cover both halves of this exact rectangle. The two
    // triangles must use all four corners and share a diagonal, not just a top or bottom edge.
    unsigned corners[2] = { 0 };
    for (unsigned i = 0; i < 2; ++i) {
        const CollisionPoly* poly = &scene->polyList[wall->firstPoly + i];
        if (poly->normal.z != wall->facing * 32767) {
            return false;
        }
        for (unsigned j = 0; j < 3; ++j) {
            const u32 index = COLPOLY_VTX_INDEX(poly->vtxData[j]);
            if (index >= scene->numVertices) {
                return false;
            }
            const Vec3i* v = &scene->vtxList[index];
            if (v->z != wall->z || (v->x != wall->left && v->x != wall->right) || (v->y != 0 && v->y != 120)) {
                return false;
            }
            corners[i] |= 1u << ((v->x == wall->right ? 2 : 0) + (v->y == 120));
        }
    }
    const unsigned shared = corners[0] & corners[1];
    return (corners[0] | corners[1]) == 0xF && (shared == 0x6 || shared == 0x9);
}

static inline bool MeadowScrub_IsOccluded(const CollisionHeader* scene, const Vec3f* eye, const Vec3f* pos) {
    static const MeadowScrubWall walls[] = {
        { 1123, -350, 50, 1, 540 },   { 823, -450, 50, 1, 558 },   { 1123, 150, 350, 1, 548 },
        { 1623, -360, -250, 1, 469 }, { 1623, -150, -40, 1, 471 }, { 1323, 50, 150, 1, 500 },
        { 1023, 50, 150, 1, 544 },    { 623, 150, 450, -1, 634 },  { 323, 250, 350, -1, 595 },
        { 223, -250, -150, -1, 600 },
    };

    // Only the lower maze. Positive bounds also reject non-finite camera and actor coordinates.
    if (!scene || !scene->polyList || !scene->vtxList ||
        !(eye->x > -800 && eye->x < 800 && eye->z > -600 && eye->z < 3000 && eye->y > 0 && eye->y < 180 &&
          pos->x > -450 && pos->x < 450 && pos->z > 0 && pos->z < 1250 && pos->y > -3 && pos->y < 3)) {
        return false;
    }

    // The TP head protrudes even at rest. Project the entire padded idle box onto one wall,
    // testing both depth faces since either may set an extreme. Never hide on a center ray.
    const float radius = 35.0f;
    const float inset = 4.0f;
    for (unsigned i = 0; i < sizeof(walls) / sizeof(walls[0]); ++i) {
        const MeadowScrubWall* wall = &walls[i];
        const float toWall = (eye->z - wall->z) * wall->facing;
        const float toScrub = (eye->z - pos->z) * wall->facing;
        if (toWall <= 64.0f || toScrub <= 320.0f || toWall >= toScrub - radius) {
            continue;
        }
        bool covered = true;
        for (int side = -1; side <= 1; side += 2) {
            const float t = toWall / (toScrub + side * radius);
            const float x = eye->x + (pos->x - eye->x) * t;
            const float y = eye->y + (pos->y - eye->y) * t;
            if (x - radius * t <= wall->left + inset || x + radius * t >= wall->right - inset ||
                y - 40.0f * t <= inset || y + 65.0f * t >= 120.0f - inset) {
                covered = false;
                break;
            }
        }
        if (covered && MeadowScrub_WallMatches(scene, wall)) {
            return true;
        }
    }
    return false;
}

#endif
