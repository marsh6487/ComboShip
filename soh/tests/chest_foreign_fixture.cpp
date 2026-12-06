#include <cstdint>
#include <string>
#include "soh/Enhancements/randomizer/item_category_adj.h"
#include "soh/Enhancements/randomizer/randomizerEnums.h"

#ifdef COMBO_BUILD
namespace ComboRando {
enum GameId { GAME_OOT, GAME_MM };
struct ForeignItem {
    GameId itemGame;
    std::string itemName;
    std::string category;
    bool trap;
};
} // namespace ComboRando

static ComboRando::ForeignItem foreign;

static const ComboRando::ForeignItem* OOT_LookupForeignByCheck(RandomizerCheck check) {
    return check == RC_KF_KOKIRI_SWORD_CHEST ? &foreign : nullptr;
}
#endif

#include "chest_fairy_production.inc"

#ifdef COMBO_BUILD
extern "C" GetItemCategory ChestTest_SetForeignItem(const char* name, const char* category, bool trap) {
    foreign = { ComboRando::GAME_MM, name, category, trap };
    return ForeignCategoryFromName(category);
}
#endif
