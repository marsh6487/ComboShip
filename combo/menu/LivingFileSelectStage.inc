/* Native render-only file-select stage, included once in each C file chooser.
 * Both curated rooms use the real resource-manager display lists, including
 * active texture/model pack overrides. They do not instantiate a PlayState. */
#include "LivingFileSelectScene.h"
#include "fast/FieldSkyHost.h"
#include "fast/FieldSurfaceMaterial.h"
#include <math.h>
#include "../NeiSpringBlossoms.h"
#include "objects/gameplay_keep/gameplay_keep.h"

static LivingFileSelectSceneState sLivingStage;
#if LIVING_STAGE_MM
#define LFS_ALLOC(gfxCtx, size) GRAPH_ALLOC(gfxCtx, size)
#else
#define LFS_ALLOC(gfxCtx, size) Graph_Alloc(gfxCtx, size)
#endif
#if LIVING_STAGE_MM
#define LFS_ROOM "scenes/nonmq/Z2_TOWN/Z2_TOWN_room_00DL_"
static const char* const sLivingRoomOpa[] = {
    LFS_ROOM "012CF8", LFS_ROOM "012208", LFS_ROOM "012C28",
    LFS_ROOM "011460", LFS_ROOM "00F440", LFS_ROOM "00C3F0",
};
static const char* const sLivingRoomXlu[] = {
    LFS_ROOM "016E98", LFS_ROOM "017658", LFS_ROOM "016E38", LFS_ROOM "016A80", LFS_ROOM "015ED0",
};
static const Vec3f sLivingEye = { 1670.0f, 410.0f, -1350.0f };
static const Vec3f sLivingAt = { 325.0f, 300.0f, -425.0f };
#else
#define LFS_ROOM "scenes/shared/spot06_scene/spot06_room_0DL_"
static const char* const sLivingRoomOpa[] = {
    LFS_ROOM "003270", LFS_ROOM "001240", LFS_ROOM "009CA8", LFS_ROOM "006358",
    LFS_ROOM "006C80", LFS_ROOM "007DF8", LFS_ROOM "003EF8", LFS_ROOM "004AF0",
    LFS_ROOM "004EC8", LFS_ROOM "0059C0", LFS_ROOM "001628", LFS_ROOM "002040",
    LFS_ROOM "0098C8", LFS_ROOM "008ED0", LFS_ROOM "008858", LFS_ROOM "00A148", LFS_ROOM "009510",
};
static const char* const sLivingRoomXlu[] = {
    LFS_ROOM "00A550", "objects/object_spot06_objects/gLakeHyliaHighWaterDL",
};
static const Vec3f sLivingEye = { -450.0f, -665.0f, 8200.0f };
static const Vec3f sLivingAt = { -2420.0f, -815.0f, 3900.0f };
#endif
#undef LFS_ROOM

static Gfx* LivingStage_Load(const char* path) {
    if (!ResourceMgr_FileExists(path) && !(ResourceMgr_IsAltAssetsEnabled() && ResourceMgr_FileAltExists(path)))
        return NULL;
    return ResourceMgr_LoadGfxByName(path);
}

static void LivingStage_View(View* view, Vec3f* eye, Vec3f* at) {
    Vec3f up = { 0.0f, 1.0f, 0.0f };
#if LIVING_STAGE_MM
    View_SetPerspective(view, 45.0f, 10.0f, 16000.0f);
    View_LookAt(view, eye, at, &up);
    View_Apply(view, VIEW_ALL | VIEW_FORCE_VIEWING | VIEW_FORCE_VIEWPORT | VIEW_FORCE_PROJECTION_PERSPECTIVE);
#else
    func_800AA460(view, 45.0f, 10.0f, 16000.0f);
    func_800AA358(view, eye, at, &up);
    func_800AAA50(view, 0x7F);
#endif
}

