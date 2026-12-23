/* Build the actual per-frame liquid geometry and decode F3DEX2 display lists.
 * The game structs below cover only the draw path, not simulation or the GPU.
 */
#include "combo/gameplay/hydromancer/HydromancerActions.h"
#include "libultraship/libultra/gbi.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define VTX(x, y, z, s, t, r, g, b, a)                                         \
  {                                                                            \
    {                                                                          \
      {x, y, z}, 0, {s, t}, { r, g, b, a }                                     \
    }                                                                          \
  }
#define gSPVertex __gSPVertex
#define gSPDisplayList __gSPDisplayList
typedef struct {
  float x, y, z;
} Vec3f;
#include "combo/gameplay/hydromancer/HydromancerLiquid.h"

static void testMesh(void) {
  static const int counts[] = {410, 410, 412, 1196, 1120, 806, 144};
  HydroLight light = {HydroBasis(HydroV(.5f, .3f, 1), HydroV(0, 1, 0)), .25f,
                      1};
  for (int mode = 0; mode <= HYDRO_FX_FEED; mode++) {
    HydroTopology top = sHydroTopology[mode];
    int nv = HydroVertexCount(top), nc = HydroCommandCount(top);
    assert(nv < 700 && nc < 700);
    Vtx a[700], b[700];
    Gfx dl[700];
    a[nv].v.cn[0] = 231;
    dl[nc].words.w0 = 77;
    light.time = .25f;
    HydroVertices(a, &light, mode);
    light.time = .43f;
    HydroVertices(b, &light, mode);
    HydroCommands(dl, a, mode);
    assert(a[nv].v.cn[0] == 231 && dl[nc].words.w0 == 77);
    int lit = 0, changed = 0, moved = 0;
    for (int i = 0; i < nv; i++) {
      assert(a[i].v.cn[3] <= 240);
      lit += a[i].v.cn[1] > 200;
      changed += memcmp(a[i].v.cn, b[i].v.cn, 3) != 0;
      moved += memcmp(a[i].v.ob, b[i].v.ob, sizeof(a[i].v.ob)) != 0;
    }
    assert(lit && changed > nv / 2 && moved > nv / 2);
    int resident = 0, triangles = 0;
    for (int i = 0; i < nc; i++) {
      u32 hi = (u32)dl[i].words.w0, lo = (u32)dl[i].words.w1;
      if ((hi >> 24) == G_VTX) {
        int n = (hi >> 12) & 255, end = (hi >> 1) & 127;
        const Vtx *ptr = (const Vtx *)dl[i].words.w1;
        assert(ptr >= a && ptr + n <= a + nv && n > 0 && end <= 32);
        assert(end == n || end - n == resident);
        resident = end;
      } else if ((hi >> 24) == G_TRI2) {
        for (int j = 0; j < 24; j += 8) {
          assert(((hi >> j) & 255) < (unsigned)resident * 2);
          assert(((lo >> j) & 255) < (unsigned)resident * 2);
        }
        triangles += 2;
      } else
        assert((hi >> 24) == G_ENDDL && i == nc - 1);
    }
    assert(triangles == counts[mode]);
  }
}
typedef struct {
  Gfx *p;
  void *d;
} Arena;
typedef struct {
  Arena polyOpa, polyXlu, overlay;
} GraphicsContext;
typedef struct {
  Vec3f eye, at, up;
} Camera;
typedef struct {
  struct {
    Vec3f scale;
    struct {
      Vec3f pos;
    } world;
  } actor;
  Vec3f bodyPartsPos[16];
} Player;
typedef struct {
  struct {
    GraphicsContext *gfxCtx;
  } state;
  Player *player;
  int colCtx;
  u32 gameplayFrames;
} PlayState;
typedef int CollisionPoly;
typedef struct {
  u8 life, kind;
  Vec3f pos, direction;
  u32 generation;
} HydroShot;
#define HYDRO_POOL 8
static struct {
  PlayState *play;
  HydroActions actions;
  HydroShot shots[HYDRO_POOL];
  u8 firstPerson, waveVisual, visualBarrier;
} sHydro;
static Camera camera = {{0, 40, 0}, {0, 40, 1}, {0, 1, 0}};
static int active = 1, matrices, depth, wall;
static MtxF transforms[16];
static void *Graph_Alloc(GraphicsContext *gfx, size_t size) {
  u8 *dst = (u8 *)gfx->polyOpa.d - ((size + 15) & ~(size_t)15);
  assert(dst >= (u8 *)gfx->polyOpa.p);
  return gfx->polyOpa.d = dst;
}
#define GRAPH_ALLOC Graph_Alloc
#define HYDRO_PLAYER_PARTS(prefix)                                             \
  PLAYER_BODYPART_##prefix##_FOREARM, PLAYER_BODYPART_##prefix##_HAND
