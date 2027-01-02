#include <cassert>
#include <cstring>
#include <cstdio>

#include "z64.h"
#include "mods/extended_inventory.h"
#ifdef TEST_MM
#include "2s2h/FleetShipCombo/FleetComboItems.h"
#else
#include "soh/FleetShipCombo/FleetComboItems.h"
#endif

#include "../menu/LivingFileSelectIconResources.h"
#include "../menu/LivingFileSelectMmResume.h"

using namespace LivingFileIcons;

static bool Has(const Icons& icons, const char* path) {
    return std::any_of(icons.begin(), icons.end(), [&](const auto& icon) { return std::strcmp(icon.path, path) == 0; });
}

int main() {
    LivingFileSelectProgress snapshot = {};
    std::fill(std::begin(snapshot.ownedItems), std::end(snapshot.ownedItems), ITEM_NONE);
    std::fill(std::begin(snapshot.bottleSlots), std::end(snapshot.bottleSlots), ITEM_NONE);
    Icons icons;
    AppendCommon(icons, snapshot);
    AppendTrades(icons, snapshot);
    AppendOotMasks(icons, snapshot);
    assert(icons.empty());

    snapshot.ownedItems[0] = ITEM_BALL_AND_CHAIN;
    snapshot.shovelOwned = 1;
    snapshot.magicMirrorOwned = 1;
    snapshot.phantomHourglassOwned = 1;
    snapshot.capeOwned = 1;
    snapshot.slateRunesOwned = 1 << 2;
    snapshot.wandRodsOwned = 1 << 3;
    snapshot.extEquipOwnedBits = 1 << (16 + 6);
    snapshot.extTunicLayoutVersion = 1;
    snapshot.ootMasksOwned = 1 << 6;
    snapshot.tradeAdultOwned = (1 << 0) | (1 << 1);
    snapshot.tradeAdultRevision[1] = 1; // consumed
    snapshot.comboObtainedFc[FCI_BALL_AND_CHAIN] = 1;
    snapshot.comboObtainedFc[FCI_RITO_MASK] = 1;
    snapshot.comboObtainedFc[FCI_SKIJER_ROC] = 2;
    snapshot.comboObtainedFc[FCI_MASK_DEKU] = 1;
    snapshot.comboObtainedFc[FCI_OOT_MEDALLION_FOREST] = 1;
    snapshot.comboObtainedFc[FCI_OOT_STONE_KOKIRI] = 1;
    snapshot.foreignQuest = 1 << 2;
    const auto before = snapshot;

    AppendCommon(icons, snapshot);
    AppendTrades(icons, snapshot);
    AppendOotMasks(icons, snapshot);
    AppendMmMasks(icons, snapshot, 0, false);
    AppendOotProgress(icons, snapshot);

    assert(Has(icons, "__OTR__textures/icon_item_custom/gItemIconBallAndChainTex"));
    assert(Has(icons, "__OTR__textures/icon_item_custom/gItemIconMagicMirrorTex"));
    assert(Has(icons, "__OTR__textures/icon_item_custom/gItemIconPhantomHourglassTex"));
    assert(Has(icons, "__OTR__textures/icon_item_custom/gItemIconSheikahSlateCryonisTex"));
    assert(Has(icons, "__OTR__textures/icon_item_custom/gItemIconMeteorRodTex"));
    assert(Has(icons, "__OTR__textures/icon_item_custom/gItemIconChampionsTunicTex"));
    assert(Has(icons, "__OTR__textures/icon_item_static/gItemIconMaskGerudoTex"));
    assert(Has(icons, "__OTR__textures/icon_item_static/gItemIconPocketEggTex"));
    assert(!Has(icons, "__OTR__textures/icon_item_static/gItemIconPocketCuccoTex"));
    assert(Has(icons, "__OTR__textures/icon_item_custom/gItemIconRitoMaskTex"));
    assert(Has(icons, "__OTR__textures/icon_item_custom/gItemIconRocsCapeTex"));
    assert(Has(icons, "__OTR__icon_item_static_yar/gItemIconDekuMaskTex"));
    assert(Has(icons, "__OTR__textures/icon_item_24_static/gQuestIconMedallionForestTex"));
    assert(Has(icons, "__OTR__textures/icon_item_24_static/gQuestIconMedallionWaterTex"));
    assert(Has(icons, "__OTR__textures/icon_item_24_static/gQuestIconKokiriEmeraldTex"));
    assert(std::count_if(icons.begin(), icons.end(), [](const auto& icon) {
               return std::strcmp(icon.path, "__OTR__textures/icon_item_custom/gItemIconBallAndChainTex") == 0;
           }) == 1);
    assert(std::memcmp(&before, &snapshot, sizeof(snapshot)) == 0);

    // Missing optional art is omitted, not converted to a generic diamond.
    ResolveIcons(icons, true, [](const char* path) { return std::strstr(path, "RitoMask") == nullptr; });
    assert(!Has(icons, "__OTR__textures/icon_item_custom/gItemIconRitoMaskTex"));
    for (const auto& icon : icons) {
        assert(std::strstr(icon.path, "Diamond") == nullptr);
        assert((reinterpret_cast<uintptr_t>(icon.path) & 1u) == 0u);
        assert(StableTexturePath(icon.path) == icon.path);
    }

    Pager pager;
    assert(pager.Select(0, 130, 58, false) == 3 && pager.page == 0);
    assert(pager.Select(0, 130, 58, true) == 3 && pager.page == 1);
    assert(pager.Select(0, 130, 58, true) == 3 && pager.page == 2);
    assert(pager.Select(0, 130, 58, true) == 3 && pager.page == 0);
    pager.Select(0, 130, 58, true);
    assert(pager.Select(1, 130, 58, true) == 3 && pager.page == 0);
    assert(pager.Select(1, 1, 58, true) == 1 && pager.page == 0);

    assert(LivingMmResume::Owl(1234, 7, true, false) == 1234);
    assert(LivingMmResume::Owl(-1, 7, true, false) == LivingMmResume::Entrance(6, 10));
    assert(LivingMmResume::Owl(-1, 3, false, true) == LivingMmResume::Entrance(0x57, 8));
    assert(LivingMmResume::Owl(-1, 15, false, false) == 0);
    assert(LivingMmResume::Destination(false, 0, true, -1, false, false) == LivingMmResume::kClockTown);
    assert(LivingMmResume::Destination(false, 0, false, -1, false, false) == LivingMmResume::kCutscene);
    assert(LivingMmResume::Destination(false, 0, false, 123, true, true) == 123);
    assert(LivingMmResume::Destination(true, 123, false, -1, true, false) == 123);
    std::puts("Living file select icon/resume fixtures passed");
}
