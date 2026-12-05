#include "combo/hud/PickupCounterDraw.h"

#include <cassert>
#include <cstdio>

namespace {
using namespace PickupCounter;

struct RowDrawing {
    int lightAlpha = 0;
    ImVec2 center{};
    float radius = 0.0f;
    bool spark = false;
};

RowDrawing InspectRow(ImDrawList* draw, const Row& row, ImVec2 position, float scale) {
    const int first = draw->VtxBuffer.Size;
    DrawRow(draw, row, position, scale);
    RowDrawing result;
    for (int i = first; i < draw->VtxBuffer.Size; ++i) {
        const ImDrawVert& vertex = draw->VtxBuffer[i];
        assert(std::isfinite(vertex.pos.x) && std::isfinite(vertex.pos.y));
        const ImU32 rgb = vertex.col & ~IM_COL32_A_MASK;
        if (rgb == IM_COL32(255, 235, 162, 0)) {
            assert(i == first); // The light is submitted behind the icon and text.
            result.center = vertex.pos;
            result.lightAlpha = vertex.col >> IM_COL32_A_SHIFT;
        } else if (rgb == IM_COL32(177, 255, 210, 0)) {
            result.radius = std::max(result.radius, std::abs(vertex.pos.x - result.center.x));
        } else if (rgb == IM_COL32(237, 255, 218, 0)) {
            result.spark = true;
        }
    }
    return result;
}

void CheckClose(float a, float b) {
    assert(std::abs(a - b) < 0.01f);
}
} // namespace

int main() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(640, 480);
    io.Fonts->Build();
    ImGui::NewFrame();
    ImDrawList* draw = ImGui::GetForegroundDrawList();

    Snapshot inventory{};
    Resource& rupees = inventory[Index(Kind::Rupees)];
    rupees = { 20, 99 };
    State counters;
    counters.Sample(inventory);
    rupees.current += 5;
    counters.Sample(inventory);
    counters.Advance(0.1f);
    Row row = counters.VisibleRows()[0];
    const ImVec2 position(40, 50);
    const RowDrawing pickup = InspectRow(draw, row, position, 1.0f);
    assert(pickup.lightAlpha > 0 && pickup.radius > 16.0f && pickup.spark);
    CheckClose(pickup.center.x, position.x + 14.0f + (1.0f - Smooth(row.age / 0.22f)) * 8.0f);
    CheckClose(pickup.center.y, position.y + 17.0f);
    const ImVec2 movedPosition(140, 190);
    const RowDrawing enlarged = InspectRow(draw, row, movedPosition, 2.0f);
    CheckClose(enlarged.center.x - movedPosition.x, (pickup.center.x - position.x) * 2.0f);
    CheckClose(enlarged.center.y - movedPosition.y, (pickup.center.y - position.y) * 2.0f);
    CheckClose(enlarged.radius, pickup.radius * 2.0f);

    row.age = 1.0f;
    const RowDrawing bright = InspectRow(draw, row, position, 1.0f);
    row.pulse = 0.4f;
    const RowDrawing dimmer = InspectRow(draw, row, position, 1.0f);
    assert(dimmer.lightAlpha > 0 && dimmer.lightAlpha < bright.lightAlpha && dimmer.radius > bright.radius);
    row.quiet = kLifetime - kFadeTime * 0.5f;
    const RowDrawing fading = InspectRow(draw, row, position, 1.0f);
    assert(fading.lightAlpha > 0 && fading.lightAlpha < dimmer.lightAlpha && fading.center.y < dimmer.center.y);

    row.kind = Kind::Arrows;
    const RowDrawing arrows = InspectRow(draw, row, position, 1.0f);
    assert(arrows.lightAlpha == 0 && arrows.radius == 0.0f && arrows.spark);

    for (int i = 0; i < 7; ++i) {
        counters.Advance(0.1f);
    }
    const RowDrawing settled = InspectRow(draw, counters.VisibleRows()[0], position, 1.0f);
    assert(settled.lightAlpha == 0 && settled.radius == 0.0f && !settled.spark);
    rupees.current++;
    counters.Sample(inventory);
    const RowDrawing restarted = InspectRow(draw, counters.VisibleRows()[0], position, 1.0f);
    assert(restarted.lightAlpha > 0 && restarted.spark);
    for (const ImDrawCmd& cmd : draw->CmdBuffer) {
        for (unsigned int i = cmd.IdxOffset; i < cmd.IdxOffset + cmd.ElemCount; ++i) {
            assert(i < static_cast<unsigned int>(draw->IdxBuffer.Size));
            assert(cmd.VtxOffset + draw->IdxBuffer[i] < static_cast<unsigned int>(draw->VtxBuffer.Size));
        }
    }
    ImGui::Render();
    ImGui::DestroyContext();
    std::puts("PASS floating rupee glow center, layer, scale, fade, pickup refresh and ammo isolation");
}
