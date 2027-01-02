#!/usr/bin/env python3
"""Check the native hooks, cost parity and production geometry/command writer."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def source(name):
    return (ROOT / name).read_text()


def costs(text, table):
    body = re.search(r"\b" + table + r"\[\]\s*=\s*\{(.*?)\};", text, re.S)[1]
    body = re.sub(r"//[^\n]*", "", body)
    return [int(value) for value in re.findall(r"\d+", body)]


def main():
    policy = source("combo/hud/MagicMeterNotches.h")
    basic, standard, heavy = [
        int(re.search(r"\bMAGIC_METER_COST_" + name + r"\s*=\s*(\d+)", policy)[1])
        for name in ("BASIC", "STANDARD", "HEAVY")
    ]
    ootplayer = source("soh/src/overlays/actors/ovl_player_actor/z_player.c")
    mmplayer = source("mm/src/overlays/actors/ovl_player_actor/z_player.c")
    mmspells = source("mm/mods/items/logic/item_oot_spells.c")
    expected = [standard, heavy, heavy, standard, heavy, standard]
    assert costs(ootplayer, "sMagicSpellCosts") == expected
    assert costs(mmspells, "sOotMagicSpellCosts") == expected
    assert costs(ootplayer, "sMagicArrowCosts") == [basic, basic, basic * 2, basic, basic, basic]
    assert costs(mmplayer, "sMagicArrowCosts")[:3] == [basic, basic, basic * 2]
    for game in ("soh", "mm"):
        cape = source(f"{game}/mods/extended_equipment.h")
        assert re.search(r"#define MAGIC_REQ\(cost\).*?\(\(cost\) / 2\)", cape)
        meter = source(f"{game}/src/code/z_parameter.c")
        hook = meter.split("MagicMeterNotches_Draw(&OVERLAY_DISP,", 1)[1].split(");", 1)[0]
        assert all(f"MAGIC_REQ(MAGIC_METER_COST_{name})" in hook for name in ("BASIC", "STANDARD", "HEAVY"))
        assert "capacity, barWidth" in hook and "interfaceCtx->magicAlpha" in hook
        if game == "soh":
            assert "rMagicFillX, magicBarY + 3" in hook
            assert re.search(r"&&\s*!Flags_GetRandomizerInf\(RAND_INF_HAS_INFINITE_MAGIC_METER\)", meter)
            assert 'CVarGetInteger(CVAR_COSMETIC("HUD.MagicBar.PosType"), 0) != HIDDEN' in meter
        else:
            assert "HudEditor_ModifyDrawValues(&notchX" in meter
            assert "const bool visible = !HudEditor_IsActiveElementHidden();" in meter
            assert re.search(r"!CHECK_WEEKEVENTREG\(WEEKEVENTREG_DRANK_CHATEAU_ROMANI\) &&\s*!RandoCapacity_InfiniteMagic\(\)", meter)
    for filename, constant in (
        ("hydromancer/HydromancerActions.h", "HYDRO_ENTRY_COST"),
        ("luminary/LuminaryActions.h", "LUMINARY_ENTRY_COST"),
        ("soulweaver/SoulweaverActions.h", "SOUL_ENTRY_COST"),
        ("zephyr/ZephyrActions.h", "ZEPHYR_ENTRY_COST"),
        ("nightstalker/NightstalkerActions.h", "NIGHTSTALKER_ENTRY_COST"),
        ("pyreborn/PyrebornActions.h", "PYREBORN_ENTRY_COST"),
    ):
        actions = source("combo/gameplay/" + filename)
        assert int(re.search(r"\b" + constant + r"\s*(?:=\s*)?(\d+)", actions)[1]) == basic
    for menu in ("soh/soh/SohGui/SohMenuEnhancements.cpp", "mm/2s2h/BenGui/BenMenu.cpp"):
        text = source(menu)
        assert 'AddWidget(path, "Magic Gauge Notches", WIDGET_CVAR_CHECKBOX)' in text
        assert ".CVar(MAGIC_METER_NOTCHES_CVAR)" in text

    # The MM native shadow is the reference: not a baked texture, and not an
    # extra shadow pass in MM. The OoT renderer uses the same silhouette,
    # position and alpha on all three pieces without moving the fill ruler.
    mm_meter = source("mm/src/code/z_parameter.c")
    shadow_native = mm_meter.split("Gfx* Gfx_DrawTexRectIA8_DropShadow(", 1)[1].split("return gfx;")[0]
    assert "if (a > 100)" in shadow_native and "dropShadowAlpha = 100" in shadow_native
    assert "(rectLeft + 2) * 4" in mm_meter and "(rectTop + 2) * 4" in mm_meter
    oot = source("soh/src/code/z_parameter.c")
    oot_meter = oot.split("void Interface_DrawMagicBar(", 1)[1].split("void GerudoMhr_DrawRageMeter(", 1)[0]
    assert oot_meter.count("MagicMeterFrameShadow_DrawPiece(&OVERLAY_DISP,") == 3
    assert "rMagicFillX, magicBarY + 3, 7" in oot_meter

    with tempfile.TemporaryDirectory(prefix="magic-meter-notches-") as tmp:
        cmd = shlex.split(os.environ.get("CC", "cc"))
        flags = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic", "-fsanitize=address,undefined",
                 "-fno-sanitize-recover=all", "-fno-pie", "-no-pie", "-I."]
        for test in ("notch_test", "frame_shadow_test"):
            output = Path(tmp) / test
            subprocess.run([*cmd, *flags, f"tests/magic_meter_notches/{test}.c", "-o", str(output)],
                           cwd=ROOT, check=True)
            subprocess.run([str(output)], check=True)
    print("Native spell/arrow/form prices and host hooks match the notch ruler.")


if __name__ == "__main__":
    main()
