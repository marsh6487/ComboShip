#include "combo/hud/CurrentSeasonHudDraw.h"
#include "tests/test_require.h"

#include <cstdio>

using namespace CurrentSeasonHud;

int main() {
    Animation animation;
    REQUIRE(animation.Seconds(0, 1, 1.0) == 0.0);
    REQUIRE(animation.Seconds(0, 1, 1.5) == 0.5);
    REQUIRE(animation.Seconds(1, 1, 2.0) == 0.0);
    REQUIRE(animation.Seconds(1, 0, 2.5) == 0.0);
    REQUIRE(animation.Seconds(1, 0, 2.0) == 0.0);
    animation.Reset();
    REQUIRE(animation.Seconds(1, 0, 3.0) == 0.0);

    const auto firstFrame = WeatherFrame(0.0);
    const auto lastFrame = WeatherFrame(std::nextafter(4.0, 0.0));
    const auto looped = WeatherFrame(4.0);
    REQUIRE(firstFrame.min.x > 0.0f && firstFrame.min.y > 0.0f);
    REQUIRE(lastFrame.max.x < 1.0f && lastFrame.max.y < 1.0f);
    REQUIRE(lastFrame.min.x > firstFrame.max.x && lastFrame.min.y > firstFrame.max.y);
    REQUIRE(firstFrame.min.x == looped.min.x && firstFrame.min.y == looped.min.y);

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(500, 320);
    io.Fonts->Build();
    ImGui::NewFrame();
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    const auto initial = Place(240, { 40, 26, 400, 240 }, 0, 0, kGraphicAndName);
    const auto dragged = Place(240, { 40, 26, 400, 240 }, -26, -18, kGraphicAndName);
    const auto nameOnly = Place(240, { 40, 26, 400, 240 }, 0, 0, { false, true });
    REQUIRE(initial && dragged && nameOnly);

    for (int season = 0; season < static_cast<int>(kSeasons.size()); ++season) {
        const ImTextureID seasonTexture = 100 + season;
        const int start = draw->VtxBuffer.Size;
        DrawInBounds(draw, initial->bounds, season, 0.5, { true, false }, seasonTexture);
        const int later = draw->VtxBuffer.Size;
        DrawInBounds(draw, initial->bounds, season, 1.5, { true, false }, seasonTexture);
        REQUIRE(later == start + 4 && draw->VtxBuffer.Size == later + 4);
        REQUIRE(draw->VtxBuffer[start].pos.x == draw->VtxBuffer[later].pos.x);
        REQUIRE(draw->VtxBuffer[start].pos.y == draw->VtxBuffer[later].pos.y);
        REQUIRE(draw->VtxBuffer[start].uv.y != draw->VtxBuffer[later].uv.y);
        REQUIRE(std::any_of(draw->CmdBuffer.begin(), draw->CmdBuffer.end(), [seasonTexture](const ImDrawCmd& command) {
            return command.ElemCount > 0 && command.GetTexID() == seasonTexture;
        }));

        const int firstText = draw->VtxBuffer.Size;
        DrawInBounds(draw, nameOnly->bounds, season, 1.5, { false, true }, {});
        const int firstNamed = draw->VtxBuffer.Size;
        REQUIRE(firstNamed > firstText);
        REQUIRE(draw->VtxBuffer[firstText].pos.y < nameOnly->bounds.Bottom());
        DrawInBounds(draw, initial->bounds, season, 1.5, kGraphicAndName, seasonTexture);
        const int movedNamed = draw->VtxBuffer.Size;
        REQUIRE(movedNamed - firstNamed == firstNamed - firstText + 4);
        REQUIRE(draw->VtxBuffer[later].pos.y == draw->VtxBuffer[firstNamed].pos.y);
        REQUIRE(draw->VtxBuffer[firstNamed + 4].pos.y > draw->VtxBuffer[firstNamed + 2].pos.y);
        DrawInBounds(draw, dragged->bounds, season, 1.5, kGraphicAndName, seasonTexture);
        REQUIRE(draw->VtxBuffer.Size - movedNamed == movedNamed - firstNamed);
        for (int i = 0; i < movedNamed - firstNamed; ++i) {
            const auto& before = draw->VtxBuffer[firstNamed + i];
            const auto& after = draw->VtxBuffer[movedNamed + i];
            // Font glyph positions are snapped to pixels by ImGui.
            REQUIRE(std::abs(after.pos.x - before.pos.x + 26.0f / 3.0f) < 1.0f);
            REQUIRE(std::abs(after.pos.y - before.pos.y + 18.0f / 3.0f) < 1.0f);
            REQUIRE(before.col == after.col);
        }
    }

    const int drawn = draw->VtxBuffer.Size;
    DrawInBounds(draw, initial->bounds, -1, 1.0, kGraphicAndName, 100);
    DrawInBounds(draw, initial->bounds, 4, 1.0, kGraphicAndName, 100); // Rod Off
    DrawInBounds(draw, initial->bounds, 0, 1.0, { true, false }, {});  // No readable art
    DrawInBounds(draw, initial->bounds, 0, 1.0, { false, false }, 100);
    REQUIRE(draw->VtxBuffer.Size == drawn);

    ImGui::Render();
    ImGui::DestroyContext();
    std::puts("PASS season weather frames, three display modes, saved positions, "
              "and Off");
}