// Use the already-mounted seasonal particle artwork, in a bounded local
// exterior volume. No gameplay particle actor, collision query, or global RNG.
static const ALIGN_ASSET(2) char sLivingLeaf[] = "__OTR__objects/nei_autumn/leaves/gold_tex";
static Vtx sLivingLeafQuad[] = {
    VTX(-160, -160, 0, 0, 1024, 255, 255, 255, 255),
    VTX(160, -160, 0, 1024, 1024, 255, 255, 255, 255),
    VTX(160, 160, 0, 1024, 0, 255, 255, 255, 255),
    VTX(-160, 160, 0, 0, 0, 255, 255, 255, 255),
};
static Gfx sLivingLeafGeometry[] = {
    gsSPVertex(sLivingLeafQuad, 4, 0),
    gsSP2Triangles(0, 1, 2, 0, 0, 2, 3, 0),
    gsSPEndDisplayList(),
};
static void LivingStage_DrawFalling(GraphicsContext* gfxCtx, const Vec3f* eye, float fx, float fz, float yaw) {
    const unsigned season = sLivingStage.season;
    if (season != 0 && season != 2 && season != 3)
        return;
    if (season == 0 && (!ResourceMgr_FileExists(sSpringBlossomTexture) ||
                        !ResourceMgr_FileExists(sSpringPetalTexture)))
        return;
    if (season == 2 && !ResourceMgr_FileExists(sLivingLeaf))
        return;
    Gfx* snow = season == 3 ? LivingStage_Load(gEffDustDL) : NULL;
#if LIVING_STAGE_MM
    const char* snowTexture = gEffDust5Tex;
#else
    const char* snowTexture = gDust5Tex;
#endif
    if (season == 3 && (!snow || !ResourceMgr_FileExists(snowTexture)))
        return;
    const unsigned count = season == 3 ? 28 : 14;
    Mtx* matrices = LFS_ALLOC(gfxCtx, count * sizeof(Mtx));
    if (!matrices)
        return;
    OPEN_DISPS(gfxCtx);
    POLY_OPA_DISP = Gfx_SetupDL(POLY_OPA_DISP, 25);
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCycleType(POLY_OPA_DISP++, G_CYC_1CYCLE);
    gDPSetRenderMode(POLY_OPA_DISP++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
    gSPClearGeometryMode(POLY_OPA_DISP++, G_LIGHTING | G_CULL_BOTH | G_FOG);
    gSPSetGeometryMode(POLY_OPA_DISP++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);
    gDPSetTextureLUT(POLY_OPA_DISP++, G_TT_NONE);
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gSPTexture(POLY_OPA_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    if (season == 3) {
        gSPSegment(POLY_OPA_DISP++, 0x08, snowTexture);
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 237, 246, 255, 175);
        gDPSetEnvColor(POLY_OPA_DISP++, 255, 255, 255, 175);
    } else if (season == 2) {
        gDPLoadTextureBlock(POLY_OPA_DISP++, sLivingLeaf, G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32, 0,
                            G_TX_CLAMP, G_TX_CLAMP, 5, 5, G_TX_NOLOD, G_TX_NOLOD);
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 190);
    }
    for (unsigned i = 0; i < count; ++i) {
        uint32_t seed = (i + 1) * 2654435761u;
        const float depth = 100.0f + ((seed >> 11) & 511);
        const float flutter = sinf(sLivingStage.frame * 0.035f + i * 2.7f);
        const float sideways = (float)((int)(seed & 511) - 255) * depth / 450.0f + flutter * 23.0f;
        const float altitude = (float)((i * 197 + 1400 - (sLivingStage.frame * (season == 3 ? 3u : 2u)) % 1400) %
                                       1400) / 1400.0f * depth * 0.9f - depth * 0.45f;
        float scale = season == 3 ? 0.018f + depth * 0.000035f : 0.018f + depth * 0.00006f;
        Matrix_Push();
        Matrix_Translate(eye->x + fx * depth - fz * sideways, eye->y + altitude,
                         eye->z + fz * depth + fx * sideways, MTXMODE_NEW);
#if LIVING_STAGE_MM
        Matrix_RotateYF(yaw, MTXMODE_APPLY);
#else
        Matrix_RotateY(yaw, MTXMODE_APPLY);
#endif
        Matrix_Scale(scale, scale, scale, MTXMODE_APPLY);
        MtxF m;
        Matrix_Get(&m);
        Matrix_MtxFToMtx(&m, matrices + i);
        Matrix_Pop();
        if (season == 0) {
            POLY_OPA_DISP = NeiSpringBlossoms_SetMaterial(POLY_OPA_DISP, i);
            const u8* color = NeiSpringBlossoms_Color(i);
            gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, color[0], color[1], color[2], 190);
        }
        gSPMatrix(POLY_OPA_DISP++, matrices + i, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
        gSPDisplayList(POLY_OPA_DISP++, season == 3 ? snow : season == 2 ? sLivingLeafGeometry
                                                                         : NeiSpringBlossoms_Geometry(i));
    }
    CLOSE_DISPS(gfxCtx);
}

