#!/usr/bin/env python3
"""Exercise real OoT/MM wallet update paths and shared voice playback."""
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

from run_mm_scene_randomization_tests import function

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/nei_item_stow"))
from run_ballchain_tests import flags as oot_flags


def main():
    mm_flags = ["-std=gnu11", "-DF3DEX_GBI_2", "-DMM_BUILD_DLL", "-DCONTROLLERBUTTONS_T=uint32_t"]
    mm_flags += ["-I" + str(ROOT / path) for path in
                 ("mm/include", "mm/include/PR", "mm/src", "mm", "mm/2s2h", "mm/assets", "libultraship/include")]
    extra = shlex.split(os.environ.get("WALLET_AUDIO_FLAGS", ""))
    cc = shlex.split(os.environ.get("CC", "cc"))
    cxx = shlex.split(os.environ.get("CXX", "c++"))
    with tempfile.TemporaryDirectory(prefix="wallet-sfx-") as directory:
        build = Path(directory)
        for game, flags, accelerated in (
            ("soh", oot_flags(), "soh/soh/Enhancements/TimeSavers/FasterRupeeAccumulator.cpp"),
            ("mm", mm_flags, "mm/2s2h/Enhancements/Timesavers/FasterRupeeAccumulator.cpp"),
        ):
            body = function((ROOT / game / "src/code/z_parameter.c").read_text(), "Interface_UpdateRupees")
            source = (ROOT / accelerated).read_text()
            callback = source.split("[]() {", 1)[1].split("    });", 1)[0]
            (build / "wallet_production.inc").write_text(
                body + "\nstatic void AccelerateWallet(void) {" + callback + "}\n")
            for combo in (False, True):
                binary = build / f"{game}-{combo}"
                print(f"Wallet counter: {game} COMBO_BUILD={combo}", flush=True)
                subprocess.run([*cc, *flags, *extra, *(["-DCOMBO_BUILD"] if combo else []),
                                "-Werror=implicit-function-declaration",
                                "-I" + str(ROOT), "-I" + str(ROOT / "combo"), "-I" + str(build),
                                str(ROOT / "tests/pickup_sfx/native_wallet_test.c"), "-o", str(binary)], check=True)
                subprocess.run([str(binary)], check=True)
        binary = build / "wallet_voice"
        subprocess.run([*cxx, "-std=c++20", *extra, "-I" + str(ROOT),
                        str(ROOT / "tests/pickup_sfx/wallet_voice_test.cpp"), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
