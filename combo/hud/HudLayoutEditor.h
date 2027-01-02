#pragma once

#include "CurrentSeasonHudDraw.h"
#include "../gui/WhatsNew.h"
#include "CurrentSeasonHudTexture.h"
#include "HudLayoutGeometry.h"
#include "HudLayoutNative.h"
#include "NotificationBannerState.h"
#include "HudLayoutPreview.h"
#include <array>
#include <fast/Fast3dGui.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/window/gui/GuiWindow.h>

namespace Combo::HudLayout {

struct Position {
    const char* xCvar;
    const char* yCvar;
    const char* modeCvar;
    int x;
    int y;
    int mode;
    float xPerPixel = 1.0f;
    float yPerPixel = 1.0f;
};

struct Element {
    const char* name;
    Rect rect;
    Position position;
};

class Editor {
  public:
    using DescribeElement = std::optional<Element> (*)(HudLayoutId, const Rect*);
    using CanEdit = bool (*)();
    using GetSeason = int (*)();

    Editor(DescribeElement describe, CanEdit canEdit, GetSeason getSeason, int host, const char* notificationPosition,
           const char* notificationSize)
        : mDescribe(describe), mCanEdit(canEdit), mGetSeason(getSeason), mHost(host),
          mNotificationPosition(notificationPosition), mNotificationSize(notificationSize) {
    }

    bool IsEditing() const {
        return mEditing;
    }

    void BeginFrame() {
        if (mEditing) {
            mLive.fill(std::nullopt);
        }
    }

    void Record(HudLayoutId id, const Rect& box) {
        if (!mEditing || id < 0 || id >= HUD_LAYOUT_COUNT || !box.IsValid()) {
            return;
        }
        auto& live = mLive[id];
        live = live ? Union(*live, box) : box;
    }

    void DrawStartButton() {
        const bool available = mCanEdit();
        ImGui::BeginDisabled(!available);
        bool pressed;
        {
            WhatsNew::Scope accent(nullptr, "Edit HUD Layout", CVarGetInteger(WhatsNew::kEnabledCvar, 1) != 0,
                                   !available);
            pressed = ImGui::Button("Edit HUD Layout");
        }
        if (pressed) {
            Start();
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip(available ? "Drag HUD elements on the game screen. Samples show when elements are absent."
                                        : "Open a save in this game to edit its HUD.");
        }
        ImGui::EndDisabled();
    }

    void Stop() {
        if (!mEditing) {
            return;
        }
        FinishDrag();
        mEditing = false;
        if (auto gui = mGui.lock()) {
            gui->ClearGameImageOverlay(this);
        }
        if (auto deck = mDeck.lock()) {
            deck->UnblockGameInput(kInputBlock);
        }
        if (auto window = mWindow.lock()) {
            window->SetForceCursorVisibility(mForceCursor);
            window->SetAutoCaptureMouse(mAutoCapture);
            window->GetMouseStateManager()->UpdateMouseCapture();
        }
        mWindow.reset();
        mGui.reset();
        mDeck.reset();
    }

  private:
    static constexpr int kInputBlock = 0x484C4454;
    using Elements = std::array<std::optional<Element>, HUD_LAYOUT_COUNT>;

    struct Drag {
        HudLayoutId id;
        Rect bounds;
        Position position;
        Rect cursor;
        int lastX;
        int lastY;
        bool changed = false;
    };

    void Start() {
        auto* context = Ship::Context::GetRawInstance();
        auto window = context ? context->GetWindow() : nullptr;
        auto gui = window ? std::dynamic_pointer_cast<Fast::Fast3dGui>(window->GetGui()) : nullptr;
        if (!gui || !gui->SetGameImageOverlay(this, [](void* owner, const Fast::Fast3dGui::GameImage& image) {
                static_cast<Editor*>(owner)->Draw(image);
            })) {
            return;
        }
        mWindow = window;
        mGui = gui;
        mDeck = context->GetControlDeck();
        mEditing = true;
        mFocus = HUD_LAYOUT_COUNT;
        BeginFrame();

        if (auto menu = gui->GetMenu(); menu && menu->IsVisible()) {
            menu->ToggleVisibility();
        }
        if (auto deck = mDeck.lock()) {
            deck->BlockGameInput(kInputBlock);
        }
        mAutoCapture = window->ShouldAutoCaptureMouse();
        mForceCursor = window->ShouldForceCursorVisibility();
        window->SetAutoCaptureMouse(false);
        window->SetMouseCapture(false);
        window->SetForceCursorVisibility(true);
        window->SetCursorVisibility(true);
    }

