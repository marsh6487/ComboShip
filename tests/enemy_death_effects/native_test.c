#include "global.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef TEST_MM
#define DEATH_FLAME_HOST_MM
#define LINK_RAG_DOLL_HOST_MM
#endif
#include "combo/actors/LinkRagDollDraw.inc"
#include "combo/render/DeathFlameDraw.h"

static int remake, ragDoll;
static int setups, draws, matrices;
static Vtx emitted[DEATH_FLAME_VERTICES];
static _Alignas(16) unsigned char arenaBytes[4096];
SaveContext gSaveContext;

int32_t CVarGetInteger(const char *name, int32_t fallback) {
  assert(fallback == 0);
  if (!strcmp(name, DEATH_FLAME_REMAKE_CVAR))
    return remake;
  assert(!strcmp(name, RAG_DOLL_CVAR));
  return ragDoll;
}

f32 Math_SinS(s16 angle) { return sinf(angle * (6.2831853f / 65536.f)); }

void Matrix_Get(MtxF *out) {
  *out = (MtxF){0};
  out->xx = out->yy = out->zz = out->ww = 1;
}
Mtx *Matrix_MtxFToMtx(MtxF *model, Mtx *out) {
  assert(model && out);
  ++matrices;
  return out;
}
void gSPVertex(Gfx *cmd, uintptr_t vertices, int count, int offset) {
  assert(cmd && offset == 0 && count == ARRAY_COUNT(emitted));
  memcpy(emitted, (void *)vertices, sizeof(emitted));
  ++draws;
}
void FrameInterpolation_RecordOpenChild(const void *identity, int id) {}
void FrameInterpolation_RecordCloseChild(void) {}

#ifdef TEST_MM
void Graph_OpenDisps(Gfx **dst, Gfx *src, GraphicsContext *gfx,
                     const char *file, s32 line) {}
void Graph_CloseDisps(Gfx **dst, Gfx *src, GraphicsContext *gfx,
                      const char *file, s32 line) {}
void Gfx_SetupDL25_Xlu(GraphicsContext *gfx) { ++setups; }
s32 Player_OverrideLimbDrawGameplayDefault(PlayState *play, s32 limb,
                                           Gfx **display, Vec3f *pos,
                                           Vec3s *rot, Actor *actor) {
  return 0;
}
#else
void Graph_OpenDisps(Gfx **dst, GraphicsContext *gfx, const char *file,
                     s32 line) {}
void Graph_CloseDisps(Gfx **dst, GraphicsContext *gfx, const char *file,
                      s32 line) {}
void Gfx_SetupDL_25Xlu(GraphicsContext *gfx) { ++setups; }
void *Graph_Alloc(GraphicsContext *gfx, size_t bytes) {
  assert(bytes <= sizeof(arenaBytes));
  return arenaBytes;
}
s32 Player_OverrideLimbDrawGameplayDefault(PlayState *play, s32 limb,
                                           Gfx **display, Vec3f *pos,
                                           Vec3s *rot, void *actor) {
  return 0;
}
#endif

