#!/usr/bin/env python3
"""Execute the production hash-vertex handler at archive/runtime ABI boundaries."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--sanitize", action="store_true")
parser.add_argument("--case", choices=("offsets", "mm", "packet", "lifetime", "bounds", "moonfall", "dso"))
args = parser.parse_args()


def shared_library_case():
    subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("run_dso_tests.py")),
                    *(["--sanitize"] if args.sanitize else [])], check=True)


if args.case == "dso":
    shared_library_case()
    raise SystemExit(0)

def source_block(path, signature):
    source = (ROOT / path).read_text()
    match = re.search(signature, source)
    assert match
    end, depth = match.end(), 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[match.start():end]


body = source_block("libultraship/src/fast/interpreter.cpp", r"bool gfx_vtx_hash_handler_custom\([^;{]+\)\s*\{")
edit = source_block("mm/2s2h/BenPort.cpp", r'extern "C" Vtx\* ResourceMgr_LoadVtxByNameForEdit\([^;{]+\)\s*\{')
with tempfile.TemporaryDirectory(prefix="wide-vertex-hash-") as directory:
    build = Path(directory)
    cpp = build / "native.cpp"
    fixture = (ROOT / "tests/wide_vertex_hash/native_test.cpp").read_text()
    cpp.write_text(fixture.replace("/* PRODUCTION_HANDLER */", body).replace("/* PRODUCTION_VERTEX_EDIT */", edit))
    flags = ["-std=c++20", "-Wall", "-Wextra", "-Werror", "-DGBI_FLOAT_MTX=1", "-DGBI_S32_VTX=1",
             "-DF3DEX_GBI_2", "-DFMT_HEADER_ONLY", "-I" + str(ROOT),
             "-I" + str(ROOT / "libultraship/include")]
    if args.sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer", "-fno-pie", "-no-pie"]
    binary = build / "test"
    subprocess.run([os.environ.get("CXX", "c++"), *flags, str(cpp),
                    str(ROOT / "libultraship/src/ship/resource/Resource.cpp"),
                    str(ROOT / "libultraship/src/fast/resource/type/Vertex.cpp"),
                    str(ROOT / "mm/2s2h/resource/type/Array.cpp"), "-o", str(binary)], check=True)
    # LeakSanitizer cannot inspect threads through this managed environment.
    subprocess.run([str(binary), *([args.case] if args.case else [])], check=True,
                   env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})
if args.case is None:
    shared_library_case()
