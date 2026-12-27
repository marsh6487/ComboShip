#!/usr/bin/env python3
"""Compile the actual cross-game dispatcher and bank credit seam with isolated native stubs."""
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


def extract(path, signature):
    source = (ROOT / path).read_text()
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


class CrossRupeeRewardTest(unittest.TestCase):
    def test_dispatch_wallet_and_bank(self):
        dispatch = extract("combo/ComboShip.cpp", "static void DeliverCrossItem(")
        bank = extract("mm/2s2h/Enhancements/Timesavers/AutoBankDeposit.cpp", "int DepositWalletOverflowInBank(")
        source = r'''
#include "combo/rando/CrossRupeeReward.h"
#include <cassert>
#include <atomic>
#include <set>
#include <string>
#include <mutex>
#include <algorithm>
using namespace ComboRando;
using s16 = short;
#define BANK_MAX_CAPACITY 5000
#define MIN(a,b) std::min(a,b)
int bankBalance = 0, bankRewards = 0, notifications = 0;
#define HS_GET_BANK_RUPEES() bankBalance
#define HS_SET_BANK_RUPEES(value) (bankBalance = (value))
bool CrossedNotificationThreshold(int a, int b) { return a < 200 && b >= 200; }
void EmitDepositNotification(int) { ++notifications; }
void GrantBankerReward(int, int) { ++bankRewards; }
''' + bank + r'''
namespace ComboRando {
enum GameId { OOT, MM };
bool CwIsTriforcePiece(GameId, const char*) { return false; }
}
namespace ComboAnchor { std::atomic<int> sActiveGame{0}; }
std::set<std::string> sAppliedCrossChecks;
std::mutex sAppliedCrossChecksMutex;
int g_comboCompletionSlot = 1, g_MmSaveInMemorySlot = 1;
int balances[2] = {0, 0}, pending[2] = {0, 0};
int capacities[2] = {99, 200};
int grants[2] = {0, 0}, sharedGame = -1;
bool writable = true;
bool ComboIsValidSlot(int slot) { return slot >= 0 && slot < 3; }
void Combo_OnSharedChanged(int game, int) { sharedGame = game; }
void Combo_OnTriforceProgress(int, int) {}
int Credit(int game, int slot, int amount) {
    if (slot != 1 || !writable) return -1;
    auto credit = CreditCrossRupees(balances[game], pending[game], capacities[game], amount);
    balances[game] = credit.balance;
    pending[game] = credit.pendingOverflow;
    return credit.overflow;
}
int (*SOH_CreditCrossRupees)(int, int) = [](int slot, int amount) { return Credit(0, slot, amount); };
int (*MM_CreditCrossRupees)(int, int) = [](int slot, int amount) { return Credit(1, slot, amount); };
void (*SOH_GrantCrossItem)(const char*) = [](const char*) { ++grants[0]; };
void (*MM_GrantCrossItem)(const char*) = [](const char*) { ++grants[1]; };
void (*MM_DepositCrossRupees)(int, int, bool) = [](int slot, int amount, bool notify) {
    assert(slot == 1);
    DepositWalletOverflowInBank(amount, notify);
};
''' + dispatch + r'''
int main() {
    assert(CrossRupeeValue(0, "Green Rupee") == 1);
    assert(CrossRupeeValue(1, "RI_RUPEE_BLUE") == 5);
    assert(CrossRupeeValue(0, "Red Rupee") == 20);
    assert(CrossRupeeValue(1, "Purple Rupee") == 50);
    assert(CrossRupeeValue(1, "Silver Rupee") == 100);
    assert(CrossRupeeValue(0, "Huge Rupee") == 200);
    assert(CrossRupeeValue(0, "Silver Rupee") == 0);
    assert(CrossRupeeValue(0, "Greg the Green Rupee") == 0);
    assert(CrossRupeeValue(0, "Green Rupee (LOSER)") == 0);
    assert(CrossRupeeValue(0, "Shadow Silver: Pit") == 0);
    assert(CrossRupeeValue(1, "Progressive Wallet") == 0);
    assert(CrossRupeeValue(1, "Ice Trap") == 0);
    assert(CrossRupeeValue(2, "Green Rupee") == 0);

    balances[0] = 90;
    DeliverCrossItem(1, "Red Rupee", "OOT check");
    assert(balances[0] == 99 && balances[1] == 0 && bankBalance == 11);
    assert(sharedGame == 0 && grants[0] == 0 && grants[1] == 0 && notifications == 0);
    DeliverCrossItem(1, "Red Rupee", "OOT check");
    assert(bankBalance == 11); // Same check, no double credit/deposit.

    ComboAnchor::sActiveGame = 1;
    balances[1] = 195;
    bankBalance = 195;
    DeliverCrossItem(0, "Purple Rupee", "MM check");
    assert(balances[1] == 200 && balances[0] == 99 && bankBalance == 240);
    assert(sharedGame == 1 && bankRewards == 2 && notifications == 1);

    // Pending money is settled before checking capacity.
    auto result = CreditCrossRupees(90, 5, 99, 20);
    assert(result.balance == 99 && result.pendingOverflow == 0 && result.overflow == 16);
    result = CreditCrossRupees(99, 10, 99, 20);
    assert(result.balance == 99 && result.pendingOverflow == 10 && result.overflow == 20);
    result = CreditCrossRupees(99, -20, 99, 20);
    assert(result.balance == 99 && result.pendingOverflow == 0 && result.overflow == 0);
    result = CreditCrossRupees(0, 0, 0, 20);
    assert(result.balance == 0 && result.overflow == 20);
    result = CreditCrossRupees(0, 0, 9999, 200);
    assert(result.balance == 200 && result.overflow == 0);

    bankBalance = 4990;
    DeliverCrossItem(0, "Huge Rupee", "full bank");
    assert(bankBalance == 5000);
    assert(DepositWalletOverflowInBank(100, true) == 0);
    assert(DepositWalletOverflowInBank(-50, true) == 0);

    bankBalance = 100;
    g_MmSaveInMemorySlot = 2;
    DeliverCrossItem(0, "Huge Rupee", "wrong bank slot");
    assert(bankBalance == 100);
    g_MmSaveInMemorySlot = 1;

    DeliverCrossItem(0, "Greg the Green Rupee", "Greg");
    assert(grants[0] == 1);
    writable = false;
    DeliverCrossItem(0, "Red Rupee", "invalid active save");
    assert(grants[0] == 2);
    writable = true;
    MM_CreditCrossRupees = nullptr;
    DeliverCrossItem(0, "Red Rupee", "old DLL");
    assert(grants[0] == 3);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            source_path = pathlib.Path(tmp) / "test.cpp"
            binary = pathlib.Path(tmp) / "test"
            source_path.write_text(source)
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT),
                            str(source_path), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
