// Included by each native host, which supplies its Foreground check.
#include "CurrentSeasonHud.h"
#include "CurrentSeasonHudDraw.h"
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
              SEASON_COUNT == Season::kStyles.size());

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
        if (!CurrentSeasonHudHost::IsForeground() || !CVarGetInteger(Season::kEnabledCvar, 0)) {
            mAnimation.Reset();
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
        if (!Season::HasEmblem(season)) {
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
        const float scale =
            std::min({ viewport.image.height / 720.0f, clip.width / (Season::kWidth + 18), clip.height / 140.0f });
        const ImVec2 position{ clip.x + (clip.width - Season::kWidth * scale) * 0.5f, clip.y + 92.0f * scale };
        auto* draw = ImGui::GetForegroundDrawList(viewport.imguiViewport);
        draw->PushClipRect(ImVec2(clip.x, clip.y), ImVec2(clip.x + clip.width, clip.y + clip.height), true);
        Season::DrawBadge(draw, position, scale, season,
                          mAnimation.Seconds(season, gSaveContext.fileNum, ImGui::GetTime()));
        draw->PopClipRect();
    }

  private:
    Season::Animation mAnimation;
};

void EnsureCurrentSeasonHud() {
    if (!CVarGetInteger(Season::kEnabledCvar, 0) || !CurrentSeasonHudHost::IsForeground()) {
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
