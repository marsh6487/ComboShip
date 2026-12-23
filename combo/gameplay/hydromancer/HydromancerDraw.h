#ifndef COMBO_HYDROMANCER_DRAW_H
#define COMBO_HYDROMANCER_DRAW_H
#include "HydromancerLiquid.h"
#include <string.h>

/* The normal player pass and camera hands use distinct interpolation
 * generations, and each projectile slot keeps its own launch generation. */
enum { HYDRO_KEY_JET = 2, HYDRO_KEY_FEED, HYDRO_KEY_SHIELD = 5, HYDRO_KEY_WAVE, HYDRO_KEY_SHOTS };
static const u8 sHydroDrawKeys[HYDRO_KEY_SHOTS + HYDRO_POOL] = { 0 };
typedef struct {
    GraphicsContext* gfx;
    Gfx** dl;
    HydroAxes view;
    Vec3f eye;
    float time;
} HydroDrawContext;
static size_t HydroFree(const void* start, const void* end) {
    uintptr_t p = (uintptr_t)start, d = (uintptr_t)end;
    return d > p ? d - p : 0;
}
static void HydroDrawSurface(HydroDrawContext* ctx, int mode, Vec3f origin, Vec3f axis, float radius, float length,
                             int key, int generation) {
    if (!(length > .01f && radius > .01f && HydroDot(axis, axis) > .00001f))
        return;
    GraphicsContext* gfx = ctx->gfx;
    HydroTopology top = sHydroTopology[mode];
    size_t vertexBytes = HydroVertexCount(top) * sizeof(Vtx);
    size_t cmdBytes = HydroCommandCount(top) * sizeof(Gfx);
    /* The MM XLU pool has only 4096 entries. Store the indexed sublist with
     * the frame's vertices. Leave space on both ends for later draws. */
    if (HydroFree(gfx->polyOpa.p, gfx->polyOpa.d) < vertexBytes + cmdBytes + sizeof(Mtx) + 48 + 2048 * sizeof(Gfx))
        return;
#ifdef HYDRO_HOST_MM
    u8* block = (u8*)GRAPH_ALLOC(gfx, vertexBytes + cmdBytes);
#else
    u8* block = (u8*)Graph_Alloc(gfx, vertexBytes + cmdBytes);
#endif
    if (!block)
        return;
    Gfx* list = (Gfx*)block;
    Vtx* vertices = (Vtx*)(block + cmdBytes);
    HydroAxes model = HydroBasis(axis, HydroV(0, 1, 0));
    HydroLight light;
    light.normal.x = HydroViewVector(ctx->view, model.x);
    light.normal.y = HydroViewVector(ctx->view, model.y);
    light.normal.z = HydroViewVector(ctx->view, model.z);
    light.normal.z = HydroAdd(HydroV(0, 0, 0), light.normal.z, radius / length);
    light.time = ctx->time;
    light.span = mode < HYDRO_FX_JET ? 1.f : (mode == HYDRO_FX_JET || mode == HYDRO_FX_FEED ? .66f : .35f);
    HydroVertices(vertices, &light, mode);
    HydroCommands(list, vertices, mode);
    MtxF mf;
    memset(&mf, 0, sizeof(mf));
    mf.xx = model.x.x * radius / HYDRO_PRECISION;
    mf.yx = model.x.y * radius / HYDRO_PRECISION;
    mf.zx = model.x.z * radius / HYDRO_PRECISION;
    mf.xy = model.y.x * radius / HYDRO_PRECISION;
    mf.yy = model.y.y * radius / HYDRO_PRECISION;
    mf.zy = model.y.z * radius / HYDRO_PRECISION;
    mf.xz = model.z.x * length / HYDRO_PRECISION;
    mf.yz = model.z.y * length / HYDRO_PRECISION;
    mf.zz = model.z.z * length / HYDRO_PRECISION;
    mf.xw = origin.x;
    mf.yw = origin.y;
    mf.zw = origin.z;
    mf.ww = 1;
    FrameInterpolation_RecordOpenChild(&sHydroDrawKeys[key], generation);
    Mtx* mtx = SkinMatrix_MtxFToNewMtx(gfx, &mf);
    FrameInterpolation_RecordCloseChild();
    if (!mtx)
        return;
    gSPMatrix((*ctx->dl)++, mtx, G_MTX_LOAD | G_MTX_MODELVIEW | G_MTX_PUSH);
    gSPDisplayList((*ctx->dl)++, list);
    gSPPopMatrix((*ctx->dl)++, G_MTX_MODELVIEW);
}
static int HydroDrawHands(HydroDrawContext* ctx, Player* p, float h, Vec3f palms[2]) {
    int valid = 0;
    for (int i = 0; i < 2; i++) {
        Vec3f wrist, axis;
        float scale = h * 1.06f;
        if (sHydro.firstPerson) {
            float reach = 22, spread = 8;
            if (sHydro.actions.pose == HYDRO_BOLT && sHydro.actions.hand == i)
                reach += sHydro.actions.poseTicks * 1.6f;
            else if (sHydro.actions.pose == HYDRO_TORRENT) {
                reach += 7;
                spread = 5;
            } else
                reach -= fminf((float)sHydro.actions.held, HYDRO_HOLD_TICKS) * .8f;
            scale = 52;
            wrist = HydroAdd(ctx->eye, ctx->view.z, -reach);
            wrist = HydroAdd(wrist, ctx->view.x, i ? spread : -spread);
            wrist = HydroAdd(wrist, ctx->view.y, -9);
            axis = HydroUnit(HydroAdd(ctx->view.z, ctx->view.y, -.25f));
        } else {
#ifdef HYDRO_HOST_MM
            wrist = p->bodyPartsPos[i ? PLAYER_BODYPART_RIGHT_HAND : PLAYER_BODYPART_LEFT_HAND];
            Vec3f elbow = p->bodyPartsPos[i ? PLAYER_BODYPART_RIGHT_FOREARM : PLAYER_BODYPART_LEFT_FOREARM];
#else
            wrist = p->bodyPartsPos[i ? PLAYER_BODYPART_R_HAND : PLAYER_BODYPART_L_HAND];
            Vec3f elbow = p->bodyPartsPos[i ? PLAYER_BODYPART_R_FOREARM : PLAYER_BODYPART_L_FOREARM];
#endif
            Vec3f offset = HydroSub(wrist, p->actor.world.pos), arm = HydroSub(elbow, wrist);
            if (HydroDot(offset, offset) > 2.25f * h * h || HydroDot(arm, arm) < .01f || HydroDot(arm, arm) > h * h)
                continue;
            axis = HydroUnit(arm);
        }
        palms[i] = HydroAdd(wrist, axis, -.053f * scale);
        ++valid;
        HydroDrawSurface(ctx, i ? HYDRO_FX_RIGHT : HYDRO_FX_LEFT, wrist, axis, scale, scale, i, sHydro.firstPerson);
    }
    return valid == 2;
}
/* The game still simulates the individual push colliders. Render a single
 * continuous stream from the two palms up to the first wall. */
