#!/usr/bin/env python3
"""Verify Zephyr's emerald flow, packed-eye shader variants and backend math.

Production triangle tests cover feature selection, opacity depth behavior, and
state restoration. These are isolated shader checks, not platform/game builds.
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
    return path.read_text().split('// ZEPHYR ' + name + ' BEGIN')[1].split(
        '// ZEPHYR ' + name + ' END')[0].split('\n', 1)[1]


def normalize(src):
    src = re.sub(r'//[^\n]*', '', src)
    for a, b in [('float3', 'vec3'), ('float2', 'vec2'), ('lerp', 'mix'), ('rsqrt', 'inversesqrt')]:
        src = re.sub(r'\b' + a + r'\b', b, src)
    return re.sub(r'\s+', '', src)


for name in ('AIR', 'EYE'):
    variants = [extract(p, name) for p in paths]
    assert normalize(variants[0]) == normalize(variants[1]) == normalize(variants[2])
    assert not re.search(r'\b(?:for|while|pow|texture|texture2D)\s*\(',
                         re.sub(r'//[^\n]*', '', variants[0]))
    assert variants[0].count('sin(') == (4 if name == 'AIR' else 1)
    print('PASS identical GL/D3D/Metal Zephyr ' + name + ' shader math', flush=True)

header = (ROOT / 'libultraship/include/fast/interpreter.h').read_text()
interpreter = (ROOT / 'libultraship/src/fast/interpreter.cpp').read_text()
for name in ('ZEPHYR', 'ZEPHYR_EYE'):
    assert name + ',' in header
    assert 'SHADER_OPT(' + name + ')' in interpreter
assert 'mHydromancerMode == 5' in interpreter
assert re.search(r'\(!useModelOpacity \|\| useLight \|\| useSoul \|\| useWind(?: \|\| \w+)*\)', interpreter)
assert int(re.search(r'mode >= 1 && mode <= (\d+)', interpreter).group(1)) >= 5
for p in paths:
    shader = p.read_text()
    assert 'o_toon && !o_hydromancer && !o_luminary && !o_soulweaver && !o_zephyr' in shader
    assert '@if(o_zephyr_eye)' in shader and 'zephyrNormal' in shader
for backend in ('gfx_opengl.cpp', 'gfx_direct3d11.cpp', 'gfx_metal_shader.cpp'):
    src = (ROOT / 'libultraship/src/fast/backends' / backend).read_text()
    for role in ('zephyr', 'zephyr_eye'):
        assert f'"o_{role}", cc_features.opt_{role}' in src
print('PASS independent Zephyr body/eye flags, shared packed eye path and native opacity scope')

body, eye = [extract(paths[0], part) for part in ('AIR', 'EYE')]
with tempfile.TemporaryDirectory(prefix='zephyr-') as tmp:
    tmp = Path(tmp)
    for variant in ('body', 'unlit_body', 'lit_eye', 'unlit_eye', 'fade', 'fading_eye'):
        (tmp / (variant + '.vert')).write_text(
            '#version 300 es\nprecision highp float;\nin vec4 pos; in vec3 n; out vec3 vNormal;\n'
            'void main(){gl_Position=pos;vNormal=n;}\n')
        normal = 'vec3(0.0,0.0,1.0)' if 'unlit' in variant else 'vNormal'
        albedo = 'vec3(albedo.r)' if 'eye' in variant else 'albedo.rgb'
        shader = ('#version 300 es\nprecision highp float;\nin vec3 vNormal; out vec4 frag;\n'
                  'uniform float phase;uniform vec4 albedo;uniform float modelOpacity;\n' + body + eye +
                  '\nvoid main(){ vec3 rgb=zephyrSurface(' + albedo + ',' + normal +
                  ',gl_FragCoord.xy,phase);')
        if 'eye' in variant:
            shader += 'rgb=zephyrEye(rgb,albedo.rgb,phase);'
        alpha = 'albedo.a * modelOpacity' if 'fad' in variant else 'albedo.a'
        (tmp / (variant + '.frag')).write_text(shader + 'frag=vec4(rgb,' + alpha + ');}\n')
    subprocess.run([sys.executable, str(ROOT / 'tests/cel_render_backends/compile_glsl.py'), str(tmp)],
                   check=True)
