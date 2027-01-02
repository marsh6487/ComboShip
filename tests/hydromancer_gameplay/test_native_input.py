#!/usr/bin/env python3
"""Compile the native shared context and input functions verbatim for both hosts.
The fixtures model only state fields and button delivery, not game physics.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / "combo/gameplay/hydromancer/HydromancerPlayer.inc").read_text()

def definition(token):
    start = source.index(token)
    brace = source.index("{", start)
    depth = 0
    for i in range(brace, len(source)):
        if source[i] == "{":
            depth += 1
        elif source[i] == "}":
            depth -= 1
            if depth == 0:
                return source[start:i + 1]
    raise AssertionError(token)

# Supply each game's actual state-flag constants rather than reinventing the
# meaning of numeric MM flags or aliased PLAYER_STATE3_PAUSE_ACTION_FUNC.
with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    deps = tmp / "native_input.inc"
    helpers = ["static int HydroFirstPerson(", "static int HydroControls(", "static int HydroHealth(",
               "static void HydroBeginInput(", "static void HydroEndInput("]
    deps.write_text("\n".join(definition(token) for token in helpers))
    for host in ("soh", "mm"):
        header = (root / host / "include/z64player.h").read_text()
        state_defs = [line for line in header.splitlines()
                      if re.match(r"^#define PLAYER_STATE[13]_\w+\s+", line)]
        (tmp / "native_flags.h").write_text("\n".join(state_defs) + "\n")
        for mode in ("original", "combo"):
            binary = tmp / f"native-{host}-{mode}"
            flags = ["-DHYDRO_HOST_MM"] if host == "mm" else []
            if mode == "combo":
                flags += ["-DCOMBO_BUILD"]
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-I" + str(root), "-I" + str(tmp), *flags,
                            str(Path(__file__).with_name("test_native_input.c")), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
            print(f"PASS {host} {mode}: native HydroControls / BeginInput / EndInput")
