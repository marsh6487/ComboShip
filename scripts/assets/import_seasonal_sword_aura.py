"""Extract sword-only fits from held Din aliases, including their grip matrices."""

import argparse
from collections import defaultdict
from contextlib import ExitStack
from functools import cache
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import re
from struct import unpack_from
from zipfile import ZipFile
import zlib

import numpy as np

from build_elemental_sword_aura import INPUT, clip_polygon, crc64, decode_matrix


@cache
def resource_hash(name):
    return crc64(name)


HELD = re.compile(r'gLink(?:AdultHandHoldingBrokenGiantsKnife|AdultLeftHandHolding(?:MasterSword|Bgs)|'
                  r'Child(?:LeftFistAndKokiriSword|LeftHandHoldingMasterSword)|'
                  r'HumanLeftHandHolding(?:KokiriSword|RazorSword|GildedSword|GreatFairysSword))(?:Near|Far)?DL$')


def commands(data):
    if data[4:8] != b'TLDO':
        raise ValueError('Expected a native display list')
    offset = 72
    while offset < len(data):
        w0, w1 = unpack_from('<II', data, offset)
        offset += 8
        opcode = w0 >> 24
        target = 0
        if opcode in (0x20, 0x31, 0x32, 0x33, 0x35, 0x36, 0x42):
            hi, lo = unpack_from('<II', data, offset)
            offset += 8
            target = (hi << 32) | lo
        yield opcode, w0, w1, target
        if opcode == 0xDF:
            return