enum {
  HYDRO_PLAYER_PARTS(L),
  HYDRO_PLAYER_PARTS(R),
  PLAYER_BODYPART_LEFT_FOREARM = 0,
  PLAYER_BODYPART_LEFT_HAND,
  PLAYER_BODYPART_RIGHT_FOREARM,
  PLAYER_BODYPART_RIGHT_HAND
};
#define GET_PLAYER(play) ((play)->player)
#define Player_GetHeight(p) 44.f
#define AdultLink_UsesAdultItemPresentation(p) 1
#define AdultLink_GetItemPresentationHeight() 68.f
#define Hydromancer_IsActive(p) (active)
#define Play_GetCamera(play, id) (&camera)
#define FrameInterpolation_RecordOpenChild(key, generation)                    \
  ((void)(key), (void)(generation), ++depth)
#define FrameInterpolation_RecordCloseChild() (--depth)
#define OPEN_DISPS(gfx) {
#define CLOSE_DISPS(gfx) }
#define POLY_XLU_DISP gfxCtx->polyXlu.p
static void Gfx_SetupDL_25Xlu(GraphicsContext *gfx) { gfx->polyXlu.p++; }
#define Gfx_SetupDL25_Xlu Gfx_SetupDL_25Xlu
static Mtx *SkinMatrix_MtxFToNewMtx(GraphicsContext *gfx, MtxF *mf) {
  assert(depth == 1 && matrices < 16);
  transforms[matrices++] = *mf;
  return (Mtx *)Graph_Alloc(gfx, sizeof(Mtx));
}
static Vec3f HydroAim(PlayState *play, Player *p, Vec3f *origin) {
  (void)play;
  (void)p;
  *origin = camera.eye;
  return HydroV(0, 0, 1);
}
static int BgCheck_EntityLineTest1(int *ctx, Vec3f *a, Vec3f *b, Vec3f *hit,
                                   CollisionPoly **poly, int i, int j, int k,
                                   int l, s32 *id) {
  (void)ctx;
  (void)a;
  (void)poly;
  (void)i;
  (void)j;
  (void)k;
  (void)l;
  (void)id;
  if (!wall || b->z <= wall)
    return 0;
  *hit = HydroV(0, 40, (float)wall);
  return 1;
}
#include "combo/gameplay/hydromancer/HydromancerDraw.h"
static Gfx opa[0x6700], xlu[0x1000], overlay[64];
static void testDraw(void) {
  static Player player;
  GraphicsContext gfx = {
      {opa, opa + 0x6700}, {xlu, xlu + 0x1000}, {overlay, overlay + 64}};
  PlayState play = {{&gfx}, &player, 0, 18};
  sHydro.play = &play;
  player.actor.scale.y = 1;
  player.bodyPartsPos[0] = HydroV(-9, 30, -8);
  player.bodyPartsPos[1] = HydroV(-9, 30, 0);
  player.bodyPartsPos[2] = HydroV(9, 30, -8);
  player.bodyPartsPos[3] = HydroV(9, 30, 0);
  active = 0;
  HydroDraw(&play, &player, 1);
  assert(gfx.polyXlu.p == xlu);
  active = 1;
  HydroDraw(&play, &player, 1);
  assert(matrices == 2);
#ifdef HYDRO_HOST_MM
  float h = 68;
#else
  float h = 44;
#endif
  assert(fabsf(fabsf(transforms[0].zz) * 8192 - h * 1.06f) < .001f);
  matrices = 0;
  sHydro.visualBarrier = 1;
  HydroDraw(&play, &player, 1);
  assert(matrices == 3);
  matrices = 0;
  sHydro.waveVisual = 9;
  HydroDraw(&play, &player, 1);
  assert(matrices == 3);
  matrices = 0;
  sHydro.firstPerson = 1;
  HydroDraw(&play, &player, 0);
  assert(matrices == 2 && transforms[0].zw == 22);
  matrices = 0;
  sHydro.visualBarrier = sHydro.waveVisual = 0;
  sHydro.actions.pose = HYDRO_TORRENT;
  sHydro.actions.held = 32;
  wall = 65;
  HydroDraw(&play, &player, 0);
  assert(matrices == 5 &&
         fabsf(transforms[2].zw + transforms[2].zz * 8192 - 65) < .01f);
  matrices = 0;
  wall = 5;
  HydroDraw(&play, &player, 0);
  assert(matrices == 2);
  matrices = 0;
  sHydro.actions.pose = 0;
  for (int i = 0; i < HYDRO_POOL; i++) {
    sHydro.shots[i].kind = HYDRO_BOLT;
    sHydro.shots[i].life = 8;
    sHydro.shots[i].direction = HydroV(0, 0, 1);
  }
  gfx.polyOpa.d = opa + 0x6700;
  HydroDraw(&play, &player, 0);
  assert(matrices == 10 && depth == 0);
  matrices = 0;
  gfx.polyOpa.d = opa + 2000;
  HydroDraw(&play, &player, 0);
  assert(!matrices);
  gfx.polyXlu.d = gfx.polyXlu.p + 3;
  Gfx *saved = gfx.polyXlu.p;
  HydroDraw(&play, &player, 0);
  assert(gfx.polyXlu.p == saved);
}
int main(void) {
  testMesh();
  testDraw();
  puts("PASS R2 animated water, highlights, native triangle counts, vertex "
       "residency, camera and actor placement, clipped torrent, projectile "
       "pool and arena bounds");
}
