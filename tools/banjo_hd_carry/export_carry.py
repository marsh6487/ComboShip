"""Sample the original carry motion on the approved HD Blender rig."""

import argparse
import json
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace

import numpy as np


HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
from bake_carry import CLIPS
from banjo_hd_roll.export_roll import prepare_stage


# The original baModel_getPosition averages model reference points 5 and 6.
# The hand references are in ROM bind space and share their respective wrist origins.
ROM_HANDS = ((17, (62.5, 72.5, -1.5, 1.0)), (31, (-62.5, 72.5, -1.5, 1.0)))
DONOR_HANDS = ("HaveL", "HaveR")


def bind_carry(pose_at, args):
    original = runpy.run_path(str(args.stage / "banjo-smash-native-motion/export_native_motion.py"))
    export = original["export"]
    previous = pose_at.__globals__["motion"]
    contacts = {}
    with previous:
        combined = dict(previous)
    for clip, (asset, count) in CLIPS.items():
        output = args.work / f"native_{clip}"
        export.__globals__["CLIP_IDS"] = {clip: asset}
        export(SimpleNamespace(rom=args.rom, decoder=args.decoder, samples=count, output=output))
        with np.load(output.with_suffix(".npz")) as native:
            for key in ("bone_id", "parent_index", "rest_pivot"):
                if not np.array_equal(combined[key], native[key]):
                    raise ValueError(f"{clip} native skeleton does not match the approved pose recipe ({key})")
            if not np.allclose(native[f"{clip}_phase"], np.linspace(0.0, 1.0, count)):
                raise ValueError(f"{clip} did not cover its original phase range")
            skin = native[f"{clip}_skin_matrix"]
            combined[f"{clip}_skin_matrix"] = skin
            combined[f"{clip}_joint_matrix"] = native[f"{clip}_joint_matrix"]
            indices = {int(bone): index for index, bone in enumerate(native["bone_id"])}
            grips = [(np.asarray(point, dtype=np.float32) @ skin[:, indices[bone]])[:, :3]
                     for bone, point in ROM_HANDS]
            source_frames = native[f"{clip}_native_frame"]
            contacts[clip] = {
                "rom_asset": f"0x{asset:X}",
                "rom_frames": [float(source_frames[0]), float(source_frames[-1])],
                "phases": native[f"{clip}_phase"].tolist(),
                "rom_hand_midpoint": ((grips[0] + grips[1]) * 0.5).tolist(),
            }
    pose_at.__globals__["motion"] = combined
    return contacts


def hand_positions(folded):
    rig = folded["rig"]
    return [tuple(rig.matrix_world @ rig.pose.bones[name].head) for name in DONOR_HANDS]


def sample_carry(folded, recipe, names, metadata, clip, count):
    pose_at = folded["pose_at"]
    rig = folded["rig"]
    bag = rig.pose.bones["K_Bag"]
    hands = []
    anchors = []

    def apply_pose(phase):
        pose_at(clip, phase)
        # HaveL and HaveR are the approved rig's palm attachments. Sample
        # their world positions after the body receives its floor correction.
        hands.append(hand_positions(folded))
        anchors.append(tuple(rig.matrix_world @ bag.head))

    poses = [lambda phase=float(phase): apply_pose(phase) for phase in np.linspace(0.0, 1.0, count)]
    objects = metadata["objects"]
    positions, normals = recipe["sample"](names, objects, poses)
    anchors = np.asarray(anchors, dtype=positions.dtype)
    hidden = set(folded["bird_names"])
    for stage in metadata["blink"]["kazooie"]:
        hidden.update(stage)
    if not hidden or not hidden.issubset(names):
        raise ValueError("Kazooie's body and eyelids must match the approved export layout")
    for obj in objects:
        if obj["name"] in hidden:
            start = obj["vertex_start"]
            end = start + obj["vertex_count"]
            # The original carry clips keep Kazooie hidden in the backpack.
            positions[:, start:end] = anchors[:, None, :]
            normals[:, start:end] = (0.0, 0.0, 1.0)
    return positions, normals, np.asarray(hands, dtype=np.float32)


def export(args):
    recipe, folded, names, arrays, metadata = prepare_stage(args.stage, args.rig)
    contact = bind_carry(folded["pose_at"], args)
    objects = metadata["objects"]
    neutral, _ = recipe["sample"](names, objects, [lambda: folded["pose_at"]("idle", 0.0)])
    arrays["neutral"] = neutral[0]
    neutral_socket = np.asarray(hand_positions(folded), dtype=np.float32).mean(axis=0)
    for clip, (_, count) in CLIPS.items():
        positions, normals, hands = sample_carry(folded, recipe, names, metadata, clip, count)
        socket = hands.mean(axis=1)
        arrays[f"positions_{clip}"] = positions
        arrays[f"normals_{clip}"] = normals
        arrays[f"socket_{clip}"] = socket
        contact[clip]["hd_stage_palms"] = hands.tolist()
        contact[clip]["hd_stage_midpoint"] = socket.tolist()
    arrays["socket_carry_lift"] = np.stack((neutral_socket, arrays["socket_carry_idle"][0]))
    contact["carry_lift"] = {"hd_stage_midpoint": arrays["socket_carry_lift"].tolist()}
    np.savez(args.work / "carry.npz", **arrays)
    (args.work / "layout.json").write_text(json.dumps(metadata), encoding="utf-8")
    (args.work / "contact.json").write_text(json.dumps(contact, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("stage", "rig", "rom", "decoder", "work"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    marker = sys.argv.index("--")
    args = parser.parse_args(sys.argv[marker + 1:])
    # The approved review scripts parse Blender options when imported.
    del sys.argv[marker:]
    export(args)


if __name__ == "__main__":
    main()
