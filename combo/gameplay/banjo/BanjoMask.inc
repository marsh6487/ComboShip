#include "BanjoMask.h"

#include <libultraship/bridge/consolevariablebridge.h>
#include <libultraship/log/luslog.h>

#include "BanjoActions.h"
#include "BanjoSfx.h"
#include "banjo_rom.h"
#include "combo/gameplay/CrossoverAssetPath.h"
#include "combo/gameplay/CrossoverMeshInterpolation.h"

#include "BanjoRender.inc"
#include "BanjoMaskGiMesh.inc"
#include "BanjoHdMotion.h"

static void BanjoMask_PlayStrideSfx(const PlayState* play, const Player* player, BanjoPose pose, bool hd, float phase) {
    static struct {
        const PlayState* play;
        const Player* player;
        int32_t scene;
        int32_t room;
        uint32_t frame;
        BanjoPose pose;
        bool hd;
        float phase;
    } previous;

    const bool stride = pose == POSE_CARRY_WALK
                            ? BanjoRom_Get() != NULL
                            : (pose == POSE_WALK || pose == POSE_RUN || pose == POSE_TROT) &&
                                  BanjoMask_UsesStrideSfx(play, player);
    if (!stride) {
        return;
    }

    const int32_t scene = BANJO_SCENE_ID(play);
    const int32_t room = play->roomCtx.curRoom.num;
    const uint32_t frame = play->gameplayFrames;
    const bool sameGait = previous.play == play && previous.player == player && previous.scene == scene &&
                          previous.room == room && previous.pose == pose && previous.hd == hd;
    if (sameGait && frame == previous.frame) {
        return;
    }
    if (sameGait && frame - previous.frame == 1 && BanjoGaitCrossedContact(pose, hd, previous.phase, phase)) {
        BanjoSfx_Play(pose == POSE_TROT ? BANJO_SFX_TROT_STEP : BANJO_SFX_STEP);
    }
    previous.play = play;
    previous.player = player;
    previous.scene = scene;
    previous.room = room;
    previous.frame = frame;
    previous.pose = pose;
    previous.hd = hd;
    previous.phase = phase;
}

static void BanjoSyncSocket(PlayState* play, Player* player, const MtxF* model, const float local[3],
                            BanjoActionPose action) {
    float socket[3];
    for (size_t axis = 0; axis < ARRAY_COUNT(socket); ++axis) {
        socket[axis] = local[0] * model->mf[0][axis] + local[1] * model->mf[1][axis] +
                       local[2] * model->mf[2][axis] + model->mf[3][axis];
    }
    if (action == BANJO_ACTION_PRESENT_ITEM) {
        BANJO_GET_ITEM_REFERENCE = (Vec3f){ socket[0], socket[1], socket[2] };
    } else {
        BanjoMask_SyncCarrySocket(play, player, socket);
    }
}

static void BanjoSyncDefaultItemSocket(PlayState* play, Player* player, const MtxF* model, float phase, float units) {
    const float local[] = { 0.0f, units * (0.92f + 0.58f * BanjoActionEase(phase)), units * 0.30f };
    BanjoSyncSocket(play, player, model, local, BANJO_ACTION_PRESENT_ITEM);
}

#include "BanjoHdDraw.inc"

// Asset and appendage IDs used by Skijer's ROM-backed Banjo Mask (2Ship Unbound
// ef49674e).
enum {
    BANJO_WALK = 0x03,
    BANJO_JUMP = 0x08,
    BANJO_RUN = 0x0C,
    BANJO_TROT = 0x15,
    BANJO_FLAP = 0x17,
    BANJO_FLAP_ENTER = 0x18,
    BANJO_TROT_IDLE = 0x26,
    BANJO_FLY = 0x38,
    BANJO_SWIM = 0x39,
    BANJO_DART_WINDUP = 0x43,
    BANJO_DART = 0x47,
    BANJO_FLIP_ENTER = 0x4B,
    BANJO_FLIP_HOLD = 0x4C,
    BANJO_ROLL = 0x4F,
    BANJO_TREAD_WATER = 0x57,
    BANJO_FLIP_EXIT = 0x61,
    BANJO_IDLE = 0x6F,
    BANJO_CARRY_IDLE = 0x72,
    BANJO_CARRY_WALK = 0x73,
    BANJO_FALL = 0xB0,
    BANJO_CARRY_THROW = 0x11B,
    BANJO_JIGGY = 0x2E,
    BANJO_PLAYER_MODEL = 0x34E,
};

