#!/usr/bin/env python3
"""Run the native MM clock actor across the resident DLL's ComboShip restart."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
INCLUDES = ("mm", "mm/2s2h", "mm/include", "mm/include/PR", "mm/src", "mm/assets",
            "libultraship/include", "combo")
SOURCES = ("mm/src/code/graph.c", "mm/src/code/z_sram_NES.c",
           "mm/src/overlays/actors/ovl_En_Test4/z_en_test4.c",
           "tests/lost_woods_entrance/mm_clock_resume_test.c")

with tempfile.TemporaryDirectory(prefix="mm-clock-resume-") as directory:
    binary = Path(directory) / "mm-clock-resume"
    subprocess.run([
        os.environ.get("CC", "cc"), "-std=gnu17", "-w", "-Wno-int-conversion",
        "-Wno-incompatible-pointer-types", "-DF3DEX_GBI_2", "-DCOMBO_BUILD", "-DMM_BUILD_DLL",
        "-DNON_EQUIVALENT", "-DNON_MATCHING", "-DLOG_LEVEL_GAME_PRINTS=0",
        "-DCONTROLLERBUTTONS_T=uint32_t", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
        *[f"-I{ROOT / path}" for path in INCLUDES], *[str(ROOT / path) for path in SOURCES],
        "-o", str(binary)
    ], check=True)
    subprocess.run([str(binary)], check=True)
