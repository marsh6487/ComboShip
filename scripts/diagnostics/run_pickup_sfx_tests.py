"""Exercise the production pickup and magic cue routing with each game's headers."""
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
        bodies = [function(source, name) for name in
                  ("PickupSfx_UsingMagicRefill", "PickupSfx_TryPlayReceivedItem", "Magic_AddFromJar", add)]
        with tempfile.TemporaryDirectory(prefix=f"{game}-pickup-sfx-") as directory:
            build = Path(directory)
            (build / "pickup_sfx_production.inc").write_text("static const PlayState* sCustomJarRefill;\n" +
                                                            "\n".join(bodies))
            binary = build / "pickup_sfx"
            subprocess.run([*compiler, *flags, "-DCOMBO_BUILD", "-Werror=implicit-function-declaration",
                            "-I" + str(ROOT / "combo"), "-I" + str(ROOT), "-I" + str(build),
                            str(ROOT / "tests/pickup_sfx/native_pickup_test.c"), "-o", str(binary)], check=True)
            print(f"Testing {game} pickup audio", flush=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
