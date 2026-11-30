#pragma once

#ifdef __cplusplus
extern "C" {
#endif
struct Player;
void* LinkLocomotion_SelectPrivate(struct Player* player, void* original, int run);
#ifdef __cplusplus
}
#endif
