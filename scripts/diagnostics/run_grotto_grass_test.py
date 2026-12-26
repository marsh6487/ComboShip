#!/usr/bin/env python3
"""Compile shared production ground-cover grotto exclusions, including ASan/UBSan."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--sanitize", action="store_true")
args = parser.parse_args()
flags = ["-std=c++20", "-O1", "-g"]
if args.sanitize:
    flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
              "-fno-omit-frame-pointer", "-fno-pie", "-no-pie"]
with tempfile.TemporaryDirectory(prefix="grotto-grass-") as tmp:
    binary = str(Path(tmp) / "grotto-grass")
    subprocess.run([*shlex.split(os.environ.get("CXX", "c++")), *flags,
                    "-I" + str(root / "libultraship/include"),
                    str(root / "tests/seasonal_ground_cover/grotto_exclusion_test.cpp"),
                    "-o", binary], check=True)
    # LeakSanitizer requires ptrace, unavailable in restricted test runners.
    # Keep address/undefined instrumentation enabled.
    env = {**os.environ, "ASAN_OPTIONS": os.environ.get("ASAN_OPTIONS", "detect_leaks=0")}
    subprocess.run([binary], check=True, env=env)
