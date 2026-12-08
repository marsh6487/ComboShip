#include <stdlib.h>

#include "BanjoHdMotion.h"

enum { BANJO_HD_SEGMENT = 0x0E };

#ifdef COMBO_BUILD
#define BANJO_HD_DL(name) "__OTR__@" BANJO_RESOURCE_OWNER ":" BANJO_HD_ARCHIVE_ROOT name
#else
#define BANJO_HD_DL(name) "__OTR__" BANJO_HD_ARCHIVE_ROOT name
#endif

static const char* const sHdBakedClips[POSE_COUNT] = {
    BANJO_HD_ARCHIVE_ROOT "idle.bin", BANJO_HD_ARCHIVE_ROOT "walk.bin", BANJO_HD_ARCHIVE_ROOT "run.bin",
    BANJO_HD_ARCHIVE_ROOT "jump.bin", BANJO_HD_ARCHIVE_ROOT "fall.bin", BANJO_HD_ARCHIVE_ROOT "swim.bin",
    BANJO_HD_ARCHIVE_ROOT "tread.bin", BANJO_HD_ARCHIVE_ROOT "trot.bin",
};

static const char* const sHdBanjoEyelids[] = {
    BANJO_HD_DL("banjo_eye0"), BANJO_HD_DL("banjo_eye1"), BANJO_HD_DL("banjo_eye2"), BANJO_HD_DL("banjo_eye3"),
};

static const char* const sHdKazooieEyelids[] = {
    BANJO_HD_DL("kazooie_eye0"), BANJO_HD_DL("kazooie_eye1"), BANJO_HD_DL("kazooie_eye2"), BANJO_HD_DL("kazooie_eye3"),
};

typedef struct {
    const PlayState* play;
    const Player* player;
    int32_t scene;
    int32_t room;
    uint32_t gameplayFrame;
    uint32_t blinkTicks;
    float phase;
    BanjoPose pose;
} BanjoHdPlayback;

typedef struct {
    Vtx* vertices;
    uint32_t capacity;
} BanjoHdDrawBuffer;

static uint64_t sHdGeneration;
static BanjoHdMesh sHdMesh;
static BanjoHdClip sHdClips[POSE_COUNT];
static bool sHdClipChecked[POSE_COUNT];
static BanjoHdPlayback sHdPlayback;
// Use independent graphics-pool slots. A high-poly pose must not allocate its
// vertices out of the room's opaque display-list arena.
static BanjoHdDrawBuffer sHdDrawBuffers[3];

static bool BanjoHdReady(void) {
    const uint64_t generation = BanjoHdArchive_Generation(BANJO_RESOURCE_OWNER);
    if (generation != sHdGeneration) {
        sHdGeneration = generation;
        sHdMesh = (BanjoHdMesh){ 0 };
        memset(sHdClips, 0, sizeof(sHdClips));
        memset(sHdClipChecked, 0, sizeof(sHdClipChecked));
        sHdPlayback.play = NULL;
        if (generation != 0) {
            size_t size = 0;
            const uint8_t* bytes = BanjoHdArchive_Load(BANJO_RESOURCE_OWNER, BANJO_HD_ARCHIVE_ROOT "mesh.bin", &size);
            BanjoHdReadMesh(&sHdMesh, bytes, size);
        }
    }
    return sHdMesh.count != 0;
}

static const BanjoHdClip* BanjoHdLoadClip(BanjoPose pose) {
    BanjoHdClip* clip = &sHdClips[pose];
    if (!sHdClipChecked[pose]) {
        sHdClipChecked[pose] = true;
        size_t size = 0;
        const uint8_t* bytes = BanjoHdArchive_Load(BANJO_RESOURCE_OWNER, sHdBakedClips[pose], &size);
        BanjoHdReadClip(clip, bytes, size, sHdMesh.count);
    }
    return clip->samples != NULL ? clip : NULL;
}

