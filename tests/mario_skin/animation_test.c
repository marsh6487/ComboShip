#include "../../combo/gameplay/MarioSkinAnimation.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

enum {
    CLIP_COUNT = 2,
    FIRST_CLIP = MARIO_SKIN_BANK_HEADER_SIZE + CLIP_COUNT * MARIO_SKIN_BANK_ENTRY_SIZE,
    INDEX_OFFSET = MARIO_SKIN_CLIP_HEADER_SIZE,
    VALUE_OFFSET = INDEX_OFFSET + MARIO_SKIN_CHANNEL_COUNT * 4,
    VALUE_COUNT = 8,
    CLIP_SIZE = VALUE_OFFSET + VALUE_COUNT * 2,
};

static uint8_t sRom[MARIO_SKIN_ANIMATION_BANK + FIRST_CLIP + CLIP_COUNT * CLIP_SIZE];

static void WriteU16(uint8_t *destination, uint16_t value) {
    destination[0] = (uint8_t)(value >> 8);
    destination[1] = (uint8_t)value;
}

static void WriteU32(uint8_t *destination, uint32_t value) {
    destination[0] = (uint8_t)(value >> 24);
    destination[1] = (uint8_t)(value >> 16);
    destination[2] = (uint8_t)(value >> 8);
    destination[3] = (uint8_t)value;
}

static uint8_t *Bank(void) { return sRom + MARIO_SKIN_ANIMATION_BANK; }

static uint8_t *Clip(size_t index) { return Bank() + FIRST_CLIP + index * CLIP_SIZE; }

static void WriteTrack(uint8_t *clip, size_t index, uint16_t count, uint16_t first) {
    WriteU16(clip + INDEX_OFFSET + index * 4, count);
    WriteU16(clip + INDEX_OFFSET + index * 4 + 2, first);
}

static void WriteKeyframe(uint8_t *clip, size_t index, int16_t value) {
    WriteU16(clip + VALUE_OFFSET + index * 2, (uint16_t)value);
}

static void SetUpRom(void) {
    WriteU32(Bank(), CLIP_COUNT);
    for (size_t i = 0; i < CLIP_COUNT; ++i) {
        uint8_t *entry = Bank() + MARIO_SKIN_BANK_HEADER_SIZE + i * MARIO_SKIN_BANK_ENTRY_SIZE;
        uint8_t *clip = Clip(i);
        WriteU32(entry, (uint32_t)(FIRST_CLIP + i * CLIP_SIZE));
        WriteU32(entry + 4, CLIP_SIZE);
        WriteU16(clip, 0);
        WriteU16(clip + 2, 0);
        WriteU32(clip + 12, VALUE_OFFSET);
        WriteU32(clip + 16, INDEX_OFFSET);
        WriteU32(clip + 20, CLIP_SIZE);
        for (size_t track = 0; track < MARIO_SKIN_CHANNEL_COUNT; ++track) {
            WriteTrack(clip, track, 1, 0);
        }
        WriteKeyframe(clip, 0, 0);
    }
}

static void ExpectTranslation(const MarioSkinTransform *joint, float x, float y, float z) {
    assert(fabsf(joint->m[0][3] - x) < 0.001f);
    assert(fabsf(joint->m[1][3] - y) < 0.001f);
    assert(fabsf(joint->m[2][3] - z) < 0.001f);
}

static void TestRootChannels(void) {
    MarioSkinTransform pose[MARIO_SKIN_JOINT_COUNT];
    SetUpRom();
    uint8_t *clip = Clip(1);
    WriteTrack(clip, 0, 2, 1);
    WriteTrack(clip, 1, 1, 3);
    WriteTrack(clip, 2, 1, 4);
    WriteKeyframe(clip, 1, 10);
    WriteKeyframe(clip, 2, 15);
    WriteKeyframe(clip, 3, -20);
    WriteKeyframe(clip, 4, 30);

    assert(MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, pose));
    ExpectTranslation(&pose[0], 0, 0, 0);
    assert(MarioSkin_BuildPose(sRom, sizeof(sRom), 1, 0, pose));
    ExpectTranslation(&pose[0], 10, -20, 30);

    /* Short tracks repeat their final key when the animation advances. */
    assert(MarioSkin_BuildPose(sRom, sizeof(sRom), 1, 7, pose));
    ExpectTranslation(&pose[0], 15, -20, 30);

    WriteU16(clip + 2, 63);
    assert(MarioSkin_BuildPose(sRom, sizeof(sRom), 1, 7, pose));
    ExpectTranslation(&pose[0], 45, -60, 90);

    WriteU16(clip, MARIO_SKIN_KEEP_Y | MARIO_SKIN_KEEP_XZ | MARIO_SKIN_NO_ROOT_TRANSLATION);
    assert(MarioSkin_BuildPose(sRom, sizeof(sRom), 1, 7, pose));
    ExpectTranslation(&pose[0], 0, -60, 0);

    WriteU16(clip, MARIO_SKIN_KEEP_XZ | MARIO_SKIN_NO_ROOT_TRANSLATION);
    assert(MarioSkin_BuildPose(sRom, sizeof(sRom), 1, 7, pose));
    ExpectTranslation(&pose[0], 45, 0, 90);

    WriteU16(clip, MARIO_SKIN_NO_ROOT_TRANSLATION);
    WriteTrack(clip, 0, 0, UINT16_MAX);
    assert(MarioSkin_BuildPose(sRom, sizeof(sRom), 1, 7, pose));
    ExpectTranslation(&pose[0], 0, 0, 0);
    ExpectTranslation(&pose[3], 155, 0, 0);
}

