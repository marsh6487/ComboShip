#!/usr/bin/env python3
"""Check fitted shop roles and voice cues with each host's native actor headers."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts/diagnostics"))
from run_time_pedestal_tests import block_from


def run_host(directory, host, overlay, functions, defines):
    actor = ROOT / host / "src/overlays/actors" / overlay / f"z_{overlay[4:].lower()}.c"
    source = actor.read_text()
    bodies = []
    if host == "mm":
        for name in ("EnFsnCutsceneState", "FsnAnimation"):
            bodies.append(re.search(r"typedef enum[^{}]*\{[^{}]*\}\s*" + name + r";", source).group())
        bodies.append("static AnimationInfoS sAnimationInfo[FSN_ANIM_MAX];")
    for name in functions:
        match = re.search(r"^[^\n]*\b" + name + r"\([^;{]*\)\s*\{", source, re.M)
        if not match:
            raise ValueError(f"Missing {name} in {actor}")
        bodies.append(block_from(source, match.start()))
    if host == "mm":
        ossan = (ROOT / "mm/src/overlays/actors/ovl_En_Ossan/z_en_ossan.c").read_text()
        for name in ("EnOssan_UsesTradingPostModel", "EnOssan_HasTradingPostModel", "EnOssan_IsPurah",
                     "EnOssan_IsPurahVoiceActor"):
            match = re.search(r"^[^\n]*\b" + name + r"\([^;{]*\)\s*\{", ossan, re.M)
            if not match:
                raise ValueError(f"Missing {name} in MM Trading Post actor")
            bodies.append(block_from(ossan, match.start()))
        message = (ROOT / "mm/src/code/z_message.c").read_text()
        bodies.append(block_from(message, message.index("void Message_PlayTextboxSfx(")))
        actor_source = (ROOT / "mm/src/code/z_actor.c").read_text()
        bodies.append(block_from(actor_source, actor_source.index("s32 Actor_TalkOfferAccepted(")))

    (directory / "shopkeeper_voice_actor.inc").write_text("\n\n".join(bodies) + "\n")
    binary = directory / host
    engine = ROOT / ("soh/soh" if host == "soh" else "mm/2s2h")
    includes = (ROOT, directory, ROOT / host, ROOT / host / "include", ROOT / host / "include/PR",
                ROOT / host / "src", ROOT / host / "assets", engine, ROOT / "libultraship/include")
    compiler = shlex.split(os.environ.get("CC", "cc"))
    subprocess.run([
        *compiler, "-std=c11", "-DF3DEX_GBI_2", "-DCOMBO_BUILD", "-DCONTROLLERBUTTONS_T=uint32_t", *defines,
        "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-no-pie",
        *[f"-I{path}" for path in includes], str(Path(__file__).with_name("shopkeeper_voice_test.c")),
        "-o", str(binary),
    ], cwd=ROOT, check=True)
    subprocess.run([binary], check=True)


def main():
    with tempfile.TemporaryDirectory(prefix="shopkeeper-voice-") as temporary:
        directory = Path(temporary)
        run_host(directory, "soh", "ovl_En_Ossan", (
            "EnOssan_IsPurahRole", "EnOssan_IsIreneRole", "EnOssan_HasFittedShopkeeper",
            "EnOssan_PlayPurahVoice", "EnOssan_State_Idle",
        ), ("-DSHOPKEEPER_VOICE_OOT", "-DLOG_LEVEL_GAME_PRINTS=0"))
        run_host(directory, "mm", "ovl_En_Fsn", (
            "EnFsn_UsesPurahModel", "EnFsn_HasPurahModel", "EnFsn_IsPurahVoiceActor", "EnFsn_PlayPurahVoice",
            "EnFsn_ShowExitText", "EnFsn_CancelPurahPrompt", "EnFsn_GetWelcome", "EnFsn_Idle",
        ), ())


if __name__ == "__main__":
    main()
