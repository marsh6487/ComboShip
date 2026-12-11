#include <stdlib.h>

#include "BanjoHdMotion.h"

enum { BANJO_HD_SEGMENT = 0x0E };

#ifdef COMBO_BUILD
#define BANJO_HD_DL(name) "__OTR__@" BANJO_RESOURCE_OWNER ":" BANJO_HD_ARCHIVE_ROOT name
#else
#define BANJO_HD_DL(name) "__OTR__" BANJO_HD_ARCHIVE_ROOT name
#endif

static const char* const sHdBakedClips[POSE_HD_COUNT] = {
    BANJO_HD_ARCHIVE_ROOT "idle.bin", BANJO_HD_ARCHIVE_ROOT "walk.bin", BANJO_HD_ARCHIVE_ROOT "run.bin",
    BANJO_HD_ARCHIVE_ROOT "jump.bin", BANJO_HD_ARCHIVE_ROOT "fall.bin", BANJO_HD_ARCHIVE_ROOT "swim.bin",
    BANJO_HD_ARCHIVE_ROOT "tread.bin", BANJO_HD_ARCHIVE_ROOT "trot.bin",
    BANJO_HD_ARCHIVE_ROOT "roll.bin",
    BANJO_HD_ARCHIVE_ROOT "carry_idle.bin", BANJO_HD_ARCHIVE_ROOT "carry_walk.bin", BANJO_HD_ARCHIVE_ROOT "carry_throw.bin",
    BANJO_HD_ARCHIVE_ROOT "flap_enter.bin", BANJO_HD_ARCHIVE_ROOT "flap.bin", BANJO_HD_ARCHIVE_ROOT "flip_enter.bin",
    BANJO_HD_ARCHIVE_ROOT "flip_hold.bin", BANJO_HD_ARCHIVE_ROOT "flip_exit.bin", BANJO_HD_ARCHIVE_ROOT "flip_land_tucked.bin",
    BANJO_HD_ARCHIVE_ROOT "door_left.bin", BANJO_HD_ARCHIVE_ROOT "door_right.bin", BANJO_HD_ARCHIVE_ROOT "present_item.bin",
};

enum {
    BANJO_HD_CARRY_LIFT_SOCKET = POSE_CARRY_THROW - POSE_CARRY_IDLE + 1,
    BANJO_HD_ITEM_SOCKET,
};

static const char* const sHdCarrySocketEntries[] = {
    BANJO_HD_ARCHIVE_ROOT "carry_idle_socket.bin", BANJO_HD_ARCHIVE_ROOT "carry_walk_socket.bin",
    BANJO_HD_ARCHIVE_ROOT "carry_throw_socket.bin", [BANJO_HD_CARRY_LIFT_SOCKET] = BANJO_HD_ARCHIVE_ROOT "carry_lift_socket.bin",
    [BANJO_HD_ITEM_SOCKET] = BANJO_HD_ARCHIVE_ROOT "present_item_socket.bin",
};

typedef enum {
    BANJO_HD_RIG_CROUCH,
    BANJO_HD_RIG_EGG_FORWARD,
    BANJO_HD_RIG_EGG_REAR,
    BANJO_HD_RIG_COUNT,
} BanjoHdCrouchRig;

static const char* const sHdCrouchRigEntries[BANJO_HD_RIG_COUNT] = {
    BANJO_HD_ARCHIVE_ROOT "crouch_rig.bin",
    BANJO_HD_ARCHIVE_ROOT "egg_forward_rig.bin",
    BANJO_HD_ARCHIVE_ROOT "egg_rear_rig.bin",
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
    BanjoActionPose action;
} BanjoHdPlayback;

typedef struct {
    Vtx* vertices;
    uint32_t capacity;
} BanjoHdDrawBuffer;

static uint64_t sHdGeneration;
static BanjoHdMesh sHdMesh;
static bool sHdApprovedLayout;
static BanjoHdClip sHdClips[POSE_HD_COUNT];
static bool sHdClipChecked[POSE_HD_COUNT];
static BanjoHdClip sHdCarrySockets[ARRAY_COUNT(sHdCarrySocketEntries)];
static bool sHdCarrySocketChecked[ARRAY_COUNT(sHdCarrySocketEntries)];
static BanjoHdClip sHdCrouchHands;
static bool sHdCrouchHandsChecked;
static BanjoHdClip sHdCrouchRig[BANJO_HD_RIG_COUNT];
static bool sHdCrouchRigChecked;
static BanjoHdPlayback sHdPlayback;
// Use independent graphics-pool slots. A high-poly pose must not allocate its
// vertices out of the room's opaque display-list arena.
static BanjoHdDrawBuffer sHdDrawBuffers[3];

