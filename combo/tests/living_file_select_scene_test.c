#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
typedef struct GraphicsContext GraphicsContext;
#include "combo/menu/LivingFileSelectScene.h"

int main(void) {
    LivingFileSelectSceneState stage = { 0 };
    assert(LivingFileSelect_Season(0, 1) == 0);
    assert(LivingFileSelect_Season(4, 255) == 4);
    assert(LivingFileSelect_Season(3, 0) == 4);
    assert(LivingFileSelect_Season(3, 8) == 3);
    assert(LivingFileSelect_Season(3, 1) == 0);
    assert(LivingFileSelect_Season(999, 255) == 0);
    assert(!LivingFileSelect_IsDay(0));
    assert(LivingFileSelect_IsDay(0x4000));
    assert(!LivingFileSelect_IsDay(0xC000));
    LivingFileSelectScene_Update(&stage, 2, 0, 3, 0x8000, 0, 1);
    assert(stage.time == 0x8000 && stage.season == 3);
    assert(LivingFileSelectScene_Storm(&stage) == 95);
    LivingFileSelectScene_Update(&stage, 3, 0, 3, 0x8000, 127, 1);
    assert(stage.time == 0x8030 && stage.player.yaw == 1000);
    uint16_t frame = stage.player.frame;
    LivingFileSelectScene_Update(&stage, 3, 0, 3, 0x8000, 127, 1);
    assert(stage.time == 0x8030 && stage.player.yaw == 1000 && stage.player.frame == frame);
    LivingFileSelectScene_Update(&stage, 4, 1, 2, 0xFFFF, 0, 1);
    assert(stage.time == 0xFFFF && stage.season == 2);
    LivingFileSelectScene_Update(&stage, 5, 1, 2, 0xFFFF, 0, 1);
    assert(stage.time == 47);
    LivingFileSelectScene_Update(&stage, 6, 1, 2, 0xFFFF, 0, 0);
    assert(stage.time == 47);
    LivingFileSelectScene_Update(&stage, 2, -1, 4, 0x8000, 0, 1);
    assert(stage.time == 0x8000 && stage.season == 4 && stage.player.yaw == 0);
    return 0;
}