static const uint16_t sBanjoClipIds[POSE_COUNT] = {
    BANJO_IDLE, BANJO_WALK, BANJO_RUN, BANJO_JUMP, BANJO_FALL, BANJO_SWIM, BANJO_TREAD_WATER, BANJO_TROT, BANJO_ROLL,
    BANJO_CARRY_IDLE, BANJO_CARRY_WALK, BANJO_CARRY_THROW,
    BANJO_FLAP_ENTER, BANJO_FLAP, BANJO_FLIP_ENTER, BANJO_FLIP_HOLD, BANJO_FLIP_EXIT, BANJO_FLIP_ENTER,
    BANJO_WALK, BANJO_WALK, BANJO_JIGGY,
    BANJO_FLY, BANJO_DART_WINDUP, BANJO_DART, BANJO_TROT_IDLE,
};

typedef struct {
    const PlayState* scene;
    uint32_t lastFrame;
    uint32_t ticks;
    BanjoPose pose;
    BanjoPose clipPose;
    BanjoActionPose action;
    float cursor;
    float socket[3];
    bool hasSocket;
    uint64_t geometryKey;
    BkMesh mesh;
} BanjoAnimationState;

static BkModel sBanjoModel;
static BkAnimation sBanjoClips[POSE_COUNT];
static bool sBanjoActionClipAttempted[POSE_COUNT - POSE_ROLL];
static BkBoneChannels sBanjoChannels[BK_BONE_MAX];
static BkMatrix sBanjoBones[BK_BONE_MAX + 1];
static BanjoAnimationState sBanjoPlayer;
static BkMesh sBanjoMaskGi;
static bool sBanjoRomAttempted;

static bool BanjoMask_LoadRom(void) {
    sBanjoRomAttempted = true;
    if (BanjoRom_Get() == NULL) {
        const char* explicitPath = CVarGetString("gBanjoRomPath", "");
        if (explicitPath != NULL && explicitPath[0] != '\0' && !BanjoRom_Load(explicitPath)) {
            LUSLOG_WARN("[Banjo] Could not open or validate the ROM configured in gBanjoRomPath");
        }
        const char* const romNames[] = { "banjo.z64", "banjo.v64", "banjo.n64", "Banjo-Kazooie (USA).z64",
                                         "Banjo-Kazooie (USA) (Rev 1).z64" };
        for (size_t i = 0; i < ARRAY_COUNT(romNames) && BanjoRom_Get() == NULL; i++) {
            const char* path = Nei_FindCrossoverAsset(romNames[i]);
            if (path != NULL) {
                BanjoRom_Load(path);
            }
        }
        if (BanjoRom_Get() == NULL) {
            LUSLOG_WARN("[Banjo] A Banjo-Kazooie USA or USA Rev 1 ROM is needed for sound. Place banjo.z64 beside the "
                        "game or in nei/");
            return false;
        }
        const size_t clips = BanjoSfx_Prepare();
        if (clips == BANJO_SFX_COUNT) {
            LUSLOG_INFO("[Banjo] Ready to play all %zu sound cues", clips);
        } else {
            LUSLOG_WARN("[Banjo] Ready to play %zu of %u sound cues", clips, (unsigned)BANJO_SFX_COUNT);
        }
    }
    return true;
}

static bool BanjoMask_PrepareRom(void) {
    if (sBanjoModel.data != NULL) {
        return true;
    }
    if (!BanjoMask_LoadRom() || !BkModel_Load(&sBanjoModel, BANJO_PLAYER_MODEL)) {
        return false;
    }
    if (sBanjoModel.boneCount > BK_BONE_MAX || !BkAnimation_Load(&sBanjoClips[POSE_IDLE], BANJO_IDLE)) {
        BkModel_Free(&sBanjoModel);
        return false;
    }
    return true;
}

