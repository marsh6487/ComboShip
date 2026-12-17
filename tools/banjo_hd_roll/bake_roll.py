#!/usr/bin/env python3
"""Bake a private HD forward-roll sidecar from a local Banjo-Kazooie ROM."""

import argparse
import io
import json
import os
from pathlib import Path
import runpy
import shlex
import struct
import subprocess
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

import numpy as np


HERE = Path(__file__).resolve().parent
DECODER = HERE.parents[1] / "combo/gameplay/banjo"
ARCHIVE_PREFIX = "objects/object_banjo_hd/"
ROLL_PATH = ARCHIVE_PREFIX + "roll.bin"
APPROVED_VERTEX_COUNT = 21351
APPROVED_UV_HASH = 0x318CB4BA2EEDA458
MAX_SAMPLES = 256


class LayoutCapture:
    """Run the approved packet builder's batching without emitting draw commands."""

    def __getattr__(self, _name):
        return lambda *args: None


def compile_decoder(stage, work, cc):
    suffix = {"darwin": ".dylib", "win32": ".dll"}.get(sys.platform, ".so")
    library = work / f"banjo_decoder{suffix}"
    linking = "-dynamiclib" if sys.platform == "darwin" else "-shared"
    compile_flags = ["-fPIC"] if sys.platform != "win32" else []
    sources = [DECODER / (name + ".c") for name in
               ("banjo_rom", "bk_assets", "bk_inflate", "bk_animation", "bk_model", "bk_mesh")]
    sources.extend((stage / "banjo-gi-review/rom_file_boundary.c", HERE / "roll_contact.c"))
    subprocess.run([*cc, "-O2", "-std=c11", linking, *compile_flags, "-I" + str(DECODER),
                    *map(str, sources), "-lm", "-o", str(library)], check=True)
    return library


def read_packet(data, vertex_count, wire_format):
    if len(data) < 8:
        raise ValueError("Truncated HD clip header")
    frames, vertices = struct.unpack_from("<II", data)
    if not 2 <= frames <= MAX_SAMPLES or vertices != vertex_count:
        raise ValueError("The HD clip does not match the player mesh or sample limits")
    if len(data) != 8 + frames * vertices * wire_format.itemsize:
        raise ValueError("Truncated or oversized HD clip samples")
    return np.frombuffer(data, dtype=wire_format, offset=8).reshape(frames, vertices)


def read_base(base):
    with ZipFile(base) as archive:
        mesh = archive.read(ARCHIVE_PREFIX + "mesh.bin")
        idle = archive.read(ARCHIVE_PREFIX + "idle.bin")
    approved_header = struct.pack("<4sI", b"BHD1", APPROVED_VERTEX_COUNT)
    if mesh[:8] != approved_header or len(mesh) != 8 + APPROVED_VERTEX_COUNT * 4:
        raise ValueError("The archive does not have the approved HD mesh layout")
    uvs = mesh[8:]
    uv_hash = 0xCBF29CE484222325
    for byte in uvs:
        uv_hash = ((uv_hash ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    if uv_hash != APPROVED_UV_HASH:
        raise ValueError("Base archive UV order differs from the approved HD mesh")
    return uvs, idle


def check_layout(recipe, source, uvs, neutral, expected_uvs, idle_packet):
    if len(source) * 4 != len(expected_uvs) or uvs.tobytes() != expected_uvs:
        raise ValueError("Restored rig's packed UV order differs from the base archive")
    wire_format = recipe["WIRE_SAMPLE"]
    reference = read_packet(idle_packet, len(source), wire_format)[0]["xyz"]
    if len(neutral.shape) != 2 or neutral.shape[1] != 3:
        raise ValueError("Invalid neutral positions in the Blender export")
    if source.min() < 0 or source.max() >= len(neutral) or not np.isfinite(neutral).all():
        raise ValueError("Invalid vertex mapping in the Blender export")
    position = recipe["game_positions"](neutral)
    quantized = np.rint(position[source] * recipe["POSITION_SCALE"])
    if not np.array_equal(quantized, reference):
        raise ValueError("Restored rig's neutral vertices differ from the base archive")


def encode_roll(recipe, samples, source):
    positions, normals = samples["positions_roll"], samples["normals_roll"]
    if positions.shape != normals.shape or positions.ndim != 3 or positions.shape[-1] != 3:
        raise ValueError("Roll positions and normals must describe the same mesh in each frame")
    if not 2 <= len(positions) <= MAX_SAMPLES or positions.shape[1] <= source.max():
        raise ValueError("Roll samples do not match the Blender export and engine limits")
    if not np.isfinite(positions).all() or not np.isfinite(normals).all():
        raise ValueError("Roll export contains nonfinite vertices or normals")
    buffer = io.BytesIO()
    recipe["write_clip"](buffer, "roll", samples, source)
    clip = buffer.getvalue()
    frames = read_packet(clip, len(source), recipe["WIRE_SAMPLE"])
    if len(frames) != len(positions):
        raise ValueError("Roll packet frame count differs from the Blender export")
    for frame in (0, -1):
        endpoint = np.rint(recipe["game_positions"](positions[frame, source]) * recipe["POSITION_SCALE"])
        if not np.array_equal(frames[frame]["xyz"], endpoint):
            raise ValueError("Roll packet did not retain a one-shot clip endpoint")
    return clip


def write_sidecar(path, clip):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="banjo-sidecar-", dir=path.parent) as work:
        temporary = Path(work) / path.name
        with ZipFile(temporary, "w") as archive:
            entry = ZipInfo(ROLL_PATH, (1980, 1, 1, 0, 0, 0))
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, clip, compress_type=ZIP_DEFLATED, compresslevel=9)
        with ZipFile(temporary) as archive:
            if archive.namelist() != [ROLL_PATH] or archive.read(ROLL_PATH) != clip:
                raise ValueError("Could not verify the HD sidecar")
        temporary.replace(path)


