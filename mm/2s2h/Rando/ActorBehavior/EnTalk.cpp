#include <nlohmann/json_fwd.hpp>
#include "ActorBehavior.h"
#include "2s2h/CustomMessage/CustomMessage.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include <algorithm>
#include <string_view>

#ifdef COMBO_BUILD
#include "2s2h/FleetShipCombo/FleetComboItems.h"
#include "2s2h/FleetShipCombo/FleetComboItemsGlue.h"
#include "Rando/MiscBehavior/MiscBehavior.h"
#include "rando/CrossForeign.h"
extern "C" void (*gMMComboHintReveal)(int fileNum, int kind, int poolIndex, const char* key, const char* text);
#endif

extern "C" {
#include "variables.h"
}

namespace {
constexpr const char* kUnknownPosterLocation = "in an Unknown Location";
constexpr const char* kPosterPocket = "in %gLink's pocket%y";

void AddPosterLocation(std::vector<std::string>& locations, const std::string& name) {
    if (!name.empty() && name != kUnknownPosterLocation &&
        std::find(locations.begin(), locations.end(), name) == locations.end()) {
        locations.push_back(name);
    }
}

std::string NativePosterLocation(RandoCheckId check) {
    if (check == RC_STARTING_ITEM_DEKU_MASK || check == RC_STARTING_ITEM_SONG_OF_HEALING)
        return kPosterPocket;
    const auto area = Rando::StaticData::GetLocationNameForHint(check, false);
    return area == kUnknownPosterLocation ? Rando::StaticData::GetLocationNameForHint(check, true) : area;
}

#ifdef COMBO_BUILD
struct PosterSeed {
    nlohmann::json placements[2];
    std::unordered_map<std::string, ComboRando::ForeignItem> foreign[2];
    ComboRando::MmHints hints;
    uint32_t sharedMask = 0;
    bool complete = false;
};

const PosterSeed& ActivePosterSeed() {
    static uint64_t generation = static_cast<uint64_t>(-1);
    static int slot = -1;
    static PosterSeed cached;
    const int activeSlot = gSaveContext.fileNum;
    const uint64_t activeGeneration = Rando::MiscBehavior::ComboRandoGen();
    if (generation != activeGeneration || slot != activeSlot) {
        generation = activeGeneration;
        slot = activeSlot;
        cached = {};
        try {
            const auto seed = nlohmann::json::parse(ComboRando::g_comboForeignJson, nullptr, false);
            if (seed.is_object()) {
                for (const auto game : { ComboRando::GAME_OOT, ComboRando::GAME_MM }) {
                    cached.placements[game] = ComboRando::ApplyPayloadFromConsolidated(seed, game);
                    cached.foreign[game] = ComboRando::LoadForeignForGame(activeSlot, game);
                }
                cached.hints = ComboRando::LoadHintsMM(activeSlot);
                cached.sharedMask = ComboRando::SharedMaskFromKeys(seed.value("sharedItems", nlohmann::json::array()));
                cached.complete = seed.contains("oot") && seed.contains("mm") && seed["oot"].contains("placements") &&
                                  seed["mm"].contains("placements");
            }
        } catch (const nlohmann::json::exception&) { cached = {}; }
    }
    return cached;
}

bool PosterNameMatches(std::string_view name, std::string_view expected, ComboRando::GameId owner) {
    return !expected.empty() && (name == expected || (name.starts_with(expected) &&
                                                      name.substr(expected.size()) == ComboRando::GameSuffix(owner)));
}

bool HasPosterItem(std::string_view name, ComboRando::GameId owner, RandoItemId item, uint32_t sharedMask) {
    if (owner == ComboRando::GAME_MM) {
        return PosterNameMatches(name, Rando::StaticData::GetItemDisplayName(item), owner) ||
               PosterNameMatches(name, Rando::StaticData::Items.at(item).spoilerName, owner);
    }
    // Combined fill can keep the OoT copy of a cross-game item and remove
    // the duplicate from MM's pool. Match the grant identity, not the label.
    const int peer = FcCombo_ItemForNative(item);
    if (peer >= 0 && PosterNameMatches(name, gFcComboItems[peer].ootName, owner))
        return true;
    const auto family = item == RI_MASK_GORON  ? ComboRando::SF_GORON_MASK
                        : item == RI_MASK_ZORA ? ComboRando::SF_ZORA_MASK
                                               : ComboRando::SF_COUNT;
    return family != ComboRando::SF_COUNT && (sharedMask & (1u << family)) &&
           PosterNameMatches(name, ComboRando::SharedFamilyByIndex(family).ootName, owner);
}

bool AddComboPosterLocations(RandoItemId item, std::vector<std::string>& locations) {
    if (!Combo_IsCombinedGame() || gSaveContext.fileNum == 0xFF)
        return false;
    const auto& seed = ActivePosterSeed();
    for (const auto game : { ComboRando::GAME_OOT, ComboRando::GAME_MM }) {
        for (const auto& [check, placed] : seed.placements[game].items()) {
            if (check.empty() || !placed.is_string())
                continue;
            const auto imported = seed.foreign[game].find(check);
            const bool foreign = imported != seed.foreign[game].end();
            const auto owner = foreign ? imported->second.itemGame : game;
            const auto& name = foreign ? imported->second.itemName : placed.get_ref<const std::string&>();
            if ((foreign && imported->second.trap) || !HasPosterItem(name, owner, item, seed.sharedMask))
                continue;
            if (game == ComboRando::GAME_MM) {
                auto local = Rando::StaticData::GetCheckIdFromDisplayName(check.c_str());
                if (local == RC_UNKNOWN)
                    local = Rando::StaticData::GetCheckIdFromName(check.c_str());
                AddPosterLocation(locations, local == RC_UNKNOWN ? "at " + check : NativePosterLocation(local));
            } else if (check == "Link's Pocket") {
                AddPosterLocation(locations, kPosterPocket);
            } else {
                const auto area = seed.hints.itemLocations.find(name);
                if (owner == ComboRando::GAME_MM && area != seed.hints.itemLocations.end() && !area->second.empty()) {
                    AddPosterLocation(locations, area->second);
                    if (gMMComboHintReveal)
                        gMMComboHintReveal(gSaveContext.fileNum, 2, -1, name.c_str(), area->second.c_str());
                } else {
                    AddPosterLocation(locations, "at " + check + " (OOT)");
                }
            }
        }
    }
    return seed.complete || !locations.empty();
}
#endif

std::string PosterLocation(RandoItemId item) {
    const auto starting = Rando::GetStartingItemsFromSave(gSaveContext.save.shipSaveInfo.rando);
    if (std::find(starting.begin(), starting.end(), item) != starting.end())
        return kPosterPocket;

    std::vector<std::string> locations;
    bool useNative = true;
#ifdef COMBO_BUILD
    useNative = !AddComboPosterLocations(item, locations);
#endif
    if (useNative) {
        for (const auto& [check, definition] : Rando::StaticData::Checks) {
            const auto& saved = RANDO_SAVE_CHECKS[check];
            if (check != RC_UNKNOWN && saved.randoItemId == item && !saved.skipped)
                AddPosterLocation(locations, NativePosterLocation(check));
        }
        if (locations.empty())
            AddPosterLocation(locations, Rando::GetHintLocationText(item, RC_UNKNOWN, false));
    }
    std::string text;
    for (const auto& location : locations) {
        if (!text.empty())
            text += " %w&%y\n";
        text += location;
    }
    return text.empty() ? kUnknownPosterLocation : text;
}
} // namespace

