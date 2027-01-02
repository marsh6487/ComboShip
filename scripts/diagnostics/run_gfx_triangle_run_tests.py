#!/usr/bin/env python3
"""Compile production triangle submission against a recording graphics backend.

No ROM, game archives, GPU, or third-party headers are needed. The interpreter
header, triangle/combiner functions, and backend interface come from production;
only external resource types and the backend are substituted. --benchmark times
CPU submission, not driver/GPU work or game FPS.
"""
import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def function(source, name):
    match = re.search(r"^(?:template\s*<[^>]+>\s*)?(?:[\w:*<>]+\s+)*" + re.escape(name) +
                      r"\([^;{}]*\)\s*(?:const\s*)?\{", source, re.M)
    if not match:
        raise RuntimeError(f"Missing production function: {name}")
    # Ignore braces in comments and literals while retaining source offsets.
    masked = re.sub(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"',
                    lambda m: " " * len(m.group()), source)
    pos, depth = match.end(), 1
    while depth:
        depth += (masked[pos] == "{") - (masked[pos] == "}")
        pos += 1
    return source[match.start():pos] + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--benchmark", action="store_true")
    parser.add_argument("--index-benchmark", action="store_true", help="Time repeated/disjoint indexed submission")
    parser.add_argument("--baseline-ref", help="Compile triangle code/header from this git ref")
    args = parser.parse_args()
    def read(path):
        if args.baseline_ref:
            return subprocess.check_output(["git", "show", f"{args.baseline_ref}:{path}"], cwd=ROOT, text=True)
        return (ROOT / path).read_text(encoding="utf-8")
    source = read("libultraship/src/fast/interpreter.cpp")
    header = read("libultraship/include/fast/interpreter.h")
    api = (ROOT / "libultraship/include/fast/backends/gfx_rendering_api.h").read_text()
    with tempfile.TemporaryDirectory(prefix="triangle-run-") as temporary:
        build = Path(temporary)
        stubs = {
            "fast/interpreter.h": header,
            "fast/backends/gfx_rendering_api.h": api,
            "fast/resource/type/Texture.h": """#pragma once
#include "ship/resource/Resource.h"
namespace Fast {
enum class TextureType { RGBA32bpp = 1, Palette4bpp = 3, Palette8bpp = 4 };
class Texture : public Ship::IResource {
  public:
    TextureType Type = TextureType::Palette8bpp;
    uint16_t Width = 64, Height = 32;
    uint8_t* ImageData = nullptr;
    uint32_t ImageDataSize = 0;
    uint32_t Flags = 0;
    float HByteScale = 1, VPixelScale = 1;
    std::shared_ptr<Texture> shadowVariant;
    std::shared_ptr<Texture> hydromancerEyeVariant;
    std::shared_ptr<Texture> GetHydromancerEyeVariant() { return hydromancerEyeVariant; }
    std::shared_ptr<Texture> GetShadowVariant() { return shadowVariant; }
    std::shared_ptr<Texture> GetShadowEyeAperture() { return shadowVariant; }
    bool NeutralizeShading = false; // Match the production transient material default.
    bool HasShadowIrisAlpha = false;
    bool HasBaselineShadowHair = false;
    bool HasShadowEyeCutout = false;
    bool HasHydromancerEyeMask = false;
    std::shared_ptr<Ship::ResourceInitData> init = std::make_shared<Ship::ResourceInitData>();
    std::shared_ptr<Ship::ResourceInitData> GetInitData() { return init; }
};
}
""",
            "ship/resource/Resource.h": """#pragma once
#include <memory>
#include <string>
namespace Ship {
class IResource { public: virtual ~IResource() = default; inline static const std::string gAltAssetPrefix = "alt/"; };
struct Archive { std::string path; const std::string& GetPath() { return path; } };
struct ResourceInitData { std::string Path; std::shared_ptr<Archive> Parent; };
}
""",
            "imconfig.h": "#pragma once\nusing ImTextureID = unsigned long long;\n",
            "nlohmann/json.hpp": "#pragma once\n#include <initializer_list>\nnamespace nlohmann { struct json { json() = default; json(std::initializer_list<json>) {} template<class T> json(const T&) {} static json array() { return {}; } }; }\n",
        }
        for path, content in stubs.items():
            target = build / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(content)
        # Unused graphics operations are no-ops; observed operations are overridden
        # in RecordingBackend. Keep the actual virtual ABI and production types.
        methods = re.findall(r"virtual\s+([^;{}]+?)\s*=\s*0\s*;", api, re.S)
        defaults = []
        for method in methods:
            defaults.append(method.strip() + " override {" + ("" if method.strip().startswith("void ") else "return {};") + "}")
        (build / "backend_defaults.inc").write_text("\n".join(defaults))
        helpers = source[source.index("static UcodeHandlers ucode_handler_index"):source.index("static std::string GetPathWithoutFileName")]
        names = ["Interpreter::Interpreter", "Interpreter::~Interpreter", "Interpreter::Flush",
                 "Interpreter::LookupOrCreateShaderProgram", "Interpreter::GenerateCC",
                 "Interpreter::LookupOrCreateColorCombiner", "GetTileSizeFromCoordinates",
                 "Interpreter::GfxSpTri1", "gfx_tri1_otr_handler_f3dex2", "gfx_tri1_handler_f3dex2",
                 "gfx_tri1_handler_f3dex", "gfx_tri1_handler_f3d", "gfx_tri2_handler_f3dex",
                 "gfx_quad_handler_f3dex2", "gfx_quad_handler_f3dex", "Interpreter::SpReset",
                 "Interpreter::NormalizeVector", "Interpreter::TransposedMatrixMul", "Interpreter::CalculateNormalDir",
                 "gfx_set_prim_depth_handler_rdp", "gfx_set_key_r_handler_rdp", "gfx_set_key_gb_handler_rdp",
                 "gfx_set_grayscale_handler_custom"]
        if "gfx_scroll_texture_handler_custom(" in source:
            for helper in ("GetRepeatPeriodFromTile", "WrapScrollCoordinate", "gfx_scroll_texture_handler_custom"):
                names.insert(names.index("Interpreter::GfxSpTri1"), helper)
        if "IsPyramidLike(" in source:
            names.insert(names.index("Interpreter::GfxSpTri1"), "IsPyramidLike")
        if "Interpreter::PrepareTriangleState(" in source:
            names.insert(names.index("Interpreter::GfxSpTri1"), "Interpreter::PrepareTriangleState")
        if "Interpreter::GfxSpTri1Impl(" in source:
            names.insert(names.index("Interpreter::GfxSpTri1"), "Interpreter::GfxSpTri1Impl")
        if "Interpreter::TryReusePreludeMaterialBinding(" in source:
            names += ["Interpreter::GetBaseTexturePath", "Interpreter::TryReusePreludeMaterialBinding"]
        if "Interpreter::MedallionEyeScope(" in source:
            names += ["Interpreter::MedallionEyeScope", "Interpreter::DrawMedallionEyeFlames", "Interpreter::AdjXForAspectRatio"]
        if "Interpreter::DrawFieldGrass(" in source:
            names += ["Interpreter::DrawFieldGrass", "gfx_field_grass_handler_custom"]
        if "gfx_hydromancer_material_handler_custom(" in source:
            names.append("gfx_hydromancer_material_handler_custom")
        if "gfx_model_opacity_push_handler_custom(" in source:
            names += ["gfx_model_opacity_push_handler_custom", "gfx_model_opacity_pop_handler_custom"]
        if "TraceAutumnForestDraw(" in source:
            if "AutumnForestLayer(" in source:
                names.insert(names.index("Interpreter::GfxSpTri1Impl"), "AutumnForestLayer")
            names.insert(names.index("Interpreter::GfxSpTri1Impl"), "TraceAutumnForestDraw")
        if "ZoraCosmeticLayer(" in source:
            names.insert(names.index("Interpreter::GfxSpTri1"), "ZoraCosmeticLayer")
        names.insert(names.index("Interpreter::GfxSpTri1"), "Interpreter::GfxDpSetTextureImage")
        # Destructor name needs the same parser, with its tilde included.
        # Preserve the real dynamic-sky helper used by the extracted field-grass handler.
        # Older baseline refs do not contain that command and must remain compilable.
        generated = '#include "fast/FieldSky.h"\n' if "FieldSky::Build(" in source else ""
        generated += "namespace Fast {\nconstexpr size_t MAX_TRI_BUFFER = 256;\nstatic constexpr float N64_PRIM_DEPTH_MAX = 32767.0f;\n" + helpers
        explicit_dispatch = "(*GfxOpcodeHandlerFunc)(Interpreter*" in source
        generated += "static std::weak_ptr<Interpreter> mInstance;\n"
        generated += re.search(r"typedef bool \(\*GfxOpcodeHandlerFunc\).*?;", source).group(0) + "\n"
        if explicit_dispatch:
            generated += "#define GFX_EXPLICIT_DISPATCH 1\n"
        if "Interpreter::TryReusePreludeMaterialBinding(" in source:
            generated += "#define HAS_PRELUDE_MATERIAL_BINDING_REUSE 1\n"
        generated += "\n".join(re.findall(r"^#define C[01].*$", source, re.M)) + "\n"
        if "RestoreShadowTextures(" in source:
            names.insert(0, "RestoreShadowTextures")
        elif "RestoreShadowEyeTextures(" in source:
            names.insert(0, "RestoreShadowEyeTextures")
        if "const bool captureWorld =" in source:
            names += ["Interpreter::SelectToonLight", "Interpreter::GfxSpVertex", "gfx_set_toon_key_handler_custom"]
            generated = "namespace Ship::Math { using std::clamp; }\n#define GFX_HAS_WORLD_CAPTURE_TEST 1\n" + generated
        generated += "\n".join(function(source, name) for name in names)
        generated += source[source.index("class UcodeHandler {"):source.index("static constexpr UcodeHandler rdpHandlers")]
        generated += "\n}\n"
        generated += function(source, "gfx_cc_get_features")
        (build / "triangle_production.inc").write_text(generated)
        binary = build / "triangle-test"
        flags = shlex.split(os.environ.get("GFX_TRIANGLE_TEST_CXXFLAGS", "-O3"))
        if "mFieldWater" in header:
            flags += ["-DGFX_HAS_FIELD_WATER=1"]
        if "mFieldWetness" in header:
            flags += ["-DGFX_HAS_FIELD_WETNESS=1"]
        if "mDynamicRain" in header:
            flags += ["-DGFX_HAS_DYNAMIC_RAIN=1"]
        if "mFieldFog" in header:
            flags += ["-DGFX_HAS_FIELD_FOG=1"]
        if "mFieldGrass" in header:
            flags += ["-DGFX_HAS_FIELD_GRASS=1"]
        if "FIELD_SKY_NATIVE_FILTER" in source:
            flags += ["-DGFX_HAS_DYNAMIC_SKY_REPAIR=1"]
        if "mIndexedTrianglesEnabled" in header:
            flags += ["-DGFX_HAS_INDEXED_TRIANGLES=1"]
        if "CurrentModelOpacity()" in header:
            flags += ["-DGFX_HAS_MODEL_OPACITY=1"]
        if "mMedallionEyeCapture" in header:
            flags += ["-DGFX_HAS_MEDALLION_EYES=1"]
        if "opt_hydromancer_eye" in header:
            flags += ["-DGFX_HAS_HYDROMANCER=1"]
        if "opt_luminary_eye" in header:
            flags += ["-DGFX_HAS_LUMINARY=1"]
        if "opt_soulweaver_eye" in header:
            flags += ["-DGFX_HAS_SOULWEAVER=1"]
        if "opt_zephyr_eye" in header:
            flags += ["-DGFX_HAS_ZEPHYR=1"]
        if "opt_nightstalker_eye" in header:
            flags += ["-DGFX_HAS_NIGHTSTALKER=1"]
        if "opt_pyreborn_eye" in header:
            flags += ["-DGFX_HAS_PYREBORN=1"]
        if "opt_shadow_eye" in header:
            flags += ["-DGFX_HAS_SHADOW_EYE=1"]
        if "opt_shadow_iris_alpha" in header:
            flags += ["-DGFX_HAS_SHADOW_IRIS_ALPHA=1"]
        if "SHADOW_EYE_APERTURE" in header:
            flags += ["-DGFX_HAS_SHADOW_EYE_APERTURE=1"]
        if "SHADOW_SURFACE" in header:
            flags += ["-DGFX_HAS_SHADOW_SURFACE=1"]
        if "SHADOW_HAIR_MASK" in header:
            flags += ["-DGFX_HAS_SHADOW_HAIR=1"]
        if "SHADOW_EYE_CUTOUT" in header:
            flags += ["-DGFX_HAS_SHADOW_EYE_CUTOUT=1"]
        subprocess.run([*shlex.split(os.environ.get("CXX", "c++")), "-std=c++20", *flags,
                        "-I" + str(build), "-I" + str(build / "fast"), "-I" + str(ROOT / "libultraship/include"),
                        str(ROOT / "libultraship/tests/gfx_triangle_run_test.cpp"), "-o", str(binary)], check=True)
        subprocess.run([str(binary), *(["--benchmark"] if args.benchmark else []),
                        *(["--index-benchmark"] if args.index_benchmark else []),
                        *(["--reference"] if args.baseline_ref else [])], check=True)


if __name__ == "__main__":
    main()
