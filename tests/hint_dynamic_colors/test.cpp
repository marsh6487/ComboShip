#include "global.h"
#include <nlohmann/json_fwd.hpp>
#include "2s2h/Rando/Rando.h"
#include "2s2h/Rando/MagicHints.h"
#include "2s2h/CustomMessage/CustomMessage.h"
#include "overlays/actors/ovl_En_Js/z_en_js.h"
#ifdef COMBO_BUILD
#include "2s2h/FleetShipCombo/FleetComboItems.h"
#include "2s2h/FleetShipCombo/FleetComboIds.h"
#include "Rando/MiscBehavior/MiscBehavior.h"
#endif
#include <libultraship/bridge/consolevariablebridge.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>

SaveContext gSaveContext{};
static PlayState play;
static Player player;
static Actor child;
PlayState* gPlayState = &play;
u32 gBitFlags[32]{};
u8 gItemSlots[77]{};
static std::array<int, SENSOR_DESIRE_SLOTS> desires;
static std::vector<int> desireReads;
static std::vector<std::pair<RandoItemId, RandoCheckId>> locationReads;
static CustomMessage::Entry presented;
static int submissions;
static uint32_t maskCount;
static std::vector<bool> emptySelections;
static std::vector<std::string> previews;
static int cvarWrites, menuSaves;
static std::map<RandoCheckId, std::string> posterAreas;
static std::map<RandoCheckId, std::string> posterChecks;
static std::string legacyPosterLocation;
#define HAS_ITEM(item) (INV_CONTENT(item) == item)

