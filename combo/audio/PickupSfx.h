#ifndef COMBO_AUDIO_PICKUP_SFX_H
#define COMBO_AUDIO_PICKUP_SFX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    PICKUP_SFX_HEART,
    PICKUP_SFX_RUPEE_GREEN,
    PICKUP_SFX_RUPEE_BLUE,
    PICKUP_SFX_RUPEE_RED,
    PICKUP_SFX_RUPEE_SILVER,
    PICKUP_SFX_AMMO,
    PICKUP_SFX_MAGIC_REFILL,
    PICKUP_SFX_COUNT,
} PickupSfxCue;

struct PlayState;

#ifdef COMBO_BUILD
#ifdef MM_BUILD_DLL
#define PickupSfx_TryPlay MM_PickupSfx_TryPlay
#define PickupSfx_UpdateWallet MM_PickupSfx_UpdateWallet
#define PickupSfx_ItemCue MM_PickupSfx_ItemCue
#define PickupSfx_GiveRecoveryHeart MM_PickupSfx_GiveRecoveryHeart
#define PickupSfx_UsingMagicRefill MM_PickupSfx_UsingMagicRefill
#define PickupSfx_TryPlayReceivedItem MM_PickupSfx_TryPlayReceivedItem
#define PickupSfx_BeginCheckHeart MM_PickupSfx_BeginCheckHeart
#define PickupSfx_EndCheckHeart MM_PickupSfx_EndCheckHeart
#define PickupSfx_TryPlayCheckReceipt MM_PickupSfx_TryPlayCheckReceipt
#define PickupSfx_UsingHeldReceipt MM_PickupSfx_UsingHeldReceipt
#define PickupSfx_Init MM_PickupSfx_Init
#define PickupSfx_Mix MM_PickupSfx_Mix
#define PickupSfx_Reset MM_PickupSfx_Reset
#else
#define PickupSfx_TryPlay OOT_PickupSfx_TryPlay
#define PickupSfx_UpdateWallet OOT_PickupSfx_UpdateWallet
#define PickupSfx_ItemCue OOT_PickupSfx_ItemCue
#define PickupSfx_RandomizedItemCue OOT_PickupSfx_RandomizedItemCue
#define PickupSfx_TryPlayRandomizedItem OOT_PickupSfx_TryPlayRandomizedItem
#define PickupSfx_GiveRecoveryHeart OOT_PickupSfx_GiveRecoveryHeart
#define PickupSfx_UsingMagicRefill OOT_PickupSfx_UsingMagicRefill
#define PickupSfx_TryPlayReceivedItem OOT_PickupSfx_TryPlayReceivedItem
#define PickupSfx_GiveCheckReceipt OOT_PickupSfx_GiveCheckReceipt
#define PickupSfx_Init OOT_PickupSfx_Init
#define PickupSfx_Mix OOT_PickupSfx_Mix
#define PickupSfx_Reset OOT_PickupSfx_Reset
#endif

#ifdef __cplusplus
extern "C" {
#endif

bool PickupSfx_TryPlay(PickupSfxCue cue);
// Native and accelerated steps share a game frame token. False permits native audio fallback.
bool PickupSfx_UpdateWallet(int before, int after, int remaining, int capacity, uint32_t frame);
PickupSfxCue PickupSfx_ItemCue(int item);
bool PickupSfx_GiveRecoveryHeart(struct PlayState* play);
bool PickupSfx_UsingMagicRefill(const struct PlayState* play);
bool PickupSfx_TryPlayReceivedItem(const struct PlayState* play, int item, bool allowHighRupee);

#ifdef MM_BUILD_DLL
struct Actor;

typedef struct {
    struct PlayState* previous;
    bool played;
} PickupSfxCheckHeart;

PickupSfxCheckHeart PickupSfx_BeginCheckHeart(struct PlayState* play, int item);
void PickupSfx_EndCheckHeart(PickupSfxCheckHeart heart);
bool PickupSfx_TryPlayCheckReceipt(const struct PlayState* play, int item);
bool PickupSfx_UsingHeldReceipt(const struct PlayState* play, const struct Actor* player);
#else
bool PickupSfx_GiveCheckReceipt(struct PlayState* play, uint8_t item);
PickupSfxCue PickupSfx_RandomizedItemCue(int item);
bool PickupSfx_TryPlayRandomizedItem(int item, int check, bool overhead);
#endif

#ifdef __cplusplus
}

void PickupSfx_Init();
void PickupSfx_Mix(int16_t* output, size_t frames);
void PickupSfx_Reset();
#endif
#else
static inline bool PickupSfx_TryPlay(PickupSfxCue cue) {
    (void)cue;
    return false;
}
static inline bool PickupSfx_UpdateWallet(int before, int after, int remaining, int capacity, uint32_t frame) {
    (void)before;
    (void)after;
    (void)remaining;
    (void)capacity;
    (void)frame;
    return false;
}
static inline bool PickupSfx_UsingMagicRefill(const struct PlayState* play) {
    (void)play;
    return false;
}
#endif

#endif
