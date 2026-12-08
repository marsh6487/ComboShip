#include "BanjoMask.h"

#include <libultraship/bridge/consolevariablebridge.h>

#include "banjo_rom.h"
#include "combo/gameplay/CrossoverAssetPath.h"
#include "combo/gameplay/CrossoverMeshInterpolation.h"

#include "BanjoRender.inc"
#include "BanjoMaskGiMesh.inc"
#include "BanjoHdDraw.inc"

// Asset and appendage IDs used by Skijer's ROM-backed Banjo Mask (2Ship Unbound
// ef49674e).
enum {
    BANJO_WALK = 0x03,
    BANJO_JUMP = 0x08,
    BANJO_RUN = 0x0C,
    BANJO_SWIM = 0x39,
    BANJO_TREAD_WATER = 0x57,
    BANJO_IDLE = 0x6F,
    BANJO_FALL = 0xB0,
    BANJO_PLAYER_MODEL = 0x34E,
};

static const uint16_t sBanjoClipIds[POSE_TROT] = {
    BANJO_IDLE, BANJO_WALK, BANJO_RUN, BANJO_JUMP, BANJO_FALL, BANJO_SWIM, BANJO_TREAD_WATER,
};

typedef struct {
    const PlayState* scene;
    uint32_t lastFrame;
    uint32_t ticks;
    BanjoPose pose;
    float cursor;
    uint64_t geometryKey;
    BkMesh mesh;
} BanjoAnimationState;

static BkModel sBanjoModel;
static BkAnimation sBanjoClips[POSE_TROT];
static BkBoneChannels sBanjoChannels[BK_BONE_MAX];
static BkMatrix sBanjoBones[BK_BONE_MAX + 1];
static BanjoAnimationState sBanjoPlayer;
static BkMesh sBanjoMaskGi;

static bool BanjoMask_PrepareRom(void) {
    if (sBanjoModel.data != NULL) {
        return true;
    }
    if (BanjoRom_Get() == NULL) {
        const char* explicitPath = CVarGetString("gBanjoRomPath", "");
        if (explicitPath != NULL && explicitPath[0] != '\0') {
            if (!BanjoRom_Load(explicitPath)) {
                return false;
            }
        } else {
            const char* const romNames[] = { "banjo.z64", "banjo.v64", "banjo.n64", "Banjo-Kazooie (USA).z64",
                                             "Banjo-Kazooie (USA) (Rev 1).z64" };
            for (size_t i = 0; i < ARRAY_COUNT(romNames) && BanjoRom_Get() == NULL; i++) {
                const char* path = Nei_FindCrossoverAsset(romNames[i]);
                if (path != NULL) {
                    BanjoRom_Load(path);
                }
            }
        }
    }
    if (BanjoRom_Get() == NULL || !BkModel_Load(&sBanjoModel, BANJO_PLAYER_MODEL)) {
        return false;
    }
    if (sBanjoModel.boneCount > BK_BONE_MAX || !BkAnimation_Load(&sBanjoClips[POSE_IDLE], BANJO_IDLE)) {
        BkModel_Free(&sBanjoModel);
        return false;
    }
    return true;
}

bool BanjoMask_Prepare(void) {
    return BanjoHdPrepare() || BanjoMask_PrepareRom();
}

static BanjoPose SelectBanjoPose(Player* player) {
    const float speed = fabsf(BANJO_PLAYER_SPEED(player));
    if (player->stateFlags1 & BANJO_SWIMMING_FLAG) {
        return speed > 0.15f ? POSE_SWIM : POSE_TREAD;
    }
    if (!(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND)) {
        return player->actor.velocity.y > 0.0f ? POSE_JUMP : POSE_FALL;
    }
    if (speed >= 4.0f) {
        return POSE_RUN;
    }
    return speed > 0.15f ? POSE_WALK : POSE_IDLE;
}

