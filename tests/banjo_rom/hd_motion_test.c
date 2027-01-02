#include <assert.h>
#include <stdio.h>

#include "BanjoHdMotion.h"

static void CheckWireLayout(void) {
    const uint8_t meshBytes[] = { 'B', 'H', 'D', '1', 1, 0, 0, 0, 0xfe, 0xff, 12, 0 };
    const uint8_t clipBytes[] = {
        2, 0, 0, 0, 1, 0, 0, 0,
        1, 0, 2, 0, 3, 0, 255, 255, 255, 255,
        0xff, 0xff, 5, 0, 9, 0, 160, 255, 255, 255,
    };
    BanjoHdMesh mesh = { 0 };
    BanjoHdClip clip = { 0 };
    assert(!BanjoHdReadMesh(&mesh, meshBytes, sizeof(meshBytes) - 1));
    assert(BanjoHdReadMesh(&mesh, meshBytes, sizeof(meshBytes)) && mesh.count == 1);
    assert(BanjoHdS16(mesh.uvs) == -2 && BanjoHdS16(mesh.uvs + 2) == 12);
    assert(!BanjoHdReadClip(&clip, clipBytes, sizeof(clipBytes), 2));
    assert(!BanjoHdReadClip(&clip, clipBytes, sizeof(clipBytes) - 1, mesh.count));
    assert(BanjoHdReadClip(&clip, clipBytes, sizeof(clipBytes), mesh.count));
    BanjoHdSample midpoint = BanjoHdSampleClip(&clip, mesh.count, .5f);
    assert(BanjoHdS16(midpoint.a) == 1 && BanjoHdS16(midpoint.b) == -1 && midpoint.blend == .5f);
    BanjoHdSample end = BanjoHdSampleClip(&clip, mesh.count, 1.0f);
    assert(end.a == end.b && BanjoHdS16(end.a + 4) == 9 && end.blend == 0.0f);
    BanjoHdClip socket = { 0 };
    assert(!BanjoHdReadCarrySocket(&socket, clipBytes, sizeof(clipBytes), 3, NULL));
    assert(!BanjoHdReadCarrySocket(&socket, clipBytes, sizeof(clipBytes), 2, midpoint.a));
    assert(BanjoHdReadCarrySocket(&socket, clipBytes, sizeof(clipBytes), 2, end.a));
    assert(socket.samples == clip.samples && socket.count == 2);
}

static void CheckCarryPoses(void) {
    assert(BanjoActionBasePose(BANJO_ACTION_CARRY_LIFT) == POSE_CARRY_IDLE);
    assert(BanjoActionBasePose(BANJO_ACTION_CARRY_DROP) == POSE_CARRY_IDLE);
    assert(BanjoActionBasePose(BANJO_ACTION_CARRY_WALK) == POSE_CARRY_WALK);
    assert(BanjoActionBasePose(BANJO_ACTION_CARRY_THROW) == POSE_CARRY_THROW);
    assert(BanjoActionClipPhase(POSE_CARRY_IDLE, BANJO_ACTION_CARRY_LIFT, .5f) == 0.0f);
    assert(BanjoActionClipPhase(POSE_CARRY_IDLE, BANJO_ACTION_CARRY_DROP, .5f) == 0.0f);
    assert(BanjoActionClipPhase(POSE_CARRY_IDLE, BANJO_ACTION_CARRY_IDLE, .5f) == .5f);
    assert(BanjoActionClipPhase(POSE_CARRY_WALK, BANJO_ACTION_CARRY_WALK, .9f) == .9f);
    assert(BanjoActionClipPhase(POSE_CARRY_THROW, BANJO_ACTION_CARRY_THROW, .35f) == .35f);
    assert(BanjoActionClipPhase(POSE_CARRY_THROW, BANJO_ACTION_CARRY_THROW, 1.3f) == 1.0f);
    assert(fabsf(BanjoCarryLoopAdvance(BANJO_ACTION_CARRY_IDLE, 0.0f, 0.0f, .6f) - .5f) < 1e-6f);
    assert(fabsf(BanjoCarryLoopAdvance(BANJO_ACTION_CARRY_WALK, .75f, .6f, .42f) - .25f) < 1e-6f);
    assert(fabsf(BanjoCarryLoopAdvance(BANJO_ACTION_CARRY_WALK, .75f, 6.0f, .2f) - .25f) < 1e-6f);
    assert(BanjoGaitCrossedContact(POSE_CARRY_WALK, false, .39f, .41f));
    assert(BanjoGaitCrossedContact(POSE_CARRY_WALK, true, .89f, .91f));
    assert(!BanjoGaitCrossedContact(POSE_CARRY_WALK, true, .91f, .01f));
    assert(!BanjoGaitCrossedContact(POSE_CARRY_IDLE, true, .39f, .41f));
}

