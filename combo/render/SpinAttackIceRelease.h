// The reviewed Ice release uses a closed glacial band, two swept crests, and
// breakaway crystals. Build a compact version in the native spin actor's local frame.
#ifndef COMBO_SPIN_ATTACK_ICE_RELEASE_H
#define COMBO_SPIN_ATTACK_ICE_RELEASE_H

enum {
    CW_ICE_RING_LANES = 5,
    CW_ICE_RING_BATCH = 5,
    CW_ICE_SHARD_VERTICES = 6,
};

typedef struct {
    float offset, height, width, sweep;
} CwIceCrest;

static inline void CwIceRelease_Vertex(Vtx* v, float c, float s, float r, float y, float tangent, unsigned primary,
                                       unsigned environment, float light, float alpha) {
    const float units = 480.f;
    memset(v, 0, sizeof(*v));
    v->v.ob[0] = (short)((c * r - s * tangent) * units);
    v->v.ob[1] = (short)(y * units);
    v->v.ob[2] = (short)((s * r + c * tangent) * units);
    for (int channel = 0; channel < 3; ++channel) {
        int shift = 16 - 8 * channel;
        float dark = (float)((environment >> shift) & 255);
        float bright = (float)((primary >> shift) & 255);
        v->v.cn[channel] = (uint8_t)(dark + (bright - dark) * light);
    }
    v->v.cn[3] = (uint8_t)(255.f * alpha);
}

static inline void CwIceRelease_RingSection(Vtx* v, float angle, float rotation, unsigned primary, unsigned environment,
                                            float alpha) {
    static const float widths[CW_ICE_RING_LANES] = { -.40f, -.34f, -.02f, .44f, .57f };
    static const float heights[CW_ICE_RING_LANES] = { .06f, .64f, 1.f, .62f, .04f };
    static const float tones[CW_ICE_RING_LANES] = { .29f, .73f, .99f, .79f, .35f };
    float center = 3.06f + .071f * sinf(5.f * angle + .5f) + .041f * sinf(11.f * angle);
    float height = .37f + .12f * cosf(2.f * (angle - .55f)) + .055f * sinf(9.f * angle + .8f);
    float c = cosf(angle + rotation);
    float s = sinf(angle + rotation);
    for (int lane = 0; lane < CW_ICE_RING_LANES; ++lane) {
        float fracture = .055f * sinf(angle * 19.f + lane * 2.1f);
        CwIceRelease_Vertex(v + lane, c, s, center + widths[lane] + fracture, height * heights[lane], 0.f, primary,
                            environment, fminf(1.f, tones[lane] + fracture * .7f), alpha);
    }
}

static inline void CwIceRelease_Shard(Vtx* v, float angle, float radius, float base, float height, float width,
                                      float sweep, float depth, unsigned primary, unsigned environment, float alpha) {
    float c = cosf(angle);
    float s = sinf(angle);
    CwIceRelease_Vertex(v + 0, c, s, radius - .48f * width, base, .16f * width, primary, environment, .42f, alpha);
    CwIceRelease_Vertex(v + 1, c, s, radius, base + .09f * height, -width, primary, environment, .87f, alpha);
    CwIceRelease_Vertex(v + 2, c, s, radius + .57f * width, base, -.08f * width, primary, environment, .32f, alpha);
    CwIceRelease_Vertex(v + 3, c, s, radius, base - .05f * height, width, primary, environment, .74f, alpha);
    CwIceRelease_Vertex(v + 4, c, s, radius + depth * .42f, base + .49f * height, sweep * .44f, primary, environment,
                        .99f, alpha);
    CwIceRelease_Vertex(v + 5, c, s, radius + depth, base + height, sweep, primary, environment, .96f, alpha);
}