static const BkMesh* BuildBanjoPose(PlayState* play, BanjoAnimationState* state, BanjoPose pose, float speed) {
    const uint32_t frame = play->gameplayFrames;
    if (state->scene == play && state->lastFrame == frame && state->pose == pose && state->mesh.triangleCount) {
        return &state->mesh;
    }

    BkAnimation* clip = &sBanjoClips[pose];
    if (clip->data == NULL && !BkAnimation_Load(clip, sBanjoClipIds[pose])) {
        clip = &sBanjoClips[POSE_IDLE];
    }

    const bool continuous = state->scene == play && (uint32_t)(frame - state->lastFrame) == 1;
    const bool extendsPose = continuous && state->pose == pose;
    const float span = (float)(clip->lastFrame - clip->firstFrame);
    const float ticksPerFrame = fmaxf((float)R_UPDATE_RATE, 1.0f) * 0.5f;
    float step = ticksPerFrame;
    if (pose == POSE_WALK || pose == POSE_RUN) {
        step = speed * (pose == POSE_WALK ? 3.0f : 1.5f);
    }

    state->scene = play;
    state->lastFrame = frame;
    state->pose = pose;
    state->ticks = continuous ? state->ticks + 1 : 0;
    const float cursor = extendsPose ? state->cursor + step : 0.0f;
    state->cursor = span <= 0.0f ? 0.0f : (pose == POSE_JUMP ? fminf(cursor, span) : fmodf(cursor, span));

    int16_t selectors[BK_SELECTOR_COUNT] = { 0 };
    const bool eyesClosed = state->ticks % 80 >= 76;
    const bool showKazooie = pose == POSE_IDLE;
    const int16_t eyes = eyesClosed ? 8 : 1;
    // ROM geometry selectors may swap triangles while preserving vertex count.
    state->geometryKey = (showKazooie << 1) | eyesClosed;
    const uint8_t upperKazooie[] = { 0x01, 0x09, 0x0C, 0x0F };
    for (size_t i = 0; i < ARRAY_COUNT(upperKazooie); ++i) {
        selectors[upperKazooie[i]] = showKazooie;
    }
    for (size_t i = 0x12; i <= 0x19; ++i) {
        selectors[i] = 1;
    }
    for (size_t i = 0x22; i <= 0x29; ++i) {
        selectors[i] = 1;
    }
    for (size_t i = 0x1A; i <= 0x21; ++i) {
        selectors[i] = eyes;
    }

    BkAnimation_Sample(clip, clip->firstFrame + state->cursor, sBanjoChannels);
    BkModel_ComputeBoneMatrices(&sBanjoModel, sBanjoChannels, sBanjoBones);
    BkMesh_Build(&state->mesh, &sBanjoModel, sBanjoBones, selectors);
    return &state->mesh;
}

static void UpdateBanjoBodyParts(Player* player, Vec3f origin, float scale) {
    static const float heights[] = {
        0.5f, 0.4f, 0.2f, 0.0f, 0.4f, 0.2f, 0.0f, 0.85f, 0.95f, 0.75f, 0.7f, 0.6f, 0.5f, 0.7f, 0.6f, 0.5f, 0.5f, 0.65f,
    };
    _Static_assert(ARRAY_COUNT(heights) == PLAYER_BODYPART_MAX, "one height per native body part");
    const float height = 49.0f * scale / 0.4f;
    for (size_t i = 0; i < ARRAY_COUNT(heights); ++i) {
        player->bodyPartsPos[i] = (Vec3f){ origin.x, origin.y + height * heights[i], origin.z };
    }
    const float x = Math_CosS(player->actor.shape.rot.y) * 6.0f;
    const float z = Math_SinS(player->actor.shape.rot.y) * 6.0f;
    player->actor.shape.feetPos[0] = (Vec3f){ origin.x + x, origin.y, origin.z - z };
    player->actor.shape.feetPos[1] = (Vec3f){ origin.x - x, origin.y, origin.z + z };
    player->actor.focus.pos = player->bodyPartsPos[PLAYER_BODYPART_HEAD];
}

static bool PrepareRomFromDraw(void) {
    static bool attempted = false;
    if (sBanjoModel.data != NULL) {
        return true;
    }
    if (attempted) {
        return false;
    }
    attempted = true;
    return BanjoMask_PrepareRom();
}

