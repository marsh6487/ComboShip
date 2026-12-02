#include "static_story_idle.h"

#include <math.h>
#include <string.h>

#include "objects/object_ma2/object_ma2.h"
#include "objects/object_os_anime/object_os_anime.h"
#include "overlays/actors/ovl_En_Ma2/z_en_ma2.h"
#include "soh/Enhancements/cosmetics/NativeNpcPose.h"
#include "soh/Enhancements/cosmetics/YoungFadoNpc.h"
#include "soh/ResourceManagerHelpers.h"
#include "z_en_viewer.h"

enum {
    KOKIRI_TORSO = 8,
    KOKIRI_HEAD = 15,
    KOKIRI_JOINT_COUNT = 16,
    IDLE_PERIOD = 160,
};

typedef struct {
    const char* path;
    u8 jointCount;
    u8 breathJoint;
    u8 headJoint;
    s16 breath;
    s16 glance;
} StaticStoryIdlePose;

/* Motion is in binary angles. Where a hand touches the torso or lap, only the
 * head moves. The head-on-hand pose carries the head and hand on the torso. */
static const StaticStoryIdlePose sHeldPoses[] = {
    [STATIC_ANIM_KOKIRI_HANDS_HIPS] = { gKokiriStandingHandsOnHipsAnim, KOKIRI_JOINT_COUNT, KOKIRI_HEAD, KOKIRI_HEAD,
                                        72, 96 },
    [STATIC_ANIM_KOKIRI_SITTING_HEAD_HAND] = { gKokiriSittingHeadOnHandAnim, KOKIRI_JOINT_COUNT, KOKIRI_TORSO,
                                               KOKIRI_HEAD, 64, 0 },
    [STATIC_ANIM_KOKIRI_SITTING_CROSSED_LEGS] = { gKokiriSittingCrossedLegsAnim, KOKIRI_JOINT_COUNT, KOKIRI_TORSO,
                                                  KOKIRI_HEAD, 91, 112 },
    [STATIC_ANIM_KOKIRI_SITTING_CROSSED_ARMS_LEGS] = { gKokiriSittingCrossedArmsLegsAnim, KOKIRI_JOINT_COUNT,
                                                       KOKIRI_HEAD, KOKIRI_HEAD, 68, 106 },
    [STATIC_ANIM_ADULT_MALON_BASKET] = { gMalonAdultStandStillAnim, MALON_ADULT_LIMB_MAX, MALON_ADULT_HEAD_LIMB,
                                         MALON_ADULT_HEAD_LIMB, 64, 101 },
};

static bool StaticStoryIdle_IsHeld(const EnViewer* this, const StaticStoryPoseDescriptor* pose,
                                   const StaticStoryIdlePose* motion) {
    const SkelAnime* skel = &this->skin.skelAnime;
    AnimationHeader* requested = skel->animation;
    if (requested == NULL || skel->jointTable == NULL || skel->limbCount != motion->jointCount ||
        skel->mode > ANIMMODE_LOOP_INTERP || skel->morphWeight != 0.0f || !ResourceMgr_OTRSigCheck((char*)requested)) {
        return false;
    }

    bool privateFado = this->staticState.type == STATIC_STORY_ACTOR_FADO &&
                       pose->animation == STATIC_ANIM_KOKIRI_SITTING_CROSSED_ARMS_LEGS &&
                       strcmp((const char*)requested, sYoungFadoNpcSeated5Anim) == 0;
    if (strcmp((const char*)requested, motion->path) != 0 && !privateFado) {
        return false;
    }

    AnimationHeader* clip = NativeNpcPose_ResolveAnimation(skel, requested);
    if (clip != NULL && ResourceMgr_OTRSigCheck((char*)clip)) {
        clip = (AnimationHeader*)ResourceMgr_LoadAnimByName((const char*)clip);
    }
    if (clip == NULL || clip->common.frameCount != 2 || clip->frameData == NULL || clip->jointIndices == NULL) {
        return false;
    }

    Vec3s first[MALON_ADULT_LIMB_MAX];
    Vec3s second[MALON_ADULT_LIMB_MAX];
    SkelAnime_GetFrameData(clip, 0, motion->jointCount, first);
    SkelAnime_GetFrameData(clip, 1, motion->jointCount, second);
    return memcmp(first, second, motion->jointCount * sizeof(*first)) == 0;
}

void StaticStoryIdle_Update(EnViewer* this, const StaticStoryPoseDescriptor* pose, float nativeFrames) {
    if (pose->animation >= ARRAY_COUNT(sHeldPoses) || sHeldPoses[pose->animation].path == NULL) {
        return;
    }
    const StaticStoryIdlePose* motion = &sHeldPoses[pose->animation];
    if (!StaticStoryIdle_IsHeld(this, pose, motion)) {
        this->staticState.heldIdleFrame = 0.0f;
        return;
    }

    /* Update follows the animation sample and track target, once per game
     * tick. A full period is eight seconds at the native 20 Hz rate. */
    float frame = fmodf(this->staticState.heldIdleFrame + nativeFrames, IDLE_PERIOD);
    this->staticState.heldIdleFrame = frame;
    float angle = frame * (6.283185307179586f / IDLE_PERIOD);
    Vec3s* joints = this->skin.skelAnime.jointTable;
    joints[motion->breathJoint].z += (s16)(sinf(2.0f * angle) * motion->breath);
    if (!this->staticState.tracking && motion->glance != 0) {
        float glance = sinf(angle);
        joints[motion->headJoint].x += (s16)(glance * glance * glance * motion->glance);
    }
}