static void CheckRigClipEndpoints(void) {
    const uint8_t idle[BANJO_HD_VERTEX_BYTES] = { 1, 0, 3, 0, 4, 0, 160, 130, 120, 255 };
    uint8_t crouch[BANJO_HD_HEADER_BYTES + 2 * BANJO_HD_VERTEX_BYTES] = { 2, 0, 0, 0, 1 };
    memcpy(crouch + BANJO_HD_HEADER_BYTES, idle, sizeof(idle));
    memcpy(crouch + BANJO_HD_HEADER_BYTES + BANJO_HD_VERTEX_BYTES, idle, sizeof(idle));
    crouch[BANJO_HD_HEADER_BYTES + BANJO_HD_VERTEX_BYTES + 2] = 2;
    BanjoHdClip clip;
    assert(BanjoHdReadClip(&clip, crouch, sizeof(crouch), 1));
    assert(BanjoHdClipMatchesEndpoints(&clip, 1, idle, NULL));
    assert(!BanjoHdClipMatchesEndpoints(&clip, 1, idle, idle));
    const uint8_t* held = clip.samples + BANJO_HD_VERTEX_BYTES;

    uint8_t egg[BANJO_HD_HEADER_BYTES + 3 * BANJO_HD_VERTEX_BYTES] = { 3, 0, 0, 0, 1 };
    memcpy(egg + BANJO_HD_HEADER_BYTES, held, BANJO_HD_VERTEX_BYTES);
    memcpy(egg + BANJO_HD_HEADER_BYTES + 2 * BANJO_HD_VERTEX_BYTES, held, BANJO_HD_VERTEX_BYTES);
    assert(BanjoHdReadClip(&clip, egg, sizeof(egg), 1));
    assert(BanjoHdClipMatchesEndpoints(&clip, 1, held, held));
    egg[BANJO_HD_HEADER_BYTES + 6]--;
    assert(!BanjoHdClipMatchesEndpoints(&clip, 1, held, held));
    egg[BANJO_HD_HEADER_BYTES + 6]++;
    egg[BANJO_HD_HEADER_BYTES + 2 * BANJO_HD_VERTEX_BYTES + 6]--;
    assert(!BanjoHdClipMatchesEndpoints(&clip, 1, held, held));
}

static void CheckBlink(BanjoPose pose, uint32_t start, bool kazooie) {
    const uint32_t period = kazooie ? 127 : 113;
    const uint8_t expected[] = { 0, 1, 2, 3, 3, 2, 1, 0 };
    for (uint32_t cycle = 0; cycle < 2; ++cycle) {
        for (uint32_t i = 0; i < sizeof(expected); ++i) {
            const uint32_t frame24 = cycle * period + start + i - 1;
            const uint32_t ticks60 = (frame24 * 5 + 1) / 2;
            assert(BanjoHdBlink(pose, ticks60, kazooie) == expected[i]);
        }
    }
}

