#!/usr/bin/env python3
"""Exercise the native 2Ship input policy, animation loader and attack dispatch."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/diagnostics'))
from run_mm_nei_tests import flags

with tempfile.TemporaryDirectory(prefix='mm-pikachu-') as tmpdir:
    tmp = Path(tmpdir)
    common = [*flags(), '-ffunction-sections', '-fdata-sections', '-O1']
    sanitizer = ['-fsanitize=undefined', '-fno-sanitize-recover=all']
    subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu17', *common, *sanitizer,
                    '-Wno-error=incompatible-pointer-types', '-Wno-error=int-conversion',
                    '-c', str(ROOT / 'tests/mm_pikachu/runtime_test.c'), '-o', str(tmp / 'runtime.o')], check=True)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', *common, *sanitizer,
                    '-c', str(ROOT / 'mm/mods/forms/pikachu_animations.cpp'), '-o', str(tmp / 'loader.o')], check=True)
    binary = tmp / 'pikachu'
    subprocess.run([os.environ.get('CXX', 'c++'), *sanitizer, str(tmp / 'runtime.o'), str(tmp / 'loader.o'),
                    '-Wl,--gc-sections', '-lm', '-o', str(binary)], check=True)
    for mode in ('full', 'legacy'):
        subprocess.run([str(binary), str(tmp / 'pikachu_anims.bin'), mode], check=True)
    print('PASS 2Ship Pikachu rest, targeting, A collision, B projectile, interaction and legacy pack fallback')
