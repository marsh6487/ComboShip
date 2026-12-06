#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Include the real actor so its private pose and tear callbacks are exercised. */
#include "mm/src/overlays/actors/ovl_En_An/z_en_an.c"
#include "overlays/effects/ovl_Effect_Ss_Dt_Bubble/z_eff_ss_dt_bubble.h"

typedef struct TearSample {
    EffectSsDtBubbleInitParams particle;
    u32 frame;
} TearSample;

static TearSample samples[64];
static unsigned sampleCount;
static bool fittedDraw;
static Vec3f headPosition;
static const Vec3f eyeAnchors[] = { { 337.f, 359.f, -142.f }, { 322.f, 360.f, 167.f } };
static const f32 headScale = .01f;
static const f32 headSin = .5f;
static const f32 headCos = .8660254f;
static MtxF matrixStack[20];
static unsigned headStateUpdates;
static unsigned interpolationDepth;
static unsigned graphicsDepth;
extern MtxF* sMatrixStack;
extern MtxF* sCurrentMatrix;
uintptr_t gSegments[NUM_SEGMENTS];

bool AnjuRig_IsFittedPoseActive(void) {
    return fittedDraw;
}

f32 Ship_GetExtendedAspectRatioMultiplier(void) {
    return 1.f;
}

void FrameInterpolation_RecordOpenChild(const void*, int) {
    ++interpolationDepth;
}

void FrameInterpolation_RecordCloseChild(void) {
    assert(interpolationDepth > 0);
    --interpolationDepth;
}

void Graph_OpenDisps(Gfx**, Gfx*, GraphicsContext*, const char*, s32) {
    ++graphicsDepth;
}

void Graph_CloseDisps(Gfx**, Gfx*, GraphicsContext*, const char*, s32) {
    assert(graphicsDepth > 0);
    --graphicsDepth;
}

void FrameInterpolation_RecordMatrixPush(void) {
    assert(Matrix_GetCurrent() < matrixStack + ARRAY_COUNT(matrixStack) - 1);
}

void FrameInterpolation_RecordMatrixPop(void) {
    assert(Matrix_GetCurrent() > matrixStack);
}

void FrameInterpolation_RecordMatrixPut(MtxF* matrix) {
    assert(matrix != NULL);
}

void FrameInterpolation_RecordMatrixTranslate(f32 x, f32 y, f32 z, u8 mode) {
    assert(!"unexpected replacement of the fitted head matrix");
}

void FrameInterpolation_RecordMatrixScale(f32 x, f32 y, f32 z, u8 mode) {
    assert(!"unexpected replacement of the fitted head matrix");
}

void FrameInterpolation_RecordMatrixRotate1Coord(u32 axis, f32 angle, u8 mode) {
    assert(!"unexpected replacement of the fitted head matrix");
}

void FrameInterpolation_RecordMatrixTranslateRotateZYX(Vec3f* translation, Vec3s* rotation) {
    assert(!"unexpected accessory transform");
}

void FrameInterpolation_RecordMatrixToMtx(Mtx* matrix, char* file, s32 line) {
    assert(!"unexpected accessory matrix");
}

void guMtxF2L(float matrix[4][4], Mtx* output) {
    assert(!"unexpected accessory matrix conversion");
}

f32 Math_SinS(s16 angle) {
    assert(!"unexpected native rotation");
    return 0.f;
}

f32 Math_CosS(s16 angle) {
    assert(!"unexpected native rotation");
    return 0.f;
}

s32 SubS_UpdateLimb(s16 newRotZ, s16 newRotY, Vec3f* pos, Vec3s* rot, s32 stepRot, s32 overrideRot) {
    assert(newRotZ == 0 && newRotY == 0 && !stepRot && !overrideRot);
    Matrix_MultZero(pos);
    *rot = (Vec3s){ 0, 0, 0 };
    ++headStateUpdates;
    return true;
}

void Math_Vec3s_Copy(Vec3s* dest, Vec3s* src) {
    *dest = *src;
}

void Math_Vec3f_Copy(Vec3f* dest, Vec3f* src) {
    *dest = *src;
}

