#!/usr/bin/env python3
"""Build Adult Din Spring body springs from the accepted clothing and boot repair."""

import argparse
from hashlib import sha256
from itertools import groupby
import json
from pathlib import Path
from struct import iter_unpack, pack, unpack_from
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZIP_STORED, ZipFile, ZipInfo

ARCHIVE = "Din_Adult_Spring.private.o2r"
INPUT_SHA256 = {
    "soh": "b3bfb9fa1212604268c958c0f3e898ef30f41ec94702acc01e0396f108496a18",
    "2ship": "38f133a1127000895d842823f1b793a9a74260eb9751167b89a6ac067fee9b07",
}
SKIN = "objects/seasonal_outfits/din/adult/spring/gLinkAdultSkel/Skin/"
PALETTE = SKIN + "Palette"
BODY_MASK = Path(__file__).with_name("adult_din_spring_body_weights.json")
EXTENDED_OPS = {0x20, 0x31, 0x32, 0x33, 0x35, 0x36, 0x37, 0x42}
MATRIX_WORD = 0xDA380003
MATRIX_BASE = 0x0D000001
# Chest and glutes, in their respective torso and pelvis matrices.
ANCHORS = ((17, 882, 462, 0, 22, 33, 55, 32), (0, 83, 324, 0, 16, 29, 56, 38))
INSTALL = """# Adult Din Spring Jiggle Physics test

Replace Din_Adult_Spring.private.o2r with the copy in the corresponding mods folder, then restart Fleet of Harkinian. Keep the existing Din_Seasonal_Shared.o2r. In Combo mode install both copies. Keep a backup of your original.

Build with the accompanying source patch before installing this pack. Enable Graphics → Jiggle Physics and use Adult Din's Spring Showers outfit in spring. The pilot adds separate, subtle body motion to the chest and glutes. The checkbox controls the effect live and defaults off. The pack has been checked offline and still needs a gameplay review.
"""


def scalar_words(raw):
    kind, count = unpack_from("<II", raw, 64)
    data = list(iter_unpack("<IH", raw[72:]))
    if raw[4:8] != b"RRAO" or kind != 16 or len(data) != count or any(kind != 5 for kind, _ in data):
        raise ValueError("Expected an OARR array of U16 scalars")
    return [word for _, word in data]


def scalar_resource(template, words):
    return template[:64] + pack("<II", 16, len(words)) + b"".join(pack("<IH", 5, word) for word in words)


def commands(raw):
    if raw[4:8] != b"TLDO":
        raise ValueError("Expected a native display list")
    offset = 72
    while offset < len(raw):
        first, second = unpack_from("<II", raw, offset)
        op = first >> 24
        end = offset + (16 if op in EXTENDED_OPS else 8)
        yield op, first, second, raw[offset:end]
        offset = end
        if op == 0xDF and offset == len(raw):
            return
    raise ValueError("Invalid display list terminator")


def vertex_rows(raw):
    kind, count = unpack_from("<II", raw, 64)
    if raw[4:8] != b"RRAO" or kind != 25 or len(raw) != 72 + count * 16:
        raise ValueError("Expected an OARR array of native vertices")
    return list(iter_unpack("<hhhH8x", raw[72:]))


def vertex_weights(vertex_count, runs):
    weights = [0] * vertex_count
    previous_end = 0
    for start, count, strength in runs:
        end = start + count
        if start < previous_end or not 0 < count or end > vertex_count or not 0 < strength <= 100:
            raise ValueError("Invalid body weight run")
        weights[start:end] = [strength] * count
        previous_end = end
    return weights


def patch_mesh(raw, vertices, weights, spring, original_slot_count, clones):
    result = bytearray(raw[:72])
    slot = None
    animated_loads = 0
    for op, first, second, encoded in commands(raw):
        if op == 0xDA:
            if first != MATRIX_WORD or second < MATRIX_BASE or (second - MATRIX_BASE) % 64:
                raise ValueError("Unexpected body matrix command")
            slot = (second - MATRIX_BASE) // 64
        if op != 0x32:
            result.extend(encoded)
            continue
        count = first >> 12 & 255
        first_index = (first >> 1 & 127) - count
        start = second // 16
        if (slot is None or slot >= original_slot_count or second % 16 or not 0 <= first_index <= 32 - count
                or start + count > len(vertices)):
            raise ValueError("Invalid body vertex load")
        strength = weights[start:start + count]
        if not any(strength):
            result.extend(encoded)
            continue
        if any(vertex[3] >> 8 != slot for vertex in vertices[start:start + count]):
            raise ValueError("The body's vertex and matrix slots disagree")
        active_slot = slot
        processed = 0
        for weight, run in groupby(strength):
            length = len(list(run))
            target = slot
            if weight:
                target = clones.setdefault((slot, spring, weight), original_slot_count + len(clones))
                animated_loads += length
            if target != active_slot:
                result.extend(pack("<II", MATRIX_WORD, MATRIX_BASE + target * 64))
                active_slot = target
            index_end = first_index + processed + length
            result.extend(pack("<II", 0x32000000 | length << 12 | index_end << 1, second + processed * 16))
            result.extend(encoded[8:])
            processed += length
        if active_slot != slot:
            result.extend(pack("<II", MATRIX_WORD, MATRIX_BASE + slot * 64))
    if animated_loads != sum(weight != 0 for weight in weights):
        raise ValueError("The body mask must address each source vertex load exactly once")
    return bytes(result), animated_loads


