#include "combo/hud/CurrentSeasonHudDraw.h"
#include "tests/test_require.h"

#include <cstdio>
#include <vector>

using namespace CurrentSeasonHud;

static std::vector<ImDrawVert> Sample(ImDrawList* draw, int season, double seconds) {
    const int start = draw->VtxBuffer.Size;
    DrawBadge(draw, { 150, 90 }, 1.0f, season, seconds);
    for (int i = start; i < draw->VtxBuffer.Size; ++i) {
        const auto& vertex = draw->VtxBuffer[i];
        REQUIRE(std::isfinite(vertex.pos.x) && std::isfinite(vertex.pos.y));
        REQUIRE(vertex.pos.x > 147 && vertex.pos.x < 272);
        REQUIRE(vertex.pos.y > 82 && vertex.pos.y < 129);
    }
    return { draw->VtxBuffer.Data + start, draw->VtxBuffer.Data + draw->VtxBuffer.Size };
}

int main() {
    Animation animation;
    REQUIRE(animation.Seconds(0, 1, 1.0) == 0.0);
    REQUIRE(animation.Seconds(0, 1, 1.5) == 0.5);
    REQUIRE(animation.Seconds(1, 1, 2.0) == 0.0);
    REQUIRE(animation.Seconds(1, 0, 2.5) == 0.0);
    REQUIRE(animation.Seconds(1, 0, 2.0) == 0.0);
    animation.Reset();
    REQUIRE(animation.Seconds(1, 0, 3.0) == 0.0);

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(500, 320);
    io.Fonts->Build();
    ImGui::NewFrame();
    ImDrawList* draw = ImGui::GetForegroundDrawList();

    for (int season = 0; season < static_cast<int>(kStyles.size()); ++season) {
        const auto first = Sample(draw, season, 0.5);
        const auto later = Sample(draw, season, 1.5);
        REQUIRE(!first.empty() && first.size() == later.size());
        REQUIRE(std::mismatch(first.begin(), first.end(), later.begin(), [](const auto& a, const auto& b) {
            return a.pos.x == b.pos.x && a.pos.y == b.pos.y;
        }).first != first.end());
        const auto accent = PickupCounter::Ink(kStyles[season].accent, 1.0f);
        REQUIRE(std::any_of(first.begin(), first.end(), [accent](const auto& vertex) { return vertex.col == accent; }));
    }

    const int drawn = draw->VtxBuffer.Size;
    DrawBadge(draw, { 150, 90 }, 1.0f, -1, 1.0);
    DrawBadge(draw, { 150, 90 }, 1.0f, 4, 1.0); // Rod Off
    REQUIRE(draw->VtxBuffer.Size == drawn);

    ImGui::Render();
    ImGui::DestroyContext();
    std::puts("PASS all four animated season badges, save and season switches, and Off");
}
