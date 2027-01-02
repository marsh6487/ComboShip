#ifndef COMBO_SPIRITUAL_STONE_VFX_DRAW_H
#define COMBO_SPIRITUAL_STONE_VFX_DRAW_H

/* R2 review: detached ground-space gusts, amber wrist embers, and short
 * translucent water eddies with bubbles. Procedural original geometry, no
 * dependency on an O2R, a specific outfit, or the renderer's medallion material.
 * Included once by each native player TU after spiritual_stones.h. */
#include "SpiritualStoneVfxPolicy.h"
#include <string.h>
#include "../gameplay/PlayerGraphicsPreferences.h"

#define STONE_VFX_SLOTS 6
#define STONE_VFX_MAX_STAMPS 52
#define STONE_VFX_MAX_VERTS 22

typedef struct {
    Vec3f pos;
    Vec3f drift;
    u32 born;
    u8 life;
    s16 yaw;
    f32 height;
} StoneVfxParticle;

typedef struct {
    PlayState* play;
    Player* owner;
    Vec3f previous;
    u32 frame;
    s32 scene;
    unsigned enabled;
    unsigned activity;
    u32 liftBorn;
    u8 liftLife;
    u8 cursor[2];
    StoneVfxParticle wake[2][STONE_VFX_SLOTS];
} StoneVfxRuntime;

static StoneVfxRuntime sStoneVfx;

static f32 StoneVfx_Height(Player* p) {
#ifdef STONE_VFX_HOST_MM
    // MM still reports child collision height when the adult rig is selected.
    if (AdultLink_UsesAdultItemPresentation(p)) {
        return AdultLink_GetItemPresentationHeight();
    }
#endif
    return Player_GetHeight(p);
}

static unsigned SpiritualStoneVfx_Enabled(const char* cvar) {
    return StoneVfx_EnabledMask(CVarGetInteger(cvar, 1), SpiritualStone_KokiriWalkActive(),
                                SpiritualStone_GoronClimbActive(), SpiritualStone_ZoraSwimActive());
}

static void SpiritualStoneVfx_ClearWake(unsigned bit) {
    if (bit & STONE_VFX_EMERALD)
        memset(sStoneVfx.wake[0], 0, sizeof(sStoneVfx.wake[0]));
    if (bit & STONE_VFX_SAPPHIRE)
        memset(sStoneVfx.wake[1], 0, sizeof(sStoneVfx.wake[1]));
    if (bit & STONE_VFX_RUBY)
        sStoneVfx.liftLife = 0;
}

static void SpiritualStoneVfx_Begin(PlayState* play, Player* p, const char* cvar, s32 scene) {
    if (p != GET_PLAYER(play))
        return;
    const u32 frame = play->gameplayFrames;
    const unsigned enabled = SpiritualStoneVfx_Enabled(cvar);
    const f32 height = StoneVfx_Height(p);
    if (sStoneVfx.play != play || sStoneVfx.owner != p || sStoneVfx.scene != scene || frame - sStoneVfx.frame > 2 ||
        Math_Vec3f_DistXYZ(&sStoneVfx.previous, &p->actor.world.pos) > height * 3.0f) {
        memset(&sStoneVfx, 0, sizeof(sStoneVfx));
    }
    SpiritualStoneVfx_ClearWake(sStoneVfx.enabled & ~enabled);
    sStoneVfx.play = play;
    sStoneVfx.owner = p;
    sStoneVfx.scene = scene;
    sStoneVfx.frame = frame;
    sStoneVfx.previous = p->actor.world.pos;
    sStoneVfx.enabled = enabled;
    sStoneVfx.activity = 0;
    if ((enabled & STONE_VFX_RUBY) && StoneVfx_Live(frame, sStoneVfx.liftBorn, sStoneVfx.liftLife))
        sStoneVfx.activity = STONE_VFX_RUBY;
}

/* Called precisely where the corresponding native movement bonus is applied.
 * No render callback spawns emitters (multiple skeleton passes are harmless). */