static void CheckActionPoses(void) {
    assert(BanjoActionBasePose(BANJO_ACTION_JUMP) == POSE_JUMP);
    assert(BanjoActionClipPhase(POSE_JUMP, BANJO_ACTION_JUMP, 0.3f) == 0.3f);
    assert(BanjoActionClipPhase(POSE_JUMP, BANJO_ACTION_JUMP, 0.5042f) == 0.5042f);
    assert(BanjoActionClipPhase(POSE_JUMP, BANJO_ACTION_JUMP, 0.6667f) == 0.6667f);
    assert(BanjoActionClipPhase(POSE_JUMP, BANJO_ACTION_JUMP, 1.1f) == 1.0f);
    assert(BanjoActionClipPhase(POSE_IDLE, BANJO_ACTION_JUMP, 0.5042f) == 0.0f);
    assert(BanjoActionBasePose(BANJO_ACTION_ROLL) == POSE_ROLL);
    assert(BanjoHdMissingActionClipPose(POSE_ROLL, BANJO_ACTION_ROLL, true) == POSE_JUMP);
    assert(BanjoHdMissingActionClipPose(POSE_FLAP_ENTER, BANJO_ACTION_FLAP_ENTER, true) == POSE_TROT);
    assert(BanjoHdMissingActionClipPose(POSE_FLAP, BANJO_ACTION_FLAP, false) == POSE_JUMP);
    for (BanjoActionPose flip = BANJO_ACTION_FLIP_ENTER; flip <= BANJO_ACTION_FLIP_LAND_TUCKED; ++flip) {
        const BanjoPose pose = BanjoActionBasePose(flip);
        assert(BanjoHdMissingActionClipPose(pose, flip, true) == POSE_JUMP);
        assert(BanjoHdMissingActionClipPose(pose, flip, false) == POSE_JUMP);
    }
    assert(BanjoHdMissingActionClipPose(POSE_CARRY_IDLE, BANJO_ACTION_CARRY_IDLE, true) == POSE_CARRY_IDLE);
    assert(BanjoHdMissingActionClipPose(POSE_JUMP, BANJO_ACTION_JUMP, true) == POSE_JUMP);
    assert(BanjoActionClipPhase(POSE_ROLL, BANJO_ACTION_ROLL, -0.1f) == 0.0f);
    assert(BanjoActionClipPhase(POSE_ROLL, BANJO_ACTION_ROLL, 0.5f) == 0.5f);
    assert(BanjoActionClipPhase(POSE_ROLL, BANJO_ACTION_ROLL, 1.1f) == 1.0f);
    assert(BanjoActionClipPhase(POSE_JUMP, BANJO_ACTION_ROLL, 0.0f) == 0.0f);
    assert(BanjoActionClipPhase(POSE_JUMP, BANJO_ACTION_ROLL, 0.5f) == 0.2f);
    assert(BanjoActionClipPhase(POSE_JUMP, BANJO_ACTION_ROLL, 1.0f) == 0.0f);
    assert(BanjoActionBasePose(BANJO_ACTION_CROUCH) == POSE_IDLE);
    assert(BanjoActionBasePose(BANJO_ACTION_EGG) == POSE_IDLE);

    const BanjoActionMotion crouch = BanjoActionGetMotion(BANJO_ACTION_CROUCH, 1.0f, 1.6f);
    float crouchedFoot[] = { 0.14f, 0.0f, 0.23f };
    float crouchedMuzzle[] = { 0.0f, 1.28f, 0.60f };
    float crouchedCrown[] = { 0.0f, 1.53f, 0.51f };
    float crouchedKnee[] = { 0.14f, 0.32f, 0.23f };
    BanjoActionPoseVertex(&crouch, crouchedFoot);
    BanjoActionPoseVertex(&crouch, crouchedMuzzle);
    BanjoActionPoseVertex(&crouch, crouchedCrown);
    BanjoActionPoseVertex(&crouch, crouchedKnee);
    assert(crouchedFoot[1] == 0.0f && crouchedFoot[2] == 0.23f);
    assert(crouchedMuzzle[1] > 0.0f && fabsf(crouchedMuzzle[1] - crouchedKnee[1]) < 0.04f);
    assert(crouchedMuzzle[2] > crouchedKnee[2]);
    assert(fabsf(hypotf(crouchedCrown[1] - crouchedMuzzle[1], crouchedCrown[2] - crouchedMuzzle[2]) -
                 hypotf(0.25f, -0.09f)) < 1e-5f);

    const BanjoActionMotion egg = BanjoActionGetMotion(BANJO_ACTION_EGG, 0.5f, 1.6f);
    const BanjoActionMotion recover = BanjoActionGetMotion(BANJO_ACTION_EGG, 1.0f, 1.6f);
    float eggMuzzle[] = { 0.0f, 1.28f, 0.60f };
    float recoveredMuzzle[] = { 0.0f, 1.28f, 0.60f };
    BanjoActionPoseVertex(&egg, eggMuzzle);
    BanjoActionPoseVertex(&recover, recoveredMuzzle);
    assert(eggMuzzle[1] > crouchedMuzzle[1] && eggMuzzle[1] - crouchedMuzzle[1] < 0.15f);
    assert(memcmp(recoveredMuzzle, crouchedMuzzle, sizeof(recoveredMuzzle)) == 0);

    const BanjoActionMotion roll = BanjoActionGetMotion(BANJO_ACTION_ROLL, 0.5f, 1.6f);
    float rolledFoot[] = { 0.14f, 0.0f, 0.23f };
    float rolledHead[] = { 0.0f, 1.6f, 0.0f };
    BanjoActionPoseVertex(&roll, rolledFoot);
    BanjoActionPoseVertex(&roll, rolledHead);
    assert(rolledFoot[1] > rolledHead[1] && rolledFoot[1] - rolledHead[1] < 1.0f);
}

