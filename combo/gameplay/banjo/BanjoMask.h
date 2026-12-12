#ifndef COMBO_BANJO_MASK_H
#define COMBO_BANJO_MASK_H

#include <stdbool.h>

#define BANJO_MASK_ICON "__OTR__textures/icon_item_custom/gItemIconBanjoMaskTex"
#define BANJO_MASK_NAME "__OTR__textures/item_name_custom/gBanjoMaskNameTex"
#define BANJO_MODE_CVAR "gCrossover.BanjoMode"
#define BANJO_ACTION_TRACE_CVAR "gDeveloperTools.BanjoActionTrace"
#define BANJO_TALON_RUN_SPEED 4.0f
#define BANJO_TALON_SPEED_MULTIPLIER 1.4f
#define BANJO_FLIP_LAND_START_PHASE 0.8566f

#ifdef __cplusplus
extern "C" {
#endif

struct PlayState;
struct Player;

typedef enum {
    BANJO_ACTION_NONE,
    BANJO_ACTION_ROLL,
    BANJO_ACTION_CROUCH,
    BANJO_ACTION_EGG,
    BANJO_ACTION_EGG_FORWARD,
    BANJO_ACTION_FLAP,
    BANJO_ACTION_FLIGHT,
    BANJO_ACTION_DART,
    BANJO_ACTION_POUND,
    BANJO_ACTION_POUND_LAND,
    BANJO_ACTION_JUMP,
    BANJO_ACTION_CARRY_LIFT,
    BANJO_ACTION_CARRY_IDLE,
    BANJO_ACTION_CARRY_WALK,
    BANJO_ACTION_CARRY_THROW,
    BANJO_ACTION_CARRY_DROP,
    BANJO_ACTION_FLAP_ENTER,
    BANJO_ACTION_FLIP_ENTER,
    BANJO_ACTION_FLIP_HOLD,
    BANJO_ACTION_FLIP_EXIT,
    BANJO_ACTION_FLIP_LAND,
    BANJO_ACTION_FLIP_LAND_TUCKED,
    BANJO_ACTION_POUND_IMPACT,
    BANJO_ACTION_POUND_REBOUND,
    BANJO_ACTION_WAIT,
    BANJO_ACTION_DOOR_LEFT,
    BANJO_ACTION_DOOR_RIGHT,
    BANJO_ACTION_PRESENT_ITEM,
} BanjoActionPose;

typedef enum {
    BANJO_EGG_REAR,
    BANJO_EGG_FORWARD,
} BanjoEggDirection;

typedef enum {
    BANJO_HUD_NONE,
    BANJO_HUD_JUMP,
    BANJO_HUD_FLAP,
    BANJO_HUD_GLIDE,
    BANJO_HUD_FLY,
    BANJO_HUD_CLIMB,
    BANJO_HUD_ROLL,
    BANJO_HUD_DART,
    BANJO_HUD_TOSS_EGG,
    BANJO_HUD_BACKFLIP,
    BANJO_HUD_LABEL_COUNT,
} BanjoHudLabel;

typedef struct {
    bool active;
    bool forwardEgg;
    BanjoHudLabel a;
    BanjoHudLabel b;
} BanjoHudActions;

bool BanjoMask_Prepare(void);
bool BanjoMask_IsEquipped(const struct PlayState* play, const struct Player* player);
bool BanjoMask_IsActionTraceEnabled(void);
bool BanjoMask_CanControl(const struct PlayState* play, const struct Player* player);
bool BanjoMask_OwnsCameraShoulder(const struct PlayState* play, const struct Player* player);
bool BanjoMask_IsTalonTrotting(const struct PlayState* play, const struct Player* player);
bool BanjoMask_UsesStrideSfx(const struct PlayState* play, const struct Player* player);
bool BanjoMask_UsesCarryStrideSfx(const struct PlayState* play, const struct Player* player);
BanjoActionPose BanjoMask_GetActionPose(const struct PlayState* play, const struct Player* player, float* phase);
// Pitch is positive nose-down. Both angles are in radians.
bool BanjoMask_GetFlightAttitude(const struct PlayState* play, const struct Player* player, float* pitch, float* roll);
BanjoActionPose BanjoMask_GetCarryPose(const struct PlayState* play, const struct Player* player, float* phase);
void BanjoMask_SyncCarrySocket(struct PlayState* play, struct Player* player, const float socket[3]);
BanjoHudActions BanjoMask_GetHudActions(const struct PlayState* play, const struct Player* player);
bool BanjoMask_LaunchEgg(struct PlayState* play, struct Player* player, BanjoEggDirection direction);
bool BanjoMask_DrawPlayer(struct PlayState* play, struct Player* player);
bool BanjoMask_DrawGetItem(struct PlayState* play);

#ifdef __cplusplus
}
#endif

#endif
