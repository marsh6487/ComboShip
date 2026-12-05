"""Pack an approved Render96 GLB handoff for ComboShip's Mario skin renderer.

Requires NumPy and Pillow. The archive stores only the model and its textures.
"""

import argparse
from collections.abc import Iterator
from dataclasses import dataclass
import hashlib
import io
import json
from pathlib import Path
import struct
import zipfile

import numpy as np
from PIL import Image

from dynos_actor import Actor, read_actor
from dynos_geometry import Material, Mesh, assemble


GLB_ENTRY = "Render96_Mario_Mode.glb"
MODEL_ENTRY = "mario_skin/mesh"
EYE_ENTRY = "mario_skin/eyes"
ACTOR_ENTRY = "source/mario_geo.bin"
NATIVE_JOINT_COUNT = 20
POSITION_PRECISION = 16
TEXCOORD_PRECISION = 32
MAX_BATCH_VERTICES = 32
MAX_BATCH_TRIANGLES = 255
HEADER = struct.Struct("<4sIIIII")
MATERIAL = struct.Struct("<II")
BATCH = struct.Struct("<IIIHH")
VERTEX = struct.Struct("<hhhhhBBBB")
TRIANGLE = struct.Struct("<BBB")

BODY_VARIANTS = {
    "capless": {"capless": True},
    "metal": {"metal": True},
    "metal_capless": {"metal": True, "capless": True},
    "wing": {"wing": True},
    "metal_wing": {"metal": True, "wing": True},
    "fire_capless": {"fire": True, "capless": True},
}
LOOSE_CAPS = {
    "loose_cap": "marios_cap_geo",
    "loose_metal": "marios_metal_cap_geo",
    "loose_wing": "marios_wing_cap_geo",
    "loose_metal_wing": "marios_winged_metal_cap_geo",
    "loose_fire": "marios_cap_geo",
}


class Glb:
    def __init__(self, data: bytes):
        if len(data) < 28 or struct.unpack_from("<4sII", data) != (b"glTF", 2, len(data)):
            raise ValueError("invalid glTF 2.0 header")

        json_size, json_type = struct.unpack_from("<I4s", data, 12)
        bin_header = 20 + json_size
        if json_type != b"JSON" or bin_header + 8 > len(data):
            raise ValueError("invalid GLB JSON chunk")
        bin_size, bin_type = struct.unpack_from("<I4s", data, bin_header)
        if bin_type != b"BIN\0" or bin_header + 8 + bin_size != len(data):
            raise ValueError("invalid GLB binary chunk")

        self.document = json.loads(data[20:bin_header])
        declared_size = self.document["buffers"][0]["byteLength"]
        if not 0 <= bin_size - declared_size <= 3:
            raise ValueError("invalid GLB buffer length")
        self.data = memoryview(data)[bin_header + 8 : bin_header + 8 + declared_size]

    def view(self, view_index: int) -> memoryview:
        view = self.document["bufferViews"][view_index]
        offset = view.get("byteOffset", 0)
        length = view["byteLength"]
        if view["buffer"] != 0 or not 0 <= offset <= offset + length <= len(self.data):
            raise ValueError("GLB buffer view is out of range")
        return self.data[offset : offset + length]

    def accessor(self, index: int, kind: str, component: int, width: int, dtype: str) -> np.ndarray:
        accessor = self.document["accessors"][index]
        view_index = accessor["bufferView"]
        offset = accessor.get("byteOffset", 0)
        count = accessor["count"]
        data = self.view(view_index)
        size = np.dtype(dtype).itemsize * width * count
        if (accessor["type"] != kind or accessor["componentType"] != component or accessor.get("normalized") or
                "sparse" in accessor or "byteStride" in self.document["bufferViews"][view_index] or count <= 0 or
                not 0 <= offset <= offset + size <= len(data)):
            raise ValueError(f"unsupported or out-of-range GLB accessor {index}")
        return np.frombuffer(data, dtype=dtype, count=count * width, offset=offset).reshape(count, width)