static void LivingStage_DrawLabels(GraphicsContext* gfxCtx) {
    static const char* const names[] = { "Spring", "Summer", "Autumn", "Winter" };
    GfxPrint printer;
    OPEN_DISPS(gfxCtx);
    GfxPrint_Init(&printer);
    GfxPrint_Open(&printer, POLY_OPA_DISP);
    GfxPrint_SetColor(&printer, 245, 232, 198, 255);
    GfxPrint_SetPosPx(&printer, 220, 10);
    if (sLivingStage.season < 4)
        GfxPrint_Printf(&printer, "%s", names[sLivingStage.season]);
    GfxPrint_SetPosPx(&printer, 220, 21);
    GfxPrint_Printf(&printer, "%s", LivingFileSelect_IsDay(sLivingStage.time) ? "Day" : "Night");
    POLY_OPA_DISP = GfxPrint_Close(&printer);
    GfxPrint_Destroy(&printer);
    CLOSE_DISPS(gfxCtx);
}

// Preflight all room lists. If the required archive is absent, leave the
// native skybox intact rather than showing a broken/partially loaded scene.
static void LivingStage_Draw(GameState* state, View* original, void* staticSegment, void* parameterSegment,
                             void* titleSegment, int slot, unsigned season, uint16_t time, int stickX) {
    LivingFileSelectScene_Update(&sLivingStage, state->frames, slot, season, time, stickX,
                                 CVarGetInteger("gEnhancements.FileSelect.TimeFlow", 1));
    GraphicsContext* gfxCtx = state->gfxCtx;
    // Preserve enough frame-arena room for the stage and remaining native UI.
    if ((uintptr_t)gfxCtx->polyOpa.d <= (uintptr_t)gfxCtx->polyOpa.p ||
        (uintptr_t)gfxCtx->polyOpa.d - (uintptr_t)gfxCtx->polyOpa.p < 32768u)
        return;
    Gfx* opa[ARRAY_COUNT(sLivingRoomOpa)];
    Gfx* xlu[ARRAY_COUNT(sLivingRoomXlu)];
    for (unsigned i = 0; i < ARRAY_COUNT(opa); ++i) {
        opa[i] = LivingStage_Load(sLivingRoomOpa[i]);
        if (!opa[i])
            return;
    }
    for (unsigned i = 0; i < ARRAY_COUNT(xlu); ++i) {
        xlu[i] = LivingStage_Load(sLivingRoomXlu[i]);
        if (!xlu[i])
            return;
    }

    // Copy the file chooser's View; its projection/viewport and native menu
    // segments are restored independently after the render-only stage.
    View stage = *original;
    Vec3f eye = sLivingEye, at = sLivingAt;
    LivingStage_View(&stage, &eye, &at);
    Mtx* matrices = LFS_ALLOC(gfxCtx, 3 * sizeof(Mtx));
    if (!matrices)
        return;
    guMtxIdent(matrices);
    MtxF billboard;
    Matrix_MtxToMtxF(&stage.viewing, &billboard);
    billboard.mf[3][0] = billboard.mf[3][1] = billboard.mf[3][2] =
        billboard.mf[0][3] = billboard.mf[1][3] = billboard.mf[2][3] = 0.0f;
    Matrix_Transpose(&billboard);
    Matrix_MtxFToMtx(&billboard, matrices + 1);
    Matrix_Push();
    float yaw = atan2f(eye.x - at.x, eye.z - at.z);
#if LIVING_STAGE_MM
    Matrix_RotateYF(yaw, MTXMODE_NEW);
#else
    Matrix_RotateY(yaw, MTXMODE_NEW);
#endif
    Matrix_Get(&billboard);
    Matrix_MtxFToMtx(&billboard, matrices + 2);
    Matrix_Pop();
    unsigned storm = LivingFileSelectScene_Storm(&sLivingStage);
    const unsigned visualSeason = season < 4 ? season : 0;
    const int day = LivingFileSelect_IsDay(sLivingStage.time);

    OPEN_DISPS(gfxCtx);
    // Use the same native dynamic atmosphere backend as the game.
    gSPFieldGrass(POLY_OPA_DISP++, FIELD_SKY_DRAW, FieldSkyHost_Flags(storm, visualSeason, LIVING_STAGE_MM, 0),
                  sLivingStage.frame);
    uint32_t moonColor = 0xCCE6FFu;
#if !LIVING_STAGE_MM
    if (CVarGetInteger(CVAR_COSMETIC("World.Moon.Changed"), 0)) {
        Color_RGB8 moon = CVarGetColor24(CVAR_COSMETIC("World.Moon.Value"), (Color_RGB8){ 204, 230, 255 });
        moonColor = ((uint32_t)moon.r << 16) | ((uint32_t)moon.g << 8) | moon.b;
    }
#endif
    gSPFieldGrass(POLY_OPA_DISP++, FIELD_SKY_COLOR, sLivingStage.time, moonColor);
    POLY_OPA_DISP = Gfx_SetupDL(POLY_OPA_DISP, 25);
    gSPMatrix(POLY_OPA_DISP++, matrices, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPSegment(POLY_OPA_DISP++, 0x01, matrices + 1);
    gSPSegment(POLY_OPA_DISP++, 0x08, Gfx_TwoTexScroll(gfxCtx, 0, -state->frames, state->frames, 32, 32,
                                                      1, state->frames, state->frames, 32, 32));
    gSPSegment(POLY_OPA_DISP++, 0x09, Gfx_TwoTexScroll(gfxCtx, 0, -state->frames, state->frames * 6, 32, 32,
                                                      1, state->frames, state->frames * 6, 32, 32));
    gDPSetFogColor(POLY_OPA_DISP++, day ? 165 : 32, day ? 190 : 44, day ? 205 : 76, 255);
    gSPFogPosition(POLY_OPA_DISP++, 970, 1000);
    gDPSetEnvColor(POLY_OPA_DISP++, day ? 255 : 125, day ? 255 : 151, day ? 255 : 205, 128);
    // Keep all stage geometry in the opaque command buffer so the subsequent
    // file-select cards are always composed last, including the water pass.
    for (unsigned i = 0; i < ARRAY_COUNT(opa); ++i)
        gSPDisplayList(POLY_OPA_DISP++, opa[i]);
    POLY_OPA_DISP = Gfx_SetupDL(POLY_OPA_DISP, 25);
    gSPMatrix(POLY_OPA_DISP++, matrices, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    for (unsigned i = 0; i < ARRAY_COUNT(xlu); ++i) {
#if !LIVING_STAGE_MM
        if (i == ARRAY_COUNT(xlu) - 1) {
            // Native lake water actor's raised-world translation; its own
            // material consumes the animated segment 08/09 scroll lists.
            Matrix_Push();
            Matrix_Translate(0.0f, -1313.0f, 0.0f, MTXMODE_NEW);
            MtxF waterModel;
            Matrix_Get(&waterModel);
            Mtx* water = LFS_ALLOC(gfxCtx, sizeof(Mtx));
            Matrix_MtxFToMtx(&waterModel, water);
            Matrix_Pop();
            gSPMatrix(POLY_OPA_DISP++, water, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gDPSetEnvColor(POLY_OPA_DISP++, 255, 255, 255, 128);
        }
#endif
        gSPDisplayList(POLY_OPA_DISP++, xlu[i]);
    }
    // Native R13 rain backend. This is a render-only exterior, so there are no
    // gameplay collision raycasts or mutable weather state in the title menu.
    if (season != 3 && storm > 0 && CVarGetInteger(FIELD_DYNAMIC_RAIN_CVAR, 1)) {
        gSPFieldGrass(POLY_OPA_DISP++, FIELD_DYNAMIC_RAIN_BEGIN, storm, sLivingStage.frame);
        for (int x = -3; x <= 3; ++x) {
            for (int z = -3; z <= 3; ++z) {
                int16_t px = (int16_t)(eye.x + x * 90);
                int16_t pz = (int16_t)(eye.z + z * 90);
                gSPFieldGrass(POLY_OPA_DISP++, FIELD_DYNAMIC_RAIN_COLUMN, (uint16_t)(int16_t)(eye.y - 180),
                              ((uint32_t)(uint16_t)px << 16) | (uint16_t)pz);
            }
        }
        gSPFieldGrass(POLY_OPA_DISP++, FIELD_DYNAMIC_RAIN_DRAW, 0, 0x0015u);
    }
    CLOSE_DISPS(gfxCtx);

    // The actual idle's model origin is placed just in front of the camera,
    // screen-right. World matrix, native skeletal pose and right-stick yaw
    // are separate. No active save, equipment or actor transform is changed.
    const float dx = at.x - eye.x, dz = at.z - eye.z;
    const float length = sqrtf(dx * dx + dz * dz);
    const float fx = dx / length, fz = dz / length;
    Matrix_Push();
    Matrix_Translate(eye.x + fx * 176.0f - fz * 66.0f, eye.y - 45.0f,
                     eye.z + fz * 176.0f + fx * 66.0f, MTXMODE_NEW);
#if LIVING_STAGE_MM
    Matrix_RotateYF(yaw, MTXMODE_APPLY);
#else
    Matrix_RotateY(yaw, MTXMODE_APPLY);
#endif
    Matrix_Scale(0.012f, 0.012f, 0.012f, MTXMODE_APPLY);
    OPEN_DISPS(gfxCtx);
    POLY_OPA_DISP = Gfx_SetupDL(POLY_OPA_DISP, 25);
    // Frame-owned native light block; scene and face never inherit a UI light.
    Lights1* lighting = LFS_ALLOC(gfxCtx, sizeof(Lights1));
    if (lighting) {
        Lights1 light = gdSPDefLights1(110, 115, 136, 230, 225, 209, 50, 85, 65);
        *lighting = light;
        gSPSetLights1(POLY_OPA_DISP++, (*lighting));
        gSPClearGeometryMode(POLY_OPA_DISP++, G_FOG);
        gSPSetGeometryMode(POLY_OPA_DISP++, G_LIGHTING);
    }
    CLOSE_DISPS(gfxCtx);
    LivingFileSelectPlayer_Draw(gfxCtx, visualSeason, &sLivingStage.player);
    Matrix_Pop();
    LivingStage_DrawFalling(gfxCtx, &eye, fx, fz, yaw);
    OPEN_DISPS(gfxCtx);
    gDPPipeSync(POLY_OPA_DISP++);
    gSPSegment(POLY_OPA_DISP++, 0x01, staticSegment);
    gSPSegment(POLY_OPA_DISP++, 0x02, parameterSegment);
#if LIVING_STAGE_MM
    gSPSegment(POLY_OPA_DISP++, 0x06, titleSegment);
#endif
    gSPSegment(POLY_OPA_DISP++, 0x08, NULL);
    gSPSegment(POLY_OPA_DISP++, 0x09, NULL);
    gSPSegment(POLY_OPA_DISP++, 0x0D, NULL);
    gSPClearGeometryMode(POLY_OPA_DISP++, G_LIGHTING | G_FOG | G_ZBUFFER);
    gDPSetTextureLUT(POLY_OPA_DISP++, G_TT_NONE);
    CLOSE_DISPS(gfxCtx);
    // The UI uses its native view/texture setup after this point.
    LivingStage_DrawLabels(gfxCtx);
}

#undef LFS_ALLOC
