#!/usr/bin/env python3
"""Bake the Ice release geometry and grayscale IA8 tiles. The game uses checked-in output."""
from math import cos, pi, sin, tau
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "combo/render/ice_spin"
ART = ROOT / "tools/spin_styles/ice_release"
GROUND, CREST, INCLUSIONS, SOLID = range(4)
STATIONARY, CUTTING_EDGES, BLADES, FIRST_FLECK = range(4)
FACES = (  # Diffuse intensity, glint range, opacity, material
    (.2367, .1334, .80, INCLUSIONS), (.6006, .2770, .94, INCLUSIONS),
    (.8291, .1913, .98, SOLID), (.4165, .2882, .77, INCLUSIONS),
    (.1190, .1174, .56, INCLUSIONS), (.2793, .1392, .55, INCLUSIONS),
)


def ring_point(angle, radius, height):
    return (radius * cos(angle), height, radius * sin(angle))


def vertex(point, shade, alpha, u=0, v=0):
    # Fast3D adds half a texel for bilerp. The authored T spans the centers
    # of the first and last rows; S wraps horizontally.
    return (*[round(value * 480) for value in point], round((128 * u - .5) * 32),
            round(31 * v * 32), round(255 * shade), round(255 * alpha))


class Mesh:
    def __init__(self):
        self.vertices = []
        self.strips = []
        self.flecks = []
        self.triangles = 0

    def strip(self, data, lanes, material, model, glint=0):
        assert len(data) <= 32 and (lanes == 0 or len(data) % lanes == 0)
        center = [round(sum(v[i] for v in data) / len(data)) for i in range(3)]
        self.strips.append((len(self.vertices), len(data), lanes, material, model, round(glint * 255), *center))
        self.vertices.extend(data)
        self.triangles += 4 if not lanes else 2 * (len(data) // lanes - 1) * (lanes - 1)


def build(great):
    mesh = Mesh()
    height = 1 if great else .80
    for material, lanes, repeats in ((GROUND, 3, 3), (CREST, 4, 2)):
        for first in range(0, 64, 4):
            data = []
            for i in range(first, first + 5):
                angle = i * tau / 64
                for j in range(lanes):
                    f = j / (lanes - 1)
                    if material == GROUND:
                        radius = 2.05 + f * 1.68
                        y = .065 + .10 * sin(pi * f) + .03 * f
                        opacity = (.53 + .43 * sin(pi * f)) * .94
                        shade = .9078
                    else:
                        radius = 2.94 + .83 * f
                        y = .095 + height * f * (1.14 + .12 * sin(2 * angle - .7))
                        opacity = .96 - .12 * f
                        shade = .9215
                    data.append(vertex(ring_point(angle, radius, y), shade, opacity, i * repeats / 64 + .14 * f, f))
            mesh.strip(data, lanes, material, STATIONARY)

    for k in range(7 if great else 5):
        radius = 2.74 + .6 * ((k * 23) % 11) / 11
        sweep = .76 + .62 * ((k * 3) % 7) / 7
        data = []
        for j in range(13):
            t = j / 12
            weight = sin(pi * t) ** .78
            for flank in (0, 1):
                point = ring_point(k * 2.39996 - sweep * t, radius + .32 * t + flank * .11 * weight,
                                   .12 + .12 * weight + .32 * t * t + flank * .035 * weight)
                data.append(vertex(point, .8497 + .1503 * t, (.32 + .63 * t) * weight))
        mesh.strip(data, 2, SOLID, CUTTING_EDGES)

    mesh.dynamic_start = len(mesh.vertices)
    groups = ((.20, 1, 1), (2.60, .73, .83), (4.50, .88, .92)) if great else ((.25, 1, 1), (3.32, .83, .94))
    stops = (0, .14, .32, .51, .70, .84, .94, 1)
    cross = ((-.40, -.26), (-.56, .15), (-.26, .46), (-.035, .52), (.56, -.04), (.14, -.50))
    for index, (center, lift, length) in enumerate(groups):
        for offset, base_r, arc, tip, width, low, seed in (
            (0, 2.80, .97, 1.78, .92, .10, index * .36),
            (.30, 2.94, .79, 1.06, .70, .10, index * .29 + .12),
            (.45, 2.83, .61, .63, .44, .12, index * .40 + .20),
        ):
            for face, (shade, glint, gain, material) in enumerate(FACES):
                data = []
                for t in stops:
                    weight = sin(pi * t) ** .66 * (1 - .44 * t)
                    angle = center + offset - arc * length * t
                    for side, tex_y in ((face, .12), ((face + 1) % 6, .91)):
                        x, y = cross[side]
                        r = base_r + .65 * t + .06 * sin(pi * t) + x * width * height * weight
                        h = low + tip * lift * height * (.18 * t + .82 * t ** 1.44) + y * width * height * weight
                        data.append(vertex(ring_point(angle, r, h), shade, gain * (.68 + .32 * t), seed + .86 * t, tex_y))
                mesh.strip(data, 2, material, BLADES, glint)

    for i in range(18 if great else 12):
        center = groups[i % len(groups)][0]
        u = ((i * 73 + 19) % 101) / 101
        v = ((i * 59 + 41) % 97) / 97
        mesh.flecks.append((center - .68 + 1.08 * (u - .5), 3.08 + .92 * v, (.36 + u * 1.22) * height, .30 + .17 * v))
        length, rise, width = .075 + .19 * v, .062 + .065 * u, .029 + .025 * u
        points = ((0, -.63 * rise, .63 * length), (width, -.035, 0), (0, rise, -length),
                  (-.77 * width, .77 * .035, 0), (0, .038 + .026 * v, 0))
        data = [vertex(p, shade, .90) for p, shade in zip(points, (.5462, .2813, .9524, .8219, .9471))]
        mesh.strip(data, 0, SOLID, FIRST_FLECK + i)
    assert mesh.triangles == (1636 if great else 1312)
    return mesh


def array(ctype, name, lines):
    return f"static const {ctype} {name}[] = {{\n" + "".join(f"    {line},\n" for line in lines) + "};\n"


def emit():
    prefix = "// Generated by scripts/assets/build_ice_spin_release.py.\n// clang-format off\n"
    geometry = prefix
    for size in ("Regular", "Great"):
        mesh = build(size == "Great")
        label = "sIce" + size
        geometry += array("Vtx", label + "Vertices", ("CW_ICE_VERTEX(" + ", ".join(map(str, v)) + ")" for v in mesh.vertices))
        geometry += array("CwIceStrip", label + "Strips", ("{ " + ", ".join(map(str, s[:6])) + ", { " +
                              ", ".join(map(str, s[6:])) + " } }" for s in mesh.strips))
        geometry += array("CwIceFleck", label + "Flecks", ("{ " + ", ".join(f"{f:.8f}f" for f in row) + " }" for row in mesh.flecks))
        geometry += (f"static const CwIceMesh {label} = {{ {label}Vertices, {label}Strips, {label}Flecks, "
                     f"{len(mesh.vertices)}, {mesh.dynamic_start}, {len(mesh.strips)}, {len(mesh.flecks)}, {mesh.triangles} }};\n")
    (OUT / "geometry.inc").write_text(geometry + "// clang-format on\n")
    textures = prefix + "static const ALIGN_ASSET(8) uint8_t sIceTextures[3][128 * 32] = {\n"
    for name in ("wake", "crest", "inclusions"):
        with Image.open(ART / (name + ".png")) as source:
            assert source.mode == "LA" and source.size == (128, 32)
            packed = []
            pixels = source.tobytes()
            for intensity, alpha in zip(pixels[::2], pixels[1::2]):
                assert intensity % 17 == alpha % 17 == 0
                packed.append((intensity // 17) << 4 | alpha // 17)
        textures += "    { // " + name + "\n"
        for start in range(0, len(packed), 24):
            textures += "        " + ", ".join(f"0x{x:02x}" for x in packed[start:start + 24]) + ",\n"
        textures += "    },\n"
    (OUT / "textures.inc").write_text(textures + "};\n// clang-format on\n")


if __name__ == "__main__":
    emit()
