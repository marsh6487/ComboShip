"""Bake transparent HUD atlases from export_seasons.cpp weather samples."""
import argparse
import ctypes as C
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageFilter

from gl_context import context, gl, integer, ptr, uint

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("samples", type=Path, help="weather.bin from export_seasons.cpp")
parser.add_argument("destination", type=Path)
args = parser.parse_args()
args.destination.mkdir(parents=True, exist_ok=True)

CELL = 64
COLS = 10
ROWS = 8
FRAMES = COLS * ROWS
NAMES = ("Spring", "Summer", "Autumn", "Winter")
SAMPLE_SIZE = 192

data = args.samples.read_bytes()
frame_count, tile_size = struct.unpack_from("<II", data)
intensity = np.frombuffer(data, np.uint8, tile_size**2, 8).reshape(tile_size, tile_size)
vertex_type = np.dtype([("pos", "<f4", 3), ("rgba", "u1", 4), ("uv", "<f4", 2)])
offset = 8 + tile_size**2
native_frames = []
for _ in range(frame_count):
    effects = []
    for _ in NAMES:
        for _ in range(2):
            count, = struct.unpack_from("<I", data, offset)
            offset += 4
            effects.append(np.frombuffer(data, vertex_type, count, offset))
            offset += count * vertex_type.itemsize
    native_frames.append(effects)
assert offset == len(data)

size = SAMPLE_SIZE
context(size, size)
F = C.c_float
D = C.c_double
clear_color = gl("glClearColor", None, F, F, F, F)
clear = gl("glClear", None, uint)
enable = gl("glEnable", None, uint)
disable = gl("glDisable", None, uint)
blend = gl("glBlendFuncSeparate", None, uint, uint, uint, uint)
viewport = gl("glViewport", None, integer, integer, integer, integer)
matrix_mode = gl("glMatrixMode", None, uint)
identity = gl("glLoadIdentity", None)
ortho = gl("glOrtho", None, D, D, D, D, D, D)
rotate = gl("glRotatef", None, F, F, F, F)
begin = gl("glBegin", None, uint)
end = gl("glEnd", None)
vertex = gl("glVertex3f", None, F, F, F)
color = gl("glColor4ub", None, C.c_ubyte, C.c_ubyte, C.c_ubyte, C.c_ubyte)
tex_coord = gl("glTexCoord2f", None, F, F)
gen_textures = gl("glGenTextures", None, integer, C.POINTER(uint))
bind = gl("glBindTexture", None, uint, uint)
tex_parameter = gl("glTexParameteri", None, uint, uint, integer)
tex_image = gl("glTexImage2D", None, uint, integer, integer, integer, integer, integer, uint, uint, ptr)
read = gl("glReadPixels", None, integer, integer, integer, integer, uint, uint, ptr)
texture = uint()
gen_textures(1, C.byref(texture))
bind(0x0DE1, texture.value)
for key in (0x2800, 0x2801):
    tex_parameter(0x0DE1, key, 0x2601)
tex_parameter(0x0DE1, 0x2802, 0x2901)
tex_parameter(0x0DE1, 0x2803, 0x812F)
pixels = np.repeat(intensity[:, :, None], 4, axis=2).copy()
tex_image(0x0DE1, 0, 0x1908, tile_size, tile_size, 0, 0x1908, 0x1401, pixels.ctypes.data)
enable(0x0BE2)
blend(0x0302, 0x0303, 1, 0x0303)
clear_color(0, 0, 0, 0)
viewport(0, 0, size, size)
matrix_mode(0x1701)
identity()
ortho(-38, 38, -38, 38, -100, 100)
matrix_mode(0x1700)
identity()
rotate(12, 1, 0, 0)
rotate(25, 0, 1, 0)

def render_frame(season, frame):
    clear(0x4000)
    for layer in range(2):
        (enable if layer else disable)(0x0DE1)
        begin(0x0004)
        for point, rgba, uv in native_frames[frame][season * 2 + layer]:
            color(*map(int, rgba))
            if layer:
                tex_coord(uv[0] - ((frame // 4) % 32) / 32, uv[1])
            vertex(*point)
        end()
    output = np.empty((size, size, 4), np.uint8)
    read(0, 0, size, size, 0x1908, 0x1401, output.ctypes.data)
    return output[::-1].copy()

def straight_alpha(output):
    output = output.astype(np.float32)
    alpha = output[:, :, 3:4]
    rgb = output[:, :, :3] * (255 / np.maximum(alpha, 1))
    alpha = np.minimum(alpha * 1.3, 255)
    return Image.fromarray(np.concatenate((rgb, alpha), axis=2).clip(0, 255).astype(np.uint8))

def with_shadow(image):
    # Put the particle outlines in the image so the same art can be replaced as a unit.
    shadow = Image.new("RGBA", image.size, (10, 18, 29))
    alpha = image.getchannel("A").filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(1.4))
    shadow.putalpha(alpha.point(lambda a: round(a * 0.33)))
    return Image.alpha_composite(shadow, image)

for season, name in enumerate(NAMES):
    atlas = Image.new("RGBA", (COLS * CELL, ROWS * CELL))
    for index in range(FRAMES):
        # The sun rays return to their first position at tick 128.
        native = index * 128 // FRAMES if season == 1 else index
        raw = render_frame(season, native)
        # Crossfade the end of the longer leaf and snow cycles into the first frame.
        if season >= 2 and index < 12:
            ratio = index / 12
            ratio = ratio * ratio * (3 - 2 * ratio)
            tail = render_frame(season, index + FRAMES)
            raw = np.rint(tail * (1 - ratio) + raw * ratio).astype(np.uint8)
        icon = with_shadow(straight_alpha(raw))
        atlas.paste(icon.resize((CELL, CELL), Image.Resampling.LANCZOS),
                    ((index % COLS) * CELL, (index // COLS) * CELL))
    atlas.save(args.destination / (name.lower() + ".png"), optimize=True)
