#!/usr/bin/env python3
"""Extract real native callback to test with host seams, not a full game build."""
import os
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[2]
src = (root / 'mm/2s2h/Enhancements/Gameplay/ComboSaria.cpp').read_text()
block = src[src.index('struct DrawContext {'):src.index('bool ForestSpawnReady(')]
assert 'sStates' not in block, 'Per-limb callbacks must not look up the actor state'
assert 'UpdateLook(state, actor, play, gift);' in src
assert src.index('UpdateLook(state, actor, play, gift);') < src.index('if (state.talking) {', src.index('UpdateLook(state, actor, play, gift);'))
assert 'const ScopedDrawContext scope(drawContext);' in src
assert 'SkelAnime_DrawFlexOpa(play, state.animation.skeleton' in src
fixture = pathlib.Path(__file__).with_name('look_fixture.cpp').read_text()
with tempfile.TemporaryDirectory() as tmp:
    f = pathlib.Path(tmp) / 'fixture.cpp'
    f.write_text(fixture.replace('/* EXTRACT_NATIVE_CALLBACK */', block))
    binary = pathlib.Path(tmp) / 'test'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=undefined', '-fno-sanitize-recover=all', '-I', str(root), str(f), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
