// Build without the game or an asset archive. Use the actual widened collision definitions.
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int16_t s16;
typedef int32_t s32;
typedef float f32;
typedef struct {
    f32 x, y, z;
} Vec3f;
typedef struct {
    s32 x, y, z;
} Vec3i;
typedef struct {
    s16 x, y, z;
} Vec3s;
typedef struct {
    Vec3s center;
    s16 radius;
} Sphere16;

#include "../include/z64bgcheck.h"
#include "../src/overlays/actors/ovl_En_Dekunuts/meadow_scrub_visibility.h"

static CollisionPoly polygons[636];
static Vec3i points[4];

static void MakeWall(unsigned first, int left, int right, int z, int facing) {
    points[0] = (Vec3i){ left, 0, z };
    points[1] = (Vec3i){ right, 0, z };
    points[2] = (Vec3i){ right, 120, z };
    points[3] = (Vec3i){ left, 120, z };

    polygons[first].normal.z = polygons[first + 1].normal.z = facing * 32767;
    polygons[first].vtxData[0] = 0;
    polygons[first].vtxData[1] = facing > 0 ? 1 : 3;
    polygons[first].vtxData[2] = 2;
    polygons[first + 1].vtxData[0] = 0;
    polygons[first + 1].vtxData[1] = 2;
    polygons[first + 1].vtxData[2] = facing > 0 ? 3 : 1;
}

int main(void) {
    CollisionHeader scene = { 0 };
    scene.polyList = polygons;
    scene.numPolygons = 636;
    scene.vtxList = points;
    scene.numVertices = 4;

    const Vec3f entrance = { -201, 70, 2183 };
    const Vec3f left = { -402, 0, 1177 };
    const Vec3f right = { 289, 0, 1183 };
    const Vec3f innerLeft = { -303, 0, 316 };
    const Vec3f innerRight = { 374, 0, 578 };
    MakeWall(469, -360, -250, 1623, 1);
    assert(MeadowScrub_IsOccluded(&scene, &entrance, &left));
    assert(!MeadowScrub_IsOccluded(&scene, &entrance, &right));

    // The center ray still hits the wall here, but part of the padded head is exposed.
    const Vec3f edge = { -120, 70, 2183 };
    const Vec3f high = { -201, 260, 2183 };
    const Vec3f close = { -201, 70, 1650 };
    const Vec3f invalid = { -201, 70, NAN };
    const Vec3f raisedScrub = { -402, 160, 1177 };
    assert(!MeadowScrub_IsOccluded(&scene, &edge, &left));
    assert(!MeadowScrub_IsOccluded(&scene, &high, &left));
    assert(!MeadowScrub_IsOccluded(&scene, &close, &left));
    assert(!MeadowScrub_IsOccluded(&scene, &invalid, &left));
    assert(!MeadowScrub_IsOccluded(&scene, &entrance, &raisedScrub));

    // One missing face, a stale vertex index or a changed wall must immediately restore drawing.
    assert(!MeadowScrub_IsOccluded(NULL, &entrance, &left));
    scene.numPolygons = 470;
    assert(!MeadowScrub_IsOccluded(&scene, &entrance, &left));
    scene.numPolygons = 636;
    scene.numVertices = 3;
    assert(!MeadowScrub_IsOccluded(&scene, &entrance, &left));
    scene.numVertices = 4;
    points[3].y--;
    assert(!MeadowScrub_IsOccluded(&scene, &entrance, &left));
    points[3].y++;
    polygons[470].vtxData[1] = 1; // Four corners, but a shared bottom edge instead of a diagonal.
    assert(!MeadowScrub_IsOccluded(&scene, &entrance, &left));

    MakeWall(540, -350, 50, 1123, 1);
    assert(MeadowScrub_IsOccluded(&scene, &entrance, &innerLeft));
    MakeWall(500, 50, 150, 1323, 1);
    assert(MeadowScrub_IsOccluded(&scene, &entrance, &innerRight));
    const Vec3f returnView = { 250, 90, -100 };
    MakeWall(634, 150, 450, 623, -1);
    assert(MeadowScrub_IsOccluded(&scene, &returnView, &right));
    polygons[634].normal.z = 32767;
    assert(!MeadowScrub_IsOccluded(&scene, &returnView, &right));
    return 0;
}
