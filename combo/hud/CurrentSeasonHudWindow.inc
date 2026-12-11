// Included by each native host, which supplies its Foreground check.
#include "CurrentSeasonHud.h"
#include "CurrentSeasonHudDraw.h"
#include "CurrentSeasonHudTexture.h"
#include "WorldHudViewport.h"
#include "gui/UiVisibility.h"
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
            mAnimation.Reset();
            return;
        }
        if (CurrentSeasonHudHost::IsEditing()) {
            return;
        }
        PlayState* play = gPlayState;
        if (!play || !play->state.running || gSaveContext.gameMode != GAMEMODE_NORMAL || gSaveContext.fileNum > 2 ||
            play->pauseCtx.state != 0 || play->csCtx.state != CS_STATE_IDLE ||
            play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF ||
            play->gameOverCtx.state != GAMEOVER_INACTIVE || play->msgCtx.msgMode != MSGMODE_NONE ||
            UiVisibility_IsHidden()) {
            return;
        }

        const Player* player = GET_PLAYER(play);
        if (!player || (player->stateFlags1 & PLAYER_STATE1_DEAD) || Player_InCsMode(play)) {
            return;
        }

        if (!Seasons_HasRod()) {
            mAnimation.Reset();
            return;
        }
        const int season = Seasons_GetSeason();
        if (!Season::HasGraphic(season)) {
            mAnimation.Reset();
            return;
        }

#ifdef COMBO_BUILD
        ComboMenuContext::UseSharedImGuiContext();
#endif
        WorldHud::Viewport viewport;
        if (!WorldHud::GetViewport(viewport) || viewport.clip.width < 1.0f || viewport.clip.height < 1.0f) {
            return;
        }
        const auto& clip = viewport.clip;
        const auto placement =
            Season::Place(viewport.image.height, { clip.x, clip.y, clip.width, clip.height },
                          CVarGetInteger(Season::kOffsetXCvar, 0), CVarGetInteger(Season::kOffsetYCvar, 0), display);
        if (!placement) {
            return;
        }
        auto* draw = ImGui::GetForegroundDrawList(viewport.imguiViewport);
        const auto texture =
            display.showGraphic ? Season::LoadWeatherTexture(viewport.gui, season) : static_cast<ImTextureID>(0);
        draw->PushClipRect(ImVec2(clip.x, clip.y), ImVec2(clip.x + clip.width, clip.y + clip.height), true);
        Season::DrawInBounds(draw, placement->bounds, season,
                             mAnimation.Seconds(season, gSaveContext.fileNum, ImGui::GetTime()), display, texture);
        draw->PopClipRect();
    }

  private:
    Season::Animation mAnimation;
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
