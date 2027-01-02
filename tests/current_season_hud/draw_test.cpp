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

    // Travel restarts once for a ready room, native scene reload, season or
    // save change. Pause and cutscene guards can suspend for arbitrarily long.
    TravelAnimation travel;
    TravelKey key{ 4, 30, 2, 0, 1 };
    REQUIRE(travel.Seconds(key, 1.0) == 0.0);
    REQUIRE(travel.Seconds(key, 1.25) == 0.25);
    travel.Suspend();
    REQUIRE(travel.Seconds(key, 8.0) == 0.25);
    REQUIRE(travel.Seconds(key, 8.25) == 0.50);
    REQUIRE(travel.Seconds(key, 12.0) == kTravelDuration);
    REQUIRE(travel.Seconds(key, 100.0) == kTravelDuration);
    key.room = 3;
    REQUIRE(travel.Seconds(key, 100.25) == 0.0);
    REQUIRE(travel.Seconds(key, 100.5) == 0.25);
    ++key.sceneSerial;
    REQUIRE(travel.Seconds(key, 100.75) == 0.0);
    ++key.season;
    REQUIRE(travel.Seconds(key, 101.0) == 0.0);
    ++key.saveSlot;
    REQUIRE(travel.Seconds(key, 101.25) == 0.0);
    travel.Reset();
    REQUIRE(travel.Seconds(key, 1.0) == 0.0);
    REQUIRE(EffectiveStyle(-4, { true, false }) == Style::Persistent);
    REQUIRE(EffectiveStyle(1, { false, true }) == Style::Persistent);
    REQUIRE(EffectiveStyle(1, { true, false }) == Style::Travel);
    REQUIRE(OffsetX(Style::Travel) != OffsetX(Style::Persistent));
    REQUIRE(OffsetY(Style::Travel) != OffsetY(Style::Persistent));

    const Combo::HudLayout::Rect clip{ 40, 26, 400, 240 };
    const auto destination = Place(240, clip, 0, 0, kGraphicAndName, Style::Travel);
    REQUIRE(destination && destination->bounds.x > clip.x && destination->bounds.x < clip.x + 20);
    REQUIRE(destination->bounds.y > clip.y && destination->bounds.y < clip.y + 34);
    const auto hiddenRight = TravelSlide(destination->bounds, clip, 0.0);
    const auto halfwayIn = TravelSlide(destination->bounds, clip, kTravelEntry * 0.5);
    const auto held = TravelSlide(destination->bounds, clip, kTravelEntry + 0.5);
    const auto halfwayOut = TravelSlide(destination->bounds, clip, kTravelEntry + kTravelHold + kTravelExit * 0.5);
    REQUIRE(hiddenRight && halfwayIn && held && halfwayOut);
    REQUIRE(hiddenRight->x == clip.Right());
    REQUIRE(halfwayIn->x < hiddenRight->x && halfwayIn->x > held->x);
    REQUIRE(held->x == destination->bounds.x && held->y == destination->bounds.y);
    REQUIRE(halfwayOut->x < held->x && halfwayOut->Right() > clip.x);
    REQUIRE(!TravelSlide(destination->bounds, clip, kTravelDuration));
    REQUIRE(!TravelSlide(destination->bounds, clip, 10.0));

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

    // All four original vector emblems emit geometry without a texture asset,
    // text remains independently optional, and geometry scales with the clip.
    ImU32 previous = 0;
    for (int season = 0; season < 4; ++season) {
        const int start = draw->VtxBuffer.Size;
        DrawTravelInBounds(draw, destination->bounds, season, false);
        const int end = draw->VtxBuffer.Size;
        REQUIRE(end > start + 100);
        for (int i = start; i < end; ++i) {
            const auto& v = draw->VtxBuffer[i];
            REQUIRE(v.pos.x >= destination->bounds.x - 1.0f);
            REQUIRE(v.pos.x <= destination->bounds.Right() + 1.0f);
            REQUIRE(v.pos.y >= destination->bounds.y - 1.0f);
            REQUIRE(v.pos.y <= destination->bounds.Bottom() + 1.0f);
        }
        REQUIRE(kTravelPalettes[season].enamel != previous);
        previous = kTravelPalettes[season].enamel;
        DrawTravelInBounds(draw, destination->bounds, season, true);
        REQUIRE(draw->VtxBuffer.Size - end > end - start);
    }

    const int drawn = draw->VtxBuffer.Size;
    DrawInBounds(draw, initial->bounds, -1, 1.0, kGraphicAndName, 100);
    DrawInBounds(draw, initial->bounds, 4, 1.0, kGraphicAndName, 100); // Rod Off
    DrawInBounds(draw, initial->bounds, 0, 1.0, { true, false }, {});  // No readable art
    DrawInBounds(draw, initial->bounds, 0, 1.0, { false, false }, 100);
    DrawTravelInBounds(draw, destination->bounds, -1, true);
    DrawTravelInBounds(draw, destination->bounds, 4, false);
    REQUIRE(draw->VtxBuffer.Size == drawn);

    ImGui::Render();
    ImGui::DestroyContext();
    std::puts("PASS season weather frames, three display modes, saved positions, "
              "and Off; one-shot travel timing, ready scene keys, vector art and clipping");
}
