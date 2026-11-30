#!/usr/bin/env python3
"""Run the transformation mesh fixture with both native vertex layouts."""
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
SOURCE = Path(__file__).with_name("interpolation_test.cpp")

with tempfile.TemporaryDirectory(prefix="crossover-mesh-") as directory:
    executable = Path(directory) / "interpolation_test"
    for layout in ("s16", "s32"):
        defines = ["-DGBI_S32_VTX=1"] if layout == "s32" else []
        print(f"Testing {layout} vertices", flush=True)
        subprocess.run(
            [
                os.environ.get("CXX", "c++"), "-std=c++20", "-DF3DEX_GBI_2", *defines,
                "-I" + str(ROOT), "-I" + str(ROOT / "libultraship/include"),
                "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                "-fno-pie", "-no-pie", str(SOURCE), "-o", str(executable),
            ],
            check=True,
        )
        subprocess.run(
            [str(executable)], env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"}, check=True,
        )
