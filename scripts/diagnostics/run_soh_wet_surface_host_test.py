#!/usr/bin/env python3
"""Test OoT's native wet-surface controller and opaque draw envelope."""
import os
import re
import shlex
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
compiler = shlex.split(os.environ.get("CC", "cc"))
prefixes = re.findall(r'set\((CVAR_PREFIX_\w+) "([^"]+)"\)',
                      (ROOT / "CMake/soh-cvars.cmake").read_text())
flags = ["-std=gnu2x", "-DF3DEX_GBI_2", "-DCOMBO_BUILD", "-DSOH_BUILD_DLL",
         "-DLOG_LEVEL_GAME_PRINTS=6", "-Dfunc_80041DB8=SurfaceType_GetWallFlags",
         "-Wno-int-conversion", "-Wno-incompatible-pointer-types", "-Wno-implicit-function-declaration",
         *[f'-D{key}="{value}"' for key,value in prefixes]]
flags += ["-I"+str(ROOT / d) for d in (".","soh","soh/include","soh/include/PR","soh/src",
          "soh/assets","soh/mods","soh/soh","combo","combo/menu","combo/title","libultraship/include",
          "libultraship","ZAPDTR/ZAPD/resource/type","torch/lib/n64graphics")]
with tempfile.TemporaryDirectory(prefix="soh-wet-surface-") as temp:
    exe = str(Path(temp)/"wet-host")
    subprocess.run([*compiler,*flags,str(ROOT/"soh/tests/surface_wetness_state_test.c"),"-o",exe],check=True)
    subprocess.run([exe],check=True)
    for mode in (flags, [flag for flag in flags if flag != "-DCOMBO_BUILD"]):
        for source in ("src/code/z_play.c", "src/overlays/actors/ovl_Bg_Spot03_Taki/z_bg_spot03_taki.c",
                       "src/overlays/actors/ovl_Bg_Spot07_Taki/z_bg_spot07_taki.c",
                       "src/overlays/actors/ovl_Bg_Haka_Water/z_bg_haka_water.c",
                       "src/overlays/actors/ovl_Bg_Ice_Objects/z_bg_ice_objects.c",
                       "src/overlays/actors/ovl_Bg_Ice_Turara/z_bg_ice_turara.c",
                       "src/overlays/actors/ovl_Bg_Ice_Shutter/z_bg_ice_shutter.c"):
            subprocess.run([*compiler,*mode,"-fsyntax-only",str(ROOT/"soh"/source)],check=True)
src = (ROOT/"soh/src/code/z_play.c").read_text()
begin = src.index("wetSurface = (roomDrawFlags & 1) && SurfaceWetness_Begin")
scene = src.index("Scene_Draw(play);",begin)
room = src.index("Room_Draw(play, &play->roomCtx.prevRoom",scene)
end = src.index("gSPFieldGrass(POLY_OPA_DISP++, 17",room)
actors = src.index("Actor_DrawAll(play, &play->actorCtx);",end)
draw = src.index("gSPFieldGrass(POLY_OPA_DISP++, 18",actors)
assert begin<scene<room<end<actors<draw
assert src.index("Environment_Update(play,")<src.index("SurfaceWetness_Update(play);")
assert src.count("OotSurfaceWetness_Reset(&sSurfaceWetness);")==2
print("PASS OoT native Play syntax and opaque scene/room/actor draw envelope")
