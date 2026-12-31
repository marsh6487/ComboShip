#ifndef NOTIFICATION_H
#define NOTIFICATION_H
#ifdef __cplusplus

#include <string>
#include "../../../combo/hud/NotificationBannerState.h"
#include <cstdint>
#include <ship/window/gui/GuiWindow.h>
namespace Notification {

struct Options {
    uint32_t id = 0;
    const char* itemIcon = nullptr;
    std::string prefix = "";
    ImVec4 prefixColor = ImVec4(0.5f, 0.5f, 1.0f, 1.0f);
    std::string message = "";
    ImVec4 messageColor = ImVec4(0.7f, 0.7f, 0.7f, 1.0f);
    std::string suffix = "";
    ImVec4 suffixColor = ImVec4(1.0f, 0.5f, 0.5f, 1.0f);
    float remainingTime = 0.0f; // Seconds
    bool mute = false;
    ComboNotification::Kind kind = ComboNotification::Kind::Generic;
    ComboNotification::Icon icon;
    float elapsed = 0.f;
    std::array<float, 11> bars = { .19f, .28f, .37f, .50f, .65f, .77f, .65f, .50f, .37f, .28f, .19f };
};

class Window : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override{};
    void DrawElement() override{};
    void Draw() override;
    void UpdateElement() override;
};

void Emit(Options notification);
ComboNotification::Icon IconForItem(int id);
ComboNotification::Icon IconForName(int owner, const char* name, const char* fallback = nullptr);

} // namespace Notification

#endif // __cplusplus
#endif // NOTIFICATION_H