extern "C" int32_t CVarGetInteger(const char* key, int32_t fallback) {
    const std::string prefix = CVAR_SENSOR_DESIRE_PREFIX;
    if (!std::string(key).starts_with(prefix)) return fallback;
    const int slot = std::stoi(key + prefix.size());
    desireReads.push_back(slot);
    return desires.at(slot);
}
extern "C" void CVarSetInteger(const char*, int32_t) { ++cvarWrites; }
namespace ImGui {
void TextWrapped(const char*, ...) {}
bool BeginCombo(const char*, const char* preview) { previews.emplace_back(preview); return true; }
bool InputTextWithHint(const char*, const char*, char*, size_t) { return false; }
bool Selectable(const char* text, bool selected) {
    if (std::string(text) == "(empty)") emptySelections.push_back(selected);
    return false;
}
void EndCombo() {}
}
namespace Ship {
struct SensorGui { void SaveConsoleVariablesNextFrame() { ++menuSaves; } };
struct SensorWindow { SensorGui* GetGui() { static SensorGui gui; return &gui; } };
struct Context {
    static Context* GetRawInstance() { static Context context; return &context; }
    SensorWindow* GetWindow() { static SensorWindow window; return &window; }
};
}
namespace Rando::StaticData {
std::map<RandoCheckId, RandoStaticCheck> Checks;
std::map<RandoItemId, RandoStaticItem> Items;
std::string GetLocationNameForHint(RandoCheckId check, bool exact) {
    const auto& names = exact ? posterChecks : posterAreas;
    auto found = names.find(check);
    return found != names.end() ? found->second : "in an Unknown Location";
}
RandoCheckId GetCheckIdFromName(const char* name) {
    for (const auto& [id, check] : Checks) {
        if (check.name && std::strcmp(check.name, name) == 0)
            return id;
    }
    return RC_UNKNOWN;
}
u8 GetIconForZMessage(RandoItemId) { return 0x42; }
#ifdef COMBO_BUILD
const std::string& GetItemDisplayName(RandoItemId item) {
    static std::map<RandoItemId, std::string> names;
    auto found = Items.find(item);
    names[item] = found != Items.end() && found->second.name ? found->second.name : "";
    return names.at(item);
}
RandoCheckId GetCheckIdFromDisplayName(const char* name) {
    for (const auto& [id, check] : posterChecks) {
        if (check == name)
            return id;
    }
    return RC_UNKNOWN;
}
#endif
std::string GetItemName(RandoItemId item, bool, RandoCheckId
#ifdef COMBO_BUILD
                        , bool
#endif
) {
    switch (item) {
        case RI_OOT_NEI_SHOVEL: return "Shovel";
        case RI_BOMB_BAG_20: return "Bomb Bag";
        case RI_BOW: return "Hero's Bow";
        case RI_MASK_DEKU: return "Deku Mask";
        case RI_REMAINS_ODOLWA: return "Odolwa's Remains";
        case RI_REMAINS_GOHT: return "Goht's Remains";
        case RI_REMAINS_GYORG: return "Gyorg's Remains";
        case RI_REMAINS_TWINMOLD: return "Twinmold's Remains";
        default: assert(false); return {};
    }
}
}
#ifdef COMBO_BUILD
// These cases place local MM items; foreign-placement lookup is a controlled boundary.
namespace Rando::MiscBehavior {
const ComboRando::ForeignItem* MM_LookupForeign(RandoCheckId) { return nullptr; }
static uint64_t posterGeneration = 0;
uint64_t ComboRandoGen() { return posterGeneration; }
}
static std::vector<std::pair<std::string, std::string>> posterReveals;
static void RecordPosterReveal(int slot, int kind, int index, const char* key, const char* text) {
    assert(slot == gSaveContext.fileNum && kind == 2 && index == -1);
    posterReveals.emplace_back(key, text);
}
extern "C" {
int gComboGameMode = COMBO_GAME_BOTH;
void (*gMMComboHintReveal)(int, int, int, const char*, const char*) = RecordPosterReveal;
}
#endif
namespace Rando {
// These cases place concrete tiers; the full native converter is exercised by
// tests/shuffle_parity/hints. Keep its concrete-item identity boundary explicit.
RandoItemId ConvertItem(RandoItemId item, RandoCheckId) {
    assert(item == RI_OOT_NEI_SHOVEL || item == RI_BOW || item == RI_BOMB_BAG_20 ||
           item == RI_MASK_DEKU);
    return item;
}
std::vector<HintTarget> GetCrossWorldHintTargets(bool) { return {}; }
std::string GetHintLocationText(RandoItemId item, RandoCheckId check, bool) {
    if (check == RC_UNKNOWN)
        return legacyPosterLocation;
    locationReads.emplace_back(item, check);
    return "at Gerudo Fortress (OOT)";
}
namespace Logic { uint32_t MoonMaskCount() { return maskCount; } }
}
namespace CustomMessage {
Entry LoadVanillaMessageTableEntry(u16) {
    Entry entry;
    entry.msg = "Vanilla play prompt";
    return entry;
}
void LoadCustomMessageIntoFont(Entry entry) { presented = std::move(entry); ++submissions; }
void StartTextbox(std::string text, Entry entry) {
    entry.msg = std::move(text);
    LoadCustomMessageIntoFont(std::move(entry));
}
}
/* COLOR_ENCODER */
/* PRODUCTION */

