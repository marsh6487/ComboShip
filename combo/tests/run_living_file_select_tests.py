#!/usr/bin/env python3
"""Deterministic living-menu state, native mount, and thumbnail cache checks."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TESTS = ROOT / "combo/tests"

with tempfile.TemporaryDirectory(prefix="living-menu-tests-") as directory:
    temp = Path(directory)
    for test in ("living_file_select_player_state_test", "living_file_select_scene_test"):
        executable = temp / test
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-I" + str(ROOT), str(TESTS / (test + ".c")), "-o", str(executable)], check=True)
        subprocess.run([str(executable)], check=True)
        print("PASS", test, flush=True)
    subprocess.run([os.environ.get("PYTHON", "python3"), "-B",
                    str(TESTS / "living_file_select_mount_test.py")], check=True)
    subprocess.run([os.environ.get("PYTHON", "python3"), "-B",
                    str(TESTS / "living_file_select_opt_in_test.py")], check=True)
    executable = temp / "thumbnail-cache"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-Wall", "-Wextra", "-Werror",
                    str(TESTS / "living_file_select_thumbnail_test.cpp"), "-o", str(executable)], check=True)
    subprocess.run([str(executable), str(temp / "cache")], check=True)
    print("PASS thumbnail cache", flush=True)
    subprocess.run([os.environ.get("PYTHON", "python3"), "-B",
                    str(TESTS / "run_living_file_select_icon_tests.py")], check=True)
