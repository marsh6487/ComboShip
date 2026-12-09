#!/usr/bin/env python3
"""Bake a private HD carry sidecar from a local Banjo-Kazooie ROM."""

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
sys.path.insert(0, str(HERE.parent))
from banjo_hd_roll.bake_roll import ARCHIVE_PREFIX, LayoutCapture, check_layout, compile_decoder, read_base, read_packet


# Include both endpoints. Throw phase 0.35 lands on sample 21 of 60 intervals.
CLIPS = {
    "carry_idle": (0x72, 49),
    "carry_walk": (0x73, 37),
    "carry_throw": (0x11B, 61),
}
LIFT_SOCKET = ARCHIVE_PREFIX + "carry_lift_socket.bin"


def encode_clip(recipe, samples, source, clip, count):
    positions = samples[f"positions_{clip}"]
    normals = samples[f"normals_{clip}"]
    if positions.shape != normals.shape or positions.ndim != 3 or positions.shape[2] != 3:
        raise ValueError(f"{clip} needs the same mesh positions and normals in every sample")
    if len(positions) != count or positions.shape[1] <= source.max():
        raise ValueError(f"{clip} samples differ from the requested frame count or approved vertex order")
    with io.BytesIO() as buffer:
        recipe["write_clip"](buffer, clip, samples, source)
        packet = buffer.getvalue()
    decoded = read_packet(packet, len(source), recipe["WIRE_SAMPLE"])
    endpoints = np.rint(recipe["game_positions"](positions[[0, -1]][:, source]) * recipe["POSITION_SCALE"])
    if len(decoded) != count or not np.array_equal(decoded[[0, -1]]["xyz"], endpoints):
        raise ValueError(f"{clip} packet did not retain both original endpoints")
    return packet


def encode_socket(recipe, positions, count):
    if count < 2 or positions.shape != (count, 3) or not np.isfinite(positions).all():
        raise ValueError("The carry socket must have one finite XYZ for every corresponding body pose")
    points = np.rint(recipe["game_positions"](positions) * recipe["POSITION_SCALE"])
    if points.min() < -32768 or points.max() > 32767:
        raise ValueError("Carry socket position is outside the HD packet coordinate range")
    records = np.zeros(count, dtype=recipe["WIRE_SAMPLE"])
    records["xyz"] = points
    records["rgba"] = 255
    return struct.pack("<II", count, 1) + records.tobytes()


def write_sidecar(path, packets):
    expected = {ARCHIVE_PREFIX + clip + suffix for clip in CLIPS for suffix in (".bin", "_socket.bin")}
    expected.add(LIFT_SOCKET)
    if set(packets) != expected:
        raise ValueError("A carry sidecar needs one matching body and socket entry per clip")
    write_pose_sidecar(path, packets)


def write_pose_sidecar(path, packets):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="banjo-hd-packet-", dir=path.parent) as temporary:
        staging = Path(temporary) / path.name
        with ZipFile(staging, "w") as archive:
            for name, data in sorted(packets.items()):
                resource = ZipInfo(name, (1980, 1, 1, 0, 0, 0))
                resource.create_system = 3
                resource.external_attr = 0o100644 << 16
                archive.writestr(resource, data, compress_type=ZIP_DEFLATED, compresslevel=9)
        with ZipFile(staging) as archive:
            if set(archive.namelist()) != set(packets) or any(
                archive.read(name) != data for name, data in packets.items()
            ):
                raise ValueError("The HD sidecar could not be verified")
        staging.replace(path)


def bake(args):
    stage = args.stage.resolve(strict=True)
    base = args.base.resolve(strict=True)
    rom = args.rom.resolve(strict=True)
    rig = (args.rig or stage / "banjo-smash-playable-poc/donor_import.blend").resolve(strict=True)
    output = args.output.resolve()
    report = args.report.resolve() if args.report else None
    if output in (base, rom, rig) or report in (base, rom, rig, output):
        raise ValueError("The sidecar and report must be separate from the input files and each other")
    expected_uvs, idle = read_base(base)
    recipe = runpy.run_path(str(stage / "banjo-hd-package/build_player_archive.py"))
    with tempfile.TemporaryDirectory(prefix="banjo-hd-carry-") as temporary:
        work = Path(temporary)
        decoder = compile_decoder(stage, work, shlex.split(args.cc))
        subprocess.run([
            args.blender, "-b", "-t", "4", "--python-exit-code", "1", "--python", str(HERE / "export_carry.py"), "--",
            "--stage", str(stage), "--rig", str(rig), "--rom", str(rom), "--decoder", str(decoder), "--work", str(work),
        ], check=True)
        metadata = json.loads((work / "layout.json").read_text(encoding="utf-8"))
        with np.load(work / "carry.npz") as samples:
            packet_names = ("setup", "opaque", "cutout", "textured", "repeat", "clamp", "restore")
            _, _, source, uvs, _ = recipe["make_geometry"](
                samples, metadata, dict.fromkeys(packet_names, [(0, 0)]), [""] * len(metadata["materials"]),
                LayoutCapture,
            )
            check_layout(recipe, source, uvs, samples["neutral"], expected_uvs, idle)
            packets = {}
            for clip, (_, count) in CLIPS.items():
                stem = ARCHIVE_PREFIX + clip
                packets[stem + ".bin"] = encode_clip(recipe, samples, source, clip, count)
                packets[stem + "_socket.bin"] = encode_socket(recipe, samples[f"socket_{clip}"], count)
            packets[LIFT_SOCKET] = encode_socket(recipe, samples["socket_carry_lift"], 2)
            carry = read_packet(packets[ARCHIVE_PREFIX + "carry_idle_socket.bin"], 1, recipe["WIRE_SAMPLE"])
            lift = read_packet(packets[LIFT_SOCKET], 1, recipe["WIRE_SAMPLE"])
            if lift[-1].tobytes() != carry[0].tobytes():
                raise ValueError("The lift socket must finish at the first carry idle socket")
        write_sidecar(output, packets)
        if report:
            report.parent.mkdir(parents=True, exist_ok=True)
            report.write_bytes((work / "contact.json").read_bytes())
    print(f"Wrote {output} with {len(CLIPS)} HD carry clips and their hand sockets")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True, help="restored historical Banjo recipe directory")
    parser.add_argument("--rom", type=Path, required=True, help="local Banjo-Kazooie USA or USA Rev 1 ROM")
    parser.add_argument("--base", type=Path, required=True, help="approved playable HD O2R")
    parser.add_argument("--output", type=Path, required=True, help="separate output O2R")
    parser.add_argument("--rig", type=Path, help="donor_import.blend if stored outside its staged folder")
    parser.add_argument("--report", type=Path, help="optional local hand-contact audit JSON")
    parser.add_argument("--blender", default="blender", help="Blender executable, using the 4.3.2 stage")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"), help="C compiler command for the local decoder")
    args = parser.parse_args()
    try:
        bake(args)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Cannot bake the HD carry sidecar: {error}\n")


if __name__ == "__main__":
    main()