static void CheckAerialAndForwardPoses(void) {
    const float height = 1.6f;
    const BanjoActionMotion shot = BanjoActionGetMotion(BANJO_ACTION_EGG_FORWARD, 0.5f, height);
    const BanjoActionMotion reset = BanjoActionGetMotion(BANJO_ACTION_EGG_FORWARD, 1.0f, height);
    assert(BanjoActionAnchorsToGround(BANJO_ACTION_EGG_FORWARD));
    assert(BanjoActionBasePose(BANJO_ACTION_EGG_FORWARD) == POSE_IDLE);
    assert(BanjoActionClipPhase(POSE_IDLE, BANJO_ACTION_EGG_FORWARD, 0.5f) == 0.0f);
    const BanjoActionMotion crouch = BanjoActionGetMotion(BANJO_ACTION_CROUCH, 1.0f, height);
    float shotBody[] = { 0.14f, 1.20f, 0.20f };
    float crouchedBody[] = { 0.14f, 1.20f, 0.20f };
    BanjoActionPoseVertex(&shot, shotBody);
    BanjoActionPoseVertex(&crouch, crouchedBody);
    assert(memcmp(shotBody, crouchedBody, sizeof(shotBody)) == 0);
    assert(reset.crouch == shot.crouch && reset.leanSin == shot.leanSin);
    assert(BanjoActionPeck(0.0f).amount == 0.0f && BanjoActionPeck(1.0f).amount == 0.0f);
    assert(BanjoActionPeck(0.5f).extension == 1.0f && BanjoActionPeck(15.0f / 28.0f).extension > 0.99f);
    assert(BanjoActionHandsCoverHead(BANJO_ACTION_CROUCH, 0.0f) == 0.0f);
    assert(BanjoActionHandsCoverHead(BANJO_ACTION_CROUCH, 0.5f) == 0.5f);
    assert(BanjoActionHandsCoverHead(BANJO_ACTION_CROUCH, 1.0f) == 1.0f);
    assert(BanjoActionHandsCoverHead(BANJO_ACTION_ROLL, 0.5f) == 0.0f);
    for (BanjoActionPose egg = BANJO_ACTION_EGG; egg <= BANJO_ACTION_EGG_FORWARD; ++egg) {
        assert(BanjoActionHandsCoverHead(egg, 0.0f) == 1.0f);
        assert(BanjoActionHandsCoverHead(egg, 14.0f / 28.0f) == 0.0f);
        assert(BanjoActionHandsCoverHead(egg, 15.0f / 28.0f) == 0.0f);
        assert(BanjoActionHandsCoverHead(egg, 0.90f) > 0.5f);
        assert(BanjoActionHandsCoverHead(egg, 1.0f) == 1.0f);
    }

    assert(BanjoActionUsesWings(BANJO_ACTION_FLAP) && BanjoActionUsesWings(BANJO_ACTION_FLIGHT));
    assert(BanjoActionBasePose(BANJO_ACTION_FLAP_ENTER) == POSE_FLAP_ENTER);
    assert(BanjoActionBasePose(BANJO_ACTION_FLAP) == POSE_FLAP);
    assert(BanjoActionBasePose(BANJO_ACTION_FLIP_ENTER) == POSE_FLIP_ENTER);
    assert(BanjoActionBasePose(BANJO_ACTION_FLIP_HOLD) == POSE_FLIP_HOLD);
    assert(BanjoActionBasePose(BANJO_ACTION_FLIP_EXIT) == POSE_FLIP_EXIT);
    assert(BanjoActionBasePose(BANJO_ACTION_FLIP_LAND) == POSE_FLIP_ENTER);
    assert(BanjoActionBasePose(BANJO_ACTION_FLIP_LAND_TUCKED) == POSE_FLIP_LAND_TUCKED);
    assert(BanjoActionClipPhase(POSE_FLAP_ENTER, BANJO_ACTION_FLAP_ENTER, .9f) == .9f);
    assert(BanjoActionClipPhase(POSE_FLAP, BANJO_ACTION_FLAP, .57f) == .57f);
    assert(BanjoActionClipPhase(POSE_FLIP_ENTER, BANJO_ACTION_FLIP_ENTER, .7866f) == .7866f);
    assert(BanjoActionClipPhase(POSE_FLIP_ENTER, BANJO_ACTION_FLIP_LAND, .8566f) == .8566f);
    assert(BanjoActionClipPhase(POSE_FLIP_ENTER, BANJO_ACTION_FLIP_LAND_TUCKED, .8566f) == .8566f);
    assert(BanjoActionClipPhase(POSE_FLIP_LAND_TUCKED, BANJO_ACTION_FLIP_LAND_TUCKED, .8566f) == 0.0f);
    assert(fabsf(BanjoActionClipPhase(POSE_FLIP_LAND_TUCKED, BANJO_ACTION_FLIP_LAND_TUCKED, .9283f) - .5f) < 1e-6f);
    assert(BanjoActionClipPhase(POSE_FLIP_LAND_TUCKED, BANJO_ACTION_FLIP_LAND_TUCKED, 1.0f) == 1.0f);
    const float inverted = (BANJO_FLIP_LAUNCH_PHASE + BANJO_FLIP_HOLD_PHASE) * 0.5f;
    assert(BanjoActionGetMotion(BANJO_ACTION_FLIP_ENTER, inverted, height).pitchCos < -0.99f);
    assert(BanjoActionAnchorsToGround(BANJO_ACTION_FLIP_LAND));
    const float flipReach = BanjoActionClipPhase(POSE_JUMP, BANJO_ACTION_FLIP_ENTER, 0.31f);
    const float flipTuck = BanjoActionClipPhase(POSE_JUMP, BANJO_ACTION_FLIP_ENTER, 0.48f);
    assert(flipReach > 0.60f && flipTuck < 0.30f);
    assert(BanjoFlipBodyPhase(BANJO_ACTION_FLIP_ENTER, 0.0f) < flipTuck);
    const float flipHold = BanjoFlipBodyPhase(BANJO_ACTION_FLIP_HOLD, 0.0f);
    assert(fabsf(BanjoFlipBodyPhase(BANJO_ACTION_FLIP_ENTER, BANJO_FLIP_HOLD_PHASE) - flipHold) < 1e-6f);
    assert(BanjoFlipBodyPhase(BANJO_ACTION_FLIP_HOLD, 1.0f) == flipHold);
    assert(BanjoFlipBodyPhase(BANJO_ACTION_FLIP_HOLD, 0.5f) > flipHold);
    assert(BanjoFlipBodyPhase(BANJO_ACTION_FLIP_EXIT, 0.0f) == flipHold);
    assert(BanjoFlipBodyPhase(BANJO_ACTION_FLIP_EXIT, 0.5f) > flipHold);
    assert(BanjoFlipBodyPhase(BANJO_ACTION_FLIP_LAND, BANJO_FLIP_LAND_START_PHASE) < 0.85f);
    assert(BanjoFlipBodyPhase(BANJO_ACTION_FLIP_LAND_TUCKED, 1.0f) == 1.0f);
    assert(BanjoActionUsesWings(BANJO_ACTION_DART) && !BanjoActionUsesWings(BANJO_ACTION_POUND));
    const float up = BanjoActionWingFlap(BANJO_ACTION_FLIGHT, 0.0f);
    const float down = BanjoActionWingFlap(BANJO_ACTION_FLIGHT, 0.5f);
    assert(up > down && fabsf(up - BanjoActionWingFlap(BANJO_ACTION_FLIGHT, 1.0f)) < 1e-6f);
    assert(BanjoActionWingFlap(BANJO_ACTION_FLAP, 0.0f) > BanjoActionWingFlap(BANJO_ACTION_FLAP, 0.25f));
    float raised[] = { 0.80f, 1.15f, 0.45f };
    float lowered[] = { 0.80f, 1.15f, 0.45f };
    float tucked[] = { 0.80f, 1.15f, 0.45f };
    float collar[] = { 0.15f, 1.15f, 0.45f };
    BanjoActionPoseWing(height, sinf(up), cosf(up), 0.0f, raised);
    BanjoActionPoseWing(height, sinf(down), cosf(down), 0.0f, lowered);
    const float dart = BanjoActionWingFlap(BANJO_ACTION_DART, 0.5f);
    BanjoActionPoseWing(height, sinf(dart), cosf(dart), 1.0f, tucked);
    BanjoActionPoseWing(height, sinf(up), cosf(up), 0.0f, collar);
    assert(raised[1] - lowered[1] > 0.4f);
    assert(tucked[0] < lowered[0] && tucked[2] < lowered[2]);
    assert(collar[0] == 0.15f && collar[1] == 1.15f && collar[2] == 0.45f);

    for (int sample = 0; sample <= 100; ++sample) {
        const float phase = sample / 100.0f;
        const BanjoActionMotion flight = BanjoActionGetMotion(BANJO_ACTION_FLIGHT, phase, height);
        const BanjoActionMotion dash = BanjoActionGetMotion(BANJO_ACTION_DART, phase, height);
        assert(flight.pitchCos > 0.98f && flight.pitchSin > -0.18f && flight.pitchSin < 0.0f);
        assert(dash.pitchCos > 0.98f && dash.pitchSin > -0.18f && dash.pitchSin < 0.06f);
    }

    assert(!BanjoActionAnchorsToGround(BANJO_ACTION_FLAP) && !BanjoActionAnchorsToGround(BANJO_ACTION_FLIGHT));
    assert(!BanjoActionAnchorsToGround(BANJO_ACTION_DART) && !BanjoActionAnchorsToGround(BANJO_ACTION_POUND));
    assert(BanjoActionAnchorsToGround(BANJO_ACTION_POUND_IMPACT) &&
           !BanjoActionAnchorsToGround(BANJO_ACTION_POUND_REBOUND));
    assert(BanjoActionAnchorsToGround(BANJO_ACTION_POUND_LAND));
    const BanjoActionMotion dive = BanjoActionGetMotion(BANJO_ACTION_POUND, 1.0f, height);
    const BanjoActionMotion impact = BanjoActionGetMotion(BANJO_ACTION_POUND_IMPACT, 0.0f, height);
    const BanjoActionMotion rebound = BanjoActionGetMotion(BANJO_ACTION_POUND_REBOUND, 1.0f, height);
    const BanjoActionMotion land = BanjoActionGetMotion(BANJO_ACTION_POUND_LAND, 0.0f, height);
    const BanjoActionMotion recover = BanjoActionGetMotion(BANJO_ACTION_POUND_LAND, 1.0f, height);
    assert(dive.pitchCos < 0.0f && dive.tuck > 0.5f);
    assert(impact.crouch > 0.9f && rebound.crouch == land.crouch && recover.crouch == 0.0f);
}

