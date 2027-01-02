#include "../../combo/hud/NotificationBannerDraw.h"
#include <cassert>
#include <cstdio>
#include <imgui_internal.h>

using namespace ComboNotification;
struct Option {
    Kind kind;
    std::string prefix, message, suffix;
    ImVec4 prefixColor{ 1, 1, 1, 1 }, messageColor{ 1, 1, 1, 1 }, suffixColor{ 1, 1, 1, 1 };
    const char* itemIcon = nullptr;
    float elapsed = 1.f, remainingTime = 8.f;
    std::array<float, 11> bars{ .2f, .3f, .5f, .7f, .6f, .8f, .7f, .5f, .4f, .3f, .2f };
};

int main() {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.DisplaySize = { 1280, 720 };
    io.IniFilename = nullptr;
    io.Fonts->Build();
    io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(1));
    ImGui::NewFrame();
    std::vector<Option> entries{ { Kind::Music, "", "Scene soundtrack", "" },
                                 { Kind::Item, "", "You found", "Bow" },
                                 { Kind::Generic, "", "Game autosaved", "" } };
    int iconRequests = 0;
    auto resolver = [&](const Option& n) {
        assert(n.kind == Kind::Item);
        ++iconRequests;
        return Texture{ reinterpret_cast<ImTextureID>(42), { 32, 32 }, { 1, 1, 1, 1 } };
    };
    auto* list = ImGui::GetForegroundDrawList();
    const auto begin = list->VtxBuffer.Size;
    Draw(entries, 1, 1.8f, .5f, true, resolver, { 0, 0 }, { 1280, 720 }, 0, 0, Kind::Music, true, false);
    Draw(entries, 3, 1.8f, .5f, true, resolver, { 0, 0 }, { 1280, 720 }, 0, 0, Kind::Item, false, true);
    assert(list->VtxBuffer.Size == begin && iconRequests == 0);
    Draw(entries, 1, 1.8f, .5f, true, resolver, { 0, 0 }, { 1280, 720 }, 0, 0, Kind::Music);
    assert(list->VtxBuffer.Size > begin && iconRequests == 0);
    const auto afterMusic = list->VtxBuffer.Size;
    Draw(entries, 3, 1.8f, .5f, true, resolver, { 0, 0 }, { 1280, 720 }, -250, -200, Kind::Item);
    assert(list->VtxBuffer.Size > afterMusic && iconRequests == 1);
    bool icon = false;
    for (const auto& cmd : list->CmdBuffer)
        icon |= cmd.TextureId == reinterpret_cast<ImTextureID>(42) && cmd.ElemCount != 0;
    assert(icon);
    const auto afterItem = list->VtxBuffer.Size;
    Draw(entries, 4, 1.8f, .5f, true, resolver, { 0, 0 }, { 1280, 720 }, 0, 0, Kind::Music);
    assert(list->VtxBuffer.Size == afterItem);
    ImGui::Render();
    ImGui::DestroyContext();
    std::puts("PASS real ImGui soundtrack and item draw lists, hidden mode, "
              "actual texture submission and disabled banner");
}
