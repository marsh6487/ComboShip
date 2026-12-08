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

int main(void) {
    CheckWireLayout();
    assert(BanjoHdSelectPose(POSE_RUN, true) == POSE_TROT);
    assert(BanjoHdSelectPose(POSE_RUN, false) == POSE_RUN);
    assert(BanjoHdSelectPose(POSE_JUMP, true) == POSE_JUMP);
    assert(BanjoHdSelectPose(POSE_SWIM, true) == POSE_SWIM);
    assert(fabsf(BanjoHdAdvance(POSE_RUN, 0.0f, 6.0f, 3.0f) - .075f) < 1e-6f);
    assert(fabsf(BanjoHdAdvance(POSE_TROT, 0.0f, 6.0f, 3.0f) - .1f) < 1e-6f);
    assert(BanjoHdAdvance(POSE_TROT, .95f, 6.0f, 3.0f) < .06f);
    assert(BanjoHdAdvance(POSE_JUMP, .999f, 6.0f, 3.0f) == 1.0f);
    CheckBlink(POSE_IDLE, 20, false);
    CheckBlink(POSE_IDLE, 73, true);
    CheckBlink(POSE_RUN, 14, false);
    CheckBlink(POSE_RUN, 33, true);
    CheckBlink(POSE_TROT, 12, false);
    CheckBlink(POSE_TROT, 28, true);
    puts("Banjo HD wire packets, movement phase, and both eyelid clocks passed");
    return 0;
}
