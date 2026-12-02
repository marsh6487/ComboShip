"""Exercise the Kokiri pose adapter and held idles with the native frame sampler.

Default fixtures contain synthetic animation tables. Optional read-only OoT
and Fado archives provide the same test with their actual animation data.
"""
import argparse
import os
import pathlib
import shlex
import shutil
import struct
import subprocess
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
VIEWER = "soh/src/overlays/actors/ovl_En_Viewer/"
CLIP_PATHS = {
    "fixtureDonor": "objects/object_dy_obj/gGreatFairySittingAnim",
    "fixtureHeldHips": "objects/object_os_anime/gKokiriStandingHandsOnHipsAnim",
    "fixtureHeldHeadOnHand": "objects/object_os_anime/gKokiriSittingHeadOnHandAnim",
    "fixtureHeldCrossedLegs": "objects/object_os_anime/gKokiriSittingCrossedLegsAnim",
    "fixtureHeldCrossedArms": "objects/object_os_anime/gKokiriSittingCrossedArmsLegsAnim",
    "fixtureHeldBasket": "objects/object_ma2/gMalonAdultStandStillAnim",
}


def animation(data):
    assert data[4:8] == b"MNAO"
    kind, frames, count = struct.unpack_from("<IhI", data, 64)
    assert kind == 0
    offset = 74
    values = struct.unpack_from(f"<{count}h", data, offset)
    offset += count * 2
    joints, = struct.unpack_from("<I", data, offset)
    offset += 4
    indices = [struct.unpack_from("<HHH", data, offset + i * 6) for i in range(joints)]
    offset += joints * 6
    limit, = struct.unpack_from("<H", data, offset)
    assert offset + 2 == len(data)
    return frames, values, indices, limit


def synthetic_pose(count, seed):
    return [(seed + 31 * i, 2 * seed - 17 * i, 3 * seed + 41 * i) for i in range(count)]


def held_clip(pose):
    values = [angle for joint in pose for angle in joint]
    # Store the last channel as two matching samples in the dynamic region.
    # The sampler must still recognize the same pose at both frames.
    limit = len(values) - 1
    values.append(values[-1])
    joints = [(3 * i, 3 * i + 1, 3 * i + 2) for i in range(len(pose))]
    return 2, values, joints, limit


def synthetic_clips():
    seated = synthetic_pose(16, 113)
    # Match the seating axes required by the production head correction.
    seated[1] = (-0x4000, 600, -0x4000)
    seated[8] = (0, 0, 1025)
    seated[15] = (0, 0, -475)

    frames = 4
    values = [700, -350, 100, -1200]
    limit = len(values)
    joints = [(0, 1, 2), (3, 1, 2)]
    for leg_joint in range(2, 8):
        start = len(values)
        values.extend(440 * leg_joint + 123 * frame for frame in range(frames))
        values.extend(-110 * leg_joint + 189 * frame for frame in range(frames))
        joints.append((start, 1, start + frames))

    return {
        "fixtureDonor": (frames, values, joints, limit),
        "fixtureHeldHips": held_clip(synthetic_pose(16, -321)),
        "fixtureHeldHeadOnHand": held_clip(synthetic_pose(16, -45)),
        "fixtureHeldCrossedLegs": held_clip(seated),
        "fixtureHeldCrossedArms": held_clip(synthetic_pose(16, 163)),
        "fixtureHeldBasket": held_clip(synthetic_pose(19, 241)),
    }


def animation_fixture(name, decoded):
    frames, values, joints, limit = decoded
    values_c = ",".join(map(str, values))
    joints_c = ",".join("{%d,%d,%d}" % row for row in joints)
    return (f"static s16 {name}Values[] = {{{values_c}}};\n"
            f"static JointIndex {name}Joints[] = {{{joints_c}}};\n"
            f"static AnimationHeader {name} = {{ {{ {frames} }}, {name}Values, {name}Joints, {limit} }};\n")


