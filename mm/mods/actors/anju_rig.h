#pragma once

#include "z64animation.h"

#define ANJU_RIG_POSE_LIMBS 20
#define ANJU_RIG_POSE_FRAMES 22

typedef enum AnjuRigMotion {
    ANJU_RIG_MOTION_NONE,
    ANJU_RIG_MOTION_WALK,
    ANJU_RIG_MOTION_RAIN,
    ANJU_RIG_MOTION_IDLE,
    ANJU_RIG_MOTION_BOW,
    ANJU_RIG_MOTION_SIT,
    ANJU_RIG_MOTION_SITTING_IN_DISBELIEF,
    ANJU_RIG_MOTION_LOOK_UP_LOOP,
    ANJU_RIG_MOTION_BROOM_SWEEP,
    ANJU_RIG_MOTION_UMBRELLA_IDLE,
    ANJU_RIG_MOTION_UMBRELLA_SIT,
    ANJU_RIG_MOTION_UMBRELLA_CRY,
    ANJU_RIG_MOTION_STOP,
    ANJU_RIG_MOTION_RAIN_STOP,
} AnjuRigMotion;

typedef struct AnjuRigDrawOptions {
    const char* skeletonPath;
    s32 headLimb;
    s32 skirtLimb;
    s32 eyeIndex;
    AnjuRigMotion motion;
    bool rain;
    s32 transitionFrame;
} AnjuRigDrawOptions;

typedef struct AnjuRigFrame {
    Gfx* head;
    Gfx* weightedHead;
    Gfx* skirt;
    Gfx* weightedSkirt;
    Gfx* fittedBody;
    struct {
        Vec3s position;
        Vec3s rotation;
    } limbs[ANJU_RIG_POSE_LIMBS];
} AnjuRigFrame;

#ifdef __cplusplus
extern "C" {
#endif

void AnjuRig_LoadFrame(AnjuRigFrame* frame, const SkelAnime* skelAnime, const AnjuRigDrawOptions* options);
bool AnjuRig_IsFittedPoseActive(void);
void AnjuRig_Draw(struct PlayState* play, SkelAnime* skelAnime, PostLimbDrawOpa postLimbDraw,
                  TransformLimbDrawOpa transformLimbDraw, struct Actor* actor, const AnjuRigDrawOptions* options);

#ifdef __cplusplus
}
#endif