static void HydroDrawTorrent(HydroDrawContext* ctx, PlayState* play, Player* p, float h, Vec3f palms[2]) {
    Vec3f origin;
    Vec3f aim = HydroAim(play, p, &origin);
    Vec3f merge = HydroAdd(HydroAdd(palms[0], HydroSub(palms[1], palms[0]), .5f), aim, h * .104f);
    float reach = fminf(135.f, 15.f * (sHydro.actions.held - HYDRO_HOLD_TICKS + 1));
    Vec3f tip = HydroAdd(origin, aim, reach), impact;
    CollisionPoly* poly;
    s32 bgId;
    if (BgCheck_EntityLineTest1(&play->colCtx, &origin, &tip, &impact, &poly, 1, 1, 1, 1, &bgId))
        tip = impact;
    if (HydroDot(HydroSub(tip, merge), aim) <= .1f)
        return;
    if (BgCheck_EntityLineTest1(&play->colCtx, &merge, &tip, &impact, &poly, 1, 1, 1, 1, &bgId))
        tip = impact;
    Vec3f line = HydroSub(tip, merge);
    float length = sqrtf(HydroDot(line, line));
    if (length < .1f)
        return;
    float size = fminf(h, 2.f * length);
    HydroDrawSurface(ctx, HYDRO_FX_JET, merge, line, size, length, HYDRO_KEY_JET, sHydro.firstPerson);
    for (int i = 0; i < 2; i++) {
        Vec3f inlet = HydroSub(merge, palms[i]);
        HydroDrawSurface(ctx, HYDRO_FX_FEED, palms[i], inlet, size * .5f, sqrtf(HydroDot(inlet, inlet)),
                         HYDRO_KEY_FEED + i, sHydro.firstPerson);
    }
}
static void HydroDraw(PlayState* play, Player* p, int localBody) {
    if (!Hydromancer_IsActive(p) || p != GET_PLAYER(play) || sHydro.play != play || p->actor.scale.y <= 0)
        return;
    GraphicsContext* gfxCtx = play->state.gfxCtx;
    if (HydroFree(gfxCtx->polyXlu.p, gfxCtx->polyXlu.d) < 128 * sizeof(Gfx) ||
        HydroFree(gfxCtx->polyOpa.p, gfxCtx->polyOpa.d) < 32 * sizeof(Gfx) ||
        HydroFree(gfxCtx->overlay.p, gfxCtx->overlay.d) < 16 * sizeof(Gfx))
        return;
#ifdef HYDRO_HOST_MM
    float h = AdultLink_UsesAdultItemPresentation(p) ? AdultLink_GetItemPresentationHeight() : Player_GetHeight(p);
    void (*setup)(GraphicsContext*) = Gfx_SetupDL25_Xlu;
#else
    float h = Player_GetHeight(p);
    void (*setup)(GraphicsContext*) = Gfx_SetupDL_25Xlu;
#endif
    Camera* cam = Play_GetCamera(play, CAM_ID_MAIN);
    if (!cam || !(h > 8.f && h < 200.f))
        return;
    Vec3f back = HydroSub(cam->eye, cam->at);
    if (HydroDot(back, back) < .00001f)
        return;
    OPEN_DISPS(gfxCtx);
    setup(gfxCtx);
    gDPPipeSync(POLY_XLU_DISP++);
    gDPSetCycleType(POLY_XLU_DISP++, G_CYC_1CYCLE);
    gDPSetRenderMode(POLY_XLU_DISP++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    gDPSetCombineMode(POLY_XLU_DISP++, G_CC_SHADE, G_CC_SHADE);
    gSPTexture(POLY_XLU_DISP++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_LIGHTING | G_CULL_BOTH | G_FOG | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(POLY_XLU_DISP++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);
    HydroDrawContext ctx = { gfxCtx, &POLY_XLU_DISP, HydroBasis(back, cam->up), cam->eye, play->gameplayFrames * .05f };
    Vec3f palms[2];
    int hands = (localBody || sHydro.firstPerson) && HydroDrawHands(&ctx, p, h, palms);
    if (hands && sHydro.actions.pose == HYDRO_TORRENT && sHydro.actions.held >= HYDRO_HOLD_TICKS &&
        !sHydro.visualBarrier)
        HydroDrawTorrent(&ctx, play, p, h, palms);
    for (int i = 0; i < HYDRO_POOL; i++) {
        HydroShot* shot = &sHydro.shots[i];
        if (!shot->life || shot->kind != HYDRO_BOLT)
            continue;
        float size = h * fminf(1.f, .5f * shot->life);
        HydroDrawSurface(&ctx, HYDRO_FX_BOLT, shot->pos, shot->direction, size, size, HYDRO_KEY_SHOTS + i,
                         shot->generation);
    }
    if (localBody && !sHydro.firstPerson) {
        Vec3f up = HydroV(0, 1, 0), feet = p->actor.world.pos;
        if (sHydro.actions.gathering) {
            float u = 1.f - sHydro.actions.gathering / (float)HYDRO_GATHER_TICKS;
            HydroDrawSurface(&ctx, HYDRO_FX_BARRIER, HydroAdd(feet, up, h * (.55f - .5f * u)), up, 25.f + 65.f * u, h,
                             HYDRO_KEY_SHIELD, 0);
        } else if (sHydro.waveVisual) {
            float u = (9 - sHydro.waveVisual) / 8.f;
            float radius = 24.f + 50.f * u;
            HydroDrawSurface(&ctx, HYDRO_FX_WAVE, HydroAdd(feet, up, h * (.38f * (1.f - u) + .025f)), up, radius / .71f,
                             h * fmaxf(.07f, 1.f - u), HYDRO_KEY_WAVE, 0);
        } else if (sHydro.visualBarrier) {
            HydroDrawSurface(&ctx, HYDRO_FX_BARRIER, feet, up, 35.f / .40f, h, HYDRO_KEY_SHIELD, 0);
        }
    }
    setup(gfxCtx);
    CLOSE_DISPS(gfxCtx);
}
#undef HYDRO_PRECISION
#endif
