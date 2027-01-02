#pragma once

// Shared by the production DX11 backend and the native WARP regression.
// No shader ABI, depth state or existing scene-snapshot behavior changes.
#include <d3d11.h>
#include <wrl/client.h>
#include "fast/FieldWater.h"

namespace Fast::FieldWater {
inline bool EnsureReceiverBuffer(ID3D11Device* device, Microsoft::WRL::ComPtr<ID3D11Buffer>& buffer,
                                 size_t numVertices) {
    if (!numVertices || numVertices > MaxWetTriangles * 3)
        return false;
    D3D11_BUFFER_DESC desc{};
    if (buffer)
        buffer->GetDesc(&desc);
    const size_t needed = numVertices * sizeof(Vertex);
    if (desc.ByteWidth >= needed)
        return true;
    size_t capacity = std::max<size_t>(desc.ByteWidth, InitialWetTriangles * 3 * sizeof(Vertex));
    while (capacity < needed)
        capacity *= 2;
    desc = {};
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.ByteWidth = static_cast<UINT>(capacity);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    Microsoft::WRL::ComPtr<ID3D11Buffer> grown;
    if (FAILED(device->CreateBuffer(&desc, nullptr, grown.GetAddressOf())))
        return false;
    buffer.Swap(grown);
    return true;
}

inline void DrawReceiverRanges(ID3D11DeviceContext* context, const Batch& batch, int targetHeight) {
    if (batch.FogMode()) {
        // Fullscreen depth reconstruction is defined by the scene viewport
        // captured with the camera, not the last room/actor scissor.
        D3D11_VIEWPORT savedView[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
        D3D11_RECT savedScissor[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
        UINT viewCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        UINT scissorCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        context->RSGetViewports(&viewCount, savedView);
        context->RSGetScissorRects(&scissorCount, savedScissor);
        const float* v = batch.params.viewport;
        const float top = float(targetHeight) - v[1] - v[3];
        const D3D11_VIEWPORT view{ v[0], top, v[2], v[3], 0.f, 1.f };
        const D3D11_RECT rect{ LONG(v[0]), LONG(top), LONG(v[0] + v[2]), LONG(top + v[3]) };
        context->RSSetViewports(1, &view);
        context->RSSetScissorRects(1, &rect);
        context->Draw(static_cast<UINT>(batch.vertices.size()), 0);
        context->RSSetScissorRects(scissorCount, scissorCount ? savedScissor : nullptr);
        context->RSSetViewports(viewCount, viewCount ? savedView : nullptr);
        return;
    }
    if (batch.receiverRanges.empty()) {
        context->Draw(static_cast<UINT>(batch.vertices.size()), 0);
        return;
    }
    // RSSetState does not change the currently bound scissor rectangles.
    // Save them, apply native per-range capture rectangles, and restore even
    // the zero-rectangle case so later native state caches stay coherent.
    D3D11_RECT saved[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT savedCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    context->RSGetScissorRects(&savedCount, saved);
    for (const auto& range : batch.receiverRanges) {
        const auto& r = range.scissor;
        const D3D11_RECT rect{ r.x, targetHeight - r.y - r.height, r.x + r.width, targetHeight - r.y };
        context->RSSetScissorRects(1, &rect);
        context->Draw(static_cast<UINT>(range.count), static_cast<UINT>(range.first));
    }
    context->RSSetScissorRects(savedCount, savedCount ? saved : nullptr);
}
} // namespace Fast::FieldWater
