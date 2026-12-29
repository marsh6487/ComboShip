#include "EntranceMarkerAtlas.h"
#include "PickupCounterDraw.h"
#include "SongEventGlyphAtlas.h"
#include "WorldCardRange.h"
#include "WorldHudViewport.h"
#include "rando/SongEventDisplay.h"
#include "rando/SongEvents.h"
#include <ship/window/gui/GuiWindow.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#ifdef COMBO_BUILD
#include "menu/ComboMenuSharedContext.h"
#endif

namespace {
namespace Songs = ComboRando::SongEvents;
namespace Atlas = ComboRando::SongEvents::Atlas;
namespace EntranceAtlas = ComboRando::EntranceMarkers::Atlas;
constexpr double kBobSeconds = 4.0;
static_assert(std::size(Atlas::kIconRegions) == std::size(Songs::SongLabels));
static_assert(std::size(Atlas::kLabelRegions) == std::size(Songs::SongLabels));
static_assert(std::size(Atlas::kGlintRegions) == std::size(Songs::SongLabels));
bool sSongMarkerRegistered = false;

bool CanDrawWorldMarkers(const PlayState* play) {
    // These world-space hints are navigation, not passive equipment HUD.
    return SongMarkerHost::RoomReady(play) && play->pauseCtx.state == 0 && play->csCtx.state == CS_STATE_IDLE &&
           play->gameOverCtx.state == GAMEOVER_INACTIVE && SongMarkerHost::AllowsWorldMarkerMessage(play);
}

bool PlaceWorldMarker(PlayState* play, const Player* player, const WorldHud::Viewport& viewport, Vec3f position,
                      bool mirrored, float surfaceTolerance, PickupCounter::Point& anchor, float& alpha) {
    const Vec3f& from = player->actor.world.pos;
    const float dx = position.x - from.x, dy = position.y - from.y, dz = position.z - from.z;
    const float distanceSq = dx * dx + dy * dy + dz * dz;
    if (!WorldHud::kShuffledCardRange.Contains(distanceSq) ||
        !viewport.Project(play->viewProjectionMtxF, position, mirrored, anchor)) {
        return false;
    }
    Vec3f eye = play->view.eye;
    Vec3f hit;
    CollisionPoly* poly = nullptr;
    s32 bgId;
    if (BgCheck_CameraLineTest2(&play->colCtx, &eye, &position, &hit, &poly, true, true, true, false, &bgId)) {
        // A doorway marker can rest on the boundary surface. A wall in front of it still occludes it.
        const float x = hit.x - position.x, y = hit.y - position.y, z = hit.z - position.z;
        if (surfaceTolerance == 0 || x * x + y * y + z * z > surfaceTolerance * surfaceTolerance) {
            return false;
        }
    }
    alpha = WorldHud::kShuffledCardRange.Opacity(distanceSq);
    return true;
}

template <typename Region>
void DrawMarkerGlyph(ImDrawList* draw, ImTextureID texture, const Region& icon, const Region& glint, float x,
                     float centerY, float texel, float alpha, float cycle) {
    const float iconWidth = icon.width * texel;
    const float iconHeight = icon.height * texel;
    const float y = centerY - iconHeight * 0.5f;
    const ImU32 tint = PickupCounter::Ink(255, 255, 255, alpha);
    draw->AddImage(texture, ImVec2(x, y), ImVec2(x + iconWidth, y + iconHeight), icon.Uv(0, 0), icon.Uv(1, 1), tint);
    const float sweep = 1.3f * cycle - 0.15f;
    for (int band = -1; band <= 1; ++band) {
        const float left = std::clamp(sweep + (band - 0.5f) * 0.075f, 0.f, 1.f);
        const float right = std::clamp(sweep + (band + 0.5f) * 0.075f, 0.f, 1.f);
        if (right > left) {
            draw->AddImage(texture, ImVec2(x + left * iconWidth, y), ImVec2(x + right * iconWidth, y + iconHeight),
                           glint.Uv(left, 0), glint.Uv(right, 1),
                           PickupCounter::Ink(255, 255, 255, alpha * (band == 0 ? 0.25f : 0.10f)));
        }
    }
}

float MarkerCenterY(PickupCounter::Point anchor, float scale, float cycle) {
    return anchor.y + scale * (4.f * std::sin(6.2831853f * cycle) - 14.f);
}

void DrawSongMarker(ImDrawList* draw, ImTextureID texture, PickupCounter::Point anchor, int song, float scale,
                    float alpha, float cycle, bool showName) {
    const auto& icon = Atlas::kIconRegions[song];
    const auto& label = Atlas::kLabelRegions[song];
    const float texel = scale * 0.5f; // The atlases are authored at twice the display size.
    const float iconWidth = icon.width * texel;
    const float labelWidth = showName ? label.width * texel : 0.f;
    const float gap = showName ? 5.f * scale : 0.f;
    const float x = anchor.x - (iconWidth + gap + labelWidth) * 0.5f;
    const float centerY = MarkerCenterY(anchor, scale, cycle);
    DrawMarkerGlyph(draw, texture, icon, Atlas::kGlintRegions[song], x, centerY, texel, alpha, cycle);
    if (showName) {
        const float labelX = x + iconWidth + gap;
        const float halfLabelHeight = label.height * texel * 0.5f;
        draw->AddImage(texture, ImVec2(labelX, centerY - halfLabelHeight),
                       ImVec2(labelX + labelWidth, centerY + halfLabelHeight), label.Uv(0, 0), label.Uv(1, 1),
                       PickupCounter::Ink(255, 255, 255, alpha));
    }
}

void DrawEntranceMarker(ImDrawList* draw, ImTextureID texture, PickupCounter::Point anchor, std::string_view label,
                        float scale, float alpha, float cycle) {
    const auto* icon = EntranceAtlas::FindIcon(label);
    const float texel = scale * 0.5f;
    const float iconWidth = icon ? icon->region.width * texel : 0.f;
    const float gap = icon ? 5.f * scale : 0.f;
    const float x = anchor.x - (iconWidth + gap + EntranceAtlas::LabelWidth(label) * texel) * 0.5f;
    const float centerY = MarkerCenterY(anchor, scale, cycle);
    if (icon) {
        DrawMarkerGlyph(draw, texture, icon->region, icon->glint, x, centerY, texel, alpha, cycle);
    }
    EntranceAtlas::DrawLabel(draw, texture, label, x + iconWidth + gap, centerY, texel, alpha);
}

class SongEventMarkerWindow final : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override {
    }
    void UpdateElement() override {
    }
    void DrawElement() override {
    }

