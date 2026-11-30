#pragma once

#ifdef __cplusplus
extern "C" {
#endif
struct Player;
struct PlayState;
void* LinkLocomotion_SelectPrivate(struct Player* player, void* original, int run);
void* LinkLocomotion_SelectSeasonalFrame(struct PlayState* play, void* original, int frame, int limbCount,
                                         const void* frameTable);
#ifdef __cplusplus
}
#endif
