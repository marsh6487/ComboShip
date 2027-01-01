
#include "Notification.h"
#include "soh/Enhancements/randomizer/static_data.h"
#include "../../../combo/hud/NotificationBannerAssets.h"
#include "../../../combo/hud/HudLayoutNative.h"
#include <libultraship/bridge/uivisibilitybridge.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/window/Window.h> // ComboShip: complete type for GetWindow()->GetGui()

extern "C" {
#include "functions.h"
#include "macros.h"
#include "variables.h"
}

#ifdef COMBO_BUILD
bool Combo_OotIsForeground(void);
#endif

#ifdef COMBO_BUILD
extern "C" int32_t OOT_GetReceiptIconInfoById(int32_t, CwItemIconInfo*);
#endif
namespace Notification {

static uint32_t nextId = 0;
static std::vector<Options> notifications = {};

ComboNotification::Icon IconForName(int owner, const char* name, const char* fallback) {
    return ComboNotification::FindIcon(0, owner, name, fallback);
}
ComboNotification::Icon IconForItem(int id) {
    if (id <= RG_NONE || id >= RG_MAX)
        return {};
    const auto& item = Rando::StaticData::RetrieveItem(static_cast<RandomizerGet>(id));
    if (auto icon = ComboNotification::PickupIcon(0, item.GetName().GetEnglish()); !icon.path.empty())
        return icon;
#ifdef COMBO_BUILD
    CwItemIconInfo info{};
    if (OOT_GetReceiptIconInfoById(id, &info) == 1)
        return ComboNotification::FromInfo(info, 0);
#endif
    return {};
}
void Window::Draw() {
#ifdef COMBO_BUILD
    if (!Combo_OotIsForeground() || OotHudLayout_IsEditing())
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
            notifications, ComboNotification::Corner(CVarGetInteger(CVAR_SETTING("Notifications.Position"), 3), kind),
            CVarGetFloat(CVAR_SETTING("Notifications.Size"), 1.8f),
            CVarGetFloat(CVAR_SETTING("Notifications.BgOpacity"), .5f), UiVisibility_IsHidden(),
            [&](const Options& n) { return ComboNotification::ResolveTexture(gui, n.icon, n.itemIcon, 0); }, image.min,
            image.max, CVarGetInteger(ComboNotification::OffsetX(0, kind), 0),
            CVarGetInteger(ComboNotification::OffsetY(0, kind), 0), kind,
            CVarGetInteger(ComboNotification::kItemBannerCvar, 1) != 0,
            CVarGetInteger(ComboNotification::kMusicBannerCvar, 0) != 0);
    }
}

void Window::UpdateElement() {
    for (size_t index = 0; index < notifications.size(); ++index) {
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
        notification.remainingTime = CVarGetFloat(CVAR_SETTING("Notifications.Duration"), 10.0f);
    }
    if (notification.kind == ComboNotification::Kind::Music)
        std::erase_if(notifications, [](const Options& n) { return n.kind == ComboNotification::Kind::Music; });
    notifications.push_back(notification);
    if (!notification.mute && !CVarGetInteger(CVAR_SETTING("Notifications.Mute"), 0)) {
        Audio_PlaySfxGeneral(NA_SE_SY_METRONOME, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                             &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
    }
}

} // namespace Notification
