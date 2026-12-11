"""Retarget original airborne Banjo poses and Kazooie's animated wing joints."""

import argparse
import json
import math
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace

import bpy
from mathutils import Matrix, Quaternion, Vector
import numpy as np


HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
from bake_flap import FLIP_LANDING_PHASE, FLIP_LAND_SAMPLES, FLIP_LAND_TUCKED, FLIP_LAUNCH_PHASE, selected_clips
from banjo_hd_roll.export_roll import prepare_stage
from flip_body import flip_body_pose


WING_MESHES = ("upper_VIS_O_OBJShape", "upper_VIS_O_OBJShape.001")
ARM_JOINTS = tuple(f"{joint}{side}" for side in ("L", "R") for joint in ("Shoulder", "Arm", "Hand"))
LEG_JOINTS = tuple(f"{joint}{side}" for side in ("L", "R") for joint in ("Leg", "Knee", "Foot"))
BIRD_CHANNELS = {"K_All": 106, "K_Bust": 107, "K_Head": 108,
                 "K_wingL1": 100, "K_wingL2": 101, "K_wingL3": 102,
                 "K_wingR1": 103, "K_wingR2": 104, "K_wingR3": 105}
BIRD_SCALE = 0.86
OPEN_LID_ANGLE = np.deg2rad(155.0)


