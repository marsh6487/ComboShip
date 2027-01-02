#include <cassert>
#include "combo/hud/NotificationBannerState.h"
#include <iostream>
#include <set>
#include <string>
#include <vector>
using RandoItemId = int;
constexpr RandoItemId RI_TRAP = 2;
using RandoCheckId = int;
namespace Rando {
bool gComboDormantGive = false;
namespace StaticData {
std::set<int> Items{1};
std::string GetItemName(int, bool, int) { return "Power of Magic"; }
} // namespace StaticData
namespace MiscBehavior {
std::string BankRewardSourceSuffix(int) { return " (bank reward)"; }
} // namespace MiscBehavior
} // namespace Rando
namespace ComboRando {
struct ForeignItem { int itemGame = 1; std::string itemName = "Unresolved"; bool trap = false; };
std::string ShownForeignName(const ForeignItem &, const char *resolved) {
  return resolved;
}
} // namespace ComboRando
struct Toast {
  std::string message, suffix;
  ComboNotification::Kind kind;
  ComboNotification::Icon icon;
};
namespace Notification {
std::vector<Toast> queue;
ComboNotification::Icon IconForItem(int id) { return {std::to_string(id), 1}; }
ComboNotification::Icon IconForName(int owner,const char* name,const char* fallback) { return {name ? name : fallback,owner}; }
void Emit(Toast toast) { queue.push_back(toast); }
} // namespace Notification
void NativePickup(RandoItemId randoItemId, RandoCheckId randoCheckId) {
  /* NATIVE_TOAST */
}
void OotForeignPickup() {
  ComboRando::ForeignItem foreign;
  auto *fi = &foreign;
  const char *resolved = "Power of Magic";
  /* OOT_FOREIGN_TOAST */
}
void MmForeignPickup() {
  struct {
    ComboRando::ForeignItem second;
  } entry;
  auto *it = &entry;
  it->second.itemGame = 0;
  const char *resolved = "Bottle with Blue Potion";
  RandoCheckId rc = 1;
  using Rando::MiscBehavior::BankRewardSourceSuffix;
  /* MM_FOREIGN_TOAST */
}
int main() {
  NativePickup(1, 1);
  assert(Notification::queue.size() == 1);
  assert(Notification::queue.back().message == "You found");
  assert(Notification::queue.back().kind == ComboNotification::Kind::Item);
  assert(Notification::queue.back().suffix == "Power of Magic (bank reward)");
  assert(Notification::queue.back().icon.path == "1" && Notification::queue.back().icon.owner == 1);
  Notification::queue.clear();
#ifdef COMBO_BUILD
  Rando::gComboDormantGive = true;
  NativePickup(1, 1);
  assert(Notification::queue.empty());
  OotForeignPickup();
  assert(Notification::queue.size() == 1);
  assert(Notification::queue.back().message == "You found" &&
         Notification::queue.back().suffix == "Power of Magic");
  assert(Notification::queue.back().icon.path == "Power of Magic" && Notification::queue.back().icon.owner == 1);
  Notification::queue.clear();
  MmForeignPickup();
  assert(Notification::queue.size() == 1);
  assert(Notification::queue.back().message == "You found");
  assert(Notification::queue.back().kind == ComboNotification::Kind::Item);
  assert(Notification::queue.back().suffix ==
         "Bottle with Blue Potion (bank reward)");
  assert(Notification::queue.back().icon.path == "Bottle with Blue Potion" && Notification::queue.back().icon.owner == 0);
  Notification::queue.clear();
  Rando::gComboDormantGive = false;
#endif
  NativePickup(999, 1);
  assert(Notification::queue.empty());
  std::cout << "PASS native pickup and finder notification; dormant receiver "
               "stays silent\n";
}