void ApplyRemainsHint(u16* textId, bool* loadFromMessageTable) {
    static int remainsHintIndex = 0;

    if (remainsHintIndex > 4) {
        remainsHintIndex = 0;
    }

    u8 icon = 0xFE;
    std::string msg;
    RandoItemId randoItemId = RI_NONE;

    if (remainsHintIndex == 0) {
        msg = "        Witcher Wanted:\n"
              "These monsters are tormenting the "
              "local townfolk, will pay good money "
              "for their remains.";
    } else {
        msg = "         %g{{boss}}%w:\n"
              "Remains are %y{{location}}%w.";

        switch (remainsHintIndex) {
            case 1:
                CustomMessage::Replace(&msg, "{{boss}}", " Odolwa");
                randoItemId = RI_REMAINS_ODOLWA;
                break;
            case 2:
                CustomMessage::Replace(&msg, "{{boss}}", "  Goht");
                randoItemId = RI_REMAINS_GOHT;
                break;
            case 3:
                CustomMessage::Replace(&msg, "{{boss}}", "  Gyorg");
                randoItemId = RI_REMAINS_GYORG;
                break;
            case 4:
                CustomMessage::Replace(&msg, "{{boss}}", "Twinmold");
                randoItemId = RI_REMAINS_TWINMOLD;
                break;
        }

        icon = Rando::StaticData::GetIconForZMessage(randoItemId);
        CustomMessage::Replace(&msg, "{{location}}", PosterLocation(randoItemId));
    }

    CustomMessage::Entry entry = {
        .icon = icon,
        .nextMessageID = remainsHintIndex >= 4 ? (u16)0xFFFF : (u16)0x1C06,
        .msg = msg,
    };

    CustomMessage::LoadCustomMessageIntoFont(entry);
    *loadFromMessageTable = false;
    remainsHintIndex++;
}