static inline Gfx* CwIceRelease_DrawShard(Gfx* dl, Vtx* v) {
    gSPVertex(dl++, (uintptr_t)v, CW_ICE_SHARD_VERTICES, 0);
    gSP2Triangles(dl++, 0, 1, 5, 0, 3, 0, 5, 0);
    gSP2Triangles(dl++, 1, 2, 4, 0, 1, 4, 5, 0);
    gSP2Triangles(dl++, 2, 3, 4, 0, 3, 5, 4, 0);
    return dl;
}

static inline int CwIceRelease_HasRoom(uintptr_t head, uintptr_t tail, size_t bytes) {
    return tail >= head && tail - head >= bytes;
}

static inline int CwSpinDraw_IceRelease(PlayState* play, int great, float phase, float alpha, unsigned primary,
                                        unsigned environment) {
    if (!isfinite(alpha) || !isfinite(phase))
        return 0;
    if (alpha <= 0.f)
        return 1;
    alpha = fminf(1.f, alpha);
    static const CwIceCrest crest[] = {
        { -.65f, .50f, .28f, .50f },   { -.45f, .86f, .34f, .78f },  { -.29f, 1.38f, .40f, 1.00f },
        { -.12f, 1.87f, .48f, 1.09f }, { .05f, 2.25f, .55f, 1.19f }, { .20f, 1.76f, .47f, .99f },
        { .36f, 1.26f, .39f, .94f },   { .52f, .82f, .30f, .67f },   { .72f, .39f, .24f, .49f },
    };
    const int crestCount = sizeof(crest) / sizeof(crest[0]);
    const int ringBatches = great ? 8 : 6;
    const int segments = ringBatches * CW_ICE_RING_BATCH;
    const int lowBlades = great ? 24 : 16;
    const int fragments = great ? 16 : 10;
    const int shardCount = (great ? 3 : 2) * crestCount + lowBlades + fragments;
    const size_t ringVertices = ringBatches * (CW_ICE_RING_BATCH + 1) * CW_ICE_RING_LANES;
    const size_t vertexBytes = (ringVertices + shardCount * CW_ICE_SHARD_VERTICES) * sizeof(Vtx);
    const size_t xluCommands = ringBatches + segments * CW_ICE_RING_LANES + shardCount * 4 + 20;
    GraphicsContext* gfx = play->state.gfxCtx;
    if (!CwIceRelease_HasRoom((uintptr_t)gfx->polyOpa.p, (uintptr_t)gfx->polyOpa.d,
                              ((vertexBytes + 15) & ~(size_t)15) + 2 * sizeof(Gfx)) ||
        !CwIceRelease_HasRoom((uintptr_t)gfx->polyXlu.p, (uintptr_t)gfx->polyXlu.d, xluCommands * sizeof(Gfx)) ||
        !CwIceRelease_HasRoom((uintptr_t)gfx->overlay.p, (uintptr_t)gfx->overlay.d, 2 * sizeof(Gfx)))
        return 0;
    Vtx* vertices = (Vtx*)CwSpinDraw_Alloc(gfx, vertexBytes);
    if (!vertices)
        return 0;

    const float turn = 6.283185307f;
    const float rotation = fmodf(-phase * .065f, turn);
    const float height = (great ? 1.f : .76f) * (.65f + .35f * alpha);
    const float travel = 1.f - alpha;
    Vtx* v = vertices;
    OPEN_DISPS(gfx);
    gDPPipeSync(POLY_XLU_DISP++);
    gDPSetCycleType(POLY_XLU_DISP++, G_CYC_1CYCLE);
    gDPSetRenderMode(POLY_XLU_DISP++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_FOG | G_LIGHTING | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(POLY_XLU_DISP++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);
    gSPTexture(POLY_XLU_DISP++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(POLY_XLU_DISP++, G_CC_SHADE, G_CC_SHADE);

    for (int batch = 0; batch < ringBatches; ++batch) {
        for (int slice = 0; slice <= CW_ICE_RING_BATCH; ++slice) {
            int section = (batch * CW_ICE_RING_BATCH + slice) % segments;
            CwIceRelease_RingSection(v + slice * CW_ICE_RING_LANES, turn * section / segments, rotation, primary,
                                     environment, alpha);
        }
        gSPVertex(POLY_XLU_DISP++, (uintptr_t)v, (CW_ICE_RING_BATCH + 1) * CW_ICE_RING_LANES, 0);
        v += (CW_ICE_RING_BATCH + 1) * CW_ICE_RING_LANES;
        for (int slice = 0; slice < CW_ICE_RING_BATCH; ++slice) {
            for (int lane = 0; lane < CW_ICE_RING_LANES; ++lane) {
                int a = slice * CW_ICE_RING_LANES + lane;
                int b = slice * CW_ICE_RING_LANES + (lane + 1) % CW_ICE_RING_LANES;
                int c = b + CW_ICE_RING_LANES;
                int d = a + CW_ICE_RING_LANES;
                gSP2Triangles(POLY_XLU_DISP++, a, b, c, 0, a, c, d, 0);
            }
        }
    }

    for (int i = 0; i < lowBlades; ++i) {
        float angle = turn * (i + .24f) / lowBlades;
        float wave = .5f + .5f * sinf(angle * 5.f + .7f);
        CwIceRelease_Shard(v, angle + rotation, 3.16f + .13f * sinf(angle * 7.f), .10f, (.38f + .43f * wave) * height,
                           .17f + .12f * wave, -.41f - .23f * wave, .33f, primary, environment, alpha);
        POLY_XLU_DISP = CwIceRelease_DrawShard(POLY_XLU_DISP, v);
        v += CW_ICE_SHARD_VERTICES;
    }
    for (int side = 0; side < 2; ++side) {
        float center = rotation + .55f + side * turn * .5f;
        for (int i = 0; i < crestCount; ++i) {
            const CwIceCrest* blade = &crest[i];
            float radius = 2.99f + .30f * sinf((blade->offset + .65f) * 1.7f);
            float y = blade->height * height * (side ? .92f : 1.f);
            CwIceRelease_Shard(v, center + blade->offset, radius, .08f, y, blade->width, -1.35f * blade->sweep,
                               .32f + .64f * blade->width, primary, environment, alpha);
            POLY_XLU_DISP = CwIceRelease_DrawShard(POLY_XLU_DISP, v);
            v += CW_ICE_SHARD_VERTICES;
            if (great && side == (i & 1)) {
                CwIceRelease_Shard(v, center + blade->offset + .06f, radius + .38f, .08f, .51f * y, .64f * blade->width,
                                   -.64f * blade->sweep, .20f, primary, environment, alpha);
                POLY_XLU_DISP = CwIceRelease_DrawShard(POLY_XLU_DISP, v);
                v += CW_ICE_SHARD_VERTICES;
            }
        }
    }
    for (int i = 0; i < fragments; ++i) {
        float wave = .5f + .5f * sinf(i * 9.17f + 1.f);
        float angle = rotation + .55f + (i & 1) * turn * .5f + .83f * sinf(i * 4.23f);
        CwIceRelease_Shard(v, angle, 3.48f + .68f * wave + .55f * travel,
                           (.30f + 1.19f * wave) * height + .40f * travel, .16f + .21f * wave, .055f + .065f * wave,
                           -.14f - .14f * travel, .06f, primary, environment, alpha * (.9f - .35f * travel));
        POLY_XLU_DISP = CwIceRelease_DrawShard(POLY_XLU_DISP, v);
        v += CW_ICE_SHARD_VERTICES;
    }
    gDPPipeSync(POLY_XLU_DISP++);
#ifdef CW_SPIN_HOST_MM
    Gfx_SetupDL25_Xlu(gfx);
#else
    Gfx_SetupDL_25Xlu(gfx);
#endif
    CLOSE_DISPS(gfx);
    return 1;
}
#endif