@dataclass(frozen=True)
class SkinMaterial:
    width: int
    height: int
    pixels: bytes
    rgb: np.ndarray
    unlit: bool


def texture_pixels(image: Image.Image) -> tuple[int, int, bytes]:
    width, height = image.size
    if any(not 1 <= size <= 512 or size & (size - 1) for size in (width, height)):
        raise ValueError("Mario skin textures require power-of-two dimensions up to 512 pixels")
    rgba = image.convert("RGBA")
    if rgba.getextrema()[3] != (255, 255):
        raise ValueError("Mario skin textures must be opaque")
    return width, height, rgba.tobytes()


def fire_texture(image: Image.Image, material: str) -> Image.Image:
    if material not in ("overalls", "shirt", "hat", "mario_cap_shirt"):
        return image
    # Retain the original shading and texture detail under the Fire palette.
    rgba = np.array(image.convert("RGBA"))
    lightness = rgba[:, :, :3].max(axis=2, keepdims=True)
    palette = (1.0, 0.16, 0.12) if material == "overalls" else (1.0, 1.0, 1.0)
    rgba[:, :, :3] = np.rint(lightness * palette).astype(np.uint8)
    return Image.fromarray(rgba)


def read_material(glb: Glb, source: dict, fire: bool) -> SkinMaterial:
    pbr = source["pbrMetallicRoughness"]
    color = np.asarray(pbr.get("baseColorFactor", [1, 1, 1, 1]), dtype=np.float64)
    if (color.shape != (4,) or not np.isfinite(color).all() or np.any((color < 0) | (color > 1)) or color[3] != 1 or
            source.get("alphaMode", "OPAQUE") != "OPAQUE"):
        raise ValueError("the Mario skin renderer requires opaque materials")

    # The GLB factor is linear and the vertex colors modulate sRGB console textures.
    linear = color[:3]
    rgb = np.where(linear <= 0.0031308, linear * 12.92, 1.055 * linear ** (1 / 2.4) - 0.055)
    unlit = "KHR_materials_unlit" in source.get("extensions", {})
    texture = pbr.get("baseColorTexture")
    if texture is None:
        return SkinMaterial(0, 0, b"", rgb, unlit)

    doc = glb.document
    texture_def = doc["textures"][texture["index"]]
    sampler = doc["samplers"][texture_def["sampler"]]
    if (texture.get("texCoord", 0) != 0 or texture.get("extensions") or sampler.get("wrapS", 10497) != 10497 or
            sampler.get("wrapT", 10497) != 10497):
        raise ValueError("Mario skin textures require TEXCOORD_0 with repeat wrapping")
    image_def = doc["images"][texture_def["source"]]
    with Image.open(io.BytesIO(glb.view(image_def["bufferView"]))) as source_image:
        image = fire_texture(source_image, source["name"].lower()) if fire else source_image
        return SkinMaterial(*texture_pixels(image), rgb, unlit)


def quaternion_matrix(rotation: list) -> np.ndarray:
    q = np.asarray(rotation, dtype=np.float64)
    if q.shape != (4,) or not np.isfinite(q).all() or not np.isclose(np.linalg.norm(q), 1):
        raise ValueError("invalid wrist quaternion")
    x, y, z, w = q / np.linalg.norm(q)
    return np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ])


def read_inverse_bind(glb: Glb, skin: dict) -> np.ndarray:
    inverse_bind = glb.accessor(skin["inverseBindMatrices"], "MAT4", 5126, 16, "<f4")
    if len(inverse_bind) != len(skin["joints"]) or not np.isfinite(inverse_bind).all():
        raise ValueError("invalid Mario inverse bind matrices")
    # GLB stores column-major matrices. They undo the preview pose and its 0.25 actor scale.
    local_from_bind = inverse_bind.astype(np.float64).reshape(-1, 4, 4).transpose(0, 2, 1)
    if not np.allclose(local_from_bind[:, 3, :], [0, 0, 0, 1]):
        raise ValueError("Mario inverse bind matrices must be affine")
    return local_from_bind


