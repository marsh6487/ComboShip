// Run the real editor button, hit testing, release and Done in a headless game panel.
#include "tests/test_require.h"
#include "combo/hud/CurrentSeasonHudDraw.h"
#include <memory>
#include <string>
#include <unordered_map>

#define CVAR_LOW_RES_MODE "gLowResMode"
#define CVAR_PREFIX_ADVANCED_RESOLUTION "gAdvancedResolution"

static std::unordered_map<std::string, int> settings;
static int CVarGetInteger(const char* key, int fallback) {
    return settings.count(key) ? settings.at(key) : fallback;
}
static void CVarSetInteger(const char* key, int value) {
    settings[key] = value;
}

#include "combo/hud/HudLayoutPreview.h"

namespace Fast {
struct Fast3dGui;
}

namespace Ship {
struct Menu {
    bool visible = true;
    bool IsVisible() const {
        return visible;
    }
    void ToggleVisibility() {
        visible = !visible;
    }
};
struct ControlDeck {
    int blocked = 0;
    void BlockGameInput(int id) {
        REQUIRE(!blocked);
        blocked = id;
    }
    void UnblockGameInput(int id) {
        REQUIRE(blocked == id);
        blocked = 0;
    }
};
struct Window {
    std::shared_ptr<Fast::Fast3dGui> gui;
    uintptr_t fb = 0;
    bool capture = true, force = false, automatic = true;
    auto GetGui() {
        return gui;
    }
    uintptr_t GetGfxFrameBuffer() {
        return fb;
    }
    bool ShouldAutoCaptureMouse() {
        return automatic;
    }
    bool ShouldForceCursorVisibility() {
        return force;
    }
    void SetAutoCaptureMouse(bool on) {
        automatic = on;
    }
    void SetMouseCapture(bool on) {
        capture = on;
    }
    void SetForceCursorVisibility(bool on) {
        force = on;
    }
    void SetCursorVisibility(bool) {
    }
    auto GetMouseStateManager() {
        return this;
    }
    void UpdateMouseCapture() {
        capture = automatic;
    }
};
struct Context {
    std::shared_ptr<Window> window = std::make_shared<Window>();
    std::shared_ptr<ControlDeck> deck = std::make_shared<ControlDeck>();
    static Context* GetRawInstance() {
        static Context ctx;
        return &ctx;
    }
    auto GetWindow() {
        return window;
    }
    auto GetControlDeck() {
        return deck;
    }
    auto GetConsoleVariables() {
        return this;
    }
    int GetInteger(const char* key, int fallback) {
        return CVarGetInteger(key, fallback);
    }
};
} // namespace Ship

namespace Fast {
struct Interpreter {
    struct {
        uint32_t width, height;
    } mCurDimensions{ 1280, 720 }, mGameWindowViewport{ 1280, 720 };
    bool ViewportMatchesRendererResolution();
};
struct Fast3dGui {
#include "registration.inc"
    std::weak_ptr<Interpreter> mInterpreter;
    void* mGameImageOverlayOwner = nullptr;
    GameImageOverlay mGameImageOverlay = nullptr;
    Ship::Menu menu;
    int saves = 0;
    auto GetMenu() {
        return &menu;
    }
    auto GetGameOverlay() {
        return this;
    }
    void Draw() {
    }
    int GetIntegerScaleFactor() {
        return 2;
    }
    void SaveConsoleVariablesNextFrame() {
        ++saves;
    }
    void DrawGame();
};
#include "renderer.inc"
} // namespace Fast

namespace CurrentSeasonHud {
ImTextureID LoadWeatherTexture(const std::shared_ptr<Fast::Fast3dGui>&, int) {
    return reinterpret_cast<ImTextureID>(42);
}
} // namespace CurrentSeasonHud

#include "editor.inc"

using namespace Combo::HudLayout;
namespace Season = CurrentSeasonHud;

