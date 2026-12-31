#pragma once
#include <stdbool.h>

#ifdef __cplusplus
#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include "../../../../combo/rando/RpgStats.h"
#include "../../../../combo/rando/RpgMagicConfig.h"
#include "SeedContext.h"
#include "randomizerEnums/RandomizerGet.h"
#include "randomizerEnums/RandomizerSettingKey.h"

static constexpr std::array<RandomizerGet, 7> STAT_UPGRADE_ITEMS = { RG_DEFENSE_UPGRADE,     RG_SPEED_UPGRADE,
                                                                     RG_POWER_UPGRADE,       RG_MAGIC_STAT_UPGRADE,
                                                                     RG_CRAWL_SPEED_UPGRADE, RG_CLIMB_SPEED_UPGRADE,
                                                                     RG_PUSH_SPEED_UPGRADE };

// Used to filter out stat items from Links pocket
inline bool IsStatUpgrade(RandomizerGet rg) {
    if (std::find(STAT_UPGRADE_ITEMS.begin(), STAT_UPGRADE_ITEMS.end(), rg) != STAT_UPGRADE_ITEMS.end())
        return true;
    if ((rg == RG_PROGRESSIVE_MAGIC_METER || rg == RG_MAGIC_SINGLE) &&
        Rando::Context::GetInstance()->GetOption(RSK_MAGIC_STAT_UPGRADE))
        return true;
    return false;
}

// Returns how many stat upgrade items are needed to reach the max stat bonus.
// When the per-stat adjustable toggle is OFF, returns nonAdjDefault; when ON,
// derives from the per-stat total and required % settings.
inline uint8_t StatUpgradeRequired(uint8_t nonAdjDefault, RandomizerSettingKey adjKey, RandomizerSettingKey totalKey,
                                   RandomizerSettingKey requiredKey) {
    auto ctx = Rando::Context::GetInstance();
    if (!ctx->GetOption(adjKey)) {
        return nonAdjDefault;
    }
    uint8_t total = ctx->GetOption(totalKey).Get() + 1;
    uint8_t pct = ctx->GetOption(requiredKey).Get() + 1;
    return (uint8_t)std::max(1, (int)std::ceil(total * pct / 100.0));
}

inline uint8_t MagicStatTotalCapacity() {
    const auto ctx = Rando::Context::GetInstance();
    return ComboRpgMagic_StatTotal(ctx->GetOption(RSK_MAGIC_STAT_MAX_CAPACITY).Get(),
                                   static_cast<bool>(ctx->GetOption(RSK_MAGIC_STAT_UPGRADE_ADJUSTABLE)),
                                   static_cast<bool>(ctx->GetOption(RSK_MAGIC_STAT_INCLUDE_NATIVE)));
}

inline uint8_t MagicStatRequired() {
    const auto ctx = Rando::Context::GetInstance();
    const bool adjustable = (bool)ctx->GetOption(RSK_MAGIC_STAT_UPGRADE_ADJUSTABLE);
    const auto required = StatUpgradeRequired(8, RSK_MAGIC_STAT_UPGRADE_ADJUSTABLE, RSK_MAGIC_STAT_UPGRADE_TOTAL,
                                              RSK_MAGIC_STAT_UPGRADE_REQUIRED);
    uint8_t poolCount = ctx->GetOption(RSK_MAGIC_STAT_UPGRADE_TOTAL).Get() + 1;
    if (!adjustable) {
        switch (ctx->GetOption(RSK_ITEM_POOL).Get()) {
            case RO_ITEM_POOL_PLENTIFUL:
                poolCount = 10;
                break;
            case RO_ITEM_POOL_SCARCE:
                poolCount = 6;
                break;
            case RO_ITEM_POOL_MINIMAL:
                poolCount = 4;
                break;
            default:
                poolCount = 8;
                break;
        }
    }
    return ComboRpgMagic_EffectiveRequired(required, poolCount, MagicStatTotalCapacity(),
                                           ctx->GetOption(RSK_MAGIC_STAT_MAX_CAPACITY).Get() != 0 ||
                                               (bool)ctx->GetOption(RSK_MAGIC_STAT_INCLUDE_NATIVE));
}

// Logic needs at least half a normal magic bar (24 units).
inline uint8_t MagicStatLogicThreshold() {
    return (uint8_t)std::ceil(23.5f * MagicStatRequired() / MagicStatTotalCapacity());
}

inline int16_t MagicStatCapacity(uint8_t level, uint8_t required, bool adjustable, uint8_t nativeMagicLevel) {
    (void)adjustable; // retained for callers built against the original helper
    return ComboRpgMagic_ComposeCapacity(level, required, MagicStatTotalCapacity(), nativeMagicLevel);
}

extern "C" {
#endif

bool IsCrawlStatActive(void);
bool IsClimbStatActive(void);
bool IsPushStatActive(void);

void RandoStat_BeginMagicLoadTrace(void);
void RandoStat_TraceMagicLoad(void);
float GetCrawlStatValue(void);
float GetClimbStatValue(void);
float GetPushStatValue(void);

#ifdef __cplusplus
}
#endif
