#!/usr/bin/env python3
"""Exercise the production OoT fog host packet functions without a game executable."""
import os
import re
import shlex
import subprocess
import tempfile
from pathlib import Path
from run_soh_season_weather_tests import extract

ROOT = Path(__file__).resolve().parents[2]
source = ROOT / "soh/src/code/z_play.c"
compiler = shlex.split(os.environ.get("CC", "cc"))
prefixes = re.findall(r'set\((CVAR_PREFIX_\w+) "([^"]+)"\)', (ROOT / "CMake/soh-cvars.cmake").read_text())
flags = ["-std=gnu2x", "-DF3DEX_GBI_2", "-DSOH_BUILD_DLL", "-DLOG_LEVEL_GAME_PRINTS=6",
         "-Dfunc_80041DB8=SurfaceType_GetWallFlags", "-Wno-int-conversion", "-Wno-incompatible-pointer-types",
         "-Wno-implicit-function-declaration", *[f'-D{key}="{value}"' for key, value in prefixes]]
flags += ["-I" + str(ROOT / d) for d in (".", "soh", "soh/include", "soh/include/PR", "soh/src", "soh/assets",
          "soh/mods", "soh/soh", "combo", "combo/menu", "combo/title", "libultraship/include", "libultraship",
          "ZAPDTR/ZAPD/resource/type", "torch/lib/n64graphics")]
with tempfile.TemporaryDirectory(prefix="soh-fog-host-") as temp:
    (Path(temp) / "dynamic_fog_native.inc").write_text(extract(source, [
        "FieldGrass_InScene", "SurfaceWetness_Urban", "DynamicFog_Enabled", "DynamicFog_Update",
        "FieldGrass_Coord", "FieldGrass_Point", "Environment_NearbyLights", "DynamicFog_Begin"]))
    for mode in ([], ["-DCOMBO_BUILD"]):
        exe = str(Path(temp) / "fog-host")
        subprocess.run([*compiler, *flags, *mode, "-I" + temp, str(ROOT / "soh/tests/dynamic_fog_host_test.c"),
                        "-o", exe], check=True)
        subprocess.run([exe], check=True)
src = source.read_text()
begin = src.index("dynamicFog = (roomDrawFlags & 1) && DynamicFog_Begin")
scene = src.index("Scene_Draw(play);", begin)
room = src.index("Room_Draw(play, &play->roomCtx.prevRoom", scene)
end = src.index("gSPFieldGrass(POLY_OPA_DISP++, 29", room)
actor = src.index("Actor_DrawAll(play, &play->actorCtx);", end)
draw = src.index("gSPFieldGrass(POLY_XLU_DISP++, 30", end)
lens = src.index("gSPFieldGrass(POLY_XLU_DISP++, FIELD_RAIN_LENS", actor)
assert begin < scene < room < end < draw < actor < lens
assert src.count("gSPFieldGrass(POLY_XLU_DISP++, 30") == 1
assert src.count("FieldFogHost_Reset(&sFieldFog);") == 3
print("PASS OoT room fog before translucent actors and lens")
