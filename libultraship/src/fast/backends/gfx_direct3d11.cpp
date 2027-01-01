#ifdef ENABLE_DX11

#include <cstdio>
#include <cstring>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cassert>

#include <map>
#include <unordered_map>

#include <windows.h>
#include <versionhelpers.h>
#include <wrl/client.h>

#include <dxgi1_3.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#ifndef _LANGUAGE_C
#define _LANGUAGE_C
#endif

#include "fast/backends/gfx_window_manager_api.h"
#include "fast/backends/gfx_direct3d_common.h"
#include "fast/backends/MedallionResources.h"

#define DECLARE_GFX_DXGI_FUNCTIONS
#include "fast/backends/gfx_dxgi.h"

#include "fast/backends/gfx_screen_config.h"
#include "ship/window/gui/Gui.h"
#include "fast/Fast3dGui.h"
#include "ship/Context.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/window/Window.h"

#include "fast/backends/gfx_rendering_api.h"
#include "fast/interpreter.h"
#include "fast/shadow_eye_glow.h"
#include "fast/FieldWaterShader.h"
#include "fast/backends/FieldWaterReplayDX11.h"

#include <prism/processor.h>
#include "ship/config/ConsoleVariable.h"
#include <ship/resource/factory/ShaderFactory.h>
#include <ship/resource/ResourceManager.h>
#include "spdlog/spdlog.h"
#include "nlohmann/json.hpp"

#include "fast/Fast3dWindow.h"

#define DEBUG_D3D 0

using namespace Microsoft::WRL; // For ComPtr

namespace Fast {

GfxRenderingAPIDX11::~GfxRenderingAPIDX11() {
    ResetGpuTiming();
}

// All query reads use DONOTFLUSH. A full ring drops only the diagnostic sample.
void GfxRenderingAPIDX11::RecordGpuTiming(uint64_t frameId, const char* status, nlohmann::json ms,
                                         nlohmann::json error) {
    if (frameId == mGpuTimingFrameId) mGpuTimingStatus = status;
    if (mGpuTimingSamples.size() >= 32) {
        mGpuTimingSamples.erase(mGpuTimingSamples.begin());
        ++mGpuTimingDropped;
    }
    mGpuTimingSamples.push_back({{"frame_id", frameId}, {"status", status}, {"gpu_ms", ms}, {"hresult", error}});
}

void GfxRenderingAPIDX11::ResetGpuTiming() {
    EndGpuTiming();
    for (auto& slot : mGpuTimingSlots) {
        slot = GpuTimingSlot{}; // COM release is safe even for unfinished GPU work; never wait.
    }
    mGpuTimingEnabled = false;
    mGpuTimingStatus = "disabled";
    mGpuTimingSamples = nlohmann::json::array();
}

void GfxRenderingAPIDX11::PollGpuTiming() {
    if (!mGpuTimingEnabled || !mContext) return;
    for (auto& slot : mGpuTimingSlots) {
        if (!slot.pending) continue;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint = {};
        UINT64 start = 0, end = 0;
        HRESULT hr = mContext->GetData(slot.disjoint.Get(), &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if (hr == S_FALSE) continue;
        if (hr == S_OK && !disjoint.Disjoint && disjoint.Frequency != 0) {
            hr = mContext->GetData(slot.start.Get(), &start, sizeof(start), D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if (hr == S_FALSE) continue;
            if (hr == S_OK) {
                hr = mContext->GetData(slot.end.Get(), &end, sizeof(end), D3D11_ASYNC_GETDATA_DONOTFLUSH);
                if (hr == S_FALSE) continue;
            }
        }
        if (FAILED(hr)) {
            RecordGpuTiming(slot.frameId, "error", nullptr, static_cast<int64_t>(hr));
        } else if (disjoint.Disjoint || disjoint.Frequency == 0) {
            RecordGpuTiming(slot.frameId, "disjoint");
        } else if (end < start) {
            RecordGpuTiming(slot.frameId, "error");
        } else {
            RecordGpuTiming(slot.frameId, "available", (end - start) * 1000.0 / disjoint.Frequency);
        }
        slot.pending = false;
        // Recreate a failed query instead of repeatedly reusing an invalid object.
        if (FAILED(hr)) slot = GpuTimingSlot{};
    }
}

void GfxRenderingAPIDX11::BeginGpuTiming(uint64_t frameId, bool enabled) {
    EndGpuTiming();
    mGpuTimingFrameId = frameId;
    if (!enabled) {
        if (mGpuTimingEnabled) ResetGpuTiming();
        return;
    }
    mGpuTimingEnabled = true;
    mGpuTimingStatus = "pending";
    if (!mDevice || !mContext) {
        mGpuTimingStatus = "unavailable";
        return;
    }
    PollGpuTiming();
    for (int i = 0; i < 8; ++i) {
        auto& slot = mGpuTimingSlots[i];
        if (slot.pending) continue;
        if (!slot.disjoint) {
            D3D11_QUERY_DESC desc = {D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
            HRESULT hr = mDevice->CreateQuery(&desc, slot.disjoint.GetAddressOf());
            desc.Query = D3D11_QUERY_TIMESTAMP;
            if (SUCCEEDED(hr)) hr = mDevice->CreateQuery(&desc, slot.start.GetAddressOf());
            if (SUCCEEDED(hr)) hr = mDevice->CreateQuery(&desc, slot.end.GetAddressOf());
            if (FAILED(hr)) {
                slot = GpuTimingSlot{};
                mGpuTimingStatus = "error";
                RecordGpuTiming(frameId, "error", nullptr, static_cast<int64_t>(hr));
                return;
            }
        }
        slot.frameId = frameId;
        mContext->Begin(slot.disjoint.Get());
        mContext->End(slot.start.Get());
        mActiveGpuTimingSlot = i;
        return;
    }
    ++mGpuTimingDropped;
    mGpuTimingStatus = "dropped";
    RecordGpuTiming(frameId, "dropped");
}

void GfxRenderingAPIDX11::EndGpuTiming() {
    if (mActiveGpuTimingSlot < 0) return;
    auto& slot = mGpuTimingSlots[mActiveGpuTimingSlot];
    if (mContext) {
        mContext->End(slot.end.Get());
        mContext->End(slot.disjoint.Get());
        slot.pending = true;
    }
    mActiveGpuTimingSlot = -1;
}

nlohmann::json GfxRenderingAPIDX11::GetGpuTimingTelemetry() {
    PollGpuTiming();
    size_t pending = 0;
    for (const auto& slot : mGpuTimingSlots) pending += slot.pending ? 1 : 0;
    nlohmann::json result = {{"status", mGpuTimingStatus}, {"current_frame_id", mGpuTimingFrameId},
                            {"scope", "commands_and_gui"},
                            {"pending_count", pending}, {"dropped_count", mGpuTimingDropped},
                            {"samples", std::move(mGpuTimingSamples)}};
    mGpuTimingSamples = nlohmann::json::array();
    return result;
}

GfxRenderingAPIDX11::GfxRenderingAPIDX11(GfxWindowBackendDXGI* backend) {
    mWindowBackend = backend;
}

void GfxRenderingAPIDX11::CreateDepthStencilObjects(uint32_t width, uint32_t height, uint32_t msaa_count,
                                                    ID3D11DepthStencilView** view, ID3D11ShaderResourceView** srv) {
    D3D11_TEXTURE2D_DESC texture_desc;
    texture_desc.Width = width;
    texture_desc.Height = height;
    texture_desc.MipLevels = 1;
    texture_desc.ArraySize = 1;
    // SOH [Enhancement] World light casting: use a combined depth+stencil format on ALL feature levels
    // so the stencil light-volume technique always has a stencil plane.
    texture_desc.Format = DXGI_FORMAT_R24G8_TYPELESS;
    texture_desc.SampleDesc.Count = msaa_count;
    texture_desc.SampleDesc.Quality = 0;
    texture_desc.Usage = D3D11_USAGE_DEFAULT;
    texture_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | (srv != nullptr ? D3D11_BIND_SHADER_RESOURCE : 0);
    texture_desc.CPUAccessFlags = 0;
    texture_desc.MiscFlags = 0;

    ComPtr<ID3D11Texture2D> texture;
    ThrowIfFailed(mDevice->CreateTexture2D(&texture_desc, nullptr, texture.GetAddressOf()));

    D3D11_DEPTH_STENCIL_VIEW_DESC view_desc;
    view_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; // SOH [Enhancement] world light casting (depth+stencil)
    view_desc.Flags = 0;
    if (msaa_count > 1) {
        view_desc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
        view_desc.Texture2DMS.UnusedField_NothingToDefine = 0;
    } else {
        view_desc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        view_desc.Texture2D.MipSlice = 0;
    }

    ThrowIfFailed(mDevice->CreateDepthStencilView(texture.Get(), &view_desc, view));

    if (srv != nullptr) {
        D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc;
        // SOH [Enhancement] World light casting: depth read view matching the R24G8 depth+stencil texture
        // (the X8 part is the stencil byte, ignored by GetPixelDepth's compute shader).
        srv_desc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        srv_desc.ViewDimension = msaa_count > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
        srv_desc.Texture2D.MostDetailedMip = 0;
        srv_desc.Texture2D.MipLevels = -1;

        ThrowIfFailed(mDevice->CreateShaderResourceView(texture.Get(), &srv_desc, srv));
    }
}
static bool CreateDeviceFunc(class GfxRenderingAPIDX11* self, bool SoftwareRenderer) {
#if DEBUG_D3D
    UINT device_creation_flags = D3D11_CREATE_DEVICE_DEBUG;
#else
    UINT device_creation_flags = 0;
#endif
    bool CreationFailed = false;
    const char HardwareText[320] = "\nUsing software renderer. Performance issues are to be expected.\n\n"
                                   "Please check your preferred GPU in Windows graphics or GPU driver settings and "
                                   "make sure you have the correct GPU drivers installed.\n\n"
                                   "You can also try to change the graphic backend of the port in its config file.\n"
                                   "Window->Backend->Id\n"
                                   "0 = DX11, 1 = OpenGL";
    const char SoftwareText[33] = "\nUsing software renderer failed.";

    if (SoftwareRenderer) {
        SPDLOG_INFO("Using software renderer.");
    }

    HRESULT res = self->mDX11CreateDevice(
        NULL, SoftwareRenderer ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr, device_creation_flags, NULL,
        NULL, D3D11_SDK_VERSION, self->mDevice.GetAddressOf(), &self->mFeatureLevel, self->mContext.GetAddressOf());

    // Get and log name of adapter
    IDXGIDevice* DXGIDevice = nullptr;
    IDXGIAdapter* Adapter = nullptr;
    DXGI_ADAPTER_DESC adapterDesc;
    std::wstring adapterName;
    char adapterNameCStr[128] = "";
    char error_message[512];
    HRESULT res2;

    res2 = self->mDevice->QueryInterface(__uuidof(IDXGIDevice), (void**)&DXGIDevice);
    if (SUCCEEDED(res2)) {
        res2 = DXGIDevice->GetAdapter(&Adapter);
        if (SUCCEEDED(res2)) {
            res2 = Adapter->GetDesc(&adapterDesc);
            if (SUCCEEDED(res2)) {
                adapterName = adapterDesc.Description;
                wcstombs(adapterNameCStr, adapterName.c_str(), 128);
            }
            Adapter->Release();
        }
        DXGIDevice->Release();
    }
    SPDLOG_INFO("Using D3D adapter: {0}", adapterNameCStr);

    if (FAILED(res)) {
        CreationFailed = true;
        SPDLOG_WARN("Failed to create a D3D device. HRESULT: 0x{0:08x}", res);
        snprintf(error_message, sizeof(error_message), "Failed to create a D3D device on %s\nHRESULT: 0x%08X%s",
                 adapterNameCStr, res, SoftwareRenderer ? SoftwareText : HardwareText);
    }

    else if (self->mFeatureLevel < D3D_FEATURE_LEVEL_10_0) {
        CreationFailed = true;
        SPDLOG_WARN("D3D adapter doesn't support D3D feature level 10_0 or greater.");
        snprintf(error_message, sizeof(error_message), "%s doesn't support D3D feature level 10_0 or greater.%s",
                 adapterNameCStr, SoftwareRenderer ? SoftwareText : HardwareText);
    }

    else if (self->mFeatureLevel < D3D_FEATURE_LEVEL_10_1) {
        SPDLOG_WARN("D3D adapter doesn't support D3D feature level 10_1 or greater. MSAA setting will be ignored.");

    } else {
        // Check for Compute Shader support
        if (self->mDevice != NULL) {
            D3D11_FEATURE_DATA_D3D10_X_HARDWARE_OPTIONS features;
            self->mDevice->CheckFeatureSupport(D3D11_FEATURE_D3D10_X_HARDWARE_OPTIONS, &features,
                                               sizeof(D3D11_FEATURE_DATA_D3D10_X_HARDWARE_OPTIONS));
            if (features.ComputeShaders_Plus_RawAndStructuredBuffers_Via_Shader_4_x == false) {
                CreationFailed = true;
                SPDLOG_WARN("D3D adapter doesn't support compute shaders.");
                snprintf(error_message, sizeof(error_message), "%s doesn't support compute shaders.%s", adapterNameCStr,
                         SoftwareRenderer ? SoftwareText : HardwareText);
            }
        }
    }

    if (CreationFailed) {
        if (self->mContext) {
            self->mContext->Release();
        }
        if (self->mDevice) {
            self->mDevice->Release();
        }
        MessageBoxA(self->mWindowBackend->GetWindowHandle(), error_message, "Warning", MB_OK | MB_ICONWARNING);
        return false;
    }
    return true;
};

void GfxRenderingAPIDX11::InitRasterizers() {
    // Front/back culling remains a Fast3D decision. Do not force a second
    // hardware cull on mirrored models or on two-sided geometry.
    for (int i = 0; i < RasterCount; ++i) {
        D3D11_RASTERIZER_DESC desc{};
        desc.FillMode = i == Wire ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
        desc.CullMode = i == CullFront ? D3D11_CULL_FRONT : i == CullBack ? D3D11_CULL_BACK : D3D11_CULL_NONE;
        desc.FrontCounterClockwise = i != Field && i != FieldMSAA;
        desc.ScissorEnable = TRUE;
        desc.MultisampleEnable = i == FieldMSAA;
        desc.SlopeScaledDepthBias = i == Decal ? -2.0f : 0.0f;
        ThrowIfFailed(mDevice->CreateRasterizerState(&desc, mRasterizerStates[i].ReleaseAndGetAddressOf()));
    }
}

void GfxRenderingAPIDX11::PrepareScaledDecals(FramebufferDX11& fb, uint32_t height) {
    if (fb.decalHeight == height && fb.scaledDecal[0] && fb.scaledDecal[1]) {
        return;
    }
    D3D11_RASTERIZER_DESC desc{};
    mRasterizerStates[Decal]->GetDesc(&desc);
    for (int i = 0; i < 2; ++i) {
        desc.SlopeScaledDepthBias = -float(height) / (i == 0 ? 120.0f : 100.0f);
        ThrowIfFailed(mDevice->CreateRasterizerState(&desc, fb.scaledDecal[i].ReleaseAndGetAddressOf()));
    }
    fb.decalHeight = height;
}

void GfxRenderingAPIDX11::Init() {
    mFieldWaterPass = {};
    mBoundRasterizer.Reset();
    mMedallionSamplersBound = false;
    for (auto& fb : mFrameBuffers) {
        fb.decalHeight = 0;
        for (auto& state : fb.scaledDecal) state.Reset();
    }
    for (auto& filter : mSamplerPool)
        for (auto& u : filter)
            for (auto& state : u) state.Reset();
    for (auto& state : mLastSamplerStates) state.Reset();
    for (auto& bound : mSamplerBound) bound = false;
    mLastZmodeDecal = -1;
    mToonUploaded = mTextureInfoUploaded = false;
    mPerDrawCbData = {};
    mPrimDepthDirty = true;
    ResetGpuTiming();
    for (auto& state : mDepthStencilStates) state.Reset();
    mStencilMode = (int)StencilMode::Off;
    mLastStencilMode = -1;
    // Load d3d11.dll
    mDX11Module = LoadLibraryW(L"d3d11.dll");
    if (mDX11Module == nullptr) {
        ThrowIfFailed(HRESULT_FROM_WIN32(GetLastError()), mWindowBackend->GetWindowHandle(), "d3d11.dll not found");
    }
    mDX11CreateDevice = (PFN_D3D11_CREATE_DEVICE)GetProcAddress(mDX11Module, "D3D11CreateDevice");

    // Load D3DCompiler_47.dll
    mCompilerModule = LoadLibraryW(L"D3DCompiler_47.dll");
    if (mCompilerModule == nullptr) {
        ThrowIfFailed(HRESULT_FROM_WIN32(GetLastError()), mWindowBackend->GetWindowHandle(),
                      "D3DCompiler_47.dll not found");
    }
    mD3dCompile = (pD3DCompile)GetProcAddress(mCompilerModule, "D3DCompile");

    // Create D3D11 mDevice

    mWindowBackend->CreateFactoryAndDevice(DEBUG_D3D, 11, this, CreateDeviceFunc);

    // Create the swap chain
    mWindowBackend->CreateSwapChain(mDevice.Get(), [this]() {
        mFrameBuffers[0].render_target_view.Reset();
        mTextures[mFrameBuffers[0].texture_id].texture.Reset();
        mContext->ClearState();
        mBoundRasterizer.Reset();
        mMedallionSamplersBound = false;
        mContext->Flush();

        mLastShaderProgram = nullptr;
        mLastVertexBufferStride = 0;
        mLastBlendState.Reset();
        for (int i = 0; i < SHADER_MAX_TEXTURES; i++) {
            mLastResourceViews[i].Reset();
            mLastSamplerStates[i].Reset();
            mSamplerBound[i] = false;
        }
        mLastDepthTest = -1;
        mLastDepthMask = -1;
        mLastZmodeDecal = -1;
        mLastStencilMode = -1; // SOH [Enhancement] world light casting / actor shadows
        mLastPrimitaveTopology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
    });

    // Create D3D Debug mDevice if in debug mode

#if DEBUG_D3D
    ThrowIfFailed(mDevice->QueryInterface(__uuidof(ID3D11Debug), (void**)debug.GetAddressOf()),
                  mWindowBackend->GetWindowHandle(), "Failed to get ID3D11Debug device.");
#endif

    InitRasterizers();

    // Create the default framebuffer which represents the window
    FramebufferDX11& fb = mFrameBuffers[CreateFramebuffer()];

    // Check the size of the window
    DXGI_SWAP_CHAIN_DESC1 swap_chain_desc;
    ThrowIfFailed(mWindowBackend->GetSwapChain()->GetDesc1(&swap_chain_desc));
    mTextures[fb.texture_id].width = swap_chain_desc.Width;
    mTextures[fb.texture_id].height = swap_chain_desc.Height;
    fb.msaa_level = 1;
    PrepareScaledDecals(fb, swap_chain_desc.Height);

    for (uint32_t sample_count = 1; sample_count <= D3D11_MAX_MULTISAMPLE_SAMPLE_COUNT; sample_count++) {
        ThrowIfFailed(mDevice->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM, sample_count,
                                                             &mMsaaNumQualityLevels[sample_count - 1]));
        uint32_t depthQualityLevels = 0;
        ThrowIfFailed(mDevice->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT, sample_count,
                                                             &depthQualityLevels));
        mMsaaNumQualityLevels[sample_count - 1] =
            (std::min)(mMsaaNumQualityLevels[sample_count - 1], depthQualityLevels);
    }

    // Create main vertex buffer

    D3D11_BUFFER_DESC vertex_buffer_desc;
    ZeroMemory(&vertex_buffer_desc, sizeof(D3D11_BUFFER_DESC));

    vertex_buffer_desc.Usage = D3D11_USAGE_DYNAMIC;
    // Matches the CPU mBufVbo allocation in interpreter.cpp (VBO_MAX_FLOATS_PER_VERTEX floats/vertex).
    vertex_buffer_desc.ByteWidth = 256 * VBO_MAX_FLOATS_PER_VERTEX * 3 * sizeof(float); // Same as buf_vbo size in gfx_pc
    vertex_buffer_desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vertex_buffer_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    vertex_buffer_desc.MiscFlags = 0;

    ThrowIfFailed(mDevice->CreateBuffer(&vertex_buffer_desc, nullptr, mVertexBuffer.GetAddressOf()),
                  mWindowBackend->GetWindowHandle(), "Failed to create vertex buffer.");
    InitializeTriangleIndexBuffer();

    // Create per-frame constant buffer

    D3D11_BUFFER_DESC constant_buffer_desc;
    ZeroMemory(&constant_buffer_desc, sizeof(D3D11_BUFFER_DESC));

    constant_buffer_desc.Usage = D3D11_USAGE_DYNAMIC;
    constant_buffer_desc.ByteWidth = sizeof(PerFrameCB);
    constant_buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    constant_buffer_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    constant_buffer_desc.MiscFlags = 0;

    ThrowIfFailed(mDevice->CreateBuffer(&constant_buffer_desc, nullptr, mPerFrameCb.GetAddressOf()),
                  mWindowBackend->GetWindowHandle(), "Failed to create per-frame constant buffer.");

    // Create per-draw constant buffer

    constant_buffer_desc.Usage = D3D11_USAGE_DYNAMIC;
    constant_buffer_desc.ByteWidth = sizeof(PerDrawCB);
    constant_buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    constant_buffer_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    constant_buffer_desc.MiscFlags = 0;

    ThrowIfFailed(mDevice->CreateBuffer(&constant_buffer_desc, nullptr, mPerDrawCb.GetAddressOf()),
                  mWindowBackend->GetWindowHandle(), "Failed to create per-draw constant buffer.");

    // Create per-prim-depth constant buffer (G_ZS_PRIM), uploaded only when mPrimDepthDirty

    constant_buffer_desc.ByteWidth = sizeof(PerPrimDepthCB);
    ThrowIfFailed(mDevice->CreateBuffer(&constant_buffer_desc, nullptr, mPerPrimDepthCb.GetAddressOf()),
                  mWindowBackend->GetWindowHandle(), "Failed to create per-prim-depth constant buffer.");

    // Toon uses b3: b2 remains the host's primitive-depth buffer.
    constant_buffer_desc.ByteWidth = sizeof(PerToonCB);
    ThrowIfFailed(mDevice->CreateBuffer(&constant_buffer_desc, nullptr, mPerToonCb.GetAddressOf()),
                  mWindowBackend->GetWindowHandle(), "Failed to create toon-lighting constant buffer.");

    // Create compute shader that can be used to retrieve depth buffer values

    const char* shader_source = R"(
sampler my_sampler : register(s0);
Texture2D<float> tex : register(t0);
StructuredBuffer<int2> coord : register(t1);
RWStructuredBuffer<float> output : register(u0);

[numthreads(1, 1, 1)]
void CSMain(uint3 DTid : SV_DispatchThreadID) {
    output[DTid.x] = tex.Load(int3(coord[DTid.x], 0));
}
)";

    const char* shader_source_msaa = R"(
sampler my_sampler : register(s0);
Texture2DMS<float, 2> tex : register(t0);
StructuredBuffer<int2> coord : register(t1);
RWStructuredBuffer<float> output : register(u0);

[numthreads(1, 1, 1)]
void CSMain(uint3 DTid : SV_DispatchThreadID) {
    output[DTid.x] = tex.Load(coord[DTid.x], 0);
}
)";

#if DEBUG_D3D
    UINT compile_flags = D3DCOMPILE_DEBUG;
#else
    UINT compile_flags = D3DCOMPILE_OPTIMIZATION_LEVEL2;
#endif

