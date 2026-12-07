#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct PlayState;
struct Actor;
enum {
    CUSTOM_ENEMY_LAST_LEGACY = 4,
#define TERMINA_ENEMY(key, stem, text, name, habitat, params, height, radius, clearance, hint) CUSTOM_ENEMY_##key,
#include "TerminaEnemyList.inc.h"
#undef TERMINA_ENEMY
    CUSTOM_ENEMY_COUNT = CUSTOM_ENEMY_WART,
};
#define CUSTOM_ENEMIES_TERMINA_CVAR "gEnhancements.CustomEnemies.MajorasMask"
int CustomEnemies_SpawnHeight(int kind);
int16_t CustomEnemies_SpawnParams(int kind);
const char* CustomEnemies_Name(int kind);
void CustomEnemies_RecordEntry(struct PlayState*, int16_t id, float x, float y, float z, int16_t params);
void CustomEnemies_ReplaceEntry(struct PlayState*, int16_t* id, int16_t* params, float x, float y, float z);
int CustomEnemies_Id(int kind);
int CustomEnemies_CanSpawn(struct PlayState*, int kind, float x, float y, float z);
int CustomEnemies_Kind(int id);
void CustomEnemies_Tick(void);
void CustomEnemies_Reset(void);
void CustomEnemies_ActorDestroyed(struct Actor*);
#ifdef __cplusplus
}
#endif
