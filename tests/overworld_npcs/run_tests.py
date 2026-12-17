#!/usr/bin/env python3
"""Compile and exercise the two native OoT overworld NPCs in both hosts."""

import argparse
import os
from pathlib import Path
from runpy import run_path
import shlex
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[2]
FIXTURES = Path(__file__).resolve().parent
VIEWER = ROOT / "soh/src/overlays/actors/ovl_En_Viewer"
GAMEPLAY = ROOT / "soh/soh/Enhancements/Gameplay"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true")
    args = parser.parse_args()
    native_flags = run_path(str(ROOT / "tests/nei_item_stow/run_ballchain_tests.py"))["flags"]()
    common = [flag for flag in native_flags if not flag.startswith("-std=") and flag != "-Wno-incompatible-pointer-types"]
    common += ["-DCONTROLLERBUTTONS_T=uint32_t", "-DGBI_FLOAT_MTX", "-DGBI_S32_VTX",
               "-Icombo", "-Icombo/menu", "-I."]
    cc = shlex.split(os.environ.get("CC", "cc"))
    cxx = shlex.split(os.environ.get("CXX", "c++"))
    env = dict(os.environ)
    env.setdefault("ASAN_OPTIONS", "detect_leaks=0")
    sanitize_flags = ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if args.sanitize else []
    fixture_sources = (
        ("kakariko_purah", [
            ROOT / "soh/src/code/z_collision_check.c",
            ROOT / "soh/src/code/sys_math3d.c",
            ROOT / "soh/src/code/z_lib.c",
        ]),
        ("waterfall_irene", [
            ROOT / "soh/src/code/sys_matrix.c",
            ROOT / "soh/src/code/z_skin_matrix.c",
            ROOT / "soh/src/code/z_lights.c",
        ]),
    )

    def run(command):
        subprocess.run(command, cwd=ROOT, env=env, check=True)

    with TemporaryDirectory(prefix="overworld-npc-tests-") as directory:
        for host, build_flags in (("soh", []), ("combo", ["-DCOMBO_BUILD"])):
            c_flags = [
                "-std=gnu2x", *common, *build_flags, "-Werror=implicit-function-declaration",
                "-Wno-incompatible-pointer-types", "-Wno-int-conversion", "-Wno-discarded-qualifiers",
                "-Wno-discarded-array-qualifiers",
            ]
            run([*cxx, "-std=c++20", *common, *build_flags, "-fsyntax-only", GAMEPLAY / "OverworldResearchers.cpp"])
            run([*cc, *c_flags, "-fsyntax-only", *(VIEWER / unit for unit in
                                                  ("z_en_viewer.c", "kakariko_purah.c", "waterfall_irene.c"))])
            for name, extra_sources in fixture_sources:
                binary = Path(directory) / f"{host}-{name}"
                run([*cc, *c_flags, *sanitize_flags, "-O0", "-ffunction-sections", "-fdata-sections",
                     "-fno-pie", "-no-pie", FIXTURES / f"{name}_fixture.c", *extra_sources, "-Wl,--gc-sections",
                     "-lm", "-o", binary])
                run([binary])
            print(f"PASS native {host} overworld NPC headers and fixtures", flush=True)


if __name__ == "__main__":
    main()
