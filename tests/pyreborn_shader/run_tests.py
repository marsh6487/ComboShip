#!/usr/bin/env python3
"""Verify Pyreborn's lightweight molten material and strict aperture on all backend templates.

The shader excerpts are compiled/link-tested and the eye function is also
rendered/read back at test pixels in Mesa GLES 3. This does not constitute a
native driver/gameplay test or validate the in-game model/UV alignment.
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
    return path.read_text().split('// PYREBORN ' + name + ' BEGIN')[1].split(
        '// PYREBORN ' + name + ' END')[0].split('\n', 1)[1]


def normalize(src):
    src = re.sub(r'//[^\n]*', '', src)
    for a, b in [('float3', 'vec3'), ('float2', 'vec2'), ('lerp', 'mix'), ('rsqrt', 'inversesqrt')]:
        src = re.sub(r'\b' + a + r'\b', b, src)
    return re.sub(r'\s+', '', src)


for name in ('SURFACE', 'EYE', 'HAIR'):
    variants = [extract(p, name) for p in paths]
    assert normalize(variants[0]) == normalize(variants[1]) == normalize(variants[2])
    assert not re.search(r'\b(?:for|while|pow|texture|texture2D|texture3D)\s*\(',
                         re.sub(r'//[^\n]*', '', variants[0]))
    assert variants[0].count('sin(') <= {'SURFACE': 4, 'EYE': 3, 'HAIR': 0}[name]
    print('PASS identical bounded GL/D3D/Metal Pyreborn ' + name + ' math', flush=True)

header = (ROOT / 'libultraship/include/fast/interpreter.h').read_text()
interpreter = (ROOT / 'libultraship/src/fast/interpreter.cpp').read_text()
flags = ('PYREBORN', 'PYREBORN_EYE', 'PYREBORN_HAIR', 'PYREBORN_HAIR_MASK')
for name in flags:
    assert name + ',' in header
    assert 'SHADER_OPT(' + name + ')' in interpreter
assert 'const bool useFire = mHydromancerMode == 10 && !is_rect && mShaderStack.empty() && !useModelTint;' in interpreter
assert int(re.search(r'mode >= 1 && mode <= (\d+)', interpreter).group(1)) >= 10
assert 'primaryTexture && primaryTexture->HasHydromancerEyeMask' in interpreter
assert 'original.GetHydromancerEyeVariant()' in interpreter and 'original.HasBaselineShadowHair' in interpreter
material = (ROOT / 'combo/render/PyrebornMaterial.h').read_text()
assert '#define PYREBORN_MATERIAL_MODE 10' in material
assert material.count('gSPHydromancerMaterial') == 4
assert material.count('PYREBORN_MATERIAL_MODE') == 3
for p in paths:
    shader = p.read_text()
    for opt in ('eye', 'hair', 'hair_mask'):
        assert '@if(o_pyreborn_' + opt + ')' in shader
    assert '!o_nightstalker && !o_pyreborn' in shader
    eye = extract(p, 'EYE')
    assert 'smoothstep(0.02, 0.85, eyeMask.g)' in eye
    assert 'if (aperture <= 0.0) return base;' in eye
    assert 'uv.y * 170.0' in eye
    # The native eye/body/hair fragment code may write RGB only; never the
    # combiner alpha or fragment depth, and no extra texture sampling.
    fragment = shader.split('        @if(o_pyreborn)\n', 1)[1].split('        @if(o_nightstalker)\n', 1)[0]
    assert not re.search(r'texel\.(?:a|w)\s*=|discard|texel\s*=', fragment)
for backend in ('gfx_opengl.cpp', 'gfx_direct3d11.cpp', 'gfx_metal_shader.cpp'):
    src = (ROOT / 'libultraship/src/fast/backends' / backend).read_text()
    for name in flags:
        n = name.lower()
        assert f'"o_{n}", cc_features.opt_{n}' in src
print('PASS independent fire material flags, recognized iris/hair variants, native coverage and local UV flow')

body, eye, hair = [extract(paths[0], part) for part in ('SURFACE', 'EYE', 'HAIR')]
with tempfile.TemporaryDirectory(prefix='pyreborn-shaders-') as tmp:
    tmp = Path(tmp)
    for variant in ('body', 'unlit_body', 'lit_eye', 'unlit_eye', 'hair', 'masked_hair', 'fading_eye'):
        (tmp / (variant + '.vert')).write_text(
            '#version 300 es\nprecision highp float;\nin vec4 pos; in vec3 n; out vec3 vNormal;\n'
            'void main(){gl_Position=pos;vNormal=n;}\n')
        normal = 'vec3(0.0,0.0,1.0)' if 'unlit' in variant else 'vNormal'
        albedo = 'vec3(albedo.r)' if 'eye' in variant else 'vec3(albedo.g)' if variant == 'masked_hair' else 'albedo.rgb'
        shader = ('#version 300 es\nprecision highp float;\nin vec3 vNormal; out vec4 frag;\n'
                  'uniform float phase;uniform vec4 albedo;uniform vec2 uv;uniform float modelOpacity;\n'
                  + body + eye + hair +
                  '\nvoid main(){ vec3 rgb=pyrebornSurface(' + albedo + ',' + normal +
                  ',gl_FragCoord.xy,phase);')
        if 'eye' in variant:
            shader += 'rgb=pyrebornEye(rgb,albedo.rgb,uv,phase);'
        if 'hair' in variant:
            mask = 'albedo.b' if variant == 'masked_hair' else '1.0'
            shader += f'rgb=pyrebornHair(rgb,{normal},albedo.g,{mask});'
        alpha = 'albedo.a * modelOpacity' if variant == 'fading_eye' else 'albedo.a'
        (tmp / (variant + '.frag')).write_text(shader + 'frag=vec4(rgb,' + alpha + ');}\n')
    subprocess.run([sys.executable, str(ROOT / 'tests/cel_render_backends/compile_glsl.py'), str(tmp)], check=True)
    # Isolate the actual eye function, not a CPU re-implementation, and test
    # that neighboring UV texels remain bit-identical to the input color/alpha.
    (tmp / 'eye_function.glsl').write_text(eye)
    subprocess.run([sys.executable, str(Path(__file__).with_name('test_eye_pixels.py')),
                    str(tmp / 'eye_function.glsl')], check=True)