class HeldMesh:
    def __init__(self, archives):
        self.resources = {name: archive for archive in archives for name in archive.namelist()}
        self.names = {resource_hash(name): name for name in self.resources}

    def read(self, name):
        return self.resources[name].read(name)

    def geometry(self, branch, matrix):
        groups, vertices, modelview = defaultdict(list), {}, [matrix]
        material = 0

        def draw(name, depth):
            nonlocal material
            if depth > 20:
                raise ValueError(f'Display list cycle at {name}')
            raw_dl = self.read(name)
            if raw_dl[4:8] != b'TLDO':
                return
            for op, w0, w1, target in commands(raw_dl):
                path = self.names.get(target)
                if op == 0x31 and path is not None:
                    draw(path, depth + 1)
                    if w0 & 0x10000:
                        return
                elif op == 0x20:
                    material = target
                elif op == 0x36 and path is not None:
                    flags = (w0 & 255) ^ 1
                    transform = decode_matrix(self.read(path))
                    transform = transform if flags & 2 else transform @ modelview[-1]
                    if flags & 1:
                        modelview.append(transform)
                    else:
                        modelview[-1] = transform
                elif op == 0xD8:
                    modelview.pop()
                elif op == 0x32 and path is not None:
                    raw = self.read(path)
                    count = (w0 >> 12) & 255
                    first = ((w0 >> 1) & 127) - count
                    if unpack_from('<I', raw, 64)[0] != 25:
                        raise ValueError(f'Unexpected vertex type for {path}')
                    for i in range(count):
                        xyz = unpack_from('<hhh', raw, 72 + w1 + i * 16)
                        vertices[first + i] = (np.array((*xyz, 1)) @ modelview[-1])[:3]
                elif op in (0x05, 0x06):
                    for packed in (w0, w1) if op == 0x06 else (w0,):
                        indices = [((packed >> shift) & 255) // 2 for shift in (16, 8, 0)]
                        if all(i in vertices for i in indices):
                            groups[material].append([vertices[i] for i in indices])
        draw(branch, 0)
        return groups

    def blade(self, root):
        registration = 0
        for op, _, _, target in commands(self.read(root)):
            path = self.names.get(target)
            if op == 0x36:
                registration = target
            elif op == 0xD8:
                registration = 0
            elif op == 0x31 and path is not None and (
                '/seasonal_equipment/' in path or '/AnatomyItem/' in path
            ):
                matrix = decode_matrix(self.read(self.names[registration])) if registration else np.eye(4)
                groups = self.geometry(path, matrix)
                if groups:
                    return target, registration, path, groups
        raise ValueError(f'No held sword prop below {root}')


def blade_records(root, groups):
    # The sun-highlight material is the stock blade. Exported Din replacements
    # use a separate main blade surface and trim with the same material; cut
    # in the held frame at the base of the edge to exclude hilt/guard groups.
    highlight = groups.get(resource_hash('objects/gameplay_keep/gHilite1Tex'))
    if 'BrokenGiantsKnife' in root:
        long_tip = max(point[0] for group in groups.values() for t in group for point in t)
        cut = 900 if long_tip < 2000 else 1050
    elif 'Bgs' in root or 'Biggoron' in root:
        cut = 900
    elif 'MasterSword' in root:
        cut = 700 if 'object_link_child' not in root and '/child/' not in root else -900
    else:
        cut = 416
    surface = highlight or max(groups.values(), key=lambda group: max(p[0] for tri in group for p in tri))
    # The OoT child's ceremonial sword is authored pointing along -X.
    above = not ('MasterSword' in root and '/child/' in root)
    if not above and max(p[0] for tri in surface for p in tri) > 1000:
        above = True
        cut = 416
    records = []
    for triangle in surface:
        clipped = clip_polygon(triangle, 0, cut, above)
        for i in range(1, len(clipped) - 1):
            tri = [clipped[0], clipped[i], clipped[i + 1]]
            normal = np.cross(tri[1] - tri[0], tri[2] - tri[0])
            length = np.linalg.norm(normal)
            if length < .01:
                continue
            normal = tuple(round(float(c) * 127 / length) & 255 for c in normal)
            for point in tri:
                position = [round(float(c)) for c in point]
                records.append((*position, 0, 0, 0, *normal, 255))
    if len(records) < 12 or len({v[0] for v in records}) < 2:
        raise ValueError(f'Blade surface is empty for {root}')
    return records


def import_inputs(bodies, soh_equipment, mm_equipment, standalone, oot, mm):
    fits, alias_pairs, sources = {}, {}, {}
    by_surface = {}
    with ExitStack() as files:
        def open_zip(path):
            return files.enter_context(ZipFile(path))

        bases = open_zip(bodies)
        equipment = open_zip(soh_equipment)
        mm_addition = open_zip(mm_equipment)
        optional = open_zip(standalone)
        optional_body = [open_zip(BytesIO(optional.read(n))) for n in optional.namelist() if n.endswith('.o2r')]
        stock = [open_zip(oot), open_zip(mm)]
        for host in ('soh', '2ship', 'optional'):
            shared = [equipment] if host == 'soh' else [equipment, mm_addition]
            if host == 'optional':
                models = {n: z for n, z in zip((n for n in optional.namelist() if n.endswith('.o2r')), optional_body)}
                shared = []
            else:
                models = {n: open_zip(BytesIO(bases.read(n))) for n in bases.namelist()
                          if n.startswith(f'mods/{host}/') and n.endswith('.private.o2r')}
                shared += list(models.values())
            for model, archive in models.items():
                mesh = HeldMesh([*stock, *shared, *(optional_body[:1] if host == 'optional' else []), archive])
                aliases = [n for n in archive.namelist() if HELD.fullmatch(n.rsplit('/', 1)[-1]) and (
                    n.removeprefix('alt/').startswith('objects/seasonal_outfits/din/') or
                    n.startswith('alt/objects/object_link_boy/')
                )]
                for alias in aliases:
                    blade, registration, path, groups = mesh.blade(alias)
                    profile = f'{blade:016X}:{registration:016X}'
                    records = blade_records(alias, groups)
                    surface = sha256(json.dumps(records).encode('ascii')).hexdigest()
                    if surface not in by_surface:
                        by_surface[surface] = len(fits)
                        fits[str(len(fits))] = records
                    fit = by_surface[surface]
                    if profile in alias_pairs and alias_pairs[profile] != fit:
                        raise ValueError(f'Conflicting mesh fit {model}: {profile}')
                    alias_pairs[profile] = fit
                    sources.setdefault(profile, {"fit": fit, "blade": path, "contexts": []})["contexts"].append(
                        {"outfit": model, "alias": alias, "sha256": sha256(mesh.read(alias)).hexdigest()}
                    )
    records = zlib.compress(json.dumps(fits, separators=(',', ':')).encode(), 9)
    (INPUT / 'seasonal_blades.json.zlib').write_bytes(records)
    input_hashes = {str(path.name): sha256(path.read_bytes()).hexdigest()
                    for path in (bodies, soh_equipment, mm_equipment, standalone, oot, mm)}
    (INPUT / 'seasonal_source.json').write_text(json.dumps({"archives": input_hashes,
        "records_sha256": sha256(records).hexdigest(), "aliases": sources}, indent=2) + '\n')
    print(f'Imported {len(fits)} blade fits for {len(sources)} display-list signatures')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('bodies', 'soh_equipment', 'mm_equipment', 'standalone', 'oot', 'mm'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    import_inputs(args.bodies, args.soh_equipment, args.mm_equipment, args.standalone, args.oot, args.mm)
