#!/usr/bin/env python3
"""Build the real shared input policy and verify the native integration hooks."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as td:
    binary = Path(td) / "hydro_actions"
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-I" + str(root), str(Path(__file__).with_name("test_actions.c")),
                    "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
    for compiler, flags in (
        (os.environ.get("CC", "cc"), ["-std=c11"]),
        (os.environ.get("CXX", "c++"), ["-x", "c++", "-std=c++20", "-Wno-missing-field-initializers",
                                        "-DHYDRO_HOST_MM", "-DGBI_FLOAT_MTX", "-DGBI_S32_VTX"]),
    ):
        liquid = Path(td) / "liquid"
        subprocess.run([compiler, *flags, "-DF3DEX_GBI_2", "-Wall", "-Wextra", "-Werror",
                        "-I" + str(root), "-I" + str(root / "libultraship/include"),
                        str(Path(__file__).with_name("test_liquid.c")), "-lm", "-o", str(liquid)], check=True)
        subprocess.run([str(liquid)], check=True)
inc = (root / "combo/gameplay/hydromancer/HydromancerPlayer.inc").read_text()
assert inc.count("ItemMagic_Consume(") == 1
assert inc.count("ItemMagic_HasEnough(") == 1
assert inc.index("if (Hydromancer_IsActive(p))") < inc.index("ItemMagic_HasEnough(")
assert "CHECK_QUEST_ITEM(QUEST_MEDALLION_WATER)" in inc
assert "Nei_Save()->ootQuestItems & (1u << OOT_QUEST_MEDALLION_WATER)" in inc
assert "MagicIce_MeltIceShelters" in inc and "BgCheck_EntityLineTest1" in inc
assert "CollisionCheck_SetAT" in inc and "CollisionCheck_SetAC" in inc
for game in ("soh", "mm"):
    g = root / game
    p = (g / "src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    assert "if (HydroUseItem(play, this, item)) return;" in " ".join(p.split())
    assert "HydroBeginInput(play, this);" in p and "HydroEndInput(play, this);" in p
    assert "HydroBodyReady(this) || HydromancerPreview_Mode" in p
    for name in ("WALK", "LAND", "JUMP"):
        assert "NA_SE_PL_" + name + "_WATER0" in p
    assert "Hydromancer_WalksOnWater(p) || RocBoots_IsWorn()" in (g / "mods/equipment/behaviors/equip_roc_boots.c").read_text()
    menu = g / ("soh/SohGui/SohMenuNEI.cpp" if game == "soh" else "2s2h/BenGui/BenMenu.cpp")
    assert 'Alternative SW97 Spells' in menu.read_text()
print("PASS cross-host ownership, single entry debit, legacy compatibility, collision, input, shallow-water sound, water-walk and material hooks")

# Exercise exact native input predicates / filtering for both hosts and guards.
subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("test_native_input.py"))], check=True)

# Exercise shared native audio policy for all three early medallion forms.
subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("test_form_audio.py"))], check=True)
