#!/usr/bin/env python3
"""Verify distinct Soulweaver role materials, eye/opacity variants and backend math.

This tests isolated shader functions, not full platform templates or in-game draw
fidelity. Interpreter feature selection and depth/opacity transitions are covered
by the production triangle fixture.
"""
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
    return path.read_text().split('// SOULWEAVER ' + name + ' BEGIN')[1].split(
        '// SOULWEAVER ' + name + ' END')[0].split('\n', 1)[1]


def normalize(src):
    src = re.sub(r'//[^\n]*', '', src)
    for a, b in [('float3', 'vec3'), ('float2', 'vec2'), ('lerp', 'mix'), ('rsqrt', 'inversesqrt')]:
        src = re.sub(r'\b' + a + r'\b', b, src)
    return re.sub(r'\s+', '', src)


for name in ('BODY', 'EYE'):
    variants = [extract(p, name) for p in paths]
    assert normalize(variants[0]) == normalize(variants[1]) == normalize(variants[2])
    assert not re.search(r'\b(?:for|while|pow|texture|texture2D)\s*\(',
                         re.sub(r'//[^\n]*', '', variants[0]))
    assert variants[0].count('sin(') == (4 if name == 'BODY' else 1)
    print('PASS identical GL/D3D/Metal Soulweaver ' + name + ' shader math', flush=True)

header = (ROOT / 'libultraship/include/fast/interpreter.h').read_text()
interpreter = (ROOT / 'libultraship/src/fast/interpreter.cpp').read_text()
for name in ('SOULWEAVER', 'SOULWEAVER_ECHO', 'SOULWEAVER_EYE'):
    assert name + ',' in header
    assert 'SHADER_OPT(' + name + ')' in interpreter
assert 'mHydromancerMode == 3 || mHydromancerMode == 4' in interpreter
assert re.search(r'\(!useModelOpacity \|\| useLight \|\| useSoul(?: \|\| \w+)*\)', interpreter)
# The maximum valid mode grows as new forms are introduced. Preserve the
# contiguous range that includes the active and echo role IDs.
assert int(re.search(r'mode >= 1 && mode <= (\d+)', interpreter).group(1)) >= 4

for p in paths:
    shader = p.read_text()
    assert 'o_toon && !o_hydromancer && !o_luminary && !o_soulweaver' in shader
    assert '@if(o_soulweaver_echo)' in shader and '@if(o_soulweaver_eye)' in shader
    assert 'const float spiritEcho = 1.0;' in shader and 'const float spiritEcho = 0.0;' in shader

for backend in ('gfx_opengl.cpp', 'gfx_direct3d11.cpp', 'gfx_metal_shader.cpp'):
    src = (ROOT / 'libultraship/src/fast/backends' / backend).read_text()
    for role in ('soulweaver', 'soulweaver_echo', 'soulweaver_eye'):
        assert f'"o_{role}", cc_features.opt_{role}' in src
print('PASS distinct active and copper role flags, shared packed eye path and native opacity scope')

body, eye = [extract(paths[0], part) for part in ('BODY', 'EYE')]
with tempfile.TemporaryDirectory(prefix='soulweaver-') as tmp:
    tmp = Path(tmp)
    for role, copper in (('active', '0.0'), ('echo', '1.0')):
        for variant in ('body', 'unlit_body', 'lit_eye', 'unlit_eye', 'fade'):
            name = role + '_' + variant
            (tmp / (name + '.vert')).write_text(
                '#version 300 es\nprecision highp float;\nin vec4 pos; in vec3 n; out vec3 vNormal;\n'
                'void main(){gl_Position=pos;vNormal=n;}\n')
            normal = 'vec3(0.0,0.0,1.0)' if 'unlit' in variant else 'vNormal'
            albedo = 'vec3(albedo.r)' if 'eye' in variant else 'albedo.rgb'
            shader = ('#version 300 es\nprecision highp float;\nin vec3 vNormal; out vec4 frag;\n'
                      'uniform float phase;uniform vec4 albedo;uniform float modelOpacity;\n' + body + eye +
                      '\nvoid main(){ vec3 rgb=soulweaverSurface(' + albedo + ',' + normal +
                      ',gl_FragCoord.xy,phase,' + copper + ');')
            if 'eye' in variant:
                shader += 'rgb=soulweaverEye(rgb,albedo.rgb,phase,' + copper + ');'
            alpha = 'albedo.a * modelOpacity' if 'fade' in variant or role == 'echo' else 'albedo.a'
            (tmp / (name + '.frag')).write_text(shader + 'frag=vec4(rgb,' + alpha + ');}\n')
    subprocess.run([sys.executable, str(ROOT / 'tests/cel_render_backends/compile_glsl.py'), str(tmp)],
                   check=True)
