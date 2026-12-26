#include "combo/hud/HudLayoutGeometry.h"
#include "combo/hud/CurrentSeasonHud.h"

#include <cassert>
#include <cmath>
#include <limits>

using namespace Combo::HudLayout;

namespace {

bool Near(float a, float b) {
    return std::abs(a - b) < 0.001f;
}

void CheckRect(const Rect& actual, const Rect& expected) {
    assert(Near(actual.x, expected.x));
    assert(Near(actual.y, expected.y));
    assert(Near(actual.width, expected.width));
    assert(Near(actual.height, expected.height));
}

} // namespace

int main() {
    const Rect sample{ 26, 190, 56, 16 };
    const Rect pillarboxedImage{ 160, 32, 960, 720 };
    const auto fourThree = ViewportTransform::FromImage(pillarboxedImage, 4.0f / 3.0f);
    assert(fourThree);
    CheckRect(fourThree->ToScreen(sample), { 238, 602, 168, 48 });
    CheckRect(fourThree->ToNative(fourThree->ToScreen(sample)), sample);

    const Rect wideImage{ 12, 40, 1280, 720 };
    const auto wide = ViewportTransform::FromImage(wideImage, 16.0f / 9.0f);
    assert(wide);
    CheckRect(wide->ToNative(wideImage), { -53.33333f, 0, 426.66666f, 240 });
    CheckRect(wide->ToScreen({ 160, 120, 10, 10 }), { 652, 400, 30, 30 });
    CheckRect(wide->ToNative(wide->ToScreen(sample)), sample);

    const auto stretched = ViewportTransform::FromImage(wideImage, 4.0f / 3.0f);
    assert(stretched);
    CheckRect(stretched->ToScreen(sample), { 116, 610, 224, 48 });
    assert(!ViewportTransform::FromImage({ 0, 0, 0, 20 }, 4.0f / 3.0f));
    assert(!ViewportTransform::FromImage(wideImage, 0));

    const Rect keyIcon{ 26, 190, 16, 16 };
    const Rect digits{ 42, 190, 24, 16 };
    const Rect group = Union(keyIcon, digits);
    CheckRect(group, { 26, 190, 40, 16 });
    assert(group.Contains(59, 191));
    assert(!group.Contains(66, 191));
    CheckRect(Intersect({ -30, -10, 660, 500 }, { 0, 0, 640, 480 }), { 0, 0, 630, 480 });

    assert(ClampDrag(-30, 20, 16, 0, 320) == -20);
    assert(ClampDrag(45, 290, 16, 0, 320) == 14);
    assert(ClampDrag(0, -8, 16, 0, 320) == 0);
    assert(ClampDrag(3, -8, 16, 0, 320) == 3);
    assert(ClampDrag(-90, 0, 350, 0, 320) == -30);

    assert(PositionValue(42, 0.25f, 1) == 42);
    assert(PositionValue(42, 5.5f, 1) == 48);
    assert(PositionValue(42, 5.5f, -1) == 36);
    assert(PositionValue(42, 5.5f, 0) == 42);
    assert(PositionValue(std::numeric_limits<int>::max(), 90, 1) == std::numeric_limits<int>::max());
    assert(AppliedOffset(36, 42, -1) == 6);
    assert(AppliedOffset(42, 42, 0) == 0);

    namespace Season = CurrentSeasonHud;
    const Rect clip{ 40, 26, 1280, 720 };
    for (const auto display :
         { Season::DisplayOptions{ true, false }, Season::DisplayOptions{ false, true }, Season::kGraphicAndName }) {
        const float height = display.Height();
        const auto graphic = Season::Place(720.0f, clip, 0, 0, display);
        assert(graphic);
        CheckRect(graphic->bounds, { 1236, 730 - height, 68, height });
        const auto moved = Season::Place(720.0f, clip, -26, -18, display);
        assert(moved && moved->offsetX == -26 && moved->offsetY == -18);
        CheckRect(moved->bounds, { 1210, 712 - height, 68, height });

        // The editor stores offsets in graphic units even if the game image is
        // stretched.
        const auto nativeGraphic = stretched->ToNative(graphic->bounds);
        const auto screenDrag = stretched->ToNative({ -26, -18, 0, 0 });
        const auto screenOrigin = stretched->ToNative({ 0, 0, 0, 0 });
        assert(PositionValue(0, screenDrag.x - screenOrigin.x, Season::kBoundsWidth / nativeGraphic.width) == -26);
        assert(PositionValue(0, screenDrag.y - screenOrigin.y, height / nativeGraphic.height) == -18);

        const Rect smallClip{ 8, 12, 182, 126 };
        const auto clamped = Season::Place(360.0f, smallClip, 5000, -5000, display);
        assert(clamped && Near(clamped->bounds.Right(), smallClip.Right()) && Near(clamped->bounds.y, smallClip.y));
        const auto recovered = Season::Place(360.0f, smallClip, clamped->offsetX - 4, clamped->offsetY + 4, display);
        assert(recovered && recovered->bounds.Right() < smallClip.Right() && recovered->bounds.y > smallClip.y);
    }
    const auto travel = Season::Place(720.0f, clip, 0, 0, Season::kGraphicAndName, Season::Style::Travel);
    assert(travel);
    CheckRect(travel->bounds, { 56, 94, Season::kTravelWidth, Season::kTravelHeight + 22 });
    const auto travelSmall = Season::Place(240.0f, { 0, 0, 160, 100 }, -9999, 9999,
                                          Season::kGraphicAndName, Season::Style::Travel);
    assert(travelSmall && Near(travelSmall->bounds.x, 0) && Near(travelSmall->bounds.Bottom(), 100));
    assert(!Season::Place(0.0f, clip, 0, 0, { true, false }));
    assert(!Season::Place(720.0f, { 0, 0, 0, 0 }, 0, 0, { false, true }));
    assert(!Season::Place(720.0f, clip, 0, 0, { false, false }));
}
