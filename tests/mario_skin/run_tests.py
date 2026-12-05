#!/usr/bin/env python3
"""Run Mario's parser, animation, and native draw tests with synthetic archives."""

import argparse
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "scripts/ci"))
from native_test_abi import ABI_FLAGS


# Match MarioSkinVariant. Each slot in the complete fixture gets its own
# triangle count, so drawing the wrong slot fails the generated GBI checks.
VARIANTS = (
    "mesh", "capless", "metal", "metal_capless", "wing", "metal_wing", "fire", "fire_capless",
    "loose_cap", "loose_metal", "loose_wing", "loose_metal_wing", "loose_fire",
)


def make_mesh(triangles, rigid):
    material = struct.pack("<II", 4, 4)
    batches = bytearray()
    vertices = bytearray()
    faces = bytearray()
    # Split a triangle fan into batches with shared vertices at their boundaries.
    chunk_size = min(30, (triangles + 1) // 2)
    for start in range(0, triangles, chunk_size):
        count = min(chunk_size, triangles - start)
        batches.extend(struct.pack("<IIIHH", 0, len(vertices) // 14, start, count + 2, count))
        for index in (0, *range(start + 1, start + count + 2)):
            joint = 0 if rigid or index < 2 else 3
            vertices.extend(struct.pack(
                "<hhhhhBBBB", 16 * index, 16 if index else 0, 8 * (index % 2),
                4 * index, 0, joint, 255, 255, 255,
            ))
        for index in range(count):
            faces.extend((0, index + 1, index + 2))
    header = struct.pack("<4sIIIII", b"MSKN", 1, 1, len(batches) // 16, len(vertices) // 14, triangles)
    pixels = bytes((triangles, 64, 128, 255)) * 16
    return header + material + batches + vertices + faces + pixels


def write_archive(path, entries, eyes=False):
    with zipfile.ZipFile(path, "w") as archive:
        for name, triangles in entries:
            entry = zipfile.ZipInfo(f"mario_skin/{name}")
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, make_mesh(triangles, name.startswith("loose_")))
        if eyes:
            frames = b"".join(bytes((shade, 64, 128, 255)) * 16 for shade in (100, 75, 50))
            archive.writestr("mario_skin/eyes", struct.pack("<4sIII", b"MSKE", 1, 4, 4) + frames)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--poc1", type=Path, help="Also check the original one-entry Render96 archive")
    parser.add_argument("--poc2", type=Path, help="Also check the complete Render96 cap archive")
    parser.add_argument("--zip-include", type=Path, help="Directory with the native libzip headers")
    parser.add_argument("--zip-library", type=Path, help="Path to the native libzip library")
    parser.add_argument("--sanitize", action="store_true", help="Enable address and undefined behavior sanitizers")
    args = parser.parse_args()
    if (args.poc1 is None) != (args.poc2 is None):
        parser.error("pass --poc1 and --poc2 together")

    environment = {**os.environ, "COMBO_NATIVE_TEST_ABI": "explicit"}
    configured = environment.get("CC", "cc")
    compiler = [configured] if shutil.which(configured) else shlex.split(configured)
    if not compiler:
        parser.error("CC must specify a C compiler")

    common = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1" if args.sanitize else "-O2"]
    if args.sanitize:
        common += ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                   "-fno-omit-frame-pointer", "-fno-pie", "-no-pie"]
        environment.setdefault("ASAN_OPTIONS", "detect_leaks=0")

    includes = ["-Ilibultraship/include", "-Isoh/include", "-Isoh"]
    if args.zip_include:
        includes += [f"-I{args.zip_include.resolve()}"]
    zip_library = str(args.zip_library.resolve()) if args.zip_library else "-lzip"

    def run(command):
        subprocess.run(command, cwd=ROOT, env=environment, check=True)

    with tempfile.TemporaryDirectory(prefix="combo-mario-skin-") as directory:
        temporary = Path(directory)
        poc1 = temporary / "poc1.o2r"
        poc2 = temporary / "poc2.o2r"
        write_archive(poc1, ((VARIANTS[0], 1),))
        # The regular body also spans more than one 64-vertex draw batch.
        write_archive(poc2, ((name, 100 if index == 0 else index + 2) for index, name in enumerate(VARIANTS)), eyes=True)

        for test in ("pack", "animation"):
            binary = temporary / test
            run([*compiler, *common, HERE / f"{test}_test.c", "-lm", "-o", binary])
            run([binary])

        # The outer CI adapters normally inject their own ABI defines. Explicit
        # mode keeps the legacy run narrow and lets the combined run opt in.
        for mode, abi in (("legacy", ()), ("combined", ABI_FLAGS)):
            binary = temporary / f"draw-{mode}"
            run([*compiler, *common, "-DF3DEX_GBI_2", "-DGBI_DOWHILE", *abi, *includes, HERE / "draw_test.c",
                 zip_library, "-lm", "-o", binary])
            print(f"Mario skin draw test ({mode}, synthetic archives)", flush=True)
            run([binary, poc1, poc2, "--synthetic"])
            if args.poc1:
                print(f"Mario skin draw test ({mode}, supplied Render96 archives)", flush=True)
                run([binary, args.poc1.resolve(), args.poc2.resolve()])


if __name__ == "__main__":
    main()
