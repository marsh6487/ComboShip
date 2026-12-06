#!/usr/bin/env python3
"""Exercise Anju's native tear callbacks and motion routing in both MM build modes."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[2]
INCLUDES = (".", "combo", "mm", "mm/2s2h", "mm/include", "mm/include/PR", "mm/src", "mm/assets", "libultraship/include")
FIXTURE = "tests/anju_rig/actor_tear_test.c"
SOURCES = (
    FIXTURE,
    "mm/src/code/sys_matrix.c",
    "mm/src/code/z_skin_matrix.c",
    "mm/src/code/z_effect_soft_sprite_old_init.c",
)


def build(command):
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
    if result.returncode:
        sys.stderr.write(result.stdout + result.stderr)
        result.check_returncode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true", help="Enable AddressSanitizer and UndefinedBehaviorSanitizer")
    args = parser.parse_args()
    compiler = os.environ.get("CC", "cc")
    flags = [
        "-std=gnu2x", "-O1", "-g", "-ffunction-sections", "-fdata-sections",
        "-DF3DEX_GBI_2", "-DGBI_FLOAT_MTX=1", "-DGBI_S32_VTX=1", "-DLOG_LEVEL_GAME_PRINTS=0",
        # Native asset handles are string paths passed through matrix/display-list pointer declarations.
        "-Wno-incompatible-pointer-types", "-Wno-int-conversion", "-Wno-discarded-qualifiers",
        *[f"-I{path}" for path in INCLUDES],
    ]
    environment = os.environ.copy()
    sanitize_flags = []
    fixture_flags = []
    link_flags = ["-Wl,--gc-sections"]
    if args.sanitize:
        sanitize_flags = [
            "-fsanitize=address,undefined,bounds,float-cast-overflow", "-fno-sanitize-recover=all",
            "-fno-omit-frame-pointer", "-fno-pie",
        ]
        link_flags.append("-no-pie")
        version = subprocess.check_output([compiler, "--version"], text=True)
        # Retain stack and heap checks without making the unused actor registry root the whole overlay.
        fixture_flags = ["-mllvm", "-asan-globals=0"] if "clang" in version.lower() else ["--param=asan-globals=0"]
        # LeakSanitizer cannot attach in traced executors. Keep address and undefined-behavior checks enabled.
        environment["ASAN_OPTIONS"] = environment.get("ASAN_OPTIONS", "") + ":detect_leaks=0"

    with TemporaryDirectory(prefix="anju-rig-tests-") as work:
        for mode, definitions in (("standalone", []), ("combo", ["-DCOMBO_BUILD"])):
            print(f"Anju actor in {mode} MM", flush=True)
            binary = Path(work) / mode
            objects = []
            for source in SOURCES:
                obj = binary.with_name(f"{mode}-{Path(source).stem}.o")
                extra = fixture_flags if source == FIXTURE else []
                build([compiler, *flags, *definitions, *sanitize_flags, *extra, "-c", source, "-o", str(obj)])
                objects.append(str(obj))
            build([compiler, *sanitize_flags, *link_flags, *objects, "-lm", "-o", str(binary)])
            subprocess.run([str(binary)], cwd=ROOT, env=environment, check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
