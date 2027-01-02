#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <libultraship/bridge/consolevariablebridge.h>

extern "C" {
#include "LivingFileSelect.h"
#include "functions.h"
#include "macros.h"
#include "variables.h"
#include "mods/extended_inventory.h"
}

#include "2s2h/FleetShipCombo/FleetComboItems.h"
#include "../../../../combo/menu/LivingFileSelectIconResources.h"
#include "../../../../combo/menu/LivingFileSelectMmResume.h"
#include "../../../../combo/ComboGameMode.h"
extern "C" {
u8 ResourceMgr_FileExists(const char* path);
u8 ResourceMgr_FileAltExists(const char* path);
bool ResourceMgr_IsAltAssetsEnabled();
}

namespace {
constexpr char kEnabled[] = "gEnhancements.FileSelect.LivingMenus";
constexpr char kMoreInfo[] = "gEnhancements.FileSelect.MoreInfo";
constexpr int kSlotCount = FILE_NUM_OWL_SAVE_OFFSET;

// This is a projection of the save already validated by SRAM's file-select
// machinery, not another save subsystem. Copy/creation trigger the same hook.
// No call here loads, migrates, writes or heals a save.
struct FileSnapshot {
    bool valid = false;
    Inventory inventory = {};
    u16 equipment = 0;
    u32 skullTokens = 0;
    s32 entrance = 0;
    s32 pauseEntrance = -1;
    s32 owlEntrance = -1;
    bool owl = false;
    bool firstCycle = false;
    LivingFileSelectProgress progress = {};
    u16 time = 0;
    u8 season = SEASON_OFF;
    u8 playerForm = 0;
};

std::array<FileSnapshot, FILE_NUM_MAX_WITH_OWL_SAVE> sFiles;
LivingFileIcons::Pager sPager;

// Resolve the saved season as read-only data. Seasons_GetSeason() is deliberately
// not called: it self-heals the live NEI state. Persisted seasonal gates and
// owned seasons are sufficient for a preview; do not unlock new ones here.
u8 SnapshotSeason(const NeiSaveData& nei) {
    const u8 owned = (nei.seasonsOwned | nei.seasonsGates) & ((1 << SEASON_COUNT) - 1);
    if (nei.season == SEASON_OFF) {
        return SEASON_OFF;
    }
    if (nei.season < SEASON_COUNT && (owned & (1 << nei.season))) {
        return nei.season;
    }
    for (u8 season = 0; season < SEASON_COUNT; ++season) {
        if (owned & (1 << season)) {
            return season;
        }
    }
    return SEASON_OFF;
}

void Capture(s16 slot, bool owl, const SaveContext* context) {
    if (slot < 0 || slot >= kSlotCount || context == nullptr) {
        return;
    }
    auto& snapshot = sFiles[slot + (owl ? kSlotCount : 0)];
    const Save& save = context->save;
    const auto& info = save.saveInfo;
    // The native hook also runs for newly created saves and copy destinations.
    // Respect the same occupied marker as the file-select menu.
    snapshot = {};
    if (std::memcmp(info.playerData.newf, "ZELDA3", 6) != 0) {
        return;
    }
    snapshot.valid = true;
    snapshot.inventory = info.inventory;
    snapshot.equipment = info.equips.equipment;
    snapshot.skullTokens = info.skullTokenCount;
    snapshot.entrance = save.entrance;
    snapshot.time = save.time;
    snapshot.season = SnapshotSeason(save.shipSaveInfo.nei);
    snapshot.playerForm = save.playerForm;
    snapshot.owl = owl && save.isOwlSave;
    snapshot.firstCycle = save.isFirstCycle;
    snapshot.pauseEntrance = save.shipSaveInfo.pauseSaveEntrance;
    // Check foreign title-screen wire constants against the native engine.
    static_assert(LivingMmResume::kClockTown == ENTRANCE(SOUTH_CLOCK_TOWN, 0));
    static_assert(LivingMmResume::kCutscene == ENTRANCE(CUTSCENE, 0));
    static_assert(LivingMmResume::kOwlEntrances[0] == ENTRANCE(GREAT_BAY_COAST, 11));
    static_assert(LivingMmResume::kOwlEntrances[1] == ENTRANCE(ZORA_CAPE, 6));
    static_assert(LivingMmResume::kOwlEntrances[2] == ENTRANCE(SNOWHEAD, 3));
    static_assert(LivingMmResume::kOwlEntrances[3] == ENTRANCE(MOUNTAIN_VILLAGE_WINTER, 8));
    static_assert(LivingMmResume::kOwlEntrances[4] == ENTRANCE(SOUTH_CLOCK_TOWN, 9));
    static_assert(LivingMmResume::kOwlEntrances[5] == ENTRANCE(MILK_ROAD, 4));
    static_assert(LivingMmResume::kOwlEntrances[6] == ENTRANCE(WOODFALL, 4));
    static_assert(LivingMmResume::kOwlEntrances[7] == ENTRANCE(SOUTHERN_SWAMP_POISONED, 10));
    static_assert(LivingMmResume::kOwlEntrances[8] == ENTRANCE(IKANA_CANYON, 4));
    static_assert(LivingMmResume::kOwlEntrances[9] == ENTRANCE(STONE_TOWER, 3));
    static_assert(LivingMmResume::Owl(-1, 7, true, false) == ENTRANCE(SOUTHERN_SWAMP_CLEARED, 10));
    static_assert(LivingMmResume::Owl(-1, 3, false, true) == ENTRANCE(MOUNTAIN_VILLAGE_SPRING, 8));
    auto weekFlag = [&](u16 flag) { return info.weekEventReg[flag >> 8] & (flag & 0xFF); };
    snapshot.owlEntrance =
        LivingMmResume::Owl(snapshot.pauseEntrance, save.owlWarpId, weekFlag(WEEKEVENTREG_CLEARED_WOODFALL_TEMPLE),
                            weekFlag(WEEKEVENTREG_CLEARED_SNOWHEAD_TEMPLE));
    const auto& nei = save.shipSaveInfo.nei;
    auto& p = snapshot.progress;
    LivingProgress_CopyCommon(p, nei);
    p.foreignQuest = nei.ootQuestItems;
    p.foreignSkullTokens = nei.ootGsCount;
    p.marioMask = nei.marioMaskOwned;
    p.banjoMask = nei.banjoMaskOwned;
    p.ritoMask = nei.ritoMaskOwned;
    p.clawshot = nei.clawshotOwned;
    p.spells = nei.ootSpellsOwned;
    p.slingshot = nei.slingshotOwned;
    p.boomerang = nei.ootBoomerangOwned;
    p.hammer = nei.ootHammerOwned;
    p.hookshotLevel = nei.ootHookshotLevel;
}

const FileSnapshot* Find(const FileSelectState* fileSelect, s16 slot) {
    if (fileSelect == nullptr || slot < 0 || slot >= kSlotCount || !SLOT_OCCUPIED(fileSelect, slot)) {
        return nullptr;
    }
    const int index = slot + (fileSelect->isOwlSave[slot + kSlotCount] ? kSlotCount : 0);
    const auto& snapshot = sFiles[index];
    return snapshot.valid ? &snapshot : nullptr;
}

// The item table uses the same native texture resource references as MM's
// inventory and HUD. Do not use receipt/toast icon paths (the generic item
// acquired diamond), copied pixel art, or a new independently loaded atlas.
// Fast3D's regular texture replacement path is preserved.
struct Icon {
    u8 item;
    bool owned;
    bool song = false;
    u8 red = 255;
    u8 green = 255;
    u8 blue = 255;
    u8 sourceSize = 32;
};

constexpr std::array<u8, ITEM_NUM_SLOTS> kInventoryBase = {
    ITEM_OCARINA_OF_TIME,
    ITEM_BOW,
    ITEM_ARROW_FIRE,
    ITEM_ARROW_ICE,
    ITEM_ARROW_LIGHT,
    ITEM_MOONS_TEAR,
    ITEM_BOMB,
    ITEM_BOMBCHU,
    ITEM_DEKU_STICK,
    ITEM_DEKU_NUT,
    ITEM_MAGIC_BEANS,
    ITEM_ROOM_KEY,
    ITEM_POWDER_KEG,
    ITEM_PICTOGRAPH_BOX,
    ITEM_LENS_OF_TRUTH,
    ITEM_HOOKSHOT,
    ITEM_SWORD_GREAT_FAIRY,
    ITEM_LETTER_TO_KAFEI,
    ITEM_BOTTLE,
    ITEM_BOTTLE,
    ITEM_BOTTLE,
    ITEM_BOTTLE,
    ITEM_BOTTLE,
    ITEM_BOTTLE,
};

// The canonical mask order is the inventory's 24 mask slots, not the item ID
// order. An unowned slot's illustration is dimmed, never replaced by a diamond.
constexpr std::array<u8, MASK_NUM_SLOTS> kMaskBase = {
    ITEM_MASK_POSTMAN, ITEM_MASK_ALL_NIGHT, ITEM_MASK_BLAST,  ITEM_MASK_STONE,         ITEM_MASK_GREAT_FAIRY,
    ITEM_MASK_DEKU,    ITEM_MASK_KEATON,    ITEM_MASK_BREMEN, ITEM_MASK_BUNNY,         ITEM_MASK_DON_GERO,
    ITEM_MASK_SCENTS,  ITEM_MASK_GORON,     ITEM_MASK_ROMANI, ITEM_MASK_CIRCUS_LEADER, ITEM_MASK_KAFEIS_MASK,
    ITEM_MASK_COUPLE,  ITEM_MASK_TRUTH,     ITEM_MASK_ZORA,   ITEM_MASK_KAMARO,        ITEM_MASK_GIBDO,
    ITEM_MASK_GARO,    ITEM_MASK_CAPTAIN,   ITEM_MASK_GIANT,  ITEM_MASK_FIERCE_DEITY,
};

// Resolve actual native item IDs, including the contents of all six bottles,
// ocarina and trade-item variants. Unknown/extended markers must never index a
// different item's texture; retain the dim native silhouette instead.
Icon InventoryIcon(const FileSnapshot& snapshot, int slot) {
    const u8 base = kInventoryBase[slot];
    const u8 item = snapshot.inventory.items[slot];
    bool native = item == base;
    if (slot == SLOT_OCARINA) {
        native = item == ITEM_OCARINA_OF_TIME || item == ITEM_OCARINA_FAIRY;
    } else if (slot == SLOT_TRADE_DEED) {
        native = item >= ITEM_MOONS_TEAR && item <= ITEM_DEED_OCEAN;
    } else if (slot == SLOT_TRADE_KEY_MAMA) {
        native = item == ITEM_ROOM_KEY || item == ITEM_LETTER_MAMA;
    } else if (slot == SLOT_TRADE_COUPLE) {
        native = item == ITEM_LETTER_TO_KAFEI || item == ITEM_PENDANT_OF_MEMORIES;
    } else if (slot >= SLOT_BOTTLE_1 && slot <= SLOT_BOTTLE_6) {
        native = item >= ITEM_BOTTLE && item <= ITEM_OBABA_DRINK;
    }
    return { native ? item : base, native };
}

u8 Equip(const FileSnapshot& snapshot, EquipmentType type) {
    return (snapshot.equipment & gEquipMasks[type]) >> gEquipShifts[type];
}

u8 Upgrade(const FileSnapshot& snapshot, UpgradeType type) {
    return (snapshot.inventory.upgrades & gUpgradeMasks[type]) >> gUpgradeShifts[type];
}

bool Quest(const FileSnapshot& snapshot, int quest) {
    return (snapshot.inventory.questItems & (1u << quest)) != 0;
}

// Twelve columns by six rows: two rows of items, two rows of masks and
// two rows of equipment, quest rewards, notebook, token and songs.
constexpr int kGridCols = 12;
constexpr int kGridRows = 6;
constexpr int kCell = 12;
constexpr int kLeft = 15;
constexpr int kTop = 127;
using IconGrid = std::array<Icon, kGridCols * kGridRows>;
static_assert(kGridCols * kGridRows == ITEM_NUM_SLOTS + MASK_NUM_SLOTS + 5 + 4 + 2 + 13);

IconGrid BuildGrid(const FileSnapshot& snapshot) {
    IconGrid grid = {};
    int next = 0;
    for (int slot = 0; slot < ITEM_NUM_SLOTS; ++slot) {
        grid[next++] = InventoryIcon(snapshot, slot);
    }
    for (int slot = 0; slot < MASK_NUM_SLOTS; ++slot) {
        const u8 mask = kMaskBase[slot];
        grid[next++] = { mask, snapshot.inventory.items[ITEM_NUM_SLOTS + slot] == mask };
    }
    const u8 sword = Equip(snapshot, EQUIP_TYPE_SWORD);
    const u8 shield = Equip(snapshot, EQUIP_TYPE_SHIELD);
    const u8 quiver = Upgrade(snapshot, UPG_QUIVER);
    const u8 bombs = Upgrade(snapshot, UPG_BOMB_BAG);
    const u8 wallet = Upgrade(snapshot, UPG_WALLET);
    grid[next++] = { static_cast<u8>(ITEM_SWORD_KOKIRI + (sword > 0 && sword < EQUIP_VALUE_SWORD_MAX ? sword - 1 : 0)),
                     sword > 0 && sword < EQUIP_VALUE_SWORD_MAX };
    grid[next++] = { static_cast<u8>(ITEM_SHIELD_HERO + (shield == EQUIP_VALUE_SHIELD_MIRROR ? 1 : 0)),
                     shield > 0 && shield < EQUIP_VALUE_SHIELD_MAX };
    grid[next++] = { static_cast<u8>(ITEM_QUIVER_30 + (quiver > 0 && quiver <= 3 ? quiver - 1 : 0)),
                     quiver > 0 && quiver <= 3 };
    grid[next++] = { static_cast<u8>(ITEM_BOMB_BAG_20 + (bombs > 0 && bombs <= 3 ? bombs - 1 : 0)),
                     bombs > 0 && bombs <= 3 };
    grid[next++] = { static_cast<u8>(ITEM_WALLET_DEFAULT + std::min<u8>(wallet, 2)), true };
    for (int i = 0; i < 4; ++i) {
        grid[next++] = { static_cast<u8>(ITEM_REMAINS_ODOLWA + i), Quest(snapshot, QUEST_REMAINS_ODOLWA + i) };
    }
    grid[next++] = { ITEM_BOMBERS_NOTEBOOK, Quest(snapshot, QUEST_BOMBERS_NOTEBOOK) };
    grid[next++] = { ITEM_SKULL_TOKEN, snapshot.skullTokens != 0, false, 255, 255, 255, 24 };

    // The quest subscreen's native colored IA8 note: 16x24, not RGBA32.
    constexpr u8 songColors[12][3] = {
        { 150, 255, 100 }, { 255, 80, 40 },   { 100, 150, 255 }, { 255, 160, 0 },
        { 255, 100, 255 }, { 255, 240, 100 }, { 255, 255, 255 }, { 255, 255, 255 },
        { 255, 255, 255 }, { 255, 255, 255 }, { 255, 255, 255 }, { 255, 255, 255 },
    };
    for (int i = 0; i < 12; ++i) {
        grid[next++] = { static_cast<u8>(ITEM_SONG_SONATA + i),
                         Quest(snapshot, QUEST_SONG_SONATA + i),
                         true,
                         songColors[i][0],
                         songColors[i][1],
                         songColors[i][2] };
    }
    grid[next++] = { ITEM_SONG_LULLABY_INTRO, Quest(snapshot, QUEST_SONG_LULLABY_INTRO), true, 255, 80, 40 };
    return grid;
}

LivingFileIcons::Icons AcquiredIcons(const FileSnapshot& snapshot) {
    LivingFileIcons::Icons icons;
    const auto native = BuildGrid(snapshot);
    const auto& p = snapshot.progress;
    auto bottleIcon = [](u8 item) -> const char* {
        if (item >= ITEM_BOTTLE && item <= ITEM_OBABA_DRINK)
            return static_cast<const char*>(gItemIcons[item]);
        if (item == ITEM_BOTTLE_LETTER_RUTO)
            return "__OTR__textures/icon_item_static/gItemIconBottleRutosLetterTex";
        if (item == ITEM_BOTTLE_WITH_MAGIC_MUSHROOM)
            return "__OTR__icon_item_static_yar/gItemIconBottledMushroomTex";
        return nullptr;
    };
    const bool hasWheel = std::any_of(std::begin(p.bottleSlots), std::end(p.bottleSlots),
                                      [&](u8 item) { return bottleIcon(item) != nullptr; });
    for (size_t i = 0; i < native.size(); ++i) {
        const auto& icon = native[i];
        if (i >= SLOT_BOTTLE_1 && i <= SLOT_BOTTLE_6) {
            if (!hasWheel)
                LivingFileIcons::Add(icons, { bottleIcon(snapshot.inventory.items[i]) }, true);
            continue;
        }
        if (!icon.owned || icon.item >= ARRAY_COUNT(gItemIcons) || gItemIcons[icon.item] == nullptr)
            continue;
        LivingFileIcons::Icon art = { static_cast<const char*>(gItemIcons[icon.item]),
                                      static_cast<u8>(icon.song ? 16 : icon.sourceSize),
                                      static_cast<u8>(icon.song ? 24 : icon.sourceSize),
                                      icon.song,
                                      icon.red,
                                      icon.green,
                                      icon.blue };
        // Separate bottles and distinct learned songs may use the same art.
        LivingFileIcons::Add(icons, art, icon.song || (i >= SLOT_BOTTLE_1 && i <= SLOT_BOTTLE_6));
    }
    if (hasWheel)
        for (const auto& item : p.bottleSlots)
            LivingFileIcons::Add(icons, { bottleIcon(item) }, true);
    LivingFileIcons::AppendCommon(icons, snapshot.progress);
    LivingFileIcons::AppendTrades(icons, snapshot.progress);
    LivingFileIcons::AppendMmMasks(icons, snapshot.progress, 0, false);
    LivingFileIcons::AppendOotMasks(icons, snapshot.progress);
    LivingFileIcons::AppendOotProgress(icons, snapshot.progress);
    LivingFileIcons::ResolveIcons(icons, false, [](const char* path) {
        return ResourceMgr_FileExists(path) || (ResourceMgr_IsAltAssetsEnabled() && ResourceMgr_FileAltExists(path));
    });
    return icons;
}
} // namespace

