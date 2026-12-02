"""Recover a DynOS geometry layout and its material-tagged, joint-local triangles."""
from collections import defaultdict
from dataclasses import dataclass, field
import math

import numpy as np

from dynos_actor import Pointer


def short(value):
    return ((value & 0xFFFF) ^ 0x8000) - 0x8000


@dataclass
class GeoNode:
    opcode: int
    parameter: int = 0
    argument: int = 0
    payload: list = field(default_factory=list)
    children: list = field(default_factory=list)


GEO_WORDS = {
    0x00: 1, 0x02: 1, 0x0B: 0, 0x0C: 0, 0x0D: 1, 0x0E: 1,
    0x13: 2, 0x15: 1, 0x16: 1, 0x18: 1, 0x1C: 2,
    0x1E: 1, 0x1F: 3, 0x20: 0, 0x21: 1,
}
WING_DISPLAY_LISTS = {'mario_000_displaylist_001_mesh', 'mario_000_displaylist_002_mesh'}


def parse_geometry(actor, layout):
    root = GeoNode(-1)
    parents = [root]
    words = actor.geometry[layout]
    index = 0
    while index < len(words):
        command = words[index]
        opcode = command & 255
        param = command >> 8 & 255
        arg = short(command >> 16)
        index += 1
        if opcode in (1, 3):  # END / RETURN
            break
        if opcode == 4:  # OPEN_NODE
            parents.append(parents[-1].children[-1])
            continue
        if opcode == 5:  # CLOSE_NODE
            assert len(parents) > 1, layout
            parents.pop()
            continue
        if opcode == 0x10:
            size = (3, 1, 1, 0)[param >> 4 & 3] + bool(param & 0x80)
        elif opcode in (0x11, 0x12, 0x14):
            size = 1 + bool(param & 0x80)
        elif opcode == 0x1D:
            size = (3 if param & 0x40 else 1) + bool(param & 0x80)
        else:
            size = GEO_WORDS[opcode]
        payload = words[index:index + size]
        assert len(payload) == size, layout
        node = GeoNode(opcode, param, arg, payload)
        parents[-1].children.append(node)
        index += size
    assert index == len(words) and len(parents) == 1, layout
    return root


def rotation_matrix(x, y, z):
    sx, sy, sz = (math.sin(math.radians(v)) for v in (x, y, z))
    cx, cy, cz = (math.cos(math.radians(v)) for v in (x, y, z))
    rx = np.array(((1, 0, 0), (0, cx, -sx), (0, sx, cx)))
    ry = np.array(((cy, 0, sy), (0, 1, 0), (-sy, 0, cy)))
    rz = np.array(((cz, -sz, 0), (sz, cz, 0), (0, 0, 1)))
    return ry @ rx @ rz


def local_transform(node):
    matrix = np.eye(4)
    opcode = node.opcode
    if opcode in (0x11, 0x13, 0x14):
        matrix[:3, 3] = [node.argument, short(node.payload[0]), short(node.payload[0] >> 16)]
    elif opcode == 0x12:
        matrix[:3, :3] = rotation_matrix(node.argument, short(node.payload[0]), short(node.payload[0] >> 16))
    elif opcode == 0x10:
        assert node.parameter >> 4 & 3 == 0, node
        a, b, c = node.payload[:3]
        matrix[:3, 3] = [short(a), short(a >> 16), short(b)]
        matrix[:3, :3] = rotation_matrix(short(b >> 16), short(c), short(c >> 16))
    elif opcode == 0x1D:
        values = node.payload[:3] if node.parameter & 0x40 else [node.payload[0]] * 3
        matrix[:3, :3] = np.diag(np.array(values) / 65536.0)
    return matrix


@dataclass
class Joint:
    parent: int
    matrix: np.ndarray
    source: str
    animated: bool


@dataclass(frozen=True)
class Material:
    name: str
    texture: str | None
    tile_size: tuple[int, int]
    texgen: bool
    texture_scale: tuple[int, int]
    color: tuple[int, int, int]


@dataclass
class Mesh:
    joints: list = field(default_factory=list)
    transforms: list = field(default_factory=list)
    faces: dict = field(default_factory=lambda: defaultdict(list))
    switches: dict = field(default_factory=dict)


