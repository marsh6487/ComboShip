#include "fast/resource/type/Texture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace Fast {
namespace {
struct EyePoint {
    int x, y;
};
struct EyeChart {
    uint64_t fingerprint;
    ShadowEyeLayout layout;
};

// Visible openings in the shipped Young Summer R4 and Adult Din v6 expression
// atlases. These contours store coverage only. Each model supplies its own RGB.
constexpr EyePoint kYoungOpen0[] = { { 120, 33 }, { 122, 29 }, { 129, 24 }, { 138, 23 }, { 145, 24 },
                                     { 150, 27 }, { 147, 32 }, { 141, 35 }, { 133, 37 }, { 126, 35 } };
constexpr EyePoint kYoungOpen1[] = { { 136, 75 }, { 141, 73 }, { 147, 73 }, { 150, 76 },
                                     { 149, 81 }, { 146, 85 }, { 142, 83 }, { 139, 78 } };
constexpr EyePoint kYoungHalf0[] = { { 121, 34 }, { 126, 28 }, { 134, 24 }, { 142, 24 }, { 147, 26 },
                                     { 149, 29 }, { 144, 30 }, { 138, 30 }, { 130, 32 } };
constexpr EyePoint kYoungHalf1[] = { { 136, 75 }, { 142, 74 }, { 148, 74 }, { 150, 76 },
                                     { 149, 78 }, { 142, 79 }, { 138, 77 } };
constexpr EyePoint kAdultOpen0[] = { { 212, 240 }, { 236, 206 }, { 270, 196 }, { 306, 200 }, { 346, 226 },
                                     { 382, 268 }, { 412, 324 }, { 380, 342 }, { 344, 354 }, { 302, 386 },
                                     { 278, 390 }, { 250, 360 }, { 228, 312 } };
constexpr EyePoint kAdultOpen1[] = { { 640, 250 }, { 672, 216 }, { 708, 192 }, { 746, 174 }, { 794, 164 }, { 844, 170 },
                                     { 832, 206 }, { 802, 250 }, { 772, 278 }, { 738, 286 }, { 696, 272 } };
constexpr EyePoint kAdultHalf0[] = { { 206, 258 }, { 242, 274 }, { 282, 286 }, { 322, 290 }, { 358, 302 },
                                     { 396, 326 }, { 410, 342 }, { 376, 352 }, { 342, 368 }, { 302, 380 },
                                     { 272, 376 }, { 246, 352 }, { 220, 304 } };
constexpr EyePoint kAdultHalf1[] = { { 644, 252 }, { 684, 234 }, { 722, 226 }, { 758, 220 }, { 798, 208 }, { 838, 188 },
                                     { 818, 228 }, { 792, 260 }, { 760, 282 }, { 730, 284 }, { 696, 270 } };
constexpr EyePoint kAdultSquint0[] = { { 218, 292 }, { 246, 306 }, { 284, 320 }, { 324, 322 },
                                       { 364, 320 }, { 392, 328 }, { 410, 344 }, { 376, 352 },
                                       { 334, 366 }, { 302, 380 }, { 272, 376 }, { 244, 352 } };
constexpr EyePoint kAdultSquint1[] = { { 650, 252 }, { 686, 240 }, { 728, 238 }, { 774, 230 },
                                       { 822, 204 }, { 832, 198 }, { 814, 234 }, { 784, 266 },
                                       { 754, 284 }, { 726, 282 }, { 698, 268 } };

constexpr EyeChart kEyeCharts[] = {
    { UINT64_C(1388732531891584273), ShadowEyeLayout::YoungOpen },
    { UINT64_C(1603887743509332683), ShadowEyeLayout::Closed },
    { UINT64_C(4854930765695055376), ShadowEyeLayout::AdultOpen },
    { UINT64_C(5003562395652250274), ShadowEyeLayout::YoungOpen },
    { UINT64_C(5120208820489368406), ShadowEyeLayout::YoungOpen },
    { UINT64_C(5192721119774991723), ShadowEyeLayout::YoungHalf },
    { UINT64_C(5268592311349668100), ShadowEyeLayout::YoungOpen },
    { UINT64_C(5894920486994290776), ShadowEyeLayout::AdultOpen },
    { UINT64_C(6154783836451676500), ShadowEyeLayout::AdultOpen },
    { UINT64_C(7037745234704736680), ShadowEyeLayout::YoungOpen },
    { UINT64_C(7358882693954113169), ShadowEyeLayout::AdultSquint },
    { UINT64_C(7754145466088750224), ShadowEyeLayout::YoungOpen },
    { UINT64_C(8616818922278192890), ShadowEyeLayout::AdultOpen },
    { UINT64_C(9733837815372642527), ShadowEyeLayout::AdultOpen },
    { UINT64_C(12822494294251141379), ShadowEyeLayout::YoungOpen },
    { UINT64_C(14717908289258786182), ShadowEyeLayout::AdultSquint },
    { UINT64_C(17222505113971033665), ShadowEyeLayout::AdultHalf },
    { UINT64_C(17860657974077124998), ShadowEyeLayout::Closed },
    { UINT64_C(18160022863533913655), ShadowEyeLayout::Closed },
};

using EyeContours = std::array<std::span<const EyePoint>, 2>;

EyeContours GetEyeContours(ShadowEyeLayout layout) {
    switch (layout) {
        case ShadowEyeLayout::YoungOpen:
            return { kYoungOpen0, kYoungOpen1 };
        case ShadowEyeLayout::YoungHalf:
            return { kYoungHalf0, kYoungHalf1 };
        case ShadowEyeLayout::AdultOpen:
            return { kAdultOpen0, kAdultOpen1 };
        case ShadowEyeLayout::AdultHalf:
            return { kAdultHalf0, kAdultHalf1 };
        case ShadowEyeLayout::AdultSquint:
            return { kAdultSquint0, kAdultSquint1 };
        default:
            return {};
    }
}

void PaintEyeContour(std::span<uint8_t> pixels, int width, int height, std::span<const EyePoint> points,
                     float softness) {
    if (points.empty()) {
        return;
    }
    const auto [minX, maxX] =
        std::minmax_element(points.begin(), points.end(), [](EyePoint a, EyePoint b) { return a.x < b.x; });
    const auto [minY, maxY] =
        std::minmax_element(points.begin(), points.end(), [](EyePoint a, EyePoint b) { return a.y < b.y; });
    const int padding = static_cast<int>(std::ceil(softness));
    for (int y = std::max(minY->y - padding, 0); y < std::min(maxY->y + padding, height); ++y) {
        for (int x = std::max(minX->x - padding, 0); x < std::min(maxX->x + padding, width); ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            float closest = softness * softness;
            bool inside = false;
            auto previous = points.back();
            for (const auto point : points) {
                const float dx = point.x - previous.x, dy = point.y - previous.y;
                if ((previous.y > py) != (point.y > py) && px < previous.x + dx * (py - previous.y) / dy) {
                    inside = !inside;
                }
                const float tx = px - previous.x, ty = py - previous.y;
                const float along = std::clamp((tx * dx + ty * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
                const float lx = tx - along * dx, ly = ty - along * dy;
                closest = std::min(closest, lx * lx + ly * ly);
                previous = point;
            }
            const float coverage = 0.5f + (inside ? 1.0f : -1.0f) * std::sqrt(closest) * (0.5f / softness);
            auto* pixel = pixels.data() + (static_cast<size_t>(y) * width + x) * 4;
            pixel[0] = static_cast<uint8_t>(std::lround(pixel[0] * (1.0f - coverage)));
            pixel[1] = static_cast<uint8_t>(std::lround(pixel[1] + (255 - pixel[1]) * coverage));
            pixel[2] = static_cast<uint8_t>(std::lround(pixel[2] + (255 - pixel[2]) * coverage));
        }
    }
}
} // namespace

ShadowEyeLayout FindShadowEyeLayout(std::span<const uint8_t> rgba, uint16_t width, uint16_t height) {
    if (height != 512 || (width != 512 && width != 1024)) {
        return ShadowEyeLayout::None;
    }
    uint64_t fingerprint = UINT64_C(14695981039346656037);
    for (uint8_t value : rgba) {
        fingerprint = (fingerprint ^ value) * UINT64_C(1099511628211);
    }
    for (const auto& chart : kEyeCharts) {
        if (chart.fingerprint == fingerprint) {
            return chart.layout;
        }
    }
    return ShadowEyeLayout::None;
}

std::shared_ptr<Texture> Texture::GetShadowEyeAperture() {
    if (ShadowEyeShape == ShadowEyeLayout::None) {
        return {};
    }
    std::call_once(mShadowEyeInit, [this] {
        auto copy = std::make_shared<Texture>(GetInitData());
        copy->Type = Type;
        copy->Width = Width;
        copy->Height = Height;
        copy->Flags = Flags;
        copy->HByteScale = HByteScale;
        copy->VPixelScale = VPixelScale;
        copy->ImageDataSize = ImageDataSize;
        auto pixels = std::make_unique<uint8_t[]>(ImageDataSize);
        std::memcpy(pixels.get(), ImageData, ImageDataSize);
        // Reserve cyan for coverage on this shadow-only copy. Keep the original
        // alpha and the luminance of any naturally cyan chart texels.
        for (size_t i = 0; i < ImageDataSize; i += 4) {
            auto* pixel = pixels.get() + i;
            if (std::min(pixel[1], pixel[2]) - pixel[0] > 24) {
                pixel[0] = pixel[1] = pixel[2] = (pixel[0] + static_cast<int>(pixel[1]) + pixel[2]) / 3;
            }
        }
        for (const auto points : GetEyeContours(ShadowEyeShape)) {
            PaintEyeContour({ pixels.get(), ImageDataSize }, Width, Height, points, Width == 512 ? 1.8f : 3.6f);
        }
        copy->ImageData = pixels.release();
        mShadowEyeAperture = std::move(copy);
    });
    return mShadowEyeAperture;
}

Texture::Texture() : Resource(std::shared_ptr<Ship::ResourceInitData>()) {
}

uint8_t* Texture::GetPointer() {
    return ImageData;
}

size_t Texture::GetPointerSize() {
    return ImageDataSize;
}

Texture::~Texture() {
    if (ImageData != nullptr && !mImageBuffer) {
        delete[] ImageData;
    }
}
} // namespace Fast
