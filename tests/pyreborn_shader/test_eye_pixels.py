#!/usr/bin/env python3
"""Render the production GL eye fragment at controlled UVs/phases in EGL."""
from ctypes import (CDLL, POINTER, byref, c_char_p, c_float, c_int, c_uint,
                    c_ubyte, c_void_p, create_string_buffer)
from pathlib import Path
import sys

egl = CDLL('libEGL.so.1')
gl = CDLL('libGLESv2.so.2')


def bind(lib, name, ret, *args):
    f = getattr(lib, name)
    f.restype = ret
    f.argtypes = list(args)
    return f


def ints(*items):
    return (c_int * len(items))(*items)


def require(result, description):
    if not result:
        raise RuntimeError(description)


get_display = bind(egl, 'eglGetPlatformDisplay', c_void_p, c_uint, c_void_p, POINTER(c_int))
initialize = bind(egl, 'eglInitialize', c_uint, c_void_p, POINTER(c_int), POINTER(c_int))
bind_api = bind(egl, 'eglBindAPI', c_uint, c_uint)
choose_config = bind(egl, 'eglChooseConfig', c_uint, c_void_p, POINTER(c_int), POINTER(c_void_p), c_int, POINTER(c_int))
create_surface = bind(egl, 'eglCreatePbufferSurface', c_void_p, c_void_p, c_void_p, POINTER(c_int))
create_context = bind(egl, 'eglCreateContext', c_void_p, c_void_p, c_void_p, c_void_p, POINTER(c_int))
make_current = bind(egl, 'eglMakeCurrent', c_uint, c_void_p, c_void_p, c_void_p, c_void_p)
destroy_context = bind(egl, 'eglDestroyContext', c_uint, c_void_p, c_void_p)
destroy_surface = bind(egl, 'eglDestroySurface', c_uint, c_void_p, c_void_p)
terminate = bind(egl, 'eglTerminate', c_uint, c_void_p)

create_shader = bind(gl, 'glCreateShader', c_uint, c_uint)
shader_source = bind(gl, 'glShaderSource', None, c_uint, c_int, POINTER(c_char_p), POINTER(c_int))
compile_shader = bind(gl, 'glCompileShader', None, c_uint)
shader_info = bind(gl, 'glGetShaderiv', None, c_uint, c_uint, POINTER(c_int))
shader_log = bind(gl, 'glGetShaderInfoLog', None, c_uint, c_int, POINTER(c_int), c_void_p)
create_program = bind(gl, 'glCreateProgram', c_uint)
attach_shader = bind(gl, 'glAttachShader', None, c_uint, c_uint)
link_program = bind(gl, 'glLinkProgram', None, c_uint)
program_info = bind(gl, 'glGetProgramiv', None, c_uint, c_uint, POINTER(c_int))
program_log = bind(gl, 'glGetProgramInfoLog', None, c_uint, c_int, POINTER(c_int), c_void_p)
use_program = bind(gl, 'glUseProgram', None, c_uint)
uniform_location = bind(gl, 'glGetUniformLocation', c_int, c_uint, c_char_p)
uniform1 = bind(gl, 'glUniform1f', None, c_int, c_float)
uniform2 = bind(gl, 'glUniform2f', None, c_int, c_float, c_float)
uniform3 = bind(gl, 'glUniform3f', None, c_int, c_float, c_float, c_float)
uniform4 = bind(gl, 'glUniform4f', None, c_int, c_float, c_float, c_float, c_float)
viewport = bind(gl, 'glViewport', None, c_int, c_int, c_int, c_int)
disable = bind(gl, 'glDisable', None, c_uint)
draw_arrays = bind(gl, 'glDrawArrays', None, c_uint, c_int, c_int)
read_pixels = bind(gl, 'glReadPixels', None, c_int, c_int, c_int, c_int, c_uint, c_uint, c_void_p)
get_gl_error = bind(gl, 'glGetError', c_uint)
delete_shader = bind(gl, 'glDeleteShader', None, c_uint)
delete_program = bind(gl, 'glDeleteProgram', None, c_uint)


def compile(src, kind):
    shader = create_shader(kind)
    source = src.encode()
    shader_source(shader, 1, (c_char_p * 1)(source), ints(len(source)))
    compile_shader(shader)
    ok = c_int()
    shader_info(shader, 0x8B81, byref(ok))
    if not ok.value:
        log = create_string_buffer(16384)
        shader_log(shader, len(log), None, log)
        raise RuntimeError(log.value.decode())
    return shader


