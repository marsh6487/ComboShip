#!/usr/bin/env python3
"""Exercise the Banjo codecs with synthetic input and an optional local ROM."""

import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

from run_host_controls_tests import block_end, check_host_controls, function


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DECODER = ROOT / "combo/gameplay/banjo"
SOURCE_NAMES = ("banjo_rom", "bk_assets", "bk_inflate", "bk_model", "bk_mesh", "bk_animation", "bk_sprite")


def check_hd_archive_entries():
    # Optional animation packets can come from a different archive than the playable body.
    renderer = (DECODER / "BanjoHdDraw.inc").read_text()
    bridge = (DECODER / "BanjoHdArchive.cpp").read_text()
    requested = set(re.findall(r'BANJO_HD_ARCHIVE_ROOT\s*"([^"]+\.bin)"', renderer))
    entries = re.findall(r'ArchiveEntry\s*\{\s*BANJO_HD_ARCHIVE_ROOT\s*"([^"]+\.bin)"\s*(,\s*true)?\s*\}', bridge)
    registered = {name for name, _ in entries}
    optional = {name for name, flag in entries if flag}
    base = {f"{name}.bin" for name in ("mesh", "idle", "walk", "run", "jump", "fall", "swim", "tread", "trot")}
    assert base <= requested, f"base HD draw packets missing from fixture: {sorted(base - requested)}"
    assert requested <= registered, f"HD draw packets absent from archive loader: {sorted(requested - registered)}"
    external = requested - base
    assert external <= optional, f"HD sidecar packets restricted to the base archive: {sorted(external - optional)}"
    print("PASS HD renderer packets registered with their base or optional archive")


def check_native_eggs(cc, work, rom=None):
    drop_unused = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    for game, standard, host in (("soh", "gnu2x", "soh"), ("mm", "gnu17", "2s2h")):
        game_root = ROOT / game
        actor = game_root / "src/overlays/actors/ovl_En_Bom"
        directory = work / f"egg-{game}"
        directory.mkdir()
        update = function((actor / "z_en_bom.c").read_text(), "EnBom_Update")
        guard = "if ((enBomScales[" if game == "mm" else "if ((thisx->scale.x >= 0.01f)"
        start = update.index(guard)
        end = block_end(update, update.index("{", start) + 1)
        (directory / "native_bomb_water.inc").write_text(update[start:end] + "\n")
        includes = (directory, ROOT, ROOT / "libultraship/include", game_root, actor, *(game_root / path for path in
                    ("include", "include/PR", "src", "assets", host, "mods")))
        # Link the native launch and motion code. Feed controlled contacts into the actual water-handling block.
        for build, defines in (("combo", ["-DCOMBO_BUILD"]), ("solo", [])):
            exe = work / f"egg_{game}_{build}{'.exe' if os.name == 'nt' else ''}"
            subprocess.run(
                [*cc, f"-std={standard}", "-ffunction-sections", "-fdata-sections", drop_unused,
                 "-Wno-int-conversion", "-Wno-incompatible-pointer-types",
                 "-DF3DEX_GBI_2", "-DGBI_FLOAT_MTX", "-DGBI_S32_VTX", "-DCONTROLLERBUTTONS_T=uint32_t",
                 f"-D{game.upper()}_BUILD_DLL", *defines,
                 '-DCVAR_PREFIX_ENHANCEMENT="gEnhancements"', '-DCVAR_PREFIX_CHEAT="gCheats"',
                 '-DCVAR_PREFIX_COSMETIC="gCosmetics"', *(f"-I{path}" for path in includes),
                 str(actor / "z_en_bom.c"), str(HERE / "egg_native_test.c"),
                 *(str(DECODER / f"{source}.c") for source in SOURCE_NAMES), "-lm", "-o", str(exe)],
                check=True,
            )
            subprocess.run([str(exe), *([str(rom.resolve(strict=True))] if rom else [])], check=True)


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

    check_hd_archive_entries()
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
                [*cc, "-std=c11", *flags, f"-I{DECODER}", f"-I{ROOT / 'libultraship/include'}", str(HERE / f"{test}.c"),
                 "-lm", "-o", str(binary)],
                check=True,
            )
            subprocess.run([str(binary)], check=True)

        check_native_eggs(cc, work, options.rom)
        check_host_controls(cc, work)

        objects = []
        for source in ("banjo_rom", "bk_assets", "bk_inflate"):
            obj = work / f"{source}.o"
            # The audio fixture injects synthetic samples at the ROM getter.
            # Its optional local-ROM run still calls the production loader and getter.
            defines = ["-DBanjoRom_Get=BanjoRom_GetFromFile"] if source == "banjo_rom" else []
            subprocess.run([*cc, "-std=c11", *flags, *defines, "-c", str(DECODER / f"{source}.c"), "-o", str(obj)],
                           check=True)
            objects.append(str(obj))
        binary = work / ("sfx_test.exe" if os.name == "nt" else "sfx_test")
        subprocess.run([*cxx, "-std=c++20", *flags, f"-I{DECODER}", f"-I{ROOT}", f"-I{ROOT / 'libultraship/include'}",
                        str(HERE / "sfx_test.cpp"), str(DECODER / "BanjoSfx.cpp"), *objects,
                        "-pthread", "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
        subprocess.run([str(binary), "--synthetic-rev1"], check=True)
        subprocess.run([str(binary), "--synthetic-partial-jump"], check=True)
        if options.rom:
            subprocess.run([str(binary), str(options.rom.resolve(strict=True))], check=True)


if __name__ == "__main__":
    main()
