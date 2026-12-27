#pragma once

#include <algorithm>
#include <string_view>

namespace ComboRando {

// Only actual currency is fungible. Greg, silver puzzle items, wallet upgrades and
// traps still have to be granted by their original game.
constexpr int CrossRupeeValue(int itemGame, std::string_view name) {
    if (itemGame != 0 && itemGame != 1)
        return 0;
    if (name == "Green Rupee" || (itemGame == 1 && name == "RI_RUPEE_GREEN"))
        return 1;
    if (name == "Blue Rupee" || (itemGame == 1 && name == "RI_RUPEE_BLUE"))
        return 5;
    if (name == "Red Rupee" || (itemGame == 1 && name == "RI_RUPEE_RED"))
        return 20;
    if (name == "Purple Rupee" || (itemGame == 1 && name == "RI_RUPEE_PURPLE"))
        return 50;
    if (itemGame == 1 && (name == "Silver Rupee" || name == "RI_RUPEE_SILVER"))
        return 100;
    if (name == "Huge Rupee" || (itemGame == 1 && name == "RI_RUPEE_HUGE"))
        return 200;
    return 0;
}

struct CrossRupeeCredit {
    int balance;
    int pendingOverflow;
    int overflow;
};

// Settle earned/spent rupees already ticking through the HUD before measuring room.
// Retain unrelated positive excess in the native accumulator (MM's existing auto-bank
// hook may still use it). Only this reward's overflow is sent to the cross-game bank.
constexpr CrossRupeeCredit CreditCrossRupees(int balance, int pending, int capacity, int reward) {
    capacity = std::max(0, capacity);
    const int total = balance + pending;
    const int before = std::clamp(total, 0, capacity);
    const int credited = std::min(std::max(0, reward), capacity - before);
    return { before + credited, std::max(0, total - capacity), std::max(0, reward - credited) };
}

} // namespace ComboRando