static bool BanjoHdPrepare(void) {
    if (!BanjoHdReady() || !BanjoHdLoadClip(POSE_IDLE)) {
        return false;
    }
    // Decode the main locomotion packets when the player equips the form.
    // Air and water poses are opened only if those states are used.
    BanjoHdLoadClip(POSE_WALK);
    BanjoHdLoadClip(POSE_RUN);
    BanjoHdLoadClip(POSE_TROT);
    return true;
}

static void BanjoHdUpdatePlayback(const PlayState* play, const Player* player, BanjoPose pose, float speed) {
    BanjoHdPlayback* motion = &sHdPlayback;
    const uint32_t frame = play->gameplayFrames;
    const int32_t scene = BANJO_SCENE_ID(play);
    const int32_t room = play->roomCtx.curRoom.num;
    const bool sameRoom = motion->play == play && motion->player == player && motion->scene == scene && motion->room == room;
    if (sameRoom && motion->gameplayFrame == frame && motion->pose == pose) {
        return;
    }
    const bool continuous = sameRoom && frame - motion->gameplayFrame == 1;
    const uint32_t units = R_UPDATE_RATE > 0 ? (uint32_t)R_UPDATE_RATE : 1u;
    // Start Talon Trot on an actual foot contact. Clip boundaries do not
    // interpolate different body poses into each other.
    const float start = pose == POSE_TROT ? .2781f : 0.0f;
    const float phase = continuous && motion->pose == pose ? BanjoHdAdvance(pose, motion->phase, speed, units) : start;
    const uint32_t blinkTicks = continuous ? motion->blinkTicks + units : 0;
    *motion = (BanjoHdPlayback){ play, player, scene, room, frame, blinkTicks, phase, pose };
}

static Vtx* BanjoHdFillVertices(const PlayState* play, const BanjoHdClip* clip) {
    static const float sceneTintStrength = .25f;
    const size_t index = play->state.gfxCtx->gfxPoolIdx % (sizeof(sHdDrawBuffers) / sizeof(sHdDrawBuffers[0]));
    BanjoHdDrawBuffer* buffer = &sHdDrawBuffers[index];
    if (buffer->capacity < sHdMesh.count) {
        Vtx* vertices = (Vtx*)realloc(buffer->vertices, (size_t)sHdMesh.count * sizeof(Vtx));
        if (vertices == NULL) {
            return NULL;
        }
        buffer->vertices = vertices;
        buffer->capacity = sHdMesh.count;
    }

    uint8_t sceneTint[3];
    float colorScale[3];
    ComputeTint(play, sceneTint);
    for (int channel = 0; channel < 3; ++channel) {
        colorScale[channel] = 1.0f + (sceneTint[channel] / 255.0f - 1.0f) * sceneTintStrength;
    }

    const BanjoHdSample sample = BanjoHdSampleClip(clip, sHdMesh.count, sHdPlayback.phase);
    const uint8_t* a = sample.a;
    const uint8_t* b = sample.b;
    const uint8_t* uv = sHdMesh.uvs;
    for (uint32_t i = 0; i < sHdMesh.count; ++i, a += BANJO_HD_VERTEX_BYTES, b += BANJO_HD_VERTEX_BYTES, uv += BANJO_HD_UV_BYTES) {
        Vtx* vertex = &buffer->vertices[i];
        for (int axis = 0; axis < 3; ++axis) {
            const int16_t first = BanjoHdS16(a + axis * 2);
            const int16_t second = BanjoHdS16(b + axis * 2);
            vertex->v.ob[axis] = (int16_t)lroundf(first + (second - first) * sample.blend);
            const float color = a[6 + axis] + (b[6 + axis] - a[6 + axis]) * sample.blend;
            vertex->v.cn[axis] = (uint8_t)lroundf(color * colorScale[axis]);
        }
        vertex->v.flag = 0;
        vertex->v.tc[0] = BanjoHdS16(uv);
        vertex->v.tc[1] = BanjoHdS16(uv + 2);
        vertex->v.cn[3] = (uint8_t)lroundf(a[9] + (b[9] - a[9]) * sample.blend);
    }
    return buffer->vertices;
}