    ComPtr<ID3DBlob> cs, error_blob;
    HRESULT hr;

    hr = mD3dCompile(shader_source, strlen(shader_source), nullptr, nullptr, nullptr, "CSMain", "cs_4_0", compile_flags,
                     0, cs.GetAddressOf(), error_blob.GetAddressOf());

    if (FAILED(hr)) {
        char* err = (char*)error_blob->GetBufferPointer();
        MessageBoxA(mWindowBackend->GetWindowHandle(), err, "Error", MB_OK | MB_ICONERROR);
        throw Ship::HResultException(hr, "Compute shader compilation failed");
    }

    ThrowIfFailed(mDevice->CreateComputeShader(cs->GetBufferPointer(), cs->GetBufferSize(), nullptr,
                                               mComputeShader.GetAddressOf()));

    hr = mD3dCompile(shader_source_msaa, strlen(shader_source_msaa), nullptr, nullptr, nullptr, "CSMain", "cs_4_1",
                     compile_flags, 0, mComputeShaderMsaaBlob.GetAddressOf(), error_blob.ReleaseAndGetAddressOf());

    if (FAILED(hr)) {
        char* err = (char*)error_blob->GetBufferPointer();
        MessageBoxA(mWindowBackend->GetWindowHandle(), err, "Error", MB_OK | MB_ICONERROR);
        throw Ship::HResultException(hr, "MSAA compute shader compilation failed");
    }

    // Create ImGui

    Fast::GuiWindowInitData window_impl;
    window_impl.Dx11 = { mWindowBackend->GetWindowHandle(), mContext.Get(), mDevice.Get() };
    window_impl.Backend = WindowBackend::FAST3D_DXGI_DX11;
    std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui())
        ->Init(window_impl);
}

int GfxRenderingAPIDX11::GetMaxTextureSize() {
    return D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
}

const char* GfxRenderingAPIDX11::GetName() {
    return "DirectX 11";
}

struct GfxClipParameters GfxRenderingAPIDX11::GetClipParameters() {
    return { true, false };
}

void GfxRenderingAPIDX11::UnloadShader(struct ShaderProgram* old_prg) {
}

void GfxRenderingAPIDX11::LoadShader(struct ShaderProgram* new_prg) {
    mShaderProgram = (struct ShaderProgramD3D11*)new_prg;
}

void GfxRenderingAPIDX11::ClearShaderCache() {
    mLastShaderProgram = nullptr;
    mShaderProgramPool.clear();
}

struct ShaderProgram* GfxRenderingAPIDX11::CreateAndLoadNewShader(uint64_t shader_id0, uint64_t shader_id1) {
    CCFeatures cc_features;
    gfx_cc_get_features(shader_id0, shader_id1, &cc_features);

    char* buf;
    size_t len, numFloats;

    auto shader = gfx_direct3d_common_build_shader(numFloats, cc_features, false,
                                                   mCurrentFilterMode == FILTER_THREE_POINT, mSrgbMode);

