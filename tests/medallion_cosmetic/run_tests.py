#!/usr/bin/env python3
"""Cosmetic policy, actual helper/macro fixtures, and host call-site checks.

The fixtures exercise native shared code without the renderer or a live save
session. Actual save JSON round trips and the native game TUs have separate
coverage; this is not a full in-game test.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
here = Path(__file__).resolve().parent


def body(source, signature):
    start = source.index(signature)
    start = source.index("{", start)
    depth = 0
    for pos in range(start, len(source)):
        if source[pos] == "{":
            depth += 1
        elif source[pos] == "}":
            depth -= 1
            if depth == 0:
                return source[start:pos + 1]
    raise AssertionError(f"Unclosed function: {signature}")


with tempfile.TemporaryDirectory() as td:
    for fixture in ("test_appearance", "test_host_helper", "test_draw"):
        binary = Path(td) / fixture
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-pedantic", "-fsanitize=undefined", "-fno-sanitize-recover=all",
                        "-I" + str(root), str(here / (fixture + ".c")), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
    # Compile the actual shared chooser for both native host branches.
    for host in ("oot", "mm"):
        binary = Path(td) / ("form_choice_" + host)
        host_flags = ["-DHYDRO_HOST_MM"] if host == "mm" else []
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *host_flags,
                        "-fsanitize=undefined", "-fno-sanitize-recover=all", "-I" + str(root),
                        str(root / "tests/form_choice/test_choice.cpp"), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)

gbi = (root / "libultraship/include/libultraship/libultra/gbi.h").read_text()
assert re.search(r"#define\s+MEDALLION_EYES_OPA\s+0x100\b", gbi)
assert re.search(r"#define\s+MEDALLION_EYES_XLU\s+0x200\b", gbi)

helper_include = '#include "combo/gameplay/medallion/MedallionCosmeticPlayer.inc"'
helper = (root / "combo/gameplay/medallion/MedallionCosmeticPlayer.inc").read_text()
resolver = body(helper, "static int MedallionCosmeticAppearance(")
assert "p != GET_PLAYER(play)" in resolver and "!HydroHuman(p)" in resolver
assert "gSaveContext.gameMode != GAMEMODE_NORMAL" in resolver
assert "gSaveContext.fileNum" in resolver
# No dependency on game feature flags or spell lifecycle entry/update functions.
for illegal in ("CVarGet", "HydroEnabled(", "SW97_MEDALLIONS_ENABLED", "ItemMagic_", "UseItem(",
                "BeginInput(", "EndInput(", "WalksOnWater(", "CollisionCheck_", "Actor_Spawn("):
    assert illegal not in helper, illegal
assert not re.search(r"Nei_Save\(\)->medallion(?:Appearance|CosmeticFlags)\s*=(?!=)", helper)
hydro = (root / "combo/gameplay/hydromancer/HydromancerPlayer.inc").read_text()
ripple = body(hydro, "static void HydroFootstep(")
assert "!Hydromancer_IsActive(p)" in ripple, "Cosmetic sound must not spawn gameplay ripples"

names = (("WATER", "HydroOwned", "Hydromancer_IsActive", "hydromancer", "WATER"),
         ("LIGHT", "LuminaryOwned", "LuminaryActive", "luminary", "LIGHT"),
         ("SPIRIT", "SoulweaverOwned", "SoulweaverActive", "soulweaver", "SPIRIT"),
         ("WIND", "ZephyrOwned", "ZephyrActive", "zephyr", "FOREST"),
         ("SHADOW", "NightstalkerOwned", "NightstalkerActive", "nightstalker", "SHADOW"),
         ("FIRE", "PyrebornOwned", "PyrebornActive", "pyreborn", "FIRE"))
for appearance, owned_fn, active_fn, form, item in names:
    assert "case MEDALLION_APPEARANCE_" + appearance in resolver
    assert "if (" + owned_fn + "())" in resolver
    assert active_fn + "(p)" in resolver
    gameplay_src = next((root / "combo/gameplay" / form).glob("*Player.inc")).read_text()
    # The old nonmatching-item teardown should run only for deliberate button input.
    assert re.search(r"if\s*\(sMedallionExplicitItemUse && item != ITEM_NONE &&\s*" + re.escape(active_fn) +
                     r"\(p\)\)", gameplay_src)
    ownership = body(gameplay_src, "static int " + owned_fn + "(void)")
    assert "CHECK_QUEST_ITEM(QUEST_MEDALLION_" + item in ownership
    assert "OOT_QUEST_MEDALLION_" + item in ownership
    assert "ootQuestItems" in ownership

hooks = {
    "soh": (("Player_PlayFloorSfx", "WALK"), ("Player_PlaySteppingSfx", "WALK"),
            ("Player_PlayJumpingSfx", "JUMP"), ("Player_PlayLandingSfx", "LAND")),
    "mm": (("Player_AnimSfx_PlayFloor", "WALK"), ("Player_AnimSfx_PlayFloorWalk", "WALK"),
           ("Player_AnimSfx_PlayFloorJump", "JUMP"), ("Player_AnimSfx_PlayFloorLand", "LAND")),
}
for host in ("soh", "mm"):
    native = (root / host / "src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    assert native.count(helper_include) == 1
    assert native.index(helper_include) > native.index('#include "combo/gameplay/pyreborn/PyrebornPlayer.inc"')
    draw = body(native, "void Player_DrawGameplay(PlayState* play, Player* this,")
    assert "localBody ? MedallionCosmeticAppearance(play, this)" in draw
    assert "MedallionAppearance_Material(cosmeticAppearance)" in draw
    assert "Nei_Save()->medallionCosmeticFlags" in draw
    for material in ("pyrebornBody", "nightstalkerBody", "zephyrBody", "soulweaverBody", "luminaryBody", "waterPreview"):
        assert draw.index("if (" + material + ")") < draw.index("else if (cosmeticMode)")
    assert draw.count("MedallionCosmetic_Push(") == draw.count("MedallionCosmetic_Pop(") == 1
    assert draw.index("MedallionCosmetic_Push(") < draw.index("Player_DrawImpl(") < draw.index("MedallionCosmetic_Pop(")
    assert draw.index("MedallionCosmetic_Pop(") < draw.index("HydroDraw(")
    assert "!cosmeticMode" in re.search(r"const s32 waterPreview\s*=\s*([^;]+);", draw)[1]
    assert "!cosmeticMode" in re.search(r"const s32 shadowPlayer\s*=\s*([^;]+);", draw)[1]
    # Cosmetic sound hooks are limited to these native routes: never a water
    # movement, action, animation-control or item-use call site.
    assert native.count("MedallionCosmeticWaterSteps(this)") == len(hooks[host])
    for route, cue in hooks[host]:
        route_src = body(native, "void " + route + "(Player* this")
        assert "Hydromancer_IsActive(this) || MedallionCosmeticWaterSteps(this)" in route_src
        assert "NA_SE_PL_" + cue + "_WATER0" in route_src
    assert native.count("MedallionCosmeticAppearance(play, this)") == 1
    boots = (root / host / "mods/equipment/behaviors/equip_roc_boots.c").read_text()
    assert "Hydromancer_WalksOnWater(p)" in boots
    assert "MedallionAppearance_UsesWaterWalking(MedallionCosmeticAppearance(gPlayState, p))" in hydro
    assert "PLAYER_STATE1_DEAD" in body(hydro, "u8 Hydromancer_WalksOnWater(")
    assert native.count("sMedallionExplicitItemUse = 1;") == 1
    assert native.count("sMedallionExplicitItemUse = 0;") == 1
    assert re.search(r"sMedallionExplicitItemUse = 1;\s+if \(!FormChoice_Request\(play, this, item\)\) \{\s+"
                     r"Player_UseItem\(play, this, item\);\s+\}\s+sMedallionExplicitItemUse = 0;", native)
    assert "sMedallionExplicitItemUse" not in body(native, "void Player_FinishItemChange(")
    quest_file = root / (("soh/src/overlays/misc/ovl_kaleido_scope/z_kaleido_collect.c") if host == "soh" else
                         "mm/src/overlays/kaleido_scope/ovl_kaleido_scope/z_kaleido_collect.c")
    quest = quest_file.read_text()
    assert "FormChoice_QueueQuest(" in quest and "input->press.button &= ~BTN_A;" in quest
    assert "NeiQuest_ClosePause(play);" in quest
    # Independent cosmetic fallback remains available without alternative forms enabled.
    assert re.search(r"FORM_CHOICE_QUEST_DISABLED\) \{\s+Nei_Save\(\)->medallionAppearance =\s+"
                     r"MedallionAppearance_ToggleQuestPoint\(", quest)
    assert "MedallionAppearance_FromQuestPoint(" in quest
    assert "MedallionCosmetic" not in boots
    menu = root / ("soh/soh/SohGui/SohMenuEnhancements.cpp" if host == "soh" else "mm/2s2h/BenGui/BenMenu.cpp")
    menu_src = menu.read_text()
    menu_start = menu_src.index('AddWidget(path, "Medallion Appearance"')
    menu_end = menu_src.index("MedallionAppearanceMenu::Draw(", menu_start)
    menu_scope = menu_src[menu_start:menu_end]
    assert "AlternativeSW97Spells" not in menu_scope and "SW97Medallions" not in menu_scope
    assert "ownershipMask" in menu_scope
    assert "medallionAppearance" in (root / host / "mods/nei_save.h").read_text()
    assert "medallionCosmeticFlags" in (root / host / "mods/nei_save.h").read_text()
    print(f"PASS {host}: scoped local body, native material priority, all four sound routes, graphics menu and save fields")

# Gerudo UI controls must use the native MM form settings, not obsolete OoT CVars.
mm_menu = (root / "mm/2s2h/BenGui/BenMenu.cpp").read_text()
assert mm_menu.count('.CVar("gForms.Gerudo")') == 2
assert mm_menu.count('.CVar("gForms.GerudoMoveset")') == 2
assert '.CVar("gMods.GerudoMaskTransform")' not in mm_menu
assert '.CVar("gMods.GerudoMoveset")' not in mm_menu
print("PASS MM Gerudo menu gates match the native form and chooser settings")
