#!/usr/bin/env python3
"""Verify the production gold material math and eye/opacity shader variants.

Interpreter scope and alpha/depth behavior are covered by the existing
run_gfx_triangle_run_tests.py recording-backend regression. This test validates
cross-backend math parity and compiles isolated shader functions on EGL/GLES;
platform template compilation and game visual approval remain separate.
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
    return path.read_text().split('// LUMINARY ' + name + ' BEGIN')[1].split(
        '// LUMINARY ' + name + ' END')[0].split('\n', 1)[1]

def normalize(src):
    src = re.sub(r'//[^\n]*', '', src)
    for a, b in [('float3', 'vec3'), ('float2', 'vec2'), ('lerp', 'mix'), ('rsqrt', 'inversesqrt')]:
        src = re.sub(r'\b'+a+r'\b', b, src)
    return re.sub(r'\s+', '', src)

for name in ('LIGHT', 'EYE'):
    variants = [extract(p, name) for p in paths]
    assert normalize(variants[0]) == normalize(variants[1]) == normalize(variants[2])
    assert not re.search(r'\b(?:for|while|pow|texture|texture2D)\s*\(', re.sub(r'//[^\n]*', '', variants[0]))
    assert variants[0].count('sin(') == (3 if name == 'LIGHT' else 1)
    print('PASS identical GL/D3D/Metal Luminary '+name+' shader math', flush=True)
header = (ROOT / 'libultraship/include/fast/interpreter.h').read_text()
interpreter = (ROOT / 'libultraship/src/fast/interpreter.cpp').read_text()
assert 'LUMINARY,' in header and 'LUMINARY_EYE,' in header
assert 'mHydromancerMode == 1' in interpreter and 'mHydromancerMode == 2' in interpreter
assert 'useLight ? SHADER_OPT(LUMINARY_EYE) : SHADER_OPT(HYDROMANCER_EYE)' in interpreter
assert 'nextMode != gfx->mHydromancerMode' in interpreter
for p in paths:
    shader = p.read_text()
    assert 'o_toon && !o_hydromancer && !o_luminary' in shader
    assert 'luminaryNormal' in shader and '@if(o_luminary_eye)' in shader
    assert 'o_hydromancer_eye || o_luminary || o_luminary_eye' in shader
for backend in ['gfx_opengl.cpp', 'gfx_direct3d11.cpp', 'gfx_metal_shader.cpp']:
    src = (ROOT / 'libultraship/src/fast/backends' / backend).read_text()
    assert '"o_luminary", cc_features.opt_luminary' in src
    assert '"o_luminary_eye", cc_features.opt_luminary_eye' in src
print('PASS independent body/eye shader options, ordinary/water/light modes and matching backend flags')

light, eye = [extract(paths[0], part) for part in ('LIGHT', 'EYE')]
with tempfile.TemporaryDirectory(prefix='luminary-') as tmp:
    tmp = Path(tmp)
    for name in ('body', 'unlit_body', 'lit_eye', 'unlit_eye', 'echo'):
        (tmp/(name+'.vert')).write_text(
            '#version 300 es\nprecision highp float;\nin vec4 pos; in vec3 n; out vec3 vNormal;\n'
            'void main(){gl_Position=pos;vNormal=n;}\n')
        normal = 'vec3(0.0,0.0,1.0)' if 'unlit' in name else 'vNormal'
        albedo = 'vec3(albedo.r)' if 'eye' in name else 'albedo.rgb'
        shader = ('#version 300 es\nprecision highp float;\nin vec3 vNormal; out vec4 frag;\n'
                  'uniform float phase;uniform vec4 albedo;uniform float modelOpacity;\n'+light+eye+
                  '\nvoid main(){ vec3 rgb=luminarySurface('+albedo+','+normal+',gl_FragCoord.xy,phase);')
        if 'eye' in name:
            shader += 'rgb=luminaryEye(rgb,albedo.rgb,phase);'
        # The actual template also applies model opacity after native alpha.
        alpha = 'albedo.a * modelOpacity' if name == 'echo' else 'albedo.a'
        (tmp/(name+'.frag')).write_text(shader + 'frag=vec4(rgb,'+alpha+');}\n')
    subprocess.run([sys.executable, str(ROOT / 'tests/cel_render_backends/compile_glsl.py'), str(tmp)],check=True)
