#pragma once

// Actual headless D3D11 WARP rasterization, not a shader compiler proxy.
// Match production DrawFieldWater resources, input layout, native depth
// clamp, read-only depth view/SRV, LEQUAL and snapshot copy. No game assets.
#include <d3d11.h>
#include <wrl/client.h>
#include <cstring>
#include <cstdlib>
#include <string>
// Exercise the original 1080p foreground strip on every native Windows preflight.
#ifndef COMBOSHIP_RECEIVER_HD
#define COMBOSHIP_RECEIVER_HD
#endif
#include "third_person_receiver_fixture.h"
#include "fast/backends/FieldWaterReplayDX11.h"
#include "fast/FieldSky.h"

namespace FieldWaterWarp {
using Fast::FieldWater::Upload;
using Fast::FieldWater::Vertex;
using Microsoft::WRL::ComPtr;
using ThirdPersonReceiver::Height;
using ThirdPersonReceiver::Width;
using Compiler = decltype(&D3DCompile);

inline void Check(HRESULT hr, const char* operation) {
    if (FAILED(hr)) {
        std::fprintf(stderr, "FAIL WARP %s: HRESULT 0x%08lx\n", operation, static_cast<unsigned long>(hr));
        throw std::runtime_error(operation);
    }
}

inline bool RunAtTarget(Compiler compile, int targetWidth, int targetHeight, int viewX, int viewTop,
                        const char* label) {
    using namespace ThirdPersonReceiver;
    // Dynamic loading keeps the same cl command as the existing compiler test.
    struct Module {
        HMODULE handle = LoadLibraryW(L"d3d11.dll");
        ~Module() {
            if (handle)
                FreeLibrary(handle);
        }
    } module;
    if (!module.handle)
        throw std::runtime_error("d3d11.dll missing");
    auto create = reinterpret_cast<decltype(&D3D11CreateDevice)>(GetProcAddress(module.handle, "D3D11CreateDevice"));
    if (!create)
        throw std::runtime_error("D3D11CreateDevice missing");

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    D3D_FEATURE_LEVEL level;
    Check(create(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(),
                 &level, ctx.GetAddressOf()),
          "D3D11CreateDevice(WARP)");
    std::printf("WARP device created: feature level 0x%x, single sample; %s: target %dx%d, viewport %d,%d %dx%d\n",
                unsigned(level), label, targetWidth, targetHeight, viewX, viewTop, Width, Height);

    auto shader = [&](const std::string& source, const char* entry, const char* target) {
        ComPtr<ID3DBlob> blob, error;
        HRESULT hr = compile(source.data(), source.size(), "third-person-receiver.hlsl", nullptr, nullptr, entry,
                             target, D3DCOMPILE_OPTIMIZATION_LEVEL2, 0, blob.GetAddressOf(), error.GetAddressOf());
        if (FAILED(hr) && error)
            std::fprintf(stderr, "%s\n", static_cast<const char*>(error->GetBufferPointer()));
        Check(hr, entry);
        return blob;
    };
    std::string source = Fast::FieldWater::Source(true, false, false);
    auto vbCode = shader(source, "WaterVS", "vs_4_0");
    auto psCode = shader(source, "WaterPS", "ps_4_0");
    // Same production vertex shader for the native opaque and receiver
    // draws. Simple colors permit exact receiver/marker identification.
    auto nativeCode = shader(R"hlsl(
struct Input {float4 pos : SV_POSITION; float3 world : TEXCOORD0; nointerpolation float kind : TEXCOORD1;};
float4 NativePS(Input i) : SV_TARGET {
    if(i.kind > 19.) return float4(.90,.18,.14,1.);
    return float4(.51,.48,.39,1.);
}
)hlsl",
                             "NativePS", "ps_4_0");
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps, nativePS;
    Check(device->CreateVertexShader(vbCode->GetBufferPointer(), vbCode->GetBufferSize(), nullptr, vs.GetAddressOf()),
          "vertex shader");
    Check(device->CreatePixelShader(psCode->GetBufferPointer(), psCode->GetBufferSize(), nullptr, ps.GetAddressOf()),
          "receiver shader");
    Check(device->CreatePixelShader(nativeCode->GetBufferPointer(), nativeCode->GetBufferSize(), nullptr,
                                    nativePS.GetAddressOf()),
          "native shader");
    D3D11_INPUT_ELEMENT_DESC attrs[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    ComPtr<ID3D11InputLayout> layout;
    Check(
        device->CreateInputLayout(attrs, 3, vbCode->GetBufferPointer(), vbCode->GetBufferSize(), layout.GetAddressOf()),
        "input layout");

    ComPtr<ID3D11Buffer> vb, cb;
    D3D11_BUFFER_DESC bd{};
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.ByteWidth = sizeof(Vertex) * 3 * Fast::FieldWater::InitialWetTriangles;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    Check(device->CreateBuffer(&bd, nullptr, vb.GetAddressOf()), "vertex buffer");
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.ByteWidth = sizeof(Upload);
    Check(device->CreateBuffer(&bd, nullptr, cb.GetAddressOf()), "constant buffer");
    auto upload = [&](ID3D11Buffer* dst, const void* data, size_t bytes) {
        D3D11_MAPPED_SUBRESOURCE m{};
        Check(ctx->Map(dst, 0, D3D11_MAP_WRITE_DISCARD, 0, &m), "upload buffer");
        std::memcpy(m.pData, data, bytes);
        ctx->Unmap(dst, 0);
    };

    ComPtr<ID3D11Texture2D> color, scene, original, depth, colorCPU, depthCPU, wave;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv, readDSV;
    ComPtr<ID3D11ShaderResourceView> sceneSRV, depthSRV, waveSRV;
    D3D11_TEXTURE2D_DESC td{};
    td.Width = targetWidth;
    td.Height = targetHeight;
    td.MipLevels = td.ArraySize = 1;
    td.SampleDesc.Count = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    Check(device->CreateTexture2D(&td, nullptr, color.GetAddressOf()), "color target");
    Check(device->CreateRenderTargetView(color.Get(), nullptr, rtv.GetAddressOf()), "RTV");
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    Check(device->CreateTexture2D(&td, nullptr, scene.GetAddressOf()), "scene snapshot");
    Check(device->CreateShaderResourceView(scene.Get(), nullptr, sceneSRV.GetAddressOf()), "scene SRV");
    td.BindFlags = 0;
    Check(device->CreateTexture2D(&td, nullptr, original.GetAddressOf()), "native color backup");
    td.Usage = D3D11_USAGE_STAGING;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    Check(device->CreateTexture2D(&td, nullptr, colorCPU.GetAddressOf()), "color staging");
    // Same typeless resource and views as production shared D3D11 depth.
    td.Format = DXGI_FORMAT_R24G8_TYPELESS;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.CPUAccessFlags = 0;
    td.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    Check(device->CreateTexture2D(&td, nullptr, depth.GetAddressOf()), "native depth");
    D3D11_DEPTH_STENCIL_VIEW_DESC dd{};
    dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    Check(device->CreateDepthStencilView(depth.Get(), &dd, dsv.GetAddressOf()), "native DSV");
    dd.Flags = D3D11_DSV_READ_ONLY_DEPTH;
    Check(device->CreateDepthStencilView(depth.Get(), &dd, readDSV.GetAddressOf()), "read-only DSV");
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sd.Texture2D.MipLevels = 1;
    Check(device->CreateShaderResourceView(depth.Get(), &sd, depthSRV.GetAddressOf()), "depth SRV");
    td.Usage = D3D11_USAGE_STAGING;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    td.BindFlags = 0;
    Check(device->CreateTexture2D(&td, nullptr, depthCPU.GetAddressOf()), "depth staging");

    td = {};
    td.Width = td.Height = Fast::FieldWater::Tile;
    td.ArraySize = td.SampleDesc.Count = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    Check(device->CreateTexture2D(&td, nullptr, wave.GetAddressOf()), "wave tile");
    Check(device->CreateShaderResourceView(wave.Get(), nullptr, waveSRV.GetAddressOf()), "wave SRV");
    auto waves = Fast::FieldWater::Waves();
    ctx->UpdateSubresource(wave.Get(), 0, nullptr, waves.data(), 4 * Fast::FieldWater::Tile, 0);
    ctx->GenerateMips(waveSRV.Get());

    // Match the GL layered-ice fixture without requiring a game archive.
    ComPtr<ID3D11Texture2D> iceTile;
    ComPtr<ID3D11ShaderResourceView> iceSRV;
    td.Width = td.Height = 32;
    td.Format = DXGI_FORMAT_R8G8_UNORM;
    Check(device->CreateTexture2D(&td, nullptr, iceTile.GetAddressOf()), "ice layer tile");
    Check(device->CreateShaderResourceView(iceTile.Get(), nullptr, iceSRV.GetAddressOf()), "ice layer SRV");
    std::vector<unsigned char> layers;
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            layers.push_back(x < 16 ? 102 : 122);
            layers.push_back(y < 16 ? 101 : 123);
        }
    }
    ctx->UpdateSubresource(iceTile.Get(), 0, nullptr, layers.data(), 64, 0);
    ctx->GenerateMips(iceSRV.Get());

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    sampler.MaxAnisotropy = 1;
    ComPtr<ID3D11SamplerState> clamp, wrap;
    Check(device->CreateSamplerState(&sampler, clamp.GetAddressOf()), "clamp sampler");
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    Check(device->CreateSamplerState(&sampler, wrap.GetAddressOf()), "wrap sampler");
    D3D11_RASTERIZER_DESC rs{};
    rs.FillMode = D3D11_FILL_SOLID;
    rs.CullMode = D3D11_CULL_NONE;
    rs.ScissorEnable = TRUE;
    rs.DepthClipEnable = FALSE; // actual native/receiver state
    ComPtr<ID3D11RasterizerState> raster;
    Check(device->CreateRasterizerState(&rs, raster.GetAddressOf()), "rasterizer");
    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    ComPtr<ID3D11DepthStencilState> depthWrite, depthRead;
    Check(device->CreateDepthStencilState(&ds, depthWrite.GetAddressOf()), "native depth state");
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    Check(device->CreateDepthStencilState(&ds, depthRead.GetAddressOf()), "receiver depth state");

    D3D11_VIEWPORT viewport{ float(viewX), float(viewTop), float(Width), float(Height), 0, 1 };
    D3D11_RECT scissor{ viewX, viewTop, viewX + Width, viewTop + Height };
    ctx->RSSetViewports(1, &viewport);
    ctx->RSSetScissorRects(1, &scissor);
    ctx->RSSetState(raster.Get());
    ctx->IASetInputLayout(layout.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT stride = sizeof(Vertex), offset = 0;
    ctx->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
    ctx->VSSetShader(vs.Get(), nullptr, 0);
    ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    ctx->PSSetConstantBuffers(0, 1, cb.GetAddressOf());
    ID3D11SamplerState* samplers[] = { clamp.Get(), wrap.Get() };
    ctx->PSSetSamplers(0, 2, samplers);

    auto draw = [&](const std::vector<Vertex>& verts) {
        if (verts.empty())
            return;
        if (!Fast::FieldWater::EnsureReceiverBuffer(device.Get(), vb, verts.size()))
            throw std::runtime_error("fixture vertex buffer growth");
        ctx->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
        upload(vb.Get(), verts.data(), verts.size() * sizeof(Vertex));
        ctx->Draw(UINT(verts.size()), 0);
    };
    auto unbind = [&] {
        ID3D11ShaderResourceView* empty[4]{};
        ctx->PSSetShaderResources(0, 4, empty);
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
    };
    auto read = [&](ID3D11Texture2D* src, ID3D11Texture2D* staging, std::vector<unsigned char>& bytes) {
        ctx->CopyResource(staging, src);
        D3D11_MAPPED_SUBRESOURCE m{};
        Check(ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m), "readback");
        for (int y = 0; y < Height; ++y)
            std::memcpy(bytes.data() + y * Width * 4,
                        static_cast<const unsigned char*>(m.pData) + size_t(y + viewTop) * m.RowPitch + viewX * 4,
                        Width * 4);
        ctx->Unmap(staging, 0);
    };
    std::vector<unsigned char> before(Width * Height * 4), after(before.size()), depthBefore(before.size()),
        depthAfter(before.size());
    bool ok = true;
    for (const Pose& pose : Poses)
        for (float material : { 2.f, 4.f, 6.f, 10.f, 11.f }) {
            const bool architecture = material >= 10.f;
            if (architecture && pose.name != Poses[0].name)
                continue;
            auto fixture = Build(pose, material, true);
            // Fast3D viewport is bottom-left; D3D11 uses native top-left
            // coordinates.
            fixture.receiver.params.viewport[0] = float(viewX);
            fixture.receiver.params.viewport[1] = float(targetHeight - viewTop - Height);
            // Native ground is rendered under the full scene scissor. In the
            // deferred modes simulate a later actor narrowing it by 29%.
            const bool deferred = material != 4.f;
            auto& batch = fixture.receiver;
            const bool layered = material == 4.f || material == 6.f;
            if (layered) {
                batch.params.wetness[2] = 2.f;
                batch.params.eyeTime[3] = 0.f;
            }
            const Fast::FieldWater::ReceiverScissor full{ viewX, targetHeight - viewTop - Height, Width, Height };
            if (deferred) {
                // On the first pose, pad the captured geometry past 8192 with
                // offscreen triangles. All visible receivers are at the END,
                // exercising the real dynamic GPU buffer and range start.
                if (!architecture && pose.name == Poses[0].name) {
                    const size_t padding = 3 * (Fast::FieldWater::InitialWetTriangles + 1);
                    Vertex outside{ { 3.f, 3.f, .5f, 1.f }, { 0.f, 0.f, 0.f }, material };
                    auto actual = std::move(batch.vertices);
                    batch.vertices.assign(padding, outside);
                    batch.RecordReceiverScissor(0,
                                                Fast::FieldWater::ReceiverScissor{ viewX, full.y, Width / 2, Height });
                    batch.vertices.insert(batch.vertices.end(), actual.begin(), actual.end());
                    batch.RecordReceiverScissor(padding, full);
                } else {
                    batch.RecordReceiverScissor(0, full);
                }
            }
            const D3D11_RECT stale{ viewX, viewTop, viewX + Width, viewTop + Height - 52 * (Height / 180) };
            ctx->RSSetScissorRects(1, &scissor);
            unbind();
            ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), dsv.Get());
            const float clear[]{ .12f, .14f, .15f, 1.f };
            ctx->ClearRenderTargetView(rtv.Get(), clear);
            ctx->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.f, 0);
            ctx->PSSetShader(nativePS.Get(), nullptr, 0);
            ctx->OMSetDepthStencilState(depthWrite.Get(), 0);
            draw(fixture.substrate);
            ctx->OMSetDepthStencilState(material == 4.f ? depthRead.Get() : depthWrite.Get(), 0);
            draw(fixture.ground);
            ctx->OMSetDepthStencilState(depthWrite.Get(), 0);
            draw(fixture.player);
            unbind();
            read(color.Get(), colorCPU.Get(), before);
            read(depth.Get(), depthCPU.Get(), depthBefore);
            ctx->CopyResource(original.Get(), color.Get());

            auto replay = [&](std::vector<unsigned char>& pixels) {
                unbind();
                ctx->CopyResource(color.Get(), original.Get());
                const auto box =
                    Fast::FieldWater::LocalSnapshotBounds(fixture.receiver, targetWidth, targetHeight, true);
                if (box.Full(targetWidth, targetHeight))
                    ctx->CopyResource(scene.Get(), color.Get());
                else {
                    D3D11_BOX rect{ UINT(box.x0), UINT(box.y0), 0, UINT(box.x1), UINT(box.y1), 1 };
                    ctx->CopySubresourceRegion(scene.Get(), 0, rect.left, rect.top, 0, color.Get(), 0, &rect);
                }
                Upload constants{ fixture.receiver.params, fixture.receiver.shelter };
                constants.params.Target(float(targetWidth), float(targetHeight), true);
                upload(cb.Get(), &constants, sizeof(constants));
                ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), readDSV.Get());
                ctx->OMSetDepthStencilState(depthRead.Get(), 0);
                ctx->PSSetShader(ps.Get(), nullptr, 0);
                ID3D11ShaderResourceView* views[] = { sceneSRV.Get(), depthSRV.Get(), waveSRV.Get(), iceSRV.Get() };
                ctx->PSSetShaderResources(0, 4, views);
                const auto& active = deferred ? stale : scissor;
                ctx->RSSetScissorRects(1, &active);
                if (!Fast::FieldWater::EnsureReceiverBuffer(device.Get(), vb, batch.vertices.size()))
                    throw std::runtime_error("receiver buffer growth");
                ctx->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
                upload(vb.Get(), batch.vertices.data(), batch.vertices.size() * sizeof(Vertex));
                Fast::FieldWater::DrawReceiverRanges(ctx.Get(), batch, targetHeight);
                D3D11_RECT restored{};
                UINT count = 1;
                ctx->RSGetScissorRects(&count, &restored);
                if (count != 1 || std::memcmp(&active, &restored, sizeof(restored)) != 0)
                    throw std::runtime_error("receiver leaked scissor state");
                unbind();
                read(color.Get(), colorCPU.Get(), pixels);
                read(depth.Get(), depthCPU.Get(), depthAfter);
                if (depthAfter != depthBefore)
                    throw std::runtime_error("receiver changed native depth/stencil");
            };
            replay(after);
            if (layered && pose.name == Poses[0].name) {
                std::vector<unsigned char> moved(after.size()), loop(after.size());
                batch.params.eyeTime[3] = 1.6f;
                replay(moved);
                batch.params.eyeTime[3] = 6.4f;
                replay(loop);
                if (moved == after || loop != after)
                    throw std::runtime_error("ice layer motion or 128-frame return failed");
                batch.params.eyeTime[3] = 0.f;
            }
            if (deferred && !architecture && pose.name == Poses[0].name) {
                D3D11_BUFFER_DESC grown{};
                vb->GetDesc(&grown);
                if (batch.vertices.size() <= Fast::FieldWater::InitialWetTriangles * 3 ||
                    grown.ByteWidth < batch.vertices.size() * sizeof(Vertex))
                    throw std::runtime_error("dense receiver fixture did not actually grow");
                std::printf("PASS %s mat %.0f: %zu receiver triangles, %u-byte GPU "
                            "buffer, captured scissor restored; "
                            "later caller rectangle unchanged\n",
                            label, material, batch.vertices.size() / 3, grown.ByteWidth);
                // Prove the stale rectangle really creates the original
                // horizontal banner by temporarily bypassing the range helper.
                auto ranges = std::move(batch.receiverRanges);
                batch.receiverRanges.clear();
                std::vector<unsigned char> clipped(after.size());
                replay(clipped);
                batch.receiverRanges = std::move(ranges);
                if (Validate(label, pose, material, true, before, clipped, false))
                    throw std::runtime_error("stale scissor negative control did not clip receiver");
                std::printf("PASS %s mat %.0f: deliberate stale scissor clips the "
                            "foreground; restored capture eliminates it\n",
                            label, material);
            }
            if (architecture) {
                std::vector<unsigned char> still(before.size()), dry(before.size()), contact(before.size());
                fixture.receiver.params.lightColor[0][3] = 32770.f * 16.f + 4.f;
                replay(contact);
                fixture.receiver.params.wetness[1] = 0.f;
                fixture.receiver.params.eyeTime[3] = 1.1f;
                fixture.receiver.params.lightColor[0][3] = 32770.f * 16.f + 4.f;
                replay(still);
                fixture.receiver.params.wetness[0] = 0.f;
                replay(dry);
                ok &= ValidateArchitecture(label, material, before, after, still, dry, contact);
            } else {
                ok &= Validate(label, pose, material, true, before, after);
            }
            if (material == 2.f) {
                std::vector<unsigned char> still(before.size()), sky(before.size());
                fixture.receiver.params.wetness[1] = 0.f;
                replay(still);
                fixture.receiver.params.wetness[1] = .8f;
                fixture.receiver.params.fog[0] = .86f;
                fixture.receiver.params.fog[1] = .66f;
                fixture.receiver.params.fog[2] = .22f;
                replay(sky);
                ok &= ValidateOptics(label, pose, true, before, after, still, sky);
                if (pose.name == Poses[0].name)
                    ok &= RejectInjectedBanner(label, pose, true, before, after, still, sky);
            }
            if (const char* out = std::getenv("COMBOSHIP_RECEIVER_PREVIEW_DIR")) {
                std::string stem = std::string(out) + "/warp-" + std::string(label) + "-" + pose.name + "-" +
                                   std::to_string(int(material));
                SavePpm((stem + "-native.ppm").c_str(), before, true);
                SavePpm((stem + "-material.ppm").c_str(), after, true);
            }
        }
    // Real fog HLSL, hardware depth and a hostile inherited viewport/scissor.
    // Run at full and offset 1080p: the near bank must reach the bottom row
    // without modifying native depth or leaking rasterizer state.
    {
        using namespace Fast::FieldWater;
        auto code = shader(Source(true, false, true), "WaterPS", "ps_4_0");
        ComPtr<ID3D11PixelShader> fogPS;
        Check(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                        fogPS.GetAddressOf()), "fog pixel shader");
        Batch fog;
        fog.fogGrid.assign(FogTile * FogTile, {0.f, 0.f, 1.f, 0.f});
        fog.vertices = {{{-1,-1,0,1},{0,0,0},0},{{3,-1,0,1},{0,0,0},0},{{-1,3,0,1},{0,0,0},0}};
        auto& u=fog.params;
        u.eyeTime[2]=1.f;
        u.rightX[0]=1.f; u.rightX[3]=1.65f*Height/Width;
        u.upY[2]=1.f; u.upY[3]=1.65f;
        u.forwardLight[1]=u.forwardLight[3]=1.f;
        u.depthMode[0]=1.002f; u.depthMode[1]=-.2002f;
        u.viewport[0]=float(viewX); u.viewport[1]=float(targetHeight-viewTop-Height);
        u.viewport[2]=float(Width); u.viewport[3]=float(Height);
        u.fog[0]=.29f; u.fog[1]=.31f; u.fog[2]=.43f; u.fog[3]=3.f;
        u.wetness[0]=1.f; u.wetness[2]=u.wetness[3]=-32.f;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=desc.Height=FogTile; desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R32G32B32A32_FLOAT; desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem=fog.fogGrid.data(); data.SysMemPitch=FogTile*sizeof(fog.fogGrid[0]);
        ComPtr<ID3D11Texture2D> grid;
        ComPtr<ID3D11ShaderResourceView> gridSRV;
        Check(device->CreateTexture2D(&desc,&data,grid.GetAddressOf()),"fog receiver grid");
        Check(device->CreateShaderResourceView(grid.Get(),nullptr,gridSRV.GetAddressOf()),"fog grid SRV");
        D3D11_DEPTH_STENCIL_DESC noDepthDesc{};
        noDepthDesc.DepthEnable=FALSE;
        noDepthDesc.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        noDepthDesc.DepthFunc=D3D11_COMPARISON_ALWAYS;
        ComPtr<ID3D11DepthStencilState> noDepth;
        Check(device->CreateDepthStencilState(&noDepthDesc,noDepth.GetAddressOf()),"fog depth state");
        unbind();
        ctx->OMSetRenderTargets(1,rtv.GetAddressOf(),dsv.Get());
        const float clear[]{.14f,.26f,.14f,1.f};
        ctx->ClearRenderTargetView(rtv.Get(),clear);
        ctx->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,.991f,0);
        unbind();
        read(color.Get(),colorCPU.Get(),before);
        read(depth.Get(),depthCPU.Get(),depthBefore);
        ctx->CopyResource(scene.Get(),color.Get());
        Upload constants{fog.params,fog.shelter};
        constants.params.Target(float(targetWidth),float(targetHeight),true);
        upload(cb.Get(),&constants,sizeof(constants));
        ctx->OMSetRenderTargets(1,rtv.GetAddressOf(),readDSV.Get());
        ctx->OMSetDepthStencilState(noDepth.Get(),0);
        ctx->PSSetShader(fogPS.Get(),nullptr,0);
        ID3D11ShaderResourceView* views[]{sceneSRV.Get(),depthSRV.Get(),waveSRV.Get(),gridSRV.Get()};
        ctx->PSSetShaderResources(0,4,views);
        D3D11_VIEWPORT staleView{float(viewX+5),float(viewTop+7),float(Width-10),float(Height*2/3),0,1};
        D3D11_RECT stale{viewX,viewTop,viewX+Width,viewTop+Height*2/3};
        ctx->RSSetViewports(1,&staleView);
        ctx->RSSetScissorRects(1,&stale);
        ctx->IASetVertexBuffers(0,1,vb.GetAddressOf(),&stride,&offset);
        upload(vb.Get(),fog.vertices.data(),fog.vertices.size()*sizeof(Vertex));
        DrawReceiverRanges(ctx.Get(),fog,targetHeight);
        D3D11_VIEWPORT restoredView{};
        D3D11_RECT restoredScissor{};
        UINT count=1;
        ctx->RSGetViewports(&count,&restoredView);
        if(count!=1||std::memcmp(&staleView,&restoredView,sizeof(staleView))!=0)
            throw std::runtime_error("fog leaked viewport");
        count=1;
        ctx->RSGetScissorRects(&count,&restoredScissor);
        if(count!=1||std::memcmp(&stale,&restoredScissor,sizeof(stale))!=0)
            throw std::runtime_error("fog leaked scissor");
        unbind();
        read(color.Get(),colorCPU.Get(),after);
        read(depth.Get(),depthCPU.Get(),depthAfter);
        if(depthBefore!=depthAfter)
            throw std::runtime_error("fog changed native depth/stencil");
        unsigned foreground=0;
        for(int y=Height-8;y<Height;++y)
            for(int x=0;x<Width;++x) {
                const size_t i=(size_t(y)*Width+x)*4;
                foreground+=std::memcmp(before.data()+i,after.data()+i,3)!=0;
            }
        if(foreground<unsigned(Width))
            throw std::runtime_error("fog missing beyond inherited viewport/scissor");
        ctx->RSSetViewports(1,&viewport);
        ctx->RSSetScissorRects(1,&scissor);
        std::printf("PASS WARP %s: foreground fog, restored viewport/scissor and native depth\n",label);
    }
    // Exercise the artwork-first sky against a real D3D11 color snapshot.
    // Synthetic native pixels intentionally vary in both axes, so incorrect
    // snapshot UVs or Y inversion cannot pass the below-horizon fallback.
    {
        using namespace Fast;
        using FieldWater::Batch;
        auto skyCode = shader(FieldWater::Source(true, false, false, true), "WaterPS", "ps_4_0");
        ComPtr<ID3D11PixelShader> skyPS;
        Check(device->CreatePixelShader(skyCode->GetBufferPointer(), skyCode->GetBufferSize(), nullptr,
                                        skyPS.GetAddressOf()),
              "sky pixel shader");
        const auto atlas = FieldSky::Atlas();
        if (!atlas)
            throw std::runtime_error("missing sky atlas");
        D3D11_TEXTURE2D_DESC skyDesc{};
        skyDesc.Width = skyDesc.Height = atlas->size;
        skyDesc.MipLevels = skyDesc.ArraySize = skyDesc.SampleDesc.Count = 1;
        skyDesc.Format = DXGI_FORMAT_R8G8_UNORM;
        skyDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA atlasData{};
        atlasData.pSysMem = atlas->rg.data();
        atlasData.SysMemPitch = 2 * atlas->size;
        ComPtr<ID3D11Texture2D> skyAtlas;
        ComPtr<ID3D11ShaderResourceView> skySRV;
        Check(device->CreateTexture2D(&skyDesc, &atlasData, skyAtlas.GetAddressOf()), "sky atlas");
        Check(device->CreateShaderResourceView(skyAtlas.Get(), nullptr, skySRV.GetAddressOf()), "sky atlas SRV");
        std::vector<unsigned char> art(size_t(targetWidth) * targetHeight * 4);
        for (int y = 0; y < targetHeight; ++y)
            for (int x = 0; x < targetWidth; ++x) {
                const bool dark = x < viewX + Width / 2;
                const size_t i = (size_t(y) * targetWidth + x) * 4;
                art[i] = dark ? 5 + y % 8 : 130 + y % 19;
                art[i + 1] = dark ? 8 + x % 8 : 155 + x % 19;
                art[i + 2] = dark ? 15 + y % 9 : 180 + y % 20;
                art[i + 3] = 255;
            }
        unbind();
        ctx->UpdateSubresource(original.Get(), 0, nullptr, art.data(), targetWidth * 4, 0);
        ctx->CopyResource(color.Get(), original.Get());
        ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), dsv.Get());
        ctx->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, .87f, 0);
        unbind();
        read(color.Get(), colorCPU.Get(), before);
        read(depth.Get(), depthCPU.Get(), depthBefore);
        auto renderSky = [&](bool mm, int clouds, int stars, uint32_t tint,
                             bool below = false, float yaw = 0.f,
                             float elevation = .55f, unsigned storm = 0,
                             uint16_t clock = 1311, uint32_t frame = 180) {
          unbind();
          ctx->CopyResource(color.Get(), original.Get());
          ctx->CopyResource(scene.Get(), color.Get());
          Batch sky;
          const float pitch = below ? -1.15f : elevation;
          auto &u = sky.params;
          u.rightX[0] = std::cos(yaw);
          u.rightX[1] = -std::sin(yaw);
          u.rightX[3] = 1.73205f * Height / Width;
          u.upY[0] = -std::sin(yaw) * std::sin(pitch);
          u.upY[1] = -std::cos(yaw) * std::sin(pitch);
          u.upY[2] = std::cos(pitch);
          u.upY[3] = 1.73205f;
          u.forwardLight[0] = std::sin(yaw) * std::cos(pitch);
          u.forwardLight[1] = std::cos(yaw) * std::cos(pitch);
          u.forwardLight[2] = std::sin(pitch);
          u.viewport[0] = float(viewX);
          u.viewport[1] = float(targetHeight - viewTop - Height);
          u.viewport[2] = float(Width);
          u.viewport[3] = float(Height);
          FieldSky::Build(sky, FieldSkyHost_Flags(storm, 1, mm, 0), frame, clock,
                          tint, false, true, clouds, stars);
          sky.params.wetness[2] = 2.f;
          sky.RecordReceiverScissor(
              0, FieldWater::ReceiverScissor{
                     viewX, targetHeight - viewTop - Height, Width, Height});
          Upload constants{sky.params, sky.shelter};
          constants.params.Target(float(targetWidth), float(targetHeight),
                                  true);
          upload(cb.Get(), &constants, sizeof(constants));
          ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), dsv.Get());
          ctx->OMSetDepthStencilState(depthRead.Get(), 0);
          ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
          ctx->PSSetShader(skyPS.Get(), nullptr, 0);
          ID3D11ShaderResourceView *views[] = {sceneSRV.Get(), nullptr,
                                               waveSRV.Get(), skySRV.Get()};
          ctx->PSSetShaderResources(0, 4, views);
          D3D11_RECT stale{viewX + 11, viewTop + 7, viewX + Width - 9,
                           viewTop + Height - 12};
          ctx->RSSetScissorRects(1, &stale);
          ctx->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
          upload(vb.Get(), sky.vertices.data(),
                 sky.vertices.size() * sizeof(Vertex));
          FieldWater::DrawReceiverRanges(ctx.Get(), sky, targetHeight);
          D3D11_RECT restored{};
          UINT count = 1;
          ctx->RSGetScissorRects(&count, &restored);
          if (count != 1 || std::memcmp(&stale, &restored, sizeof(stale)) != 0)
            throw std::runtime_error("sky leaked scissor");
          unbind();
          std::vector<unsigned char> pixels(before.size());
          read(color.Get(), colorCPU.Get(), pixels);
          read(depth.Get(), depthCPU.Get(), depthAfter);
          if (depthAfter != depthBefore)
            throw std::runtime_error("sky changed native depth/stencil");
          return pixels;
        };
        const auto plain = renderSky(true, 0, 0, 0xffffff);
        const auto stars = renderSky(true, 0, 100, 0xffffff);
        const auto clouds = renderSky(true, 100, 0, 0xffffff);
        const auto combined = renderSky(true, 100, 100, 0xffffff);
        if (plain == stars || plain == clouds || stars == combined || clouds == combined)
            throw std::runtime_error("sky independent strengths not visible");
        unsigned dark = 0, bright = 0, twinkling = 0;
        const auto later = renderSky(true, 0, 100, 0xffffff, false, 0.f, .55f, 0, 1311, 192);
        // read() already cropped each target row to the viewport and packed it at Width.
        for (int y = 0; y < Height; ++y)
            for (int x = 0; x < Width; ++x) {
                const size_t i = (size_t(y) * Width + x) * 4;
                bool changed = std::memcmp(plain.data() + i, stars.data() + i, 3) != 0;
                (x < Width / 2 ? dark : bright) += changed;
                twinkling += int(stars[i + 2]) - int(plain[i + 2]) > 40 &&
                             std::abs(int(later[i + 2]) - int(stars[i + 2])) > 10;
            }
        if (dark <= 200 || bright <= 200 || twinkling <= 20 ||
            renderSky(true, 100, 100, 0xff0808) != combined ||
            renderSky(false, 100, 100, 0xff0808) == renderSky(false, 100, 100, 0x08ff08))
            throw std::runtime_error("sky bright-base visibility, twinkle, or moon path failed");
        for (bool mm : {false, true}) {
            const auto nativeRain = renderSky(mm, 0, 0, 0xffffff, false, 0.f, .55f, 220);
            const auto rainyClouds = renderSky(mm, 100, 0, 0xffffff, false, 0.f, .55f, 220);
            const auto rainyNight = renderSky(mm, 100, 100, 0xffffff, false, 0.f, .55f, 220);
            const auto rainyMoved = renderSky(mm, 100, 0, 0xffffff, false, 0.f, .55f, 220, 1311, 212);
            unsigned replaced = 0, moving = 0, celestial = 0;
            for (size_t i = 0; i < rainyNight.size(); i += 4) {
                replaced += std::abs(int(rainyClouds[i + 2]) - int(nativeRain[i + 2])) > 12;
                moving += std::abs(int(rainyClouds[i + 2]) - int(rainyMoved[i + 2])) > 4;
                celestial += int(rainyNight[i + 2]) - int(rainyClouds[i + 2]) > 5;
            }
            if (replaced <= Width * Height / 5 || moving <= Width * Height / 50 ||
                celestial <= Width * Height / 100)
                throw std::runtime_error("storm sky replacement, motion or celestial visibility failed");
        }
        // A one-LSB tolerance allows UNORM driver rounding at the pixel center.
        const auto below = renderSky(true, 100, 100, 0xffffff, true);
        for (size_t i = 0; i < below.size(); ++i)
            if (std::abs(int(below[i]) - int(before[i])) > 1)
                throw std::runtime_error("sky overwrote native color or sampled the "
                                         "wrong coordinates below horizon");
        // Legacy 3D Market backgrounds must not peek through below the
        // horizon, but the shared sky path must keep its native fallback.
        const auto marketBackground =
            renderSky(false, 100, 0, FIELD_SKY_MARKET_BACKGROUND | 0xffffffu,
                      true, 0.f, .55f, 0, 32768);
        unsigned marketReplaced = 0;
        for (size_t i = 0; i < marketBackground.size(); i += 4)
          marketReplaced +=
              std::abs(int(marketBackground[i]) - int(before[i])) > 1 ||
              std::abs(int(marketBackground[i + 1]) - int(before[i + 1])) > 1 ||
              std::abs(int(marketBackground[i + 2]) - int(before[i + 2])) > 1;
        if (marketReplaced <= Width * Height / 2)
          throw std::runtime_error(
              "3D Market still exposes its legacy skybox below the horizon");
        // Full-viewport WARP coverage sweep; the offset case already tests
        // exact scissor restoration and snapshot coordinates above.
        if (viewX == 0 && viewTop == 0) {
          for (unsigned step = 0; step < 9; ++step) {
            const float yaw = float(step) * .7853981634f;
            const float pitch = step == 8 ? 1.5707963268f : .55f;
            const unsigned storm = step == 8 ? 180 : 0;
            const auto off = renderSky(true, 0, 0, 0xffffff, false, yaw, pitch,
                                       storm, 32768);
            const auto on = renderSky(true, 100, 0, 0xffffff, false, yaw, pitch,
                                      storm, 32768);
            unsigned changed = 0;
            for (size_t i = 0; i < off.size(); i += 4)
              changed += std::abs(int(on[i]) - int(off[i])) > 1 ||
                         std::abs(int(on[i + 1]) - int(off[i + 1])) > 1 ||
                         std::abs(int(on[i + 2]) - int(off[i + 2])) > 1;
            std::printf(
                "WARP cloud coverage %u: %.1f%% of viewport changed (>1 LSB)\n",
                step, 100.0 * changed / (Width * Height));
            if (changed <= Width * Height / 20)
              throw std::runtime_error(
                  "sky cloud layer missing from a camera heading");
          }
        }
        std::printf("PASS WARP %s artwork sky: %u dark-base star pixels, %u "
                    "bright-base pixels; native depth, scissor and moon parity\n",
                    label, dark, bright);
    }
    ctx->ClearState();
    ctx->Flush();
    std::printf(
        "%s native WARP 30-degree third-person receiver test (%s; wetness, translucent/opaque ice, unchanged depth)\n",
        ok ? "PASS" : "FAIL", label);
    return ok;
}
inline bool Run(Compiler compile) {
    const bool full = RunAtTarget(compile, Width, Height, 0, 0, "full");
    const bool inset = RunAtTarget(compile, Width + 192, Height + 140, 37, 61, "offset");
    return full && inset;
}
} // namespace FieldWaterWarp
