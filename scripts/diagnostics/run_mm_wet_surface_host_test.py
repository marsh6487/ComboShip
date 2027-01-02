"""Compile the MM wet-surface controller against the actual game headers and verify its wire packets."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(command):
    result = subprocess.run(command, text=True, capture_output=True)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    if result.stdout:
        print(result.stdout, end="", flush=True)


def main():
    compiler = shlex.split(os.environ.get("CC", "cc"))
    flags = ["-std=gnu17", "-DF3DEX_GBI_2", "-DCOMBO_BUILD", "-DMM_BUILD_DLL",
             "-DCONTROLLERBUTTONS_T=uint32_t", "-DNON_EQUIVALENT", "-DNON_MATCHING",
             "-Wno-int-conversion", "-Wno-incompatible-pointer-types"]
    flags += ["-I" + str(ROOT / d) for d in (
        ".", "mm", "mm/include", "mm/include/PR", "mm/src", "mm/2s2h", "mm/assets", "mm/mods",
        "libultraship/include", "libultraship/src", "combo", "combo/menu")]
    with tempfile.TemporaryDirectory(prefix="mm-wet-surface-") as temporary:
        executable = Path(temporary) / "wet_surface_host_test"
        run([*compiler, *flags, str(ROOT / "mm/tests/wet_surface_host_test.c"),
             str(ROOT / "mm/2s2h/Enhancements/Graphics/MMWetSurface.c"),
             str(ROOT / "mm/2s2h/Enhancements/Graphics/MMFieldEffects.c"), "-lm", "-o", str(executable)])
        run([str(executable)])
        field_executable = Path(temporary) / "field_effects_host_test"
        run([*compiler, *flags, "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
             str(ROOT / "mm/tests/field_effects_host_test.c"),
             str(ROOT / "mm/2s2h/Enhancements/Graphics/MMFieldEffects.c"),
             str(ROOT / "mm/src/code/z_bgcheck.c"), "-o", str(field_executable)])
        run([str(field_executable)])
        for source in ("mm/src/code/z_play.c",
                       "mm/src/code/z_bgcheck.c",
                       "mm/src/overlays/actors/ovl_Dm_Char01/z_dm_char01.c",
                       "mm/src/overlays/actors/ovl_Bg_Fu_Mizu/z_bg_fu_mizu.c",
                       "mm/src/overlays/actors/ovl_Bg_Goron_Oyu/z_bg_goron_oyu.c",
                       "mm/src/overlays/actors/ovl_Bg_Dblue_Waterfall/z_bg_dblue_waterfall.c",
                       "mm/src/overlays/actors/ovl_Bg_Icefloe/z_bg_icefloe.c"):
            run([*compiler, *flags, "-fsyntax-only", str(ROOT / source)])
    native = (ROOT / "mm/src/code/z_play.c").read_text()
    scene = native.index("Scene_Draw(this);", native.index("void Play_DrawMain"))
    begin = native.index("drawWetSurface = MMWetSurface_Begin(this, &POLY_OPA_DISP)", scene)
    room = native.index("Room_Draw(this, &this->roomCtx.prevRoom", scene)
    end = native.index("MMWetSurface_End(&POLY_OPA_DISP);", room)
    actor = native.index("Actor_DrawAll(this, &this->actorCtx);", end)
    draw = native.index("MMWetSurface_Draw(&POLY_OPA_DISP);", actor)
    fog = native.index("MMDynamicFog_Draw(&POLY_XLU_DISP);", end)
    lens = native.index("MMRainLens_Draw(this, &POLY_XLU_DISP);", actor)
    assert scene < begin < room < end < fog < actor < draw < lens
    assert native.count("MMDynamicFog_Draw(&POLY_XLU_DISP);") == 1
    assert native.index("Environment_Update(this") < native.index("MMWetSurface_Update(this)")
    assert native.count("MMWetSurface_Reset();") == 2
    grass_begin = native.index("MMFieldGrass_Begin", begin)
    grass_end = native.index("MMFieldGrass_End", room)
    assert begin < grass_begin < room < grass_end < end
    for name in ("curRoom", "prevRoom"):
        water_begin = native.index("MMFieldWater_BeginRoom(this, &POLY_XLU_DISP, this->roomCtx." + name)
        room_draw = native.index("Room_Draw(this, &this->roomCtx." + name, water_begin)
        water_end = native.index("MMFieldWater_End(&POLY_XLU_DISP)", room_draw)
        assert grass_begin < water_begin < room_draw < water_end < grass_end
    assert native.count("MMFieldEffects_Reset();") == 2
    print("PASS MM actual-header Play syntax and opaque room/actor draw envelope")


if __name__ == "__main__":
    main()
