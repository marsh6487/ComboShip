#include <stdint.h>
#include <assert.h>
#include <stdio.h>
typedef uint32_t u32;
typedef uint16_t u16;
typedef int32_t s32;
typedef struct {
    float x, y, z;
} Vec3f;
typedef struct {
    Vec3f eye;
} View;
typedef struct {
    int unused;
} CollisionPoly;
typedef struct {
    struct {
        u32 frames;
    } state;
    struct {
        struct {
            int num;
        } curRoom;
    } roomCtx;
#ifdef DYNAMIC_RAIN_TEST_MM
    int sceneId;
#else
    int sceneNum;
#endif
    int colCtx;
} PlayState;
typedef struct {
    unsigned field, flags, arg;
} Gfx;
#define BGCHECK_Y_MIN (-32000.f)
static int calls, enabled = 1;
static int CVarGetInteger(const char* key, int def) {
    (void)key;
    (void)def;
    return enabled;
}
static float BgCheck_EntityRaycastFloor3(int* c, CollisionPoly** p, s32* bg, Vec3f* v) {
    (void)c;
    (void)p;
    (void)bg;
    ++calls;
    return v->x > 0 ? 240.f : 0.f;
}
static void packet(Gfx* out, unsigned field, unsigned flags, unsigned arg) {
    *out = (Gfx){ field, flags, arg };
}
#define gSPFieldGrass(pkt, field, flags, arg) packet(pkt, field, flags, arg)
#include "fast/DynamicRainHost.h"
#ifdef DYNAMIC_RAIN_TEST_MM
#define NATIVE_SCENE sceneId
#else
#define NATIVE_SCENE sceneNum
#endif
int main(void) {
    PlayState play = { 0 };
    View view = { { 100, 100, 0 } };
    Gfx list[64];
    for (unsigned i = 0; i < 9; ++i) {
        play.state.frames = i;
        Gfx* cursor = list;
        calls = 0;
        assert(DynamicRain_Pack(&play, play.NATIVE_SCENE, &view, &cursor, 30,
                                10, 0, 17));
        assert((list[0].flags & FIELD_STORM_MASK) ==
               (17u << FIELD_STORM_SHIFT));
        assert(calls == 8 && cursor - list <= 51 && (list[0].flags & 256));
        assert(list[0].field == FIELD_DYNAMIC_RAIN_BEGIN && cursor[-1].field == FIELD_DYNAMIC_RAIN_DRAW);
        cursor = list;
        DynamicRain_Cover(&cursor);
        assert(cursor - list > 1 && cursor - list <= 50 && list[0].field == FIELD_COVER_GRID);
        for (Gfx* c = list + 1; c < cursor; ++c)
            assert(c->field == FIELD_COVER_HEIGHT && c->flags < 49);
        cursor = list;
        calls = 0;
        assert(DynamicRain_Pack(&play, play.NATIVE_SCENE, &view, &cursor, 30,
                                10, 0, 17) &&
               calls == 0);
    }
    ++play.state.frames;
    view.eye.x = -100;
    Gfx* cursor = list;
    calls = 0;
    assert(DynamicRain_Pack(&play, play.NATIVE_SCENE, &view, &cursor, 30, 10, 0,
                            17) &&
           !(list[0].flags & 256) && calls == 8);
    // A scene or room change within the same tick must discard old columns.
    play.NATIVE_SCENE = 7;
    cursor = list;
    calls = 0;
    assert(DynamicRain_Pack(&play, play.NATIVE_SCENE, &view, &cursor, 30, 10, 0,
                            17) &&
           calls == 8);
    assert(cursor - list == 9 && sDynamicRain.scene == 7);
    play.roomCtx.curRoom.num = 1;
    cursor = list;
    calls = 0;
    assert(DynamicRain_Pack(&play, play.NATIVE_SCENE, &view, &cursor, 30, 10, 0,
                            17) &&
           calls == 8);
    assert(cursor - list == 9 && sDynamicRain.room == 1);
    enabled = 0;
    cursor = list;
    calls = 0;
    assert(!DynamicRain_Pack(&play, play.NATIVE_SCENE, &view, &cursor, 30, 10,
                             0, 17) &&
           cursor == list && !calls);
#ifdef DYNAMIC_RAIN_TEST_MM
    printf("PASS MM sceneId layout: ");
#else
    printf("PASS OoT sceneNum layout: ");
#endif
    printf("PASS simulated host: bounded 8 raycasts/tick, no repeat raycasts, shelter entry/exit, scene/room reset, "
           "native fallback "
           "switch\n");
}