def read_skin(glb: Glb, skin_index: int) -> tuple[np.ndarray, np.ndarray]:
    skin = glb.document["skins"][skin_index]
    local_from_bind = read_inverse_bind(glb, skin)
    native_joints = []
    for index, node_index in enumerate(skin["joints"]):
        joint = glb.document["nodes"][node_index]
        native_joints.append(joint.get("extras", {}).get("nativeAnimationJoint", -1))
        if joint["name"] in ("Hand L", "Hand R"):
            # Carry the accepted wrist correction into the runtime model once, in joint-local space.
            local_from_bind[index, :3, :] = quaternion_matrix(joint["rotation"]) @ local_from_bind[index, :3, :]
    if sorted(j for j in native_joints if j != -1) != list(range(NATIVE_JOINT_COUNT)):
        raise ValueError("expected the 20 native Mario animation joints")
    return np.asarray(native_joints), local_from_bind


def pack_vertices(local: np.ndarray, normals: np.ndarray, uv: np.ndarray, joints: np.ndarray,
                  material: SkinMaterial) -> np.ndarray:
    position_fixed = np.rint(local * POSITION_PRECISION)
    uv_fixed = np.rint(uv * np.array([material.width, material.height]) * TEXCOORD_PRECISION)
    if any(np.any((values < -32768) | (values > 32767)) for values in (position_fixed, uv_fixed)):
        raise ValueError("Mario skin position or UV does not fit its fixed-point field")

    # Bake the review's key light for smooth shade colors on the native display list.
    # The textured unlit materials already carry their lighting in the matcap pixels.
    shade = np.ones(len(local))
    if not material.unlit:
        light = np.array([-0.45, 0.70, 0.62])
        shade = 0.32 + 0.68 * np.clip(normals @ (light / np.linalg.norm(light)), 0, 1)
    rgb = np.rint(shade[:, None] * material.rgb * 255)
    return np.column_stack((position_fixed, uv_fixed, joints, rgb)).astype(np.int32)