    buf = shader.data();
    len = shader.size();

    ComPtr<ID3DBlob> vs, ps;
    ComPtr<ID3DBlob> error_blob;

#if DEBUG_D3D
    UINT compile_flags = D3DCOMPILE_DEBUG;
#else
    UINT compile_flags = D3DCOMPILE_OPTIMIZATION_LEVEL2;
#endif

    HRESULT hr = mD3dCompile(buf, len, nullptr, nullptr, nullptr, "VSMain", "vs_4_0", compile_flags, 0,
                             vs.GetAddressOf(), error_blob.GetAddressOf());

    if (FAILED(hr)) {
        char* err = (char*)error_blob->GetBufferPointer();
        MessageBoxA(mWindowBackend->GetWindowHandle(), err, "Error", MB_OK | MB_ICONERROR);
        throw Ship::HResultException(hr, "Vertex shader compilation failed");
    }

    hr = mD3dCompile(buf, len, nullptr, nullptr, nullptr, "PSMain", "ps_4_0", compile_flags, 0, ps.GetAddressOf(),
                     error_blob.GetAddressOf());

    if (FAILED(hr)) {
        char* err = (char*)error_blob->GetBufferPointer();
        MessageBoxA(mWindowBackend->GetWindowHandle(), err, "Error", MB_OK | MB_ICONERROR);
        throw Ship::HResultException(hr, "Pixel shader compilation failed");
    }

    struct ShaderProgramD3D11* prg = &mShaderProgramPool[std::make_pair(shader_id0, shader_id1)];

    ThrowIfFailed(mDevice->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr,
                                              prg->vertex_shader.GetAddressOf()));
    ThrowIfFailed(mDevice->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr,
                                             prg->pixel_shader.GetAddressOf()));

    // Input Layout

    D3D11_INPUT_ELEMENT_DESC ied[18];
    uint8_t ied_index = 0;
    ied[ied_index++] = {
        "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0
    };
    for (UINT i = 0; i < 2; i++) {
        if (cc_features.usedTextures[i]) {
            ied[ied_index++] = {
                "TEXCOORD", i, DXGI_FORMAT_R32G32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0
            };
            if (cc_features.clamp[i][0]) {
                ied[ied_index++] = { "TEXCLAMPS",
                                     i,
                                     DXGI_FORMAT_R32_FLOAT,
                                     0,
                                     D3D11_APPEND_ALIGNED_ELEMENT,
                                     D3D11_INPUT_PER_VERTEX_DATA,
                                     0 };
            }
            if (cc_features.clamp[i][1]) {
                ied[ied_index++] = { "TEXCLAMPT",
                                     i,
                                     DXGI_FORMAT_R32_FLOAT,
                                     0,
                                     D3D11_APPEND_ALIGNED_ELEMENT,
                                     D3D11_INPUT_PER_VERTEX_DATA,
                                     0 };
            }
        }
    }
    if (cc_features.opt_fog) {
        ied[ied_index++] = {
            "FOG", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0
        };
    }
    if (cc_features.opt_grayscale) {
        ied[ied_index++] = { "GRAYSCALE",
                             0,
                             DXGI_FORMAT_R32G32B32A32_FLOAT,
                             0,
                             D3D11_APPEND_ALIGNED_ELEMENT,
                             D3D11_INPUT_PER_VERTEX_DATA,
                             0 };
    }
    // SOH [Enhancement] Toon lighting world-space normal (order must match the vbo packing).
    if (cc_features.opt_toon) {
        ied[ied_index++] = {
            "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0
        };
    }
    if (UsesMedallionField(cc_features)) {
        ied[ied_index++] = { "FORMPOSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT,
                             D3D11_INPUT_PER_VERTEX_DATA, 0 };
    }
    for (unsigned int i = 0; i < cc_features.numInputs; i++) {
        DXGI_FORMAT format = cc_features.opt_alpha ? DXGI_FORMAT_R32G32B32A32_FLOAT : DXGI_FORMAT_R32G32B32_FLOAT;
        ied[ied_index++] = { "INPUT", i, format, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 };
    }

    ThrowIfFailed(mDevice->CreateInputLayout(ied, ied_index, vs->GetBufferPointer(), vs->GetBufferSize(),
                                             prg->input_layout.GetAddressOf()));

    // Blend state

    D3D11_BLEND_DESC blend_desc;
    ZeroMemory(&blend_desc, sizeof(D3D11_BLEND_DESC));

    if (cc_features.opt_alpha || cc_features.opt_model_opacity) {
        blend_desc.RenderTarget[0].BlendEnable = true;
        blend_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        blend_desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        blend_desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blend_desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blend_desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        blend_desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    } else {
        blend_desc.RenderTarget[0].BlendEnable = false;
        blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    }

    ThrowIfFailed(mDevice->CreateBlendState(&blend_desc, prg->blend_state.GetAddressOf()));

    // Save some values

    prg->shader_id0 = shader_id0;
    prg->shader_id1 = shader_id1;
    prg->numInputs = cc_features.numInputs;
    prg->numFloats = GetShaderVertexLayout(cc_features).numFloats;
    prg->medallion = UsesMedallionField(cc_features);
    prg->medallionScene = prg->medallion && cc_features.opt_hydromancer;
    prg->opt_toon = cc_features.opt_toon && !cc_features.opt_hydromancer && !cc_features.opt_luminary && !cc_features.opt_soulweaver && !cc_features.opt_zephyr && !cc_features.opt_nightstalker && !cc_features.opt_pyreborn; // SOH [Enhancement] toon lighting
    prg->usedTextures[0] = cc_features.usedTextures[0];
    prg->usedTextures[1] = cc_features.usedTextures[1];
    prg->usedTextures[2] = cc_features.used_masks[0];
    prg->usedTextures[3] = cc_features.used_masks[1];
    prg->usedTextures[4] = cc_features.used_blend[0];
    prg->usedTextures[5] = cc_features.used_blend[1];

    return (struct ShaderProgram*)(mShaderProgram = prg);
}

struct ShaderProgram* GfxRenderingAPIDX11::LookupShader(uint64_t shader_id0, uint64_t shader_id1) {
    auto it = mShaderProgramPool.find(std::make_pair(shader_id0, shader_id1));
    return it == mShaderProgramPool.end() ? nullptr : (struct ShaderProgram*)&it->second;
}

void GfxRenderingAPIDX11::ShaderGetInfo(struct ShaderProgram* prg, uint8_t* numInputs, bool usedTextures[2]) {
    struct ShaderProgramD3D11* p = (struct ShaderProgramD3D11*)prg;

    *numInputs = p->numInputs;
    usedTextures[0] = p->usedTextures[0];
    usedTextures[1] = p->usedTextures[1];
}

uint32_t GfxRenderingAPIDX11::NewTexture() {
    mTextures.resize(mTextures.size() + 1);
    return (uint32_t)(mTextures.size() - 1);
}

void GfxRenderingAPIDX11::DeleteTexture(uint32_t texID) {
    // glDeleteTextures(1, &texID);
}

void GfxRenderingAPIDX11::SelectTexture(int tile, uint32_t texture_id) {
    mCurrentTile = tile;
    mCurrentTextureIds[tile] = texture_id;
}

static D3D11_TEXTURE_ADDRESS_MODE gfx_cm_to_d3d11(uint32_t val) {
    // TODO: handle G_TX_MIRROR | G_TX_CLAMP
    if (val & G_TX_CLAMP) {
        return D3D11_TEXTURE_ADDRESS_CLAMP;
    }
    return (val & G_TX_MIRROR) ? D3D11_TEXTURE_ADDRESS_MIRROR : D3D11_TEXTURE_ADDRESS_WRAP;
}

void GfxRenderingAPIDX11::UploadTexture(const uint8_t* rgba32_buf, uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) {
        return;
    }

    // Create texture

    TextureData* texture_data = &mTextures[mCurrentTextureIds[mCurrentTile]];
    texture_data->width = width;
    texture_data->height = height;

    D3D11_TEXTURE2D_DESC texture_desc;
    ZeroMemory(&texture_desc, sizeof(D3D11_TEXTURE2D_DESC));

    texture_desc.Width = width;
    texture_desc.Height = height;
    texture_desc.Usage = D3D11_USAGE_IMMUTABLE;
    texture_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    texture_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture_desc.CPUAccessFlags = 0;
    texture_desc.MiscFlags = 0; // D3D11_RESOURCE_MISC_GENERATE_MIPS ?
    texture_desc.ArraySize = 1;
    texture_desc.MipLevels = 1;
    texture_desc.SampleDesc.Count = 1;
    texture_desc.SampleDesc.Quality = 0;

    D3D11_SUBRESOURCE_DATA resource_data;
    resource_data.pSysMem = rgba32_buf;
    resource_data.SysMemPitch = width * 4;
    resource_data.SysMemSlicePitch = resource_data.SysMemPitch * height;

    ThrowIfFailed(
        mDevice->CreateTexture2D(&texture_desc, &resource_data, texture_data->texture.ReleaseAndGetAddressOf()));

    // Create shader resource view from texture

    ThrowIfFailed(mDevice->CreateShaderResourceView(texture_data->texture.Get(), nullptr,
                                                    texture_data->resource_view.ReleaseAndGetAddressOf()));
}

void GfxRenderingAPIDX11::SetSamplerParameters(int tile, bool linear_filter, uint32_t cms, uint32_t cmt) {
    D3D11_SAMPLER_DESC sampler_desc;
    ZeroMemory(&sampler_desc, sizeof(D3D11_SAMPLER_DESC));

    sampler_desc.Filter = linear_filter && mCurrentFilterMode == FILTER_LINEAR ? D3D11_FILTER_MIN_MAG_MIP_LINEAR
                                                                               : D3D11_FILTER_MIN_MAG_MIP_POINT;

    sampler_desc.AddressU = gfx_cm_to_d3d11(cms);
    sampler_desc.AddressV = gfx_cm_to_d3d11(cmt);
    sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler_desc.MinLOD = 0;
    sampler_desc.MaxLOD = D3D11_FLOAT32_MAX;

    TextureData* texture_data = &mTextures[mCurrentTextureIds[tile]];
    texture_data->linear_filtering = linear_filter;

    // All other descriptor fields are invariant here, including AddressW.
    const auto index = [](D3D11_TEXTURE_ADDRESS_MODE mode) {
        return mode == D3D11_TEXTURE_ADDRESS_WRAP ? 0 : (mode == D3D11_TEXTURE_ADDRESS_MIRROR ? 1 : 2);
    };
    auto& sampler = mSamplerPool[sampler_desc.Filter == D3D11_FILTER_MIN_MAG_MIP_LINEAR]
                                [index(sampler_desc.AddressU)][index(sampler_desc.AddressV)];
    if (!sampler) {
        ThrowIfFailed(mDevice->CreateSamplerState(&sampler_desc, sampler.GetAddressOf()));
    }
    if (texture_data->sampler_state.Get() != sampler.Get()) {
        texture_data->sampler_state = sampler;
    }
}

void GfxRenderingAPIDX11::SetDepthTestAndMask(bool depth_test, bool depth_mask) {
    mCurrentDepthTest = depth_test;
    mCurrentDepthMask = depth_mask;
}

void GfxRenderingAPIDX11::SetCurrentPrimDepth(float depth) {
    if (depth != mCurrentPrimDepth) {
        mCurrentPrimDepth = depth;
        mPrimDepthDirty = true;
    }
}

void GfxRenderingAPIDX11::SetZmodeDecal(bool zmode_decal) {
    mCurrentZmodeDecal = zmode_decal;
}

void GfxRenderingAPIDX11::SetViewport(int x, int y, int width, int height) {
    D3D11_VIEWPORT viewport;
    viewport.TopLeftX = x;
    viewport.TopLeftY = mRenderTargetHeight - y - height;
    viewport.Width = width;
    viewport.Height = height;
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;

    mContext->RSSetViewports(1, &viewport);
}

void GfxRenderingAPIDX11::SetScissor(int x, int y, int width, int height) {
    D3D11_RECT rect;
    rect.left = x;
    rect.top = mRenderTargetHeight - y - height;
    rect.right = x + width;
    rect.bottom = mRenderTargetHeight - y;

    mContext->RSSetScissorRects(1, &rect);
}

void GfxRenderingAPIDX11::SetUseAlpha(bool use_alpha) {
    // Already part of the pipeline state from shader info
}

void GfxRenderingAPIDX11::InitializeTriangleIndexBuffer() {
    D3D11_BUFFER_DESC desc{};
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.ByteWidth = TRIANGLE_BATCH_MAX_TRIANGLES * 3 * sizeof(uint16_t);
    desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ThrowIfFailed(mDevice->CreateBuffer(&desc, nullptr, mIndexBuffer.GetAddressOf()),
                  mWindowBackend->GetWindowHandle(), "Failed to create triangle index buffer.");
}

void GfxRenderingAPIDX11::SubmitIndexedTriangles(const uint16_t* indices, size_t indexCount) {
    D3D11_MAPPED_SUBRESOURCE mapped{};
    ThrowIfFailed(mContext->Map(mIndexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped));
    memcpy(mapped.pData, indices, indexCount * sizeof(uint16_t));
    mContext->Unmap(mIndexBuffer.Get(), 0);
    mContext->IASetIndexBuffer(mIndexBuffer.Get(), DXGI_FORMAT_R16_UINT, 0);
    mContext->DrawIndexed(static_cast<UINT>(indexCount), 0, 0);
}

