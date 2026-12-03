"""Exercise production pickup and randomizer receipt sounds with each game's headers."""
import os
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

from run_mm_scene_randomization_tests import function

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/nei_item_stow"))
from run_ballchain_tests import flags as oot_flags


def main():
    includes = ("mm/include", "mm/include/PR", "mm/src", "mm", "mm/2s2h", "mm/assets", "libultraship/include")
    mm_flags = ["-std=gnu11", "-DF3DEX_GBI_2", "-DMM_BUILD_DLL", "-DCONTROLLERBUTTONS_T=uint32_t"]
    mm_flags += ["-I" + str(ROOT / path) for path in includes]
    compiler = shlex.split(os.environ.get("CC", "cc"))
    for game, flags, add in (("soh", oot_flags(), "Magic_RequestChange"), ("mm", mm_flags, "Magic_Add")):
        source = (ROOT / game / "src/code/z_parameter.c").read_text()
        receipt = ("PickupSfx_BeginCheckHeart", "PickupSfx_EndCheckHeart", "PickupSfx_TryPlayCheckReceipt") if \
            game == "mm" else ("PickupSfx_GiveCheckReceipt",)
        bodies = [function(source, name) for name in
                  ("Health_ChangeBy", "PickupSfx_GiveRecoveryHeart", "PickupSfx_UsingMagicRefill",
                   "PickupSfx_ItemCue", "PickupSfx_TryPlayReceivedItem", *receipt, "Magic_AddFromJar", add)]
        if game == "soh":
            audio = (ROOT / game / "src/code/code_800EC960.c").read_text()
            bodies.append(function(audio, "Audio_PlayFanfare_Rando"))
        with tempfile.TemporaryDirectory(prefix=f"{game}-pickup-sfx-") as directory:
            build = Path(directory)
            (build / "pickup_sfx_production.inc").write_text(
                "static PlayState* sCustomHeartPickup;\nstatic const PlayState* sCustomJarRefill;\n" + "\n".join(bodies))
            binary = build / "pickup_sfx"
            subprocess.run([*compiler, *flags, "-DCOMBO_BUILD", "-Werror=implicit-function-declaration",
                            "-I" + str(ROOT / "combo"), "-I" + str(ROOT), "-I" + str(build),
                            str(ROOT / "tests/pickup_sfx/native_pickup_test.c"), "-o", str(binary)], check=True)
            print(f"Testing {game} pickup audio", flush=True)
            subprocess.run([str(binary)], check=True)

    foreign = (ROOT / "combo/audio/PickupSfxForeign.h").read_text()
    compiler = shlex.split(os.environ.get("CXX", "c++"))
    with tempfile.TemporaryDirectory(prefix="foreign-pickup-sfx-") as directory:
        build = Path(directory)
        (build / "foreign_pickup_production.inc").write_text(function(foreign, "PickupSfx_TryPlayForeign"))
        binary = build / "foreign_pickup_sfx"
        subprocess.run([*compiler, "-std=c++17", "-DCOMBO_BUILD", "-I" + str(ROOT / "combo"), "-I" + str(build),
                        str(ROOT / "tests/pickup_sfx/foreign_pickup_test.cpp"), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