// OPEN_DISPS/CLOSE_DISPS declare the native C interpolation hooks in block scope.
// Keep this helper at file scope so those declarations resolve to the C exports.
static void DrawIcon(GraphicsContext* gfxCtx, const LivingFileIcons::Icon& icon, int left, int top) {
    constexpr int kSize = 11;
    const int width = icon.width == 16 && icon.height == 24 ? 7 : kSize;
    const int x = left + (kCell - width) / 2;
    OPEN_DISPS(gfxCtx);
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, icon.red, icon.green, icon.blue, 255);
    if (icon.intensityAlpha) {
        gDPLoadTextureBlock(POLY_OPA_DISP++, icon.path, G_IM_FMT_IA, G_IM_SIZ_8b, icon.width, icon.height, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                            G_TX_NOLOD, G_TX_NOLOD);
    } else {
        gDPLoadTextureBlock(POLY_OPA_DISP++, icon.path, G_IM_FMT_RGBA, G_IM_SIZ_32b, icon.width, icon.height, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                            G_TX_NOLOD, G_TX_NOLOD);
    }
    gSPTextureRectangle(POLY_OPA_DISP++, x * 4, top * 4, (x + width) * 4, (top + kSize) * 4, G_TX_RENDERTILE, 0, 0,
                        (icon.width << 10) / width, (icon.height << 10) / kSize);
    CLOSE_DISPS(gfxCtx);
}