// A single GPU color snapshot plus the existing scene depth SRV. The
// read-only DSV allows hardware occlusion during the same draw. No CPU
// readback, scene replay or collision/waterbox substitution.
bool GfxRenderingAPIDX11::DrawFieldWater(const FieldWater::Batch& batch) {
    auto& fb = mFrameBuffers[mCurrentFramebuffer];
    auto& dst = mTextures[fb.texture_id];
    auto& w = mFieldWaterPass;
    if (!fb.render_target_view || (!batch.lightMode && !fb.depth_stencil_srv) || !fb.depth_stencil_view ||
        !dst.texture || !mD3dCompile || batch.vertices.empty() ||
        batch.vertices.size() > (batch.params.fog[3] > 1.5f ? FieldWater::MaxWetTriangles
                                 : batch.rainOverlay        ? 882u
                                                            : TRIANGLE_BATCH_MAX_TRIANGLES) *
                                    3)
        return false;
    const bool ms = fb.msaa_level > 1;
    const bool fog = batch.FogMode();
    const bool sky = batch.vertices.front().material > 23.5f;
    if (batch.params.fog[3]>2.5f && (!fog || (w.fogFailed && ms==w.msaa))) return false;
    if (w.failed && ms == w.msaa) return false;
    if (!w.vs || ms != w.msaa) {
        w = {};
        w.msaa = ms;
        w.failed = true;
        std::string source = FieldWater::Source(true, ms);
        auto compile = [&](const char* entry, const char* target, ID3DBlob** blob) {
            ComPtr<ID3DBlob> error;
            HRESULT hr = mD3dCompile(source.data(), source.size(), nullptr, nullptr, nullptr, entry, target,
                                     D3DCOMPILE_OPTIMIZATION_LEVEL2, 0, blob, error.GetAddressOf());
            if (FAILED(hr)) {
                SPDLOG_WARN("Field water shader {} unavailable: {}", entry,
                            error ? static_cast<const char*>(error->GetBufferPointer()) : "unknown compiler error");
            }
            return SUCCEEDED(hr);
        };
        ComPtr<ID3DBlob> vs, ps;
        if (!compile("WaterVS", ms ? "vs_4_1" : "vs_4_0", vs.GetAddressOf()) ||
            !compile("WaterPS", ms ? "ps_4_1" : "ps_4_0", ps.GetAddressOf())) return false;
        if (FAILED(mDevice->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, w.vs.GetAddressOf())) ||
            FAILED(mDevice->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, w.ps.GetAddressOf())))
            return false;
        D3D11_INPUT_ELEMENT_DESC attrs[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0 }
        };
        if (FAILED(mDevice->CreateInputLayout(attrs, 3, vs->GetBufferPointer(), vs->GetBufferSize(),
                                              w.layout.GetAddressOf()))) return false;
        D3D11_BUFFER_DESC bd{};
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.ByteWidth = sizeof(FieldWater::Vertex) * 3 * FieldWater::InitialWetTriangles;
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(mDevice->CreateBuffer(&bd, nullptr, w.vb.GetAddressOf())))
            return false;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.ByteWidth = sizeof(FieldWater::Upload);
        if (FAILED(mDevice->CreateBuffer(&bd, nullptr, w.cb.GetAddressOf())))
            return false;
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        sd.MaxAnisotropy = 1;
        if (FAILED(mDevice->CreateSamplerState(&sd, w.border.GetAddressOf()))) return false;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        if (FAILED(mDevice->CreateSamplerState(&sd, w.wrap.GetAddressOf()))) return false;
        D3D11_BLEND_DESC blendDesc{};
        auto& target = blendDesc.RenderTarget[0];
        target.BlendEnable = TRUE;
        target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
        target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        target.SrcBlendAlpha = D3D11_BLEND_ONE;
        target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(mDevice->CreateBlendState(&blendDesc, w.alpha.GetAddressOf()))) return false;
        D3D11_DEPTH_STENCIL_DESC ds{};
        ds.DepthEnable = TRUE;
        ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        if (FAILED(mDevice->CreateDepthStencilState(&ds, w.depth.GetAddressOf()))) return false;
        D3D11_TEXTURE2D_DESC td{};
        td.Width = td.Height = FieldWater::Tile;
        td.ArraySize = td.SampleDesc.Count = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        ComPtr<ID3D11Texture2D> tile;
        if (FAILED(mDevice->CreateTexture2D(&td, nullptr, tile.GetAddressOf())) ||
            FAILED(mDevice->CreateShaderResourceView(tile.Get(), nullptr, w.waves.GetAddressOf()))) return false;
        mContext->UpdateSubresource(tile.Get(), 0, nullptr, FieldWater::Waves().data(), 4 * FieldWater::Tile, 0);
        mContext->GenerateMips(w.waves.Get());
        w.failed = false;
    }
    if (sky && !w.skyPs) {
        if (w.skyFailed)
            return false;
        w.skyFailed = true;
        const std::string source = FieldWater::Source(true, ms, false, true);
        ComPtr<ID3DBlob> blob, error;
        const HRESULT result =
            mD3dCompile(source.data(), source.size(), nullptr, nullptr, nullptr, "WaterPS", ms ? "ps_4_1" : "ps_4_0",
                        D3DCOMPILE_OPTIMIZATION_LEVEL2, 0, blob.GetAddressOf(), error.GetAddressOf());
        if (FAILED(result)) {
            SPDLOG_WARN("Dynamic sky shader unavailable: {}",
                        error ? static_cast<const char*>(error->GetBufferPointer()) : "unknown compiler error");
            return false;
        }
        if (FAILED(mDevice->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr,
                                              w.skyPs.GetAddressOf())))
            return false;
        w.skyFailed = false;
    }
    if (fog && !w.fogPs) {
        w.fogFailed = true;
        const std::string source = FieldWater::Source(true, ms, true);
        ComPtr<ID3DBlob> blob, error;
        const HRESULT result=mD3dCompile(source.data(),source.size(),nullptr,nullptr,nullptr,"WaterPS",
            ms?"ps_4_1":"ps_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL2,0,blob.GetAddressOf(),error.GetAddressOf());
        if (FAILED(result)) {
            SPDLOG_WARN("Interactive fog shader unavailable: {}",
                error?static_cast<const char*>(error->GetBufferPointer()):"unknown compiler error");
            return false;
        }
        if (FAILED(mDevice->CreatePixelShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,w.fogPs.GetAddressOf())))
            return false;
        D3D11_TEXTURE2D_DESC grid{};
        grid.Width=grid.Height=FieldWater::FogTile;
        grid.MipLevels=grid.ArraySize=grid.SampleDesc.Count=1;
        grid.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
        grid.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(mDevice->CreateTexture2D(&grid,nullptr,w.fogTexture.GetAddressOf())) ||
            FAILED(mDevice->CreateShaderResourceView(w.fogTexture.Get(),nullptr,w.fogGrid.GetAddressOf()))) return false;
        D3D11_DEPTH_STENCIL_DESC ds{};
        ds.DepthEnable=FALSE;
        ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        ds.DepthFunc=D3D11_COMPARISON_ALWAYS;
        if (FAILED(mDevice->CreateDepthStencilState(&ds,w.noDepth.GetAddressOf()))) return false;
        w.fogFailed = false;
    }
    if (fog) {
        mContext->UpdateSubresource(w.fogTexture.Get(),0,nullptr,batch.fogGrid.data(),
            FieldWater::FogTile*sizeof(batch.fogGrid[0]),0);
    }
    D3D11_TEXTURE2D_DESC desc{};
    dst.texture->GetDesc(&desc);
    // MSAA resolve is necessarily full-frame on D3D11; use the analytic
    // lens fallback in that case instead of adding that cost for tiny drops.
    const auto lensCopies=ms ? FieldWater::LensCopies{} :
        FieldWater::LensSnapshotRects(batch,int(desc.Width),int(desc.Height),true);
    const bool lens=lensCopies.count!=0;
    const bool colorSnapshot = !batch.lightMode || lens || sky;
    if (colorSnapshot && (!w.scene || w.width != desc.Width || w.height != desc.Height || w.format != desc.Format)) {
        w.scene.Reset();
        w.color.Reset();
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.SampleDesc = { 1, 0 };
        desc.MiscFlags = 0;
        if (FAILED(mDevice->CreateTexture2D(&desc, nullptr, w.color.GetAddressOf())) ||
            FAILED(mDevice->CreateShaderResourceView(w.color.Get(), nullptr, w.scene.GetAddressOf()))) return false;
        w.width = desc.Width;
        w.height = desc.Height;
        w.format = desc.Format;
    }
    if (!batch.lightMode && w.sourceDepth.Get() != fb.depth_stencil_view.Get()) {
        w.readDepth.Reset();
        w.sourceDepth.Reset();
        D3D11_DEPTH_STENCIL_VIEW_DESC view{};
        fb.depth_stencil_view->GetDesc(&view);
        view.Flags |= D3D11_DSV_READ_ONLY_DEPTH;
        ComPtr<ID3D11Resource> depth;
        fb.depth_stencil_view->GetResource(depth.GetAddressOf());
        if (FAILED(mDevice->CreateDepthStencilView(depth.Get(), &view, w.readDepth.GetAddressOf()))) return false;
        w.sourceDepth = fb.depth_stencil_view;
    }
    auto upload = [&](ID3D11Buffer* buffer, const void* data, size_t size) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(mContext->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return false;
        memcpy(mapped.pData, data, size);
        mContext->Unmap(buffer, 0);
        return true;
    };
    // Ordinary water batches retain the original allocation; grow only
    // when the accepted deferred receiver geometry actually needs it.
    if (batch.vertices.size() > FieldWater::InitialWetTriangles * 3 &&
        !FieldWater::EnsureReceiverBuffer(mDevice.Get(), w.vb, batch.vertices.size()))
        return false;
    FieldWater::Upload constants{ batch.params, batch.shelter };
    auto& u = constants.params;
    auto& iceView = sky ? w.sky : w.ice;
    auto& loaded = sky ? w.loadedSky : w.loadedIce;
    if (!fog && batch.iceLayers) {
        if (loaded != batch.iceLayers) {
            const auto& ice = *batch.iceLayers;
            D3D11_TEXTURE2D_DESC td{};
            td.Width = td.Height = ice.size;
            td.ArraySize = td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_R8G8_UNORM;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
            ComPtr<ID3D11Texture2D> tile;
            iceView.Reset();
            loaded = batch.iceLayers;
            if (SUCCEEDED(mDevice->CreateTexture2D(&td, nullptr, tile.GetAddressOf())) &&
                SUCCEEDED(mDevice->CreateShaderResourceView(tile.Get(), nullptr, iceView.GetAddressOf()))) {
                mContext->UpdateSubresource(tile.Get(), 0, nullptr, ice.rg.data(), 2 * ice.size, 0);
                mContext->GenerateMips(iceView.Get());
            }
        }
        if (iceView)
            u.wetness[2] = 2.f;
    }
    if (sky && !iceView)
        return false;
    if (batch.LensMode() && !lens)
        u.fog[3] = -1.f;
    u.Target(float(desc.Width), float(desc.Height), true);
    if (!upload(w.vb.Get(), batch.vertices.data(), sizeof(FieldWater::Vertex) * batch.vertices.size()) ||
        !upload(w.cb.Get(), &constants, sizeof(constants)))
        return false;

    // Preserve the actual bindings. The regular path caches them across
    // indexed and non-indexed draws and may skip redundant state changes.
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> vb, cb;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11DepthStencilState> depth;
    ComPtr<ID3D11RasterizerState> raster;
    UINT stride, offset, mask, ref;
    FLOAT factor[4];
    D3D11_PRIMITIVE_TOPOLOGY topo;
    ID3D11ShaderResourceView* oldViews[4]{};
    ID3D11SamplerState* oldSamplers[2]{};
    mContext->VSGetShader(vs.GetAddressOf(), nullptr, nullptr);
    mContext->PSGetShader(ps.GetAddressOf(), nullptr, nullptr);
    mContext->IAGetInputLayout(layout.GetAddressOf());
    mContext->IAGetPrimitiveTopology(&topo);
    mContext->IAGetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
    mContext->PSGetConstantBuffers(0, 1, cb.GetAddressOf());
    mContext->PSGetShaderResources(0, 4, oldViews);
    mContext->PSGetSamplers(0, 2, oldSamplers);
    mContext->OMGetDepthStencilState(depth.GetAddressOf(), &ref);
    mContext->OMGetBlendState(blend.GetAddressOf(), factor, &mask);
    mContext->RSGetState(raster.GetAddressOf());

    if (colorSnapshot) {
        mContext->OMSetRenderTargets(0, nullptr, nullptr);
        if (lens) {
            // Copy only bounded bead rectangles. Trails do not sample scene
            // color, and the native depth target remains untouched.
            for(unsigned i=0;i<lensCopies.count;++i) {
                const auto& r=lensCopies.rects[i];
                const D3D11_BOX region{UINT(r.x0),UINT(r.y0),0,UINT(r.x1),UINT(r.y1),1};
                mContext->CopySubresourceRegion(w.color.Get(),0,region.left,region.top,0,dst.texture.Get(),0,&region);
            }
        } else if (ms) {
            // D3D11 resolves multisampled resources as a whole subresource.
            mContext->ResolveSubresource(w.color.Get(), 0, dst.texture.Get(), 0, w.format);
        } else {
            const auto box = FieldWater::LocalSnapshotBounds(batch, int(desc.Width), int(desc.Height), true);
            if (box.Full(int(desc.Width), int(desc.Height))) {
                mContext->CopyResource(w.color.Get(), dst.texture.Get());
            } else {
                const D3D11_BOX region{ UINT(box.x0), UINT(box.y0), 0, UINT(box.x1), UINT(box.y1), 1 };
                mContext->CopySubresourceRegion(w.color.Get(), 0, region.left, region.top, 0, dst.texture.Get(), 0,
                                                &region);
            }
        }
        mContext->OMSetRenderTargets(1, fb.render_target_view.GetAddressOf(),
                                     batch.lightMode ? fb.depth_stencil_view.Get() : w.readDepth.Get());
    }
    mContext->OMSetDepthStencilState(fog?w.noDepth.Get():w.depth.Get(), 0);
    mContext->OMSetBlendState(batch.lightMode ? w.alpha.Get() : nullptr, nullptr, 0xFFFFFFFF);
    auto* fieldRaster = mRasterizerStates[ms ? FieldMSAA : Field].Get();
    if (fieldRaster != raster.Get()) mContext->RSSetState(fieldRaster);
    mContext->VSSetShader(w.vs.Get(), nullptr, 0);
    mContext->PSSetShader(sky ? w.skyPs.Get() : fog ? w.fogPs.Get() : w.ps.Get(), nullptr, 0);
    mContext->IASetInputLayout(w.layout.Get());
    mContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT vertexSize = sizeof(FieldWater::Vertex), zero = 0;
    mContext->IASetVertexBuffers(0, 1, w.vb.GetAddressOf(), &vertexSize, &zero);
    mContext->PSSetConstantBuffers(0, 1, w.cb.GetAddressOf());
    ID3D11ShaderResourceView* views[] = { colorSnapshot ? w.scene.Get() : nullptr,
                                          batch.lightMode ? nullptr : fb.depth_stencil_srv.Get(), w.waves.Get(),
                                          fog ? w.fogGrid.Get() : (batch.iceLayers ? iceView.Get() : nullptr) };
    ID3D11SamplerState* samplers[] = { w.border.Get(), w.wrap.Get() };
    mContext->PSSetShaderResources(0, 4, views);
    const bool changeSamplers = oldSamplers[0] != samplers[0] || oldSamplers[1] != samplers[1];
    if (changeSamplers) mContext->PSSetSamplers(0, 2, samplers);
    FieldWater::DrawReceiverRanges(mContext.Get(), batch, int(desc.Height));

    mContext->PSSetShaderResources(0, 4, oldViews);
    if (changeSamplers) mContext->PSSetSamplers(0, 2, oldSamplers);
    for (auto* v : oldViews) if (v) v->Release();
    for (auto* s : oldSamplers) if (s) s->Release();
    mContext->OMSetRenderTargets(1, fb.render_target_view.GetAddressOf(), fb.depth_stencil_view.Get());
    mContext->OMSetDepthStencilState(depth.Get(), ref);
    mContext->OMSetBlendState(blend.Get(), factor, mask);
    if (fieldRaster != raster.Get()) mContext->RSSetState(raster.Get());
    mContext->VSSetShader(vs.Get(), nullptr, 0);
    mContext->PSSetShader(ps.Get(), nullptr, 0);
    mContext->IASetInputLayout(layout.Get());
    mContext->IASetPrimitiveTopology(topo);
    mContext->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
    mContext->PSSetConstantBuffers(0, 1, cb.GetAddressOf());
    return true;
}