void ApplyTransformationHints(u16* textId, bool* loadFromMessageTable) {
    static int transformHintIndex = 0;

    if (transformHintIndex > 3) {
        transformHintIndex = 0;
    }

    u8 icon = 0xFE;
    std::string msg;
    RandoItemId randoItemId = RI_NONE;

    if (transformHintIndex == 0) {
        msg = "   %yDeparted Soul Alert%w!\n"
              "The souls of the departed lay restless, "
              "find and heal them!";
    } else {
        msg = "%g{{mask}}%w:\n"
              "%y{{locations}}%w.";

        switch (transformHintIndex) {
            case 1:
                CustomMessage::Replace(&msg, "{{mask}}", " Butler's Son");
                randoItemId = RI_MASK_DEKU;
                break;
            case 2:
                CustomMessage::Replace(&msg, "{{mask}}", "  Darmani");
                randoItemId = RI_MASK_GORON;
                break;
            case 3:
                CustomMessage::Replace(&msg, "{{mask}}", "  Mikau");
                randoItemId = RI_MASK_ZORA;
                break;
            default:
                break;
        }

        icon = Rando::StaticData::GetIconForZMessage(randoItemId);
        CustomMessage::Replace(&msg, "{{locations}}", PosterLocation(randoItemId));
    }

    CustomMessage::Entry entry = {
        .icon = icon,
        .nextMessageID = transformHintIndex >= 3 ? (u16)0xFFFF : (u16)0x1C18,
        .msg = msg,
    };

    CustomMessage::LoadCustomMessageIntoFont(entry);
    *loadFromMessageTable = false;
    transformHintIndex++;
}

void Rando::ActorBehavior::InitEnTalkBehavior() {
    // "Recruiting Soldiers..." Posters around Clock Town
    COND_ID_HOOK(OnOpenText, 0x1C06, IS_RANDO && RANDO_SAVE_OPTIONS[RO_HINTS_BOSS_REMAINS], ApplyRemainsHint);

    COND_ID_HOOK(OnOpenText, 0x1C18, IS_RANDO && RANDO_SAVE_OPTIONS[RO_HINTS_TRANSFORMATIONS],
                 ApplyTransformationHints);
}
