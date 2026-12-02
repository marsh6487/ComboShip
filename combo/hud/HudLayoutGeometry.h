#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace Combo::HudLayout {

struct Rect {
    float x;
    float y;
    float width;
    float height;

    float Right() const {
        return x + width;
    }
    float Bottom() const {
        return y + height;
    }
    bool Contains(float px, float py) const {
        return px >= x && px < Right() && py >= y && py < Bottom();
    }
    bool IsValid() const {
        return width > 0 && height > 0 && std::isfinite(x) && std::isfinite(y) && std::isfinite(Right()) &&
               std::isfinite(Bottom());
    }
};

inline Rect Intersect(const Rect& a, const Rect& b) {
    const float x = std::max(a.x, b.x);
    const float y = std::max(a.y, b.y);
    return { x, y, std::min(a.Right(), b.Right()) - x, std::min(a.Bottom(), b.Bottom()) - y };
}

inline Rect Union(const Rect& a, const Rect& b) {
    const float x = std::min(a.x, b.x);
    const float y = std::min(a.y, b.y);
    return { x, y, std::max(a.Right(), b.Right()) - x, std::max(a.Bottom(), b.Bottom()) - y };
}

// Native x=160 is the center at every aspect ratio. The displayed image
// can also be stretched relative to the framebuffer in either dimension.
class ViewportTransform {
  public:
    static std::optional<ViewportTransform> FromImage(const Rect& image, float renderAspect) {
        if (!image.IsValid() || renderAspect <= 0 || !std::isfinite(renderAspect)) {
            return std::nullopt;
        }
        const float sx = image.width / (240.0f * renderAspect);
        const float sy = image.height / 240.0f;
        if (sx <= 0 || sy <= 0 || !std::isfinite(sx)) {
            return std::nullopt;
        }
        return ViewportTransform{ image.x + image.width / 2.0f - 160.0f * sx, image.y, sx, sy };
    }

    Rect ToScreen(const Rect& native) const {
        return { x + native.x * scaleX, y + native.y * scaleY, native.width * scaleX, native.height * scaleY };
    }

    Rect ToNative(const Rect& screen) const {
        return { (screen.x - x) / scaleX, (screen.y - y) / scaleY, screen.width / scaleX, screen.height / scaleY };
    }

  private:
    ViewportTransform(float x, float y, float scaleX, float scaleY) : x(x), y(y), scaleX(scaleX), scaleY(scaleY) {
    }

    float x;
    float y;
    float scaleX;
    float scaleY;
};

inline float ClampDrag(float delta, float origin, float extent, float min, float max) {
    // Fitting elements stay inside the view. Oversize elements can be panned.
    // A previously clipped layout can move inward without jumping to the edge.
    const float first = min - origin;
    const float last = max - origin - extent;
    return std::clamp(delta, std::min({ first, last, 0.0f }), std::max({ first, last, 0.0f }));
}

inline int PositionValue(int initial, float delta, float unitsPerPixel) {
    const double value = initial + std::round(static_cast<double>(delta) * unitsPerPixel);
    return static_cast<int>(std::clamp(value, static_cast<double>(std::numeric_limits<int>::min()),
                                       static_cast<double>(std::numeric_limits<int>::max())));
}

inline float AppliedOffset(int current, int initial, float unitsPerPixel) {
    return unitsPerPixel == 0 ? 0 : static_cast<float>((static_cast<double>(current) - initial) / unitsPerPixel);
}

} // namespace Combo::HudLayout
