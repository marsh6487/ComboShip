#pragma once

#ifdef __cplusplus
extern "C" {
#endif
struct Player;
struct PlayState;
int LinkLocomotion_UsesArmedStride(struct PlayState* play, struct Player* player);
void LinkLocomotion_CopyArmedStride(struct PlayState* play, void* original, int frame, int limbCount, void* frameTable);
int LinkLocomotion_UsesFittedHeldCycles(struct PlayState* play, struct Player* player);
void* LinkLocomotion_SelectPrivate(struct Player* player, void* original, int run);
void* LinkLocomotion_SelectSeasonalFrame(struct PlayState* play, void* original, int frame, int limbCount,
                                         const void* frameTable);
#ifdef __cplusplus
}
#endif
