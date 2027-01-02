"""Isolate the older authored above-water Domain caustics layer.

Input is the user's exact R10 O2R (or its enclosing R10 ZIP). Do not edit
the POC3 pack or other scene data. The diagnostic variant removes the
additive caustic term from the 43 authored room surface materials while
preserving the two separately authored submerged-floor materials, pool
opacity, all geometry, all native motion bindings and all other bytes.
"""
import argparse
import hashlib
import io
import struct
import zipfile
from pathlib import Path

R10_SHA256 = "1fc340483dfac24ae7071a27cecef88ec2a093ca7f8999408d287e72af1c2d1b"
PREFIX = "custom/prelude/materials/water_temple_caustics_"


def build(source: Path, output: Path):
    original = source.read_bytes()
    if hashlib.sha256(original).hexdigest() != R10_SHA256:
        with zipfile.ZipFile(io.BytesIO(original)) as archive:
            original = archive.read("Zoras_Domain_Caustics_R10.unbound.o2r")
    assert hashlib.sha256(original).hexdigest() == R10_SHA256, "unexpected R10 baseline"
    if output.exists():
        raise FileExistsError(output)
    with zipfile.ZipFile(io.BytesIO(original)) as archive:
        resources = {n: archive.read(n) for n in archive.namelist()}
        assert len(resources) == len(archive.namelist()) == 140
    edited = dict(resources)
    changes = []
    for name, content in resources.items():
        if not name.startswith(PREFIX):
            continue
        # R10 compiled F3DEX2 display list. Check the exact combiner and
        # single environment alpha word, not a raw byte-pattern search.
        words = [(offset, *struct.unpack_from("<II", content, offset))
                 for offset in range(64, len(content), 8)]
        assert (len(content)-64) % 8 == 0
        combiner = [(offset, a) for offset, a, b in words
                    if a == 0xfc267e04 and b in (0xfffcf3f8, 0xfffcfdf8)]
        assert len(combiner) == 1
        env = [(offset, b) for offset, a, b in words if a == 0xfb000000]
        assert len(env) == 1 and env[0][1] == 0x70
        # (TEXEL1 * ENV_ALPHA + TEXEL0) * SHADE: make A0 equal
        # B0 (zero), removing only the additive RGB term. Preserve the
        # environment color/alpha register for subsequent native draws.
        data = bytearray(content)
        offset, a = combiner[0]
        struct.pack_into("<I", data, offset, (a & ~(15 << 20)) | (15 << 20))
        edited[name] = bytes(data)
        changes.append(name)
    assert len(changes) == 43
    for i in range(2):
        name = f"custom/prelude/materials/domain_caustics_native_floor_{i}"
        assert edited[name] == resources[name]
    with zipfile.ZipFile(output, "x", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name, content in sorted(edited.items()):
            item = zipfile.ZipInfo(name, (2026, 12, 27, 0, 0, 0))
            item.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(item, content)
    with zipfile.ZipFile(output) as archive:
        assert archive.testzip() is None and set(archive.namelist()) == set(resources)
        delta = {name for name in resources if archive.read(name) != resources[name]}
        assert delta == set(changes)
        for name in changes:
            a,b=resources[name],archive.read(name)
            assert len(a)==len(b) and sum(x!=y for x,y in zip(a,b))==1
    print(f"PASS: {len(changes)} additive room caustic contributions disabled (original ENV_ALPHA 112 retained); "
          f"{len(resources)-len(changes)} resources byte-identical; floor, water, geometry, motion preserved")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build(args.source, args.output)