    void FinishDrag() {
        if (mDrag && mDrag->changed) {
            if (auto gui = mGui.lock()) {
                gui->SaveConsoleVariablesNextFrame();
            }
        }
        mDrag.reset();
    }

    void MoveDrag(const Rect& cursor, const Rect& visible) {
        auto& drag = *mDrag;
        const auto& position = drag.position;
        const float dx =
            ClampDrag(cursor.x - drag.cursor.x, drag.bounds.x, drag.bounds.width, visible.x, visible.Right());
        const float dy =
            ClampDrag(cursor.y - drag.cursor.y, drag.bounds.y, drag.bounds.height, visible.y, visible.Bottom());
        const int x = PositionValue(position.x, dx, position.xPerPixel);
        const int y = PositionValue(position.y, dy, position.yPerPixel);
        if (x == drag.lastX && y == drag.lastY) {
            return;
        }
        CVarSetInteger(position.xCvar, x);
        CVarSetInteger(position.yCvar, y);
        if (!drag.changed && position.modeCvar) {
            CVarSetInteger(position.modeCvar, position.mode);
        }
        drag.lastX = x;
        drag.lastY = y;
        drag.changed = true;
    }

    bool DrawToolbar(const Rect& clip, const Elements& entries) {
        const auto& style = ImGui::GetStyle();
        const float chrome =
            2 * (style.WindowPadding.x + style.FramePadding.x) + style.ItemSpacing.x + ImGui::CalcTextSize("Done").x;
        const float comboWidth = std::clamp(clip.width - chrome - 8.0f, 1.0f, 230.0f);
        const ImVec2 size{ comboWidth + chrome, ImGui::GetFrameHeight() + 2 * style.WindowPadding.y };
        ImGui::SetCursorScreenPos({ clip.x + std::max(0.0f, (clip.width - size.x) * 0.5f), clip.y + 6.0f });
        // A child of the game panel stays above the image when a drag focuses the panel.
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
        bool done = false;
        if (ImGui::BeginChild("HUD layout controls", size, ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            ImGui::SetNextItemWidth(comboWidth);
            const char* name = mFocus == HUD_LAYOUT_COUNT ? "All HUD elements" : entries[mFocus]->name;
            if (ImGui::BeginCombo("##Element", name)) {
                if (ImGui::Selectable("All HUD elements", mFocus == HUD_LAYOUT_COUNT)) {
                    mFocus = HUD_LAYOUT_COUNT;
                }
                for (int i = 0; i < HUD_LAYOUT_COUNT; ++i) {
                    if (entries[i] && ImGui::Selectable(entries[i]->name, mFocus == i)) {
                        mFocus = static_cast<HudLayoutId>(i);
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            done = ImGui::Button("Done");
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        return done;
    }

    bool Show(int index) const {
        return mFocus == HUD_LAYOUT_COUNT || mFocus == index;
    }

    void Draw(const Fast::Fast3dGui::GameImage& image) {
        auto gui = mGui.lock();
        auto menu = gui ? gui->GetMenu() : nullptr;
        if (!mCanEdit() || (menu && menu->IsVisible())) {
            Stop();
            return;
        }

        const Rect imageRect{ image.min.x, image.min.y, image.max.x - image.min.x, image.max.y - image.min.y };
        const auto transform = ViewportTransform::FromImage(imageRect, image.renderAspect);
        auto* draw = ImGui::GetWindowDrawList();
        const auto clipMin = draw->GetClipRectMin();
        const auto clipMax = draw->GetClipRectMax();
        const Rect clip = Intersect(imageRect, { clipMin.x, clipMin.y, clipMax.x - clipMin.x, clipMax.y - clipMin.y });
        if (!transform || !clip.IsValid()) {
            Stop();
            return;
        }

        Elements entries;
        for (int i = 0; i < HUD_LAYOUT_COUNT; ++i) {
            if (i != HUD_LAYOUT_CURRENT_SEASON && i != HUD_LAYOUT_MUSIC_NOTIFICATION &&
                i != HUD_LAYOUT_ITEM_NOTIFICATION) {
                entries[i] = mDescribe(static_cast<HudLayoutId>(i), mLive[i] ? &*mLive[i] : nullptr);
            }
        }
        namespace Season = CurrentSeasonHud;
        const bool showSeasonName = CVarGetInteger(Season::kShowNameCvar, 0);
        // Keep a draggable sample available with both HUD settings disabled.
        const Season::DisplayOptions seasonDisplay{ CVarGetInteger(Season::kEnabledCvar, 0) || !showSeasonName,
                                                    showSeasonName };
        const auto seasonStyle = Season::EffectiveStyle(CVarGetInteger(Season::kStyleCvar, 0), seasonDisplay);
        const auto seasonPlacement =
            Season::Place(imageRect.height, clip, CVarGetInteger(Season::OffsetX(seasonStyle), 0),
                          CVarGetInteger(Season::OffsetY(seasonStyle), 0), seasonDisplay, seasonStyle);
        if (seasonPlacement) {
            const auto bounds = transform->ToNative(seasonPlacement->bounds);
            entries[HUD_LAYOUT_CURRENT_SEASON] =
                Element{ Season::kLabel,
                         bounds,
                         { Season::OffsetX(seasonStyle), Season::OffsetY(seasonStyle), nullptr,
                           seasonPlacement->offsetX, seasonPlacement->offsetY, 0,
                           Season::Width(seasonStyle) / bounds.width,
                           Season::Height(seasonStyle, seasonDisplay) / bounds.height } };
        }
        const int corner = std::clamp(CVarGetInteger(mNotificationPosition, 3), 0, 3);
        const auto nativeClip = transform->ToNative(clip);
        for (auto kind : { ComboNotification::Kind::Music, ComboNotification::Kind::Item }) {
            const bool music = kind == ComboNotification::Kind::Music;
            const auto notification = ComboNotification::Place(
                clip.x, clip.y, clip.width, clip.height, ComboNotification::Corner(corner, kind),
                CVarGetFloat(mNotificationSize, 1.8f), CVarGetInteger(ComboNotification::OffsetX(mHost, kind), 0),
                CVarGetInteger(ComboNotification::OffsetY(mHost, kind), 0), kind);
            const auto notificationBounds =
                transform->ToNative({ notification.x, notification.y, notification.width, notification.height });
            if (notificationBounds.IsValid()) {
                entries[music ? HUD_LAYOUT_MUSIC_NOTIFICATION : HUD_LAYOUT_ITEM_NOTIFICATION] =
                    Element{ music ? "Soundtrack notification" : "Item notifications",
                             notificationBounds,
                             { ComboNotification::OffsetX(mHost, kind), ComboNotification::OffsetY(mHost, kind),
                               nullptr, notification.offsetX, notification.offsetY, 0, 1000.f / nativeClip.width,
                               1000.f / nativeClip.height } };
            }
        }
        if (mFocus != HUD_LAYOUT_COUNT && !entries[mFocus]) {
            mFocus = HUD_LAYOUT_COUNT;
        }
        if (DrawToolbar(clip, entries)) {
            Stop();
            return;
        }

        const auto mouse = ImGui::GetMousePos();
        const bool mouseValid = ImGui::IsMousePosValid(&mouse);
        auto hovered = HUD_LAYOUT_COUNT;
        float smallest = std::numeric_limits<float>::max();
        if (!mDrag && mouseValid && clip.Contains(mouse.x, mouse.y) && ImGui::IsWindowHovered()) {
            for (int i = 0; i < HUD_LAYOUT_COUNT; ++i) {
                if (!Show(i) || !entries[i] || !entries[i]->rect.IsValid()) {
                    continue;
                }
                const auto box = transform->ToScreen(entries[i]->rect);
                const float area = box.width * box.height;
                if (area < smallest && box.Contains(mouse.x, mouse.y)) {
                    hovered = static_cast<HudLayoutId>(i);
                    smallest = area;
                }
            }
        }

        if (mouseValid) {
            const auto cursor = transform->ToNative({ mouse.x, mouse.y, 0, 0 });
            if (hovered != HUD_LAYOUT_COUNT && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                const auto& element = *entries[hovered];
                mDrag = Drag{ hovered, element.rect, element.position, cursor, element.position.x, element.position.y };
            }
            if (mDrag && (mDrag->changed || ImGui::IsMouseDragging(ImGuiMouseButton_Left))) {
                MoveDrag(cursor, transform->ToNative(clip));
            }
        }
        if (mDrag && (!mouseValid || !ImGui::IsMouseDown(ImGuiMouseButton_Left))) {
            FinishDrag();
        }

        draw->PushClipRect({ clip.x, clip.y }, { clip.Right(), clip.Bottom() }, true);
        for (int i = 0; i < HUD_LAYOUT_COUNT; ++i) {
            if (!Show(i) || !entries[i] || !entries[i]->rect.IsValid()) {
                continue;
            }
            Rect bounds = entries[i]->rect;
            const bool active = mDrag && mDrag->id == i;
            if (active) {
                const auto& drag = *mDrag;
                bounds = drag.bounds;
                bounds.x += AppliedOffset(drag.lastX, drag.position.x, drag.position.xPerPixel);
                bounds.y += AppliedOffset(drag.lastY, drag.position.y, drag.position.yPerPixel);
            }
            const auto box = transform->ToScreen(bounds);
            const bool sample = !mLive[i];
            if (i == HUD_LAYOUT_CURRENT_SEASON) {
                int season = mGetSeason();
                if (!Season::HasGraphic(season)) {
                    season = 0;
                }
                if (seasonStyle == Season::Style::Travel) {
                    Season::DrawTravelInBounds(draw, box, season, seasonDisplay.showName);
                } else {
                    const auto texture = seasonDisplay.showGraphic ? Season::LoadWeatherTexture(mGui.lock(), season)
                                                                   : static_cast<ImTextureID>(0);
                    Season::DrawInBounds(draw, box, season, ImGui::GetTime() + Season::kEntranceSeconds, seasonDisplay,
                                         texture);
                }
            } else if (i == HUD_LAYOUT_MUSIC_NOTIFICATION || i == HUD_LAYOUT_ITEM_NOTIFICATION) {
                const bool music = i == HUD_LAYOUT_MUSIC_NOTIFICATION;
                const int rows = music ? 1 : 2;
                const float gap = music ? 0.f : box.height * 5.f / 145.f;
                const float h = (box.height - gap) / rows;
                const auto accent = music ? IM_COL32(82, 224, 240, 255) : IM_COL32(245, 209, 155, 255);
                for (int row = 0; row < rows; ++row) {
                    const float y = box.y + row * (h + gap);
                    draw->AddRectFilledMultiColor({ box.x, y }, { box.Right(), y + h },
                                                  music ? IM_COL32(3, 6, 10, 255) : IM_COL32(7, 12, 16, 235),
                                                  music ? IM_COL32(3, 6, 10, 194) : IM_COL32(7, 12, 16, 0),
                                                  music ? IM_COL32(3, 6, 10, 194) : IM_COL32(7, 12, 16, 0),
                                                  music ? IM_COL32(3, 6, 10, 255) : IM_COL32(7, 12, 16, 235));
                    draw->AddRectFilled({ box.x, y + 6 }, { box.x + 2, y + h - 6 }, accent);
                    draw->AddText({ box.x + 12, y + h * .35f }, accent, music ? "Scene soundtrack" : "Item acquired");
                }
            } else if (sample) {
                DrawPreview(*draw, static_cast<HudLayoutId>(i), box);
            }
            const bool highlighted = active || hovered == i || mFocus == i;
            const auto color = highlighted ? IM_COL32(249, 219, 133, 255) : IM_COL32(171, 215, 240, 165);
            draw->AddRect({ box.x, box.y }, { box.Right(), box.Bottom() }, color, 2.0f, 0, highlighted ? 2.0f : 1.0f);
        }
        draw->PopClipRect();
        if (hovered != HUD_LAYOUT_COUNT && !mDrag) {
            ImGui::SetTooltip("%s%s", entries[hovered]->name, mLive[hovered] ? "" : " (sample)");
        }
    }

    DescribeElement mDescribe;
    CanEdit mCanEdit;
    GetSeason mGetSeason;
    int mHost;
    const char* mNotificationPosition;
    const char* mNotificationSize;
    std::weak_ptr<Fast::Fast3dGui> mGui;
    std::weak_ptr<Ship::Window> mWindow;
    std::weak_ptr<Ship::ControlDeck> mDeck;
    std::array<std::optional<Rect>, HUD_LAYOUT_COUNT> mLive;
    std::optional<Drag> mDrag;
    HudLayoutId mFocus = HUD_LAYOUT_COUNT;
    bool mEditing = false;
    bool mAutoCapture = false;
    bool mForceCursor = false;
};

} // namespace Combo::HudLayout
