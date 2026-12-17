#ifndef WATERFALL_IRENE_H
#define WATERFALL_IRENE_H

#include "global.h"

// The legacy static-story parameter space rejects type zero on earlier builds.
#define WATERFALL_IRENE_PARAMS 0x7FF0

struct EnViewer;
struct TradingPostShopkeeperModel;

typedef struct {
    const struct TradingPostShopkeeperModel* model;
    LightInfo light;
    LightNode* lightNode;
    Vec3f gripPosition;
    f32 lanternYaw;
    s16 idleFrame;
    s16 noticeFrame;
    bool armed;
} WaterfallIrene;

#ifdef __cplusplus
extern "C" {
#endif

void WaterfallIrene_Spawn(PlayState* play);
void WaterfallIrene_Init(struct EnViewer* viewer, PlayState* play);

#ifdef __cplusplus
}
#endif

#endif
