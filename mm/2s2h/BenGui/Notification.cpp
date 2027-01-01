
#include "Notification.h"
#include "../../../combo/hud/NotificationBannerAssets.h"
#include "../../../combo/hud/HudLayoutNative.h"
#include <libultraship/bridge/uivisibilitybridge.h>
#include <fast/Fast3dGui.h>
#include "2s2h/ShipUtils.h"
#include "2s2h/Rando/StaticData/StaticData.h"
#include <libultraship/libultraship.h>
#include <ship/window/Window.h>

extern "C" {
#include "functions.h"
#include "variables.h"
}

#ifdef COMBO_BUILD
bool Combo_MmIsForeground(void);
#endif

namespace Notification {

static uint32_t nextId = 0;
static std::vector<Options> notifications = {};

ComboNotification::Icon IconForName(int owner, const char* name, const char* fallback) {
    return ComboNotification::FindIcon(1, owner, name, fallback);
}
ComboNotification::Icon IconForItem(int id) {
    const auto item = static_cast<RandoItemId>(id);
    if (!Rando::StaticData::Items.contains(item))
        return {};
    auto icon = IconForName(1, Rando::StaticData::Items.at(item).name);
    if (icon.path.empty()) {
        const auto* path = Rando::StaticData::GetIconTexturePath(item);
        if (path)
            icon = { path, 1 };
    }
    return icon;
}
void Window::Draw() {
#ifdef COMBO_BUILD
    if (!Combo_MmIsForeground() || MmHudLayout_IsEditing())
        return;
#endif
    auto gui = std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui());
    if (!gui)
        return;
    auto image = gui->GetGameImage();
    const auto* vp = ImGui::GetMainViewport();
    if (image.max.x <= image.min.x || image.max.y <= image.min.y) {
        image.min = vp->Pos;
        image.max = { vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y };
    }
    for (auto kind : { ComboNotification::Kind::Music, ComboNotification::Kind::Item }) {
        ComboNotification::Draw(
            notifications, ComboNotification::Corner(CVarGetInteger("gNotifications.Position", 3), kind),
            CVarGetFloat("gNotifications.Size", 1.8f), CVarGetFloat("gNotifications.BgOpacity", .5f),
            UiVisibility_IsHidden(),
            [&](const Options& n) { return ComboNotification::ResolveTexture(gui, n.icon, n.itemIcon, 1); }, image.min,
            image.max, CVarGetInteger(ComboNotification::OffsetX(1, kind), 0),
            CVarGetInteger(ComboNotification::OffsetY(1, kind), 0), kind,
            CVarGetInteger(ComboNotification::kItemBannerCvar, 1) != 0,
            CVarGetInteger(ComboNotification::kMusicBannerCvar, 0) != 0);
    }
}

void Window::UpdateElement() {
    for (int index = 0; index < notifications.size(); ++index) {
        auto& notification = notifications[index];

        // decrement remainingTime
        const float dt = ImGui::GetIO().DeltaTime;
        notification.remainingTime -= dt;
        notification.elapsed += dt;
        if (notification.kind == ComboNotification::Kind::Music)
            ComboNotification::StepBars(notification.bars, notification.elapsed, dt);

        // remove notification if it has expired
        if (notification.remainingTime <= 0) {
            notifications.erase(notifications.begin() + index);
            --index;
        }
    }
}

void Emit(Options notification) {
    notification.id = nextId++;
    if (notification.remainingTime == 0.0f) {
        notification.remainingTime = CVarGetFloat("gNotifications.Duration", 10.0f);
    }
    if (notification.kind == ComboNotification::Kind::Music)
        std::erase_if(notifications, [](const Options& n) { return n.kind == ComboNotification::Kind::Music; });
    notifications.push_back(notification);
    if (!notification.mute) {
        AudioSfx_PlaySfx(NA_SE_SY_METRONOME, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                         &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
    }
}

} // namespace Notification
