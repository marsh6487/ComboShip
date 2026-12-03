#!/usr/bin/env python3
"""Run the 2Ship available-check query against native saves and entrance routing."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LOGIC = ROOT / "mm/2s2h/Rando/Logic"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json-include", type=Path)
    parser.add_argument("--spdlog-include", type=Path)
    parser.add_argument("--fmt-include", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    args = parser.parse_args()

    with tempfile.TemporaryDirectory(prefix="mm-available-checks-") as temp:
        build = Path(temp)
        fixtures = build / "headless.h"
        fixtures.write_text('#include "tests/dungeon_rewards/headless.h"\n'
                            'extern "C" const char* Ship_GetSceneName(s16 scene);\n')
        traversal = build / "logic.cpp"
        # The fixture supplies a small graph while running the complete native walker.
        logic = (LOGIC / "Logic.cpp").read_text().split("// clang-format off", 1)[0]
        traversal.write_text(logic.replace('#include "2s2h/ShipInit.hpp"\n', "") + "\n}\n}\n")
        flags = ["-std=c++20", "-DCOMBO_BUILD", "-DF3DEX_GBI_2", "-DGBI_FLOAT_MTX", "-DGBI_S32_VTX",
                 "-DFMT_HEADER_ONLY", "-DCONTROLLERBUTTONS_T=uint32_t", "-ffunction-sections", "-fdata-sections",
                 "-include", str(fixtures), "-I", str(ROOT), "-I", str(LOGIC)]
        includes = [ROOT / part for part in ("mm", "mm/include", "mm/include/PR", "mm/2s2h", "mm/src", "mm/assets",
                                            "libultraship/include", "combo")]
        includes.extend(path for path in (args.json_include, args.spdlog_include, args.fmt_include) if path)
        for include in includes:
            flags.extend(("-isystem", str(include)))
        if args.sanitize:
            flags += ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                      "-fno-omit-frame-pointer", "-fno-pie", "-no-pie"]
        output = build / "test"
        subprocess.run([os.environ.get("CXX", "c++"), *flags, str(traversal), str(LOGIC / "TimeLogic.cpp"),
                        str(LOGIC / "AvailableChecks.cpp"), str(Path(__file__).with_name("mm_logic_test.cpp")),
                        "-Wl,--gc-sections", "-o", str(output)], check=True)
        subprocess.run([str(output)], check=True, env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})


if __name__ == "__main__":
    main()
