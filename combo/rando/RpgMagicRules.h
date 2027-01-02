#pragma once

#include "NativeRandoDump.h"
#include "RpgStats.h"
#include <algorithm>
#include <string>
#include <vector>

namespace ComboRando {
// Frozen OoT generation rules, shared by the combined fill and every replay.
// An older/solo dump without this metadata retains ordinary native magic.
struct RpgMagicRules {
    bool enabled = false;
    uint8_t required = 8;
    uint8_t total = 96;
    bool includeNative = false;
};

inline RpgMagicRules ParseRpgMagicRules(const std::string& ootDumpJson) {
    const auto dump = ParseOptionalStaticDataDump(ootDumpJson, "OOT RPG magic");
    if (!dump.contains("rpgMagic"))
        return {};
    const auto& magic = dump.at("rpgMagic");
    if (!magic.at("enabled").get<bool>())
        return {};
    const int required = magic.at("required").get<int>();
    const int total = magic.at("total").get<int>();
    if (required < 1 || required > 100 || total < 1 || total > UINT8_MAX)
        throw std::runtime_error("invalid frozen RPG magic rules");
    return { true, static_cast<uint8_t>(required), static_cast<uint8_t>(total), magic.value("includeNative", false) };
}

inline constexpr const char* kRpgMagicItem = "Magic Stat Upgrade";
inline constexpr const char* kRpgNativeMagicItem = "Progressive Magic Meter";

inline bool IsNativeOotMagicItem(const std::string& name) {
    return name == kRpgNativeMagicItem || name == "Magic Meter" || name == "Enhanced Magic Meter";
}

inline int RpgNativeOotMagicTier(const std::vector<std::string>& owned) {
    int tier = std::min<int>(std::count(owned.begin(), owned.end(), kRpgNativeMagicItem), 2);
    // Explicit tier items describe a floor, not another progressive grant.
    if (std::find(owned.begin(), owned.end(), "Magic Meter") != owned.end())
        tier = std::max(tier, 1);
    if (std::find(owned.begin(), owned.end(), "Enhanced Magic Meter") != owned.end())
        tier = 2;
    return tier;
}
inline constexpr const char* kRpgMagicOraclePrefix = "__combo_rpg_magic:";

inline bool IsNativeMmMagicItem(const std::string& name) {
    return name == "Progressive Magic" || name == "Power of Magic" || name == "Magic Upgrade";
}

// This private oracle input is never a pool item, placement or pickup. Keeping
// it out of the actual-owned vectors prevents repeated spheres granting tiers.
inline void AddRpgMagicOracleView(const RpgMagicRules& rules, const std::vector<std::string>& ootOwned,
                                  std::vector<std::string>& mmSeen) {
    if (!rules.enabled)
        return;
    const int level = std::min<int>(std::count(ootOwned.begin(), ootOwned.end(), kRpgMagicItem), rules.required);
    // Native Power of Magic belongs to the OoT donor pool, but its tier
    // contributes to both hosts even when Shared Magic is disabled. Carry
    // the actual tier in the private oracle token, never as a duplicate item.
    const int nativeTier = rules.includeNative ? RpgNativeOotMagicTier(ootOwned) : 0;
    mmSeen.push_back(kRpgMagicOraclePrefix + nlohmann::json({ { "required", rules.required },
                                                              { "total", rules.total },
                                                              { "level", level },
                                                              { "nativeMagicLevel", nativeTier } })
                                                 .dump());
}

inline bool ParseRpgMagicOracleItem(const std::string& item, ComboRpgState& state) {
    const std::string prefix = kRpgMagicOraclePrefix;
    if (item.compare(0, prefix.size(), prefix) != 0)
        return false;
    const auto magic = nlohmann::json::parse(item.substr(prefix.size()));
    const int required = magic.at("required").get<int>();
    const int total = magic.at("total").get<int>();
    const int level = magic.at("level").get<int>();
    const int nativeTier = magic.value("nativeMagicLevel", 0);
    if (required < 1 || required > 100 || total < 1 || total > UINT8_MAX || level < 0 || level > required ||
        nativeTier < 0 || nativeTier > 2)
        throw std::runtime_error("invalid RPG magic oracle input");
    state.knownMask |= 1 << COMBO_RPG_MAGIC;
    state.enabledMask |= 1 << COMBO_RPG_MAGIC;
    state.required[COMBO_RPG_MAGIC] = required;
    state.level[COMBO_RPG_MAGIC] = level;
    state.magicTotal = total;
    state.nativeMagicLevel = std::max<int>(state.nativeMagicLevel, nativeTier);
    return true;
}
} // namespace ComboRando
