"""Add the local forward-roll animation to the approved Blender pose recipe."""

import argparse
import ctypes as C
import json
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace

import bpy
import numpy as np


ROLL_ASSET = 0x4F
# BanjoMask draws the stock mesh at 0.4 game units per ROM unit. The HD
# renderer draws the baked pose at 30 game units per Blender stage unit.
ROM_TO_STAGE = 0.4 / 30.0


def sample_native_roll(stage, rom, decoder, samples, work):
    recipe = runpy.run_path(str(stage / "banjo-smash-native-motion/export_native_motion.py"))
    export = recipe["export"]
    # Reuse the local decoder and skeleton checks from the original motion export.
    export.__globals__["CLIP_IDS"] = {"roll": ROLL_ASSET}
    output = work / "native_roll"
    export(SimpleNamespace(rom=rom, decoder=decoder, samples=samples, output=output))
    path = output.with_suffix(".npz")
    lib = recipe["bind_api"](decoder)
    model_type = recipe["Model"]
    measure = lib.BanjoRoll_MeasureContacts
    measure.argtypes = [C.POINTER(model_type), C.c_void_p, C.c_uint32, C.c_void_p]
    measure.restype = C.c_bool
    model = model_type()
    if not lib.BkModel_Load(C.byref(model), recipe["BANJO_MODEL_ID"]):
        raise ValueError("Could not load the local ROM model for roll contact")
    try:
        with np.load(path) as native:
            poses = np.ascontiguousarray(native["roll_skin_matrix"], dtype=np.float32)
        contacts = np.empty(samples, dtype=np.float32)
        if not measure(C.byref(model), poses.ctypes.data, samples, contacts.ctypes.data):
            raise ValueError("Could not measure the local ROM roll contact")
    finally:
        lib.BkModel_Free(C.byref(model))
    return path, contacts * ROM_TO_STAGE


def prepare_stage(stage, rig):
    package = stage / "banjo-hd-package"
    review = stage / "banjo-smash-motion-final"
    recipe = runpy.run_path(str(package / "export_approved_poses.py"))
    bpy.ops.wm.open_mainfile(filepath=str(rig))
    trot = recipe["review_scope"](review / "talon_trot_review.py")
    names = sorted(trot["render_names"])
    arrays, objects, materials = recipe["topology"](names)
    metadata = {
        "objects": objects,
        "materials": materials,
        "leg_objects": list(recipe["LEGS"]),
        "blink": json.loads((package / "pose_export.json").read_text())["blink"],
    }
    del trot
    bpy.ops.wm.open_mainfile(filepath=str(rig))
    folded = recipe["review_scope"](review / "playable_bag_review.py")
    recipe["verify_reused_layout"](arrays, objects, materials)
    return recipe, folded, names, arrays, metadata


def bind_roll(pose_at, path):
    previous = pose_at.__globals__["motion"]
    with previous, np.load(path) as roll:
        for key in ("bone_id", "parent_index", "rest_pivot"):
            if not np.array_equal(previous[key], roll[key]):
                raise ValueError(f"The local ROM bind skeleton differs from the approved pose recipe ({key})")
        if not np.allclose(roll["roll_phase"], np.linspace(0.0, 1.0, len(roll["roll_phase"]))):
            raise ValueError("The ROM decoder did not sample the full one-shot roll phase")
        motion = dict(previous)
        for key in ("roll_skin_matrix", "roll_joint_matrix"):
            motion[key] = roll[key]
    pose_at.__globals__["motion"] = motion


def sample_folded_roll(recipe, folded, names, metadata, native_contact):
    pose_at = folded["pose_at"]
    rig = folded["rig"]
    bag = rig.pose.bones["K_Bag"]
    anchors = []

    def roll_pose(phase):
        pose_at("roll", phase)
        anchors.append(tuple(rig.matrix_world @ bag.head))

    phases = [lambda t=float(phase): roll_pose(t) for phase in np.linspace(0.0, 1.0, len(native_contact))]
    objects = metadata["objects"]
    positions, normals = recipe["sample"](names, objects, phases)
    anchors = np.asarray(anchors, dtype=positions.dtype)
    hidden = set(folded["bird_names"])
    for stage in metadata["blink"]["kazooie"]:
        hidden.update(stage)
    if not hidden or not hidden.issubset(names):
        raise ValueError("Kazooie's body and eyelids must match the approved export layout")
    # The ROM's roll hides Kazooie. Collapse each of her triangles onto the
    # backpack bone so every phase retains the same draw-packet vertex order.
    support = []
    for obj in objects:
        start = obj["vertex_start"]
        end = start + obj["vertex_count"]
        if obj["name"] in hidden:
            positions[:, start:end] = anchors[:, None, :]
            normals[:, start:end] = (0.0, 0.0, 1.0)
        elif obj["name"] not in metadata["leg_objects"]:
            support.append(positions[:, start:end, 2].min(axis=1))
    # Keep the whole visible HD model near the stock contact without lifting
    # the actor off the plane when the original extremities leave the ground.
    floor = np.minimum.reduce(support)
    lift = np.maximum(np.minimum(native_contact, 0.0) - floor, 0.0)
    positions[:, :, 2] += lift[:, None]
    return positions, normals


def export(args):
    native, contacts = sample_native_roll(args.stage, args.rom, args.decoder, args.samples, args.work)
    recipe, folded, names, arrays, metadata = prepare_stage(args.stage, args.rig)
    pose_at = folded["pose_at"]
    bind_roll(pose_at, native)
    objects = metadata["objects"]
    idle = lambda: pose_at("idle", 0.0)
    positions, _ = recipe["sample"](names, objects, [idle])
    rolling, normals = sample_folded_roll(recipe, folded, names, metadata, contacts)
    np.savez(args.work / "roll.npz", **arrays, neutral=positions[0], positions_roll=rolling, normals_roll=normals)
    (args.work / "layout.json").write_text(json.dumps(metadata), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("stage", "rig", "rom", "decoder", "work"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    parser.add_argument("--samples", type=int, required=True)
    marker = sys.argv.index("--")
    args = parser.parse_args(sys.argv[marker + 1:])
    # Historical review scripts parse Blender script options when imported.
    del sys.argv[marker:]
    export(args)


if __name__ == "__main__":
    main()
