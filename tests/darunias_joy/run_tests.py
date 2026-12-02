#!/usr/bin/env python3
"""Verify shipped Darunia's Joy resources and both native registration paths."""

import json
import os
from pathlib import Path
import shlex
import struct
import subprocess
import sys
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
PACKAGING = ROOT / "scripts/packaging"
sys.path.insert(0, str(PACKAGING))
sys.path.insert(0, str(ROOT / "scripts/diagnostics"))

from darunias_joy import FANFARE_COUNT, PACK_PATH, RESOURCE_HEADER_SIZE, TRACK_COUNT, TRACK_PREFIX, load as load_tracks
from darunias_joy_banks import BANK_ARCHIVE, FONT_PREFIX, SAMPLE_PREFIX, load as load_banks
from run_mm_audio_runtime_test import function_body

FIRST_CUSTOM_ID = 136  # Native sequences, instrument IDs 130–135 and other occupied slots.
LEGACY_COUNT = 801  # Push the end of the combined list above the old 11-bit preview limit.


def archive_resources(temp, game, tracks, banks):
    """Exercise the exact CLI used for the port archives with an existing entry."""
    archive = temp / f"{game}.o2r"
    stock_name = "audio/samples/fixture-original"
    with ZipFile(archive, "w") as output:
        output.writestr(stock_name, b"fixture resource")

    subprocess.run([sys.executable, "-B", str(PACKAGING / "partner_resources.py"), "--game", game,
                    "--with-zfg-wallet", "--with-darunias-joy", str(archive)], check=True)
    with ZipFile(archive) as result:
        assert result.read(stock_name) == b"fixture resource"
        expected = tracks | (banks if game == "2ship" else {})
        names = [name for name in result.namelist() if name.startswith((TRACK_PREFIX, FONT_PREFIX, SAMPLE_PREFIX))]
        shipped = {name: result.read(name) for name in names}
        assert len(names) == len(expected) and shipped == expected, f"Unexpected bundled audio in {game}"
        return shipped


def fixture_catalog(resources, game):
    """Feed production loaders the shipped resource metadata with stub ROM metadata."""
    native_count, native_fonts = (128, 41) if game == "2ship" else (110, 38)
    rows = []
    for index in range(native_count):
        rows.append(f'{{ "audio/sequences/{index:03}", {{ .seqNumber = {index}, .cachePolicy = 2 }} }}')
    for index in range(native_fonts):
        rows.append(f'{{ "audio/fonts/{index:02}", {{0}}, {{ .fntIndex = {index} }}, {index} }}')

    for index in range(LEGACY_COUNT):
        # Existing CRC-backed packs must still resolve their font after new bank registration.
        count, bank = (-1, 0x2A) if index == 0 else (1, 0)
        rows.append(f'{{ "custom/music/zzz-legacy-{index:03}_bgm", '
                    f'{{ .numFonts = {count}, .fonts = {{ {bank} }}, .resolvedFont = -1 }} }}')
    rows.append('{ "custom/fonts/legacy-font", {0}, { .fntIndex = 0 }, 0 }')

    for name, payload in resources.items():
        quoted = json.dumps(name, ensure_ascii=False)
        if name.startswith(TRACK_PREFIX):
            index = payload[-1]  # The checked sequence footer has exactly one byte-sized font reference.
            rows.append(f'{{ {quoted}, {{ .cachePolicy = {payload[-6]}, .numFonts = 1, '
                        f'.fonts = {{ {index} }}, .resolvedFont = -1 }}, {{0}}, {index} }}')
        elif name.startswith(FONT_PREFIX):
            index, = struct.unpack_from("<i", payload, RESOURCE_HEADER_SIZE)
            rows.append(f'{{ {quoted}, {{0}}, {{ .fntIndex = {index} }}, {index} }}')

    return (f"#define FIRST_CUSTOM_ID {FIRST_CUSTOM_ID}\n#define LEGACY_COUNT {LEGACY_COUNT}\n"
            f"#define PACK_COUNT {TRACK_COUNT}\n#define FANFARE_COUNT {FANFARE_COUNT}\n"
            "static Resource resources[] = {\n" + ",\n".join(rows) + "\n};\n")


def compile_fixture(temp, source, host, extra=()):
    binary = temp / (Path(source).stem + "-" + host)
    includes = (temp, ROOT / "combo", ROOT / host, ROOT / host / "tests",
                ROOT / host / "include", ROOT / host / "tests/audio_sequence_stubs", ROOT / "libultraship/include")
    cmd = [*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-g", "-no-pie",
           "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wall", "-Wextra",
           "-Werror", "-Wno-sign-compare", "-Wno-unused-parameter", "-Wno-missing-field-initializers",
           *(f"-I{path}" for path in includes), *extra, str(Path(__file__).parent / source), "-o", str(binary)]
    subprocess.run(cmd, check=True)
    subprocess.run([str(binary)], check=True, env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})


def function(source, name):
    start, end = function_body(source, name)
    return source[start:end]


def catalog_probe(temp, game, resources):
    is_mm = game == "2ship"
    host = "mm" if is_mm else "soh"
    loader = (ROOT / ("mm/src/audio/lib/load.c" if is_mm else "soh/src/code/audio_load.c")).read_text()
    begin = loader.index("    int seqListSize = 0;", loader.index("void AudioLoad_Init("))
    end = loader.index("    free(customSeqList);", begin) + len("    free(customSeqList);")
    (temp / "boot_loader.inc").write_text(loader[begin:end] + "\n")
    (temp / "catalog.inc").write_text(fixture_catalog(resources, game))

    player = (ROOT / ("mm/src/audio/lib/seqplayer.c" if is_mm else "soh/src/code/audio_seqplayer.c")).read_text()
    prefix = "AudioScript" if is_mm else "AudioSeq"
    (temp / "flow.inc").write_text("\n".join(function(player, prefix + suffix)
                                           for suffix in ("_ScriptReadCompressedU16", "_HandleScriptFlowControl")))
    compile_fixture(temp, "catalog_test.c", host, (f"-DTEST_MM={int(is_mm)}",))


def commands_probe(temp):
    player = (ROOT / "mm/src/audio/sequence.c").read_text()
    native = player.index("        case SEQCMD_OP_PLAY_SEQUENCE:")
    extended = player.index("        case SEQCMD_OP_GLOBAL_CMD:")
    (temp / "command_cases.inc").write_text(player[native:player.index("\n        case ", native + 9)] + "\n" +
                                            player[extended:player.index("        case SEQCMD_OP_RESET_AUDIO_HEAP:",
                                                                         extended)])
    fanfare = (ROOT / "mm/src/audio/code_8019AF00.c").read_text()
    (temp / "fanfare.inc").write_text(function(fanfare, "Audio_UpdateFanfare"))
    compile_fixture(temp, "commands_test.c", "mm")


def main():
    tracks = load_tracks(ROOT / PACK_PATH)
    banks = load_banks(ROOT / BANK_ARCHIVE, {blob[-1] for blob in tracks.values()})
    with tempfile.TemporaryDirectory(prefix="darunias-joy-") as directory:
        temp = Path(directory)
        for game in ("soh", "2ship"):
            catalog_probe(temp, game, archive_resources(temp, game, tracks, banks))
        commands_probe(temp)


if __name__ == "__main__":
    main()