static void test_flame(void) {
  DeathFlameTexel first[DEATH_FLAME_HEIGHT][DEATH_FLAME_WIDTH];
  DeathFlameTexel second[DEATH_FLAME_HEIGHT][DEATH_FLAME_WIDTH];
  DeathFlame_Shape(first, 0);
  DeathFlame_Shape(second, 1);
  assert(memcmp(first, second, sizeof(first)));
  int initialTop = 0, crestTop = 0, initialDensity = 0, finalDensity = 0;
  for (int frame = 0; frame < DEATH_FLAME_FRAMES; ++frame) {
    assert(DeathFlame_StampIndex((float)frame / (DEATH_FLAME_FRAMES - 1)) == frame);
    DeathFlame_Shape(first, frame);
    int opaqueCore = 0, translucentEdges = 0, top = 0, density = 0;
    for (int y = 0; y < DEATH_FLAME_HEIGHT; ++y) {
      assert(first[y][0].opacity == 0 && first[y][DEATH_FLAME_WIDTH - 1].opacity == 0);
      for (int x = 0; x < DEATH_FLAME_WIDTH; ++x) {
        const DeathFlameTexel pixel = first[y][x];
        opaqueCore += pixel.opacity > 200 && pixel.heat > 150;
        translucentEdges += pixel.opacity > 15 && pixel.opacity < 100 && pixel.heat < 100;
        density += pixel.opacity;
        if (top == 0 && pixel.opacity > 96) {
          top = DEATH_FLAME_HEIGHT - y;
        }
      }
    }
    for (int x = 0; x < DEATH_FLAME_WIDTH; ++x) {
      assert(first[0][x].opacity == 0 && first[DEATH_FLAME_HEIGHT - 1][x].opacity == 0);
    }
    assert(translucentEdges > 100);
    if (frame < DEATH_FLAME_FRAMES / 2) {
      assert(opaqueCore > 100);
    }
    if (frame == 0) {
      initialTop = top;
      initialDensity = density;
    }
    if (frame == DEATH_FLAME_FRAMES / 3) {
      crestTop = top;
    }
    finalDensity = density;
  }
  assert(crestTop > initialTop + DEATH_FLAME_HEIGHT / 4);
  assert(finalDensity < initialDensity / 2);
  assert(DeathFlame_Opacity(0.17f) > DeathFlame_Opacity(0.f));
  assert(DeathFlame_Opacity(0.72f) < DeathFlame_Opacity(0.17f));
  assert(DeathFlame_Opacity(1.f) == 0.f);

  static PlayState play;
  static GraphicsContext gfx;
  static Gfx xlu[128], overlay[8];
  play.state.gfxCtx = &gfx;
  play.billboardMtxF.xx = play.billboardMtxF.yy = play.billboardMtxF.zz =
      play.billboardMtxF.ww = 1;
  gfx.polyOpa.p = (Gfx *)arenaBytes;
  gfx.polyOpa.d = (Gfx *)(arenaBytes + sizeof(arenaBytes));
  gfx.polyXlu.p = xlu;
  gfx.polyXlu.d = xlu + ARRAY_COUNT(xlu);
  gfx.overlay.p = overlay;
  gfx.overlay.d = overlay + ARRAY_COUNT(overlay);

  Vec3f at = {1.f, 2.f, 3.f};
  Color_RGBA8 hot = {255, 255, 150, 170};
  Color_RGB8 env = {255, 0, 0};
  Color_RGB8 edge, core;
  DeathFlame_Palette((Color_RGBA8){255, 255, 255, 255}, (Color_RGB8){0, 0, 255}, &edge, &core);
  assert(edge.b > 220 && edge.r < 80 && core.b > 245 && core.g > 230);
  DeathFlame_Palette(hot, env, &edge, &core);
  assert(edge.r > 200 && edge.b < 20 && core.r > 245 && core.g > 230 && core.b < 180);
  assert(!DeathFlame_DrawRemake(&play, at, 2, 6, 9, 1.f, hot, env));
  assert(draws == 0 && setups == 0 && matrices == 0 && gfx.polyXlu.p == xlu);
  remake = 1;
  gfx.polyXlu.d = xlu + 5;
  assert(!DeathFlame_DrawRemake(&play, at, 2, 6, 9, 1.f, hot, env));
  assert(draws == 0 && gfx.polyXlu.p == xlu);
  gfx.polyXlu.d = xlu + ARRAY_COUNT(xlu);
  assert(DeathFlame_DrawRemake(&play, at, 2, 6, 9, 1.f, hot, env));
  assert(draws == 1 && setups == 2 && matrices == 2 && gfx.polyXlu.p > xlu);
  const Vtx* ember = emitted + DEATH_FLAME_BODY_VERTICES;
  assert(ember[0].v.cn[0] == core.r && ember[0].v.cn[2] == core.b);
  assert(ember[0].v.cn[3] > 0 && ember[0].v.cn[3] < emitted[0].v.cn[3] && ember[1].v.cn[3] == 0);
  assert(ember[3].v.ob[0] - ember[1].v.ob[0] < 3 * DEATH_FLAME_SUBUNITS);
  assert(emitted[1].v.tc[0] == (DEATH_FLAME_WIDTH - 1) * 32);
  assert(emitted[0].v.tc[1] == (DEATH_FLAME_HEIGHT - 1) * 32);

  const Gfx *loadStamp = xlu;
  while (loadStamp < gfx.polyXlu.p &&
         (loadStamp->words.w0 >> 24 & 255) != G_SETTIMG)
    ++loadStamp;
  assert(gfx.polyXlu.p - loadStamp >= 8);
  assert((loadStamp[0].words.w0 & 0xfff) + 1 == DEATH_FLAME_WIDTH);
  assert((loadStamp[0].words.w0 >> 21 & 7) == G_IM_FMT_IA);
  assert((loadStamp[0].words.w0 >> 19 & 3) == G_IM_SIZ_16b);
  assert((loadStamp[-3].words.w0 >> 24 & 255) == G_SETENVCOLOR);
  assert(loadStamp[-3].words.w1 == ((uint32_t)edge.r << 24 | edge.g << 16 | edge.b << 8 | 255));
  assert((loadStamp[-2].words.w0 >> 24 & 255) == G_SETPRIMCOLOR);
  assert(loadStamp[-2].words.w1 == ((uint32_t)core.r << 24 | core.g << 16 | core.b << 8 | 255));
  assert((loadStamp[3].words.w0 >> 24 & 255) == G_LOADBLOCK_WIDE);
  assert((loadStamp[3].words.w0 & 7) == G_TX_LOADTILE);
  assert(loadStamp[3].words.w1 + 1 == DEATH_FLAME_WIDTH * DEATH_FLAME_HEIGHT);
  const size_t stride = (loadStamp[6].words.w0 >> 9 & 511) * 8;
  assert(stride == DEATH_FLAME_WIDTH * sizeof(DeathFlameTexel));
  assert((loadStamp[7].words.w1 >> 12 & 0xfff) ==
         ((DEATH_FLAME_WIDTH - 1) << G_TEXTURE_IMAGE_FRAC));
  assert((loadStamp[7].words.w1 & 0xfff) ==
         ((DEATH_FLAME_HEIGHT - 1) << G_TEXTURE_IMAGE_FRAC));
  DeathFlame_Shape(first, DeathFlame_StampIndex(1.f / 3.f));
  assert(memcmp((const void *)loadStamp[0].words.w1, first, sizeof(first)) ==
         0);
}

