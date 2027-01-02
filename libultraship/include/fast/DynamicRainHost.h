#pragma once
// Included only by the native weather draw translation units.
#include "fast/FieldSurfaceMaterial.h"
#include <math.h>
#include <stdlib.h>

#define RAIN_GRID 7
#define RAIN_CELL 90

typedef struct {
    int x, z, height, valid;
} DynamicRainCell;

static struct {
    const PlayState* play;
    int scene, room, x, z, row, sheltered;
    u32 frame;
    DynamicRainCell cells[RAIN_GRID * RAIN_GRID];
} sDynamicRain;

// Highest collision receiver in a vertical column. Roofs and overhangs
// intercept falling rain before it reaches the lower floor.
static int DynamicRain_Top(PlayState* play, float x, float z, float y) {
    CollisionPoly* poly = NULL;
    s32 bgId = 0;
    Vec3f point = { x, fminf(y + 1000.0f, 32760.0f), z };
    float height = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &point);
    return height > BGCHECK_Y_MIN && height > -32760.0f && height < 32760.0f ? (int)ceilf(height) : -32768;
}

static inline void DynamicRain_Cover(Gfx** cursor) {
    const int x = sDynamicRain.x - 3, z = sDynamicRain.z - 3;
    gSPFieldGrass((*cursor)++, FIELD_COVER_GRID, 0, ((u32)(u16)x << 16) | (u16)z);
    for (int i = 0; i < 49; ++i) {
        const DynamicRainCell* c = &sDynamicRain.cells[i];
        if (!c->valid || c->height == -32768)
            continue;
        const int dx = (c->x - 45) / 90 - x, dz = (c->z - 45) / 90 - z;
        if (dx >= 0 && dx < 7 && dz >= 0 && dz < 7) {
            gSPFieldGrass((*cursor)++, FIELD_COVER_HEIGHT, dz * 7 + dx, (u16)c->height);
        }
    }
}

// Native hosts supply their scene ID; OoT and MM use different PlayState field names.
static int DynamicRain_Pack(PlayState* play, int scene, View* view, Gfx** cursor, unsigned density, float wx, float wz,
                            unsigned strike) {
    if (!density || !CVarGetInteger(FIELD_DYNAMIC_RAIN_CVAR, 1))
        return 0;
    const float x = view->eye.x, z = view->eye.z, y = view->eye.y;
    if (!isfinite(x + y + z) || fabsf(x) > 32000.f || fabsf(z) > 32000.f || fabsf(y) > 32000.f)
        return 0;
    const int gx = (int)floorf(x / RAIN_CELL), gz = (int)floorf(z / RAIN_CELL);
    const u32 frame = play->state.frames;
    const int reset = sDynamicRain.play != play || sDynamicRain.scene != scene ||
                      sDynamicRain.room != play->roomCtx.curRoom.num || frame < sDynamicRain.frame ||
                      frame - sDynamicRain.frame > 3 || abs(gx - sDynamicRain.x) >= RAIN_GRID ||
                      abs(gz - sDynamicRain.z) >= RAIN_GRID;
    if (reset) {
        sDynamicRain.play = play;
        sDynamicRain.scene = scene;
        sDynamicRain.room = play->roomCtx.curRoom.num;
        sDynamicRain.row = 0;
        for (int i = 0; i < RAIN_GRID * RAIN_GRID; ++i)
            sDynamicRain.cells[i].valid = 0;
    }
    if (reset || frame != sDynamicRain.frame) {
        // Seven raycasts per game tick. Old cells retain their world positions
        // while crossing a grid boundary; new cells fade in as they arrive.
        // Map world rows to stable cache slots so a camera crossing does
        // not duplicate a row or erase valid neighbouring shelter.
        const int row = sDynamicRain.row;
        const int worldRow = gz + row - RAIN_GRID / 2;
        const int slot = (worldRow % RAIN_GRID + RAIN_GRID) % RAIN_GRID;
        sDynamicRain.row = (row + 1) % RAIN_GRID;
        for (int i = 0; i < RAIN_GRID; ++i) {
            DynamicRainCell* c = &sDynamicRain.cells[slot * RAIN_GRID + i];
            c->x = (gx + i - RAIN_GRID / 2) * RAIN_CELL + RAIN_CELL / 2;
            c->z = worldRow * RAIN_CELL + RAIN_CELL / 2;
            c->height = DynamicRain_Top(play, c->x, c->z, y);
            c->valid = 1;
        }
        sDynamicRain.sheltered = DynamicRain_Top(play, x, z, y) > y + 12.f;
    }
    sDynamicRain.x = gx;
    sDynamicRain.z = gz;
    sDynamicRain.frame = frame;
    const int sheltered = sDynamicRain.sheltered;
    const unsigned amount = density >= 30 ? 255 : density * 255 / 30;
    gSPFieldGrass((*cursor)++, FIELD_DYNAMIC_RAIN_BEGIN,
                  amount | (sheltered ? 256u : 0u) | ((strike & 31u) << FIELD_STORM_SHIFT), frame);
    for (int i = 0; i < RAIN_GRID * RAIN_GRID; ++i) {
        const DynamicRainCell* c = &sDynamicRain.cells[i];
        if (c->valid && abs((c->x - RAIN_CELL / 2) / RAIN_CELL - gx) <= RAIN_GRID / 2 &&
            abs((c->z - RAIN_CELL / 2) / RAIN_CELL - gz) <= RAIN_GRID / 2)
            gSPFieldGrass((*cursor)++, FIELD_DYNAMIC_RAIN_COLUMN, (u16)c->height, ((u32)(u16)c->x << 16) | (u16)c->z);
    }
    const int windX = (int)fmaxf(-200.f, fminf(200.f, wx));
    const int windZ = (int)fmaxf(-200.f, fminf(200.f, wz));
    gSPFieldGrass((*cursor)++, FIELD_DYNAMIC_RAIN_DRAW, 0, ((u32)(u16)windX << 16) | (u16)windZ);
    return 1;
}
