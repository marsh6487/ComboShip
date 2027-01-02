#!/usr/bin/env python3
"""Run the read-only icon and resume model against each native item-ID space."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TEST = ROOT / "combo/tests/living_file_select_icons_test.cpp"
COMMON = ("libultraship/include", "combo", "combo/menu", ".")
GAMES = {
    "OoT": ("soh/include", "soh/src", "soh/assets", "soh", "soh/mods"),
    "MM": ("mm", "mm/2s2h", "mm/include", "mm/include/PR", "mm/src", "mm/assets", "mm/mods"),
}
with tempfile.TemporaryDirectory(prefix="living-file-icons-") as temp:
    for game, includes in GAMES.items():
        executable = Path(temp) / game
        defines = ["-DF3DEX_GBI_2", "-DLOG_LEVEL_GAME_PRINTS=0"]
        if game == "MM":
            defines.append("-DTEST_MM")
        subprocess.run(
            [os.environ.get("CXX", "c++"), "-std=c++20", *defines,
             *["-I" + str(ROOT / include) for include in (*includes, *COMMON)],
             str(TEST), "-o", str(executable)],
            check=True,
        )
        subprocess.run([str(executable)], check=True)
        print("PASS", game, "living file select icons", flush=True)