static void SpiritualStoneVfx_Mark(Player* p, unsigned bit, int moving) {
    if (!moving || sStoneVfx.owner != p || !(sStoneVfx.enabled & bit))
        return;
    const unsigned previous = sStoneVfx.activity;
    sStoneVfx.activity |= bit;
    if (bit == STONE_VFX_RUBY || (previous & bit))
        return;
    const int kind = bit == STONE_VFX_SAPPHIRE;
    const u32 frame = sStoneVfx.frame;
    const unsigned period = kind ? 4 : 3;
    if (frame % period != 0)
        return;
    const unsigned idx = sStoneVfx.cursor[kind]++ % STONE_VFX_SLOTS;
    StoneVfxParticle* e = &sStoneVfx.wake[kind][idx];
    const f32 h = StoneVfx_Height(p);
    const s16 yaw = p->actor.shape.rot.y;
    const f32 fx = Math_SinS(yaw), fz = Math_CosS(yaw);
    const f32 sign = (frame / period) & 1 ? 1.0f : -1.0f;
    e->pos = p->actor.world.pos;
    e->pos.x += (fz * sign * 0.10f - fx * 0.06f) * h;
    e->pos.z += (-fx * sign * 0.10f - fz * 0.06f) * h;
    e->pos.y += h * (kind ? 0.32f : 0.045f);
    e->drift.x = (-fx * (kind ? 0.015f : 0.010f) + fz * sign * 0.005f) * h;
    e->drift.z = (-fz * (kind ? 0.015f : 0.010f) - fx * sign * 0.005f) * h;
    e->drift.y = h * (kind ? 0.009f : 0.003f);
    e->height = h;
    e->yaw = yaw;
    e->born = frame;
    e->life = kind ? 24 : 18;
}

static void SpiritualStoneVfx_MarkLift(Player* p) {
    if (sStoneVfx.owner == p && (sStoneVfx.enabled & STONE_VFX_RUBY)) {
        sStoneVfx.liftBorn = sStoneVfx.frame;
        sStoneVfx.liftLife = 9;
        sStoneVfx.activity |= STONE_VFX_RUBY;
    }
}

static unsigned SpiritualStoneVfx_Activity(PlayState* play, Player* p, unsigned enabled) {
    return StoneVfx_ActivityMask(enabled, sStoneVfx.activity,
                                 sStoneVfx.play == play && sStoneVfx.owner == p &&
                                     sStoneVfx.frame == play->gameplayFrames);
}

static unsigned SpiritualStoneVfx_Visible(PlayState* play, Player* p, const char* cvar, int visible) {
    return StoneVfx_VisibleMask(SpiritualStoneVfx_Enabled(cvar),
                                visible && p == GET_PLAYER(play) && p->actor.scale.y > 0.0f, 0, 255);
}

static s32 SpiritualStoneVfx_WantsCaustics(PlayState* play, Player* p, const char* cvar, int visible) {
    unsigned mask = SpiritualStoneVfx_Visible(play, p, cvar, visible);
    return StoneVfx_Caustics(mask, SpiritualStoneVfx_Activity(play, p, mask));
}

static void SpiritualStoneVfx_BeginCaustics(PlayState* play, s32 enabled) {
    if (!enabled)
        return;
    OPEN_DISPS(play->state.gfxCtx);
    gSPSpiritualStoneCaustics(POLY_OPA_DISP++, 1);
    gSPSpiritualStoneCaustics(POLY_XLU_DISP++, 1);
    CLOSE_DISPS(play->state.gfxCtx);
}

static void SpiritualStoneVfx_EndCaustics(PlayState* play, s32 enabled) {
    if (!enabled)
        return;
    OPEN_DISPS(play->state.gfxCtx);
    gSPSpiritualStoneCaustics(POLY_OPA_DISP++, 0);
    gSPSpiritualStoneCaustics(POLY_XLU_DISP++, 0);
    CLOSE_DISPS(play->state.gfxCtx);
}

typedef struct {
    Vtx v[STONE_VFX_MAX_VERTS];
    u8 count;
    u8 style;
} StoneVfxStamp;
typedef struct {
    StoneVfxStamp stamps[STONE_VFX_MAX_STAMPS];
    u32 used;
    Vec3f origin;
    Vec3f right, up;
} StoneVfxBatch;

