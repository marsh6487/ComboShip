#!/usr/bin/env python3
"""Run the shopkeeper selectors, 2Ship blink, and walk-to-sit actions without ROMs or archives."""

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
        names = ("EnOssan_VisitNayruLimb", "EnOssan_NayruBombchuAssetsReady", "EnOssan_InitBombchuShopkeeper", "EnOssan_IsPurahRole",
                 "EnOssan_IsIreneRole", "EnOssan_BlendFittedJoint", "EnOssan_SampleFittedPose",
                 "EnOssan_DrawFittedShopkeeper", "EnOssan_WaitForBlink", "EnOssan_Blink",
                 "EnOssan_MainActionFunc", "EnOssan_DrawBombchuShopkeeperModel",
                 "EnOssan_DrawBombchuShopkeeper", "EnOssan_DrawNayruBombchuShopkeeper")
        pattern = r"^#define (?:NAYRU_BOMBCHU|FITTED_SHOPKEEPER)_\w+ [^\n]+|^static const ALIGN_ASSET\(2\) char sNayruBombchu[^;]+;"
    else:
        path = "ovl_En_Sob1/z_en_sob1.c"
        names = ("EnSob1_ChangeAnim", "EnSob1_SetupAction", "EnSob1_GetDistSqAndOrient", "EnSob1_TurnToCounter",
                 "EnSob1_SetupIdle", "EnSob1_NayruSettle", "EnSob1_EndWalk", "EnSob1_Walk", "EnSob1_SetupWalk",
                 "EnSob1_Destroy", "EnSob1_WaitForBlink", "EnSob1_Blink", "EnSob1_BombShopkeeper_Init",
                 "EnSob1_BombShopkeeper_DrawImpl", "EnSob1_BombShopkeeper_Draw",
                 "EnSob1_BombShopkeeper_DrawNayru", "EnSob1_BombShopkeeper_DrawBlinkingNayru")
        pattern = r"^#define NAYRU_BOMB_SHOP_PATH [^\n]+|^static const (?:ALIGN_ASSET\(2\) )?char sNayru[^;]+;"
    source = (ROOT / host / "src/overlays/actors" / path).read_text()
    declarations = re.findall(pattern, source, re.M)
    if host == "soh":
        declarations.append(re.search(r"^static f32 sShopkeeperScale\[\] = \{.*?^\};", source, re.M | re.S).group())
    if host == "mm":
        start = source.index("typedef enum BombShopkeeperAnimation")
        declarations.append(source[start:source.index("ActorProfile En_Sob1_Profile")])
    bodies = functions(source, names)
    return "\n".join(declarations) + "\n", "\n\n".join(bodies[name] for name in names) + "\n"


def oot_native_motion_source():
    source = (ROOT / "soh/src/code/z_skelanime.c").read_text()
    names = ("SkelAnime_GetFrameData", "SkelAnime_InterpFrameTable", "SkelAnime_AnimateFrame",
             "SkelAnime_LoopFull", "SkelAnime_Update")
    bodies = functions(source, names)
    return "\n\n".join(bodies[name] for name in names) + "\n"


def native_motion_source():
    code = ROOT / "mm/src/code"
    sequence = (
        ("z_skelanime.c", ("SkelAnime_GetFrameData", "Animation_GetLength", "Animation_GetLastFrame",
                           "SkelAnime_CopyFrameTable", "SkelAnime_InterpFrameTable", "SkelAnime_SetUpdate",
                           "SkelAnime_Update", "SkelAnime_Morph", "SkelAnime_MorphTaper", "SkelAnime_AnimateFrame",
                           "SkelAnime_LoopFull", "SkelAnime_LoopPartial", "SkelAnime_Once", "Animation_ChangeImpl",
                           "Animation_Change", "Animation_PlayLoop", "Animation_MorphToPlayOnce")),
        ("stubs.c", ("sins", "coss")),
        ("sys_math_atan.c", ("Math_GetAtan2Tbl", "Math_Atan2S", "Math_Atan2F", "Math_Atan2F_XY")),
        ("z_lib.c", ("Math_ApproachF", "Math_SmoothStepToS", "Math_SinS", "Math_CosS")),
        ("z_actor.c", ("Actor_UpdatePos", "Actor_UpdateVelocityWithGravity", "Actor_MoveWithGravity")),
    )
    native = ["#define ANIM_INTERP 1"]
    for filename, names in sequence:
        source = (code / filename).read_text()
        for table in ("sintable", "sATan2Tbl"):
            declaration = re.search(r"^[^\n]+ " + table + r"\[[^\]]*\] = \{.*?^\};", source, re.M | re.S)
            if declaration:
                native.append(declaration.group())
        bodies = functions(source, names)
        native.extend(bodies[name] for name in names)
    return "\n\n".join(native) + "\n"


def curiosity_purah_source():
    source = (ROOT / "mm/src/overlays/actors/ovl_En_Fsn/z_en_fsn.c").read_text()
    names = ("EnFsn_UsesPurahModel", "EnFsn_HasPurahModel", "EnFsn_PurahIdleLength", "EnFsn_UpdatePurahPresentation",
             "EnFsn_SamplePurahCounterPose", "EnFsn_DrawShopkeeper")
    enum_start = source.index("typedef enum {", source.index("ActorProfile En_Fsn_Profile"))
    enum_end = source.index("} FsnAnimation;", enum_start) + len("} FsnAnimation;")
    timing = re.search(r"^#define PURAH_IDLE_TICKS_PER_FRAME [0-9]+$", source, re.M).group()
    bodies = functions(source, names)
    return "\n\n".join((source[enum_start:enum_end], timing, *(bodies[name] for name in names))) + "\n"


def main():
    configured = os.environ.get("CC", "cc")
    compiler = [configured] if shutil.which(configured) else shlex.split(configured)
    environment = {**os.environ, "ASAN_OPTIONS": os.environ.get("ASAN_OPTIONS", "detect_leaks=0")}
    with tempfile.TemporaryDirectory(prefix="shopkeeper-actors-") as temporary:
        build = Path(temporary)
        (build / "shopkeeper_native_motion.inc").write_text(native_motion_source())
        (build / "shopkeeper_oot_native_motion.inc").write_text(oot_native_motion_source())
        (build / "curiosity_purah.inc").write_text(curiosity_purah_source())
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
