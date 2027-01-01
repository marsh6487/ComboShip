#!/usr/bin/env python3
"""Install the approved authored Gerudo POC14 R5 native resources in either port."""
import argparse
import hashlib
import io
import os
from pathlib import Path, PurePosixPath
import tempfile
import zipfile

from partner_resources import _write_merged
from normalize_candidate_o2r import _hash_file

ROOT = Path(__file__).resolve().parents[2]
PACK = ROOT / "combo/assets/forms/gerudo_poc14_r5.o2r"
# Repository transport parts, reassembled without modifying a byte of the accepted archive.
PACK_PARTS = tuple(PACK.with_name(PACK.name + f".part{i:02d}") for i in range(1, 4))
PACK_SHA256 = "6244e8590b6f52822b6ab62bd51cf687e7ed4699511abfc97f3af725568ce123"
PREFIX = "objects/forms/gerudo/"
COUNT = 406


def read_pack(pack=None):
    return b"".join(part.read_bytes() for part in PACK_PARTS) if pack is None else Path(pack).read_bytes()


def load(pack=None):
    payload = read_pack(pack)
    if hashlib.sha256(payload).hexdigest() != PACK_SHA256:
        raise ValueError("Gerudo POC14 R5 archive SHA256 mismatch")
    with zipfile.ZipFile(io.BytesIO(payload)) as source:
        names = source.namelist()
        if len(names) != COUNT or len(set(names)) != COUNT:
            raise ValueError("Gerudo resource membership mismatch")
        if any(not name.startswith(PREFIX) or name.endswith("/") or
               ".." in PurePosixPath(name).parts or "\\" in name for name in names):
            raise ValueError("Gerudo resource outside its authored namespace")
        return {name: source.read(name) for name in names}


def merge(archive, pack=None):
    archive = Path(archive)
    additions = load(pack)
    fingerprint = _hash_file(archive)
    with zipfile.ZipFile(archive) as source:
        entries = source.infolist()
        if len({info.filename for info in entries}) != len(entries):
            raise ValueError("Duplicate candidate resource names")
        original = {}
        for info in entries:
            blob = source.read(info)
            original[info.filename] = hashlib.sha256(blob).digest()
            if additions.get(info.filename) == blob:
                del additions[info.filename]
    if not additions:
        return 0
    replaced = original.keys() & additions.keys()
    expected = {**original, **{name: hashlib.sha256(blob).digest()
                              for name, blob in additions.items()}}
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(prefix=archive.name + ".gerudo-", dir=archive.parent,
                                         delete=False) as output:
            temporary = Path(output.name)
        _write_merged(archive, temporary, additions, replaced)
        with zipfile.ZipFile(temporary) as output:
            if len(output.namelist()) != len(expected) or set(output.namelist()) != set(expected):
                raise ValueError("Merged Gerudo archive membership mismatch")
            for name, digest in expected.items():
                if hashlib.sha256(output.read(name)).digest() != digest:
                    raise ValueError("Merged Gerudo archive payload mismatch: " + name)
        if _hash_file(archive) != fingerprint:
            raise ValueError("Candidate changed during Gerudo resource merge")
        os.chmod(temporary, archive.stat().st_mode & 0o777)
        os.replace(temporary, archive)
        # CMake canonicalizes the resulting ZIP immediately, removing replaced local records.
        return len(additions)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    args = parser.parse_args()
    print(f"Gerudo POC14 R5: {merge(args.archive)} native resources installed in {args.archive}")
