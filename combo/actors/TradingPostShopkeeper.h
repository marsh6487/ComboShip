#ifndef TRADING_POST_SHOPKEEPER_H
#define TRADING_POST_SHOPKEEPER_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum TradingPostShopkeeperEye {
    TRADING_POST_EYE_OPEN,
    TRADING_POST_EYE_HALF,
    TRADING_POST_EYE_CLOSED,
    TRADING_POST_EYE_COUNT,
} TradingPostShopkeeperEye;

typedef struct TradingPostShopkeeperVisual {
    void** skeleton;
    const char* skeletonPath;
} TradingPostShopkeeperVisual;

typedef struct TradingPostShopkeeperMotion {
    const int16_t* samples;
    int frameCount;
    int jointCount;
} TradingPostShopkeeperMotion;

typedef struct TradingPostShopkeeperModel {
    TradingPostShopkeeperVisual eyes[TRADING_POST_EYE_COUNT];
    TradingPostShopkeeperMotion idle;
    TradingPostShopkeeperMotion notice;
    int dListCount;
} TradingPostShopkeeperModel;

#ifdef __cplusplus
}
#endif

#endif
