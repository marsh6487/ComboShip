// Included by each host's player compilation unit after its native declarations.
#include "RagDollPose.h"

#ifdef LINK_RAG_DOLL_HOST_MM
#define LINK_LIMB_LEFT(name) PLAYER_LIMB_LEFT_##name
#define LINK_LIMB_RIGHT(name) PLAYER_LIMB_RIGHT_##name
#else
#define LINK_LIMB_LEFT(name) PLAYER_LIMB_L_##name
#define LINK_LIMB_RIGHT(name) PLAYER_LIMB_R_##name
#endif

static const RagDollJoint sLinkRagDollJoints[] = {
    { PLAYER_LIMB_ROOT, RAG_DOLL_X, -85 },     { PLAYER_LIMB_ROOT, RAG_DOLL_Z, 49 },
    { PLAYER_LIMB_HEAD, RAG_DOLL_Z, -29 },
    { LINK_LIMB_LEFT(SHOULDER), RAG_DOLL_Z, 94 }, { LINK_LIMB_RIGHT(SHOULDER), RAG_DOLL_Z, -82 },
    { LINK_LIMB_LEFT(FOREARM), RAG_DOLL_Z, 72 },  { LINK_LIMB_RIGHT(FOREARM), RAG_DOLL_Z, -69 },
    { LINK_LIMB_LEFT(THIGH), RAG_DOLL_Z, -64 },   { LINK_LIMB_RIGHT(THIGH), RAG_DOLL_Z, 57 },
    { LINK_LIMB_LEFT(SHIN), RAG_DOLL_Z, 72 },     { LINK_LIMB_RIGHT(SHIN), RAG_DOLL_Z, -44 },
};
#undef LINK_LIMB_LEFT
#undef LINK_LIMB_RIGHT
static RagDollState sLinkRagDoll;
static PlayState* sLinkRagDollPlay;
static Player* sLinkRagDollPlayer;
static float sLinkRagDollLandingBlend;

static int LinkRagDoll_Begin(PlayState* play, Player* player, int defaultFall, float floorDistance) {
    if (player != GET_PLAYER(play))
        return 0;
    if (play != sLinkRagDollPlay || player != sLinkRagDollPlayer) {
        sLinkRagDoll.active = 0;
        sLinkRagDollPlay = play;
        sLinkRagDollPlayer = player;
    }
    const int voidOut = gSaveContext.respawnFlag == 1 &&
                        (play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF);
    if (!CVarGetInteger(RAG_DOLL_CVAR, 0) || player->skelAnime.limbCount < PLAYER_LIMB_MAX - 1 ||
        player->skelAnime.jointTable == NULL ||
        !RagDoll_LinkFalling(defaultFall, player->actor.bgCheckFlags & BGCHECKFLAG_GROUND,
                             player->fallDistance, player->actor.velocity.y, voidOut)) {
        sLinkRagDoll.active = 0;
        return 0;
    }
    float side = Math_SinS((int16_t)((uint16_t)player->actor.world.rot.y - (uint16_t)player->actor.shape.rot.y));
    RagDoll_Step(&sLinkRagDoll, play->gameplayFrames, player->skelAnime.jointTable, sLinkRagDollJoints,
                 ARRAY_COUNT(sLinkRagDollJoints), 0, player->actor.velocity.y, side, voidOut ? 1.43f : 1.17f);
    sLinkRagDollLandingBlend = voidOut ? 1.f : RagDoll_Clamp(floorDistance / 48.f, 0.f, 1.f);
    return 1;
}

#ifdef LINK_RAG_DOLL_HOST_MM
static s32 LinkRagDoll_Override(PlayState* play, s32 limb, Gfx** display, Vec3f* pos, Vec3s* rot, Actor* actor) {
#else
static s32 LinkRagDoll_Override(PlayState* play, s32 limb, Gfx** display, Vec3f* pos, Vec3s* rot, void* actor) {
#endif
    const s32 skipped = Player_OverrideLimbDrawGameplayDefault(play, limb, display, pos, rot, actor);
    if (!skipped && (void*)actor == (void*)sLinkRagDollPlayer && play == sLinkRagDollPlay) {
        for (size_t i = 0; i < ARRAY_COUNT(sLinkRagDollJoints); ++i) {
            const RagDollJoint* joint = &sLinkRagDollJoints[i];
            if (joint->limb == limb)
                RagDoll_Add(rot, joint->axis, sLinkRagDoll.angle[i] * sLinkRagDollLandingBlend);
        }
    }
    return skipped;
}
