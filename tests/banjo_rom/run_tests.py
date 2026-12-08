#!/usr/bin/env python3
"""Exercise the Banjo codecs with synthetic input and an optional local ROM."""

import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


HERE = Path(__file__).resolve().parent
DECODER = HERE.parents[1] / "combo/gameplay/banjo"
SOURCE_NAMES = ("banjo_rom", "bk_assets", "bk_inflate", "bk_model", "bk_mesh", "bk_animation")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--rom", type=Path, help="also exercise model, animation and audio playback with your own ROM")
    options = parser.parse_args()
    flags = ["-Wall", "-Wextra", "-Werror"]
    cc = shlex.split(os.environ.get("CC", "cc"))
    cxx = shlex.split(os.environ.get("CXX", "c++"))
    if options.sanitize:
        flags += ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-pie", "-no-pie"]

    with tempfile.TemporaryDirectory(prefix="combo-banjo-rom-") as folder:
        work = Path(folder)
        exe = work / ("decoder_test.exe" if os.name == "nt" else "decoder_test")
        subprocess.run(
            [
                *cc,
                "-std=c11",
                *flags,
                f"-I{DECODER}",
                *(str(DECODER / f"{source}.c") for source in SOURCE_NAMES),
                str(HERE / "decoder_test.c"),
                "-lm",
                "-o",
                str(exe),
            ],
            check=True,
        )

        fixtures = [work / "missing.z64"]
        invalid_roms = (
            ("short.z64", "80371240", 32),
            ("oversized.z64", "80371240", 0x1000001),
            ("invalid.z64", "80371240", 0x1000000),
            ("invalid.v64", "37804012", 0x1000000),
            ("invalid.n64", "40123780", 0x1000000),
        )
        for name, magic, size in invalid_roms:
            path = work / name
            with path.open("wb") as synthetic:
                synthetic.write(bytes.fromhex(magic))
                synthetic.truncate(size)
            fixtures.append(path)

        arguments = [str(exe), *(str(path) for path in fixtures)]
        if options.rom:
            arguments += ["--rom", str(options.rom.resolve(strict=True))]
        subprocess.run(arguments, check=True)

        for test in ("hd_motion_test", "player_controls_test"):
            binary = work / (f"{test}.exe" if os.name == "nt" else test)
            subprocess.run(
                [*cc, "-std=c11", *flags, f"-I{DECODER}", str(HERE / f"{test}.c"),
                 "-lm", "-o", str(binary)],
                check=True,
            )
            subprocess.run([str(binary)], check=True)

        objects = []
        for source in ("banjo_rom", "bk_assets", "bk_inflate"):
            obj = work / f"{source}.o"
            subprocess.run([*cc, "-std=c11", *flags, "-c", str(DECODER / f"{source}.c"), "-o", str(obj)], check=True)
            objects.append(str(obj))
        binary = work / ("sfx_test.exe" if os.name == "nt" else "sfx_test")
        subprocess.run([*cxx, "-std=c++20", *flags, f"-I{DECODER}", f"-I{HERE.parents[1]}",
                        str(HERE / "sfx_test.cpp"), str(DECODER / "BanjoSfx.cpp"), *objects,
                        "-pthread", "-o", str(binary)], check=True)
        subprocess.run([str(binary), *([str(options.rom.resolve(strict=True))] if options.rom else [])], check=True)


if __name__ == "__main__":
    main()