static Vec3f StoneVfx_Anchor(Player* p, int part, f32 h, f32 fallbackY, f32 side) {
    Vec3f pos = p->bodyPartsPos[part];
    if (Math_Vec3f_DistXYZ(&pos, &p->actor.world.pos) < h * 1.65f &&
        Math_Vec3f_DistXYZ(&pos, &p->actor.world.pos) > h * .03f)
        return pos;
    pos = p->actor.world.pos;
    pos.y += h * fallbackY;
    pos.x += Math_CosS(p->actor.shape.rot.y) * h * side;
    pos.z -= Math_SinS(p->actor.shape.rot.y) * h * side;
    return pos;
}

static void StoneVfx_Vertex(Vtx* v, const StoneVfxBatch* b, Vec3f center, f32 x, f32 y, u8 r, u8 g, u8 blue, u8 alpha) {
    /* One local-space model matrix for every stamp. World trail positions are
     * kept in f32; only small offsets are quantized to quarter-world units. */
    v->v.ob[0] = (s16)((center.x - b->origin.x + b->right.x * x + b->up.x * y) * 4.0f);
    v->v.ob[1] = (s16)((center.y - b->origin.y + b->right.y * x + b->up.y * y) * 4.0f);
    v->v.ob[2] = (s16)((center.z - b->origin.z + b->right.z * x + b->up.z * y) * 4.0f);
    v->v.flag = 0;
    v->v.tc[0] = v->v.tc[1] = 0;
    v->v.cn[0] = r;
    v->v.cn[1] = g;
    v->v.cn[2] = blue;
    v->v.cn[3] = alpha;
}

/* Feathered gust/ember stamps and broken liquid crests. The bubble uses a thin
 * ring, transparent center and one brighter specular quadrant. */
static void StoneVfx_Stamp(StoneVfxBatch* b, Vec3f center, f32 w, f32 h, s16 angle, u8 style, u8 r, u8 g, u8 blue,
                           u8 alpha) {
    if (alpha < 4 || b->used >= STONE_VFX_MAX_STAMPS || Math_Vec3f_DistXYZ(&center, &b->origin) > 600.0f)
        return;
    StoneVfxStamp* s = &b->stamps[b->used++];
    s->style = style;
    const f32 ca = Math_CosS(angle), sa = Math_SinS(angle);
    if (style == 2) {
        s->count = 20;
        for (int i = 0; i < 10; ++i) {
            const s16 th = (s16)(i * 65536 / 10);
            const f32 x = Math_CosS(th) * w, y = Math_SinS(th) * h;
            const u8 shine = i == 2 || i == 3 ? alpha : alpha / 2;
            StoneVfx_Vertex(&s->v[i * 2], b, center, x, y, r, g, blue, 0);
            StoneVfx_Vertex(&s->v[i * 2 + 1], b, center, x * .62f, y * .62f, r, g, blue, shine);
        }
    } else {
        s->count = 11;
        StoneVfx_Vertex(&s->v[0], b, center, 0, 0, r, g, blue, alpha);
        for (int i = 0; i < 10; ++i) {
            const s16 th = (s16)(i * 65536 / 10);
            const f32 scale = style == 1 ? .82f + .18f * Math_SinS(th * 3 + angle) : 1.0f;
            const f32 x = Math_CosS(th) * w * scale, y = Math_SinS(th) * h * scale;
            StoneVfx_Vertex(&s->v[i + 1], b, center, x * ca - y * sa, x * sa + y * ca, r, g, blue, 0);
        }
    }
}

