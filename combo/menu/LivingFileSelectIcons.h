#pragma once

#include "LivingFileSelectProgress.h"

#include <algorithm>
#include <cstring>
#include <vector>

// Use the actual in-game inventory/quest texture keys, not the get-item
// notification atlas. A path remains an OTR path through deferred rendering;
// Fast3D then resolves the current icon pack and its actual texture dimensions.
namespace LivingFileIcons {
struct Icon {
    const char* path;
    uint8_t width = 32;
    uint8_t height = 32;
    bool intensityAlpha = false;
    uint8_t red = 255;
    uint8_t green = 255;
    uint8_t blue = 255;
};

using Icons = std::vector<Icon>;

inline void Add(Icons& icons, const Icon& icon, bool allowDuplicate = false) {
    if (!icon.path)
        return;
    if (!allowDuplicate && std::any_of(icons.begin(), icons.end(), [&](const Icon& previous) {
            return std::strcmp(previous.path, icon.path) == 0 && previous.red == icon.red &&
                   previous.green == icon.green && previous.blue == icon.blue;
        }))
        return;
    icons.push_back(icon);
}

#define CUSTOM(name) "__OTR__textures/icon_item_custom/gItemIcon" name "Tex"
#define OOT_ITEM(name) "__OTR__textures/icon_item_static/gItemIcon" name "Tex"
#define OOT_QUEST(name) "__OTR__textures/icon_item_24_static/gQuestIcon" name "Tex"
#define MM_ITEM(name) "__OTR__icon_item_static_yar/gItemIcon" name "Tex"

inline bool Owned(const LivingFileSelectProgress& progress, uint16_t item) {
    return std::find(std::begin(progress.ownedItems), std::end(progress.ownedItems), item) !=
           std::end(progress.ownedItems);
}

static_assert(FCI_MAX <= sizeof(LivingFileSelectProgress::comboObtainedFc));
inline bool Got(const LivingFileSelectProgress& progress, FcComboItemId item) {
    return progress.comboObtainedFc[item] != 0;
}

inline void AppendCommon(Icons& icons, const LivingFileSelectProgress& p) {
    auto custom = [&](bool owned, const char* path) {
        if (owned)
            Add(icons, { path });
    };
    // Local item IDs intentionally remain symbolic: MM and OoT have different
    // NEI item-value layouts. Do not interpret a remote slot as a local ID.
    const struct {
        uint16_t id;
        const char* path;
    } slots[] = {
        { ITEM_ROCS_FEATHER_SKIJER, CUSTOM("RocsFeather") },
        { ITEM_ROCS_CAPE, CUSTOM("RocsCape") },
        { ITEM_ZONAI_PERMAFROST, CUSTOM("ZonaiPermafrost") },
        { ITEM_DEMISE_DESTRUCTION, CUSTOM("DemiseDestruction") },
        { ITEM_DEKU_LEAF, CUSTOM("DekuLeaf") },
        { ITEM_SWITCH_HOOK, CUSTOM("SwitchHook") },
        { ITEM_MOGMA_MITTS, CUSTOM("MogmaMitts") },
        { ITEM_GUST_JAR, CUSTOM("GustJar") },
        { ITEM_BALL_AND_CHAIN, CUSTOM("BallAndChain") },
        { ITEM_WHIP, CUSTOM("Whip") },
        { ITEM_SPINNER, CUSTOM("Spinner") },
        { ITEM_BEETLE, CUSTOM("Beetle") },
        { ITEM_MINISH_CAP, CUSTOM("MinishCap") },
        { ITEM_DESIRE_SENSOR, CUSTOM("DesireSensor") },
        { EXT_ITEM_SHADOW_CRYSTAL, CUSTOM("ShadowCrystal") },
    };
    for (const auto& entry : slots)
        custom(Owned(p, entry.id), entry.path);
    custom(p.separateFeather, "__OTR__textures/icon_item_static/gRocsFeatherTex");
    custom(p.hyliasGraceOwned || Owned(p, ITEM_HYLIAS_GRACE), CUSTOM("HyliaGrace"));
    custom(p.phantomHourglassOwned || Owned(p, EXT_ITEM_PHANTOM_HOURGLASS), CUSTOM("PhantomHourglass"));
    custom(p.timeGateOwned || Owned(p, ITEM_TIME_GATE), CUSTOM("TimeGate"));
    custom(p.magicMirrorOwned || Owned(p, EXT_ITEM_MAGIC_MIRROR), CUSTOM("MagicMirror"));
    custom(p.seasonsRodOwned || Owned(p, EXT_ITEM_ROD_OF_SEASONS), CUSTOM("RodOfSeasons"));
    custom(p.shovelOwned || Owned(p, ITEM_SHOVEL), CUSTOM("Shovel"));
    custom(p.dominionOwned || Owned(p, ITEM_DOMINION_ROD), CUSTOM("DominionRod"));
    custom(p.pokeballOwned || Owned(p, ITEM_POKEBALL), CUSTOM("Pokeball"));
    custom(p.netEquipped || Owned(p, ITEM_NET), CUSTOM("Net"));
    custom(p.bottomlessBottleMode || Owned(p, ITEM_BOTTOMLESS_BOTTLE), CUSTOM("BottomlessBottle"));
    custom(p.bombArrowsOwned || (p.twilightUpgrade & 2) || Owned(p, ITEM_BOMB_ARROWS), CUSTOM("BombArrows"));
    custom(p.marioMask, CUSTOM("MarioMask"));
    custom(p.banjoMask, CUSTOM("BanjoMask"));
    custom(p.ritoMask, CUSTOM("RitoMask"));
    custom(p.clawshot || (p.twilightUpgrade & 1), CUSTOM("Clawshot"));
    custom(p.twilightUpgrade & 4, CUSTOM("GaleBoomerang"));
    custom(p.caneSkills & 3, CUSTOM("CaneOfSomaria"));
    custom(p.caneSkills & 4, CUSTOM("Trirod"));
    custom(p.caneSkills & 24, CUSTOM("CaneOfPacci"));
    custom(p.caneSkills & 32, CUSTOM("Ultrahand"));
    custom(!p.caneSkills && Owned(p, ITEM_CANE_OF_SOMARIA), CUSTOM("CaneOfSomaria"));
    custom(p.capeOwned, CUSTOM("MagicCapePassive"));
    custom(p.pendantOwned, MM_ITEM("PendantOfMemories"));
    custom(p.cojiroPartnerOwned, OOT_ITEM("Cojiro"));
    custom(p.pictobox, MM_ITEM("PictographBox"));
    custom(p.powerKegOwned, MM_ITEM("PowderKeg"));
    if (p.quartzOwned)
        Add(icons, { "__OTR__textures/icon_item_custom/gQuestIconQuartzOfMotionTex", 24, 24 });

    const char* const lanterns[] = { CUSTOM("Lantern"), CUSTOM("LanternFire"), CUSTOM("LanternBlue"),
                                     CUSTOM("LanternPoe"), CUSTOM("LanternGreen") };
    custom(Owned(p, ITEM_LANTERN), lanterns[std::min<uint32_t>(p.lanternFireType, 4)]);
    // Each independent rod and rune has its actual inventory icon. Legacy
    // single-slot saves can still show the old elemental wand/Slate itself.
    const char* const rods[] = { CUSTOM("SandRod"),   CUSTOM("TornadoRod"), CUSTOM("WaterRod"),
                                 CUSTOM("MeteorRod"), CUSTOM("StormRod"),   CUSTOM("ShadowScepter") };
    for (size_t i = 0; i < std::size(rods); ++i)
        custom(p.wandRodsOwned & (1u << i), rods[i]);
    custom(!p.wandRodsOwned && Owned(p, ITEM_ELEMENTAL_WAND), CUSTOM("ElementalWand"));
    const char* const runes[] = { CUSTOM("SheikahSlateBomb"), CUSTOM("SheikahSlateStasis"),
                                  CUSTOM("SheikahSlateCryonis"), CUSTOM("SheikahSlateMasterCycle"),
                                  CUSTOM("SheikahSlateSensor") };
    for (size_t i = 0; i < std::size(runes); ++i)
        custom(p.slateRunesOwned & (1u << i), runes[i]);
    custom(!p.slateRunesOwned && Owned(p, EXT_ITEM_SHEIKAH_SLATE), CUSTOM("SheikahSlate"));

    // Extended-equipment bit layout (ExtEquip_GetBit): bits 16..27, four
    // equipment types with three entries each. Do not reinterpret legacy cape
    // and pendant ownership as modern tunics/boots before migration.
    const char* const equipment[] = {
        CUSTOM("CaneOfByrna"), CUSTOM("FourSword"),     CUSTOM("Trident"),        CUSTOM("GoddessShield"),
        CUSTOM("KiteShield"),  CUSTOM("ShieldOfIkana"), CUSTOM("ChampionsTunic"), CUSTOM("MagicTunic"),
        CUSTOM("SagesTunic"),  CUSTOM("PegasusAnklet"), CUSTOM("ClimbBoots"),     CUSTOM("RocBoots"),
    };
    for (size_t i = 0; i < std::size(equipment); ++i) {
        if (!(p.extEquipOwnedBits & (1u << (16 + i))))
            continue;
        if (i == 6 && !p.extTunicLayoutVersion)
            custom(true, CUSTOM("MagicCapePassive"));
        else if (i == 10 && !p.extBootsLayoutVersion)
            custom(true, MM_ITEM("PendantOfMemories"));
        else
            custom(true, equipment[i]);
    }
    // Shields may have arrived in the unified registry before a local
    // equipment cell has been materialized (bits match FC_SHIELD_*).
    custom(p.shieldOwned & (1u << 3), CUSTOM("GoddessShield"));
    custom(p.shieldOwned & (1u << 4), CUSTOM("KiteShield"));
    custom(p.shieldOwned & (1u << 5), CUSTOM("ShieldOfIkana"));
    custom(p.weaponUpgrades & (1u << 1), MM_ITEM("RazorSword"));
    custom(p.weaponUpgrades & (1u << 2), MM_ITEM("GildedSword"));
    custom(p.weaponUpgrades & (1u << 4), MM_ITEM("GreatFairysSword"));

    // The cross-item registry records earned counts before the inactive game
    // materializes those items. Only permanent inventory/quest items appear
    // from these counts, never consumed trade items, ammos, traps or generic
    // receipt placeholders.
    const struct {
        FcComboItemId id;
        const char* path;
    } shared[] = {
        { FCI_WHIP, CUSTOM("Whip") },
        { FCI_SPINNER, CUSTOM("Spinner") },
        { FCI_BOMB_ARROWS, CUSTOM("BombArrows") },
        { FCI_DEKU_LEAF, CUSTOM("DekuLeaf") },
        { FCI_TIME_GATE, CUSTOM("TimeGate") },
        { FCI_BEETLE, CUSTOM("Beetle") },
        { FCI_SWITCH_HOOK, CUSTOM("SwitchHook") },
        { FCI_MOGMA_MITTS, CUSTOM("MogmaMitts") },
        { FCI_GUST_JAR, CUSTOM("GustJar") },
        { FCI_BALL_AND_CHAIN, CUSTOM("BallAndChain") },
        { FCI_HYLIAS_GRACE, CUSTOM("HyliaGrace") },
        { FCI_MINISH_CAP, CUSTOM("MinishCap") },
        { FCI_POKEBALL, CUSTOM("Pokeball") },
        { FCI_SHOVEL, CUSTOM("Shovel") },
        { FCI_DOMINION_ROD, CUSTOM("DominionRod") },
        { FCI_DESIRE_SENSOR, CUSTOM("SheikahSlateSensor") },
        { FCI_CLAWSHOT, CUSTOM("Clawshot") },
        { FCI_NET, CUSTOM("Net") },
        { FCI_BOTTOMLESS_BOTTLE, CUSTOM("BottomlessBottle") },
        { FCI_ROCS_FEATHER, "__OTR__textures/icon_item_static/gRocsFeatherTex" },
        { FCI_PHANTOM_HOURGLASS, CUSTOM("PhantomHourglass") },
        { FCI_SHADOW_CRYSTAL, CUSTOM("ShadowCrystal") },
        { FCI_ROD_OF_SEASONS, CUSTOM("RodOfSeasons") },
        { FCI_MARIO_MASK, CUSTOM("MarioMask") },
        { FCI_BANJO_MASK, CUSTOM("BanjoMask") },
        { FCI_RITO_MASK, CUSTOM("RitoMask") },
        { FCI_MAGIC_MIRROR, CUSTOM("MagicMirror") },
        { FCI_DEMISE_DESTRUCTION, CUSTOM("DemiseDestruction") },
        { FCI_ZONAI_PERMAFROST, CUSTOM("ZonaiPermafrost") },
        { FCI_PICTOGRAPH_BOX, MM_ITEM("PictographBox") },
        { FCI_POWDER_KEG, MM_ITEM("PowderKeg") },
        { FCI_EXT_CANE_OF_BYRNA, CUSTOM("CaneOfByrna") },
        { FCI_EXT_FOUR_SWORD, CUSTOM("FourSword") },
        { FCI_EXT_DIVINE_SHIELD, CUSTOM("GoddessShield") },
        { FCI_EXT_SHEIKAH_SHIELD, CUSTOM("KiteShield") },
        { FCI_SHIELD_OF_IKANA, CUSTOM("ShieldOfIkana") },
        { FCI_EXT_MAGIC_CAPE, CUSTOM("MagicCapePassive") },
        { FCI_EXT_CHAMPIONS_TUNIC, CUSTOM("ChampionsTunic") },
        { FCI_EXT_SPIRIT_BREASTPLATE, CUSTOM("MagicTunic") },
        { FCI_EXT_PEGASUS_ANKLET, CUSTOM("PegasusAnklet") },
        { FCI_EXT_WATER_DRAGON_SCALE, CUSTOM("WaterDragonScale") },
        { FCI_EXT_TRIDENT, CUSTOM("Trident") },
        { FCI_EXT_CLIMB_BOOTS, CUSTOM("ClimbBoots") },
        { FCI_EXT_ROC_BOOTS, CUSTOM("RocBoots") },
        { FCI_PENDANT_OF_MEMORIES, MM_ITEM("PendantOfMemories") },
        { FCI_WAND_SAND_ROD, CUSTOM("SandRod") },
        { FCI_WAND_TORNADO_ROD, CUSTOM("TornadoRod") },
        { FCI_WAND_WATER_ROD, CUSTOM("WaterRod") },
        { FCI_WAND_METEOR_ROD, CUSTOM("MeteorRod") },
        { FCI_WAND_STORM_ROD, CUSTOM("StormRod") },
        { FCI_WAND_SHADOW_SCEPTER, CUSTOM("ShadowScepter") },
        { FCI_SLATE_RUNE_BOMB, CUSTOM("SheikahSlateBomb") },
        { FCI_SLATE_RUNE_MASTER_CYCLE, CUSTOM("SheikahSlateMasterCycle") },
        { FCI_SLATE_RUNE_STASIS, CUSTOM("SheikahSlateStasis") },
        { FCI_SLATE_RUNE_CRYONIS, CUSTOM("SheikahSlateCryonis") },
    };
    for (const auto& entry : shared)
        custom(Got(p, entry.id), entry.path);
    if (!Owned(p, ITEM_LANTERN))
        custom(Got(p, FCI_LANTERN), CUSTOM("Lantern"));
    if (!p.caneSkills)
        custom(Got(p, FCI_CANE_OF_SOMARIA), CUSTOM("CaneOfSomaria"));
    if (!p.wandRodsOwned)
        custom(Got(p, FCI_ELEMENTAL_WAND), CUSTOM("ElementalWand"));
    if (!p.slateRunesOwned)
        custom(Got(p, FCI_SHEIKAH_SLATE), CUSTOM("SheikahSlate"));
    const uint8_t roc = p.comboObtainedFc[FCI_SKIJER_ROC];
    if (!Owned(p, ITEM_ROCS_FEATHER_SKIJER) && !Owned(p, ITEM_ROCS_CAPE))
        custom(roc != 0, roc > 1 ? CUSTOM("RocsCape") : CUSTOM("RocsFeather"));
}

// Trade items use their earned bits AND current availability, not trade
// history alone. A consumed item must not reappear in the card.
inline void AppendTrades(Icons& icons, const LivingFileSelectProgress& p) {
    const char* const paths[] = {
        OOT_ITEM("PocketEgg"),         OOT_ITEM("PocketCucco"),      OOT_ITEM("Cojiro"),
        OOT_ITEM("OddMushroom"),       OOT_ITEM("OddPotion"),        OOT_ITEM("PoachersSaw"),
        OOT_ITEM("BrokenGoronsSword"), OOT_ITEM("Prescription"),     OOT_ITEM("EyeballFrog"),
        OOT_ITEM("EyeDrops"),          OOT_ITEM("ClaimCheck"),       MM_ITEM("MoonsTear"),
        MM_ITEM("LandDeed"),           MM_ITEM("SwampDeed"),         MM_ITEM("MountainDeed"),
        MM_ITEM("OceanDeed"),          MM_ITEM("RoomKey"),           MM_ITEM("LetterToKafei"),
        MM_ITEM("LetterToMama"),       MM_ITEM("PendantOfMemories"), OOT_ITEM("WeirdEgg"),
        OOT_ITEM("Chicken"),           OOT_ITEM("ZeldasLetter"),
    };
    for (size_t i = 0; i < std::size(paths); ++i)
        if ((p.tradeAdultOwned & (1u << i)) && !(p.tradeAdultRevision[i] & 1u))
            Add(icons, { paths[i] });
}

inline void AppendOotMasks(Icons& icons, const LivingFileSelectProgress& p) {
    const char* const paths[] = {
        OOT_ITEM("MaskKeaton"), OOT_ITEM("MaskSkull"), OOT_ITEM("MaskSpooky"), OOT_ITEM("MaskBunnyHood"),
        OOT_ITEM("MaskGoron"),  OOT_ITEM("MaskZora"),  OOT_ITEM("MaskGerudo"), OOT_ITEM("MaskTruth"),
    };
    for (size_t i = 0; i < std::size(paths); ++i)
        if (p.ootMasksOwned & (1u << i))
            Add(icons, { paths[i] });
}

inline void AppendMmMasks(Icons& icons, const LivingFileSelectProgress& p, uint16_t maskBase, bool ootHost) {
    const char* const masks[] = {
        MM_ITEM("PostmansHat"),    MM_ITEM("AllNightMask"),     MM_ITEM("BlastMask"),    MM_ITEM("StoneMask"),
        MM_ITEM("GreatFairyMask"), MM_ITEM("DekuMask"),         MM_ITEM("KeatonMask"),   MM_ITEM("BremenMask"),
        MM_ITEM("BunnyHood"),      MM_ITEM("DonGeroMask"),      MM_ITEM("MaskOfScents"), MM_ITEM("GoronMask"),
        MM_ITEM("RomaniMask"),     MM_ITEM("CircusLeaderMask"), MM_ITEM("KafeisMask"),   MM_ITEM("CouplesMask"),
        MM_ITEM("MaskOfTruth"),    MM_ITEM("ZoraMask"),         MM_ITEM("KamaroMask"),   MM_ITEM("GibdoMask"),
        MM_ITEM("GaroMask"),       MM_ITEM("CaptainsHat"),      MM_ITEM("GiantsMask"),   MM_ITEM("FierceDeityMask"),
    };
    // FleetComboItems uses contiguous FCI_MASK_* in the native MM slot order.
    static_assert(FCI_MASK_FIERCE_DEITY - FCI_MASK_POSTMAN == 23);
    for (size_t i = 0; i < std::size(masks); ++i)
        if ((ootHost && p.ownedItems[24 + i] == maskBase + i) ||
            Got(p, static_cast<FcComboItemId>(FCI_MASK_POSTMAN + i)))
            Add(icons, { masks[i] });
}

inline void AppendMmProgress(Icons& icons, const LivingFileSelectProgress& p, uint16_t maskBase) {
    static_assert(FCI_MM_REMAINS_TWINMOLD - FCI_MM_REMAINS_ODOLWA == 3);
    AppendMmMasks(icons, p, maskBase, true);
    const char* const rewards[] = { MM_ITEM("OdolwasRemains"), MM_ITEM("GohtsRemains"), MM_ITEM("GyorgsRemains"),
                                    MM_ITEM("TwinmoldsRemains") };
    for (size_t i = 0; i < std::size(rewards); ++i)
        if ((p.foreignQuest & (1u << i)) || Got(p, static_cast<FcComboItemId>(FCI_MM_REMAINS_ODOLWA + i)))
            Add(icons, { rewards[i] });
    if ((p.foreignQuest & (1u << 18)) || Got(p, FCI_BOMBERS_NOTEBOOK))
        Add(icons, { MM_ITEM("BombersNotebook") });
    // Shared songs (Time/Epona/Storms/Sun/Saria) are represented by the
    // host's own native song icon; distinct MM songs use the native note.
    constexpr uint8_t bits[] = { 6, 7, 8, 9, 10, 13, 15 };
    constexpr uint8_t colors[][3] = {
        { 150, 255, 100 }, { 255, 80, 40 },   { 100, 150, 255 }, { 255, 160, 0 },
        { 255, 100, 255 }, { 255, 255, 255 }, { 255, 255, 255 },
    };
    for (size_t i = 0; i < std::size(bits); ++i)
        if (p.foreignQuest & (1u << bits[i]))
            Add(icons, { MM_ITEM("SongNote"), 16, 24, true, colors[i][0], colors[i][1], colors[i][2] }, true);
}

inline void AppendOotProgress(Icons& icons, const LivingFileSelectProgress& p) {
    static_assert(FCI_OOT_MEDALLION_LIGHT - FCI_OOT_MEDALLION_FOREST == 5);
    static_assert(FCI_OOT_STONE_ZORA - FCI_OOT_STONE_KOKIRI == 2);
    const char* const rewards[] = {
        OOT_QUEST("MedallionForest"), OOT_QUEST("MedallionFire"),   OOT_QUEST("MedallionWater"),
        OOT_QUEST("MedallionSpirit"), OOT_QUEST("MedallionShadow"), OOT_QUEST("MedallionLight"),
    };
    for (size_t i = 0; i < std::size(rewards); ++i)
        if ((p.foreignQuest & (1u << i)) || Got(p, static_cast<FcComboItemId>(FCI_OOT_MEDALLION_FOREST + i)))
            Add(icons, { rewards[i], 24, 24 });
    const char* const stones[] = {
        OOT_QUEST("KokiriEmerald"), OOT_QUEST("GoronRuby"),   OOT_QUEST("ZoraSapphire"),
        OOT_QUEST("StoneOfAgony"),  OOT_QUEST("GerudosCard"), OOT_QUEST("GoldSkulltula"),
    };
    for (size_t i = 0; i < std::size(stones); ++i)
        if ((p.foreignQuest & (1u << (18 + i))) ||
            (i < 3 && Got(p, static_cast<FcComboItemId>(FCI_OOT_STONE_KOKIRI + i))) ||
            (i == 3 && Got(p, FCI_STONE_OF_AGONY)) || (i == 4 && Got(p, FCI_GERUDO_CARD)))
            Add(icons, { stones[i], 24, 24 });
    if (p.foreignSkullTokens)
        Add(icons, { OOT_QUEST("GoldSkulltula"), 24, 24 });
    constexpr uint8_t colors[][3] = {
        { 150, 255, 100 }, { 255, 80, 40 },   { 100, 150, 255 }, { 255, 160, 0 },
        { 255, 100, 255 }, { 255, 240, 100 }, { 255, 255, 255 }, { 255, 255, 255 },
        { 150, 255, 100 }, { 255, 240, 100 }, { 255, 255, 255 }, { 255, 255, 255 },
    };
    for (size_t i = 0; i < std::size(colors); ++i)
        if (p.foreignQuest & (1u << (6 + i)))
            Add(icons,
                { "__OTR__textures/icon_item_static/gSongNoteTex", 16, 24, true, colors[i][0], colors[i][1],
                  colors[i][2] },
                true);
    const char* const spells[] = { OOT_ITEM("DinsFire"), OOT_ITEM("FaroresWind"), OOT_ITEM("NayrusLove") };
    for (size_t i = 0; i < std::size(spells); ++i)
        if (p.spells & (1u << i))
            Add(icons, { spells[i] });
    if (p.slingshot)
        Add(icons, { OOT_ITEM("Slingshot") });
    if (p.boomerang)
        Add(icons, { OOT_ITEM("Boomerang") });
    if (p.hammer)
        Add(icons, { OOT_ITEM("Hammer") });
    if (p.hookshotLevel)
        Add(icons, { p.hookshotLevel > 1 ? OOT_ITEM("Longshot") : OOT_ITEM("Hookshot") });
    if (p.shieldOwned & 1)
        Add(icons, { OOT_ITEM("ShieldDeku") });
    if (p.shieldOwned & 4)
        Add(icons, { OOT_ITEM("ShieldMirror") });
    // FC_* registry indices are stable across both hosts, unlike native item
    // IDs. Display the equipment acquired in the inactive game.
    const struct {
        uint8_t index;
        const char* path;
    } equipment[] = {
        { 64, OOT_ITEM("SwordMaster") },
        { 65, OOT_ITEM("SwordBiggoron") },
        { 80, OOT_ITEM("TunicGoron") },
        { 81, OOT_ITEM("TunicZora") },
        { 82, OOT_ITEM("BootsIron") },
        { 83, OOT_ITEM("BootsHover") },
        { 84, "__OTR__textures/icon_item_static/gItemIconFishingPoleTex" },
    };
    for (const auto& entry : equipment)
        if (p.comboObtained[entry.index])
            Add(icons, { entry.path });
    if (p.comboObtained[94]) {
        const char* const strength[] = { OOT_ITEM("GoronsBracelet"), OOT_ITEM("SilverGauntlets"),
                                         OOT_ITEM("GoldenGauntlets") };
        Add(icons, { strength[std::min<uint8_t>(p.comboObtained[94], 3) - 1] });
    }
}

#undef CUSTOM
#undef OOT_ITEM
#undef OOT_QUEST
#undef MM_ITEM

// Retain page while the selected file remains the same. L advances only when
// the acquired icons exceed the card's available cell count.
struct Pager {
    int slot = -1;
    size_t page = 0;
    size_t Select(int selected, size_t count, size_t capacity, bool advance) {
        const size_t pageCount = std::max<size_t>(1, (count + capacity - 1) / capacity);
        if (slot != selected) {
            slot = selected;
            page = 0;
        } else if (advance && pageCount > 1) {
            page = (page + 1) % pageCount;
        }
        page = std::min(page, pageCount - 1);
        return pageCount;
    }
};
} // namespace LivingFileIcons