extern "C" s32 MM_LivingFileSelect_Enabled(void) {
    return CVarGetInteger(kEnabled, 1) != 0;
}

extern "C" void MM_LivingFileSelect_Reset(void) {
    sFiles = {};
    sPager = {};
}

extern "C" s32 MM_LivingFileSelect_GetPreview(const FileSelectState* fileSelect, s16 slot, s32* entrance, u16* time,
                                              u8* season, u8* playerForm) {
    const auto* snapshot = Find(fileSelect, slot);
    if (snapshot == nullptr) {
        return false;
    }
    if (entrance != nullptr) {
        *entrance = snapshot->entrance;
    }
    if (time != nullptr) {
        *time = snapshot->time;
    }
    if (season != nullptr) {
        *season = snapshot->season;
    }
    if (playerForm != nullptr) {
        *playerForm = snapshot->playerForm;
    }
    return true;
}

extern "C" s32 MM_LivingFileSelect_GetDestinationEntrance(const FileSelectState* fileSelect, s16 slot, s32* entrance) {
    const auto* snapshot = Find(fileSelect, slot);
    if (!snapshot || !entrance)
        return false;
    *entrance = LivingMmResume::Destination(snapshot->owl, snapshot->owlEntrance, snapshot->firstCycle,
                                            snapshot->pauseEntrance, Combo_IsCombinedGame(),
                                            CVarGetInteger("gEnhancements.Saving.RememberSaveLocation", 0));
    return true;
}

