#!/usr/bin/env python3
"""Run both production Bomb Shop actor selectors without ROMs or archives."""

import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts/diagnostics"))
from run_time_pedestal_tests import functions


def production_source(host):
    if host == "soh":
        path = "ovl_En_Ossan/z_en_ossan.c"
        names = ("EnOssan_NayruBombchuAssetsReady", "EnOssan_InitBombchuShopkeeper")
        pattern = r"^#define NAYRU_BOMBCHU_\w+ [^\n]+|^static const ALIGN_ASSET\(2\) char sNayruBombchu[^;]+;"
    else:
        path = "ovl_En_Sob1/z_en_sob1.c"
        names = ("EnSob1_BombShopkeeper_Init",)
        pattern = r"^static const char sNayruBombShopkeeperSkeleton\[\][^;]+;"
    source = (ROOT / host / "src/overlays/actors" / path).read_text()
    declarations = re.findall(pattern, source, re.M)
    bodies = functions(source, names)
    return "\n".join(declarations) + "\n", "\n\n".join(bodies[name] for name in names) + "\n"


def main():
    configured = os.environ.get("CC", "cc")
    compiler = [configured] if shutil.which(configured) else shlex.split(configured)
    environment = {**os.environ, "ASAN_OPTIONS": os.environ.get("ASAN_OPTIONS", "detect_leaks=0")}
    with tempfile.TemporaryDirectory(prefix="shopkeeper-actors-") as temporary:
        build = Path(temporary)
        for host, fixture in (("soh", "oot"), ("mm", "mm")):
            declarations, bodies = production_source(host)
            (build / "shopkeeper_paths.inc").write_text(declarations)
            (build / "shopkeeper_init.inc").write_text(bodies)
            port = ROOT / host
            includes = [port / path for path in ("", "include", "include/PR", "src", "assets",
                                                 "soh" if host == "soh" else "2s2h")]
            includes.extend((ROOT, ROOT / "combo", ROOT / "libultraship/include"))
            for combined in (False, True):
                abi = "Combo" if combined else "Solo"
                binary = build / f"{host}-{abi.lower()}"
                flags = ["-DCOMBO_BUILD", "-DGBI_FLOAT_MTX", "-DGBI_S32_VTX",
                         "-DSOH_BUILD_DLL" if host == "soh" else "-DMM_BUILD_DLL"] if combined else []
                subprocess.run([*compiler, "-std=gnu11", "-DF3DEX_GBI_2", "-DCONTROLLERBUTTONS_T=uint32_t",
                                "-Wno-incompatible-pointer-types", "-Werror=implicit-function-declaration",
                                "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                                "-fno-pie", "-no-pie", "-UNDEBUG", *flags, "-I" + str(build),
                                *[part for path in includes for part in ("-isystem", str(path))],
                                str(Path(__file__).with_name(f"{fixture}_actor_test.c")), "-o", str(binary)],
                               check=True)
                print(f"{fixture.upper()} {abi}", flush=True)
                subprocess.run([str(binary)], check=True, env=environment)


if __name__ == "__main__":
    main()
