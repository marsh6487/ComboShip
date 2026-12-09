#!/usr/bin/env python3
"""Exercise the Banjo codecs with synthetic input and an optional local ROM."""

import argparse
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DECODER = ROOT / "combo/gameplay/banjo"
SOURCE_NAMES = ("banjo_rom", "bk_assets", "bk_inflate", "bk_model", "bk_mesh", "bk_animation")


def check_native_eggs(cc, work):
    drop_unused = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    for game, standard, host in (("soh", "gnu2x", "soh"), ("mm", "gnu17", "2s2h")):
        game_root = ROOT / game
        actor = game_root / "src/overlays/actors/ovl_En_Bom"
        includes = (ROOT, ROOT / "libultraship/include", game_root, actor, *(game_root / path for path in
                    ("include", "include/PR", "src", "assets", host, "mods")))
        exe = work / f"egg_{game}{'.exe' if os.name == 'nt' else ''}"
        # The linker drops unrelated draw/update code from the native actor.
        # Use the real header layout and compile the launch entry point as shipped.
        subprocess.run(
            [*cc, f"-std={standard}", "-ffunction-sections", "-fdata-sections", drop_unused,
             "-Wno-int-conversion", "-Wno-incompatible-pointer-types",
             "-DF3DEX_GBI_2", "-DGBI_FLOAT_MTX", "-DGBI_S32_VTX", "-DCONTROLLERBUTTONS_T=uint32_t",
             f"-D{game.upper()}_BUILD_DLL", "-DCOMBO_BUILD",
             '-DCVAR_PREFIX_ENHANCEMENT="gEnhancements"', '-DCVAR_PREFIX_CHEAT="gCheats"',
             '-DCVAR_PREFIX_COSMETIC="gCosmetics"', *(f"-I{path}" for path in includes),
             str(actor / "z_en_bom.c"), str(HERE / "egg_native_test.c"), "-lm", "-o", str(exe)],
            check=True,
        )
        subprocess.run([str(exe)], check=True)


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

        check_native_eggs(cc, work)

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
