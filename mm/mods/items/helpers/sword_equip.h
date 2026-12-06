#ifndef MM_SWORD_EQUIP_H
#define MM_SWORD_EQUIP_H

#include "z64item.h"

static inline int MmSword_IsLongsword(int item) {
    return item == ITEM_SWORD_BGS || item == ITEM_SWORD_GREAT_FAIRY;
}

static inline int MmSword_IsTemporaryBItem(int item) {
    return item == ITEM_BOW || item == ITEM_BOMB || item == ITEM_BOMBCHU || item == ITEM_FISHING_ROD;
}

#endif
