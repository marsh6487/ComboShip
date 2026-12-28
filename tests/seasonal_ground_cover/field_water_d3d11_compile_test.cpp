// Compile the actual generated shaders with the same Windows compiler used
// by DrawFieldWater, then rasterize the third-person receiver scene on WARP.
// No physical GPU, game executable or assets are needed.
#define NOMINMAX
#include <windows.h>
#include <d3dcompiler.h>

#include "fast/FieldWaterShader.h"

#include <cstdio>
#include "field_water_d3d11_warp_test.h"

int main() {
    HMODULE module = LoadLibraryW(L"D3DCompiler_47.dll");
    if (!module) {
        std::fprintf(stderr, "D3DCompiler_47.dll is required for the field shader test\n");
        return 1;
    }
    auto compile = reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(module, "D3DCompile"));
    if (!compile) {
        std::fprintf(stderr, "D3DCompile export is missing\n");
        FreeLibrary(module);
        return 1;
    }

    bool ok = true;
    for (bool fog : { false, true }) {
        for (bool msaa : { false, true }) {
            const std::string source = Fast::FieldWater::Source(true, msaa, fog);
            for (bool vertex : { true, false }) {
                const char* entry = vertex ? "WaterVS" : "WaterPS";
                const char* target = vertex ? (msaa ? "vs_4_1" : "vs_4_0") : (msaa ? "ps_4_1" : "ps_4_0");
                ID3DBlob* bytecode = nullptr;
                ID3DBlob* error = nullptr;
                const HRESULT hr =
                    compile(source.data(), source.size(), fog ? "field-fog.hlsl" : "field-water.hlsl", nullptr, nullptr,
                            entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL2, 0, &bytecode, &error);
                if (FAILED(hr) || !bytecode || !bytecode->GetBufferSize()) {
                    std::fprintf(stderr, "FAIL %s %s %s: HRESULT 0x%08lx\n", fog ? "fog" : "water",
                                 msaa ? "MSAA" : "single-sample", target, static_cast<unsigned long>(hr));
                    if (error) {
                        std::fprintf(stderr, "%s\n", static_cast<const char*>(error->GetBufferPointer()));
                    }
                    ok = false;
                } else {
                    std::printf("PASS native D3DCompile %s %s %s\n", fog ? "fog" : "water",
                                msaa ? "MSAA" : "single-sample", target);
                }
                if (error)
                    error->Release();
                if (bytecode)
                    bytecode->Release();
            }
        }
    }
    if (ok) {
        try {
            ok = FieldWaterWarp::Run(compile);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "FAIL WARP test: %s\n", e.what());
            ok = false;
        }
    }
    FreeLibrary(module);
    return ok ? 0 : 1;
}
