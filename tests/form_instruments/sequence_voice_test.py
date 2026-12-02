#!/usr/bin/env python3
"""Exercise the native channel routing and Majora's Mask instrument selection."""

import os
from pathlib import Path
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]


def function(source, name):
    match = re.search(r"^(?:static )?(?:void|u8) " + name + r"\([^;{}]*\)\s*\{.*?^}", source, re.M | re.S)
    assert match, f"Missing production function: {name}"
    return match[0]


def main():
    with tempfile.TemporaryDirectory(prefix="ocarina-sequence-") as temporary:
        build = Path(temporary)
        for host in ("soh", "mm"):
            seq_path = "src/audio/lib/seqplayer.c" if host == "mm" else "src/code/audio_seqplayer.c"
            sequencer = (ROOT / host / seq_path).read_text()
            if host == "mm":
                audio = (ROOT / host / "src/audio/code_8019AF00.c").read_text()
                bodies = [function(audio, name) for name in (
                    "AudioOcarina_GetInstrumentFontIndex", "AudioOcarina_GetFanfareInstrument",
                    "AudioOcarina_SetInstrumentInternal", "AudioOcarina_StopInstrumentPreview",
                    "AudioOcarina_SetInstrument", "AudioOcarina_SetPlayerInstrument",
                    "AudioOcarina_PlayInstrumentPreview", "AudioOcarina_GetPreviewInstrument",
                )]
                names = ("AudioScript_ResolveOcarinaInstrument", "AudioScript_GetInstrument",
                         "AudioScript_SetInstrument")
            else:
                bodies = []
                names = ("AudioSeq_GetInstrument", "AudioSeq_SetInstrument")
            bodies.extend(function(sequencer, name) for name in names)
            (build / "production_sequence.inc").write_text("\n".join(bodies))
            port = ROOT / host
            include = [port / sub for sub in ("", "include", "include/PR", "src", "assets", "mods",
                                              "2s2h" if host == "mm" else "soh")]
            include.extend((ROOT / "libultraship/include", ROOT / "combo"))
            for combined in (False, True):
                binary = build / f"{host}-{'combo' if combined else 'solo'}"
                flags = ["-DCOMBO_BUILD", "-DGBI_FLOAT_MTX", "-DGBI_S32_VTX",
                         "-DMM_BUILD_DLL" if host == "mm" else "-DSOH_BUILD_DLL"] if combined else []
                subprocess.run([os.environ.get("CC", "cc"), "-std=gnu11", "-DF3DEX_GBI_2", "-O1", "-g",
                                "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-pie", "-no-pie",
                                "-Werror=implicit-function-declaration", *flags,
                                "-DCONTROLLERBUTTONS_T=uint32_t", f"-DTEST_MM={int(host == 'mm')}", "-I" + str(build),
                                *[part for path in include for part in ("-isystem", str(path))],
                                str(Path(__file__).with_suffix(".c")), "-o", str(binary)], check=True)
                subprocess.run([str(binary)], check=True, env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})


if __name__ == "__main__":
    main()