static void SpiritualStoneVfx_Draw(PlayState* play, Player* p, void (*setup)(GraphicsContext*), const char* cvar,
                                   int visible) {
    const unsigned mask = SpiritualStoneVfx_Visible(play, p, cvar, visible);
    /* Purge on disable immediately, also if a pause-menu toggle happens after UpdateCommon. */
    SpiritualStoneVfx_ClearWake(sStoneVfx.enabled & ~SpiritualStoneVfx_Enabled(cvar));
    if (!mask)
        return;
    const unsigned activity = SpiritualStoneVfx_Activity(play, p, mask);
    const u32 frame = play->gameplayFrames;
    const f32 h = StoneVfx_Height(p);
    if (!(h > 8.0f && h < 200.0f))
        return;
    GraphicsContext* gfx = play->state.gfxCtx;
    // Water meshes may already occupy the tail of the opaque arena. MM's
    // allocation macro decrements the tail without checking the head.
    if (!StoneVfx_HasRoom((uintptr_t)gfx->polyOpa.p, (uintptr_t)gfx->polyOpa.d,
                          sizeof(StoneVfxBatch) + sizeof(Mtx) + 32 + 256 * sizeof(Gfx)) ||
        !StoneVfx_HasRoom((uintptr_t)gfx->overlay.p, (uintptr_t)gfx->overlay.d, 16 * sizeof(Gfx)))
        return;
#ifdef GRAPH_ALLOC
    StoneVfxBatch* b = GRAPH_ALLOC(gfx, sizeof(*b));
#else
    StoneVfxBatch* b = Graph_Alloc(gfx, sizeof(*b));
#endif
    if (!b)
        return;
    b->used = 0;
    b->origin = p->actor.world.pos;
    b->right = (Vec3f){ play->billboardMtxF.xx, play->billboardMtxF.yx, play->billboardMtxF.zx };
    b->up = (Vec3f){ play->billboardMtxF.xy, play->billboardMtxF.yy, play->billboardMtxF.zy };
    /* Both hosts intentionally use the same indices for the player body parts.
     * The private MM adult renderer fills these via the selected rig's PostLimb. */
    for (int stone = 0; stone < 3; ++stone) {
        const unsigned bit = 1u << stone;
        if (!(mask & bit))
            continue;
        const int moving = (activity & bit) != 0;
        for (int j = 0; j < 2; ++j) {
            const int part = stone == 0 ? (j ? 3 : 6) : (j ? 15 : 12);
            const Vec3f anchor = StoneVfx_Anchor(p, part, h, stone == 0 ? .10f : .55f, j ? .18f : -.18f);
            for (int i = 0; i < (stone == 1 && moving ? 4 : 2); ++i) {
                const s16 phase = (s16)(frame * 0x750 + i * 0x4000 + j * 0x6000 + stone * 0x2100);
                const f32 age = ((frame + i * 7 + j * 9) % 24) / 24.0f;
                const f32 pulse = Math_SinS((s16)(age * 32768.0f));
                Vec3f point = anchor;
                point.x += Math_CosS(phase) * h * (.045f + .025f * age);
                point.z += Math_SinS(phase) * h * (.045f + .025f * age);
                point.y += h * (.015f + .09f * age);
                u8 alpha = (u8)(pulse * (moving ? 183 : 57));
                if (stone == 0)
                    StoneVfx_Stamp(b, point, h * .025f, h * .017f, phase, 0, 163, 255, 170, alpha);
                if (stone == 1) {
                    // R1/R2 accepted: warm hand glow plus compact upward ember sparks.
                    StoneVfx_Stamp(b, point, h * (moving ? .039f : .024f), h * .021f, phase, 0, 255, 137, 48, alpha);
                }
                if (stone == 2)
                    StoneVfx_Stamp(b, point, h * .032f, h * .038f, phase, 2, 153, 231, 255, alpha);
            }
            if (stone == 1) {
                StoneVfx_Stamp(b, anchor, h * .105f, h * .090f, 0, 0, 255, 105, 31, moving ? 92 : 23);
                Vec3f crest = anchor;
                crest.y += h * .025f;
                StoneVfx_Stamp(b, crest, h * .069f, h * .025f, (s16)(frame * 0x650 + j * 0x4000), 1, 255, 193, 86,
                               moving ? 155 : 35);
            }
        }
    }
    // Emitters live in world space. After a step or stroke they advect and fade,
    // never redraw a line to an ankle. Gate live slots even while fading.
    if (sStoneVfx.play == play && sStoneVfx.owner == p && frame - sStoneVfx.frame <= 1)
        for (int kind = 0; kind < 2; ++kind) {
            if (!(mask & (kind ? STONE_VFX_SAPPHIRE : STONE_VFX_EMERALD)))
                continue;
            for (int i = 0; i < STONE_VFX_SLOTS; ++i) {
                const StoneVfxParticle* e = &sStoneVfx.wake[kind][i];
                if (!StoneVfx_Live(frame, e->born, e->life))
                    continue;
                const f32 n = (f32)(frame - e->born), age = n / e->life;
                const f32 fade = Math_SinS((s16)(age * 32768.0f));
                const f32 eh = e->height;
                Vec3f pos = { e->pos.x + e->drift.x * n, e->pos.y + e->drift.y * n, e->pos.z + e->drift.z * n };
                if (!kind) {
                    StoneVfx_Stamp(b, pos, eh * (.10f + .075f * age), eh * (.024f + .032f * age),
                                   (s16)(e->yaw + frame * 0x180 + i * 0x970), 1, 111, 239, 134, (u8)(fade * 142));
                    pos.y += eh * .065f;
                    StoneVfx_Stamp(b, pos, eh * .019f, eh * .019f, 0, 0, 208, 255, 201, (u8)(fade * 175));
                } else {
                    // Separate irregular wavelets, no ring around the torso, with a narrow white crest.
                    const s16 angle = (s16)(e->yaw + i * 0x740 + frame * 0x160);
                    StoneVfx_Stamp(b, pos, eh * (.12f + .10f * age), eh * (.053f + .035f * age), angle, 1, 65, 176, 219,
                                   (u8)(fade * 138));
                    pos.y += eh * .035f;
                    StoneVfx_Stamp(b, pos, eh * .088f, eh * .014f, angle, 1, 185, 244, 255, (u8)(fade * 160));
                    pos.y += eh * .048f;
                    StoneVfx_Stamp(b, pos, eh * (.025f + .012f * age), eh * (.028f + .012f * age), 0, 2, 178, 231, 255,
                                   (u8)(fade * 165));
                }
            }
        }
    // The most expensive stamp submits one vertex command and ten triangle pairs.
    if (!b->used ||
        !StoneVfx_HasRoom((uintptr_t)gfx->polyXlu.p, (uintptr_t)gfx->polyXlu.d, (64 + 11 * b->used) * sizeof(Gfx)))
        return;
    Matrix_Push();
    Matrix_Translate(b->origin.x, b->origin.y, b->origin.z, MTXMODE_NEW);
    Matrix_Scale(.25f, .25f, .25f, MTXMODE_APPLY);
    MtxF mf;
    Matrix_Get(&mf);
    Mtx* mtx = SkinMatrix_MtxFToNewMtx(gfx, &mf);
    Matrix_Pop();
    if (!mtx)
        return;
    OPEN_DISPS(gfx);
    setup(gfx);
    gDPPipeSync(POLY_XLU_DISP++);
    gDPSetCycleType(POLY_XLU_DISP++, G_CYC_1CYCLE);
    gDPSetRenderMode(POLY_XLU_DISP++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    gDPSetCombineMode(POLY_XLU_DISP++, G_CC_SHADE, G_CC_SHADE);
    gSPTexture(POLY_XLU_DISP++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(POLY_XLU_DISP++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);
    gSPMatrix(POLY_XLU_DISP++, mtx, G_MTX_PUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    for (u32 k = 0; k < b->used; ++k) {
        StoneVfxStamp* s = &b->stamps[k];
        gSPVertex(POLY_XLU_DISP++, (uintptr_t)s->v, s->count, 0);
        if (s->style == 2) {
            for (int j = 0; j < 10; ++j) {
                const int next = (j + 1) % 10;
                gSP2Triangles(POLY_XLU_DISP++, j * 2, j * 2 + 1, next * 2 + 1, 0, j * 2, next * 2 + 1, next * 2, 0);
            }
        } else {
            for (int j = 0; j < 10; j += 2) {
                gSP2Triangles(POLY_XLU_DISP++, 0, j + 1, j + 2, 0, 0, j + 2, (j + 2) % 10 + 1, 0);
            }
        }
    }
    gSPPopMatrix(POLY_XLU_DISP++, G_MTX_MODELVIEW);
    setup(gfx);
    CLOSE_DISPS(gfx);
}
#endif