static void test_pose(void) {
  static PlayState play;
  static Player player;
  Vec3s jointTable[PLAYER_LIMB_MAX] = {0}, scratch[PLAYER_LIMB_MAX] = {0};
  RagDollState state = {0};
  RagDollJoint joints[] = {{1, RAG_DOLL_X, 90}, {2, RAG_DOLL_Z, -70}};
  Actor actor = {0};
  actor.velocity.y = -16.f;
  assert(RagDoll_EnemyPose(&play, &actor, &state, jointTable, scratch,
                           ARRAY_COUNT(jointTable), joints, ARRAY_COUNT(joints),
                           1) == jointTable);
  ragDoll = 1;
  assert(RagDoll_EnemyPose(&play, &actor, &state, jointTable, scratch,
                           ARRAY_COUNT(jointTable), joints, ARRAY_COUNT(joints),
                           0) == jointTable);
  assert(RagDoll_EnemyPose(&play, &actor, &state, jointTable, scratch,
                           ARRAY_COUNT(jointTable), joints, ARRAY_COUNT(joints),
                           1) == scratch);
  assert(scratch[1].x > 0 && scratch[2].z < 0 && jointTable[1].x == 0 &&
         jointTable[2].z == 0);
  s16 first = scratch[1].x;
  RagDoll_EnemyPose(&play, &actor, &state, jointTable, scratch,
                    ARRAY_COUNT(jointTable), joints, ARRAY_COUNT(joints), 1);
  assert(scratch[1].x == first);
  for (int i = 0; i < 130; ++i) {
    ++play.gameplayFrames;
    if (i == 20) {
      actor.bgCheckFlags = BGCHECKFLAG_GROUND;
      actor.velocity.y = 0;
    }
    RagDoll_EnemyPose(&play, &actor, &state, jointTable, scratch,
                      ARRAY_COUNT(jointTable), joints, ARRAY_COUNT(joints), 1);
    assert(abs(scratch[1].x) <= (i < 20 ? 4200 : 2500));
  }
  assert(fabsf(state.speed[0]) < .001f && state.grounded);

#ifdef TEST_MM
  play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
#else
  play.actorCtx.actorLists[ACTORCAT_PLAYER].head = &player.actor;
#endif
  player.skelAnime.limbCount = PLAYER_LIMB_MAX;
  player.skelAnime.jointTable = jointTable;
  player.fallDistance = 160;
  player.actor.velocity.y = -18.f;
  assert(!LinkRagDoll_Begin(&play, &player, 1, 300.f));
  player.fallDistance = 250;
  assert(!LinkRagDoll_Begin(&play, &player, 0, 300.f));
  assert(LinkRagDoll_Begin(&play, &player, 1, 300.f));
  Vec3s root = {0};
  LinkRagDoll_Override(&play, PLAYER_LIMB_ROOT, NULL, NULL, &root,
                       (void *)&player);
  assert(root.x != 0 && root.z != 0 && jointTable[PLAYER_LIMB_ROOT].x == 0);
  player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
  assert(!LinkRagDoll_Begin(&play, &player, 1, 0.f));
  gSaveContext.respawnFlag = 1;
  play.transitionTrigger = TRANS_TRIGGER_START;
  assert(LinkRagDoll_Begin(&play, &player, 0, 0.f));
  ragDoll = 0;
  assert(!LinkRagDoll_Begin(&play, &player, 1, 300.f));
}

int main(void) {
  test_flame();
  test_pose();
  puts("PASS remake flame draw and fallback; ragdoll hinges, landing, and Link "
       "long fall and void-out");
  return 0;
}