bool BanjoMask_Prepare(void) {
    if (BanjoHdPrepare()) {
        BanjoMask_LoadRom();
        return true;
    }
    return BanjoMask_PrepareRom();
}

static BanjoPose SelectBanjoPose(Player* player) {
    const float speed = fabsf(BANJO_PLAYER_SPEED(player));
    if (player->stateFlags1 & BANJO_SWIMMING_FLAG) {
        return speed > 0.15f ? POSE_SWIM : POSE_TREAD;
    }
    if (!(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND)) {
        return player->actor.velocity.y > 0.0f ? POSE_JUMP : POSE_FALL;
    }
    if (speed >= BANJO_TALON_RUN_SPEED) {
        return POSE_RUN;
    }
    return speed > 0.15f ? POSE_WALK : POSE_IDLE;
}

static void BanjoRomPoseWings(BkBoneChannels* channels, BanjoActionPose action, float phase) {
    const float flap = BanjoActionWingFlap(action, phase) / DEGREES_TO_RADIANS;
    const float sweep = action == BANJO_ACTION_DART ? BanjoActionPulse(phase) : 0.0f;
    // The paired wing chains use mirrored local yaw and roll channels.
    channels[100].values[2] -= flap;
    channels[103].values[2] += flap;
    channels[101].values[2] -= flap * 0.28f;
    channels[104].values[2] += flap * 0.28f;
    channels[100].values[1] -= 48.0f * sweep;
    channels[103].values[1] += 48.0f * sweep;
}

static bool BanjoRomUsesCrouchPose(BanjoActionPose action) {
    return action == BANJO_ACTION_CROUCH || action == BANJO_ACTION_EGG || action == BANJO_ACTION_EGG_FORWARD;
}

static void BanjoRomRotatePair(BkBoneChannels* channels, uint8_t leftId, uint8_t rightId, const float rotation[3]) {
    float* left = channels[leftId].values;
    float* right = channels[rightId].values;
    left[0] += rotation[0];
    right[0] += rotation[0];
    left[1] += rotation[1];
    right[1] -= rotation[1];
    left[2] += rotation[2];
    right[2] -= rotation[2];
}

