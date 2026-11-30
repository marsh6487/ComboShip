"""Build the approved Light release from the masks embedded in its review image."""
import argparse
import base64
import hashlib
import io
import json
from pathlib import Path
import struct
import tempfile

from PIL import Image

from build_din_fire_shield import crc64
from build_spin_style_resources import EXPANDED
from prepare_spin_styles import LIGHT_RELEASE_BUNDLE, ROOT, pack

PREVIEW_SHA = '47fa88629ca9c7cae63e1b66353df76249859edaea40c28d0c50733485808385'
LEGACY = 'objects/combo_spin/light/'
RELEASE = 'objects/combo_spin/light_release/'


def texture(alpha, template):
    # Existing HD texture metadata maps the 1024x512 mask to the original tile.
    assert alpha.mode == 'L' and alpha.size == (1024, 512)
    return template[:92] + Image.merge('RGBA', (alpha,) * 4).tobytes()


def write_hash(raw, offset, name):
    value = crc64(name)
    struct.pack_into('<II', raw, offset, value >> 32, value & 0xFFFFFFFF)


def make_release(old, vertices, part, level, profile):
    raw = bytearray(old)
    new_vertices = {}
    texture_count = 0
    combine_count = 0
    for i in command_offsets(raw):
        w0, w1 = struct.unpack_from('<II', raw, i)
        op = w0 >> 24
        if op == 0x20:
            assert texture_count < 2
            write_hash(raw, i + 8, f'{RELEASE}{part}{texture_count}')
            texture_count += 1
        elif op == 0x32:
            hi, lo = struct.unpack_from('<II', raw, i + 8)
            old_key = (hi << 32) | lo
            path = f'{RELEASE}{part}_{level}_vertices'
            if path not in new_vertices:
                updated = bytearray(vertices[old_key])
                count, = struct.unpack_from('<I', updated, 68)
                assert len(updated) == 72 + count * 16
                if part == 'cylinder':
                    coordinates = [struct.unpack_from('<hhh', updated, 72 + n * 16) for n in range(count)]
                    bottom = min(y for _, y, _ in coordinates)
                    top = max(y for _, y, _ in coordinates)
                    height_scale, flare = profile
                    for n, (x, y, z) in enumerate(coordinates):
                        radial = 1 + (flare - 1) * (y - bottom) / (top - bottom)
                        struct.pack_into('<hhh', updated, 72 + n * 16,
                                         round(x * radial), round(bottom + (y - bottom) * height_scale),
                                         round(z * radial))
                new_vertices[path] = (old_key, bytes(updated))
            assert new_vertices[path][0] == old_key
            write_hash(raw, i + 8, path)
        elif op == 0xFC:
            # Cycle 0 RGB is (PRIMITIVE - ENVIRONMENT) * TEXEL1_ALPHA + ENVIRONMENT.
            # Its alpha is TEXEL0_ALPHA. Cycle 1 applies the native actor fade.
            struct.pack_into('<II', raw, i, 0xFC34FFFF, 0x5F0EF23F)
            combine_count += 1
    assert texture_count == 2 and combine_count == 1 and len(new_vertices) == 1
    return bytes(raw), {path: data for path, (_, data) in new_vertices.items()}


def command_offsets(raw):
    i = 72
    while i < len(raw):
        yield i
        i += 16 if raw[i + 3] in EXPANDED else 8
    assert i == len(raw)


def generate(preview):
    assert hashlib.sha256(preview.read_bytes()).hexdigest() == PREVIEW_SHA
    native = ROOT / 'soh/assets/custom'
    manifest = json.loads((ROOT / 'tools/spin_styles/manifest.json').read_text())
    original = manifest['styles']['light']['soh']['resources']
    vertices = {crc64(path): (native / path).read_bytes() for path in original if path.endswith('Vtx')}
    template = (native / LEGACY / 'burst0').read_bytes()
    resources = {}
    with Image.open(preview) as review:
        profile = json.loads(review.text['draft_wall_profile'])['light']
        for part, surface in (('disk', 'disk'), ('cylinder', 'wall')):
            for slot, channel in enumerate(('shape', 'detail')):
                pixels = base64.b64decode(review.text[f'draft_light_{surface}_{channel}_png_base64'], validate=True)
                with Image.open(io.BytesIO(pixels)) as mask:
                    resources[f'{RELEASE}{part}{slot}'] = texture(mask, template)
            for level in ('regular', 'great'):
                name = f'{part}_{level}'
                merged, vtx = make_release((native / LEGACY / name).read_bytes(), vertices, part, level, profile)
                resources[f'{RELEASE}{name}'] = merged
                resources.update(vtx)
    return resources


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('approved_preview', type=Path)
    args = parser.parse_args()
    resources = generate(args.approved_preview)
    outputs = {}
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        for host in ('soh', 'mm'):
            outputs[host] = {}
            for name, data in resources.items():
                path = root / host / 'assets/custom' / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
                outputs[host][name] = hashlib.sha256(data).hexdigest()
        pack(outputs, root, LIGHT_RELEASE_BUNDLE)


if __name__ == '__main__':
    main()
