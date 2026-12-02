#include "combo/hud/HudLayoutGeometry.h"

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
}