extern "C" void MM_LivingFileSelect_DrawGrid(FileSelectState* fileSelect) {
    if (!MM_LivingFileSelect_Enabled() || !CVarGetInteger(kMoreInfo, 1) ||
        fileSelect->menuMode != FS_MENU_MODE_CONFIG || fileSelect->configMode != CM_MAIN_MENU) {
        return;
    }
    const auto* snapshot = Find(fileSelect, fileSelect->buttonIndex);
    if (snapshot == nullptr) {
        sPager = {};
        return;
    }

    auto* gfxCtx = fileSelect->state.gfxCtx;
    OPEN_DISPS(gfxCtx);
    Gfx_SetupDL39_Opa(gfxCtx);
    gDPPipeSync(POLY_OPA_DISP++);
    // One unobtrusive background for the whole selected-file detail area, no
    // boxes or hover chrome around individual icons.
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetRenderMode(POLY_OPA_DISP++, G_RM_CLD_SURF, G_RM_CLD_SURF2);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 8, 18, 26, 180);
    gDPFillRectangle(POLY_OPA_DISP++, kLeft - 4, kTop - 3, kLeft + kGridCols * kCell + 3, kTop + kGridRows * kCell + 2);
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_MODULATERGBA_PRIM, G_CC_MODULATERGBA_PRIM);
    gDPSetTextureFilter(POLY_OPA_DISP++, G_TF_BILERP);
    CLOSE_DISPS(gfxCtx);

    const auto icons = AcquiredIcons(*snapshot);
    // Reserve the final two cells for the page count only on overflow.
    constexpr size_t fullCapacity = kGridCols * kGridRows;
    const size_t capacity = icons.size() > fullCapacity ? fullCapacity - 2 : fullCapacity;
    const size_t pageCount = sPager.Select(fileSelect->buttonIndex, icons.size(), capacity,
                                           (fileSelect->state.input[0].press.button & BTN_L) != 0);
    const size_t start = sPager.page * capacity;
    for (size_t i = start; i < std::min(start + capacity, icons.size()); ++i) {
        const size_t cell = i - start;
        DrawIcon(gfxCtx, icons[i], kLeft + (cell % kGridCols) * kCell, kTop + (cell / kGridCols) * kCell);
    }
    if (pageCount > 1) {
        GfxPrint printer;
        OPEN_DISPS(gfxCtx);
        GfxPrint_Init(&printer);
        GfxPrint_Open(&printer, POLY_OPA_DISP);
        GfxPrint_SetColor(&printer, 225, 198, 141, 255);
        GfxPrint_SetPosPx(&printer, kLeft + (kGridCols - 2) * kCell, kTop + (kGridRows - 1) * kCell);
        GfxPrint_Printf(&printer, "%d/%d", static_cast<int>(sPager.page + 1), static_cast<int>(pageCount));
        POLY_OPA_DISP = GfxPrint_Close(&printer);
        GfxPrint_Destroy(&printer);
        CLOSE_DISPS(gfxCtx);
    }
}

static RegisterShipInitFunc sLivingFileSelectInit([] {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnFileSelectSaveLoad>(
        [](s16 slot, bool owl, SaveContext* context) { Capture(slot, owl, context); });
});