void Color_RGBA8_Copy(Color_RGBA8* dest, Color_RGBA8* src) {
    *dest = *src;
}

s32 SubS_ChangeAnimationByInfoS(SkelAnime* skelAnime, AnimationInfoS* animations, s32 index) {
    skelAnime->playSpeed = animations[index].playSpeed;
    return true;
}

/* Accessory branches link into the callback. This scene has no mask or tray,
   so any access to their display-list functions is a fixture failure. */
void Gfx_SetupDL25_Opa(GraphicsContext*) {
    assert(!"unexpected opaque accessory");
}

void Gfx_SetupDL25_Xlu(GraphicsContext*) {
    assert(!"unexpected translucent accessory");
}

Gfx* Gfx_TwoTexScrollEx(GraphicsContext*, s32, u32, u32, s32, s32, s32, u32, u32, s32, s32,
                        s32, s32, s32, s32) {
    assert(!"unexpected accessory texture scroll");
    return NULL;
}

void gSPSegment(void*, int, uintptr_t) {
    assert(!"unexpected accessory segment");
}

void gSPDisplayList(Gfx*, Gfx*) {
    assert(!"unexpected accessory display list");
}

void EffectSs_Spawn(PlayState* play, s32 type, s32 priority, void* initData) {
    const EffectSsDtBubbleInitParams* drop = initData;
    assert(type == EFFECT_SS_DT_BUBBLE && priority == 128 && drop->customColor);
    assert(sampleCount < sizeof(samples) / sizeof(samples[0]));
    samples[sampleCount++] = (TearSample){ *drop, play->gameplayFrames };
}

static f32 DistanceSquared(Vec3f a, Vec3f b) {
    return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z);
}

static void SetHeadMatrix(u32 frame) {
    headPosition = (Vec3f){ (f32)frame * .03f, 32.f + (f32)frame * .02f, 81.f };
    // A bowed head turned 90 degrees in world space.
    MtxF head = {
        .yx = -headScale * headSin,
        .zx = -headScale * headCos,
        .yy = headScale * headCos,
        .zy = -headScale * headSin,
        .xz = headScale,
        .xw = headPosition.x,
        .yw = headPosition.y,
        .zw = headPosition.z,
        .ww = 1.f,
    };
    Matrix_Put(&head);
}

static Vec3f ExpectedEyePosition(unsigned eye) {
    const Vec3f anchor = eyeAnchors[eye];
    return (Vec3f){
        headPosition.x + headScale * anchor.z,
        headPosition.y + headScale * (headCos * anchor.y - headSin * anchor.x),
        headPosition.z - headScale * (headCos * anchor.x + headSin * anchor.y),
    };
}

static void CheckFittedHead(EnAn* actor, PlayState* play) {
    SetHeadMatrix(play->gameplayFrames);
    Matrix_Push();
    MtxF* const current = Matrix_GetCurrent();
    const MtxF before = *current;
    EnAn_TransformLimbDraw(play, ANJU1_LIMB_HEAD, &actor->actor);
    assert(Matrix_GetCurrent() == current && memcmp(current, &before, sizeof(before)) == 0);
    assert(headStateUpdates == 1);
    assert(DistanceSquared(actor->headComputedPos, headPosition) < .0001f);
    Matrix_Pop();
}

static void CheckRoute(EnAn* actor, PlayState* play, EnAnAnimation animation, bool rain, AnjuRigMotion expected) {
    s32 transitionFrame = -1;
    actor->animIndex = animation;
    assert(EnAn_GetFittedMotion(actor, play, rain, &transitionFrame) == expected);
    assert(transitionFrame == 0);
}