static bool BanjoHdDrawPlayer(PlayState* play, Player* player, BanjoPose original, float speed,
                              const BanjoPlacement* placement) {
    static const float stageToGame = 30.0f;
    static const char body[] = BANJO_HD_DL("body");
    static const char legs[] = BANJO_HD_DL("legs");
    if (!BanjoHdReady() || !isfinite(speed)) {
        return false;
    }
    BanjoPose pose = BanjoHdSelectPose(original, CHECK_BTN_ALL(play->state.input[0].cur.button, BTN_L));
    const BanjoHdClip* clip = BanjoHdLoadClip(pose);
    if (clip == NULL && pose == POSE_TROT) {
        pose = original;
        clip = BanjoHdLoadClip(pose);
    }
    GraphicsContext* gfx = play->state.gfxCtx;
    const uintptr_t begin = (uintptr_t)gfx->polyOpa.p;
    const uintptr_t end = (uintptr_t)gfx->polyOpa.d;
    if (clip == NULL || begin >= end || end - begin < ALIGN16(sizeof(Mtx)) + 48 * sizeof(Gfx)) {
        return false;
    }

    BanjoHdUpdatePlayback(play, player, pose, speed);
    const Vtx* vertices = BanjoHdFillVertices(play, clip);
    if (vertices == NULL) {
        return false;
    }
    const uint8_t banjoLid = BanjoHdBlink(pose, sHdPlayback.blinkTicks, false);
    const uint8_t kazooieLid = BanjoHdBlink(pose, sHdPlayback.blinkTicks, true);
    BanjoPlacement fitted = *placement;
    fitted.scale = stageToGame * MODEL_PRECISION / BANJO_HD_POSITION_PRECISION;
    MtxF model;
    MakeModelMatrix(&fitted, &model);

    OPEN_DISPS(gfx);
    BANJO_SETUP_OPA(gfx);
    gSPGrayscale(POLY_OPA_DISP++, false);
    SetupDraw(play, &POLY_OPA_DISP, &model);
    __gSPSegment(POLY_OPA_DISP++, BANJO_HD_SEGMENT, (uintptr_t)vertices);
    gDma1p(POLY_OPA_DISP++, G_DL_OTR_FILEPATH, body, 0, G_DL_PUSH);
    if (pose == POSE_TROT) {
        gDma1p(POLY_OPA_DISP++, G_DL_OTR_FILEPATH, legs, 0, G_DL_PUSH);
    }
    gDma1p(POLY_OPA_DISP++, G_DL_OTR_FILEPATH, sHdBanjoEyelids[banjoLid], 0, G_DL_PUSH);
    gDma1p(POLY_OPA_DISP++, G_DL_OTR_FILEPATH, sHdKazooieEyelids[kazooieLid], 0, G_DL_PUSH);
    __gSPSegment(POLY_OPA_DISP++, BANJO_HD_SEGMENT, gSegments[BANJO_HD_SEGMENT]);
    BANJO_SETUP_OPA(gfx);
    CLOSE_DISPS(gfx);

    // Every packed buffer also contains the hidden eyelid groups, so changing
    // eyelids keeps the interpolation vertex layout stable.
    const CrossoverMeshPose record = {
        player, play->state.frames, BANJO_SCENE_ID(play), play->roomCtx.curRoom.num,
        { fitted.position.x, fitted.position.y, fitted.position.z }, UINT64_C(0x8000000000000000) | pose,
    };
    FrameInterpolation_RecordCrossoverMesh(CROSSOVER_MESH_BANJO, &record, vertices, sHdMesh.count);
    return true;
}

#undef BANJO_HD_DL