void GfxRenderingAPIDX11::DrawTriangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) {
    DrawTrianglesInternal(buf_vbo, buf_vbo_len, buf_vbo_num_tris, nullptr);
}

void GfxRenderingAPIDX11::DrawIndexedTriangles(float vertices[], size_t floatCount, const uint16_t* indices,
                                             size_t indexCount, size_t stride) {
    if (indexCount == 0) return;
    if (stride == 0 || floatCount % stride != 0 || indexCount % 3 != 0 ||
        indexCount > TRIANGLE_BATCH_MAX_TRIANGLES * 3 ||
        floatCount > TRIANGLE_BATCH_MAX_TRIANGLES * 3 * VBO_MAX_FLOATS_PER_VERTEX) {
        assert(false && "Invalid indexed triangle batch");
        return;
    }
    DrawTrianglesInternal(vertices, floatCount, indexCount / 3, indices);
}

void GfxRenderingAPIDX11::BindMedallionTextures() {
    auto& r = mMedallion;
    if (!r.initialized) {
        r.initialized = true;
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sampler.MaxAnisotropy = 1;
        sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;
        mDevice->CreateSamplerState(&sampler, r.wrap.GetAddressOf());
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        mDevice->CreateSamplerState(&sampler, r.clamp.GetAddressOf());

        constexpr UINT size = MedallionField::Size;
        const auto& volume = MedallionField::Data();
        D3D11_TEXTURE3D_DESC desc{};
        desc.Width = desc.Height = desc.Depth = size;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{ volume.data(), 4 * size, 4 * size * size };
        ComPtr<ID3D11Texture3D> texture;
        if (SUCCEEDED(mDevice->CreateTexture3D(&desc, &data, texture.GetAddressOf()))) {
            mDevice->CreateShaderResourceView(texture.Get(), nullptr, r.field.GetAddressOf());
        }
    }

    if (mShaderProgram->medallionScene && !r.captured) {
        r.captured = true;
        r.source = -1;
        auto& fb = mFrameBuffers[mCurrentFramebuffer];
        auto* src = mTextures[fb.texture_id].texture.Get();
        if (src && fb.render_target_view) {
            // Never write the previous frame's scene while it is still sampled.
            ID3D11ShaderResourceView* empty = nullptr;
            mContext->PSSetShaderResources(7, 1, &empty);
            D3D11_TEXTURE2D_DESC desc{};
            src->GetDesc(&desc);
            const bool msaa = desc.SampleDesc.Count > 1;
            if (!r.scene || r.width != desc.Width || r.height != desc.Height || r.format != desc.Format) {
                r.scene.Reset();
                r.color.Reset();
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                desc.SampleDesc = { 1, 0 };
                desc.MiscFlags = 0;
                desc.Usage = D3D11_USAGE_DEFAULT;
                desc.CPUAccessFlags = 0;
                if (SUCCEEDED(mDevice->CreateTexture2D(&desc, nullptr, r.color.GetAddressOf())) &&
                    SUCCEEDED(mDevice->CreateShaderResourceView(r.color.Get(), nullptr, r.scene.GetAddressOf()))) {
                    r.width = desc.Width;
                    r.height = desc.Height;
                    r.format = desc.Format;
                }
            }
            if (r.scene) {
                if (msaa) {
                    mContext->ResolveSubresource(r.color.Get(), 0, src, 0, desc.Format);
                } else {
                    mContext->CopyResource(r.color.Get(), src);
                }
                r.source = mCurrentFramebuffer;
            }
        }
    }
    // Fast3D texture/mask/blend resources occupy t0–t5 and s0–s5.
    const bool useScene = mShaderProgram->medallionScene && r.source == mCurrentFramebuffer && r.clamp;
    ID3D11ShaderResourceView* views[] = { r.wrap ? r.field.Get() : nullptr, useScene ? r.scene.Get() : nullptr };
    ID3D11SamplerState* samplers[] = { r.wrap.Get(), r.clamp.Get() };
    mContext->PSSetShaderResources(6, 2, views);
    if (!mMedallionSamplersBound) {
        mContext->PSSetSamplers(6, 2, samplers);
        mMedallionSamplersBound = true;
    }
}