static void CheckStop(EnAn* actor, PlayState* play, bool rain, u32 startFrame) {
    const EnAnAnimation idle = rain ? ENAN_ANIM_UMBRELLA_IDLE : ENAN_ANIM_IDLE;
    actor->animIndex = rain ? ENAN_ANIM_UMBRELLA_WALK : ENAN_ANIM_WALK2;
    play->gameplayFrames = startFrame;
    assert(EnAn_ChangeAnim(actor, play, idle));
    assert(actor->fittedStopActive && actor->fittedStopStartFrame == startFrame);
    for (u32 frame = 0; frame < ENAN_FITTED_STOP_FRAMES; ++frame) {
        s32 transitionFrame = -1;
        play->gameplayFrames = startFrame + frame;
        assert(!EnAn_ChangeAnim(actor, play, idle));
        assert(EnAn_GetFittedMotion(actor, play, rain, &transitionFrame) ==
               (rain ? ANJU_RIG_MOTION_RAIN_STOP : ANJU_RIG_MOTION_STOP));
        assert(transitionFrame == (s32)frame);
    }
    ++play->gameplayFrames;
    CheckRoute(actor, play, actor->animIndex, rain, rain ? ANJU_RIG_MOTION_UMBRELLA_IDLE : ANJU_RIG_MOTION_IDLE);
    actor->fittedStopActive = false;
}

static void Tick(EnAn* actor, PlayState* play, u32 frame) {
    const unsigned before = sampleCount;
    play->gameplayFrames = frame;
    SetHeadMatrix(frame);
    EnAn_UpdateFittedTearClock(actor, play);
    const unsigned expectedEye = actor->fittedTearEye;
    EnAn_PostLimbDraw(play, ANJU1_LIMB_SKIRT1, NULL, NULL, &actor->actor);
    assert(sampleCount == before);
    EnAn_PostLimbDraw(play, ANJU1_LIMB_HEAD, NULL, NULL, &actor->actor);
    assert(sampleCount <= before + 1);
    if (sampleCount > before) {
        const EffectSsDtBubbleInitParams* particle = &samples[before].particle;
        assert(DistanceSquared(particle->pos, ExpectedEyePosition(expectedEye)) < .0001f);
        const Vec3f expectedVelocity = { expectedEye == 0 ? -.09f : .09f, -.32f, -.18f };
        assert(DistanceSquared(particle->velocity, expectedVelocity) < .0001f && particle->accel.y < 0.f);
        assert(particle->primColor.a > 0 && particle->primColor.b > particle->primColor.r);
        assert(particle->envColor.a > 0 && particle->envColor.b > particle->envColor.r);
        assert(particle->scale == 10 && particle->life == 9 && particle->randXZ == 0);
    }
    const unsigned after = sampleCount;
    EnAn_UpdateFittedTearClock(actor, play);
    EnAn_PostLimbDraw(play, ANJU1_LIMB_HEAD, NULL, NULL, &actor->actor);
    assert(sampleCount == after);
    assert(Matrix_GetCurrent() == matrixStack && graphicsDepth == 0 && interpolationDepth == 0);
}

static void TickRange(EnAn* actor, PlayState* play, u32 first, u32 end) {
    for (u32 frame = first; frame < end; ++frame) {
        Tick(actor, play, frame);
    }
}

static bool alternateAssets;
static bool fittedEyes;

bool ResourceMgr_IsAltAssetsEnabled(void) {
    return alternateAssets;
}

u8 ResourceMgr_FileExists(const char* name) {
    assert(strcmp(name, "alt/objects/object_an1/gAnju1Skel/Skin/Eyes/HalfSkin") == 0);
    return fittedEyes;
}

s16 Rand_S16Offset(s16 base, s16 range) {
    assert(base == 30 && range == 30);
    return base;
}

static void CheckFittedBlink(EnAnAnimation animation, EnAnFace face, EnAnEyes resting) {
    EnAn actor = { 0 };
    actor.animIndex = animation;
    actor.faceIndex = face;
    actor.eyeTexIndex = resting;
    actor.eyeTimer = 1;

    for (int i = 0; i < 2; ++i) {
        const int wait = actor.eyeTimer;
        for (int tick = 0; tick < wait; ++tick) {
            EnAn_UpdateFace(&actor);
        }
        assert(actor.eyeTexIndex == ENAN_EYES_HALF1);
        EnAn_UpdateFace(&actor);
        assert(actor.eyeTexIndex == ENAN_EYES_CLOSED);
        EnAn_UpdateFace(&actor);
        assert(actor.eyeTexIndex == ENAN_EYES_HALF2);
        EnAn_UpdateFace(&actor);
        assert(actor.eyeTexIndex == resting && actor.eyeTimer == 30);
    }
}