static void TestJointComposition(void) {
    MarioSkinTransform pose[MARIO_SKIN_JOINT_COUNT];
    SetUpRom();
    uint8_t *clip = Clip(0);
    WriteTrack(clip, 0, 1, 1);
    WriteTrack(clip, 1, 1, 2);
    WriteTrack(clip, 2, 1, 3);
    WriteKeyframe(clip, 1, 10);
    WriteKeyframe(clip, 2, 20);
    WriteKeyframe(clip, 3, 30);

    /* Rotating 90 degrees around X then Y maps (x, y, z) to (y, -z, -x). */
    WriteTrack(clip, 3, 1, 4);
    WriteTrack(clip, 4, 1, 4);
    WriteKeyframe(clip, 4, 0x4000);
    assert(MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, pose));
    ExpectTranslation(&pose[3], 10, 20, -125);
    ExpectTranslation(&pose[7], 0, -59, -230);
    ExpectTranslation(&pose[11], 0, 99, -231);
    ExpectTranslation(&pose[15], 2, -22, -139);
    ExpectTranslation(&pose[19], 2, 62, -139);

    SetUpRom();
    WriteTrack(clip, 3, 1, 5);
    WriteKeyframe(clip, 5, 15); /* Low four bits are beneath the sine-table resolution. */
    WriteTrack(clip, 3 + 6 * 3 + 2, 1, 6);
    WriteKeyframe(clip, 6, 0x4000);
    assert(MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, pose));
    ExpectTranslation(&pose[6], 200, -10, 79);
    ExpectTranslation(&pose[7], 200, 50, 79);
    ExpectTranslation(&pose[11], 261, -10, -79);
}

static void TestMalformedInput(void) {
    MarioSkinTransform pose[MARIO_SKIN_JOINT_COUNT];
    SetUpRom();
    assert(!MarioSkin_BuildPose(NULL, sizeof(sRom), 0, 0, pose));
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, NULL));
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom) - 1, 1, 0, pose));
    assert(!MarioSkin_BuildPose(sRom, MARIO_SKIN_ANIMATION_BANK + 7, 0, 0, pose));
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), -1, 0, pose));
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), CLIP_COUNT, 0, pose));
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), 0, -1, pose));
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), 0, INT16_MAX + 1, pose));

    WriteU32(Bank(), UINT32_MAX);
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, pose));
    SetUpRom();
    WriteU32(Bank() + MARIO_SKIN_BANK_HEADER_SIZE, UINT32_MAX);
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, pose));
    SetUpRom();
    WriteU32(Clip(0) + 16, INDEX_OFFSET + 1);
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, pose));
    SetUpRom();
    WriteU32(Clip(0) + 12, VALUE_OFFSET - 4);
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, pose));
    SetUpRom();
    WriteU32(Clip(0) + 20, UINT32_MAX);
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, pose));

    SetUpRom();
    MarioSkinTransform expected[MARIO_SKIN_JOINT_COUNT] = {0};
    memcpy(pose, expected, sizeof(pose));
    WriteTrack(Clip(0), MARIO_SKIN_CHANNEL_COUNT - 1, 2, VALUE_COUNT - 1);
    assert(!MarioSkin_BuildPose(sRom, sizeof(sRom), 0, 0, pose));
    assert(memcmp(pose, expected, sizeof(pose)) == 0);
}

int main(void) {
    TestRootChannels();
    TestJointComposition();
    TestMalformedInput();
    puts("Mario skin animation tests passed");
    return 0;
}
