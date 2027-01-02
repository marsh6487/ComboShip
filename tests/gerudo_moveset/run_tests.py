#!/usr/bin/env python3
"""Test the shipped R5 resources, native decoders/solver, and both packaging routes."""
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts/packaging"))
sys.path.insert(0, str(ROOT / "scripts/npc_models"))
from gerudo_poc14 import load, merge, read_pack
from normalize_candidate_o2r import normalize_candidate_archive
from native_assets.o2r import crc64


def words(data):
    array_type, count = struct.unpack_from("<II", data, 64)
    assert array_type == 16 and len(data) == 72 + count * 6
    values = []
    for kind, value in struct.iter_unpack("<IH", data[72:]):
        assert kind == 5
        values.append(value)
    return struct.pack(f"<{count}H", *values)


def check_resources(resources, temporary):
    by_hash = {crc64(n): n for n in resources}
    assert len(by_hash) == len(resources)
    for name, raw in resources.items():
        assert raw[:2] == b"\x00\x01", name
        if raw[4:8] != b"TLDO":
            continue
        offset = 72
        while offset < len(raw):
            a, b = struct.unpack_from("<II", raw, offset)
            op = a >> 24
            offset += 8
            if op in (0x20, 0x31, 0x32, 0x33):
                hi, lo = struct.unpack_from("<II", raw, offset)
                offset += 8
                v = resources[by_hash[(hi << 32) | lo]]
                if op == 0x32:
                    count, = struct.unpack_from("<I", v, 68)
                    assert b % 16 == 0 and b // 16 + ((a >> 12) & 255) <= count, name
            if op == 0xDF:
                assert offset == len(raw)
                break
        assert op == 0xDF, name
    for age, folder in (("Adult", "boy"), ("Child", "child")):
        base = f"objects/forms/gerudo/object_link_{folder}/"
        skel = base + f"gLink{age}Skel"
        skin = skel + "/Skin/"
        assert struct.unpack_from("<bbII", resources[skel], 64) == (1, 2, 21, 18)
        for item in ("Palette", "Springs"):
            (temporary / f"{item.lower()}_{age}.bin").write_bytes(words(resources[skin + item]))
        raw = resources[skin + "Source/Weights"]
        assert raw[4:8] == b"BLBO" and struct.unpack_from("<I", raw, 64)[0] == len(raw) - 68
        assert struct.unpack_from("<III", raw, 76) == (8954, 18, 19)
        (temporary / f"weights_{age}.bin").write_bytes(raw[68:])
        assert len(resources[skin + "Source/Springs"][68:]) == 8954 * 2
        for side in ("Left", "Right"):
            for part in ("GripDL", "BladeDL"):
                assert resources[base + f"POC14/{side}{part}"][4:8] == b"TLDO"
        faces = ["Eyes" + suffix for suffix in
                 ("Open", "Half", "Closedf", "RollLeft", "RollRight", "Shock", "Unk1", "Unk2")]
        faces += [f"Mouth{i}" for i in range(1, 5)]
        assert all(resources[base + f"gLink{age}{suffix}Tex"][4:8] == b"XETO" for suffix in faces)
        assert len({resources[base + f"gLink{age}{suffix}Tex"] for suffix in faces[:3]}) == 3
        for clip in ("FreeRun", "CombatRun", "CombatSprint"):
            payload = resources[base + "POC14/" + clip][68:]
            assert len(payload) == 20 * 67 * 2
            assert payload[:134] == payload[-134:], (age, clip)
        print(f"PASS {age} native skeleton, expressions, mirrored grips, blade references and run loops")


def check_packaging(resources, temporary):
    cmake = (ROOT / "CMakeLists.txt").read_text()
    overlap = "objects/forms/gerudo/object_link_boy/gLinkAdultSkel"
    for game, name in (("OoT", "soh/soh.o2r"), ("MM", "mm/2ship.o2r")):
        assert cmake.index("gerudo_poc14.py ${CMAKE_CURRENT_SOURCE_DIR}/" + name) < cmake.index(
            "normalize_candidate_o2r.py ${CMAKE_CURRENT_SOURCE_DIR}/" + name)
        candidate = temporary / f"{game}.o2r"
        with zipfile.ZipFile(candidate, "w") as out:
            out.writestr("unrelated/resource", b"keep exactly")
            out.writestr(overlap, b"older native mesh")
        assert merge(candidate) == len(resources)
        normalize_candidate_archive(candidate)
        with zipfile.ZipFile(candidate) as out:
            assert len(out.namelist()) == len(resources) + 1
            assert out.read("unrelated/resource") == b"keep exactly"
            assert all(out.read(n) == b for n, b in resources.items())
        assert merge(candidate) == 0
        print(f"PASS {game} packaged 406 exact R5 resources; preserved unrelated data; idempotent merge")
    invalid = temporary / "changed.o2r"
    invalid.write_bytes(read_pack() + b"changed")
    before = hashlib.sha256(candidate.read_bytes()).digest()
    try:
        merge(candidate, invalid)
    except ValueError:
        pass
    else:
        raise AssertionError("Modified input accepted")
    assert hashlib.sha256(candidate.read_bytes()).digest() == before


if __name__ == "__main__":
    subprocess.run([sys.executable, "-B", str(ROOT / "tests/gerudo_moveset/check_source.py")], check=True)
    resources = load()
    with tempfile.TemporaryDirectory(prefix="gerudo-poc14-") as directory:
        temporary = Path(directory)
        check_resources(resources, temporary)
        fixture = ROOT / "tests/gerudo_moveset/native_fixture"
        binary = temporary / "spring-fixture"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O1", "-g",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-pie", "-no-pie",
                        "-I" + str(fixture), "-I" + str(ROOT / "combo/actors"), "-I" + str(ROOT / "libultraship/include"),
                        str(fixture / "verify.cpp"), "-o", str(binary)], check=True)
        for age in ("Adult", "Child"):
            subprocess.run([str(binary), age, str(temporary)], check=True)
        check_packaging(resources, temporary)