static void CheckEyeStates(void) {
    alternateAssets = true;
    fittedEyes = true;
    CheckFittedBlink(ENAN_ANIM_WALK, ENAN_FACE_0, ENAN_EYES_OPEN);
    CheckFittedBlink(ENAN_ANIM_UMBRELLA_WALK, ENAN_FACE_2, ENAN_EYES_SAD);
    CheckFittedBlink(ENAN_ANIM_UMBRELLA_SIT, ENAN_FACE_2, ENAN_EYES_SAD);
    CheckFittedBlink(ENAN_ANIM_SIT, ENAN_FACE_8, ENAN_EYES_COMFORT);

    EnAn actor = { 0 };
    actor.animIndex = ENAN_ANIM_UMBRELLA_CRY;
    actor.faceIndex = ENAN_FACE_4;
    for (int i = 0; i < 120; ++i) {
        EnAn_UpdateFace(&actor);
        assert(actor.eyeTexIndex == ENAN_EYES_CLOSED && actor.mouthTexIndex == ENAN_MOUTH_OPEN);
    }
    actor.animIndex = ENAN_ANIM_UMBRELLA_SIT;
    actor.faceIndex = ENAN_FACE_2;
    EnAn_UpdateFace(&actor);
    assert(actor.eyeTexIndex == ENAN_EYES_HALF2);
    EnAn_UpdateFace(&actor);
    assert(actor.eyeTexIndex == ENAN_EYES_SAD);

    actor.faceIndex = ENAN_FACE_7;
    actor.eyeTimer = 1;
    EnAn_UpdateFace(&actor);
    assert(actor.eyeTexIndex == ENAN_EYES_HALF1);
    for (int i = 0; i < 80; ++i) {
        EnAn_UpdateFace(&actor);
        assert(actor.eyeTexIndex == ENAN_EYES_RELIEVED_CLOSED);
    }

    fittedEyes = false;
    actor.faceIndex = ENAN_FACE_2;
    actor.eyeTexIndex = ENAN_EYES_SAD;
    actor.stateFlags = ENAN_STATE_UPDATE_EYES;
    actor.eyeTimer = 0;
    EnAn_UpdateFace(&actor);
    assert(actor.eyeTexIndex == ENAN_EYES_SAD && actor.eyeTimer == 0);
    alternateAssets = false;
}