d = get_display(0x31DD, None, None)
require(d, 'No surfaceless EGL display')
require(initialize(d, None, None), 'Cannot initialize EGL')
surface = context = program = None
shaders = []
try:
    require(bind_api(0x30A0), 'Cannot bind GLES')
    config, count = c_void_p(), c_int()
    # RGBA8888 for an exact per-channel regression against unmodified color.
    require(choose_config(d, ints(0x3033, 1, 0x3040, 0x40,
                                  0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8,
                                  0x3038), byref(config), 1, byref(count)), 'Cannot choose config')
    require(count.value, 'No RGBA8 GLES3 config')
    surface = create_surface(d, config, ints(0x3057, 1, 0x3056, 1, 0x3038))
    context = create_context(d, config, None, ints(0x3098, 3, 0x3038))
    require(surface and context and make_current(d, surface, surface, context), 'Cannot activate context')
    shaders.append(compile('''#version 300 es
void main() {
    vec2 xy=vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    gl_Position=vec4(xy,0.0,1.0);
}
''', 0x8B31))
    eye = Path(sys.argv[1]).read_text()
    shaders.append(compile('''#version 300 es
precision highp float;
uniform vec4 baseColor;
uniform vec3 packedMask;
uniform vec2 uv;
uniform float phase;
uniform float enabled;
out vec4 frag;
''' + eye + '''
void main() {
    vec3 rgb = enabled > 0.5 ? pyrebornEye(baseColor.rgb, packedMask, uv, phase) : baseColor.rgb;
    frag = vec4(rgb,baseColor.a);
}
''', 0x8B30))
    program = create_program()
    for sh in shaders:
        attach_shader(program, sh)
    link_program(program)
    ok = c_int()
    program_info(program, 0x8B82, byref(ok))
    if not ok.value:
        log = create_string_buffer(16384)
        program_log(program, len(log), None, log)
        raise RuntimeError(log.value.decode())
    use_program(program)
    locations = {n: uniform_location(program, n.encode()) for n in
                 ('baseColor', 'packedMask', 'uv', 'phase', 'enabled')}
    assert all(v >= 0 for v in locations.values())
    viewport(0, 0, 1, 1)
    disable(0x0BD0)  # no dithering when comparing texture pixels
    uniform4(locations['baseColor'], 0.20, 0.12, 0.05, 0.80)

    def pixel(mask, phase, uv=(0.27, 0.38), enabled=True):
        uniform3(locations['packedMask'], *mask)
        uniform2(locations['uv'], *uv)
        uniform1(locations['phase'], phase)
        uniform1(locations['enabled'], 1.0 if enabled else 0.0)
        draw_arrays(0x0004, 0, 3)
        rgba = (c_ubyte * 4)()
        read_pixels(0, 0, 1, 1, 0x1908, 0x1401, rgba)
        require(get_gl_error() == 0, 'GL error during eye readback')
        return tuple(rgba)

    base = pixel((0.8, 1.0, 1.0), 0.0, enabled=False)
    assert base[3] == 204
    for phase in (0.0, 0.07, 0.19, 0.31, 0.52, 0.83, 0.999):
        for mask in ((0.20, 0.0, 0.0), (0.99, 0.0, 1.0), (0.4, 0.01, 0.5)):
            assert pixel(mask, phase) == base, 'off-aperture pixel changed'
    for phase in (0.0, 0.07, 0.31, 0.52, 0.83):
        edge = pixel((0.4, 0.35, 0.60), phase)
        core = pixel((0.4, 1.0, 1.0), phase)
        assert base[0] < edge[0] < core[0] and core[3] == edge[3] == base[3]
        assert core[0] >= 240 and core[1] >= 220 and core[2] >= 85
    colors = {pixel((0.4, 1.0, 1.0), i / 48.0) for i in range(48)}
    assert len(colors) >= 12, 'gold-white core does not animate'
    assert pixel((0.4, 1.0, 1.0), 0.19, (0.27, 0.38)) != pixel(
        (0.4, 1.0, 1.0), 0.19, (0.29, 0.40)), 'flow is not UV-local'
    assert pixel((0.4, 1.0, 1.0), 0.0) == pixel((0.4, 1.0, 1.0), 1.0), 'phase wraps discontinuously'
    print('PASS rendered closed/off-aperture pixels unchanged (including B-only halo), graded edge, '
          'animated gold-white UV-local core, native alpha preserved and phase wraps')
finally:
    if program:
        delete_program(program)
    for sh in shaders:
        delete_shader(sh)
    make_current(d, None, None, None)
    if context:
        destroy_context(d, context)
    if surface:
        destroy_surface(d, surface)
    terminate(d)
