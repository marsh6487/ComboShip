"""Retarget the Jiggy lift and fit a hand reach to the door animation."""

import argparse
import json
import math
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace

import bpy
from mathutils import Matrix, Vector
import numpy as np


HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
from bake_interactions import CLIPS, JIGGY_ASSET
from banjo_hd_roll.export_roll import prepare_stage


SIDES = ("L", "R")
LEGS = tuple(f"{part}{side}" for side in SIDES for part in ("Leg", "Knee", "Foot"))


def smooth(value):
    t = min(max(value, 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


def bind_jiggy(pose_at, args):
    exporter = runpy.run_path(str(args.stage / "banjo-smash-native-motion/export_native_motion.py"))["export"]
    exporter.__globals__["CLIP_IDS"] = {"jiggy": JIGGY_ASSET}
    output = args.work / "native_jiggy"
    exporter(SimpleNamespace(rom=args.rom, decoder=args.decoder, samples=121, output=output))
    with pose_at.__globals__["motion"] as prior, np.load(output.with_suffix(".npz")) as jiggy:
        if any(not np.array_equal(prior[key], jiggy[key]) for key in ("bone_id", "parent_index", "rest_pivot")):
            raise ValueError("The pickup clip does not match Banjo's approved bind skeleton")
        pose_at.__globals__["motion"] = dict(prior) | {
            name: jiggy[name] for name in ("jiggy_skin_matrix", "jiggy_joint_matrix")
        }


class Interactions:
    def __init__(self, folded):
        self.pose_at = folded["pose_at"]
        self.rig = folded["rig"]
        self.bones = self.rig.pose.bones
        self.bear = folded["bear_mesh"]
        self.soles = sum(folded["run_sole_vertices"].values(), [])
        self.pose_at("idle", 0.0)
        self.neutral = {name: self.bones[name].matrix_basis.copy() for name in (*LEGS, "Hip")}
        self.wrists = {side: self.head("Hand" + side) for side in SIDES}
        self.side = {side: math.copysign(1.0, self.head("Shoulder" + side).x) for side in SIDES}
        self.idle_head = (self.rig.matrix_world @ self.bones["Head"].matrix).to_quaternion()
        self.floor = self.sole_height()

    def head(self, name):
        return self.rig.matrix_world @ self.bones[name].head

    def sole_height(self):
        mesh = self.bear.evaluated_get(bpy.context.evaluated_depsgraph_get())
        return min((mesh.matrix_world @ mesh.data.vertices[index].co).z for index in self.soles)

    def aim_bone(self, name, child, target):
        bone = self.bones[name]
        world = self.rig.matrix_world @ bone.matrix
        pivot = world.translation
        rotation = (self.head(child) - pivot).rotation_difference(target - pivot)
        fitted = Matrix.LocRotScale(pivot, rotation @ world.to_quaternion(), world.to_scale())
        bone.matrix = self.rig.matrix_world.inverted() @ fitted
        bpy.context.view_layer.update()

    def reach(self, side, target):
        shoulder, arm, hand = (name + side for name in ("Shoulder", "Arm", "Hand"))
        origin, elbow, wrist = (self.head(name) for name in (shoulder, arm, hand))
        upper, lower = (elbow - origin).length, (wrist - elbow).length
        delta = target - origin
        direction = delta.normalized()
        distance = min(max(delta.length, abs(upper - lower) + 0.01), (upper + lower) * 0.99)
        outward = Vector((self.side[side], 0.12, -0.7))
        pole = (outward - direction * outward.dot(direction)).normalized()
        along = (upper ** 2 + distance ** 2 - lower ** 2) / (2.0 * distance)
        bend = math.sqrt(max(upper ** 2 - along ** 2, 0.0))
        target_elbow = origin + direction * along + pole * bend
        self.aim_bone(shoulder, arm, target_elbow)
        self.aim_bone(arm, hand, origin + direction * distance)

    def door(self, phase, side):
        steps = smooth((phase - 0.42) / 0.19) * (1.0 - smooth((phase - 0.84) / 0.16))
        self.pose_at("walk", max(phase - 0.42, 0.0) * 2.4 % 1.0)
        legs = {name: self.neutral[name].lerp(self.bones[name].matrix_basis, steps) for name in LEGS}
        self.pose_at("idle", 0.0)
        for name, matrix in legs.items():
            self.bones[name].matrix_basis = matrix
        bpy.context.view_layer.update()
        grip = smooth((phase - 0.03) / 0.25) * (1.0 - smooth((phase - 0.44) / 0.28))
        handle = Vector((self.side[side] * 0.30, -0.74, 0.92))
        if grip > 0.0:
            self.reach(side, self.wrists[side].lerp(handle, grip))

    def item(self, phase):
        lift = smooth(phase)
        self.pose_at("jiggy", 0.08 + 0.29 * lift)
        for name, matrix in self.neutral.items():
            self.bones[name].matrix_basis = matrix
        bpy.context.view_layer.update()
        for side in SIDES:
            raised = Vector((self.side[side] * 0.24, -0.55, 1.48))
            self.reach(side, self.wrists[side].lerp(raised, lift))
        # Keep Banjo's eyes on the held reward when the native lift ends.
        head = self.bones["Head"]
        world = self.rig.matrix_world @ head.matrix
        gaze = Matrix.Rotation(math.radians(-14), 3, "X").to_quaternion() @ self.idle_head
        rotation = world.to_quaternion().slerp(gaze, smooth((phase - 0.35) / 0.48))
        head.matrix = self.rig.matrix_world.inverted() @ Matrix.LocRotScale(world.translation, rotation, world.to_scale())
        bpy.context.view_layer.update()

    def finish(self):
        stage = self.rig.matrix_world.copy()
        stage[2][3] += self.floor - self.sole_height()
        self.rig.matrix_world = stage
        bpy.context.view_layer.update()
        hands = [list(self.head("Have" + side)) for side in SIDES]
        return hands, self.sole_height()


def export(args):
    recipe, folded, names, arrays, metadata = prepare_stage(args.stage, args.rig)
    bind_jiggy(folded["pose_at"], args)
    motion = Interactions(folded)
    objects = metadata["objects"]
    neutral, _ = recipe["sample"](names, objects, [lambda: folded["pose_at"]("idle", 0.0)])
    arrays["neutral"] = neutral[0]
    audit = {}
    for clip, count in CLIPS.items():
        samples = []

        def apply(phase):
            if clip == "present_item":
                motion.item(phase)
            else:
                motion.door(phase, "L" if clip == "door_left" else "R")
            hands, sole = motion.finish()
            samples.append({"phase": phase, "palms": hands, "sole_height": sole})

        phases = [lambda t=float(phase): apply(t) for phase in np.linspace(0, 1, count)]
        arrays[f"positions_{clip}"], arrays[f"normals_{clip}"] = recipe["sample"](names, objects, phases)
        audit[clip] = samples
        if clip == "present_item":
            palms = np.asarray([frame["palms"] for frame in samples], dtype=np.float32)
            arrays["present_item_socket"] = palms.mean(axis=1)
    np.savez(args.work / "interactions.npz", **arrays)
    (args.work / "layout.json").write_text(json.dumps(metadata))
    (args.work / "audit.json").write_text(json.dumps(audit, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("stage", "rig", "rom", "decoder", "work"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    marker = sys.argv.index("--")
    args = parser.parse_args(sys.argv[marker + 1:])
    del sys.argv[marker:]
    export(args)


if __name__ == "__main__":
    main()