static void BanjoRomPoseCrouchLegs(BkBoneChannels* channels, float amount) {
    // These hip, knee and ankle rotations counter the pelvis drop while keeping the soles level.
    static const float keys[][3][3] = {
        { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
        { { 1.9f, -8.2f, 0.2f }, { -4.5f, 23.7f, -1.2f }, { 3.1f, -15.4f, -0.5f } },
        { { 0.6f, -16.5f, 1.1f }, { -7.9f, 47.6f, -4.0f }, { 7.3f, -30.9f, -2.2f } },
        { { -4.4f, -24.9f, 2.8f }, { -5.8f, 73.2f, -2.4f }, { 12.7f, -47.5f, -5.7f } },
        { { -8.5f, -31.7f, 5.9f }, { 3.5f, 100.6f, 2.2f }, { 12.8f, -68.1f, -3.9f } },
    };
    static const uint8_t joints[][2] = { { 10, 24 }, { 12, 26 }, { 6, 20 } };
    const float sample = (ARRAY_COUNT(keys) - 1) * sqrtf(amount);
    const size_t key = (size_t)fminf(sample, ARRAY_COUNT(keys) - 2);
    const float blend = sample - key;
    for (size_t joint = 0; joint < ARRAY_COUNT(joints); ++joint) {
        float rotation[3];
        for (size_t axis = 0; axis < ARRAY_COUNT(rotation); ++axis) {
            const float from = keys[key][joint][axis];
            rotation[axis] = from + (keys[key + 1][joint][axis] - from) * blend;
        }
        BanjoRomRotatePair(channels, joints[joint][0], joints[joint][1], rotation);
    }
}

static void BanjoRomPoseCrouch(BkBoneChannels* channels, BanjoActionPose action, float phase) {
    const float amount = action == BANJO_ACTION_CROUCH ? BanjoActionEase(phase) : 1.0f;
    const float forward = action == BANJO_ACTION_EGG_FORWARD ? BanjoActionPulse(phase) : 0.0f;
    const float rear = action == BANJO_ACTION_EGG ? BanjoActionPulse(phase) : 0.0f;
    const float guard = BanjoActionHandsCoverHead(action, phase);
    channels[3].values[7] -= 0.78f * amount;
    channels[1].values[0] += 69.0f * amount + 6.0f * rear;
    channels[18].values[0] += 8.0f * amount - 38.0f * forward - 8.0f * rear;
    BanjoRomPoseCrouchLegs(channels, amount);

    // The held paws rest by the upper brow. During the peck they drop beside the knees.
    static const uint8_t joints[][2] = { { 14, 28 }, { 8, 22 }, { 16, 30 } };
    static const float raised[][3] = { { -41.5f, -41.4f, 113.6f }, { 9.2f, -120.4f, -95.1f }, { 38.1f, 38.8f, 43.8f } };
    static const float lowered[][3] = { { -24.5f, -84.7f, 118.8f }, { -53.6f, 21.9f, 9.0f }, { -44.6f, 26.9f, 5.8f } };
    for (size_t joint = 0; joint < ARRAY_COUNT(joints); ++joint) {
        float rotation[3];
        for (size_t axis = 0; axis < ARRAY_COUNT(rotation); ++axis) {
            rotation[axis] = lowered[joint][axis] * amount + (raised[joint][axis] - lowered[joint][axis]) * guard;
        }
        BanjoRomRotatePair(channels, joints[joint][0], joints[joint][1], rotation);
    }
}

static void BanjoRomPosePeck(BkBoneChannels* channels, float phase) {
    const BanjoPeck peck = BanjoActionPeck(phase);
    // Unfold Kazooie's native joints and compensate for the deep body pitch
    // so the beak stays level over Banjo's bowed head.
    float* torso = channels[107].values;
    float* head = channels[108].values;
    torso[0] -= 15.06f * peck.extension;
    for (int axis = 3; axis < 6; ++axis) {
        torso[axis] += (0.87f - torso[axis]) * peck.amount;
    }
    torso[6] += 1.0f * peck.reach;
    torso[7] += 2.18f * peck.amount;
    torso[8] += 1.09f * peck.extension;
    head[0] += 49.69f * peck.turn;
    head[6] -= 0.93f * peck.reach;
    head[7] -= 0.06f * peck.amount;

    // Fold the visible wing tips back as Kazooie climbs out of the pack to fire.
    const float roots[] = { -13.8f * peck.amount, -15.9f * peck.amount, 4.7f * peck.amount };
    const float tips[] = { -13.5f * peck.amount, 5.1f * peck.amount, -75.4f * peck.amount };
    BanjoRomRotatePair(channels, 100, 103, roots);
    BanjoRomRotatePair(channels, 101, 104, tips);
}

static void BanjoApplyRomActionPose(BkMesh* mesh, BanjoActionPose action, float phase, bool deployed) {
    const BanjoActionMotion motion = BanjoActionGetMotion(action, phase, 122.5f);
    const bool grounded = BanjoActionAnchorsToGround(action);
    const bool articulated = BanjoRomUsesCrouchPose(action);
    float lowest = INFINITY;
    for (uint32_t index = 0; index < mesh->triangleCount; ++index) {
        for (int corner = 0; corner < 3; ++corner) {
            float* position = mesh->triangles[index].corners[corner].position;
            if (deployed) {
                // The ROM locomotion clip follows the native 180-degree facing offset.
                position[0] = -position[0];
                position[2] = -position[2];
            }
            if (!articulated) {
                BanjoActionPoseVertex(&motion, position);
            }
            if (grounded) {
                lowest = fminf(lowest, position[1]);
            }
        }
    }
    if (!grounded) {
        return;
    }
    for (uint32_t index = 0; index < mesh->triangleCount; ++index) {
        for (int corner = 0; corner < 3; ++corner) {
            mesh->triangles[index].corners[corner].position[1] -= lowest;
        }
    }
}

static BanjoPose BanjoRomClipPose(BanjoPose pose) {
    if (pose == POSE_FLIP_LAND_TUCKED) {
        pose = POSE_FLIP_ENTER; // The stock clip contains both the flip and the complete landing range.
    }
    if (pose >= POSE_ROLL) {
        BkAnimation* clip = &sBanjoClips[pose];
        bool* attempted = &sBanjoActionClipAttempted[pose - POSE_ROLL];
        if (!*attempted) {
            *attempted = true;
            if (BkAnimation_Load(clip, sBanjoClipIds[pose]) && clip->lastFrame <= clip->firstFrame) {
                BkAnimation_Free(clip);
            }
        }
        if (clip->data != NULL) {
            return pose;
        }
        if (BanjoPoseIsCarry(pose)) {
            return POSE_IDLE;
        }
        pose = pose == POSE_FLAP_ENTER || pose == POSE_FLAP || pose >= POSE_ROM_FLIGHT ? POSE_TROT : POSE_JUMP;
    }
    BkAnimation* clip = &sBanjoClips[pose];
    return clip->data != NULL || BkAnimation_Load(clip, sBanjoClipIds[pose]) ? pose : POSE_IDLE;
}

static void BanjoRomPoseLift(float phase) {
    const BkAnimation* idle = &sBanjoClips[POSE_IDLE];
    BkBoneChannels origin[BK_BONE_MAX];
    BkAnimation_Sample(idle, idle->firstFrame, origin);
    const float blend = BanjoActionEase(phase);
    for (size_t joint = 0; joint < BK_BONE_MAX; ++joint) {
        for (size_t axis = 0; axis < ARRAY_COUNT(origin[joint].values); ++axis) {
            float* target = &sBanjoChannels[joint].values[axis];
            const float start = origin[joint].values[axis];
            const float delta = axis < 3 ? remainderf(*target - start, 360.0f) : *target - start;
            *target = start + blend * delta;
        }
    }
}

static const BkMesh* BuildBanjoPose(PlayState* play, BanjoAnimationState* state, BanjoPose pose, float speed,
                                   BanjoActionPose action, float actionPhase) {
    const uint32_t frame = play->gameplayFrames;
    if (state->scene == play && state->lastFrame == frame && state->pose == pose && state->action == action &&
        state->mesh.triangleCount) {
        return &state->mesh;
    }

    const float dartWindup = (float)BANJO_DART_WINDUP_TICKS / BANJO_DART_TICKS;
    const BanjoPose requested = pose == POSE_ROM_DART && actionPhase < dartWindup ? POSE_ROM_DART_WINDUP : pose;
    const BanjoPose clipPose = BanjoRomClipPose(requested);
    const BkAnimation* clip = &sBanjoClips[clipPose];
    const bool deployed = clipPose == POSE_TROT || clipPose == POSE_ROM_TROT_IDLE;
    const bool nativeAir = BanjoPoseIsNativeAir(clipPose);
    const bool showLegs = deployed && action == BANJO_ACTION_NONE;

    const bool continuous = state->scene == play && (uint32_t)(frame - state->lastFrame) == 1;
    const bool extendsPose = continuous && state->pose == pose && state->action == action;
    const float span = (float)(clip->lastFrame - clip->firstFrame);
    const float ticksPerFrame = fmaxf((float)R_UPDATE_RATE, 1.0f) * 0.5f;
    float step = ticksPerFrame;
    if (pose == POSE_WALK || pose == POSE_RUN) {
        step = speed * (pose == POSE_WALK ? 3.0f : 1.5f);
    } else if (pose == POSE_ROM_TROT_IDLE) {
        step = span * ticksPerFrame / 36.0f;
    }

    state->scene = play;
    state->lastFrame = frame;
    state->pose = pose;
    state->clipPose = clipPose;
    state->action = action;
    state->ticks = continuous ? state->ticks + 1 : 0;
    const float previousCursor = state->cursor;
    const float cursor = extendsPose ? previousCursor + step : 0.0f;
    state->cursor = span <= 0.0f ? 0.0f : (pose == POSE_JUMP ? fminf(cursor, span) : fmodf(cursor, span));
    if (action != BANJO_ACTION_NONE && action != BANJO_ACTION_WAIT) {
        float clipPhase = BanjoActionClipPhase(clipPose, action, actionPhase);
        if (clipPose == POSE_ROM_DART_WINDUP) {
            clipPhase = 0.6905f * actionPhase / dartWindup;
        } else if (clipPose == POSE_ROM_DART) {
            const float dashSeconds = (actionPhase * BANJO_DART_TICKS - BANJO_DART_WINDUP_TICKS) / 60.0f;
            clipPhase = fmodf(dashSeconds / 0.30f, 1.0f);
        } else if (clipPose == POSE_PRESENT_ITEM) {
            clipPhase = BanjoItemJigPhase(actionPhase);
        }
        state->cursor = span * clipPhase;
    } else if (pose == POSE_TROT && span > 0.0f) {
        const float phase = extendsPose ? BanjoHdAdvance(POSE_TROT, previousCursor / span, speed, ticksPerFrame * 2.0f)
                                        : BANJO_HD_TROT_CONTACT_PHASE;
        state->cursor = span * phase;
    }

    int16_t selectors[BK_SELECTOR_COUNT] = { 0 };
    const bool eyesClosed = state->ticks % 80 >= 76;
    const bool showKazooie = pose == POSE_IDLE || deployed || (nativeAir && pose != POSE_FLIP_LAND_TUCKED);
    const int16_t eyes = eyesClosed ? 8 : 1;
    // ROM geometry selectors may swap triangles while preserving vertex count.
    state->geometryKey = ((uint64_t)action << 8) | (showLegs << 2) | (showKazooie << 1) | eyesClosed;
    const uint8_t upperKazooie[] = { 0x01, 0x09, 0x0C, 0x0F };
    const uint8_t lowerKazooie[] = { 0x02, 0x0A, 0x0D, 0x10 };
    for (size_t i = 0; i < ARRAY_COUNT(upperKazooie); ++i) {
        selectors[upperKazooie[i]] = showKazooie;
        selectors[lowerKazooie[i]] = showLegs;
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
    if (BanjoActionIsCarryTransfer(action) && clipPose == POSE_CARRY_IDLE) {
        BanjoRomPoseLift(actionPhase);
    } else if (BanjoRomUsesCrouchPose(action)) {
        BanjoRomPoseCrouch(sBanjoChannels, action, actionPhase);
        if (action == BANJO_ACTION_EGG_FORWARD) {
            BanjoRomPosePeck(sBanjoChannels, actionPhase);
        }
    } else if (deployed && action != BANJO_ACTION_NONE) {
        BanjoRomPoseWings(sBanjoChannels, action, actionPhase);
    }
    BkModel_ComputeBoneMatrices(&sBanjoModel, sBanjoChannels, sBanjoBones);
    state->hasSocket = false;
    if (BanjoPoseIsCarry(clipPose) || clipPose == POSE_PRESENT_ITEM) {
        // baModel_getPosition places the carried actor between references 5 and 6.
        BkReferencePoint hands[] = { { .index = 5 }, { .index = 6 } };
        BkMesh_BuildWithReferencePoints(&state->mesh, &sBanjoModel, sBanjoBones, selectors, hands, ARRAY_COUNT(hands));
        state->hasSocket = hands[0].valid && hands[1].valid;
        for (size_t axis = 0; axis < ARRAY_COUNT(state->socket); ++axis) {
            state->socket[axis] = 0.5f * MODEL_PRECISION * (hands[0].position[axis] + hands[1].position[axis]);
        }
    } else {
        BkMesh_Build(&state->mesh, &sBanjoModel, sBanjoBones, selectors);
    }
    if (action != BANJO_ACTION_NONE && action != BANJO_ACTION_JUMP && clipPose != POSE_ROLL &&
        action != BANJO_ACTION_WAIT && !BanjoActionIsCarry(action) && !nativeAir &&
        !BanjoActionIsDoor(action) && clipPose != POSE_PRESENT_ITEM) {
        BanjoApplyRomActionPose(&state->mesh, action, actionPhase, deployed);
    }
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

bool BanjoMask_IsEquipped(const PlayState* play, const Player* player) {
    return player != NULL && player == GET_PLAYER(play) && CVarGetInteger(BANJO_MODE_CVAR, 0) && BANJO_MASK_OWNED() &&
           BANJO_CAN_USE_FORM(player);
}

bool BanjoMask_IsActionTraceEnabled(void) {
    return CVarGetInteger(BANJO_ACTION_TRACE_CVAR, 0) != 0 && CVarGetInteger(BANJO_MODE_CVAR, 0) != 0;
}

bool BanjoMask_CanControl(const PlayState* play, const Player* player) {
    if (!BanjoMask_IsEquipped(play, player)) {
        if (player == GET_PLAYER(play)) {
            sBanjoRomAttempted = false;
        }
        return false;
    }
    if (!BANJO_CAN_USE_BODY(player)) {
        return false;
    }
    if (BanjoHdReady() && BanjoHdLoadClip(POSE_IDLE)) {
        // An already enabled HD mode may enter gameplay without using the menu toggle.
        if (!sBanjoRomAttempted) {
            BanjoMask_LoadRom();
        }
        return true;
    }
    return PrepareRomFromDraw();
}

bool BanjoMask_UsesCarryStrideSfx(const PlayState* play, const Player* player) {
    if (BanjoRom_Get() == NULL || !BanjoMask_IsEquipped(play, player) || !BANJO_CAN_DRAW_BODY(play, player) ||
        BanjoMask_GetCarryPose(play, player, NULL) != BANJO_ACTION_CARRY_WALK) {
        return false;
    }
    if (BanjoHdReady()) {
        const BanjoHdClip* clip = BanjoHdLoadClip(POSE_CARRY_WALK);
        if (clip != NULL && BanjoHdLoadCarrySocket(POSE_CARRY_WALK - POSE_CARRY_IDLE, clip->count, NULL) != NULL) {
            return true;
        }
    }
    return PrepareRomFromDraw() && BanjoRomClipPose(POSE_CARRY_WALK) == POSE_CARRY_WALK;
}

static float BanjoCarryPlaybackPhase(const PlayState* play, const Player* player, BanjoActionPose action, float speed) {
    static struct {
        const PlayState* play;
        const Player* player;
        int32_t scene;
        int32_t room;
        uint32_t frame;
        BanjoActionPose action;
        float phase;
    } previous;

    const int32_t scene = BANJO_SCENE_ID(play);
    const int32_t room = play->roomCtx.curRoom.num;
    const uint32_t frame = play->gameplayFrames;
    const bool sameAction = previous.play == play && previous.player == player && previous.scene == scene &&
                            previous.room == room && previous.action == action;
    if (!sameAction || frame - previous.frame > 1) {
        previous.phase = 0.0f;
    } else if (frame != previous.frame) {
        previous.phase = BanjoCarryLoopAdvance(action, previous.phase, speed, fmaxf(R_UPDATE_RATE, 1) / 60.0f);
    }
    previous.play = play;
    previous.player = player;
    previous.scene = scene;
    previous.room = room;
    previous.frame = frame;
    previous.action = action;
    return previous.phase;
}

bool BanjoMask_DrawPlayer(PlayState* play, Player* player) {
    if (!BanjoMask_IsEquipped(play, player)) {
        return false;
    }
    float actionPhase = 0.0f;
    BanjoActionPose action = BanjoHostInteraction(player, &actionPhase);
    if (action == BANJO_ACTION_NONE && !BANJO_CAN_DRAW_BODY(play, player)) {
        return false;
    }

    const float speed = fabsf(BANJO_PLAYER_SPEED(player));
    if (!isfinite(speed)) {
        return false;
    }
    if (action == BANJO_ACTION_NONE) {
        action = BanjoMask_GetCarryPose(play, player, &actionPhase);
    }
    if (action == BANJO_ACTION_NONE) {
        action = BanjoMask_GetActionPose(play, player, &actionPhase);
    } else if (action == BANJO_ACTION_CARRY_IDLE || action == BANJO_ACTION_CARRY_WALK) {
        actionPhase = BanjoCarryPlaybackPhase(play, player, action, speed);
    }
    const BanjoPose original = action == BANJO_ACTION_NONE ? SelectBanjoPose(player) : BanjoActionBasePose(action);
    BanjoPlacement placement = {
        player->actor.world.pos, { 0.0f, player->actor.shape.rot.y * (180.0f / 32768.0f), 0.0f }, 0.4f,
    };
    float pitch;
    float roll;
    if (BanjoMask_GetFlightAttitude(play, player, &pitch, &roll)) {
        placement.pitchYawRoll[0] = pitch / DEGREES_TO_RADIANS;
        placement.pitchYawRoll[2] = roll / DEGREES_TO_RADIANS;
    }
    if (BanjoHdDrawPlayer(play, player, original, speed, &placement, action, actionPhase, false)) {
        UpdateBanjoBodyParts(player, placement.position, placement.scale);
        return true;
    }
    if (!PrepareRomFromDraw()) {
        if (BanjoPoseIsCarry(original) &&
            BanjoHdDrawPlayer(play, player, original, speed, &placement, action, actionPhase, true)) {
            UpdateBanjoBodyParts(player, placement.position, placement.scale);
            return true;
        }
        return false;
    }
    BanjoPose romPose = BanjoHdSelectPose(original, BanjoMask_IsTalonTrotting(play, player));
    if (action == BANJO_ACTION_FLIGHT) {
        romPose = POSE_ROM_FLIGHT;
    } else if (action == BANJO_ACTION_DART) {
        romPose = POSE_ROM_DART;
    } else if (romPose == POSE_TROT && original == POSE_IDLE) {
        romPose = POSE_ROM_TROT_IDLE;
    }
    const BkMesh* mesh = BuildBanjoPose(play, &sBanjoPlayer, romPose, speed, action, actionPhase);
    if (!mesh->triangleCount) {
        return false;
    }
    if (action == BANJO_ACTION_NONE && (sBanjoPlayer.clipPose == POSE_TROT || sBanjoPlayer.clipPose == POSE_ROM_TROT_IDLE)) {
        placement.pitchYawRoll[1] += 180.0f;
    }
    const Vtx* vertices = BanjoRender_DrawMesh(play, mesh, &sBanjoModel, &placement);
    if (vertices == NULL) {
        return false;
    }
    if (sBanjoPlayer.hasSocket || action == BANJO_ACTION_PRESENT_ITEM) {
        MtxF model;
        MakeModelMatrix(&placement, &model);
        if (sBanjoPlayer.hasSocket) {
            BanjoSyncSocket(play, player, &model, sBanjoPlayer.socket, action);
        } else {
            BanjoSyncDefaultItemSocket(play, player, &model, actionPhase, 30.0f * MODEL_PRECISION / placement.scale);
        }
    }
    const CrossoverMeshPose pose = {
        player, play->state.frames, BANJO_SCENE_ID(play), play->roomCtx.curRoom.num,
        { placement.position.x, placement.position.y, placement.position.z }, sBanjoPlayer.geometryKey,
    };
    FrameInterpolation_RecordCrossoverMesh(CROSSOVER_MESH_BANJO, &pose, vertices, 3u * mesh->triangleCount);
    if (BanjoMask_IsActionTraceEnabled()) {
        LUSLOG_INFO("[BanjoAction] %s frame=%u draw=rom pose=%d action=%d clip=0x%02X clipFrame=%.3f",
                    BANJO_RESOURCE_OWNER, play->gameplayFrames, romPose, action,
                    (unsigned)sBanjoClipIds[sBanjoPlayer.clipPose], sBanjoPlayer.cursor);
    }
    if ((action == BANJO_ACTION_NONE && (romPose == POSE_WALK || romPose == POSE_RUN || romPose == POSE_TROT)) ||
        (action == BANJO_ACTION_CARRY_WALK && sBanjoPlayer.clipPose == POSE_CARRY_WALK)) {
        const BkAnimation* clip = &sBanjoClips[romPose];
        const float span = (float)(clip->lastFrame - clip->firstFrame);
        if (span > 0.0f) {
            BanjoMask_PlayStrideSfx(play, player, romPose, false, sBanjoPlayer.cursor / span);
        }
    }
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