void GfxRenderingAPIDX11::DrawTrianglesInternal(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris,
                                              const uint16_t* indices) {

    // SOH [Enhancement] World light casting: also rebuild when the stencil mode changes. The decal
    // flag participates because DepthFunc below depends on it; without it a decal-only change kept the
    // previous compare function (mLastZmodeDecal itself is updated by the rasterizer block further down).
    if (mLastDepthTest != mCurrentDepthTest || mLastDepthMask != mCurrentDepthMask ||
        mLastZmodeDecal != mCurrentZmodeDecal || mLastStencilMode != mStencilMode) {
        mLastDepthTest = mCurrentDepthTest;
        mLastDepthMask = mCurrentDepthMask;
        mLastStencilMode = mStencilMode;

        // SOH [Enhancement] Depth-stencil states are cached (created lazily, kept for the device's
        // lifetime): the stencil features flip the mode many times per frame, and re-running
        // CreateDepthStencilState on every flip churned a driver object per change. Same key scheme as
        // the Metal backend's cache.
        uint32_t dsKey = (mCurrentDepthTest ? 1u : 0u) | ((mCurrentDepthMask ? 1u : 0u) << 1) |
                         ((mCurrentZmodeDecal ? 1u : 0u) << 2) | (((uint32_t)mStencilMode & 7u) << 3);
        if (mDepthStencilStates[dsKey] == nullptr) {
            D3D11_DEPTH_STENCIL_DESC depth_stencil_desc;
            ZeroMemory(&depth_stencil_desc, sizeof(D3D11_DEPTH_STENCIL_DESC));

            depth_stencil_desc.DepthEnable = mCurrentDepthTest || mCurrentDepthMask;
            depth_stencil_desc.DepthWriteMask =
                mCurrentDepthMask ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
            depth_stencil_desc.DepthFunc =
                mCurrentDepthTest ? (mCurrentZmodeDecal ? D3D11_COMPARISON_LESS_EQUAL : D3D11_COMPARISON_LESS)
                                  : D3D11_COMPARISON_ALWAYS;

            // SOH [Enhancement] World light casting / actor shadows stencil volume state. Off leaves the
            // stencil disabled (rendering unchanged). The single-sided mask modes (z-fail) use identical
            // front/back ops because those passes cull game-side; VolumeIncrDecr is the two-sided single
            // pass — opposite WRAP ops per facing (D3D11_STENCIL_OP_INCR/DECR wrap; the _SAT variants
            // clamp), order/polarity independent. The composite draws where stencil != 0 and zeroes it as
            // it goes (self-clearing).
            if (mStencilMode == (int)StencilMode::Off) {
                depth_stencil_desc.StencilEnable = false;
            } else {
                depth_stencil_desc.StencilEnable = true;
                depth_stencil_desc.StencilReadMask = 0xFF;
                depth_stencil_desc.StencilWriteMask = 0xFF;

                D3D11_DEPTH_STENCILOP_DESC op;
                op.StencilFailOp = D3D11_STENCIL_OP_KEEP;
                if (mStencilMode == (int)StencilMode::VolumeIncr) {
                    op.StencilDepthFailOp = D3D11_STENCIL_OP_INCR_SAT;
                    op.StencilPassOp = D3D11_STENCIL_OP_KEEP;
                    op.StencilFunc = D3D11_COMPARISON_ALWAYS;
                } else if (mStencilMode == (int)StencilMode::VolumeDecr) {
                    op.StencilDepthFailOp = D3D11_STENCIL_OP_DECR_SAT;
                    op.StencilPassOp = D3D11_STENCIL_OP_KEEP;
                    op.StencilFunc = D3D11_COMPARISON_ALWAYS;
                } else if (mStencilMode == (int)StencilMode::VolumeIncrDecr) {
                    op.StencilDepthFailOp = D3D11_STENCIL_OP_INCR; // wrap
                    op.StencilPassOp = D3D11_STENCIL_OP_KEEP;
                    op.StencilFunc = D3D11_COMPARISON_ALWAYS;
                } else { // Composite: draw where stencil != ref(0), zeroing it
                    op.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
                    op.StencilPassOp = D3D11_STENCIL_OP_ZERO;
                    op.StencilFunc = D3D11_COMPARISON_NOT_EQUAL;
                }
                depth_stencil_desc.FrontFace = op;
                depth_stencil_desc.BackFace = op;
                if (mStencilMode == (int)StencilMode::VolumeIncrDecr) {
                    depth_stencil_desc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_DECR; // wrap
                }
            }

            ThrowIfFailed(
                mDevice->CreateDepthStencilState(&depth_stencil_desc, mDepthStencilStates[dsKey].GetAddressOf()));
        }
        mContext->OMSetDepthStencilState(mDepthStencilStates[dsKey].Get(), 0);
    }

    mLastZmodeDecal = mCurrentZmodeDecal;
    auto* raster = mRasterizerStates[mCurrentZmodeDecal ? Decal : Solid].Get();
    if (mCurrentZmodeDecal && (mDecalMode == 1 || mDecalMode == 2)) {
        auto* scaled = mFrameBuffers[mCurrentFramebuffer].scaledDecal[mDecalMode - 1].Get();
        if (scaled) raster = scaled;
    }
    if (mBoundRasterizer.Get() != raster) {
        mContext->RSSetState(raster);
        mBoundRasterizer = raster;
    }

    bool textures_changed = false;

    for (int i = 0; i < SHADER_MAX_TEXTURES; i++) {
        if (mShaderProgram->usedTextures[i]) {
            // mTextures is append-only (NewTexture just resizes +1, DeleteTexture is a no-op),
            // so this is really just catching stale IDs left over from before we zero-initialized
            // mCurrentTextureIds. No entries are ever removed, so gaps aren't a concern.
            if (mCurrentTextureIds[i] >= mTextures.size()) {
                continue;
            }
            auto& texture = mTextures[mCurrentTextureIds[i]];
            if (mLastResourceViews[i].Get() != texture.resource_view.Get()) {
                mLastResourceViews[i] = texture.resource_view;
                mContext->PSSetShaderResources(i, 1, texture.resource_view.GetAddressOf());
            }
            // Wrap and filtering can change without replacing the shader resource view.
            if (!mSamplerBound[i] || mLastSamplerStates[i].Get() != texture.sampler_state.Get()) {
                mContext->PSSetSamplers(i, 1, texture.sampler_state.GetAddressOf());
                mLastSamplerStates[i] = texture.sampler_state;
                mSamplerBound[i] = true;
            }
            if (mCurrentFilterMode == FILTER_THREE_POINT) {
                auto& info = mPerDrawCbData.mTextures[i];
                if (!mTextureInfoUploaded || info.width != texture.width || info.height != texture.height ||
                    info.linear_filtering != texture.linear_filtering) {
                    info = { texture.width, texture.height, uint32_t(texture.linear_filtering), 0 };
                    textures_changed = true;
                }
            }
        }
    }

    // Set per-draw constant buffer
    if (textures_changed) {
        D3D11_MAPPED_SUBRESOURCE ms;
        ZeroMemory(&ms, sizeof(D3D11_MAPPED_SUBRESOURCE));
        ThrowIfFailed(mContext->Map(mPerDrawCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms));
        memcpy(ms.pData, &mPerDrawCbData, sizeof(PerDrawCB));
        mContext->Unmap(mPerDrawCb.Get(), 0);
        mTextureInfoUploaded = true;
    }

    // Upload the shared per-draw scalar constants when either changes.
    if (mPrimDepthDirty || mModelOpacityDirty) {
        mPerPrimDepthCbData.prim_depth = mCurrentPrimDepth;
        mPerPrimDepthCbData.model_opacity = mCurrentModelOpacity;
        D3D11_MAPPED_SUBRESOURCE ms;
        ZeroMemory(&ms, sizeof(D3D11_MAPPED_SUBRESOURCE));
        mContext->Map(mPerPrimDepthCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
        memcpy(ms.pData, &mPerPrimDepthCbData, sizeof(PerPrimDepthCB));
        mContext->Unmap(mPerPrimDepthCb.Get(), 0);
        mPrimDepthDirty = false;
        mModelOpacityDirty = false;
    }

    // b3 is persistent across batches. Compare the complete packed value including
    // ambient and ramp data, since the same light may span several materials.
    if (mShaderProgram->opt_toon) {
        PerToonCB next{};
        for (int j = 0; j < 3; j++) {
            next.toon_light_dir[j] = mToonLightDir[j];
            next.toon_light_color[j] = mToonLightColor[j];
            next.toon_ambient[j] = mToonAmbient[j];
        }
        next.toon_ramp_center = mToonRampCenter;
        next.toon_ramp_softness = mToonRampSoftness;
        next.toon_highlight_intensity = mToonHighlightIntensity;
        next.toon_shadow_intensity = mToonShadowIntensity;
        next.toon_debug = mToonDebug;
        if (!mToonUploaded || std::memcmp(&next, &mPerToonCbData, sizeof(next)) != 0) {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            ThrowIfFailed(mContext->Map(mPerToonCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped));
            memcpy(mapped.pData, &next, sizeof(next));
            mContext->Unmap(mPerToonCb.Get(), 0);
            mPerToonCbData = next;
            mToonUploaded = true;
        }
    }

    // Set vertex buffer data

    D3D11_MAPPED_SUBRESOURCE ms;
    ZeroMemory(&ms, sizeof(D3D11_MAPPED_SUBRESOURCE));
    mContext->Map(mVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
    memcpy(ms.pData, buf_vbo, buf_vbo_len * sizeof(float));
    mContext->Unmap(mVertexBuffer.Get(), 0);

    if (mShaderProgram->medallion) {
        BindMedallionTextures();
    }
    uint32_t stride = mShaderProgram->numFloats * sizeof(float);
    uint32_t offset = 0;

    if (mLastVertexBufferStride != stride) {
        mLastVertexBufferStride = stride;
        mContext->IASetVertexBuffers(0, 1, mVertexBuffer.GetAddressOf(), &stride, &offset);
    }

    if (mLastShaderProgram != mShaderProgram) {
        mLastShaderProgram = mShaderProgram;
        mContext->IASetInputLayout(mShaderProgram->input_layout.Get());
        mContext->VSSetShader(mShaderProgram->vertex_shader.Get(), 0, 0);
        mContext->PSSetShader(mShaderProgram->pixel_shader.Get(), 0, 0);

        if (mLastBlendState.Get() != mShaderProgram->blend_state.Get()) {
            mLastBlendState = mShaderProgram->blend_state.Get();
            mContext->OMSetBlendState(mShaderProgram->blend_state.Get(), 0, 0xFFFFFFFF);
        }
    }

    if (mLastPrimitaveTopology != D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST) {
        mLastPrimitaveTopology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        mContext->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    if (indices != nullptr) {
        SubmitIndexedTriangles(indices, buf_vbo_num_tris * 3);
    } else {
        mContext->Draw(buf_vbo_num_tris * 3, 0);
    }
}

void GfxRenderingAPIDX11::OnResize() {
    // create_render_target_views(true);
}

void GfxRenderingAPIDX11::StartFrame() {
    mMedallionSamplersBound = false;
    mDecalMode = Ship::Context::GetRawInstance()->GetConsoleVariables()->GetInteger(CVAR_Z_FIGHTING_MODE, 0);
    // The GUI or an external pass may have rebound a sampler since the last frame.
    for (auto& bound : mSamplerBound) bound = false;
    // Set per-frame constant buffer
    mStencilMode = (int)StencilMode::Off;
    mLastStencilMode = -1;
    ID3D11Buffer* buffers[4] = { mPerFrameCb.Get(), mPerDrawCb.Get(), mPerPrimDepthCb.Get(), mPerToonCb.Get() };
    mContext->PSSetConstantBuffers(0, 4, buffers);

    mPerFrameCbData.noise_frame++;
    mPerFrameCbData.shadow_eye_phase = GetShadowEyeGlowPhase();
    mPerFrameCbData.medallion_seconds = MedallionSeconds();
    mMedallion.captured = false;
    if (mPerFrameCbData.noise_frame > 150) {
        // No high values, as noise starts to look ugly
        mPerFrameCbData.noise_frame = 0;
    }
}

void GfxRenderingAPIDX11::EndFrame() {
    mContext->Flush();
}

void GfxRenderingAPIDX11::FinishRender() {
}

int GfxRenderingAPIDX11::CreateFramebuffer() {
    uint32_t texture_id = NewTexture();
    TextureData& t = mTextures[texture_id];

    size_t index = mFrameBuffers.size();
    mFrameBuffers.resize(mFrameBuffers.size() + 1);
    FramebufferDX11& data = mFrameBuffers.back();
    data.texture_id = texture_id;

    uint32_t tile = 0;
    uint32_t saved = mCurrentTextureIds[tile];
    mCurrentTextureIds[tile] = texture_id;
    SetSamplerParameters(0, true, G_TX_WRAP, G_TX_WRAP);
    mCurrentTextureIds[tile] = saved;

    return (int)index;
}

void GfxRenderingAPIDX11::UpdateFramebufferParameters(int fb_id, uint32_t width, uint32_t height, uint32_t msaa_level,
                                                      bool opengl_invertY, bool render_target, bool has_depth_buffer,
                                                      bool can_extract_depth) {
    FramebufferDX11& fb = mFrameBuffers[fb_id];
    TextureData& tex = mTextures[fb.texture_id];

    width = ((width) > (1U) ? (width) : (1U));
    height = ((height) > (1U) ? (height) : (1U));
    // We can't use MSAA the way we are using it on feature level 10_0 hardware, so disable it altogether.
    msaa_level = mFeatureLevel < D3D_FEATURE_LEVEL_10_1 ? 1 : msaa_level;
    while (msaa_level > 1 && mMsaaNumQualityLevels[msaa_level - 1] == 0) {
        --msaa_level;
    }

    if (render_target) PrepareScaledDecals(fb, height);

    bool diff = tex.width != width || tex.height != height || fb.msaa_level != msaa_level;

    if (diff || (fb.render_target_view.Get() != nullptr) != render_target) {
        if (fb_id != 0) {
            D3D11_TEXTURE2D_DESC texture_desc;
            texture_desc.Width = width;
            texture_desc.Height = height;
            texture_desc.Usage = D3D11_USAGE_DEFAULT;
            texture_desc.BindFlags =
                (msaa_level <= 1 ? D3D11_BIND_SHADER_RESOURCE : 0) | (render_target ? D3D11_BIND_RENDER_TARGET : 0);
            texture_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            texture_desc.CPUAccessFlags = 0;
            texture_desc.MiscFlags = 0;
            texture_desc.ArraySize = 1;
            texture_desc.MipLevels = 1;
            texture_desc.SampleDesc.Count = msaa_level;
            texture_desc.SampleDesc.Quality = 0;

            ThrowIfFailed(mDevice->CreateTexture2D(&texture_desc, nullptr, tex.texture.ReleaseAndGetAddressOf()));

            if (msaa_level <= 1) {
                ThrowIfFailed(mDevice->CreateShaderResourceView(tex.texture.Get(), nullptr,
                                                                tex.resource_view.ReleaseAndGetAddressOf()));
            }
        } else if (diff || (render_target && tex.texture.Get() == nullptr)) {
            DXGI_SWAP_CHAIN_DESC1 desc1;
            IDXGISwapChain1* swap_chain = mWindowBackend->GetSwapChain();
            ThrowIfFailed(swap_chain->GetDesc1(&desc1));
            if (desc1.Width != width || desc1.Height != height) {
                fb.render_target_view.Reset();
                tex.texture.Reset();
                ThrowIfFailed(swap_chain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, desc1.Flags));
            }
            ThrowIfFailed(
                swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), (LPVOID*)tex.texture.ReleaseAndGetAddressOf()));
        }
        if (render_target) {
            ThrowIfFailed(mDevice->CreateRenderTargetView(tex.texture.Get(), nullptr,
                                                          fb.render_target_view.ReleaseAndGetAddressOf()));
        }

        tex.width = width;
        tex.height = height;
    }

    if (has_depth_buffer &&
        (diff || !fb.has_depth_buffer || (fb.depth_stencil_srv.Get() != nullptr) != can_extract_depth)) {
        fb.depth_stencil_srv.Reset();
        CreateDepthStencilObjects(width, height, msaa_level, fb.depth_stencil_view.ReleaseAndGetAddressOf(),
                                  can_extract_depth ? fb.depth_stencil_srv.GetAddressOf() : nullptr);
    }
    if (!has_depth_buffer) {
        fb.depth_stencil_view.Reset();
        fb.depth_stencil_srv.Reset();
    }

    fb.has_depth_buffer = has_depth_buffer;
    fb.msaa_level = msaa_level;
}

