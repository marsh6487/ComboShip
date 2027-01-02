#!/usr/bin/env python3
"""Expand all three production shader templates with the host-pinned Prism processor.

Usage: python3 run_shader_tests.py /path/to/prism-processor [output-directory]
The Prism checkout must match libultraship's configured dependency. Native rendering
and platform shader compilation remain separate checks.
"""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BACKENDS = ROOT/'libultraship/src/fast/backends'
PRISM = Path(sys.argv[1]).resolve()


def function(source, signature):
    start = source.index(signature)
    at = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[at] == '{') - (source[at] == '}')
        at += 1
    return source[start:at]


def context(source, signature):
    text = function(source, signature)
    at = text.index('    prism::ContextItems ')
    return text[at:text.index('    processor.populate(', at)]


gl = (BACKENDS/'gfx_opengl.cpp').read_text()
dx = (BACKENDS/'gfx_direct3d11.cpp').read_text()
metal = (BACKENDS/'gfx_metal_shader.cpp').read_text()
interpreter = (ROOT/'libultraship/include/fast/interpreter.h').read_text()
api = (ROOT/'libultraship/include/fast/backends/gfx_rendering_api.h').read_text()
enum = function(interpreter, 'enum {\n    SHADER_0')+';'
features = function(interpreter, 'struct CCFeatures {')+';'
layout = api[api.index('struct ShaderVertexLayout'):api.index('// A hash function')]
source = r'''
#include <prism/processor.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <filesystem>
#include <regex>
using namespace prism;
using std::size_t;
namespace Fast {enum FilteringMode {FILTER_THREE_POINT,FILTER_LINEAR,FILTER_NONE};}
using namespace Fast;
'''+enum+'\n'+features+'\n'+layout+r'''
std::string read(const std::filesystem::path& path) {std::ifstream f(path); assert(f.good());
 return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};}
std::string neutral(std::string x,bool isMetal) {
 x=std::regex_replace(x,std::regex(R"(//[^\n]*\n)"),"\n");
 if(isMetal) {auto at=x.find("struct DrawUniforms");assert(at!=std::string::npos);
 auto end=x.find("};",at);assert(end!=std::string::npos);x.erase(at,end+2-at);}
 return std::regex_replace(x,std::regex(R"(\s+)"),"");
}
'''
# Production combiner formula callbacks are used unchanged.
for name, text, helper_end, ctx, vs in [
    ('GL', gl, 'std::optional<std::string> opengl_include_fs',
     context(gl, 'std::string GfxRenderingAPIOGL::BuildFsShader('),
     context(gl, 'static std::string BuildVsShader(')),
    ('DX', dx, 'static size_t raw_numFloats',
     context(dx, 'std::string gfx_direct3d_common_build_shader('), None),
    ('Metal', metal, 'static int vertex_index',
     context(metal, 'MTL::VertexDescriptor* gfx_metal_build_shader('), None),
]:
    helpers = text[text.index('#define RAND_NOISE'):text.index(helper_end)]
    source += '\nnamespace '+name+' {\n'+helpers+'\n#undef RAND_NOISE\n'
    source += r'''
size_t numFloats,raw_numFloats,vertex_index;
prism::ContextTypes* UpdateFloats(prism::ContextTypes*,prism::ContextTypes* n) {
 numFloats+=std::get<int>(*n);return nullptr;}
prism::ContextTypes* update_raw_floats(prism::ContextTypes*,prism::ContextTypes* n) {
 raw_numFloats+=std::get<int>(*n);++vertex_index;return nullptr;}
prism::ContextTypes* get_vertex_index() {return new prism::ContextTypes{int(vertex_index)};}
std::string expand(const std::string& input,const CCFeatures& cc_features,bool vertex=false) {
 numFloats=4;raw_numFloats='''+('0' if name=='Metal' else '4')+r''';vertex_index=0;
 bool mSrgbMode=false,use_srgb=false,include_root_signature=false,three_point_filtering=true;
 int mCurrentFilterMode=FILTER_THREE_POINT;
 prism::Processor processor;
'''
    if vs:
        source += 'if(vertex) {\n'+vs+'\nprocessor.populate(mContext);\n} else {\n'+ctx+'\nprocessor.populate(mContext);\n}\n'
    else:
        source += ctx+'\nprocessor.populate('+('context' if name=='Metal' else 'mContext')+');\n'
    source += 'processor.load(input);return processor.process();\n}\n}\n'
