// Standalone C test: cc -std=c11 -Wall -Wextra -Werror -I. combo/tests/living_file_select_player_state_test.c -o
// /tmp/living-player-state
#include <assert.h>
#include <stdint.h>
typedef struct GraphicsContext GraphicsContext;
#include "combo/menu/LivingFileSelectPlayer.h"

int main(void) {
    LivingFileSelectPlayerState p = { 0 };
    LivingFileSelectPlayer_Update(&p, 0);
    assert(p.frame == 1 && p.yaw == 0);
    LivingFileSelectPlayer_Update(&p, 18);
    LivingFileSelectPlayer_Update(&p, -18);
    assert(p.frame == 3 && p.yaw == 0);
    LivingFileSelectPlayer_Update(&p, 127);
    assert(p.yaw == 1000);
    LivingFileSelectPlayer_Update(&p, -128);
    assert(p.yaw == 0);
    LivingFileSelectPlayer_Update(&p, 10000);
    assert(p.yaw == 1000);
    p.yaw = 32760;
    LivingFileSelectPlayer_Update(&p, 127);
    assert((uint16_t)p.yaw == (uint16_t)(32760 + 1000));
    p.frame = LIVING_FILE_SELECT_IDLE_FRAMES - 1;
    LivingFileSelectPlayer_Update(&p, 0);
    assert(p.frame == 0);
    const int16_t start = p.yaw;
    for (int i = 0; i < LIVING_FILE_SELECT_IDLE_FRAMES; ++i)
        LivingFileSelectPlayer_Update(&p, 0);
    assert(p.frame == 0 && p.yaw == start);
    LivingFileSelectPlayer_Update(0, -127);
    return 0;
}