static bool BanjoHdHasApprovedLayout(const BanjoHdMesh* mesh) {
    if (mesh->count != 21351) {
        return false;
    }
    // Match the approved pack's UV order before using its packed vertex ranges.
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (uint32_t i = 0; i < mesh->count * BANJO_HD_UV_BYTES; ++i) {
        hash = (hash ^ mesh->uvs[i]) * UINT64_C(0x100000001b3);
    }
    return hash == UINT64_C(0x318cb4ba2eeda458);
}

static bool BanjoHdReady(void) {
    const uint64_t generation = BanjoHdArchive_Generation(BANJO_RESOURCE_OWNER);
    if (generation != sHdGeneration) {
        sHdGeneration = generation;
        sHdMesh = (BanjoHdMesh){ 0 };
        sHdApprovedLayout = false;
        memset(sHdClips, 0, sizeof(sHdClips));
        memset(sHdClipChecked, 0, sizeof(sHdClipChecked));
        memset(sHdCarrySockets, 0, sizeof(sHdCarrySockets));
        memset(sHdCarrySocketChecked, 0, sizeof(sHdCarrySocketChecked));
        sHdCrouchHands = (BanjoHdClip){ 0 };
        sHdCrouchHandsChecked = false;
        memset(sHdCrouchRig, 0, sizeof(sHdCrouchRig));
        sHdCrouchRigChecked = false;
        sHdPlayback.play = NULL;
        if (generation != 0) {
            size_t size = 0;
            const uint8_t* bytes = BanjoHdArchive_Load(BANJO_RESOURCE_OWNER, BANJO_HD_ARCHIVE_ROOT "mesh.bin", &size);
            if (BanjoHdReadMesh(&sHdMesh, bytes, size)) {
                sHdApprovedLayout = BanjoHdHasApprovedLayout(&sHdMesh);
            }
        }
    }
    return sHdMesh.count != 0;
}

static const BanjoHdClip* BanjoHdLoadClip(BanjoPose pose) {
    if (pose >= POSE_HD_COUNT) {
        return NULL;
    }
    if ((pose == POSE_ROLL || BanjoPoseIsCarry(pose) || BanjoPoseIsNativeAir(pose) || pose >= POSE_DOOR_LEFT) &&
        !sHdApprovedLayout) {
        return NULL;
    }
    BanjoHdClip* clip = &sHdClips[pose];
    if (!sHdClipChecked[pose]) {
        sHdClipChecked[pose] = true;
        size_t size = 0;
        const uint8_t* bytes = BanjoHdArchive_Load(BANJO_RESOURCE_OWNER, sHdBakedClips[pose], &size);
        BanjoHdReadClip(clip, bytes, size, sHdMesh.count);
    }
    return clip->samples != NULL ? clip : NULL;
}

static const BanjoHdClip* BanjoHdLoadCarrySocket(size_t index, uint32_t sampleCount, const uint8_t* last) {
    BanjoHdClip* socket = &sHdCarrySockets[index];
    if (!sHdCarrySocketChecked[index]) {
        sHdCarrySocketChecked[index] = true;
        size_t size = 0;
        const uint8_t* bytes = BanjoHdArchive_Load(BANJO_RESOURCE_OWNER, sHdCarrySocketEntries[index], &size);
        BanjoHdReadCarrySocket(socket, bytes, size, sampleCount, last);
    }
    return socket->samples != NULL ? socket : NULL;
}

static const BanjoHdClip* BanjoHdLoadCrouchHands(const BanjoHdClip* idle) {
    if (!sHdCrouchHandsChecked) {
        sHdCrouchHandsChecked = true;
        size_t size = 0;
        const uint8_t* bytes =
            BanjoHdArchive_Load(BANJO_RESOURCE_OWNER, BANJO_HD_ARCHIVE_ROOT "crouch_hands.bin", &size);
        BanjoHdClip clip;
        if (BanjoHdReadClip(&clip, bytes, size, sHdMesh.count) &&
            memcmp(clip.samples, idle->samples, sHdMesh.count * BANJO_HD_VERTEX_BYTES) == 0) {
            sHdCrouchHands = clip;
        }
    }
    return sHdCrouchHands.samples != NULL ? &sHdCrouchHands : NULL;
}

