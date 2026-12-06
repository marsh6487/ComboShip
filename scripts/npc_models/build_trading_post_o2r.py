"""Package the reviewed Purah and Irene fits as independent Trading Post O2Rs."""

import argparse
from hashlib import file_digest, sha256
from io import BytesIO
import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

import numpy as np

from native_assets import o2r
from native_npc_models import animation_frames, read_limb, read_string
from native_npc_skin import decode as decode_skin
from verify_native_npc_models import Archive


BASE = "9f8d84eef74af9413e1a58c1882dd14785877ad2"
HOST_SHA256 = "f10167e5682d74cc8da0137c524b1521f4e7ff47438b8888b63db6c7c6dc8d59"
IRENE_FIT_SHA256 = "a674da24988cd5f9b731198db37ece75083b2bf95de3004bf526d14974d746a5"
ARCHIVE_DATE = (2026, 12, 6, 0, 0, 0)
MOTION_HEADER = (0x5450, 1)
OARR_SCALAR_U16 = (16, 5)
ATLAS_SIZE = 2048
ATLAS_HEADER = 92
PART_KEYS = ("local", "normals", "uv", "bones")
EYE_STAGES = {"Open": "", "Half": "/Eyes/Half", "Closed": "/Eyes/Closed"}


def digest(path):
    with Path(path).open("rb") as source:
        return file_digest(source, "sha256").hexdigest()


def read_catalog(folder, root):
    catalog = json.loads((folder / "catalog.json").read_text(encoding="utf-8"))
    if not catalog or any(not key.startswith(root + "/") for key in catalog):
        raise ValueError(f"The fitted catalog must belong to {root}")
    if any(Path(value).name != value for value in catalog.values()):
        raise ValueError("A fitted resource filename must be local to its catalog")
    return {key: (folder / value).read_bytes() for key, value in catalog.items()}


def catalog_digest(records):
    result = sha256()
    for path in sorted(records):
        result.update(records[path])
    return result.hexdigest()


def motion_resource(frames):
    if frames.ndim != 3 or frames.shape[2] != 3 or not np.issubdtype(frames.dtype, np.integer):
        raise ValueError("Expected signed binary-angle triplets")
    if (frames < -32768).any() or (frames > 32767).any():
        raise ValueError("A motion sample exceeds the native s16 channel range")
    words = np.concatenate((np.array((*MOTION_HEADER, *frames.shape[:2]), dtype="<u2"),
                            frames.astype("<i2").ravel().view("<u2")))
    scalar_type, u16 = OARR_SCALAR_U16
    entries = np.empty(len(words), dtype=[("type", "<u4"), ("value", "<u2")])
    entries["type"] = u16
    entries["value"] = words
    return o2r._header(o2r.T_OARR) + struct.pack("<II", scalar_type, len(words)) + entries.tobytes()


def read_motion(raw, expected_shape):
    scalar_type, u16 = OARR_SCALAR_U16
    count = 4 + np.prod(expected_shape)
    if raw[:64] != o2r._header(o2r.T_OARR) or struct.unpack_from("<II", raw, 64) != (scalar_type, count):
        raise ValueError("Unexpected motion resource header")
    entries = np.frombuffer(raw, offset=72, dtype=[("type", "<u4"), ("value", "<u2")])
    if len(entries) != count or (entries["type"] != u16).any():
        raise ValueError("Invalid motion scalar table")
    words = entries["value"]
    if tuple(words[:4]) != (*MOTION_HEADER, *expected_shape[:2]):
        raise ValueError("Unexpected native motion frame or limb count")
    return words[4:].view("<i2").reshape(expected_shape)


def apply_eyes(raw, patch, expected_atlas):
    atlas_shape = (ATLAS_SIZE, ATLAS_SIZE, 4)
    count = ATLAS_SIZE * ATLAS_SIZE * 4
    if raw[:64] != o2r._header(o2r.T_OTEX, 1) or len(raw) != ATLAS_HEADER + count:
        raise ValueError("Expected the fitted 2048 px raw RGBA32 texture")
    if struct.unpack_from("<IIIIffI", raw, 64) != (1, ATLAS_SIZE, ATLAS_SIZE, 1, 4., 4., count):
        raise ValueError("The archive must keep the fitted material's tile and byte scale")
    pixels = np.frombuffer(raw, offset=ATLAS_HEADER, dtype=np.uint8).reshape(atlas_shape)
    if sha256(pixels).hexdigest() != expected_atlas:
        raise ValueError("Eye deltas do not match the accepted model atlas")
    with np.load(BytesIO(patch), allow_pickle=False) as edits:
        coords = edits["xy"]
        if (coords.dtype != np.uint16 or coords.ndim != 2 or coords.shape[1] != 2 or
                not len(coords) or (coords >= ATLAS_SIZE).any() or len(np.unique(coords, axis=0)) != len(coords)):
            raise ValueError("Eye edits must address distinct RGBA pixels inside the fitted atlas")
        x, y = coords.T
        textures = {}
        for stage in EYE_STAGES:
            color = edits[stage.lower()]
            if color.dtype != np.uint8 or color.shape != (len(coords), 3):
                raise ValueError("Eye states must provide one RGB value per edited texel")
            result = pixels.copy()
            result[y, x, :3] = color
            textures[stage] = raw[:ATLAS_HEADER] + result.tobytes()
    if len({sha256(raw).digest() for raw in textures.values()}) != len(EYE_STAGES):
        raise ValueError("The accepted eye phases must have distinct atlas data")
    return textures


