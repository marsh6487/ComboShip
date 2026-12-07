#!/usr/bin/env python3
"""Exercise sword persistence at the real MM HUD and paired-world swap boundaries."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from run_tests import ROOT, block, read


def shared_equip_fragment(path):
    source = read(path)
    apply_shared = block(source, "void ApplyShared(")
    equipped = block(apply_shared, 'if (sh.contains("equippedSword"))')
    arrival = block(source, "void FleetSync_ApplyArrival(")
    assert 'ApplyShared(temp["shared"], transferSword);' in arrival
    assert 'temp["shared"]["cEquips"].is_array()' in arrival and 'temp["shared"].erase("cEquips");' in arrival
    return 'void ApplySword(const nlohmann::json& sh, bool arriving) {\n' + equipped + '}\n'


COMMON = r'''
#include <cassert>
#include <cstdint>
#include <nlohmann/json.hpp>
using u8 = uint8_t; using u16 = uint16_t;
static int clearedExtendedSword;
void ExtEquip_SetSlot(int, int) { ++clearedExtendedSword; }
constexpr int EQUIP_SLOT_B = 0, BTN_ENABLED = 0, BTN_DISABLED = 255;
const nlohmann::json greatFairySelection = { {"equippedSword", 3} };
'''

MM = COMMON + r'''
#include "mm/mods/items/helpers/sword_equip.h"
enum { PLAYER_FORM_HUMAN = 4, PLAYER_FORM_ZORA = 2 };
struct PlayState {};
static struct SaveContext {
    u8 buttonStatus[5]{};
    struct {
        struct { u8 items[64]{}; } inventory;
        struct { u8 buttonItems[4][4]{}; u16 equipment = 0; } equips;
        u8 playerForm = PLAYER_FORM_HUMAN;
    } save;
} gSaveContext;
#define MM_EQ gSaveContext.save.equips
#define MM_INV gSaveContext.save.inventory
#define GET_PLAYER_FORM gSaveContext.save.playerForm
#define CUR_FORM_EQUIP(btn) (MM_EQ.buttonItems[0][btn])
static bool NativeKokiriOwned() { return false; }
static int KokiriChainLevel() { return 0; }
static int iconLoads;
void Interface_LoadItemIconImpl(PlayState*, u8 button) { assert(button == EQUIP_SLOT_B); ++iconLoads; }
'''

MM_CHECKS = r'''
int main() {
    auto& sword = CUR_FORM_EQUIP(EQUIP_SLOT_B);
    auto& backup = gSaveContext.buttonStatus[EQUIP_SLOT_B];
    auto& owned = MM_INV.items[SLOT_SWORD_GREAT_FAIRY];
    const nlohmann::json kokiriSelection = { {"equippedSword", 1}, {"swordFlags", {{"kokiri", true}}} };
    PlayState play;
    MM_EQ.equipment = EQUIP_VALUE_SWORD_KOKIRI;
    for (int trip = 0; trip < 4; ++trip) {
        sword = ITEM_SWORD_GREAT_FAIRY;
        assert(GetEquippedSwordCanonical() == 3);
        sword = ITEM_SWORD_BGS;
        assert(GetEquippedSwordCanonical() == 3);

        sword = ITEM_SWORD_KOKIRI;
        assert(GetEquippedSwordCanonical() == 1);
        owned = ITEM_NONE;
        ApplySword(greatFairySelection, true);
        assert(sword == ITEM_SWORD_KOKIRI);
        owned = ITEM_SWORD_GREAT_FAIRY;
        ApplySword(greatFairySelection, false);
        assert(sword == ITEM_SWORD_KOKIRI);
        ApplySword(greatFairySelection, true);
        assert(sword == ITEM_SWORD_BGS && GetEquippedSwordCanonical() == 3);
        ApplySword(kokiriSelection, false);
        assert(sword == ITEM_SWORD_BGS);
        ApplySword(kokiriSelection, true);
        assert(sword == ITEM_SWORD_KOKIRI);
    }

    sword = ITEM_SWORD_KOKIRI;
    GET_PLAYER_FORM = PLAYER_FORM_ZORA;
    ApplySword(greatFairySelection, true);
    assert(sword == ITEM_SWORD_KOKIRI);
    GET_PLAYER_FORM = PLAYER_FORM_HUMAN;
    for (const auto temporary : { ITEM_NONE, ITEM_BOW, ITEM_BOMB, ITEM_BOMBCHU, ITEM_FISHING_ROD }) {
        sword = temporary;
        backup = ITEM_SWORD_BGS;
        ApplySword(greatFairySelection, true);
        assert(sword == temporary && backup == ITEM_SWORD_BGS);
        ApplySword(kokiriSelection, true);
        assert(sword == temporary && backup == ITEM_SWORD_BGS);
        assert(GetEquippedSwordCanonical() == 3);
        Interface_RestoreStashedLongsword(&play);
        assert(sword == ITEM_SWORD_BGS && backup == BTN_ENABLED);
    }
    assert(iconLoads == 5);

    sword = ITEM_NONE;
    backup = BTN_DISABLED;
    Interface_RestoreStashedLongsword(&play);
    assert(sword == ITEM_NONE && iconLoads == 5);
}
'''

OOT = COMMON + r'''
#include "soh/include/z64item.h"
static struct SaveContext {
    u8 buttonStatus[5]{};
    struct { u8 buttonItems[8]{}; u16 equipment = 0; } equips;
} gSaveContext;
static bool greatFairy = true, owned = true, ageAllowed = true;
constexpr int INFTABLE_SWORDLESS = 0;
static bool swordless = true;
static bool WeaponUpgrade_HasGreatFairy() { return greatFairy; }
#define CHECK_OWNED_EQUIP(type, index) owned
#define CHECK_AGE_REQ_EQUIP(type, value) ageAllowed
void Flags_UnsetInfTable(int) { swordless = false; }
'''

OOT_CHECKS = r'''
int main() {
    auto& sword = gSaveContext.equips.buttonItems[0];
    auto& equipment = gSaveContext.equips.equipment;
    const nlohmann::json kokiriSelection = { {"equippedSword", 1} };
    for (int trip = 0; trip < 4; ++trip) {
        sword = ITEM_SWORD_KOKIRI;
        equipment = EQUIP_VALUE_SWORD_KOKIRI;
        swordless = true;
        ApplySword(greatFairySelection, false);
        assert(sword == ITEM_SWORD_KOKIRI && equipment == EQUIP_VALUE_SWORD_KOKIRI && swordless);
        owned = false;
        ApplySword(greatFairySelection, true);
        assert(sword == ITEM_SWORD_KOKIRI && equipment == EQUIP_VALUE_SWORD_KOKIRI && swordless);
        owned = true;
        ageAllowed = false;
        ApplySword(greatFairySelection, true);
        assert(sword == ITEM_SWORD_KOKIRI && equipment == EQUIP_VALUE_SWORD_KOKIRI && swordless);
        ageAllowed = true;
        ApplySword(greatFairySelection, true);
        assert(sword == ITEM_SWORD_BGS && equipment == EQUIP_VALUE_SWORD_BIGGORON && !swordless);
        ApplySword(kokiriSelection, false);
        assert(sword == ITEM_SWORD_BGS && equipment == EQUIP_VALUE_SWORD_BIGGORON && !swordless);
    }

    equipment = EQUIP_VALUE_SWORD_KOKIRI;
    for (const auto temporary : { ITEM_NONE, ITEM_BOW, ITEM_SLINGSHOT, ITEM_BOMBCHU, ITEM_FISHING_POLE }) {
        sword = temporary;
        gSaveContext.buttonStatus[0] = ITEM_SWORD_BGS;
        ApplySword(greatFairySelection, true);
        assert(sword == temporary && equipment == EQUIP_VALUE_SWORD_KOKIRI);
        assert(gSaveContext.buttonStatus[0] == ITEM_SWORD_BGS);
    }
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json-include", type=Path, default=Path("/usr/include"))
    args = parser.parse_args()
    mm = MM + block(read("mm/2s2h/FleetShipCombo/FleetSync.cpp"), "int GetEquippedSwordCanonical(")
    mm += shared_equip_fragment("mm/2s2h/FleetShipCombo/FleetSync.cpp")
    mm += block(read("mm/src/code/z_parameter.c"), "static void Interface_RestoreStashedLongsword(") + MM_CHECKS
    oot = OOT + shared_equip_fragment("soh/soh/FleetShipCombo/FleetSync.cpp") + OOT_CHECKS
    with tempfile.TemporaryDirectory(prefix="gfs-persistence-") as directory:
        for name, fixture in (("MM", mm), ("OoT", oot)):
            source = Path(directory) / f"{name}.cpp"
            binary = Path(directory) / name
            source.write_text(fixture)
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Werror", "-fsanitize=address,undefined",
                            "-no-pie", "-I" + str(ROOT), "-I" + str(ROOT / "mm/include"),
                            "-I" + str(args.json_include), str(source), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True,
                           env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0", "UBSAN_OPTIONS": "halt_on_error=1"})
            print(f"PASS {name} repeated sword arrivals, ownership-only pulls and temporary B isolation")


if __name__ == "__main__":
    main()