def pose_fixture(name, clip):
    _, values, joints, _ = clip
    first_pose = ",".join("{%d,%d,%d}" % tuple(values[i] for i in joint) for joint in joints)
    return f"static const Vec3s {name}[16] = {{{first_pose}}};\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("oot", nargs="?", type=pathlib.Path, help="Read native animation samples from an OoT archive")
    parser.add_argument("--fado-archive", type=pathlib.Path, help="Include both fitted Fado Seated5 resource variants")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    args = parser.parse_args()
    if args.oot:
        with zipfile.ZipFile(args.oot) as archive:
            clips = {name: animation(archive.read(path)) for name, path in CLIP_PATHS.items()}
    else:
        clips = synthetic_clips()
    if args.fado_archive:
        with zipfile.ZipFile(args.fado_archive) as archive:
            fado_path = "objects/object_fa/YoungFadoNpcPOC1/Animations/Seated5"
            clips["fixtureHeldFadoBase"] = animation(archive.read(fado_path))
            clips["fixtureHeldFadoAlt"] = animation(archive.read("alt/" + fado_path))
    else:
        clips["fixtureHeldFadoBase"] = held_clip(synthetic_pose(16, -137))
        clips["fixtureHeldFadoAlt"] = held_clip(synthetic_pose(16, -157))

    fixture = "".join(animation_fixture(name, clip) for name, clip in clips.items())
    fixture += pose_fixture("fixtureSeated", clips["fixtureHeldCrossedLegs"])
    fixture += pose_fixture("fixtureArmsCrossed", clips["fixtureHeldCrossedArms"])
    compiler = [args.cc] if shutil.which(args.cc) else shlex.split(args.cc)
    environment = {**os.environ, "ASAN_OPTIONS": os.environ.get("ASAN_OPTIONS", "detect_leaks=0")}
    with tempfile.TemporaryDirectory(prefix="kokiri-pose-") as folder:
        build = pathlib.Path(folder)
        (build / "kokiri_pose_fixture.h").write_text(fixture)
        flags = ["-std=gnu11", "-g", "-O1", "-ffunction-sections", "-fdata-sections",
                 "-Wno-incompatible-pointer-types", "-Wno-int-conversion", "-DLOG_LEVEL_GAME_PRINTS=0",
                 "-DF3DEX_GBI_2", "-DCONTROLLERBUTTONS_T=uint32_t", '-DCVAR_PREFIX_ENHANCEMENT="gEnhancements"',
                 "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-pie", "-no-pie",
                 "-I" + str(build), *["-I" + path for path in (
                     "soh/include", "soh/include/PR", "soh/src", "soh/assets", "soh", "soh/mods",
                     "libultraship/include", "combo", "combo/menu")]]
        sources = ["soh/tests/static_story_kokiri_pose_test.c", VIEWER + "static_story_kokiri.c",
                   VIEWER + "static_story_idle.c", VIEWER + "static_story_actor.c", "soh/src/code/z_skelanime.c"]
        linker = ["-Wl,--gc-sections", "-Wl,--wrap=SkelAnime_InitFlex", "-Wl,--wrap=Animation_PlayLoopSetSpeed", "-lm"]
        print("Kokiri clips: " + ("OoT archive" if args.oot else "synthetic"), flush=True)
        print("Fado fitted clips: " + ("Fado archive" if args.fado_archive else "synthetic"), flush=True)
        for abi, definitions in (
            ("Solo", []),
            ("Combo", ["-DCOMBO_BUILD", "-DSOH_BUILD_DLL", "-DGBI_FLOAT_MTX", "-DGBI_S32_VTX"]),
        ):
            binary = build / abi.lower()
            result = subprocess.run([*compiler, *flags, *definitions, *sources, *linker, "-o", binary],
                                    cwd=ROOT, capture_output=True, text=True)
            if result.returncode:
                print(result.stderr, file=sys.stderr)
                raise SystemExit(result.returncode)
            print(abi, flush=True)
            subprocess.run([binary], check=True, env=environment)


if __name__ == "__main__":
    main()