static void Reset() {
    gSaveContext = {};
    play = {}; player = {}; child = {};
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    player.talkActor = &child;
    for (int bit = 0; bit < 32; ++bit) gBitFlags[bit] = uint32_t(1) << bit;
    gItemSlots[ITEM_MASK_DEKU] = SLOT_MASK_DEKU;
    gItemSlots[ITEM_MASK_GORON] = SLOT_MASK_GORON;
    gItemSlots[ITEM_MASK_ZORA] = SLOT_MASK_ZORA;
    std::fill(std::begin(gSaveContext.save.saveInfo.inventory.items),
              std::end(gSaveContext.save.saveInfo.inventory.items), ITEM_NONE);
    desires.fill(RI_NONE);
    desireReads.clear(); locationReads.clear();
    Rando::StaticData::Checks.clear();
    presented = {}; submissions = 0; maskCount = 0;
    emptySelections.clear(); previews.clear(); cvarWrites = menuSaves = 0;
    posterAreas.clear(); posterChecks.clear(); legacyPosterLocation.clear();
#ifdef COMBO_BUILD
    ComboRando::Combo_SetForeignJson(nullptr);
    ++Rando::MiscBehavior::posterGeneration;
    posterReveals.clear();
#endif
}
static void AddCheck(RandoCheckId check, RandoItemId item, bool shuffled, bool obtained, bool cycle) {
    Rando::StaticData::Checks[check] = {};
    RANDO_SAVE_CHECKS[check].randoItemId = item;
    RANDO_SAVE_CHECKS[check].shuffled = shuffled;
    RANDO_SAVE_CHECKS[check].obtained = obtained;
    RANDO_SAVE_CHECKS[check].cycleObtained = cycle;
}
static std::string Encoded() {
    std::string text = presented.msg;
    CustomMessage::ReplaceColorChars(&text);
    return text;
}
static void Sensor() {
    Reset();
    desires = {RI_NONE, -1, RI_OOT_NEI_SHOVEL, RI_BOW, RI_MAX};
    AddCheck(RC_ASTRAL_OBSERVATORY_PASSAGE_CHEST, RI_OOT_NEI_SHOVEL, false, false, false);
    AddCheck(RC_BENEATH_THE_GRAVEYARD_CHEST, RI_OOT_NEI_SHOVEL, true, true, false);
    AddCheck(RC_BENEATH_THE_GRAVEYARD_DAMPE_CHEST, RI_OOT_NEI_SHOVEL, true, false, true);
    AddCheck(RC_BENEATH_THE_WELL_KEESE_CHEST, RI_OOT_NEI_SHOVEL, true, false, false);
    AddCheck(RC_CLOCK_TOWN_EAST_UPPER_CHEST, RI_BOW, true, false, false);
    const SaveContext before = gSaveContext;
    assert(SensorRune_PrepareHint() == 1);
    assert((desireReads == std::vector<int>{0, 1, 2}));
    assert((locationReads == std::vector<std::pair<RandoItemId, RandoCheckId>>{
        {RI_OOT_NEI_SHOVEL, RC_BENEATH_THE_WELL_KEESE_CHEST}}));
    SensorRune_OpenHint();
    const char expected[] = "The slate senses \x02" "Shovel\x00 \x04"
                            "at Gerudo Fortress (OOT)\x00...";
    assert(Encoded() == std::string(expected, sizeof(expected) - 1) &&
           "sensor item must be green and its location yellow, with prose restored to white");
    assert(submissions == 1 && presented.autoFormat && presented.nextMessageID == 0xFFFF);
    assert(!std::memcmp(&gSaveContext, &before, sizeof(before)));
    // The earlier wished-for Shovel takes priority over an outstanding Bow.
    // Once collected, the next wish becomes answerable without charging here.
    RANDO_SAVE_CHECKS[RC_BENEATH_THE_WELL_KEESE_CHEST].obtained = true;
    assert(SensorRune_PrepareHint() == 1 && locationReads.back() == std::make_pair(RI_BOW, RC_CLOCK_TOWN_EAST_UPPER_CHEST));
    SensorRune_OpenHint();
    const char nextExpected[] = "The slate senses \x02" "Hero's Bow\x00 \x04"
                                "at Gerudo Fortress (OOT)\x00...";
    assert(Encoded() == std::string(nextExpected, sizeof(nextExpected) - 1) && submissions == 2);
    RANDO_SAVE_CHECKS[RC_CLOCK_TOWN_EAST_UPPER_CHEST].obtained = true;
    assert(SensorRune_PrepareHint() == 0 && sSensorHintText.empty() && submissions == 2);
    std::cout << "PASS sensor: green item/yellow location bytes; wish order, outstanding-check gate and save preserved\n";
}
static void Remains() {
    constexpr QuestItem quests[] = {QUEST_REMAINS_ODOLWA, QUEST_REMAINS_GOHT, QUEST_REMAINS_GYORG, QUEST_REMAINS_TWINMOLD};
    constexpr const char* names[] = {"Odolwa's Remains", "Goht's Remains", "Gyorg's Remains", "Twinmold's Remains"};
    for (int type = 1; type <= 4; ++type) {
        Reset(); child.params = type;
        RANDO_SAVE_OPTIONS[RO_ACCESS_TRIALS] = RO_ACCESS_TRIALS_REMAINS;
        const SaveContext before = gSaveContext;
        u16 id = 0x2215; bool table = true;
        OverrideSubJsText(&id, &table);
        const std::string expected = "You need to find " + std::string(1, '\x02') + names[type - 1] +
                                     std::string(1, '\x00') + " before you can play...";
        assert(Encoded() == expected && "moon-child missing-remains item must be green with a white prose tail");
        assert(!table && id == 0x2215 && presented.nextMessageID == 0x2216 && submissions == 1);
        assert(!std::memcmp(&gSaveContext, &before, sizeof(before)));
        SET_QUEST_ITEM(quests[type - 1]);
        table = true; OverrideSubJsText(&id, &table);
        assert(presented.msg == "Vanilla play prompt" && presented.nextMessageID == 0xFFFF);
    }
    Reset(); player.talkActor = nullptr;
    u16 id = 0x2215; bool table = true; OverrideSubJsText(&id, &table);
    assert(table && submissions == 0);
    std::cout << "PASS moon remains: all four green item spans, ownership gates, next IDs and save preserved\n";
}
static void Forms() {
    constexpr ItemId masks[] = {ITEM_MASK_DEKU, ITEM_MASK_GORON, ITEM_MASK_ZORA};
    constexpr const char* names[] = {"the Deku Mask", "the Goron Mask", "the Zora Mask"};
    for (int type = 1; type <= 3; ++type) {
        Reset(); child.params = type;
        RANDO_SAVE_OPTIONS[RO_ACCESS_TRIALS] = RO_ACCESS_TRIALS_FORMS;
        const SaveContext before = gSaveContext;
        u16 id = 0x2215; bool table = true; OverrideSubJsText(&id, &table);
        const std::string expected = "You need to find " + std::string(1, '\x02') + names[type - 1] +
                                     std::string(1, '\x00') + " before you can play...";
        assert(Encoded() == expected && "moon-child missing transformation mask must use the native green item palette");
        assert(!table && presented.nextMessageID == 0x2216 && !std::memcmp(&gSaveContext, &before, sizeof(before)));
        INV_CONTENT(masks[type - 1]) = masks[type - 1];
        OverrideSubJsText(&id, &table);
        assert(presented.msg == "Vanilla play prompt" && presented.nextMessageID == 0xFFFF);
    }
    Reset(); child.params = 4; RANDO_SAVE_OPTIONS[RO_ACCESS_TRIALS] = RO_ACCESS_TRIALS_FORMS;
    u16 id = 0x2215; bool table = true; OverrideSubJsText(&id, &table);
    assert(presented.msg == "Vanilla play prompt" && presented.nextMessageID == 0xFFFF);
    // The separate numeric-mask gate and dismissal keep their original text.
    child.params = 2; RANDO_SAVE_OPTIONS[RO_ACCESS_TRIALS] = RO_ACCESS_TRIALS_20_MASKS;
    OverrideSubJsText(&id, &table);
    assert(presented.msg == "You need more masks to play... Come back when you have at least 6...");
    id = 0x2216; OverrideSubJsText(&id, &table);
    assert(presented.msg == "...\xE0");
    std::cout << "PASS moon forms: three green mask spans, possession gates, type4/count/dismissal behavior preserved\n";
}
static void Selectors() {
    // These ordinary wishes precede RI_NONE in the native enum; none is an
    // ordinal upper/lower range boundary.
    bool allAnswered = true;
    for (const auto item : {RI_BOMB_BAG_20, RI_BOW, RI_MASK_DEKU}) {
        Reset(); desires[0] = item;
        AddCheck(RC_ASTRAL_OBSERVATORY_PASSAGE_CHEST, item, true, false, false);
        const SaveContext before = gSaveContext;
        if (SensorRune_PrepareHint() != 1) {
            std::cerr << "Rejected ordinary Sensor wish: " << Rando::StaticData::GetItemName(item) << '\n';
            allAnswered = false;
            continue;
        }
        SensorRune_OpenHint();
        assert(presented.msg.find(Rando::StaticData::GetItemName(item)) != std::string::npos);
        assert(!std::memcmp(&gSaveContext, &before, sizeof(before)));
    }
    assert(allAnswered && "ordinary item/mask wishes before RI_NONE must remain answerable");
    Reset();
    for (int id = RI_UNKNOWN + 1; id < RI_MAX; ++id) {
        desires[0] = id;
        const auto want = id == RI_NONE ? RI_NONE : static_cast<RandoItemId>(id);
        assert(SensorGetDesire(0) == want);
    }
    for (int id : {std::numeric_limits<int>::min(), -1, int(RI_UNKNOWN), int(RI_NONE), int(RI_MAX),
                   std::numeric_limits<int>::max()}) {
        desires[0] = id;
        assert(SensorGetDesire(0) == RI_NONE);
    }
    const auto reads = desireReads.size();
    assert(SensorGetDesire(-1) == RI_NONE && SensorGetDesire(SENSOR_DESIRE_SLOTS) == RI_NONE &&
           desireReads.size() == reads);
    std::cout << "PASS sensor selectors: ordinary wishes, complete ID range and invalid/sentinel/slot bounds\n";
}
static void Picker() {
    Reset();
    // Execute the real picker helpers and callback with a controlled item
    // catalogue; only ImGui/window persistence are presentation boundaries.
    const auto addItem = [](RandoItemId id, const char* name) {
        Rando::StaticData::Items[id] = {};
        Rando::StaticData::Items[id].name = name;
    };
    addItem(RI_UNKNOWN, "Unknown"); addItem(RI_NONE, "literally nothing");
    addItem(RI_BOMB_BAG_20, "Bomb Bag"); addItem(RI_BOW, "Hero's Bow");
    addItem(RI_MASK_DEKU, "Deku Mask"); addItem(RI_OOT_NEI_SHOVEL, "Shovel");
    addItem(RI_OOT_NEI_MAGIC_MIRROR, "Magic Mirror");
    addItem(RI_MAX, "Bad high ID");
    addItem(RI_HOOKSHOT, ""); addItem(RI_ARROWS_10, nullptr);
    const std::vector<std::pair<int32_t, std::string>> wantChoices = {
        {RI_BOMB_BAG_20, "Bomb Bag"}, {RI_MASK_DEKU, "Deku Mask"}, {RI_BOW, "Hero's Bow"},
        {RI_OOT_NEI_MAGIC_MIRROR, "Magic Mirror"}, {RI_OOT_NEI_SHOVEL, "Shovel"}};
    assert(SensorItemChoices() == wantChoices && "picker must include ordinary items and preserve alphabetical display order");
    desires = {RI_BOMB_BAG_20, RI_BOW, RI_MASK_DEKU, RI_NONE, RI_UNKNOWN};
    DrawSensorDesirePicker();
    assert((previews == std::vector<std::string>{"Bomb Bag", "Hero's Bow", "Deku Mask", "(empty)", "(empty)"}));
    assert((emptySelections == std::vector<bool>{false, false, false, true, true}));
    previews.clear(); emptySelections.clear();
    desires = {std::numeric_limits<int>::min(), std::numeric_limits<int>::max(), -1, RI_MAX, RI_OOT_NEI_SHOVEL};
    DrawSensorDesirePicker();
    assert((previews == std::vector<std::string>{"(empty)", "(empty)", "(empty)", "(empty)", "Shovel"}));
    assert((emptySelections == std::vector<bool>{true, true, true, true, false}));
    assert(cvarWrites == 0 && menuSaves == 0 && "reading wishes must not persist or change their order");
    std::cout << "PASS sensor picker: real sorted choices, preview/empty state, no order/CVar/persistence mutation\n";
}
static void VerifyPosterPages(void (*poster)(u16*, bool*), u16 id, const char* title,
                              std::initializer_list<const char*> expected) {
    bool table = true;
    poster(&id, &table);
    assert(!table && presented.msg.find(title) != std::string::npos && presented.nextMessageID == id);
    size_t remaining = expected.size();
    for (const char* location : expected) {
        table = true;
        poster(&id, &table);
        assert(!table && presented.msg.find(location) != std::string::npos && presented.icon == 0x42);
        assert(presented.nextMessageID == (--remaining == 0 ? 0xFFFF : id));
    }
}
static void Posters() {
    Reset();
    using namespace Rando::StaticData;
    const auto remains = RC_WOODFALL_TEMPLE_BOSS_WARP;
    const auto chest = RC_ASTRAL_OBSERVATORY_PASSAGE_CHEST;
    AddCheck(remains, RI_REMAINS_ODOLWA, false, false, false);
    AddCheck(chest, RI_MASK_DEKU, true, true, false);
    AddCheck(RC_CLOCK_TOWN_EAST_UPPER_CHEST, RI_MASK_ZORA, true, false, false);
    RANDO_SAVE_CHECKS[RC_CLOCK_TOWN_EAST_UPPER_CHEST].skipped = true;
    posterAreas[remains] = "in Odolwa's Lair";
    posterAreas[chest] = "in Astral Observatory";
    gSaveContext.save.shipSaveInfo.rando.randoStartingItems[0] = RI_MASK_GORON;
    VerifyPosterPages(ApplyTransformationHints, 0x1C18, "Departed Soul Alert",
                      { "in Astral Observatory", "Link's pocket", "in an Unknown Location" });
    VerifyPosterPages(ApplyRemainsHint, 0x1C06, "Witcher Wanted",
                      { "in Odolwa's Lair", "in an Unknown Location", "in an Unknown Location", "in an Unknown Location" });
    AddCheck(RC_STARTING_ITEM_SONG_OF_HEALING, RI_MASK_ZORA, true, false, false);
    assert(PosterLocation(RI_MASK_ZORA).find("Link's pocket") != std::string::npos);
    legacyPosterLocation = "in Kakariko Village";
    assert(PosterLocation(RI_REMAINS_TWINMOLD) == legacyPosterLocation);
#ifdef COMBO_BUILD
    const std::array identities = {
        std::tuple{ RI_MASK_DEKU, "Deku Mask", "RI_MASK_DEKU" },
        std::tuple{ RI_MASK_GORON, "Goron Mask", "RI_MASK_GORON" },
        std::tuple{ RI_MASK_ZORA, "Zora Mask", "RI_MASK_ZORA" },
        std::tuple{ RI_REMAINS_ODOLWA, "Odolwa's Remains", "RI_REMAINS_ODOLWA" },
        std::tuple{ RI_REMAINS_GOHT, "Goht's Remains", "RI_REMAINS_GOHT" },
        std::tuple{ RI_REMAINS_GYORG, "Gyorg's Remains", "RI_REMAINS_GYORG" },
        std::tuple{ RI_REMAINS_TWINMOLD, "Twinmold's Remains", "RI_REMAINS_TWINMOLD" }
    };
    for (const auto& [item, name, token] : identities) {
        Items[item] = {};
        Items[item].name = name;
        Items[item].spoilerName = token;
    }
    gSaveContext.save.shipSaveInfo.rando.randoStartingItems[0] = RI_UNKNOWN;
    posterChecks[chest] = "Astral Observatory Chest";
    posterChecks[remains] = "Woodfall Temple Boss Warp";
    const auto other = RC_BENEATH_THE_GRAVEYARD_DAMPE_CHEST;
    AddCheck(other, RI_JUNK, true, false, false);
    posterChecks[other] = "Dampé Chest";
    posterAreas[other] = "beneath the graveyard";
    nlohmann::json seed = {
        { "oot", { { "placements", {
            { "Goron City Pot", "Goron Mask" }, { "Jabu Jabu Chest", "Goron Mask (MM)" },
            { "Spirit Temple Chest", "Odolwa's Remains (OOT)" }, { "Lake Hylia Sun", "Goht's Remains" },
            { "Link's Pocket", "Twinmold's Remains" }
        } } } },
        { "mm", { { "placements", {
            { "Astral Observatory Chest", "Blue Rupee" }, { "Woodfall Temple Boss Warp", "Zora Mask (MM)" },
            { "Dampé Chest", "Gyorg's Remains" }
        } } } },
        { "hints", { { "mm", { { "itemLocations", { { "Deku Mask", "in Death Mountain Trail (OOT)" } } } } } } },
        { "foreign", nlohmann::json::array({
            { { "checkGame", "oot" }, { "checkName", "Death Mountain Trail Heart Piece" }, { "itemGame", "mm" },
                { "itemName", "Deku Mask" } },
            { { "checkGame", "mm" }, { "checkName", "Dampé Chest" }, { "itemGame", "oot" }, { "itemName", "Gyorg's Remains" } },
            { { "checkGame", "mm" }, { "checkName", "Trap Disguise" }, { "itemGame", "oot" }, { "itemName", "Ice Trap" },
                { "trap", true }, { "fakeItemName", "Odolwa's Remains" } },
        }) },
    };
    const auto push = [&seed]() {
        ComboRando::Combo_SetForeignJson(seed.dump().c_str());
        ++Rando::MiscBehavior::posterGeneration;
    };
    push();
    const SaveContext before = gSaveContext;
    VerifyPosterPages(ApplyTransformationHints, 0x1C18, "Departed Soul Alert",
                      { "in Death Mountain Trail (OOT)", "at Jabu Jabu Chest (OOT)", "in Odolwa's Lair" });
    assert(posterReveals.size() == 1 && posterReveals[0].first == "Deku Mask");
    assert(PosterLocation(RI_MASK_GORON) == "at Jabu Jabu Chest (OOT)");
    VerifyPosterPages(ApplyRemainsHint, 0x1C06, "Witcher Wanted",
                      { "at Spirit Temple Chest (OOT)", "at Lake Hylia Sun (OOT)", "beneath the graveyard", "Link's pocket" });
    assert(!std::memcmp(&gSaveContext, &before, sizeof(before)));
    seed["oot"]["placements"].erase("Jabu Jabu Chest");
    seed["sharedItems"] = { "goronMask" };
    push();
    assert(PosterLocation(RI_MASK_GORON) == "at Goron City Pot (OOT)");
    seed.erase("hints");
    push();
    assert(PosterLocation(RI_MASK_DEKU) == "at Death Mountain Trail Heart Piece (OOT)");
    seed["oot"]["placements"].erase("Spirit Temple Chest");
    push();
    assert(PosterLocation(RI_REMAINS_ODOLWA) == "in an Unknown Location");
    ComboRando::Combo_SetForeignJson("corrupt");
    ++Rando::MiscBehavior::posterGeneration;
    assert(PosterLocation(RI_REMAINS_ODOLWA) == "in Odolwa's Lair");
#endif
    std::cout << "PASS Clock Town posters: native/collected, real starts, missing locations and full message cycles"
#ifdef COMBO_BUILD
                 ", cross-world grants, explicit shared masks, traps and seed reload"
#endif
              << "\n";
}
int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string test = argv[1];
    if (test == "sensor") Sensor();
    else if (test == "remains") Remains();
    else if (test == "forms") Forms();
    else if (test == "selectors") Selectors();
    else if (test == "picker") Picker();
    else if (test == "posters") Posters();
    else assert(false);
}