def fingerprint(words):
    result = 2166136261
    for value in pack(f"<{len(words)}H", *words):
        result = (result ^ value) * 16777619 & 0xFFFFFFFF
    return result


def member(archive, name, data, compression=ZIP_DEFLATED):
    info = ZipInfo(name)
    info.compress_type = compression
    info.external_attr = 0o100644 << 16
    archive.writestr(info, data)


def build(source, output, host, mask):
    checksum = sha256(source.read_bytes()).hexdigest()
    if checksum != INPUT_SHA256[host]:
        raise ValueError(f"Unexpected {host} source archive SHA-256 {checksum}")
    with ZipFile(source) as archive:
        palette = archive.read(PALETTE)
        normal = scalar_words(palette)
        alternate = scalar_words(archive.read("alt/" + PALETTE))
        native_count = normal[2]
        start = 4 + native_count * 24
        blends = list(zip(normal[start::3], normal[start + 1::3], normal[start + 2::3]))
        # Alt and normal share the weighted part lists. The repaired normal
        # palette extends the original Alt palette without changing its shared slots.
        if normal[:3] != [0x4E53, 1, 18] or len(blends) != normal[3] or normal[4:len(alternate)] != alternate[4:]:
            raise ValueError("The repaired alternate palette has unexpected slot identities")
        clones = {}
        loads = [0] * len(ANCHORS)
        updates = {}
        for part, entry in mask["parts"].items():
            resource = SKIN + part
            vertices = vertex_rows(archive.read(resource + "/Vertices"))
            weights = vertex_weights(len(vertices), entry["runs"])
            spring = entry["spring"]
            if not 0 <= spring < len(ANCHORS):
                raise ValueError("Unknown body spring")
            updates[resource], count = patch_mesh(
                archive.read(resource), vertices, weights, spring, native_count + len(blends), clones,
            )
            loads[spring] += count
        if not all(loads) or native_count + len(blends) + len(clones) > 256:
            raise ValueError("Both body springs must fit the 256 native and weighted matrix slots")
        normal[1] = 2
        normal[3] += len(clones)
        bindings = []
        for (slot, spring, weight), destination in clones.items():
            normal.extend((slot, slot, 0) if slot < native_count else blends[slot - native_count])
            bindings.extend((destination - native_count, spring, weight))
        signature = fingerprint(normal)
        profile = [0x5350, 1, len(ANCHORS), len(clones), signature & 0xFFFF, signature >> 16]
        profile.extend(value & 0xFFFF for anchor in ANCHORS for value in anchor)
        profile.extend(bindings)
        profile_resource = scalar_resource(palette, profile)
        updates.update({
            PALETTE: scalar_resource(palette, normal),
            "alt/" + PALETTE: scalar_resource(palette, normal),
            SKIN + "Springs": profile_resource,
            "alt/" + SKIN + "Springs": profile_resource,
        })
        with ZipFile(output, "w") as candidate:
            for name in sorted(set(archive.namelist()) | updates.keys()):
                data = updates[name] if name in updates else archive.read(name)
                member(candidate, name, data)
        with ZipFile(output) as candidate:
            assert candidate.testzip() is None
            for name in candidate.namelist():
                assert candidate.read(name) == (updates[name] if name in updates else archive.read(name)), name
    return {
        "source_sha256": checksum,
        "output_sha256": sha256(output.read_bytes()).hexdigest(),
        "spring_vertex_loads": dict(zip(("chest", "glutes"), loads)),
        "spring_palette_slots": len(clones),
        "changed_resources": sorted(updates),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("accepted_release", type=Path, help="Directory containing the accepted repair's mods folders")
    parser.add_argument("output", type=Path, help="Output release ZIP")
    args = parser.parse_args()
    mask = json.loads(BODY_MASK.read_text())

    with TemporaryDirectory(prefix="adult-din-jiggle-") as directory:
        with ZipFile(args.output, "w") as release:
            member(release, "INSTALL.md", INSTALL.encode())
            reports = {}
            for host in INPUT_SHA256:
                path = f"mods/{host}/{ARCHIVE}"
                candidate = Path(directory) / host
                reports[host] = build(args.accepted_release / path, candidate, host, mask)
                member(release, path, candidate.read_bytes(), ZIP_STORED)
            member(release, "Verification.json", (json.dumps(reports, indent=2) + "\n").encode())
        with ZipFile(args.output) as release:
            assert release.testzip() is None
    print(args.output, sha256(args.output.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
