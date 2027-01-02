#!/usr/bin/env python3
"""Check the isolated Nightstalker material on all backend shader templates."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SHADERS = ROOT / 'libultraship/src/fast/shaders'
paths = [SHADERS / 'opengl/default.shader.glsl',
         SHADERS / 'directx/default.shader.hlsl',
         SHADERS / 'metal/default.shader.metal']


def extract(path, name):
    return path.read_text().split('// NIGHTSTALKER ' + name + ' BEGIN')[1].split(
        '// NIGHTSTALKER ' + name + ' END')[0].split('\n', 1)[1]


def normalize(src):
    src = re.sub(r'//[^\n]*', '', src)
    for a, b in [('float3', 'vec3'), ('float2', 'vec2'), ('lerp', 'mix'),
                 ('rsqrt', 'inversesqrt'), ('frac', 'fract')]:
        src = re.sub(r'\b' + a + r'\b', b, src)
    return re.sub(r'\s+', '', src)


for name in ('SURFACE', 'EYE', 'HAIR', 'COVERAGE'):
    variants = [extract(p, name) for p in paths]
    assert normalize(variants[0]) == normalize(variants[1]) == normalize(variants[2])
    assert not re.search(r'\b(?:for|while|pow|texture|texture2D)\s*\(',
                         re.sub(r'//[^\n]*', '', variants[0]))
    print('PASS identical GL/D3D/Metal Nightstalker ' + name + ' math', flush=True)

header = (ROOT / 'libultraship/include/fast/interpreter.h').read_text()
interpreter = (ROOT / 'libultraship/src/fast/interpreter.cpp').read_text()
flags = ('NIGHTSTALKER', 'NIGHTSTALKER_EYE', 'NIGHTSTALKER_HAIR', 'NIGHTSTALKER_HAIR_MASK',
         'NIGHTSTALKER_VEIL', 'NIGHTSTALKER_BLINK')
for name in flags:
    assert name + ',' in header
    assert 'SHADER_OPT(' + name + ')' in interpreter
assert 'mHydromancerMode >= 6 && mHydromancerMode <= 8' in interpreter
assert 'mHydromancerMode == 7' in interpreter and 'mHydromancerMode == 8' in interpreter
assert int(re.search(r'mode >= 1 && mode <= (\d+)', interpreter).group(1)) >= 9
# Exact transfer suppression happens before all backend/shader submission,
# including custom Prism passes; no color or depth survives the hidden frame.
assert 'if (mHydromancerMode == 9 && !is_rect) return;' in interpreter
material = (ROOT / 'combo/render/NightstalkerMaterial.h').read_text()
assert '#define NIGHTSTALKER_MATERIAL_HIDDEN 9' in material
assert '_nightstalkerPhase == 3 ? NIGHTSTALKER_MATERIAL_HIDDEN' in material
assert 'original.HasBaselineShadowHair' in interpreter and 'IsDedicatedDinHairTexture(path)' in interpreter
for p in paths:
    shader = p.read_text()
    for opt in ('eye', 'hair', 'hair_mask', 'veil', 'blink'):
        assert '@if(o_nightstalker_' + opt + ')' in shader
    assert '!o_zephyr && !o_nightstalker' in shader
    assert '< 0.12)' in shader and '< 0.88)' in shader
for backend in ('gfx_opengl.cpp', 'gfx_direct3d11.cpp', 'gfx_metal_shader.cpp'):
    src = (ROOT / 'libultraship/src/fast/backends' / backend).read_text()
    for name in flags:
        n = name.lower()
        assert f'"o_{n}", cc_features.opt_{n}' in src
print('PASS independent scoped renderer flags, approved iris/hair paths, coverage modes')

body, eye, hair, cover = [extract(paths[0], part) for part in ('SURFACE', 'EYE', 'HAIR', 'COVERAGE')]
with tempfile.TemporaryDirectory(prefix='nightstalker-') as tmp:
    tmp = Path(tmp)
    for variant in ('body', 'unlit_body', 'lit_eye', 'unlit_eye', 'hair', 'masked_hair', 'veil', 'blink'):
        (tmp / (variant + '.vert')).write_text(
            '#version 300 es\nprecision highp float;\nin vec4 pos; in vec3 n; out vec3 vNormal;\n'
            'void main(){gl_Position=pos;vNormal=n;}\n')
        normal = 'vec3(0.0,0.0,1.0)' if 'unlit' in variant else 'vNormal'
        albedo = 'vec3(albedo.r)' if 'eye' in variant else 'vec3(albedo.g)' if variant == 'masked_hair' else 'albedo.rgb'
        shader = ('#version 300 es\nprecision highp float;\nin vec3 vNormal; out vec4 frag;\n'
                  'uniform float phase;uniform vec4 albedo;\n' + body + eye + hair + cover +
                  '\nvoid main(){ vec3 rgb=nightstalkerSurface(' + albedo + ',' + normal +
                  ',gl_FragCoord.xy,phase);')
        if 'eye' in variant:
            shader += 'rgb=nightstalkerEye(rgb,albedo.rgb,phase);'
        if 'hair' in variant:
            mask = 'albedo.b' if variant == 'masked_hair' else '1.0'
            shader += f'rgb=nightstalkerHair(rgb,{normal},albedo.g,{mask});'
        if variant in ('veil', 'blink'):
            shader += 'if (nightstalkerCoverage(gl_FragCoord.xy) < ' + ('0.12' if variant == 'veil' else '0.88') + ') discard;'
        (tmp / (variant + '.frag')).write_text(shader + 'frag=vec4(rgb,albedo.a);}\n')
    subprocess.run([sys.executable, str(ROOT / 'tests/cel_render_backends/compile_glsl.py'), str(tmp)],
                   check=True)
