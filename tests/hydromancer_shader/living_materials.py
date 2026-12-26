"""Compile the production living-material helper and form draw sections in a GLES 3 harness."""
import re
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SHADERS = ROOT / "libultraship/src/fast/shaders"
FORMS = ["hydromancer", "luminary", "soulweaver", "zephyr", "nightstalker", "pyreborn"]


def section(source, name):
    return source.split("// R3 " + name + " BEGIN")[1].split("// R3 " + name + " END")[0]


def flags_only(source, flags):
    """Select only if/else branches with booleans. Full Prism expansion is a separate test."""
    stack = [True]
    out = []
    for line in source.splitlines():
        code = line.strip()
        if code.startswith("@if("):
            def positive(flag):
                key = flag.strip()
                assert re.fullmatch(r"!?o_\w+", key)
                return (key.lstrip("!") in flags) != key.startswith("!")

            stack.append(any(all(positive(f) for f in group.split("&&"))
                             for group in code[4:-1].split("||")))
        elif code == "@else":
            stack[-1] = not stack[-1]
        elif code == "@end":
            stack.pop()
        elif all(stack):
            out.append(line)
    assert stack == [True]
    return "\n".join(out)


def gl_blocks(source, flags):
    functions = source[source.index("@if(o_hydromancer)\n// HYDROMANCER WATER"):
                       source.index("@end", source.index("// NIGHTSTALKER COVERAGE END")) + 4]
    draw = source[source.index("@if(o_medallion)\n        // R3 DRAW BEGIN"):
                  source.index("@if(o_spiritual_caustic)", source.index("// R3 DRAW END"))]
    surface = section(source, "SURFACE") if "o_medallion" in flags else ""
    return (flags_only(surface + "\n" + functions, flags),
            flags_only(draw, flags))


def math_key(source):
    # Exclude only language-specific declarations and texture access.
    surface = section(source, "SURFACE")
    body = surface[surface.index("n = dot(n,n)"):]
    body = re.sub(r"// R4 TRANSMISSION BEGIN.*?// R4 TRANSMISSION END", "", body, flags=re.S)
    draw = section(source, "DRAW")
    draw = draw[draw.index("float luma"):draw.index("living = livingSurface")] + draw[draw.index("float face"):]
    return re.sub(r"\s+", "", (body + draw).replace("float3", "vec3").replace("float4", "vec4")
                  .replace("float2", "vec2").replace("lerp(", "mix(").replace("texel.xyz", "texel.rgb"))


def main():
    sources = [(SHADERS / path).read_text() for path in
               ("opengl/default.shader.glsl", "directx/default.shader.hlsl", "metal/default.shader.metal")]
    assert len({math_key(s) for s in sources}) == 1
    for source in sources:
        assert source.count("if (!useLiving)") == 8
        assert "z > -1000.0" in source and "useLiving = false" in section(source, "DRAW")
        assert "extent.x > 1.0" in source and "medallionScene" in source
        assert "texel.a" not in section(source, "DRAW") and "texel.w" not in section(source, "DRAW")
        assert "discard" not in section(source, "DRAW")
    for source in sources:
        water = section(source, "SURFACE").split("@if(o_hydromancer)", 2)[-1].split("@end", 1)[0]
        assert "normalize(n+slope-n*dot(n,slope))" in water
        assert ".021+.979*pow(1.-facing,5.)" in water
        assert "exp(-travel*" in water and "transmitted" in water and "reflected" in water
        assert water.count("MEDALLION_SAMPLE(") == 2
        assert "ridge(" not in water and "sheet.a" not in water and "eddy.a" not in water
    assert "extent.y / extent.x, 1.0" in sources[0]
    assert all("extent.y / extent.x, -1.0" in s for s in sources[1:])
    print("PASS R4 water optics, shared form math, refraction coordinates, scope and alpha preservation", flush=True)
    with tempfile.TemporaryDirectory(prefix="r3-forms-") as tmp:
        for form in FORMS:
            name = "o_" + form
            cases = [("body", set()), ("eye", {name + "_eye"}), ("opaque", set()), ("unlit", {name + "_eye"})]
            if form in ("pyreborn", "nightstalker"):
                cases.append(("mask", {name + "_hair", name + "_hair_mask"}))
            if form == "nightstalker":
                cases.extend([("veil", {name + "_veil"}), ("blink", {name + "_blink"})])
            if form == "soulweaver":
                cases.extend([("echo", {name + "_echo"}), ("echo-eye", {name + "_echo", name + "_eye"})])
            for case, extra in cases:
                flags = {name} | extra
                if case != "unlit":
                    flags.update(["o_toon", "o_medallion"])
                elif form == "hydromancer":
                    flags.remove(name)
                functions, draw = gl_blocks(sources[0], flags)
                assert ("medallionScene" in functions) == ("o_hydromancer" in flags and "o_medallion" in flags)
                vertex = """#version 300 es
precision highp float;
in vec4 pos; in vec3 n; in vec3 q;
out vec3 vNormal; out vec3 vFormPosition;
void main(){gl_Position=pos;vNormal=n;vFormPosition=q;}
"""
                fragment = """#version 300 es
precision highp float;
precision highp sampler3D;
in vec3 vNormal; in vec3 vFormPosition; out vec4 frag;
uniform sampler3D medallionField;
uniform float noise_scale, medallion_seconds, shadow_eye_phase;
uniform vec2 vTexCoordAdj0;
uniform vec4 texVal0;
"""
                if form == "hydromancer":
                    fragment += "uniform sampler2D medallionScene;\n"
                fragment += functions + "\nvoid main(){\n"
                fragment += "vec3 texel=texVal0.rgb;\n" if case == "opaque" else "vec4 texel=texVal0;\n"
                fragment += draw + "\nfrag=vec4(texel.rgb,texVal0.a);}\n"
                path = Path(tmp) / (form + "-" + case)
                path.with_suffix(".vert").write_text(vertex)
                path.with_suffix(".frag").write_text(fragment)
        subprocess.run([sys.executable, str(ROOT / "tests/cel_render_backends/compile_glsl.py"), tmp], check=True)


if __name__ == "__main__":
    main()