def read_primitive(glb: Glb, source: dict, material: SkinMaterial, native_joints: np.ndarray,
                   local_from_bind: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    if source.get("mode", 4) != 4:
        raise ValueError("Mario skin primitives must use triangles")
    attr = source["attributes"]
    positions = glb.accessor(attr["POSITION"], "VEC3", 5126, 3, "<f4")
    normals = glb.accessor(attr["NORMAL"], "VEC3", 5126, 3, "<f4")
    uv = glb.accessor(attr["TEXCOORD_0"], "VEC2", 5126, 2, "<f4")
    joints = glb.accessor(attr["JOINTS_0"], "VEC4", 5123, 4, "<u2")[:, 0]
    weights = glb.accessor(attr["WEIGHTS_0"], "VEC4", 5126, 4, "<f4")
    faces = glb.accessor(source["indices"], "SCALAR", 5125, 1, "<u4").reshape(-1, 3)
    if not all(len(data) == len(positions) for data in (normals, uv, joints, weights)):
        raise ValueError("Mario skin vertex attributes have inconsistent lengths")
    if not all(np.isfinite(data).all() for data in (positions, normals, uv)):
        raise ValueError("Mario skin vertex attributes must be finite")
    if faces.max() >= len(positions) or joints.max() >= len(native_joints):
        raise ValueError("Mario skin index is out of range")
    if not np.all(weights == [1, 0, 0, 0]) or np.any(native_joints[joints] < 0):
        raise ValueError("each Mario skin vertex needs one native joint")

    transforms = local_from_bind[joints]
    local = np.einsum("nij,nj->ni", transforms[:, :3, :3], positions) + transforms[:, :3, 3]
    return pack_vertices(local, normals, uv, native_joints[joints], material), faces


def batch_faces(faces: np.ndarray) -> Iterator[list[tuple[int, int, int]]]:
    indices = set()
    triangles = []
    for face in faces:
        triangle = tuple(int(i) for i in face)
        additions = set(triangle) - indices
        if len(indices) + len(additions) > MAX_BATCH_VERTICES or len(triangles) >= MAX_BATCH_TRIANGLES:
            yield triangles
            triangles = []
            indices.clear()
        indices.update(triangle)
        triangles.append(triangle)
    if triangles:
        yield triangles


def pack_mesh(materials: list[SkinMaterial], primitives: Iterator[tuple[int, np.ndarray, np.ndarray]]) -> tuple[bytes, dict]:
    batch_data = bytearray()
    vertex_data = bytearray()
    triangle_data = bytearray()
    for material_index, vertices, faces in primitives:
        for triangles in batch_faces(faces):
            # Each matrix applies to a contiguous run of vertices with the same joint.
            slots = sorted({i for triangle in triangles for i in triangle}, key=lambda i: (vertices[i, 5], i))
            batch_data.extend(BATCH.pack(material_index, len(vertex_data) // VERTEX.size,
                                         len(triangle_data) // TRIANGLE.size, len(slots), len(triangles)))
            by_index = {i: slot for slot, i in enumerate(slots)}
            for i in slots:
                vertex_data.extend(VERTEX.pack(*vertices[i]))
            for a, b, c in triangles:
                triangle_data.extend(TRIANGLE.pack(by_index[a], by_index[b], by_index[c]))

    counts = dict(materials=len(materials), batches=len(batch_data) // BATCH.size,
                  vertices=len(vertex_data) // VERTEX.size, triangles=len(triangle_data) // TRIANGLE.size)
    if not all(counts.values()):
        raise ValueError("the Mario skin mesh is empty")
    payload = b"".join((
        HEADER.pack(b"MSKN", 1, counts["materials"], counts["batches"], counts["vertices"], counts["triangles"]),
        b"".join(MATERIAL.pack(material.width, material.height) for material in materials),
        batch_data, vertex_data, triangle_data,
        b"".join(material.pixels for material in materials),
    ))
    return payload, counts


def build_payload(glb: Glb, fire: bool = False) -> tuple[bytes, dict]:
    doc = glb.document
    mesh_node, = [node for node in doc["nodes"] if "mesh" in node]
    if set(mesh_node) & {"matrix", "rotation", "translation", "scale"}:
        raise ValueError("the skinned Mario mesh must have an identity local transform")
    native_joints, local_from_bind = read_skin(glb, mesh_node["skin"])
    materials = [read_material(glb, source, fire) for source in doc["materials"]]

    def primitives():
        for primitive in sorted(doc["meshes"][mesh_node["mesh"]]["primitives"], key=lambda part: part["material"]):
            material_index = primitive["material"]
            vertices, faces = read_primitive(glb, primitive, materials[material_index], native_joints, local_from_bind)
            yield material_index, vertices, faces

    return pack_mesh(materials, primitives())


def read_dynos_material(actor: Actor, source: Material, fire: bool) -> SkinMaterial:
    rgb = np.asarray(source.color, dtype=np.float64) / 255
    if not source.texture:
        return SkinMaterial(0, 0, b"", rgb, False)
    image = actor.textures[source.texture]
    if fire:
        image = fire_texture(image, source.name)
    # Textured DynOS materials provide their own base color as in the accepted GLB.
    return SkinMaterial(*texture_pixels(image), np.ones(3), source.texgen)


def pack_eyes(actor: Actor) -> tuple[bytes, dict]:
    frames = [texture_pixels(actor.textures[f"mario_mario_eye_{pose}_rgba32"])
              for pose in ("open", "halfopen", "closed")]
    width, height, _ = frames[0]
    if width < 4 or any((w, h) != (width, height) for w, h, _ in frames):
        raise ValueError("the source eye textures must use the same RGBA32 tile dimensions")
    payload = struct.pack("<4sIII", b"MSKE", 1, width, height) + b"".join(pixels for _, _, pixels in frames)
    return payload, {"width": width, "height": height, "frames": len(frames)}


def transform_vertices(matrices: np.ndarray, positions: np.ndarray) -> np.ndarray:
    return np.einsum("nij,nj->ni", matrices[:, :3, :3], positions) + matrices[:, :3, 3]


def pack_dynos_mesh(actor: Actor, rig: Mesh, preview_pose: np.ndarray, runtime_pose: np.ndarray,
                   native_joints: np.ndarray, fire: bool) -> tuple[bytes, dict]:
    materials = [read_dynos_material(actor, source, fire) for source in rig.faces]

    def primitives():
        for material_index, (source, faces) in enumerate(rig.faces.items()):
            vertices = {}
            # The loose wing caps repeat some draws in the source layout. Remove identical faces
            # while keeping the first occurrence, the actual wing detail, and the original winding.
            faces = dict.fromkeys(faces)
            indices = np.array([[vertices.setdefault(key, len(vertices)) for key in face] for face in faces])
            joint = np.array([owner for owner, _, _ in vertices])
            records = np.array([actor.vertex_arrays[label][i] for _, label, i in vertices])
            reference = preview_pose[joint]
            points = transform_vertices(reference, records[:, :3])
            normals = np.einsum("nij,nj->ni", reference[:, :3, :3], records[:, 6:9])
            normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-8)
            a, b, c = (points[indices[:, i]] for i in range(3))
            face_joints = joint[indices]
            crosses_joint = np.any(face_joints[:, 1:] != face_joints[:, :1], axis=1)
            distinct = ((indices[:, 0] != indices[:, 1]) & (indices[:, 0] != indices[:, 2]) &
                        (indices[:, 1] != indices[:, 2]))
            keep = distinct & (crosses_joint | (np.linalg.norm(np.cross(b - a, c - a), axis=1) > 1e-12))
            tile = np.asarray(source.tile_size)
            if source.texgen:
                uv = (normals[:, :2] + 1) / 4 * np.asarray(source.texture_scale) / (32 * tile)
                uv = np.clip(uv, 0.5 / tile, 1 - 0.5 / tile)
            else:
                uv = records[:, 4:6] / (32 * tile)
            local = transform_vertices(runtime_pose[joint], records[:, :3])
            if np.any(native_joints[joint] < 0):
                raise ValueError("DynOS geometry references an unmapped Mario joint")
            packed = pack_vertices(local, normals, uv, native_joints[joint], materials[material_index])
            yield material_index, packed, indices[keep]

    return pack_mesh(materials, primitives())


def pack_body_variant(glb: Glb, actor: Actor, *, capless=False, metal=False, wing=False,
                      fire=False) -> tuple[bytes, dict]:
    # Cap effect and cap-on/off are distinct switches in the uploaded Mario graph.
    rig = assemble(actor, choices={(7, 0): 2 if metal else 0, (8, 0): int(capless)}, wing_cap=wing)
    skin, = glb.document["skins"]
    if len(rig.joints) != len(skin["joints"]):
        raise ValueError("DynOS variant joint count differs from the accepted GLB")
    preview_pose = np.linalg.inv(read_inverse_bind(glb, skin))
    runtime_pose = np.repeat(np.eye(4)[None, :, :], len(rig.joints), axis=0)
    native_joints = []
    next_joint = 0
    for index, (joint, node_index) in enumerate(zip(rig.joints, skin["joints"])):
        node = glb.document["nodes"][node_index]
        extras = node["extras"]
        native = extras.get("nativeAnimationJoint", -1)
        if (native != (next_joint if joint.animated else -1) or
                not np.allclose(joint.matrix[:3, 3], extras["nativeTranslation"])):
            raise ValueError(f"DynOS variant joint order differs at {node['name']}")
        next_joint += joint.animated
        if node["name"] in ("Hand L", "Hand R"):
            runtime_pose[index, :3, :3] = quaternion_matrix(node["rotation"])
        if node["name"] in ("Wing L", "Wing R"):
            # MSKN v1 has the stock animation joints. Place the source wings rigidly on the head.
            native = native_joints[joint.parent]
            runtime_pose[index] = joint.matrix
        native_joints.append(native)
    return pack_dynos_mesh(actor, rig, preview_pose, runtime_pose, np.asarray(native_joints), fire)


def pack_loose_cap(actor: Actor, rig: Mesh, center: np.ndarray, fire: bool) -> tuple[bytes, dict]:
    # All supplied loose caps share native +Y up and +Z forward. The host supplies the fitted scale.
    if len(rig.joints) != 2 or not np.array_equal(rig.transforms[1], np.diag([0.25, 0.25, 0.25, 1])):
        raise ValueError("unexpected transform layout in DynOS loose cap")
    poses = np.repeat(np.eye(4)[None, :, :], len(rig.joints), axis=0)
    poses[:, :3, 3] = -center
    return pack_dynos_mesh(actor, rig, poses, poses, np.zeros(len(rig.joints), dtype=int), fire)


def write_archive(path: Path, entries: dict[str, bytes]) -> None:
    with zipfile.ZipFile(path, "w") as archive:
        for name, payload in entries.items():
            entry = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, payload, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)


def main() -> None:
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("source", type=Path, help="Approved Render96_Mario_Mode_Assets.zip handoff")
    cli.add_argument("output", type=Path, help="Path for Render96_Mario_Mode.o2r")
    args = cli.parse_args()
    try:
        if args.source.resolve() == args.output.resolve():
            raise ValueError("the input and output paths must differ")
        with zipfile.ZipFile(args.source) as archive:
            model = archive.read(GLB_ENTRY)
            actor_data = archive.read(ACTOR_ENTRY)
            loose_actors = {layout: read_actor(archive.read(f"source/{layout}.bin"), layout)
                            for layout in dict.fromkeys(LOOSE_CAPS.values())}
        glb = Glb(model)
        actor_hash = hashlib.sha256(actor_data).hexdigest()
        if glb.document["asset"]["extras"]["sha256"] != actor_hash:
            raise ValueError("the DynOS body does not match the accepted GLB's source hash")
        actor = read_actor(actor_data, ACTOR_ENTRY)
        entries = {}
        report = {}

        def store(name, packed_model):
            payload, counts = packed_model
            entries[name] = payload
            report[name] = {**counts, "payload_bytes": len(payload)}

        store(MODEL_ENTRY, build_payload(glb))
        for variant, switches in BODY_VARIANTS.items():
            store(f"mario_skin/{variant}", pack_body_variant(glb, actor, **switches))
        store("mario_skin/fire", build_payload(glb, fire=True))

        loose_rigs = {layout: assemble(cap, layout=layout, wing_cap=True) for layout, cap in loose_actors.items()}
        regular = loose_actors["marios_cap_geo"]
        regular_rig = loose_rigs["marios_cap_geo"]
        regular_points = np.array([regular.vertex_arrays[label][index][:3]
                                   for faces in regular_rig.faces.values() for face in faces for _, label, index in face])
        regular_bounds = [regular_points.min(axis=0), regular_points.max(axis=0)]
        center = np.mean(regular_bounds, axis=0)
        for variant, layout in LOOSE_CAPS.items():
            store(f"mario_skin/{variant}", pack_loose_cap(loose_actors[layout], loose_rigs[layout], center,
                                                          variant == "loose_fire"))
        store(EYE_ENTRY, pack_eyes(actor))
        write_archive(args.output, entries)
    except (ValueError, KeyError, IndexError, OSError, zipfile.BadZipFile, np.linalg.LinAlgError) as error:
        cli.exit(1, f"Mario skin packing failed: {error}\n")

    print(json.dumps({"glb_sha256": hashlib.sha256(model).hexdigest(),
                      "dynos_sha256": actor_hash,
                      "loose_cap_width": int(regular_bounds[1][0] - regular_bounds[0][0]),
                      "entries": report}, indent=2))


if __name__ == "__main__":
    main()