def change_display_atlas(raw, old_list, new_list, old_texture, new_texture):
    """Rebind texture and marker hashes without editing vertices or commands."""
    if len(raw) < 112 or raw[:64] != o2r._header(o2r.T_ODLT) or raw[64] != o2r.UCODE_F3DEX2:
        raise ValueError(f"Expected a fitted F3DEX2 display list at {old_list}")
    output = bytearray(raw)
    offset = 72
    counts = {o2r.G_MARKER: 0, o2r.G_SETTIMG_OTR_HASH: 0}
    paths = {o2r.G_MARKER: (old_list, new_list), o2r.G_SETTIMG_OTR_HASH: (old_texture, new_texture)}
    wide = {o2r.G_MARKER, o2r.G_SETTIMG_OTR_HASH, o2r.G_DL_OTR_HASH, o2r.G_VTX_OTR_HASH}
    while offset < len(raw):
        op = raw[offset + 3]
        length = 16 if op in wide else 8
        if offset + length > len(raw):
            raise ValueError(f"Truncated display list at {old_list}")
        if op in paths:
            original, replacement = paths[op]
            high, low = struct.unpack_from("<II", raw, offset + 8)
            if high << 32 | low != o2r.crc64(original):
                raise ValueError(f"Unexpected resource hash in {old_list}")
            target = o2r.crc64(replacement)
            struct.pack_into("<II", output, offset + 8, target >> 32, target & 0xFFFFFFFF)
            counts[op] += 1
        offset += length
        if op == o2r.G_ENDDL:
            break
    if offset != len(raw) or op != o2r.G_ENDDL or set(counts.values()) != {1}:
        raise ValueError(f"Expected one model texture and a complete list at {old_list}")
    return bytes(output)


def emit_eye_stage(base, root, path, atlas, limb_count, matrix_count):
    texture = f"{root}/Textures/Diffuse"
    stage_texture = f"{path}/Textures/Diffuse"
    records = {stage_texture: atlas, f"{path}/Skel/Skin/Palette": base[f"{root}/Skel/Skin/Palette"]}
    limb_paths = []
    for index in range(limb_count):
        suffix = f"Limb{index:02d}"
        source_limb = f"{root}/Rig/{suffix}"
        target_limb = f"{path}/Rig/{suffix}"
        fields, near, far = read_limb(base[source_limb])
        if far or (near and near != f"{root}/Body/{suffix}"):
            raise ValueError("Unexpected fitted Standard Flex limb")
        target_body = f"{path}/Body/{suffix}" if near else ""
        records[target_limb] = o2r.build_limb(fields[:3], fields[3], fields[4], target_body,
                                                limb_type=o2r.LIMB_STANDARD)
        limb_paths.append(target_limb)
        if near:
            for tail in (f"Body/{suffix}", f"Skel/Skin/Limbs/{suffix}"):
                original, revised = f"{root}/{tail}", f"{path}/{tail}"
                records[revised] = change_display_atlas(base[original], original, revised, texture, stage_texture)
    records[f"{path}/Skel"] = o2r.build_skeleton(limb_paths, limb_type=o2r.LIMB_STANDARD,
                                                   dlist_count=matrix_count)
    return records


class PrivateReadback(Archive):
    def __init__(self, candidate):
        self.candidate = candidate
        self.hashes = {o2r.crc64(name): name for name in candidate.namelist()}
        if len(self.hashes) != len(candidate.namelist()):
            raise ValueError("Duplicate O2R path or resource hash")
        self.vertices, self.textures = {}, {}

    def read(self, name):
        return self.candidate.read(name.removeprefix("__OTR__"))

    def skin(self, rig):
        return self.palette