static void BanjoHdReadCrouchRig(const BanjoHdClip* idle) {
    BanjoHdClip clips[BANJO_HD_RIG_COUNT];
    const size_t stride = (size_t)sHdMesh.count * BANJO_HD_VERTEX_BYTES;
    const uint8_t* first = idle->samples;
    for (size_t index = 0; index < BANJO_HD_RIG_COUNT; ++index) {
        size_t size = 0;
        const uint8_t* bytes = BanjoHdArchive_Load(BANJO_RESOURCE_OWNER, sHdCrouchRigEntries[index], &size);
        BanjoHdClip* clip = &clips[index];
        if (!BanjoHdReadClip(clip, bytes, size, sHdMesh.count) ||
            !BanjoHdClipMatchesEndpoints(clip, sHdMesh.count, first, index == BANJO_HD_RIG_CROUCH ? NULL : first)) {
            return;
        }

        if (index == BANJO_HD_RIG_CROUCH) {
            first = clip->samples + (clip->count - 1) * stride;
        }
    }
    // Keep the crouch and both shots together so they share the same held pose.
    memcpy(sHdCrouchRig, clips, sizeof(sHdCrouchRig));
}

static const BanjoHdClip* BanjoHdLoadCrouchRig(BanjoActionPose action, const BanjoHdClip* idle) {
    BanjoHdCrouchRig index;
    switch (action) {
        case BANJO_ACTION_CROUCH:
            index = BANJO_HD_RIG_CROUCH;
            break;
        case BANJO_ACTION_EGG_FORWARD:
            index = BANJO_HD_RIG_EGG_FORWARD;
            break;
        case BANJO_ACTION_EGG:
            index = BANJO_HD_RIG_EGG_REAR;
            break;
        default:
            return NULL;
    }
    if (!sHdCrouchRigChecked) {
        sHdCrouchRigChecked = true;
        BanjoHdReadCrouchRig(idle);
    }
    return sHdCrouchRig[index].samples != NULL ? &sHdCrouchRig[index] : NULL;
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

static void BanjoHdUpdatePlayback(const PlayState* play, const Player* player, BanjoPose pose, float speed,
                                  BanjoActionPose action, float actionPhase) {
    BanjoHdPlayback* motion = &sHdPlayback;
    const uint32_t frame = play->gameplayFrames;
    const int32_t scene = BANJO_SCENE_ID(play);
    const int32_t room = play->roomCtx.curRoom.num;
    const bool sameRoom = motion->play == play && motion->player == player && motion->scene == scene && motion->room == room;
    if (sameRoom && motion->gameplayFrame == frame && motion->pose == pose && motion->action == action) {
        return;
    }
    const bool continuous = sameRoom && frame - motion->gameplayFrame == 1;
    const uint32_t units = R_UPDATE_RATE > 0 ? (uint32_t)R_UPDATE_RATE : 1u;
    // Start Talon Trot on an actual foot contact. Clip boundaries do not
    // interpolate different body poses into each other.
    const float start = pose == POSE_TROT ? BANJO_HD_TROT_CONTACT_PHASE : 0.0f;
    float phase = start;
    if (action != BANJO_ACTION_NONE && action != BANJO_ACTION_WAIT) {
        phase = BanjoActionClipPhase(pose, action, actionPhase);
    } else if (continuous && motion->pose == pose &&
               (motion->action == BANJO_ACTION_NONE || motion->action == BANJO_ACTION_WAIT)) {
        phase = BanjoHdAdvance(pose, motion->phase, speed, units);
    }
    const uint32_t blinkTicks = continuous ? motion->blinkTicks + units : 0;
    *motion = (BanjoHdPlayback){ play, player, scene, room, frame, blinkTicks, phase, pose, action };
}

static Vtx* BanjoHdFillVertices(const PlayState* play, BanjoHdSample sample) {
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

static int16_t BanjoHdPackActionPosition(float position) {
    return (int16_t)lroundf(fminf(fmaxf(position, INT16_MIN), INT16_MAX));
}

static bool BanjoHdIsKazooieBodyVertex(uint32_t index) {
    // Body slots using the opaque and cutout partner materials. The action's
    // lateral blend isolates feathers within these slots.
    return (index >= 5336 && index < 10016) || (index >= 16467 && index < 16860);
}

static void BanjoHdPosePeckVertex(const BanjoPeck* peck, float bindY, float point[3]) {
    const float units = BANJO_HD_POSITION_PRECISION;
    const float influence = BanjoActionEase((bindY / units - 1.045f) / 0.145f);
    if (influence == 0.0f) {
        return;
    }

    // Raise and turn the beak independently of Banjo's bent torso.
    // The neck blends into the backpack opening below the pivot.
    const float pivotX = 0.057718f * units;
    const float pivotY = 1.01f * units;
    const float pivotZ = 0.337f * units;
    const float turn = peck->turn * influence;
    const float yawSin = sinf(-2.82f * turn);
    const float yawCos = cosf(-2.82f * turn);
    const float pitchSin = sinf(0.98f * turn);
    const float pitchCos = cosf(0.98f * turn);
    const float x = point[0] - pivotX;
    const float rise = point[1] - pivotY;
    const float reach = point[2] - pivotZ;
    const float z = reach * pitchCos - rise * pitchSin;
    const float y = rise * pitchCos + reach * pitchSin;
    const float shift = units * influence;
    point[0] = pivotX + x * yawCos + z * yawSin + 0.25f * peck->reach * shift;
    // Keep the legacy peck aligned with the authored clip's egg release.
    const float lift = 0.015f * peck->amount + (3.5f / 30.0f) * peck->extension;
    point[1] = pivotY + y + (lift + 0.09f * peck->reach * (1.0f - peck->extension)) * shift;
    point[2] = pivotZ - x * yawSin + z * yawCos + 0.36f * peck->extension * shift;
}

static void BanjoHdApplyActionPose(Vtx* vertices, uint32_t count, BanjoActionPose action, float phase, bool useParts) {
    BanjoActionMotion motion = BanjoActionGetMotion(action, phase, 1.60f * BANJO_HD_POSITION_PRECISION);
    const bool flipping = BanjoActions_IsFlip(action);
    if (flipping) {
        // The skinned jump contributes the bend while this transform supplies the rotation.
        motion.crouch *= 0.5f;
        motion.tuck *= 0.6f;
    }
    const bool grounded = BanjoActionAnchorsToGround(action) ||
                          (action == BANJO_ACTION_FLIP_ENTER && phase < BANJO_FLIP_LAUNCH_PHASE);
    const bool wings = useParts && BanjoActionUsesWings(action);
    const bool forwardPeck = useParts && action == BANJO_ACTION_EGG_FORWARD;
    const BanjoPeck peck = forwardPeck ? BanjoActionPeck(phase) : (BanjoPeck){ 0 };
    const float angle = wings ? BanjoActionWingFlap(action, phase) : 0.0f;
    const float wingSin = sinf(angle);
    const float wingCos = cosf(angle);
    const float sweep = action == BANJO_ACTION_DART ? BanjoActionPulse(phase) : 0.0f;
    int16_t lowest = INT16_MAX;
    for (uint32_t i = 0; i < count; ++i) {
        Vtx* vertex = &vertices[i];
        float point[] = { vertex->v.ob[0], vertex->v.ob[1], vertex->v.ob[2] };
        // Folded Kazooie leg geometry is stored as all-zero vertices.
        if (point[0] == 0.0f && point[1] == 0.0f && point[2] == 0.0f) {
            continue;
        }
        if (wings && BanjoHdIsKazooieBodyVertex(i)) {
            BanjoActionPoseWing(motion.height, wingSin, wingCos, sweep, point);
        }
        const float bindY = point[1];
        BanjoActionPoseVertex(&motion, point);
        if (forwardPeck && peck.amount > 0.0f && (BanjoHdIsKazooieBodyVertex(i) || i >= 19305)) {
            BanjoHdPosePeckVertex(&peck, bindY, point);
        }
        for (int axis = 0; axis < 3; ++axis) {
            vertex->v.ob[axis] = BanjoHdPackActionPosition(point[axis]);
        }
        if (grounded && vertex->v.ob[1] < lowest) {
            lowest = vertex->v.ob[1];
        }
    }
    // Only grounded actions follow the sole contact. Airborne actions keep the actor's origin.
    if (lowest != INT16_MAX && lowest != 0) {
        for (uint32_t i = 0; i < count; ++i) {
            vertices[i].v.ob[1] = BanjoHdPackActionPosition(vertices[i].v.ob[1] - lowest);
        }
    }
}

static bool BanjoHdDrawPlayer(PlayState* play, Player* player, BanjoPose original, float speed,
                              const BanjoPlacement* placement, BanjoActionPose action, float actionPhase,
                              bool carryFallback) {
    static const float stageToGame = 30.0f;
    static const char body[] = BANJO_HD_DL("body");
    static const char legs[] = BANJO_HD_DL("legs");
    if (!BanjoHdReady() || !isfinite(speed)) {
        return false;
    }
    BanjoPose pose = action == BANJO_ACTION_NONE
                         ? BanjoHdSelectPose(original, BanjoMask_IsTalonTrotting(play, player))
                         : original;
    const bool flipping = BanjoActions_IsFlip(action);
    const bool nativeAir = BanjoPoseIsNativeAir(original);
    if (carryFallback) {
        pose = action == BANJO_ACTION_CARRY_WALK ? POSE_WALK : POSE_IDLE;
    } else if (!nativeAir && sHdApprovedLayout && BanjoActionUsesWings(action)) {
        // Reuse the deployed wing geometry, holding the run cycle still in the air.
        pose = POSE_TROT;
    }
    const BanjoHdClip* clip = BanjoHdLoadClip(pose);
    if (clip == NULL) {
        pose = BanjoHdMissingActionClipPose(pose, action, sHdApprovedLayout);
        clip = BanjoHdLoadClip(pose);
    }
    const BanjoHdClip* socket = NULL;
    const BanjoHdClip* carrySource = NULL;
    if (BanjoActionIsCarry(action) && !carryFallback) {
        if (clip == NULL || !BanjoPoseIsCarry(pose)) {
            return false;
        }
        socket = BanjoHdLoadCarrySocket(pose - POSE_CARRY_IDLE, clip->count, NULL);
        if (socket == NULL) {
            return false;
        }
        if (BanjoActionIsCarryTransfer(action)) {
            socket = BanjoHdLoadCarrySocket(BANJO_HD_CARRY_LIFT_SOCKET, 2, socket->samples);
            carrySource = BanjoHdLoadClip(POSE_IDLE);
            if (socket == NULL || carrySource == NULL) {
                return false;
            }
        }
    } else if (pose == POSE_PRESENT_ITEM && clip != NULL) {
        socket = BanjoHdLoadCarrySocket(BANJO_HD_ITEM_SOCKET, clip->count, NULL);
    }
    if (clip == NULL && pose == POSE_TROT) {
        pose = nativeAir ? POSE_JUMP : original;
        clip = BanjoHdLoadClip(pose);
    }
    if (clip == NULL && action != BANJO_ACTION_NONE) {
        pose = POSE_IDLE;
        clip = BanjoHdLoadClip(pose);
    }
    GraphicsContext* gfx = play->state.gfxCtx;
    const uintptr_t begin = (uintptr_t)gfx->polyOpa.p;
    const uintptr_t end = (uintptr_t)gfx->polyOpa.d;
    if (clip == NULL || begin >= end || end - begin < ALIGN16(sizeof(Mtx)) + 48 * sizeof(Gfx)) {
        return false;
    }

    BanjoHdUpdatePlayback(play, player, pose, speed, action, actionPhase);
    float phase = carryFallback && pose == POSE_WALK ? actionPhase : sHdPlayback.phase;
    const BanjoHdClip* crouchRig = NULL;
    if (pose == POSE_IDLE && sHdApprovedLayout) {
        crouchRig = BanjoHdLoadCrouchRig(action, clip);
        if (crouchRig != NULL) {
            clip = crouchRig;
            phase = actionPhase;
        } else {
            const float hands = BanjoActionHandsCoverHead(action, actionPhase);
            if (hands > 0.0f) {
                const BanjoHdClip* raised = BanjoHdLoadCrouchHands(clip);
                if (raised != NULL) {
                    clip = raised;
                    phase = hands;
                }
            }
        }
    }
    BanjoHdSample sample = BanjoHdSampleClip(clip, sHdMesh.count, phase);
    if (carrySource != NULL) {
        sample = (BanjoHdSample){ carrySource->samples, sample.a, BanjoActionEase(actionPhase) };
    }
    Vtx* vertices = BanjoHdFillVertices(play, sample);
    if (vertices == NULL) {
        return false;
    }
    if (action != BANJO_ACTION_NONE && action != BANJO_ACTION_WAIT && action != BANJO_ACTION_JUMP &&
        crouchRig == NULL && pose != POSE_ROLL && pose != POSE_PRESENT_ITEM && !BanjoActionIsDoor(action) &&
        !BanjoActionIsCarry(action) && !BanjoPoseIsNativeAir(pose)) {
        const bool useParts = pose == POSE_TROT || (sHdApprovedLayout && action == BANJO_ACTION_EGG_FORWARD);
        BanjoHdApplyActionPose(vertices, sHdMesh.count, action, actionPhase, useParts);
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
    if (pose == POSE_TROT && action == BANJO_ACTION_NONE) {
        gDma1p(POLY_OPA_DISP++, G_DL_OTR_FILEPATH, legs, 0, G_DL_PUSH);
    }
    gDma1p(POLY_OPA_DISP++, G_DL_OTR_FILEPATH, sHdBanjoEyelids[banjoLid], 0, G_DL_PUSH);
    gDma1p(POLY_OPA_DISP++, G_DL_OTR_FILEPATH, sHdKazooieEyelids[kazooieLid], 0, G_DL_PUSH);
    __gSPSegment(POLY_OPA_DISP++, BANJO_HD_SEGMENT, gSegments[BANJO_HD_SEGMENT]);
    BANJO_SETUP_OPA(gfx);
    CLOSE_DISPS(gfx);

    if (socket != NULL) {
        const BanjoHdSample carry = BanjoHdSampleClip(socket, 1, carrySource != NULL ? sample.blend : phase);
        float local[3];
        for (size_t axis = 0; axis < ARRAY_COUNT(local); ++axis) {
            const int16_t first = BanjoHdS16(carry.a + axis * 2);
            const int16_t second = BanjoHdS16(carry.b + axis * 2);
            local[axis] = first + (second - first) * carry.blend;
        }
        BanjoSyncSocket(play, player, &model, local, action);
    } else if (action == BANJO_ACTION_PRESENT_ITEM) {
        BanjoSyncDefaultItemSocket(play, player, &model, actionPhase, BANJO_HD_POSITION_PRECISION);
    } else if (carryFallback) {
        // Older packs lack posed carry joints. Keep the host prop in front of
        // Banjo, following the lift/drop and player transform.
        const float lift = BanjoActionIsCarryTransfer(action) ? BanjoActionEase(actionPhase) : 1.0f;
        const float local[] = { 0.0f, (0.32f + 0.61f * lift) * BANJO_HD_POSITION_PRECISION,
                                 (0.12f + 0.45f * lift) * BANJO_HD_POSITION_PRECISION };
        BanjoSyncSocket(play, player, &model, local, action);
    }

    // Every packed buffer also contains the hidden eyelid groups, so changing
    // eyelids keeps the interpolation vertex layout stable.
    const BanjoActionPose interpolationAction = flipping ? BANJO_ACTION_FLIP_ENTER : action;
    const BanjoPose interpolationPose = flipping && BanjoPoseIsNativeAir(pose) ? POSE_FLIP_ENTER : pose;
    const CrossoverMeshPose record = {
        player, play->state.frames, BANJO_SCENE_ID(play), play->roomCtx.curRoom.num,
        { fitted.position.x, fitted.position.y, fitted.position.z },
        UINT64_C(0x8000000000000000) | ((uint64_t)interpolationAction << 8) | interpolationPose,
    };
    FrameInterpolation_RecordCrossoverMesh(CROSSOVER_MESH_BANJO, &record, vertices, sHdMesh.count);
    if (BanjoMask_IsActionTraceEnabled()) {
        const char* clipName = sHdBakedClips[pose];
        if (crouchRig != NULL) {
            clipName = sHdCrouchRigEntries[crouchRig - sHdCrouchRig];
        } else if (clip == &sHdCrouchHands) {
            clipName = BANJO_HD_ARCHIVE_ROOT "crouch_hands.bin";
        }
        LUSLOG_INFO("[BanjoAction] %s frame=%u draw=hd pose=%d action=%d clip=%s phase=%.3f", BANJO_RESOURCE_OWNER,
                    play->gameplayFrames, pose, action, clipName, phase);
    }
    if ((action == BANJO_ACTION_NONE && (pose != POSE_TROT || speed > 0.15f)) ||
        (action == BANJO_ACTION_CARRY_WALK && !carryFallback)) {
        BanjoMask_PlayStrideSfx(play, player, pose, true, phase);
    }
    return true;
}

#undef BANJO_HD_DL