int main(void) {
    CheckWireLayout();
    CheckRigClipEndpoints();
    CheckActionPoses();
    CheckCarryPoses();
    CheckAerialAndForwardPoses();
    assert(!BanjoGaitCrossedContact(POSE_WALK, true, .40f, .45f));
    assert(BanjoGaitCrossedContact(POSE_WALK, true, .45f, .48f));
    assert(!BanjoGaitCrossedContact(POSE_WALK, true, .48f, .48f));
    assert(BanjoGaitCrossedContact(POSE_RUN, true, .96f, .01f));
    assert(!BanjoGaitCrossedContact(POSE_RUN, true, .98f, .02f));
    assert(BanjoGaitCrossedContact(POSE_RUN, false, .46f, .47f));
    assert(BanjoGaitCrossedContact(POSE_TROT, true, .75f, .80f));
    assert(!BanjoGaitCrossedContact(POSE_TROT, true, .98f, .05f));
    assert(!BanjoGaitCrossedContact(POSE_SWIM, true, .40f, .50f));
    assert(BanjoHdSelectPose(POSE_RUN, true) == POSE_TROT);
    assert(BanjoHdSelectPose(POSE_WALK, true) == POSE_TROT);
    assert(BanjoHdSelectPose(POSE_IDLE, true) == POSE_TROT);
    assert(BanjoHdSelectPose(POSE_RUN, false) == POSE_RUN);
    assert(BanjoHdSelectPose(POSE_JUMP, true) == POSE_JUMP);
    assert(BanjoHdSelectPose(POSE_SWIM, true) == POSE_SWIM);
    assert(fabsf(BanjoHdAdvance(POSE_RUN, 0.0f, 6.0f, 3.0f) - .075f) < 1e-6f);
    assert(fabsf(BanjoHdAdvance(POSE_TROT, 0.0f, 6.0f, 3.0f) - .1f) < 1e-6f);
    assert(BanjoHdAdvance(POSE_TROT, .65f, 0.0f, 3.0f) == BANJO_HD_TROT_CONTACT_PHASE);
    assert(BanjoHdAdvance(POSE_TROT, .95f, 6.0f, 3.0f) < .06f);
    assert(BanjoHdAdvance(POSE_JUMP, .999f, 6.0f, 3.0f) == 1.0f);
    CheckBlink(POSE_IDLE, 20, false);
    CheckBlink(POSE_IDLE, 73, true);
    CheckBlink(POSE_RUN, 14, false);
    CheckBlink(POSE_RUN, 33, true);
    CheckBlink(POSE_TROT, 12, false);
    CheckBlink(POSE_TROT, 28, true);
    puts("Banjo HD wire packets, movement and action poses, and both eyelid clocks passed");
    return 0;
}