def inspect_stage(stage, archive, native, slot, fitted):
    from fit_shopkeepers import read_rig

    rig, _ = read_rig(native, slot)
    skeleton = archive.read(f"{stage}/Skel")
    limb_count = len(rig.limbs)
    if skeleton[:64] != o2r._header(o2r.T_OSKL) or struct.unpack_from("<bbIIbI", skeleton, 64) != (
            o2r.SKEL_FLEX, o2r.LIMB_STANDARD, limb_count, rig.dlist_count, o2r.LIMB_STANDARD, limb_count):
        raise ValueError("The stage skeleton is incompatible with the stock Trading Post actor")
    archive.palette = decode_skin(archive.read(f"{stage}/Skel/Skin/Palette"))
    offset = 79
    drawables = []
    for index, limb in enumerate(rig.limbs):
        name, offset = read_string(skeleton, offset)
        tail = f"Limb{index:02d}"
        if name != f"{stage}/Rig/{tail}":
            raise ValueError("Stage skeleton resolved the wrong limb")
        original, _, _ = read_limb(fitted[f"{slot.root}/Rig/{tail}"])
        fields, near, far = read_limb(archive.read(name))
        if fields != original or fields[3:] != (limb.child, limb.sibling) or far:
            raise ValueError("Stage changes the accepted joint layout or translation")
        limb.x, limb.y, limb.z = fields[:3]
        if near != (f"{stage}/Body/{tail}" if limb.dlist else ""):
            raise ValueError("Stage limb resolves the wrong fallback display list")
        if near:
            drawables.append((index, tail, near))
    if offset != len(skeleton) or len(drawables) != rig.dlist_count:
        raise ValueError("Stage skeleton has trailing bytes or missing drawables")
    rig.pose(rig.frames[0])
    geometry = {"rigid": sha256(), "weighted": sha256()}
    triangles = {"rigid": 0, "weighted": 0}
    for index, tail, rigid in drawables:
        for variant, path in (("rigid", rigid), ("weighted", f"{stage}/Skel/Skin/Limbs/{tail}")):
            part = archive.geometry(path, rig, index)
            if part["textures"] and set(part["textures"]) != {f"{stage}/Textures/Diffuse"}:
                raise ValueError(f"{variant} geometry is bound to the wrong blink texture")
            for name in PART_KEYS:
                geometry[variant].update(part[name])
            triangles[variant] += len(part["faces"])
    if triangles["rigid"] != triangles["weighted"] or not triangles["weighted"]:
        raise ValueError("Rigid fallback and weighted pass cover different surfaces")
    return rig, triangles, {key: value.hexdigest() for key, value in geometry.items()}


def verify_archive(path, stage_textures, motions, native, slot, fitted):
    with ZipFile(path) as output:
        if output.testzip() is not None or any(not key.startswith(slot.root + "/") for key in output.namelist()):
            raise ValueError("Archive failed CRC check or escaped the actor's private namespace")
        texture = f"{slot.root}/Textures/Diffuse"
        if any(output.read(name) != raw for name, raw in fitted.items() if name != texture):
            raise ValueError("Archive modified the accepted base rig or geometry")
        archive = PrivateReadback(output)
        expected_geometry = None
        digests = {}
        for eye, suffix in EYE_STAGES.items():
            stage = slot.root + suffix
            rig, triangles, geometry = inspect_stage(stage, archive, native, slot, fitted)
            if expected_geometry is None:
                expected_geometry = geometry
            if expected_geometry != geometry:
                raise ValueError("A blink stage differs in its geometry, normals, UVs or flex-matrix order")
            raw = archive.read(f"{stage}/Textures/Diffuse")
            if raw != stage_textures[eye]:
                raise ValueError("Blink texture does not round-trip exactly")
            digests[eye] = sha256(raw[ATLAS_HEADER:]).hexdigest()

        for name, frames in motions.items():
            raw = archive.read(f"{slot.root}/Motion/{name}")
            restored = read_motion(raw, frames.shape)
            if not np.array_equal(restored, frames):
                raise ValueError(f"{name} did not preserve the approved joint samples")
            for frame in restored:
                rig.pose(frame)
                matrices = archive.matrices(rig)
                if not np.isfinite(matrices).all():
                    raise ValueError(f"{name} produced a nonfinite flex matrix")
    return {
        "resource_count": len(archive.hashes),
        "triangles_per_eye_stage": triangles,
        "geometry_digest": expected_geometry,
        "eye_atlas_sha256": digests,
        "motion": {name: {"frames": len(data), "joints": data.shape[1]} for name, data in motions.items()},
        "archive_sha256": digest(path),
        "archive_bytes": path.stat().st_size,
    }