void GfxRenderingAPIDX11::StartDrawToFramebuffer(int fb_id, float noise_scale) {
    FramebufferDX11& fb = mFrameBuffers[fb_id];
    mRenderTargetHeight = mTextures[fb.texture_id].height;

    mContext->OMSetRenderTargets(1, fb.render_target_view.GetAddressOf(),
                                 fb.has_depth_buffer ? fb.depth_stencil_view.Get() : nullptr);

    mCurrentFramebuffer = fb_id;

    if (noise_scale != 0.0f) {
        mPerFrameCbData.noise_scale = 1.0f / noise_scale;
    }

    D3D11_MAPPED_SUBRESOURCE ms;
    ZeroMemory(&ms, sizeof(D3D11_MAPPED_SUBRESOURCE));
    mContext->Map(mPerFrameCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
    memcpy(ms.pData, &mPerFrameCbData, sizeof(PerFrameCB));
    mContext->Unmap(mPerFrameCb.Get(), 0);
}

void GfxRenderingAPIDX11::ClearFramebuffer(bool color, bool depth, float clearAlpha) {
    FramebufferDX11& fb = mFrameBuffers[mCurrentFramebuffer];
    if (color) {
        const float clearColor[] = { 0.0f, 0.0f, 0.0f, clearAlpha };
        mContext->ClearRenderTargetView(fb.render_target_view.Get(), clearColor);
    }
    if (depth && fb.has_depth_buffer) {
        // SOH [Enhancement] Stencil volumes: also clear the stencil plane (the combined D24S8 format always
        // has one). The z-fail masks assume stencil starts at 0 each frame, and the composite only
        // self-zeroes pixels it draws.
        mContext->ClearDepthStencilView(fb.depth_stencil_view.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL,
                                        1.0f, 0);
    }
}

void GfxRenderingAPIDX11::ResolveMSAAColorBuffer(int fb_id_target, int fb_id_source) {
    FramebufferDX11& fb_dst = mFrameBuffers[fb_id_target];
    FramebufferDX11& fb_src = mFrameBuffers[fb_id_source];

    mContext->ResolveSubresource(mTextures[fb_dst.texture_id].texture.Get(), 0,
                                 mTextures[fb_src.texture_id].texture.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM);
}

void* GfxRenderingAPIDX11::GetFramebufferTextureId(int fb_id) {
    return (void*)mTextures[mFrameBuffers[fb_id].texture_id].resource_view.Get();
}

void GfxRenderingAPIDX11::SelectTextureFb(int fbID) {
    int tile = 0;
    SelectTexture(tile, mFrameBuffers[fbID].texture_id);
}

void GfxRenderingAPIDX11::CopyFramebuffer(int fb_dst_id, int fb_src_id, int srcX0, int srcY0, int srcX1, int srcY1,
                                          int dstX0, int dstY0, int dstX1, int dstY1) {
    if (fb_src_id >= (int)mFrameBuffers.size() || fb_dst_id >= (int)mFrameBuffers.size()) {
        return;
    }

    FramebufferDX11& fb_dst = mFrameBuffers[fb_dst_id];
    FramebufferDX11& fb_src = mFrameBuffers[fb_src_id];

    TextureData& td_dst = mTextures[fb_dst.texture_id];
    TextureData& td_src = mTextures[fb_src.texture_id];

    // Textures are the same size so we can do a direct copy or resolve
    if (td_src.height == td_dst.height && td_src.width == td_dst.width) {
        if (fb_src.msaa_level <= 1) {
            mContext->CopyResource(td_dst.texture.Get(), td_src.texture.Get());
        } else {
            mContext->ResolveSubresource(td_dst.texture.Get(), 0, td_src.texture.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM);
        }
        return;
    }

    if (srcY1 > (int)td_src.height || srcX1 > (int)td_src.width || srcX0 < 0 || srcY0 < 0 ||
        dstY1 > (int)td_dst.height || dstX1 > (int)td_dst.width || dstX0 < 0 || dstY0 < 0) {
        // Using a source region larger than the source resource or copy outside of the destination resource is
        // considered undefined behavior and could lead to removal of the rendering mDevice
        return;
    }

    D3D11_BOX region;
    region.left = srcX0;
    region.right = srcX1;
    region.top = srcY0;
    region.bottom = srcY1;
    region.front = 0;
    region.back = 1;

    // We can't region copy a multi-sample texture to a single sample texture
    if (fb_src.msaa_level <= 1) {
        mContext->CopySubresourceRegion(td_dst.texture.Get(), dstX0, dstY0, 0, 0, td_src.texture.Get(), 0, &region);
    } else {
        // Setup a temporary texture
        TextureData td_resolved;
        td_resolved.width = td_src.width;
        td_resolved.height = td_src.height;

        D3D11_TEXTURE2D_DESC texture_desc;
        texture_desc.Width = td_src.width;
        texture_desc.Height = td_src.height;
        texture_desc.Usage = D3D11_USAGE_DEFAULT;
        texture_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        texture_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture_desc.CPUAccessFlags = 0;
        texture_desc.MiscFlags = 0;
        texture_desc.ArraySize = 1;
        texture_desc.MipLevels = 1;
        texture_desc.SampleDesc.Count = 1;
        texture_desc.SampleDesc.Quality = 0;

        ThrowIfFailed(mDevice->CreateTexture2D(&texture_desc, nullptr, td_resolved.texture.GetAddressOf()));

        // Resolve multi-sample to temporary
        mContext->ResolveSubresource(td_resolved.texture.Get(), 0, td_src.texture.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM);
        // Then copy the region to the destination
        mContext->CopySubresourceRegion(td_dst.texture.Get(), dstX0, dstY0, 0, 0, td_resolved.texture.Get(), 0,
                                        &region);
    }
}

void GfxRenderingAPIDX11::ReadFramebufferToCPU(int fb_id, uint32_t width, uint32_t height, uint16_t* rgba16_buf) {
    if (fb_id >= (int)mFrameBuffers.size()) {
        return;
    }

    FramebufferDX11& fb = mFrameBuffers[fb_id];
    TextureData& td = mTextures[fb.texture_id];

    // Query actual texture dimensions — CopyResource requires matching sizes
    D3D11_TEXTURE2D_DESC srcDesc;
    td.texture->GetDesc(&srcDesc);

    // Reuse cached staging texture when dimensions match — avoids per-frame CreateTexture2D
    if (!mReadbackStaging || mReadbackStagingW != srcDesc.Width || mReadbackStagingH != srcDesc.Height) {
        mReadbackStaging.Reset();

        D3D11_TEXTURE2D_DESC texture_desc;
        texture_desc.Width = srcDesc.Width;
        texture_desc.Height = srcDesc.Height;
        texture_desc.Usage = D3D11_USAGE_STAGING;
        texture_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        texture_desc.BindFlags = 0;
        texture_desc.MiscFlags = 0;
        texture_desc.ArraySize = 1;
        texture_desc.MipLevels = 1;
        texture_desc.SampleDesc.Count = 1;
        texture_desc.SampleDesc.Quality = 0;

        ThrowIfFailed(mDevice->CreateTexture2D(&texture_desc, nullptr, mReadbackStaging.GetAddressOf()));
        mReadbackStagingW = srcDesc.Width;
        mReadbackStagingH = srcDesc.Height;
    }

    // Copy the framebuffer texture to the staging texture
    mContext->CopyResource(mReadbackStaging.Get(), td.texture.Get());

    // Map the staging texture to a resource that we can read
    D3D11_MAPPED_SUBRESOURCE resource = {};
    ThrowIfFailed(mContext->Map(mReadbackStaging.Get(), 0, D3D11_MAP_READ, 0, &resource));

    if (!resource.pData) {
        mContext->Unmap(mReadbackStaging.Get(), 0);
        return;
    }

    // Convert RGBA32 → RGBA16 with nearest-neighbor scaling from actual texture
    // dimensions to requested output dimensions, respecting RowPitch for row stride
    for (uint32_t j = 0; j < height; j++) {
        uint32_t srcY = j * srcDesc.Height / height;
        uint8_t* srcRow = (uint8_t*)resource.pData + srcY * resource.RowPitch;
        for (uint32_t i = 0; i < width; i++) {
            uint32_t srcX = i * srcDesc.Width / width;
            uint32_t pixel = ((uint32_t*)srcRow)[srcX];
            uint8_t r = (((pixel & 0xFF) + 4) * 0x1F) / 0xFF;
            uint8_t g = ((((pixel >> 8) & 0xFF) + 4) * 0x1F) / 0xFF;
            uint8_t b = ((((pixel >> 16) & 0xFF) + 4) * 0x1F) / 0xFF;
            uint8_t a = ((pixel >> 24) & 0xFF) ? 1 : 0;

            rgba16_buf[i + (j * width)] = (r << 11) | (g << 6) | (b << 1) | a;
        }
    }

    mContext->Unmap(mReadbackStaging.Get(), 0);
}

void GfxRenderingAPIDX11::SetTextureFilter(FilteringMode mode) {
    mCurrentFilterMode = mode;
    gfx_texture_cache_clear();
}

FilteringMode GfxRenderingAPIDX11::GetTextureFilter() {
    return mCurrentFilterMode;
}

std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff>
GfxRenderingAPIDX11::GetPixelDepth(int fb_id, const std::set<std::pair<float, float>>& coordinates) {
    FramebufferDX11& fb = mFrameBuffers[fb_id];
    TextureData& td = mTextures[fb.texture_id];

    if (coordinates.size() > mCoordBufferSize) {
        mCoordBuffer.Reset();
        mCoordBufferSrv.Reset();
        mDepthValueOutputBuffer.Reset();
        mDepthValueOutputUav.Reset();
        mDepthValueOutputBufferCopy.Reset();

        D3D11_BUFFER_DESC coord_buf_desc;
        coord_buf_desc.Usage = D3D11_USAGE_DYNAMIC;
        coord_buf_desc.ByteWidth = sizeof(Coord) * coordinates.size();
        coord_buf_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        coord_buf_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        coord_buf_desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        coord_buf_desc.StructureByteStride = sizeof(Coord);

        ThrowIfFailed(mDevice->CreateBuffer(&coord_buf_desc, nullptr, mCoordBuffer.GetAddressOf()));

        D3D11_SHADER_RESOURCE_VIEW_DESC coord_buf_srv_desc;
        coord_buf_srv_desc.Format = DXGI_FORMAT_UNKNOWN;
        coord_buf_srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        coord_buf_srv_desc.Buffer.FirstElement = 0;
        coord_buf_srv_desc.Buffer.NumElements = coordinates.size();

        ThrowIfFailed(
            mDevice->CreateShaderResourceView(mCoordBuffer.Get(), &coord_buf_srv_desc, mCoordBufferSrv.GetAddressOf()));

        D3D11_BUFFER_DESC output_buffer_desc;
        output_buffer_desc.Usage = D3D11_USAGE_DEFAULT;
        output_buffer_desc.ByteWidth = sizeof(float) * coordinates.size();
        output_buffer_desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        output_buffer_desc.CPUAccessFlags = 0;
        output_buffer_desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        output_buffer_desc.StructureByteStride = sizeof(float);
        ThrowIfFailed(mDevice->CreateBuffer(&output_buffer_desc, nullptr, mDepthValueOutputBuffer.GetAddressOf()));

        D3D11_UNORDERED_ACCESS_VIEW_DESC output_buffer_uav_desc;
        output_buffer_uav_desc.Format = DXGI_FORMAT_UNKNOWN;
        output_buffer_uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        output_buffer_uav_desc.Buffer.FirstElement = 0;
        output_buffer_uav_desc.Buffer.NumElements = coordinates.size();
        output_buffer_uav_desc.Buffer.Flags = 0;
        ThrowIfFailed(mDevice->CreateUnorderedAccessView(mDepthValueOutputBuffer.Get(), &output_buffer_uav_desc,
                                                         mDepthValueOutputUav.GetAddressOf()));

        output_buffer_desc.Usage = D3D11_USAGE_STAGING;
        output_buffer_desc.BindFlags = 0;
        output_buffer_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ThrowIfFailed(mDevice->CreateBuffer(&output_buffer_desc, nullptr, mDepthValueOutputBufferCopy.GetAddressOf()));

        mCoordBufferSize = coordinates.size();
    }

    D3D11_MAPPED_SUBRESOURCE ms;

    if (fb.msaa_level > 1 && mComputeShaderMsaa.Get() == nullptr) {
        ThrowIfFailed(mDevice->CreateComputeShader(mComputeShaderMsaaBlob->GetBufferPointer(),
                                                   mComputeShaderMsaaBlob->GetBufferSize(), nullptr,
                                                   mComputeShaderMsaa.GetAddressOf()));
    }

    // ImGui overwrites these values, so we cannot set them once at init
    mContext->CSSetShader(fb.msaa_level > 1 ? mComputeShaderMsaa.Get() : mComputeShader.Get(), nullptr, 0);
    mContext->CSSetUnorderedAccessViews(0, 1, mDepthValueOutputUav.GetAddressOf(), nullptr);

    ThrowIfFailed(mContext->Map(mCoordBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms));
    Coord* coord_cb = (Coord*)ms.pData;
    {
        size_t i = 0;
        for (const auto& coord : coordinates) {
            coord_cb[i].x = coord.first;
            // We invert y because the gfx_pc assumes OpenGL coordinates (bottom-left corner is origin), while DX's
            // origin is top-left corner
            coord_cb[i].y = td.height - 1 - coord.second;
            ++i;
        }
    }
    mContext->Unmap(mCoordBuffer.Get(), 0);

    // The depth stencil texture can only have one mapping at a time, so unbind from the OM
    ID3D11RenderTargetView* null_arr1[1] = { nullptr };
    mContext->OMSetRenderTargets(1, null_arr1, nullptr);

    ID3D11ShaderResourceView* srvs[2] = { fb.depth_stencil_srv.Get(), mCoordBufferSrv.Get() };
    mContext->CSSetShaderResources(0, 2, srvs);

    mContext->Dispatch(coordinates.size(), 1, 1);

    mContext->CopyResource(mDepthValueOutputBufferCopy.Get(), mDepthValueOutputBuffer.Get());
    ThrowIfFailed(mContext->Map(mDepthValueOutputBufferCopy.Get(), 0, D3D11_MAP_READ, 0, &ms));
    std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff> res;
    {
        size_t i = 0;
        for (const auto& coord : coordinates) {
            res.emplace(coord, ((float*)ms.pData)[i++] * 65532.0f);
        }
    }
    mContext->Unmap(mDepthValueOutputBufferCopy.Get(), 0);

    ID3D11ShaderResourceView* null_arr[2] = { nullptr, nullptr };
    mContext->CSSetShaderResources(0, 2, null_arr);

    return res;
}

ImTextureID GfxRenderingAPIDX11::GetTextureById(int id) {
    return mTextures[id].resource_view.Get();
}

void GfxRenderingAPIDX11::SetSrgbMode() {
    mSrgbMode = true;
}

#define RAND_NOISE "((random(float3(floor(screenSpace.xy * noise_scale), noise_frame)) + 1.0) / 2.0)"

static const char* prism_shader_item_to_str(uint32_t item, bool with_alpha, bool only_alpha, bool inputs_have_alpha,
                                            bool first_cycle, bool hint_single_element) {
    if (!only_alpha) {
        switch (item) {
            default:
            case SHADER_0:
                return with_alpha ? "float4(0.0, 0.0, 0.0, 0.0)" : "float3(0.0, 0.0, 0.0)";
            case SHADER_1:
                return with_alpha ? "float4(1.0, 1.0, 1.0, 1.0)" : "float3(1.0, 1.0, 1.0)";
            case SHADER_INPUT_1:
                return with_alpha || !inputs_have_alpha ? "input.input1" : "input.input1.rgb";
            case SHADER_INPUT_2:
                return with_alpha || !inputs_have_alpha ? "input.input2" : "input.input2.rgb";
            case SHADER_INPUT_3:
                return with_alpha || !inputs_have_alpha ? "input.input3" : "input.input3.rgb";
            case SHADER_INPUT_4:
                return with_alpha || !inputs_have_alpha ? "input.input4" : "input.input4.rgb";
            case SHADER_TEXEL0:
                return first_cycle ? (with_alpha ? "texVal0" : "texVal0.rgb")
                                   : (with_alpha ? "texVal1" : "texVal1.rgb");
            case SHADER_TEXEL0A:
                return first_cycle
                           ? (hint_single_element ? "texVal0.a"
                                                  : (with_alpha ? "float4(texVal0.a, texVal0.a, texVal0.a, texVal0.a)"
                                                                : "float3(texVal0.a, texVal0.a, texVal0.a)"))
                           : (hint_single_element ? "texVal1.a"
                                                  : (with_alpha ? "float4(texVal1.a, texVal1.a, texVal1.a, texVal1.a)"
                                                                : "float3(texVal1.a, texVal1.a, texVal1.a)"));
            case SHADER_TEXEL1A:
                return first_cycle
                           ? (hint_single_element ? "texVal1.a"
                                                  : (with_alpha ? "float4(texVal1.a, texVal1.a, texVal1.a, texVal1.a)"
                                                                : "float3(texVal1.a, texVal1.a, texVal1.a)"))
                           : (hint_single_element ? "texVal0.a"
                                                  : (with_alpha ? "float4(texVal0.a, texVal0.a, texVal0.a, texVal0.a)"
                                                                : "float3(texVal0.a, texVal0.a, texVal0.a)"));
            case SHADER_TEXEL1:
                return first_cycle ? (with_alpha ? "texVal1" : "texVal1.rgb")
                                   : (with_alpha ? "texVal0" : "texVal0.rgb");
            case SHADER_COMBINED:
                return with_alpha ? "texel" : "texel.rgb";
            case SHADER_NOISE:
                return with_alpha ? "float4(" RAND_NOISE ", " RAND_NOISE ", " RAND_NOISE ", " RAND_NOISE ")"
                                  : "float3(" RAND_NOISE ", " RAND_NOISE ", " RAND_NOISE ")";
        }
    } else {
        switch (item) {
            default:
            case SHADER_0:
                return "0.0";
            case SHADER_1:
                return "1.0";
            case SHADER_INPUT_1:
                return "input.input1.a";
            case SHADER_INPUT_2:
                return "input.input2.a";
            case SHADER_INPUT_3:
                return "input.input3.a";
            case SHADER_INPUT_4:
                return "input.input4.a";
            case SHADER_TEXEL0:
                return first_cycle ? "texVal0.a" : "texVal1.a";
            case SHADER_TEXEL0A:
                return first_cycle ? "texVal0.a" : "texVal1.a";
            case SHADER_TEXEL1A:
                return first_cycle ? "texVal1.a" : "texVal0.a";
            case SHADER_TEXEL1:
                return first_cycle ? "texVal1.a" : "texVal0.a";
            case SHADER_COMBINED:
                return "texel.a";
            case SHADER_NOISE:
                return RAND_NOISE;
        }
    }
}

bool prism_get_bool(prism::ContextTypes* value) {
    if (std::holds_alternative<int>(*value)) {
        return std::get<int>(*value) == 1;
    }
    return false;
}

#undef RAND_NOISE

prism::ContextTypes* prism_append_formula(prism::ContextTypes* _, prism::ContextTypes* a_arg,
                                          prism::ContextTypes* a_single, prism::ContextTypes* a_mult,
                                          prism::ContextTypes* a_mix, prism::ContextTypes* a_with_alpha,
                                          prism::ContextTypes* a_only_alpha, prism::ContextTypes* a_alpha,
                                          prism::ContextTypes* a_first_cycle) {
    auto c = std::get<prism::MTDArray<int>>(*a_arg);
    bool do_single = prism_get_bool(a_single);
    bool do_multiply = prism_get_bool(a_mult);
    bool do_mix = prism_get_bool(a_mix);
    bool with_alpha = prism_get_bool(a_with_alpha);
    bool only_alpha = prism_get_bool(a_only_alpha);
    bool opt_alpha = prism_get_bool(a_alpha);
    bool first_cycle = prism_get_bool(a_first_cycle);
    std::string out = "";
    if (do_single) {
        out += prism_shader_item_to_str(c.at(only_alpha, 3), with_alpha, only_alpha, opt_alpha, first_cycle, false);
    } else if (do_multiply) {
        out += prism_shader_item_to_str(c.at(only_alpha, 0), with_alpha, only_alpha, opt_alpha, first_cycle, false);
        out += " * ";
        out += prism_shader_item_to_str(c.at(only_alpha, 2), with_alpha, only_alpha, opt_alpha, first_cycle, true);
    } else if (do_mix) {
        out += "lerp(";
        out += prism_shader_item_to_str(c.at(only_alpha, 1), with_alpha, only_alpha, opt_alpha, first_cycle, false);
        out += ", ";
        out += prism_shader_item_to_str(c.at(only_alpha, 0), with_alpha, only_alpha, opt_alpha, first_cycle, false);
        out += ", ";
        out += prism_shader_item_to_str(c.at(only_alpha, 2), with_alpha, only_alpha, opt_alpha, first_cycle, true);
        out += ")";
    } else {
        out += "(";
        out += prism_shader_item_to_str(c.at(only_alpha, 0), with_alpha, only_alpha, opt_alpha, first_cycle, false);
        out += " - ";
        out += prism_shader_item_to_str(c.at(only_alpha, 1), with_alpha, only_alpha, opt_alpha, first_cycle, false);
        out += ") * ";
        out += prism_shader_item_to_str(c.at(only_alpha, 2), with_alpha, only_alpha, opt_alpha, first_cycle, true);
        out += " + ";
        out += prism_shader_item_to_str(c.at(only_alpha, 3), with_alpha, only_alpha, opt_alpha, first_cycle, false);
    }
    return new prism::ContextTypes{ out };
}

static size_t raw_numFloats = 0;

prism::ContextTypes* update_raw_floats(prism::ContextTypes* _, prism::ContextTypes* num) {
    raw_numFloats += std::get<int>(*num);
    return nullptr;
}

std::optional<std::string> dx_include_fs(const std::string& path) {
    auto init = std::make_shared<Ship::ResourceInitData>();
    init->Type = (uint32_t)Ship::ResourceType::Shader;
    init->ByteOrder = Ship::Endianness::Native;
    init->Format = RESOURCE_FORMAT_BINARY;
    auto res = static_pointer_cast<Ship::Shader>(
        Ship::Context::GetRawInstance()->GetResourceManager()->LoadResource(path, true, init));
    if (res == nullptr) {
        return std::nullopt;
    }

    auto inc = static_cast<std::string*>(res->GetRawPointer());
    return *inc;
}

std::string gfx_direct3d_common_build_shader(size_t& numFloats, const CCFeatures& cc_features,
                                             bool include_root_signature, bool three_point_filtering, bool use_srgb) {
    raw_numFloats = 4;

    prism::Processor processor;
    prism::ContextItems mContext = {
        { "SHADER_0", SHADER_0 },
        { "SHADER_INPUT_1", SHADER_INPUT_1 },
        { "SHADER_INPUT_2", SHADER_INPUT_2 },
        { "SHADER_INPUT_3", SHADER_INPUT_3 },
        { "SHADER_INPUT_4", SHADER_INPUT_4 },
        { "SHADER_INPUT_5", SHADER_INPUT_5 },
        { "SHADER_INPUT_6", SHADER_INPUT_6 },
        { "SHADER_INPUT_7", SHADER_INPUT_7 },
        { "SHADER_TEXEL0", SHADER_TEXEL0 },
        { "SHADER_TEXEL0A", SHADER_TEXEL0A },
        { "SHADER_TEXEL1", SHADER_TEXEL1 },
        { "SHADER_TEXEL1A", SHADER_TEXEL1A },
        { "SHADER_1", SHADER_1 },
        { "SHADER_COMBINED", SHADER_COMBINED },
        { "SHADER_NOISE", SHADER_NOISE },
        { "o_c", M_ARRAY(cc_features.c, int, 2, 2, 4) },
        { "o_alpha", cc_features.opt_alpha },
        { "o_fog", cc_features.opt_fog },
        { "o_texture_edge", cc_features.opt_texture_edge },
        { "o_noise", cc_features.opt_noise },
        { "o_2cyc", cc_features.opt_2cyc },
        { "o_alpha_threshold", cc_features.opt_alpha_threshold },
        { "o_invisible", cc_features.opt_invisible },
        { "o_grayscale", cc_features.opt_grayscale },
        { "o_prim_depth", cc_features.opt_prim_depth },
        { "o_toon", cc_features.opt_toon },
        { "o_medallion", UsesMedallionField(cc_features) },
        { "o_model_opacity", cc_features.opt_model_opacity },
        { "o_shadow_eye", cc_features.opt_shadow_eye },
        { "o_shadow_iris_alpha", cc_features.opt_shadow_iris_alpha },
        { "o_shadow_eye_aperture", cc_features.opt_shadow_eye_aperture },
        { "o_shadow_surface", cc_features.opt_shadow_surface },
        { "o_shadow_hair", cc_features.opt_shadow_hair },
        { "o_shadow_hair_mask", cc_features.opt_shadow_hair_mask },
        { "o_shadow_eye_cutout", cc_features.opt_shadow_eye_cutout },
        { "o_hydromancer", cc_features.opt_hydromancer },
        { "o_hydromancer_eye", cc_features.opt_hydromancer_eye },
        { "o_luminary", cc_features.opt_luminary },
        { "o_luminary_eye", cc_features.opt_luminary_eye },
        { "o_soulweaver", cc_features.opt_soulweaver },
        { "o_soulweaver_echo", cc_features.opt_soulweaver_echo },
        { "o_soulweaver_eye", cc_features.opt_soulweaver_eye },
        { "o_zephyr", cc_features.opt_zephyr },
        { "o_zephyr_eye", cc_features.opt_zephyr_eye },
        { "o_nightstalker", cc_features.opt_nightstalker },
        { "o_nightstalker_eye", cc_features.opt_nightstalker_eye },
        { "o_nightstalker_hair", cc_features.opt_nightstalker_hair },
        { "o_nightstalker_hair_mask", cc_features.opt_nightstalker_hair_mask },
        { "o_nightstalker_veil", cc_features.opt_nightstalker_veil },
        { "o_nightstalker_blink", cc_features.opt_nightstalker_blink },
        { "o_pyreborn", cc_features.opt_pyreborn },
        { "o_pyreborn_eye", cc_features.opt_pyreborn_eye },
        { "o_pyreborn_hair", cc_features.opt_pyreborn_hair },
        { "o_pyreborn_hair_mask", cc_features.opt_pyreborn_hair_mask },
        { "o_spiritual_caustic", cc_features.opt_spiritual_caustic },
        { "o_textures", M_ARRAY(cc_features.usedTextures, bool, 2) },
        { "o_masks", M_ARRAY(cc_features.used_masks, bool, 2) },
        { "o_blend", M_ARRAY(cc_features.used_blend, bool, 2) },
        { "o_clamp", M_ARRAY(cc_features.clamp, bool, 2, 2) },
        { "o_inputs", cc_features.numInputs },
        { "o_do_mix", M_ARRAY(cc_features.do_mix, bool, 2, 2) },
        { "o_do_single", M_ARRAY(cc_features.do_single, bool, 2, 2) },
        { "o_do_multiply", M_ARRAY(cc_features.do_multiply, bool, 2, 2) },
        { "o_color_alpha_same", M_ARRAY(cc_features.color_alpha_same, bool, 2) },
        { "o_root_signature", include_root_signature },
        { "o_three_point_filtering", three_point_filtering },
        { "srgb_mode", use_srgb },
        { "append_formula", (InvokeFunc)prism_append_formula },
        { "update_floats", (InvokeFunc)update_raw_floats },
    };
    processor.populate(mContext);
    auto init = std::make_shared<Ship::ResourceInitData>();
    init->Type = (uint32_t)Ship::ResourceType::Shader;
    init->ByteOrder = Ship::Endianness::Native;
    init->Format = RESOURCE_FORMAT_BINARY;
    const char* shaderName = Fast::gfx_get_shader(cc_features.shader_id);
    std::string path = "shaders/directx/default.shader.hlsl";

    if (nullptr != shaderName) {
        path = std::string(shaderName) + ".hlsl";
    }

    auto res = static_pointer_cast<Ship::Shader>(
        Ship::Context::GetRawInstance()->GetResourceManager()->LoadResource(path, true, init));

    if (res == nullptr) {
        SPDLOG_ERROR("Failed to load default directx shader, missing f3d.o2r?");
        abort();
    }

    auto shader = static_cast<std::string*>(res->GetRawPointer());
    processor.load(*shader);
    processor.bind_include_loader(dx_include_fs);
    auto result = processor.process();
    numFloats = raw_numFloats;
    // SPDLOG_INFO("=========== DX11 SHADER ============");
    // SPDLOG_INFO(result);
    // SPDLOG_INFO("====================================");
    return result;
}
} // namespace Fast
#endif
