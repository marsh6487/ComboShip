#ifndef KAKARIKO_PURAH_H
#define KAKARIKO_PURAH_H

#include "z64actor.h"

#define KAKARIKO_PURAH_PARAMS 0x7FF1

struct EnViewer;
struct TradingPostShopkeeperModel;

typedef struct {
    const struct TradingPostShopkeeperModel* model;
    NpcInteractInfo tracking;
    ColliderCylinder collider;
    s32 idleFrame;
} KakarikoPurah;

#ifdef __cplusplus
extern "C" {
#endif

void KakarikoPurah_Spawn(struct PlayState* play);
void KakarikoPurah_Init(struct EnViewer* viewer, struct PlayState* play);

#ifdef __cplusplus
}
#endif

#endif