int main(void) {
    CheckEyeStates();
    puts("PASS fitted blinks while walking and sitting, with held relief and crying eyes");
    static PlayState play;
    static GraphicsContext graphics;
    EnAn actor = { 0 };
    sCurrentMatrix = sMatrixStack = matrixStack;
    play.state.gfxCtx = &graphics;
    actor.scheduleResult = ANJU_SCH_LAUNDRY_POOL_SIT;
    actor.stateFlags = ENAN_STATE_DRAW_UMBRELLA;
    actor.actor.objectSlot = 0;
    actor.an2ObjectSlot = 1;
    actor.actor.scale = (Vec3f){ .01f, .01f, .01f };
    actor.fittedTearUpdateFrame = (u32)-1;
    play.viewProjectionMtxF.xx = .01f;
    play.viewProjectionMtxF.yy = .01f;
    play.viewProjectionMtxF.zz = .01f;
    play.viewProjectionMtxF.ww = 1.f;

    CheckRoute(&actor, &play, ENAN_ANIM_IDLE, false, ANJU_RIG_MOTION_IDLE);
    CheckRoute(&actor, &play, ENAN_ANIM_IDLE_MORPH, false, ANJU_RIG_MOTION_IDLE);
    CheckRoute(&actor, &play, ENAN_ANIM_SIT_MORPH, false, ANJU_RIG_MOTION_SIT);
    CheckRoute(&actor, &play, ENAN_ANIM_BOW, false, ANJU_RIG_MOTION_BOW);
    CheckRoute(&actor, &play, ENAN_ANIM_WALK2, false, ANJU_RIG_MOTION_WALK);
    CheckRoute(&actor, &play, ENAN_ANIM_SITTING_IN_DISBELIEF, false, ANJU_RIG_MOTION_SITTING_IN_DISBELIEF);
    CheckRoute(&actor, &play, ENAN_ANIM_LOOK_UP_LOOP, false, ANJU_RIG_MOTION_LOOK_UP_LOOP);
    CheckRoute(&actor, &play, ENAN_ANIM_BROOM_SWEEP, false, ANJU_RIG_MOTION_BROOM_SWEEP);
    CheckStop(&actor, &play, false, 150);
    CheckStop(&actor, &play, true, UINT32_MAX - 3);
    CheckRoute(&actor, &play, ENAN_ANIM_UMBRELLA_IDLE, true, ANJU_RIG_MOTION_UMBRELLA_IDLE);
    CheckRoute(&actor, &play, ENAN_ANIM_UMBRELLA_WALK, true, ANJU_RIG_MOTION_RAIN);
    CheckRoute(&actor, &play, ENAN_ANIM_UMBRELLA_SIT, true, ANJU_RIG_MOTION_UMBRELLA_SIT);
    CheckRoute(&actor, &play, ENAN_ANIM_UMBRELLA_CRY, true, ANJU_RIG_MOTION_UMBRELLA_CRY);

    /* Crying alone is insufficient if the fitted draw was not active. */
    TickRange(&actor, &play, 1, 30);
    assert(sampleCount == 0);

    fittedDraw = true;
    CheckFittedHead(&actor, &play);
    TickRange(&actor, &play, 30, 150);
    const unsigned countWhileCrying = sampleCount;
    assert(countWhileCrying == 20);
    for (unsigned i = 1; i < countWhileCrying; ++i) {
        assert(samples[i].frame - samples[i - 1].frame == 6);
        const f32 eyeOffset = samples[i].particle.pos.x - (f32)samples[i].frame * .03f;
        const f32 previousEyeOffset = samples[i - 1].particle.pos.x - (f32)samples[i - 1].frame * .03f;
        assert(eyeOffset * previousEyeOffset < 0.f);
    }

    play.viewProjectionMtxF.xw = 3.f;
    TickRange(&actor, &play, 150, 170);
    assert(sampleCount == countWhileCrying);

    play.viewProjectionMtxF.xw = 0.f;
    play.pauseCtx.state = PAUSE_STATE_MAIN;
    TickRange(&actor, &play, 170, 190);
    assert(sampleCount == countWhileCrying);

    play.pauseCtx.state = PAUSE_STATE_OFF;
    actor.animIndex = ENAN_ANIM_UMBRELLA_IDLE;
    TickRange(&actor, &play, 190, 220);
    assert(sampleCount == countWhileCrying);

    actor.animIndex = ENAN_ANIM_UMBRELLA_CRY;
    actor.forceDraw = true;
    TickRange(&actor, &play, 220, 240);
    assert(sampleCount == countWhileCrying);

    actor.forceDraw = false;
    actor.scheduleResult = ANJU_SCH_NONE;
    TickRange(&actor, &play, 240, 260);
    assert(sampleCount == countWhileCrying);

    actor.scheduleResult = ANJU_SCH_LAUNDRY_POOL_SIT;
    actor.an2ObjectSlot = OBJECT_SLOT_NONE;
    TickRange(&actor, &play, 260, 280);
    assert(sampleCount == countWhileCrying);

    actor.an2ObjectSlot = 1;
    Tick(&actor, &play, 280);
    assert(sampleCount == countWhileCrying + 1);
    assert(samples[sampleCount - 1].particle.pos.x < headPosition.x);
    puts("PASS native Anju actor motion routes, dry and rain stops, and fitted head attachment");
    printf("PASS tear cadence and lifecycle: %u native bubble requests over 120 crying frames\n", countWhileCrying);
    return 0;
}
