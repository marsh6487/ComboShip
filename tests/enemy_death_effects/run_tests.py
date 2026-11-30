#!/usr/bin/env python3
"""Run the shared effect and pose code against both sets of native host types."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    with tempfile.TemporaryDirectory(prefix="enemy-death-effects-") as directory:
        for host in ("soh", "mm"):
            includes = (
                host, f"{host}/include", f"{host}/include/PR", f"{host}/src", f"{host}/assets", f"{host}/2s2h",
                "libultraship/include", ".",
            )
            command = [
                os.environ.get("CC", "cc"), "-std=gnu2x", "-DF3DEX_GBI_2", "-DLOG_LEVEL_GAME_PRINTS=0",
                "-Wno-error=int-conversion", "-fsanitize=address,undefined,float-cast-overflow",
                "-fno-sanitize-recover=all", "-no-pie", *["-I" + item for item in includes],
            ]
            if host == "mm":
                command.extend(("-DTEST_MM", "-DCONTROLLERBUTTONS_T=uint32_t"))
            binary = Path(directory) / host
            command.extend(("tests/enemy_death_effects/native_test.c", "-lm", "-o", str(binary)))
            subprocess.run(command, cwd=ROOT, check=True)
            subprocess.run([str(binary)], check=True, env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})
            print(f"PASS {host}", flush=True)


if __name__ == "__main__":
    main()