def bake(args):
    stage = args.stage.resolve(strict=True)
    base = args.base.resolve(strict=True)
    rom = args.rom.resolve(strict=True)
    rig = (args.rig or stage / "banjo-smash-playable-poc/donor_import.blend").resolve(strict=True)
    output = args.output.resolve()
    if output in (base, rom, rig):
        raise ValueError("The output sidecar must be separate from the input files")
    expected_uvs, idle = read_base(base)
    recipe = runpy.run_path(str(stage / "banjo-hd-package/build_player_archive.py"))
    with tempfile.TemporaryDirectory(prefix="banjo-hd-roll-") as directory:
        work = Path(directory)
        decoder = compile_decoder(stage, work, shlex.split(args.cc))
        subprocess.run([
            args.blender, "-b", "-t", "4", "--python-exit-code", "1", "--python", str(HERE / "export_roll.py"), "--",
            "--stage", str(stage), "--rig", str(rig), "--rom", str(rom), "--decoder", str(decoder),
            "--samples", str(args.samples), "--work", str(work),
        ], check=True)
        metadata = json.loads((work / "layout.json").read_text())
        with np.load(work / "roll.npz") as samples:
            packet_names = ("setup", "opaque", "cutout", "textured", "repeat", "clamp", "restore")
            packets = dict.fromkeys(packet_names, [(0, 0)])
            _, _, source, uvs, _ = recipe["make_geometry"](
                samples, metadata, packets, [""] * len(metadata["materials"]), LayoutCapture)
            check_layout(recipe, source, uvs, samples["neutral"], expected_uvs, idle)
            clip = encode_roll(recipe, samples, source)
        write_sidecar(output, clip)
    print(f"Wrote {output} with {args.samples} roll poses at {APPROVED_VERTEX_COUNT} packed vertices per pose")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True, help="restored historical Banjo recipe directory")
    parser.add_argument("--rom", type=Path, required=True, help="local Banjo-Kazooie USA or USA Rev 1 ROM")
    parser.add_argument("--base", type=Path, required=True, help="approved playable HD O2R")
    parser.add_argument("--output", type=Path, required=True, help="path for the roll sidecar O2R")
    parser.add_argument("--rig", type=Path, help="donor_import.blend if stored outside its staged folder")
    parser.add_argument("--samples", type=int, default=73, help="uniform samples including both endpoints")
    parser.add_argument("--blender", default="blender", help="Blender executable, using the 4.3.2 stage")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"), help="C compiler command for the local decoder")
    args = parser.parse_args()
    if not 2 <= args.samples <= MAX_SAMPLES:
        parser.error(f"--samples must be between 2 and {MAX_SAMPLES}")
    try:
        bake(args)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Cannot bake the HD roll: {error}\n")


if __name__ == "__main__":
    main()