static std::optional<Element> Describe(HudLayoutId id, const Rect*) {
    if (id != HUD_LAYOUT_A) {
        return std::nullopt;
    }
    return Element{ "A", { 160, 120, 20, 20 }, { "AX", "AY", "AMode", 160, 120, 1 } };
}

int main() {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.DisplaySize = { 1500, 900 };
    io.IniFilename = nullptr;
    io.Fonts->Build();
    const auto window = Ship::Context::GetRawInstance()->GetWindow();
    const auto deck = Ship::Context::GetRawInstance()->GetControlDeck();
    const auto gui = window->gui = std::make_shared<Fast::Fast3dGui>();
    const auto renderer = std::make_shared<Fast::Interpreter>();
    gui->mInterpreter = renderer;
    Editor editor{ Describe, [] { return true; }, [] { return 1; } };

    const auto frame = [&](float x, float y, bool down) {
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, down);
        ImGui::NewFrame();
        if (gui->menu.visible) {
            ImGui::SetNextWindowPos({ 10, 10 });
            ImGui::SetNextWindowSize({ 240, 80 });
            ImGui::Begin("Menu", nullptr, ImGuiWindowFlags_NoDecoration);
            editor.DrawStartButton();
            ImGui::End();
        }
        ImGui::SetNextWindowPos({ 80, 48 });
        ImGui::SetNextWindowSize({ 1280, 720 });
        gui->DrawGame();
        ImGui::Render();
    };
    const auto click = [&](float x, float y) {
        frame(x, y, false);
        frame(x, y, true);
        frame(x, y, false);
    };
    const auto start = [&] {
        gui->menu.visible = true;
        frame(40, 26, false);
        click(40, 26);
        REQUIRE(!gui->menu.visible);
        REQUIRE(editor.IsEditing() && deck->blocked && window->force && !window->capture);
    };
    const auto drag = [&](float x, float y, float dx, float dy) {
        const int saves = gui->saves;
        frame(x, y, false);
        frame(x, y, true);
        frame(x + dx, y + dy, true);
        REQUIRE(gui->saves == saves);
        frame(x + dx, y + dy, false);
        REQUIRE(gui->saves == saves + 1);
    };
    const auto checkStopped = [&] {
        REQUIRE(!editor.IsEditing() && !gui->mGameImageOverlay && !deck->blocked);
        REQUIRE(window->automatic && window->capture && !window->force);
    };

    // Direct rendering and a native-size MSAA resolve both expose texture ID zero.
    for (const auto mode :
         { Season::DisplayOptions{ true, false }, Season::DisplayOptions{ false, true }, Season::kGraphicAndName }) {
        settings.clear();
        settings[Season::kEnabledCvar] = mode.showGraphic;
        settings[Season::kShowNameCvar] = mode.showName;
        start();
        drag(720, 150, 96, 66);
        REQUIRE(settings.at(Season::kOffsetXCvar) == 96 && settings.at(Season::kOffsetYCvar) == 66);
        drag(750, 438, 30, -15);
        REQUIRE(settings.at("AX") == 170 && settings.at("AY") == 115 && settings.at("AMode") == 1);
        click(840, 70); // Done
        checkStopped();
    }

    // The saved graphic remains draggable after reopening on a pillarboxed image.
    window->fb = 1;
    renderer->mCurDimensions = { 320, 240 };
    settings[CVAR_LOW_RES_MODE] = 1;
    start();
    drag(816, 216, -24, 12);
    REQUIRE(settings.at(Season::kOffsetXCvar) == 72 && settings.at(Season::kOffsetYCvar) == 78);
    gui->menu.visible = true;
    frame(0, 0, false);
    checkStopped();

    // An absent offscreen texture must not be mistaken for a direct render.
    start();
    window->fb = 0;
    frame(0, 0, false);
    checkStopped();
    ImGui::DestroyContext();
    std::puts("PASS game image overlay, HUD drags, season offsets, save and input release");
}