def write_candidate(path, records, stages, motions, native, slot, fitted):
    with TemporaryDirectory(prefix="trading-post-o2r-", dir=path.parent) as scratch:
        pending = Path(scratch) / path.name
        with ZipFile(pending, "w", compression=ZIP_DEFLATED, compresslevel=7) as output:
            for name, data in sorted(records.items()):
                entry = ZipInfo(name, ARCHIVE_DATE)
                entry.compress_type = ZIP_DEFLATED
                entry.external_attr = 0o100644 << 16
                output.writestr(entry, data, compresslevel=7)
        result = verify_archive(pending, stages, motions, native, slot, fitted)
        pending.replace(path)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fit", type=Path, required=True)
    parser.add_argument("--purah-fit", type=Path, required=True)
    parser.add_argument("--purah-review", type=Path, required=True)
    parser.add_argument("--poses", type=Path, required=True)
    parser.add_argument("--eyes", type=Path, required=True)
    parser.add_argument("--breathing", type=Path, required=True)
    parser.add_argument("--native", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    sys.path.insert(0, str(args.fit.resolve()))
    from fit_shopkeepers import SLOTS, read_rig

    if digest(args.native) != HOST_SHA256:
        raise ValueError("Use the verified Majora's Mask archive from the Trading Post fit")
    pose_digest = digest(args.poses)
    args.output.mkdir(parents=True, exist_ok=True)
    with (ZipFile(args.native) as native, ZipFile(args.poses) as poses, ZipFile(args.eyes) as eyes,
          ZipFile(args.breathing) as breathing, ZipFile(args.purah_review) as shoulders):
        eye_report = json.loads(eyes.read("eye_pass_evidence.json"))
        breath_report = json.loads(breathing.read("breathing_evidence.json"))
        purah_report = json.loads(shoulders.read("shoulder_evidence.json"))
        if eye_report["poses_sha256"] != pose_digest or breath_report["base_poses_sha256"] != pose_digest:
            raise ValueError("The eye and breathing drafts need the accepted base poses")
        waiting = poses.read("Purah_Waiting.animation")
        if sha256(waiting).hexdigest() != purah_report["waiting_sha256"]:
            raise ValueError("Purah's fitted shoulders need the accepted waiting clip")
        motions = [
            {"Idle": animation_frames(waiting)},
            {name: animation_frames(breathing.read(file + ".animation"))
             for name, file in (("Idle", "Irene_Sleepy"), ("Notice", "Irene_Notice"))},
        ]
        irene = motions[1]
        if not np.array_equal(irene["Notice"][[0, -1]], irene["Idle"][[0, 0]]):
            raise ValueError("Irene's notice boundaries must join the breathing loop")
        expected_shapes = [{"Idle": (24, 18, 3)}, {"Idle": (64, 16, 3), "Notice": (72, 16, 3)}]
        fit_digests = [purah_report["replay"]["paletted_resource_digest"], IRENE_FIT_SHA256]
        summary = {"source_base": BASE, "host_sha256": HOST_SHA256,
                   "drafts": {path.name: digest(path) for path in (
                       args.purah_review, args.poses, args.eyes, args.breathing)}, "archives": {}}
        for slot, fit, clips, expected, fit_sha in zip(SLOTS, (args.purah_fit, args.fit), motions,
                                                       expected_shapes, fit_digests, strict=True):
            root = slot.root
            fitted = read_catalog(fit / "draft_resources" / slot.name, root)
            fit_digest = catalog_digest(fitted)
            if fit_digest != fit_sha:
                raise ValueError(f"{slot.name}'s resource catalog differs from the reviewed fit")
            if {key: data.shape for key, data in clips.items()} != expected:
                raise ValueError(f"{slot.name}'s motion must match the agreed native channel layout")
            rig, _ = read_rig(native, slot)
            texture = f"{root}/Textures/Diffuse"
            stages = apply_eyes(fitted[texture], eyes.read(f"{slot.name}_Eye_States.npz"),
                               eye_report[slot.name]["atlas_sha256"])
            resources = dict(fitted)
            resources[texture] = stages["Open"]
            for eye in ("Half", "Closed"):
                resources.update(emit_eye_stage(fitted, root, root + EYE_STAGES[eye], stages[eye],
                                                len(rig.limbs), rig.dlist_count))
            resources.update({f"{root}/Motion/{name}": motion_resource(frames)
                              for name, frames in clips.items()})
            filename = f"Trading_Post_{slot.name}.o2r"
            output = args.output / filename
            proof = write_candidate(output, resources, stages, clips, native, slot, fitted)
            summary["archives"][filename] = {"fitted_catalog_sha256": fit_digest, **proof}
        (args.output / "trading_post_archive_readback.json").write_text(
            json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
