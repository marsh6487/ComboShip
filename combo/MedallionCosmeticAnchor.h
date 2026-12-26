#pragma once

#include "mods/nei_save.h"
#include <nlohmann/json.hpp>

// Fleet's global slot key can be refreshed without rewriting either host's
// full anchor. Cosmetic bytes are local to the file, so they may be restored
// from an anchor only when that anchor has its own matching slot marker.
namespace MedallionCosmeticAnchor {
constexpr const char* OotSlot = "ootCosmeticSlot";
constexpr const char* MmSlot = "mmCosmeticSlot";

struct Local {
    uint8_t appearance;
    uint8_t flags;

    explicit Local(const NeiSaveData& n) : appearance(n.medallionAppearance), flags(n.medallionCosmeticFlags) {
    }

    void PreserveUnlessMatched(NeiSaveData& n, const nlohmann::json& temp, const char* marker, int slot,
                               bool restored) const {
        auto it = temp.find(marker);
        if (!restored || slot < 0 || slot > 2 || it == temp.end() || !it->is_number_integer() ||
            it->get<uint64_t>() != (uint64_t)slot) {
            n.medallionAppearance = appearance;
            n.medallionCosmeticFlags = flags;
        }
    }
};
} // namespace MedallionCosmeticAnchor
