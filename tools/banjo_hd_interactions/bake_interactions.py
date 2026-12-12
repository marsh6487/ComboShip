#!/usr/bin/env python3
"""Bake Banjo's fitted door and item receipt poses for the approved HD pack."""

import argparse
import json
import os
from pathlib import Path
import runpy
import shlex
import subprocess
import sys
import tempfile

import numpy as np


HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from banjo_hd_carry.bake_carry import encode_clip, encode_socket, write_pose_sidecar
from banjo_hd_roll.bake_roll import ARCHIVE_PREFIX, LayoutCapture, check_layout, compile_decoder, read_base


JIGGY_ASSET = 0x2E
CLIPS = {"door_left": 33, "door_right": 33, "present_item": 31}


def bake(args):
    stage = args.stage.resolve(strict=True)
    base = args.base.resolve(strict=True)
    rom = args.rom.resolve(strict=True)
    rig = (stage / "banjo-smash-playable-poc/donor_import.blend").resolve(strict=True)
    output = args.output.resolve()
    report = args.report.resolve() if args.report else None
    if output in (base, rom, rig) or report in (base, rom, rig, output):
        raise ValueError("The archive and report need their own paths")
    recipe = runpy.run_path(str(stage / "banjo-hd-package/build_player_archive.py"))
    expected_uvs, idle = read_base(base)
    with tempfile.TemporaryDirectory(prefix="banjo-interactions-") as directory:
        work = Path(directory)
        decoder = compile_decoder(stage, work, shlex.split(args.cc))
        subprocess.run([
            args.blender, "-b", "-t", "4", "--python-exit-code", "1",
            "--python", str(HERE / "export_interactions.py"), "--",
            "--stage", str(stage), "--rig", str(rig), "--rom", str(rom),
            "--decoder", str(decoder), "--work", str(work),
        ], check=True)
        metadata = json.loads((work / "layout.json").read_text())
        with np.load(work / "interactions.npz") as samples:
            material_modes = ("setup", "opaque", "cutout", "textured", "repeat", "clamp", "restore")
            _, _, source, uvs, _ = recipe["make_geometry"](
                samples, metadata, dict.fromkeys(material_modes, [(0, 0)]),
                [""] * len(metadata["materials"]), LayoutCapture,
            )
            check_layout(recipe, source, uvs, samples["neutral"], expected_uvs, idle)
            packets = {
                ARCHIVE_PREFIX + name + ".bin": encode_clip(recipe, samples, source, name, count)
                for name, count in CLIPS.items()
            }
            packets[ARCHIVE_PREFIX + "present_item_socket.bin"] = encode_socket(
                recipe, samples["present_item_socket"], CLIPS["present_item"]
            )
        write_pose_sidecar(output, packets)
        if report is not None:
            report.parent.mkdir(parents=True, exist_ok=True)
            report.write_bytes((work / "audit.json").read_bytes())
    print(f"Wrote {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("stage", "base", "rom", "output"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--blender", default="blender")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    args = parser.parse_args()
    try:
        bake(args)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Cannot bake Banjo interactions: {error}\n")


if __name__ == "__main__":
    main()