source += r'''
int main(int argc,char** argv) {
 assert(argc==4);std::filesystem::path root=argv[1],baseline=argv[2],output=argv[3];
 std::filesystem::create_directories(output);
 std::string names[3]={"opengl/default.shader.glsl","directx/default.shader.hlsl","metal/default.shader.metal"};
 std::string current[3],old[3];
 for(int i=0;i<3;++i) {current[i]=read(root/"libultraship/src/fast/shaders"/names[i]);old[i]=read(baseline/names[i]);}
 size_t count=0;
 for(unsigned flags=0;flags<128;++flags) {
  CCFeatures f{};f.numInputs=flags%5;
  f.usedTextures[0]=flags&1;f.usedTextures[1]=flags&2;
  f.opt_fog=flags&4;f.opt_grayscale=flags&8;f.opt_alpha=flags&16;
  f.opt_prim_depth=flags&32;f.opt_2cyc=flags&64;
  f.opt_noise=flags&16;f.opt_texture_edge=flags&4;f.opt_alpha_threshold=flags&8;
  for(int t=0;t<2;++t) {
   f.clamp[t][0]=f.usedTextures[t]&&bool(flags&16);f.clamp[t][1]=f.usedTextures[t]&&bool(flags&32);
   f.used_masks[t]=f.usedTextures[t]&&bool(flags&64);f.used_blend[t]=f.used_masks[t]&&bool(flags&8);
   f.do_single[t][0]=f.do_single[t][1]=true;f.color_alpha_same[t]=true;
   for(int channel=0;channel<2;++channel) f.c[t][channel][3]=f.numInputs?SHADER_INPUT_1:SHADER_1;
  }
  for(int toon=0;toon<2;++toon) {
   f.opt_toon=toon;
   for(int opacity=0;opacity<2;++opacity) {
   f.opt_model_opacity=opacity;
   auto vertex=GL::expand(current[0],f,true);auto fragment=GL::expand(current[0],f);
   auto hlsl=DX::expand(current[1],f);auto msl=Metal::expand(current[2],f);
   const auto expected=GetShaderVertexLayout(f).numFloats;
   // GL count is overwritten only by the vertex expansion; fragment expansion does not evaluate update_floats.
   GL::expand(current[0],f,true);
   assert(GL::numFloats==expected&&DX::raw_numFloats==expected&&Metal::raw_numFloats==expected);
   assert((vertex.find("aNormal")!=std::string::npos)==bool(toon));
   assert((fragment.find("toonNL")!=std::string::npos)==bool(toon));
   assert((hlsl.find("cbuffer PerToonCB : register(b3)")!=std::string::npos)==bool(toon));
   assert((msl.find("float3 normal")!=std::string::npos)==bool(toon));
   assert((fragment.find("uniform float model_opacity")!=std::string::npos)==bool(opacity));
   const auto glFade=fragment.find(f.opt_alpha?"texel.a *= model_opacity":"vec4(texel, model_opacity)");
   const auto dxFade=hlsl.find(f.opt_alpha?"texel.a *= model_opacity":"float4(texel, model_opacity)");
   const auto mslFade=msl.find(f.opt_alpha?"texel.w *= drawUniforms.modelOpacity":"float4(texel, drawUniforms.modelOpacity)");
   assert((glFade!=std::string::npos)==bool(opacity));
   assert((dxFade!=std::string::npos)==bool(opacity));
   assert((mslFade!=std::string::npos)==bool(opacity));
   if(opacity && f.opt_alpha && f.opt_alpha_threshold) {
    assert(fragment.find("discard;") < glFade && hlsl.find("discard;") < dxFade &&
           msl.find("discard_fragment();") < mslFade);
   }
   if(!toon && !opacity) {
    assert(neutral(vertex,false)==neutral(GL::expand(old[0],f,true),false));
    assert(neutral(fragment,false)==neutral(GL::expand(old[0],f),false));
    assert(neutral(hlsl,false)==neutral(DX::expand(old[1],f),false));
    assert(neutral(msl,true)==neutral(Metal::expand(old[2],f),true));
   }
   std::string id=std::to_string(flags)+"-"+std::to_string(toon)+"-"+std::to_string(opacity);
   std::ofstream(output/(id+".vert"))<<vertex;
   std::ofstream(output/(id+".frag"))<<fragment;
   ++count;
   if (f.opt_grayscale && !opacity) {
    f.opt_shadow_surface=true;
    f.opt_shadow_eye=f.usedTextures[0];
    f.opt_shadow_eye_aperture=f.opt_shadow_eye;
    auto surfaceFragment=GL::expand(current[0],f);
    auto surfaceHlsl=DX::expand(current[1],f);
    auto surfaceMsl=Metal::expand(current[2],f);
    const std::string tone="intensity = 0.243 + ";
    assert(fragment.find(tone)==std::string::npos);
    assert(fragment.find("shadow_eye_phase")==std::string::npos);
    for (const auto* shader : {&surfaceFragment, &surfaceHlsl, &surfaceMsl}) {
     assert(shader->find(tone)!=std::string::npos);
     if (f.opt_shadow_eye) {
      const auto crimson=shader->find("eyeLight, eyeHighlight)");
      assert(crimson!=std::string::npos && shader->find(tone)<crimson);
      assert(shader->find("sin(flow + curl + 2.0 * phase)")!=std::string::npos);
     } else {
      assert(shader->find("eyeLight")==std::string::npos);
     }
    }
    std::ofstream(output/(id+"-shadow-surface.vert"))<<vertex;
    std::ofstream(output/(id+"-shadow-surface.frag"))<<surfaceFragment;
    f.opt_shadow_eye_aperture=false;
    f.opt_shadow_eye=false;
    f.opt_shadow_surface=false;
    ++count;
   }
   if (f.opt_grayscale && f.usedTextures[0] && opacity) {
    f.opt_shadow_eye=true;
    auto eyeFragment=GL::expand(current[0],f);
    auto eyeHlsl=DX::expand(current[1],f);
    auto eyeMsl=Metal::expand(current[2],f);
    assert(fragment.find("eyeHighlight")==std::string::npos);
    for (const auto* shader : {&eyeFragment, &eyeHlsl, &eyeMsl}) {
     assert(shader->find("eyeHighlight")!=std::string::npos);
     assert(shader->find("eyeSample = texVal0.")!=std::string::npos);
     assert(shader->find("sin(flow + curl + 2.0 * phase)")!=std::string::npos);
    }
    assert(eyeFragment.find("float phase = shadow_eye_phase *")!=std::string::npos);
    assert(eyeHlsl.find("float phase = shadow_eye_phase *")!=std::string::npos);
    assert(eyeMsl.find("float phase = frameUniforms.shadowEyePhase *")!=std::string::npos);
    std::ofstream(output/(id+"-shadow-eye.vert"))<<vertex;
    std::ofstream(output/(id+"-shadow-eye.frag"))<<eyeFragment;
    f.opt_shadow_iris_alpha=true;
    auto irisFragment=GL::expand(current[0],f);
    auto irisHlsl=DX::expand(current[1],f);
    auto irisMsl=Metal::expand(current[2],f);
    for (const auto* shader : {&irisFragment, &irisHlsl, &irisMsl}) {
     assert(shader->find("eyeHighlight = smoothstep(0.02, 0.53, texVal0.")!=std::string::npos);
     assert(shader->find("eyeSample = texVal0.")==std::string::npos);
     assert(shader->find("eyeLight, eyeHighlight)")!=std::string::npos);
     assert(shader->find("flowHeight")==std::string::npos);
    }
    std::ofstream(output/(id+"-shadow-iris.vert"))<<vertex;
    std::ofstream(output/(id+"-shadow-iris.frag"))<<irisFragment;
    f.opt_shadow_eye_cutout=true;
    f.opt_shadow_surface=true;
    auto cutoutFragment=GL::expand(current[0],f);
    auto cutoutHlsl=DX::expand(current[1],f);
    auto cutoutMsl=Metal::expand(current[2],f);
    assert(irisFragment.find("if (texVal0.a < 0.035) discard;")==std::string::npos);
    const auto* cutoutAlpha = f.opt_alpha ? "max(texVal0.a, flare) < 0.035" : "texVal0.a < 0.035";
    const auto* cutoutMetalAlpha = f.opt_alpha ? "max(texVal0.w, flare) < 0.035" : "texVal0.w < 0.035";
    assert(cutoutFragment.find(cutoutAlpha)!=std::string::npos);
    assert(cutoutHlsl.find(cutoutAlpha)!=std::string::npos);
    assert(cutoutMsl.find(cutoutMetalAlpha)!=std::string::npos);
    for (const auto* shader : {&cutoutFragment, &cutoutHlsl, &cutoutMsl}) {
     assert(shader->find("float flow = texVal0.b * 4.4;")!=std::string::npos);
     assert(shader->find("sin(flow + curl + 2.0 * phase)")!=std::string::npos);
     assert(shader->find("eyeLight, eyeHighlight)")!=std::string::npos);
     assert((shader->find("float flare = plume")!=std::string::npos)==f.opt_alpha);
    }
    std::ofstream(output/(id+"-shadow-cutout.vert"))<<vertex;
    std::ofstream(output/(id+"-shadow-cutout.frag"))<<cutoutFragment;
    f.opt_shadow_eye_cutout=false;
    f.opt_shadow_surface=false;
    ++count;
    f.opt_shadow_iris_alpha=false;
    f.opt_shadow_eye_aperture=true;
    auto apertureFragment=GL::expand(current[0],f);
    auto apertureHlsl=DX::expand(current[1],f);
    auto apertureMsl=Metal::expand(current[2],f);
    for (const auto* shader : {&apertureFragment, &apertureHlsl, &apertureMsl}) {
     assert(shader->find("float aperture = texVal0.g - texVal0.r;")!=std::string::npos);
     assert(shader->find("eyeHighlight = smoothstep(0.10, 0.76, aperture);")!=std::string::npos);
     assert(shader->find("eyeLight, eyeHighlight)")!=std::string::npos);
     assert(shader->find("float flow = flowHeight * 4.4;")!=std::string::npos);
     assert(shader->find("float plume = texVal0.r * (1.0 - eyeHighlight);")!=std::string::npos);
     assert(shader->find("float flare = plume")!=std::string::npos);
     assert(shader->find("eyeSample = texVal0.")==std::string::npos);
    }
    std::ofstream(output/(id+"-shadow-aperture.vert"))<<vertex;
    std::ofstream(output/(id+"-shadow-aperture.frag"))<<apertureFragment;
    f.opt_shadow_eye_cutout=true;
    f.opt_shadow_surface=true;
    auto adultFragment=GL::expand(current[0],f);
    auto adultHlsl=DX::expand(current[1],f);
    auto adultMsl=Metal::expand(current[2],f);
    for (const auto* shader : {&adultFragment, &adultHlsl, &adultMsl}) {
     assert(shader->find("float aperture = texVal0.g - texVal0.r;")!=std::string::npos);
     assert(shader->find("< 0.035) discard")!=std::string::npos);
    }
    std::ofstream(output/(id+"-shadow-adult-cutout.vert"))<<vertex;
    std::ofstream(output/(id+"-shadow-adult-cutout.frag"))<<adultFragment;
    f.opt_shadow_eye_cutout=false;
    f.opt_shadow_surface=false;
    f.opt_shadow_eye_aperture=false;
    f.opt_shadow_eye=false;
    count+=2;
   }
   if (f.opt_grayscale && f.usedTextures[0] && !opacity) {
    f.opt_shadow_surface=true;
    f.opt_shadow_hair=true;
    for (const bool packed : {false, true}) {
     f.opt_shadow_hair_mask=packed;
     auto hairFragment=GL::expand(current[0],f);
     auto hairHlsl=DX::expand(current[1],f);
     auto hairMsl=Metal::expand(current[2],f);
     for (const auto* shader : {&hairFragment, &hairHlsl, &hairMsl}) {
      assert(shader->find("float ash = 0.38 + ")!=std::string::npos);
      assert((shader->find("smoothstep(0.05, 0.60, texVal0.b)")!=std::string::npos)==packed);
      assert(shader->find("eyeHighlight")==std::string::npos);
     }
     const auto hairId=id+(packed?"-shadow-masked-hair":"-shadow-hair");
     std::ofstream(output/(hairId+".vert"))<<vertex;
     std::ofstream(output/(hairId+".frag"))<<hairFragment;
     ++count;
    }
    f.opt_shadow_surface=false;
    f.opt_shadow_hair=false;
    f.opt_shadow_hair_mask=false;
   }
   }
  }
 }
 // Expand real form combinations including the active Sapphire overlay and packed eye variants.
 for(int form=0;form<6;++form) for(unsigned flags=0;flags<8;++flags) {
  CCFeatures f{};
  f.opt_toon=true;
  f.opt_alpha=flags&1;
  f.opt_fog=flags&2;
  f.opt_spiritual_caustic=flags&4;
  f.usedTextures[0]=true;
  f.numInputs=1;
  f.do_single[0][0]=f.do_single[0][1]=true;
  f.c[0][0][3]=f.c[0][1][3]=SHADER_INPUT_1;
  bool eye=flags&2;
  f.opt_hydromancer=form==0; f.opt_hydromancer_eye=form==0&&eye;
  f.opt_luminary=form==1; f.opt_luminary_eye=form==1&&eye;
  f.opt_soulweaver=form==2; f.opt_soulweaver_eye=form==2&&eye;
  f.opt_zephyr=form==3; f.opt_zephyr_eye=form==3&&eye;
  f.opt_nightstalker=form==4; f.opt_nightstalker_eye=form==4&&eye;
  f.opt_pyreborn=form==5; f.opt_pyreborn_eye=form==5&&eye;
  f.opt_nightstalker_hair_mask=form==4&&!eye;
  f.opt_pyreborn_hair_mask=form==5&&!eye;
  auto vertex=GL::expand(current[0],f,true);
  const auto expected=GetShaderVertexLayout(f).numFloats;
  assert(GL::numFloats==expected && vertex.find("aFormPosition")!=std::string::npos);
  auto fragment=GL::expand(current[0],f);
  auto hlsl=DX::expand(current[1],f);
  auto msl=Metal::expand(current[2],f);
  assert(DX::raw_numFloats==expected&&Metal::raw_numFloats==expected);
  for(const auto* shader : {&fragment,&hlsl,&msl}) {
   assert(shader->find("medallionField")!=std::string::npos);
   assert((shader->find("medallionScene")!=std::string::npos)==(form==0));
   assert(shader->find("livingSurface")!=std::string::npos);
  }
  std::string id="form-"+std::to_string(form)+"-"+std::to_string(flags);
  std::ofstream(output/(id+".vert"))<<vertex;
  std::ofstream(output/(id+".frag"))<<fragment;
  std::ofstream(output/(id+".hlsl"))<<hlsl;
  std::ofstream(output/(id+".metal"))<<msl;
  ++count;
 }
 std::cout<<"PASS "<<count<<" Prism variants per backend; neutral shader output matches host baseline\n";
}
'''
with tempfile.TemporaryDirectory(prefix='cel-prism-') as temp:
    directory = Path(temp)
    baseline = directory/'baseline'
    baseline_ref = os.environ.get('GFX_SHADER_BASELINE_REF', 'badc4e09a5176b5d423926eed21d5d19a67ee87e')
    for name in ['opengl/default.shader.glsl', 'directx/default.shader.hlsl', 'metal/default.shader.metal']:
        path = baseline/name
        path.parent.mkdir(parents=True, exist_ok=True)
        result = subprocess.run(['git', 'show', baseline_ref+':libultraship/src/fast/shaders/'+name],
                                cwd=ROOT, env={**os.environ, 'GIT_NO_LAZY_FETCH': '1'}, check=True, capture_output=True)
        path.write_bytes(result.stdout)
    stub = directory/'include/spdlog/spdlog.h'
    stub.parent.mkdir(parents=True)
    stub.write_text('#pragma once\n#define SPDLOG_DEBUG(...) ((void)0)\n')
    cpp = directory/'test.cpp'
    cpp.write_text(source)
    invoke = directory/'invoke.o'
    subprocess.run([os.environ.get('CC', 'gcc'), '-c', str(PRISM/'src/prism/utils/invoke.c'), '-o', str(invoke)], check=True)
    exe = directory/'test'
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++20', '-DUSE_OPENGLES', '-w',
                    '-I'+str(PRISM/'src'), '-I'+str(directory/'include'), str(cpp),
                    *(str(PRISM/file) for file in ['src/prism/processor.cpp', 'src/prism/ast.cpp',
                                                  'src/prism/lexer.cpp', 'src/prism/utils/gv.cpp']),
                    str(invoke), '-o', str(exe)], check=True)
    output = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else directory/'output'
    subprocess.run([str(exe), str(ROOT), str(baseline), str(output)], check=True)