def assemble(actor, layout='mario_geo', choices=None, wing_cap=False):
    """Compile selected switch branches. Retain the joint recorded by each VTX load."""
    choices = choices or {}
    parsed = {name: parse_geometry(actor, name) for name in actor.geometry}
    mesh = Mesh([Joint(-1, np.eye(4), layout, False)], [np.eye(4)])
    cache = {}
    material_name = ''
    texture = None
    lighting = None
    texture_size = (1, 1)
    texture_scale = (65535, 65535)
    texgen = False
    combiner = None

    def add_joint(parent, matrix, source, animated):
        mesh.joints.append(Joint(parent, matrix, source, animated))
        mesh.transforms.append(mesh.transforms[parent] @ matrix)
        return len(mesh.joints) - 1

    def display_list(label, joint):
        nonlocal material_name, texture, lighting, texture_size, texture_scale, texgen, combiner
        if label.startswith('mat_') and not label.startswith('mat_revert_'):
            material_name = label.removeprefix('mat_').removeprefix('mario_mario_')
            texture = None
            lighting = None
        for word, arg in actor.display_lists[label]:
            opcode = word >> 24
            if opcode == 0xDE:
                assert isinstance(arg, Pointer) and arg.offset == 0
                display_list(arg.name, joint)
                if word & 0x10000:  # branch rather than call
                    return
            elif opcode == 0xDF:
                return
            elif opcode == 1:
                count = word >> 12 & 255
                start = (word >> 1 & 127) - count
                vertices = actor.vertex_arrays[arg.name]
                assert 0 <= start < start + count <= 64 and 0 <= arg.offset <= len(vertices) - count
                cache.update((start + i, (joint, arg.name, arg.offset + i)) for i in range(count))
            elif opcode in (5, 6):
                rgb = tuple(actor.lights[lighting][8:11]) if lighting else (255, 255, 255)
                if combiner == 0xFFFE7B3D:  # SHADE
                    assert texture is None and lighting is not None, (label, material_name)
                else:
                    assert texture in actor.textures, (label, material_name, texture, hex(combiner))
                mat = Material(material_name, texture, texture_size if texture else (1, 1), texgen and bool(texture),
                               texture_scale if texture else (65535, 65535), rgb)
                packets = (word,) if opcode == 5 else (word, arg)
                for packet in packets:
                    tri = tuple(cache[packet >> bit & 127] for bit in (17, 9, 1))
                    mesh.faces[mat].append(tri)
            elif opcode == 0xD9:
                texgen = (texgen and bool(word & 0x40000)) or bool(arg & 0x40000)
            elif opcode == 0xD7:
                texture_scale = (arg >> 16, arg & 0xFFFF)
            elif opcode == 0xFD:
                texture = arg.name
            elif opcode == 0xDC:
                lighting = arg.name
            elif opcode == 0xF2:
                texture_size = ((arg >> 14 & 1023) + 1, (arg >> 2 & 1023) + 1)
            elif opcode == 0xFC:
                combiner = arg
            elif opcode not in (0xDB, 0xE2, 0xE6, 0xE7, 0xE8, 0xF4, 0xF5, 0xFB):
                raise ValueError(f'Unhandled graphics command {word:08x} in {label}')
        raise ValueError(f'Missing display-list terminator in {label}')

    switch_counts = defaultdict(int)

    def walk(node, parent, source):
        opcode = node.opcode
        if opcode in (0, 2):
            branch = node.payload[0].name
            walk(parsed[branch], parent, branch)
        elif opcode in (0x10, 0x11, 0x12, 0x13, 0x14, 0x1D):
            dl = node.payload[-1]
            matrix = local_transform(node)
            if opcode == 0x13 or not np.array_equal(matrix, np.eye(4)):
                parent = add_joint(parent, matrix, dl.name if isinstance(dl, Pointer) else source, opcode == 0x13)
            if isinstance(dl, Pointer):
                display_list(dl.name, parent)
        elif opcode == 0x15:
            label = node.payload[0].name
            if wing_cap or label.partition('_mat_override_')[0] not in WING_DISPLAY_LISTS:
                display_list(label, parent)
        elif opcode == 0x0E:
            function = node.payload[0][1]
            occurrence = switch_counts[function]
            switch_counts[function] += 1
            key = function, occurrence
            mesh.switches[key] = len(node.children)
            walk(node.children[choices.get(key, 0)], parent, source)
            return
        for child in node.children:
            walk(child, parent, source)

    walk(parsed[layout], 0, layout)
    return mesh