    void Draw() override {
        PlayState* play = gPlayState;
        if (!play || !play->state.running || gSaveContext.gameMode != GAMEMODE_NORMAL ||
            !SongMarkerHost::IsForeground())
            return;
        const bool showSongs = SongMarkerHost::IsEnabled();
        const bool showEntrances = EntranceMarkerHost::IsEnabled();
        if (!showSongs && !showEntrances)
            return;
#ifdef COMBO_BUILD
        ComboMenuContext::UseSharedImGuiContext();
#endif
        WorldHud::Viewport viewport;
        if (!WorldHud::GetViewport(viewport) || viewport.clip.width < 1 || viewport.clip.height < 1)
            return;

        // Upload while the room is coming into view, so entering range of an
        // anchor is only a lookup and draw on the first visible card frame.
        const auto songAtlas =
            showSongs ? Atlas::GetTexture(*viewport.gui, *viewport.interpreter) : static_cast<ImTextureID>(0);
        const auto entranceAtlas =
            showEntrances ? EntranceAtlas::GetTexture(*viewport.gui, *viewport.interpreter) : static_cast<ImTextureID>(0);
        Player* player = GET_PLAYER(play);
        if (!CanDrawWorldMarkers(play) || !player || (player->stateFlags1 & PLAYER_STATE1_DEAD))
            return;
        const bool playerInCutscene = Player_InCsMode(play);
        const bool transitionIdle = play->transitionTrigger == TRANS_TRIGGER_OFF && play->transitionMode == TRANS_MODE_OFF;
        const bool drawSongs = songAtlas && transitionIdle && !playerInCutscene;
        const bool drawEntrances = entranceAtlas && transitionIdle &&
                                   (!playerInCutscene || SongMarkerHost::IsEntranceWalk(play, player));
        const bool drawRevealingShops = entranceAtlas && EntranceMarkerHost::IsShopSceneRevealing(play, player);
        const int32_t arrivingShop = entranceAtlas ? EntranceMarkerHost::ArrivalShopDoorway(play, player) : -1;
        const auto arrivalLabel = arrivingShop >= 0 ? EntranceMarkerHost::DestinationLabel(arrivingShop) : std::string{};
        if (!drawSongs && !drawEntrances && !drawRevealingShops && arrivalLabel.empty())
            return;

        const float scale = viewport.image.height / 720.0f;
        const auto& clip = viewport.clip;
        const bool mirrored = SongMarkerHost::IsMirrored();
        // ImGui advances on rendered frames, independent from 20 Hz game updates.
        const float cycle = static_cast<float>(std::fmod(ImGui::GetTime(), kBobSeconds) / kBobSeconds);
        auto* draw = ImGui::GetForegroundDrawList(viewport.imguiViewport);
        draw->PushClipRect(ImVec2(clip.x, clip.y), ImVec2(clip.x + clip.width, clip.y + clip.height), true);
        if (drawSongs) {
            const bool showName = Songs::ShowSongEventName();
            for (int category : SongMarkerHost::kActorCategories) {
                for (Actor* actor = SongMarkerHost::FirstActor(play, category); actor; actor = actor->next) {
                    if (actor->room >= 0 && actor->room != play->roomCtx.curRoom.num)
                        continue;
                    Vec3f position;
                    const int song = SongMarkerHost::MarkerSong(actor, player, play, position);
                    if (song < 0 || static_cast<size_t>(song) >= std::size(Atlas::kIconRegions))
                        continue;
                    PickupCounter::Point anchor;
                    float alpha;
                    if (!PlaceWorldMarker(play, player, viewport, position, mirrored, 0.f, anchor, alpha))
                        continue;
                    DrawSongMarker(draw, songAtlas, anchor, song, scale, alpha, cycle, showName);
                }
            }
        }
        if (drawEntrances || drawRevealingShops || !arrivalLabel.empty()) {
            std::vector<int32_t> drawn;
            EntranceMarkerHost::VisitAnchors(play, player, [&](int32_t source, Vec3f position) {
                if (std::find(drawn.begin(), drawn.end(), source) != drawn.end())
                    return;
                const bool isShop = EntranceMarkerHost::IsShopDoorway(source);
                if (!drawEntrances && source != arrivingShop && !(drawRevealingShops && isShop))
                    return;
                const std::string label =
                    source == arrivingShop ? arrivalLabel : EntranceMarkerHost::DestinationLabel(source);
                PickupCounter::Point anchor;
                float alpha;
                if (label.empty() || !PlaceWorldMarker(play, player, viewport, position, mirrored, 12.f, anchor, alpha))
                    return;
                // A nearby shop label is readable as soon as its doorway can be seen.
                DrawEntranceMarker(draw, entranceAtlas, anchor, label, scale, isShop ? 1.f : alpha, cycle);
                drawn.push_back(source);
            });
            if (!arrivalLabel.empty() && std::find(drawn.begin(), drawn.end(), arrivingShop) == drawn.end()) {
                // The entry camera can start with the doorway offscreen. Keep the card visible during the arrival.
                const PickupCounter::Point anchor{ clip.x + clip.width * 0.5f, clip.y + 92.f * scale };
                DrawEntranceMarker(draw, entranceAtlas, anchor, arrivalLabel, scale, 1.f, cycle);
            }
        }
        draw->PopClipRect();
    }
};

void EnsureSongEventMarkerWindow() {
    if (sSongMarkerRegistered || !gPlayState || !gPlayState->state.running ||
        gSaveContext.gameMode != GAMEMODE_NORMAL || !SongMarkerHost::IsForeground() ||
        (!SongMarkerHost::IsEnabled() && !EntranceMarkerHost::IsEnabled()))
        return;
    auto* context = Ship::Context::GetRawInstance();
    auto window = context ? context->GetWindow() : nullptr;
    auto gui = window ? window->GetGui() : nullptr;
    if (gui) {
        gui->AddGuiWindow(std::make_shared<SongEventMarkerWindow>(SongMarkerHost::kCvar, true, SongMarkerHost::kName));
        sSongMarkerRegistered = true;
    }
}
} // namespace
