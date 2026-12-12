#ifndef KAKARIKO_PURAH_H
#define KAKARIKO_PURAH_H

#include "z64actor.h"

#define KAKARIKO_PURAH_PARAMS 0x7FF1

struct EnViewer;
struct TradingPostShopkeeperModel;

typedef struct {
    const struct TradingPostShopkeeperModel* model;
    ColliderCylinder collider;
    ColliderCylinder workbenchColliders[3];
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
