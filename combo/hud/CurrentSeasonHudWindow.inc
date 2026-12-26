// Included by each native host, which supplies its Foreground check.
#include "CurrentSeasonHud.h"
#include "CurrentSeasonHudDraw.h"
#include "CurrentSeasonHudTexture.h"
#include "WorldHudViewport.h"
#ifdef COMBO_BUILD
#include "menu/ComboMenuSharedContext.h"
#endif
#include <ship/window/gui/GuiWindow.h>
#include <memory>

namespace {
namespace Season = CurrentSeasonHud;
static_assert(SEASON_SPRING == 0 && SEASON_SUMMER == 1 && SEASON_AUTUMN == 2 && SEASON_WINTER == 3 &&
              SEASON_COUNT == Season::kSeasons.size());

class CurrentSeasonHudWindow final : public Ship::GuiWindow {
  public:
    CurrentSeasonHudWindow() : GuiWindow("", true, CurrentSeasonHudHost::kWindowName) {
    }

    void InitElement() override {
    }
    void UpdateElement() override {
    }
    void DrawElement() override {
    }

    void Draw() override {
        const Season::DisplayOptions display{ CVarGetInteger(Season::kEnabledCvar, 0) != 0,
                                              CVarGetInteger(Season::kShowNameCvar, 0) != 0 };
        if (!CurrentSeasonHudHost::IsForeground() || !display.IsVisible()) {
            ResetAnimations();
            return;
        }
        if (CurrentSeasonHudHost::IsEditing()) {
            mTravel.Suspend();
            return;
        }
        PlayState* play = gPlayState;
        if (!play || !play->state.running || gSaveContext.gameMode != GAMEMODE_NORMAL || gSaveContext.fileNum > 2) {
            ResetAnimations();
            return;
        }
        const auto style = Season::EffectiveStyle(CVarGetInteger(Season::kStyleCvar, 0), display);
        // Deliberately exempt the current-season window from True Hidden UI.
        // It still waits for a ready scene rather than showing over fades or pause.
        if (play->pauseCtx.state != 0 || play->csCtx.state != CS_STATE_IDLE ||
            play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF ||
            play->gameOverCtx.state != GAMEOVER_INACTIVE || play->msgCtx.msgMode != MSGMODE_NONE ||
            (style == Season::Style::Travel &&
             (play->roomCtx.status != 0 || play->roomCtx.curRoom.num < 0 || !play->roomCtx.curRoom.segment))) {
            mTravel.Suspend();
            return;
        }

        const Player* player = GET_PLAYER(play);
        if (!player || (player->stateFlags1 & PLAYER_STATE1_DEAD) || Player_InCsMode(play)) {
            mTravel.Suspend();
            return;
        }

        if (!Seasons_HasRod()) {
            ResetAnimations();
            return;
        }
        const int season = Seasons_GetSeason();
        if (!Season::HasGraphic(season)) {
            ResetAnimations();
            return;
        }

#ifdef COMBO_BUILD
        ComboMenuContext::UseSharedImGuiContext();
#endif
        WorldHud::Viewport viewport;
        if (!WorldHud::GetViewport(viewport) || viewport.clip.width < 1.0f || viewport.clip.height < 1.0f) {
            mTravel.Suspend();
            return;
        }
        const auto& clip = viewport.clip;
        const Combo::HudLayout::Rect gameClip{ clip.x, clip.y, clip.width, clip.height };
        const auto placement = Season::Place(viewport.image.height, gameClip, CVarGetInteger(Season::OffsetX(style), 0),
                                             CVarGetInteger(Season::OffsetY(style), 0), display, style);
        if (!placement) {
            mTravel.Suspend();
            return;
        }
        auto* draw = ImGui::GetForegroundDrawList(viewport.imguiViewport);
        draw->PushClipRect(ImVec2(clip.x, clip.y), ImVec2(clip.x + clip.width, clip.y + clip.height), true);
        if (style == Season::Style::Travel) {
            mAnimation.Reset();
            const Season::TravelKey key{ CurrentSeasonHudHost::SceneSerial(), CurrentSeasonHudHost::SceneId(play),
                                         play->roomCtx.curRoom.num, season, gSaveContext.fileNum };
            if (const auto card =
                    Season::TravelSlide(placement->bounds, gameClip, mTravel.Seconds(key, ImGui::GetTime()))) {
                Season::DrawTravelInBounds(draw, *card, season, display.showName);
            }
        } else {
            mTravel.Reset();
            const auto texture =
                display.showGraphic ? Season::LoadWeatherTexture(viewport.gui, season) : static_cast<ImTextureID>(0);
            Season::DrawInBounds(draw, placement->bounds, season,
                                 mAnimation.Seconds(season, gSaveContext.fileNum, ImGui::GetTime()), display, texture);
        }
        draw->PopClipRect();
    }

  private:
    void ResetAnimations() {
        mAnimation.Reset();
        mTravel.Reset();
    }

    Season::Animation mAnimation;
    Season::TravelAnimation mTravel;
};

void EnsureCurrentSeasonHud() {
    if (!CurrentSeasonHudHost::IsForeground() ||
        (!CVarGetInteger(Season::kEnabledCvar, 0) && !CVarGetInteger(Season::kShowNameCvar, 0))) {
        return;
    }
    auto* context = Ship::Context::GetRawInstance();
    auto window = context ? context->GetWindow() : nullptr;
    auto gui = window ? window->GetGui() : nullptr;
    static std::weak_ptr<Ship::Gui> registeredGui;
    if (gui && registeredGui.lock() != gui) {
        gui->AddGuiWindow(std::make_shared<CurrentSeasonHudWindow>());
        registeredGui = gui;
    }
}
} // namespace