def ease(value):
    t = min(max(value, 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


def wing_rest_coordinates(rig_path):
    bpy.ops.wm.open_mainfile(filepath=str(rig_path))
    result = {}
    for name in WING_MESHES:
        vertices = bpy.data.objects[name].data.vertices
        coords = np.empty(len(vertices) * 3, dtype=np.float32)
        vertices.foreach_get("co", coords)
        result[name] = coords
    return result


def bind_original_tracks(folded, args):
    original = runpy.run_path(str(args.stage / "banjo-smash-native-motion/export_native_motion.py"))
    export = original["export"]
    with folded["pose_at"].__globals__["motion"] as old:
        motion = dict(old)
    frames = {}
    for clip, (asset, count) in selected_clips(args.backflip_only).items():
        output = args.work / f"native_{clip}"
        export.__globals__["CLIP_IDS"] = {clip: asset}
        export(SimpleNamespace(rom=args.rom, decoder=args.decoder, samples=count, output=output))
        with np.load(output.with_suffix(".npz")) as source:
            for key in ("bone_id", "parent_index", "rest_pivot"):
                if not np.array_equal(source[key], motion[key]):
                    raise ValueError(f"{clip} native skeleton does not match the approved donor map ({key})")
            phase = np.linspace(0.0, 1.0, count)
            if not np.allclose(source[f"{clip}_phase"], phase):
                raise ValueError(f"{clip} did not sample its entire normalized phase")
            for suffix in ("skin_matrix", "joint_matrix"):
                key = f"{clip}_{suffix}"
                motion[key] = source[key]
            frames[clip] = source[f"{clip}_native_frame"][[0, -1]].tolist()
    folded["pose_at"].__globals__["motion"] = motion
    return motion, frames


class AirborneRig:
    def __init__(self, folded, motion):
        self.rig = folded["rig"]
        self.pose = self.rig.pose.bones
        self.pose_at = folded["pose_at"]
        self.rest = folded["rest_matrices"]
        self.local = folded["rest_local"]
        self.basis = folded["native_basis"]
        self.inverse_basis = self.basis.inverted()
        self.delta_scale = folded["source_scale"] / folded["native_scale"]
        self.rotation = folded["rotations"]
        self.motion = motion
        self.indices = {int(channel): index for index, channel in enumerate(motion["bone_id"])}
        self.alignment = {}
        for side in ("L", "R"):
            for joint in (1, 2):
                name, child = (f"K_wing{side}{part}" for part in (joint, joint + 1))
                a = self.indices[BIRD_CHANNELS[name]]
                b = self.indices[BIRD_CHANNELS[child]]
                native = Vector(motion["rest_pivot"][b] - motion["rest_pivot"][a])
                donor = folded["rest_world"][child].translation - folded["rest_world"][name].translation
                self.alignment[name] = donor.normalized().rotation_difference(native.normalized())
            self.alignment[f"K_wing{side}3"] = self.alignment[f"K_wing{side}2"]
        self.pose_at("idle", 0.0)
        self.neutral_z = self.rig.matrix_world.translation.z
        self.sole_mesh = folded["bear_mesh"]
        self.sole_vertices = sum(folded["run_sole_vertices"].values(), [])
        self.neutral_floor = self.sole_height()
        stage_rotation = self.rig.matrix_world.to_quaternion()
        self.bear_forward = stage_rotation.inverted() @ Vector((0, -1, 0))

    def sole_height(self):
        foot_mesh = self.sole_mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
        return min((foot_mesh.matrix_world @ foot_mesh.data.vertices[index].co).z for index in self.sole_vertices)

    def bend_elbows(self, degrees):
        if degrees <= 0.0:
            return
        bpy.context.view_layer.update()
        waist = self.pose["Waist"]
        forward = (waist.matrix @ self.rest["Waist"].inverted()).to_quaternion() @ self.bear_forward
        bend = math.radians(degrees)
        for side in ("L", "R"):
            arm = self.pose[f"Arm{side}"]
            upper = (arm.head - self.pose[f"Shoulder{side}"].head).normalized()
            forearm = (self.pose[f"Hand{side}"].head - arm.head).normalized()
            if upper.angle(forearm) >= bend:
                continue
            toward_chest = forward + 0.35 * (waist.head - arm.head).normalized()
            direction = toward_chest - upper * toward_chest.dot(upper)
            if direction.length_squared < 1e-6:
                continue
            target = upper * math.cos(bend) + direction.normalized() * math.sin(bend)
            turn = forearm.rotation_difference(target)
            posed = Matrix.LocRotScale(arm.head, turn @ arm.matrix.to_quaternion(), arm.matrix.to_scale())
            self.set_bone(arm.name, arm.parent.matrix, posed)

    def pose_bear(self, clip, phase):
        body = flip_body_pose(clip, phase)
        if body is None:
            self.pose_at(clip, phase)
            return
        arms, legs, elbow = body
        self.pose_at("jump", arms)
        joints = {name: self.pose[name].matrix_basis.copy() for name in ARM_JOINTS}
        self.pose_at("jump", legs)
        joints.update((name, self.pose[name].matrix_basis.copy()) for name in LEG_JOINTS)
        self.pose_at(clip, phase)
        for name, matrix in joints.items():
            self.pose[name].matrix_basis = matrix
        self.bend_elbows(elbow)
        bpy.context.view_layer.update()

    def set_bone(self, name, parent, target):
        self.pose[name].matrix_basis = self.local[name].inverted() @ parent.inverted() @ target

    def target_bird(self, clip, phase, index):
        skin = self.motion[f"{clip}_skin_matrix"][index]
        joints = self.motion[f"{clip}_joint_matrix"][index]
        bird = {}
        for bone in self.rig.data.bones:
            name = bone.name
            if name != "K_All" and (bone.parent is None or bone.parent.name not in bird):
                continue
            parent_name = bone.parent.name
            parent = bird[parent_name] if parent_name in bird else self.pose[parent_name].matrix
            target = parent @ self.local[name]
            if name in BIRD_CHANNELS:
                node = self.indices[BIRD_CHANNELS[name]]
                native_parent = int(self.motion["parent_index"][node])
                # Preserve the ROM's deployment and neck travel relative to
                # the fitted body and backpack instead of replacing their path.
                on_parent = joints[node, 3] @ np.linalg.inv(skin[native_parent])
                delta = Vector(on_parent[:3] - self.motion["rest_pivot"][node])
                parent_turn = (parent @ self.rest[parent_name].inverted()).to_quaternion()
                position = target.translation + parent_turn @ (self.inverse_basis @ delta * self.delta_scale)
                correction = self.alignment.get(name, Quaternion())
                angle = self.inverse_basis @ self.rotation(skin[node]) @ correction @ self.basis
                scale = BIRD_SCALE * float(np.linalg.norm(skin[node, 1, :3]))
                target = Matrix.LocRotScale(position, angle @ self.rest[name].to_quaternion(), Vector((scale,) * 3))
            self.set_bone(name, parent, target)
            bird[name] = target
        upper = self.indices[BIRD_CHANNELS["K_Bust"]]
        deployed = float(np.linalg.norm(skin[upper, 1, :3]))
        if clip == "flip_enter":
            tuck = ease((phase - 0.16) / 0.07) * (1.0 - ease((phase - 0.57) / 0.08))
            self.sweep_wings(bird, skin[upper], tuck * np.deg2rad(72.0))
        bag = self.pose["K_Bag"].matrix
        lid = bag @ self.local["K_BagT1"]
        hinge = (bag @ self.rest["K_Bag"].inverted()).to_quaternion() @ (self.inverse_basis @ Vector((1, 0, 0)))
        # The approved lid open pose gives the animated bird room to emerge.
        closed_angle = np.deg2rad(121.0)
        angle = closed_angle + min(deployed, 1.0) * (OPEN_LID_ANGLE - closed_angle)
        opened = Matrix.LocRotScale(lid.translation, Quaternion(hinge, angle) @ lid.to_quaternion(), lid.to_scale())
        self.set_bone("K_BagT1", bag, opened)
        return deployed

    def sweep_wings(self, bird, bust, angle):
        # Fit the donor's longer feathers past Banjo's legs in the tuck.
        # Pivot at the second wing joint and keep the native stroke and twist.
        up = self.inverse_basis @ (self.rotation(bust) @ Vector((0.0, 1.0, 0.0)))
        for side, direction in (("L", -1), ("R", 1)):
            joints = [f"K_wing{side}{joint}" for joint in range(2, 6)]
            pivot = bird[joints[0]].translation
            turn = Quaternion(up, direction * angle).to_matrix().to_4x4()
            sweep = Matrix.Translation(pivot) @ turn @ Matrix.Translation(-pivot)
            for name in joints:
                target = sweep @ bird[name]
                self.set_bone(name, bird[self.pose[name].parent.name], target)
                bird[name] = target

    def apply(self, clip, phase, index, show_bird):
        self.pose_bear(clip, phase)
        stage = self.rig.matrix_world.copy()
        if clip == "flip_enter":
            # Keep feet on the launch and landing planes. The host moves the
            # actor through the rest of the arc, including the inverted poses.
            launch = np.clip((phase - FLIP_LAUNCH_PHASE) / 0.05, 0.0, 1.0)
            land = np.clip((phase - 0.82) / (FLIP_LANDING_PHASE - 0.82), 0.0, 1.0)
            ground = max(1.0 - launch, land)
        else:
            ground = 0.0
        stage[2][3] = self.neutral_z + ground * (stage[2][3] - self.neutral_z)
        self.rig.matrix_world = stage
        bpy.context.view_layer.update()
        if ground > 0.0:
            # Correct the new sole contact after the knee and ankle offsets.
            stage[2][3] -= ground * (self.sole_height() - self.neutral_floor)
            self.rig.matrix_world = stage
            bpy.context.view_layer.update()
        scale = self.target_bird(clip, phase, index) if show_bird else 0.0
        bpy.context.view_layer.update()
        return {
            "phase": float(phase),
            "upper_scale": scale,
            "banjo_hip": list(stage @ self.pose["Hip"].head),
            "banjo_head": list(stage @ self.pose["Head"].head),
            "banjo_joints": {name: list(stage @ self.pose[name].head)
                             for name in (*ARM_JOINTS, *LEG_JOINTS, "Waist", "Head")},
            "banjo_sole": self.sole_height(),
            "kazooie_head": list(stage @ self.pose["K_Head"].head),
            "wing_left_tip": list(stage @ self.pose["K_wingL5"].tail),
            "wing_right_tip": list(stage @ self.pose["K_wingR5"].tail),
        }


def sample_action(body, recipe, names, metadata, clip, phases, show_bird, folded):
    report = []
    anchors = []

    def apply(phase, index):
        report.append(body.apply(clip, phase, index, show_bird))
        anchors.append(tuple(body.rig.matrix_world @ body.pose["K_Bag"].head))

    action = [lambda phase=float(t), index=i: apply(phase, index) for i, t in enumerate(phases)]
    objects = metadata["objects"]
    positions, normals = recipe["sample"](names, objects, action)
    if not show_bird:
        anchors = np.asarray(anchors, dtype=positions.dtype)
        hidden = set(folded["bird_names"])
        for stages in metadata["blink"]["kazooie"]:
            hidden.update(stages)
        for obj in objects:
            if obj["name"] in hidden:
                start = obj["vertex_start"]
                end = start + obj["vertex_count"]
                positions[:, start:end] = anchors[:, None, :]
                normals[:, start:end] = (0.0, 0.0, 1.0)
    return positions, normals, report


def export(args):
    unfolded = wing_rest_coordinates(args.rig)
    recipe, folded, names, arrays, metadata = prepare_stage(args.stage, args.rig)
    motion, frames = bind_original_tracks(folded, args)
    body = AirborneRig(folded, motion)
    neutral, _ = recipe["sample"](names, metadata["objects"], [lambda: body.pose_at("idle", 0.0)])
    arrays["neutral"] = neutral[0]
    for name, coords in unfolded.items():
        obj = bpy.data.objects[name]
        if len(obj.data.vertices) * 3 != len(coords):
            raise ValueError(f"The original folded donor wing layout changed for {name}")
        obj.data.vertices.foreach_set("co", coords)
        obj.data.update()
        for modifier in obj.modifiers:
            if modifier.type == "ARMATURE":
                modifier.use_deform_preserve_volume = True
    audit = {}
    for clip, (asset, count) in selected_clips(args.backflip_only).items():
        positions, normals, report = sample_action(body, recipe, names, metadata, clip,
                                                   np.linspace(0, 1, count), True, folded)
        arrays[f"positions_{clip}"], arrays[f"normals_{clip}"] = positions, normals
        audit[clip] = {"rom_asset": f"0x{asset:X}", "rom_frames": frames[clip], "stage_samples": report}
    positions, normals, report = sample_action(
        body, recipe, names, metadata, "flip_enter", np.linspace(FLIP_LANDING_PHASE, 1, FLIP_LAND_SAMPLES),
        False, folded
    )
    arrays[f"positions_{FLIP_LAND_TUCKED}"], arrays[f"normals_{FLIP_LAND_TUCKED}"] = positions, normals
    audit[FLIP_LAND_TUCKED] = {"rom_asset": "0x4B", "rom_frames": frames["flip_enter"], "stage_samples": report}
    np.savez(args.work / "flap.npz", **arrays)
    (args.work / "layout.json").write_text(json.dumps(metadata), encoding="utf-8")
    (args.work / "flight-audit.json").write_text(json.dumps(audit, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("stage", "rig", "rom", "decoder", "work"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    parser.add_argument("--backflip-only", action="store_true")
    marker = sys.argv.index("--")
    args = parser.parse_args(sys.argv[marker + 1:])
    # The approved review scripts parse Blender options when imported.
    del sys.argv[marker:]
    export(args)


if __name__ == "__main__":
    main()
