#!/usr/bin/env python3
"""Bake a private HD Feathery Flap and Flap Flip sidecar."""

import argparse
import json
import os
from pathlib import Path
import runpy
import shlex
import subprocess
import sys
import tempfile
from zipfile import BadZipFile, ZipFile

import numpy as np


HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from banjo_hd_carry.bake_carry import encode_clip, write_pose_sidecar
from banjo_hd_roll.bake_roll import ARCHIVE_PREFIX, LayoutCapture, check_layout, compile_decoder, read_base


CLIPS = {
    "flap_enter": (0x18, 31),
    "flap": (0x17, 61),
    "flip_enter": (0x4B, 151),
    "flip_hold": (0x4C, 41),
    "flip_exit": (0x61, 41),
}
FLIP_LAUNCH_PHASE = 0.1837
FLIP_LANDING_PHASE = 0.8566
FLIP_LAND_TUCKED = "flip_land_tucked"
FLIP_LAND_SAMPLES = 23


def selected_clips(backflip_only):
    return {name: track for name, track in CLIPS.items() if not backflip_only or name.startswith("flip_")}


def replace_clips(actions_pack, replacements):
    with ZipFile(actions_pack) as archive:
        names = set(archive.namelist())
        if len(names) != len(archive.infolist()) or not replacements.keys() <= names:
            raise ValueError("The actions pack must contain one copy of each backflip clip")
        packets = {name: archive.read(name) for name in names - replacements.keys()}
    return packets | replacements


def bake(args):
    stage = args.stage.resolve(strict=True)
    base = args.base.resolve(strict=True)
    rom = args.rom.resolve(strict=True)
    rig = (args.rig or stage / "banjo-smash-playable-poc/donor_import.blend").resolve(strict=True)
    output = args.output.resolve()
    report = args.report.resolve() if args.report else None
    actions_pack = args.actions_pack.resolve(strict=True) if args.actions_pack else None
    inputs = {base, rom, rig}
    if actions_pack is not None:
        inputs.add(actions_pack)
    if output in inputs or report in inputs | {output}:
        raise ValueError("The archive and report must be separate from the input files and each other")
    expected_uvs, idle = read_base(base)
    recipe = runpy.run_path(str(stage / "banjo-hd-package/build_player_archive.py"))
    with tempfile.TemporaryDirectory(prefix="banjo-hd-flap-") as temporary:
        work = Path(temporary)
        decoder = compile_decoder(stage, work, shlex.split(args.cc))
        subprocess.run([
            args.blender, "-b", "-t", "4", "--python-exit-code", "1", "--python", str(HERE / "export_flap.py"), "--",
            "--stage", str(stage), "--rig", str(rig), "--rom", str(rom), "--decoder", str(decoder), "--work", str(work),
            *(["--backflip-only"] if args.backflip_only else []),
        ], check=True)
        metadata = json.loads((work / "layout.json").read_text(encoding="utf-8"))
        with np.load(work / "flap.npz") as samples:
            material_modes = ("setup", "opaque", "cutout", "textured", "repeat", "clamp", "restore")
            packets = dict.fromkeys(material_modes, [(0, 0)])
            _, _, source, uvs, _ = recipe["make_geometry"](
                samples, metadata, packets, [""] * len(metadata["materials"]), LayoutCapture
            )
            check_layout(recipe, source, uvs, samples["neutral"], expected_uvs, idle)
            counts = {clip: count for clip, (_, count) in selected_clips(args.backflip_only).items()}
            counts[FLIP_LAND_TUCKED] = FLIP_LAND_SAMPLES
            sidecar = {ARCHIVE_PREFIX + clip + ".bin": encode_clip(recipe, samples, source, clip, count)
                       for clip, count in counts.items()}
        packets = replace_clips(actions_pack, sidecar) if actions_pack is not None else sidecar
        write_pose_sidecar(output, packets)
        if report:
            report.parent.mkdir(parents=True, exist_ok=True)
            report.write_bytes((work / "flight-audit.json").read_bytes())
    print(f"Wrote {output} with {len(counts)} HD airborne clips")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True, help="restored historical Banjo recipe directory")
    parser.add_argument("--rom", type=Path, required=True, help="local Banjo-Kazooie USA or USA Rev 1 ROM")
    parser.add_argument("--base", type=Path, required=True, help="approved playable HD O2R")
    parser.add_argument("--output", type=Path, required=True, help="separate output O2R")
    parser.add_argument("--rig", type=Path, help="donor_import.blend if stored outside its staged folder")
    parser.add_argument("--report", type=Path, help="optional local body and wing measurements")
    parser.add_argument("--backflip-only", action="store_true", help="write only the four Flap Flip packets")
    parser.add_argument("--actions-pack", type=Path, help="replace the four backflip clips in an existing actions O2R")
    parser.add_argument("--blender", default="blender", help="Blender executable, using the 4.3.2 stage")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"), help="C compiler command for the local decoder")
    args = parser.parse_args()
    if args.actions_pack and not args.backflip_only:
        parser.error("--actions-pack requires --backflip-only")
    try:
        bake(args)
    except (OSError, ValueError, KeyError, BadZipFile, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Cannot bake the HD flap and flip: {error}\n")


if __name__ == "__main__":
    main()