bool BanjoMask_DrawPlayer(PlayState* play, Player* player) {
    if (player != GET_PLAYER(play) || !CVarGetInteger(BANJO_MODE_CVAR, 0) || !BANJO_MASK_OWNED() ||
        !BANJO_CAN_USE_BODY(player)) {
        return false;
    }

    const float speed = fabsf(BANJO_PLAYER_SPEED(player));
    if (!isfinite(speed)) {
        return false;
    }
    const BanjoPose original = SelectBanjoPose(player);
    const BanjoPlacement placement = {
        player->actor.world.pos, { 0.0f, player->actor.shape.rot.y * (180.0f / 32768.0f), 0.0f }, 0.4f,
    };
    if (BanjoHdDrawPlayer(play, player, original, speed, &placement)) {
        UpdateBanjoBodyParts(player, placement.position, placement.scale);
        return true;
    }
    if (!PrepareRomFromDraw()) {
        return false;
    }
    const BkMesh* mesh = BuildBanjoPose(play, &sBanjoPlayer, original, speed);
    if (!mesh->triangleCount) {
        return false;
    }
    const Vtx* vertices = BanjoRender_DrawMesh(play, mesh, &sBanjoModel, &placement);
    if (vertices == NULL) {
        return false;
    }
    const CrossoverMeshPose pose = {
        player, play->state.frames, BANJO_SCENE_ID(play), play->roomCtx.curRoom.num,
        { placement.position.x, placement.position.y, placement.position.z }, sBanjoPlayer.geometryKey,
    };
    FrameInterpolation_RecordCrossoverMesh(CROSSOVER_MESH_BANJO, &pose, vertices, 3u * mesh->triangleCount);
    UpdateBanjoBodyParts(player, placement.position, placement.scale);
    return true;
}

uint8_t ResourceMgr_FileExists(const char* filePath);
uint8_t ResourceMgr_FileAltExists(const char* filePath);
bool ResourceMgr_IsAltAssetsEnabled(void);
int ResourceMgr_IsGiModelAvailableForGame(const char* game, const char* path);

#define BANJO_GI_ASSET "objects/object_gi_banjo_mask/gGiBanjoMaskDL"
static const char sBanjoGiAsset[] = "__OTR__" BANJO_GI_ASSET;
#ifdef COMBO_BUILD
static const char sBanjoGiDrawPath[] = "__OTR__@" BANJO_RESOURCE_OWNER ":" BANJO_GI_ASSET;
#else
static const char sBanjoGiDrawPath[] = "__OTR__" BANJO_GI_ASSET;
#endif

static bool DrawBanjoGiArchive(PlayState* play) {
    if (!ResourceMgr_FileExists(sBanjoGiAsset) &&
        !(ResourceMgr_IsAltAssetsEnabled() && ResourceMgr_FileAltExists(sBanjoGiAsset))) {
        return false;
    }
    if (!ResourceMgr_IsGiModelAvailableForGame(BANJO_RESOURCE_OWNER, sBanjoGiAsset)) {
        return false;
    }

    GraphicsContext* gfx = play->state.gfxCtx;
    const uintptr_t begin = (uintptr_t)gfx->polyOpa.p;
    const uintptr_t end = (uintptr_t)gfx->polyOpa.d;
    if (begin >= end || end - begin < ALIGN16(sizeof(Mtx)) + 8 * sizeof(Gfx)) {
        return true; // Avoid offering the exhausted arena to the fallback.
    }

    OPEN_DISPS(gfx);
    BANJO_SETUP_OPA(gfx);
    gSPGrayscale(POLY_OPA_DISP++, false);
    Matrix_Push();
    const float unit = 1.0f / 32.0f; // Archive vertices store centered GI units at 32 steps per unit.
    Matrix_Scale(unit, unit, unit, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, BANJO_FINALIZE_MATRIX(gfx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    Matrix_Pop();
    // Defer the whole model to the receiving host, including its hashed texture and vertex children.
    gDma1p(POLY_OPA_DISP++, G_DL_OTR_FILEPATH, sBanjoGiDrawPath, 0, G_DL_PUSH);
    BANJO_SETUP_OPA(gfx);
    CLOSE_DISPS(gfx);
    return true;
}

bool BanjoMask_DrawGetItem(PlayState* play) {
    if (!play || !play->state.gfxCtx) {
        return false;
    }
    if (DrawBanjoGiArchive(play)) {
        return true;
    }
    if (!PrepareRomFromDraw()) {
        return false;
    }
    if (!sBanjoMaskGi.triangleCount) {
        static bool attempted = false;
        if (attempted) {
            return false;
        }
        attempted = true;
        if (!BanjoMask_BuildGiMesh(&sBanjoMaskGi, &sBanjoModel)) {
            return false;
        }
    }
    return BanjoRender_DrawMeshHere(play, &sBanjoMaskGi, &sBanjoModel, 1.0f);
}
