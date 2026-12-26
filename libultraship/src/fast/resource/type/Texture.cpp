#include "fast/resource/type/Texture.h"
#include "fast/shadow_eye_flare_mask.h"
#include "fast/hydromancer_eye_mask.h"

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
struct EyeFlowCoordinate {
    float x, y, offset;
};
enum class EyeMaskStorage {
    AtlasColor,
    AtlasColorAndAlpha,
    SpriteAlpha,
};

// Map each seasonal UV island back to the same eyelid-relative height.
// The second eye spans three islands with different chart orientations.
constexpr std::array<EyeFlowCoordinate, 4> kYoungEyeFlow = {{
    { 0.0074f, -0.0586f, 1.1654f },
    { 0.0027f, -0.0577f, 4.6765f },
    { 0.0557f, -0.0093f, -20.2604f },
    { -0.0228f, -0.0011f, 5.1608f },
}};

// Project the same outward and upward direction onto each accepted chart.
constexpr std::array<std::array<float, 2>, 4> kYoungFlareOffsets = {{
    { -15.3f, 9.0f }, { 15.3f, 13.2f }, { -9.6f, 19.4f }, { 29.9f, -1.5f },
}};
constexpr std::array<std::array<float, 2>, 2> kAdultFlareOffsets = {{
    { -118.2f, -137.8f }, { 115.9f, -102.4f },
}};

// Visible openings in the shipped Young seasonal and Adult Din v6 expression
// atlases. Young Din's second eye spans three UV islands in the head mesh.
constexpr EyePoint kYoungOpen0[] = { { 120, 33 }, { 122, 29 }, { 129, 24 }, { 138, 23 }, { 145, 24 },
                                     { 150, 27 }, { 147, 32 }, { 141, 35 }, { 133, 37 }, { 126, 35 } };
constexpr EyePoint kYoungOpen1[] = { { 136, 75 }, { 141, 73 }, { 147, 73 }, { 150, 76 },
                                     { 149, 81 }, { 146, 85 }, { 142, 83 }, { 139, 78 } };
constexpr EyePoint kYoungOpen2[] = { { 367, 5 },  { 369, 3 },  { 378, 3 },  { 380, 5 }, { 379, 11 },
                                     { 378, 16 }, { 375, 22 }, { 372, 26 }, { 370, 23 }, { 368, 17 } };
constexpr EyePoint kYoungOpen3[] = { { 213, 10 }, { 217, 12 }, { 221, 17 }, { 222, 24 },
                                     { 220, 30 }, { 217, 35 }, { 215, 33 }, { 219, 27 },
                                     { 219, 21 }, { 217, 16 } };
constexpr EyePoint kYoungHalf0[] = { { 121, 34 }, { 126, 28 }, { 134, 24 }, { 142, 24 }, { 147, 26 },
                                     { 149, 29 }, { 144, 30 }, { 138, 30 }, { 130, 32 } };
constexpr EyePoint kYoungHalf1[] = { { 136, 75 }, { 142, 74 }, { 148, 74 }, { 150, 76 },
                                     { 149, 78 }, { 142, 79 }, { 138, 77 } };
constexpr EyePoint kYoungHalf2[] = { { 370, 3 },  { 378, 3 },  { 380, 6 },  { 378, 12 }, { 376, 17 },
                                     { 372, 24 }, { 370, 21 }, { 369, 15 }, { 368, 12 }, { 369, 6 } };
constexpr EyePoint kYoungHalf3[] = { { 214, 12 }, { 217, 13 }, { 220, 16 }, { 220, 19 },
                                     { 218, 19 }, { 217, 16 }, { 214, 14 } };
// These contours share a mirrored outline in head space. The two adult
// UV charts distort that outline differently. Use their own UV coordinates
// so both eyes have the same coverage and direction of scroll.
constexpr std::array<EyeFlowCoordinate, 2> kAdultEyeFlow = {{
    { -0.002975f, 0.006950f, -0.827521f },
    {  0.002978f, 0.009391f, -4.028164f },
}};

constexpr EyePoint kAdultOpen0[] = { { 218, 245 }, { 241, 222 }, { 271, 208 }, { 301, 209 }, { 329, 229 },
                                     { 355, 253 }, { 384, 280 }, { 410, 323 }, { 384, 343 }, { 347, 358 },
                                     { 316, 374 }, { 289, 376 }, { 263, 371 }, { 241, 344 }, { 228, 299 } };
constexpr EyePoint kAdultOpen1[] = { { 838, 189 }, { 815, 170 }, { 785, 156 }, { 756, 159 }, { 727, 175 },
                                     { 700, 193 }, { 671, 214 }, { 646, 249 }, { 671, 261 }, { 708, 271 },
                                     { 740, 283 }, { 767, 283 }, { 793, 278 }, { 815, 261 }, { 829, 229 } };
constexpr EyePoint kAdultHalf0[] = { { 219, 274 }, { 242, 283 }, { 272, 296 }, { 303, 293 }, { 331, 295 },
                                     { 358, 305 }, { 384, 318 }, { 407, 335 }, { 382, 349 }, { 350, 362 },
                                     { 319, 374 }, { 287, 380 }, { 262, 373 }, { 240, 344 }, { 228, 308 } };
constexpr EyePoint kAdultHalf1[] = { { 837, 210 }, { 814, 217 }, { 784, 226 }, { 753, 223 }, { 725, 225 },
                                     { 697, 232 }, { 671, 243 }, { 649, 258 }, { 673, 265 }, { 706, 274 },
                                     { 737, 283 }, { 769, 286 }, { 794, 279 }, { 816, 261 }, { 829, 235 } };
constexpr EyePoint kAdultSquint0[] = { { 230, 308 }, { 249, 317 }, { 277, 327 }, { 305, 334 }, { 332, 331 },
                                       { 358, 329 }, { 382, 335 }, { 407, 343 }, { 380, 353 }, { 342, 365 },
                                       { 313, 384 }, { 286, 385 }, { 263, 375 }, { 242, 341 } };
constexpr EyePoint kAdultSquint1[] = { { 827, 235 }, { 806, 241 }, { 779, 247 }, { 751, 252 }, { 724, 250 },
                                       { 698, 250 }, { 673, 255 }, { 649, 263 }, { 676, 268 }, { 713, 277 },
                                       { 743, 290 }, { 770, 290 }, { 793, 281 }, { 814, 259 } };

constexpr EyeChart kEyeCharts[] = {
    { UINT64_C(957792823929976552), ShadowEyeLayout::AdultOpen },
    { UINT64_C(1388732531891584273), ShadowEyeLayout::YoungOpen },
    { UINT64_C(1534699413346971836), ShadowEyeLayout::AdultHalf },
    { UINT64_C(1603887743509332683), ShadowEyeLayout::Closed },
    { UINT64_C(4854930765695055376), ShadowEyeLayout::AdultOpen },
    { UINT64_C(5003562395652250274), ShadowEyeLayout::YoungOpen },
    { UINT64_C(5120208820489368406), ShadowEyeLayout::YoungOpen },
    { UINT64_C(5162143034679940949), ShadowEyeLayout::AdultOpen },
    { UINT64_C(5192721119774991723), ShadowEyeLayout::YoungHalf },
    { UINT64_C(5268592311349668100), ShadowEyeLayout::YoungOpen },
    { UINT64_C(5894920486994290776), ShadowEyeLayout::AdultOpen },
    { UINT64_C(6154783836451676500), ShadowEyeLayout::AdultOpen },
    { UINT64_C(7037745234704736680), ShadowEyeLayout::YoungOpen },
    { UINT64_C(7358882693954113169), ShadowEyeLayout::AdultSquint },
    { UINT64_C(7512123375714672080), ShadowEyeLayout::AdultSquint },
    { UINT64_C(7729972498448136904), ShadowEyeLayout::AdultOpen },
    { UINT64_C(7754145466088750224), ShadowEyeLayout::YoungOpen },
    { UINT64_C(8616818922278192890), ShadowEyeLayout::AdultOpen },
    { UINT64_C(9733837815372642527), ShadowEyeLayout::AdultOpen },
    { UINT64_C(9823938088482618595), ShadowEyeLayout::AdultHalf },
    { UINT64_C(10986164647381580234), ShadowEyeLayout::Closed },
    { UINT64_C(11471283358379306718), ShadowEyeLayout::Closed },
    { UINT64_C(12822494294251141379), ShadowEyeLayout::YoungOpen },
    { UINT64_C(14646846178414221765), ShadowEyeLayout::AdultOpen },
    { UINT64_C(14717908289258786182), ShadowEyeLayout::AdultSquint },
    { UINT64_C(16673162588233845453), ShadowEyeLayout::Closed },
    { UINT64_C(17222505113971033665), ShadowEyeLayout::AdultHalf },
    { UINT64_C(17672723490606810583), ShadowEyeLayout::AdultOpen },
    { UINT64_C(17860657974077124998), ShadowEyeLayout::Closed },
    { UINT64_C(18160022863533913655), ShadowEyeLayout::Closed },
};

using EyeContours = std::array<std::span<const EyePoint>, 4>;

EyeContours GetEyeContours(ShadowEyeLayout layout) {
    switch (layout) {
        case ShadowEyeLayout::YoungOpen:
            return { kYoungOpen0, kYoungOpen1, kYoungOpen2, kYoungOpen3 };
        case ShadowEyeLayout::YoungHalf:
            return { kYoungHalf0, kYoungHalf1, kYoungHalf2, kYoungHalf3 };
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
                     float softness, const EyeFlowCoordinate* flow,
                     EyeMaskStorage storage = EyeMaskStorage::AtlasColor) {
    if (points.empty()) {
        return;
    }
    const auto [minX, maxX] =
        std::minmax_element(points.begin(), points.end(), [](EyePoint a, EyePoint b) { return a.x < b.x; });
    const auto [minY, maxY] =
        std::minmax_element(points.begin(), points.end(), [](EyePoint a, EyePoint b) { return a.y < b.y; });
    constexpr float keyGreen = 255.0f;
    constexpr float flowRange = 57.0f;
    const float heightScale = 1.0f / std::max(maxY->y - minY->y, 1);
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
                const float lengthSquared = std::max(dx * dx + dy * dy, 1.0f);
                const float along = std::clamp((tx * dx + ty * dy) / lengthSquared, 0.0f, 1.0f);
                const float lx = tx - along * dx, ly = ty - along * dy;
                closest = std::min(closest, lx * lx + ly * ly);
                previous = point;
            }
            const float coverage = 0.5f + (inside ? 1.0f : -1.0f) * std::sqrt(closest) * (0.5f / softness);
            const float flowHeight = flow ? flow->x * px + flow->y * py + flow->offset
                                          : (py - minY->y) * heightScale;
            auto* pixel = pixels.data() + (static_cast<size_t>(y) * width + x) * 4;
            if (storage != EyeMaskStorage::AtlasColor) {
                pixel[3] = std::max(pixel[3], static_cast<uint8_t>(std::lround(255.0f * coverage)));
            }
            const float normalizedFlow = std::clamp(flowHeight, 0.0f, 1.0f);
            if (storage == EyeMaskStorage::SpriteAlpha) {
                pixel[2] = static_cast<uint8_t>(std::lround(255.0f * normalizedFlow));
            } else {
                // Green carries coverage. Reduce blue to encode flow without reducing coverage.
                const float keyBlue = keyGreen - flowRange * normalizedFlow;
                pixel[0] = static_cast<uint8_t>(std::lround(pixel[0] * (1.0f - coverage)));
                pixel[1] = static_cast<uint8_t>(std::lround(pixel[1] + (keyGreen - pixel[1]) * coverage));
                pixel[2] = static_cast<uint8_t>(std::lround(pixel[2] + (keyBlue - pixel[2]) * coverage));
            }
        }
    }
}

int EyeCross(EyePoint origin, EyePoint a, EyePoint b) {
    return (a.x - origin.x) * (b.y - origin.y) - (a.y - origin.y) * (b.x - origin.x);
}

// Both baseline charts store only the lower crescent of an open eye. Fit a
// shared eyelid outline around each crescent, mirrored from outer to inner
// canthus. The crescent still locates the eye for each gaze and expression.
void PaintBaselineOpenEye(std::span<uint8_t> pixels, int width, int height, int firstX, int halfWidth,
                          std::span<const EyePoint> crescent, float size) {
    constexpr std::array<std::array<float, 2>, 12> lid = {{
        { -0.63f, -0.53f }, { -0.49f, -0.73f }, { -0.27f, -0.87f }, { -0.04f, -0.91f },
        { 0.22f, -0.84f },  { 0.45f, -0.62f },  { 0.63f, -0.35f },  { 0.46f, -0.20f },
        { 0.25f, -0.08f },  { 0.02f, -0.02f },  { -0.22f, -0.08f }, { -0.47f, -0.25f },
    }};
    const auto lowerLid = std::max_element(crescent.begin(), crescent.end(),
                                           [](EyePoint a, EyePoint b) { return a.y < b.y; });
    const float center = 0.5f * (crescent.front().x + crescent.back().x);
    const float direction = firstX == 0 ? 1.0f : -1.0f;
    std::array<EyePoint, lid.size()> contour;
    for (size_t i = 0; i < contour.size(); ++i) {
        contour[i] = {
            static_cast<int>(std::lround(center + direction * size * lid[i][0])),
            static_cast<int>(std::lround(lowerLid->y + size * lid[i][1])),
        };
    }
    for (int y = 0; y < height; ++y) {
        for (int x = firstX; x < firstX + halfWidth; ++x) {
            pixels[(y * width + x) * 4 + 3] = 0;
        }
    }
    PaintEyeContour(pixels, width, height, contour, 3.5f, nullptr, EyeMaskStorage::SpriteAlpha);
    const float reach = size * 0.77f;
    PackShadowEyeFlare(pixels, width, height,
                       MakeShadowEyeFlareChart(std::span<const EyePoint>(contour), 4, -direction * reach, -reach),
                       true);
}

// Reduced expressions keep their own authored extent.
void FillBaselineEyeCutouts(std::span<uint8_t> pixels, int width, int height, bool openExpression) {
    const int halfWidth = width / 2;
    std::array<std::vector<EyePoint>, 2> outlines;
    int combinedWidth = 0;
    int visibleEyes = 0;
    for (int eye = 0; eye < 2; ++eye) {
        const int firstX = eye * halfWidth;
        auto& outline = outlines[eye];
        for (int x = firstX; x < firstX + halfWidth; ++x) {
            int top = height, bottom = -1;
            for (int y = 0; y < height; ++y) {
                if (pixels[(y * width + x) * 4 + 3] >= 128) {
                    top = std::min(top, y);
                    bottom = y;
                }
            }
            if (bottom >= top) {
                outline.push_back({ x, top });
                if (bottom > top) {
                    outline.push_back({ x, bottom });
                }
            }
        }
        if (outline.size() >= 3) {
            combinedWidth += outline.back().x - outline.front().x;
            ++visibleEyes;
        }
    }
    const float apertureSize = static_cast<float>(combinedWidth) / std::max(visibleEyes, 1);
    for (int eye = 0; eye < 2; ++eye) {
        const auto& outline = outlines[eye];
        if (outline.size() < 3) {
            continue; // Closed and wincing expressions have no glow at all.
        }
        if (openExpression) {
            PaintBaselineOpenEye(pixels, width, height, eye * halfWidth, halfWidth, outline, apertureSize);
            continue;
        }
        const int firstX = eye * halfWidth;

        std::vector<EyePoint> hull;
        const auto append = [&](EyePoint point, size_t first) {
            while (hull.size() >= first + 2 && EyeCross(hull[hull.size() - 2], hull.back(), point) <= 0) {
                hull.pop_back();
            }
            hull.push_back(point);
        };
        for (const auto point : outline) {
            append(point, 0);
        }
        const size_t lower = hull.size() - 1;
        for (size_t i = outline.size() - 1; i-- > 0;) {
            append(outline[i], lower);
        }
        hull.pop_back();
        if (hull.size() < 3) {
            continue;
        }
        const auto [left, right] =
            std::minmax_element(hull.begin(), hull.end(), [](EyePoint a, EyePoint b) { return a.x < b.x; });
        const auto [top, bottom] =
            std::minmax_element(hull.begin(), hull.end(), [](EyePoint a, EyePoint b) { return a.y < b.y; });
        const float inverseHeight = 1.0f / std::max(bottom->y - top->y, 1);
        std::vector<std::array<float, 3>> edges;
        edges.reserve(hull.size());
        auto previous = hull.back();
        for (const auto point : hull) {
            const float dx = point.x - previous.x;
            const float dy = point.y - previous.y;
            const float length = std::sqrt(dx * dx + dy * dy);
            if (length > 0.0f) {
                const float scale = 1.0f / length;
                edges.push_back({ -dy * scale, dx * scale, (dy * previous.x - dx * previous.y) * scale });
            }
            previous = point;
        }
        for (int y = top->y; y <= bottom->y; ++y) {
            for (int x = left->x; x <= right->x; ++x) {
                constexpr float feather = 4.0f;
                float distance = feather;
                for (const auto& edge : edges) {
                    distance = std::min(distance, edge[0] * x + edge[1] * y + edge[2]);
                }
                const auto fill = static_cast<uint8_t>(std::lround(std::clamp(distance / feather, 0.0f, 1.0f) * 255));
                auto& alpha = pixels[(y * width + x) * 4 + 3];
                alpha = std::max(alpha, fill);
            }
        }
        // The raw chart covers much more than the aperture. Pack its local
        // eyelid height so the glow scrolls once across it, as on seasonal eyes.
        for (int y = 0; y < height; ++y) {
            const auto flow = static_cast<uint8_t>(
                std::lround(std::clamp((y - top->y) * inverseHeight, 0.0f, 1.0f) * 255.0f));
            for (int x = firstX; x < firstX + halfWidth; ++x) {
                pixels[(y * width + x) * 4 + 2] = flow;
            }
        }
    }
}

struct ChartRegion {
    int left, top, right, bottom;
};

// These pieces of the 2K atlas sit on or immediately beside the baseline
// eyelids. The shared Hair cosmetic texture includes them in its tint mask.
constexpr ChartRegion kBaselineEyelidRegions[] = {
    { 790, 856, 825, 892 }, { 6, 924, 66, 970 },       { 271, 1227, 415, 1363 },
    { 231, 1245, 283, 1307 }, { 346, 1693, 545, 1831 }, { 357, 1825, 403, 1861 },
    // Face triangles around the brow and cheek also reference small pieces of
    // the shared hair atlas. Keep them charcoal when padding the hair charts.
    { 651, 369, 680, 395 },   { 1396, 1511, 1432, 1552 }, { 1535, 1616, 1569, 1650 },
    { 595, 1662, 621, 1688 }, { 427, 1678, 457, 1704 },   { 309, 1780, 358, 1834 },
    { 391, 1819, 424, 1851 }, { 508, 1820, 545, 1885 },   { 186, 1825, 231, 1891 },
    { 1295, 1938, 1322, 1976 },
};

// The shared head atlases contain ear skin among the hair charts. These
// exclusions follow the sampled ear triangles from the shipped Din meshes.
constexpr EyePoint kYoungBaselineEar0[] = { { 680, 886 }, { 705, 894 }, { 751, 918 }, { 787, 918 }, { 786, 952 },
                                            { 793, 956 }, { 795, 973 }, { 788, 975 }, { 772, 969 }, { 770, 980 },
                                            { 763, 982 }, { 721, 957 }, { 680, 903 } };
constexpr EyePoint kYoungBaselineEar1[] = { { 682, 1748 }, { 697, 1754 }, { 707, 1819 }, { 687, 1827 }, { 638, 1877 },
                                            { 618, 1871 }, { 617, 1862 }, { 642, 1827 }, { 633, 1831 }, { 615, 1857 },
                                            { 610, 1857 }, { 610, 1820 }, { 630, 1820 }, { 659, 1764 } };
constexpr std::array<std::span<const EyePoint>, 2> kYoungBaselineEarCharts = {
    kYoungBaselineEar0, kYoungBaselineEar1,
};

constexpr EyePoint kYoungSeasonalEar[] = { { 466, 88 }, { 471, 88 }, { 471, 94 }, { 460, 117 }, { 455, 117 },
                                           { 448, 96 }, { 448, 90 } };
constexpr std::array<std::span<const EyePoint>, 1> kYoungSeasonalEarCharts = {
    kYoungSeasonalEar,
};

constexpr EyePoint kAdultBaselineEar0[] = { { 0, 93 }, { 29, 116 }, { 13, 147 }, { 6, 145 }, { 0, 133 } };
constexpr EyePoint kAdultBaselineEar1[] = { { 195, 556 }, { 200, 556 }, { 217, 570 }, { 208, 609 }, { 214, 602 },
                                            { 221, 604 }, { 221, 625 }, { 215, 649 }, { 200, 643 }, { 207, 650 },
                                            { 205, 657 }, { 182, 660 }, { 172, 630 }, { 176, 618 }, { 172, 572 } };
constexpr EyePoint kAdultBaselineEar2[] = { { 140, 910 }, { 147, 912 }, { 145, 938 }, { 140, 946 }, { 146, 951 },
                                            { 141, 977 }, { 115, 1001 }, { 88, 1006 }, { 89, 976 }, { 81, 951 },
                                            { 95, 936 }, { 107, 940 }, { 102, 978 }, { 117, 918 } };
constexpr std::array<std::span<const EyePoint>, 3> kAdultBaselineEarCharts = {
    kAdultBaselineEar0, kAdultBaselineEar1, kAdultBaselineEar2,
};

constexpr EyePoint kAdultSeasonalEar0[] = { { 46, 468 }, { 54, 469 }, { 50, 492 }, { 45, 492 }, { 40, 480 },
                                            { 40, 474 } };
constexpr std::array<std::span<const EyePoint>, 1> kAdultSeasonalEarCharts = {
    kAdultSeasonalEar0,
};

bool IsBaselineEyelid(int x, int y) {
    return std::any_of(std::begin(kBaselineEyelidRegions), std::end(kBaselineEyelidRegions), [x, y](ChartRegion region) {
        return x >= region.left && x < region.right && y >= region.top && y < region.bottom;
    });
}

void PackBaselineHairMask(std::span<uint8_t> pixels, int width, int height) {
    constexpr uint8_t reach = 36;
    std::vector<uint8_t> distance(static_cast<size_t>(width) * height, reach);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int at = y * width + x;
            if (pixels[at * 4 + 3] >= 95 && !IsBaselineEyelid(x, y)) {
                distance[at] = 0;
            }
            if (x > 0) {
                distance[at] = std::min<int>(distance[at], distance[at - 1] + 1);
            }
            if (y > 0) {
                distance[at] = std::min<int>(distance[at], distance[at - width] + 1);
            }
        }
    }
    for (int y = height - 1; y >= 0; --y) {
        for (int x = width - 1; x >= 0; --x) {
            const int at = y * width + x;
            if (x + 1 < width) {
                distance[at] = std::min<int>(distance[at], distance[at + 1] + 1);
            }
            if (y + 1 < height) {
                distance[at] = std::min<int>(distance[at], distance[at + width] + 1);
            }
            auto* pixel = pixels.data() + at * 4;
            // Pad the hair into adjacent red atlas gutters, where otherwise
            // neighboring triangles can expose a crack in the ash-gray tint.
            const auto [low, high] = std::minmax({ pixel[0], pixel[1], pixel[2] });
            const bool gutter = pixel[0] - std::max(pixel[1], pixel[2]) > 45 && pixel[1] < 105;
            const int paddingReach = gutter ? reach : (high - low <= 25 ? 16 : 0);
            const int padding = distance[at] < paddingReach ? (paddingReach - distance[at]) * 255 / paddingReach : 0;
            const int authored = std::clamp((static_cast<int>(pixel[3]) - 4) * 3, 0, 255);
            const int coverage = std::max(authored, padding);
            const auto luma = (pixel[0] + static_cast<int>(pixel[1]) + pixel[2]) / 3;
            // Green carries albedo and blue carries shadow hair coverage.
            // Leave the raw material alpha available to the native combiner.
            pixel[0] = pixel[1] = luma;
            pixel[2] = coverage > 0 && !IsBaselineEyelid(x, y) ? coverage : 0;
        }
    }
}
std::span<const std::span<const EyePoint>> GetEarCharts(ShadowHairLayout layout) {
    switch (layout) {
        case ShadowHairLayout::YoungBaseline:
            return kYoungBaselineEarCharts;
        case ShadowHairLayout::YoungSeasonal:
            return kYoungSeasonalEarCharts;
        case ShadowHairLayout::AdultBaseline:
            return kAdultBaselineEarCharts;
        case ShadowHairLayout::AdultSeasonal:
            return kAdultSeasonalEarCharts;
        default:
            return {};
    }
}

void ClearEarChart(std::span<uint8_t> pixels, int width, std::span<const EyePoint> chart) {
    const auto [left, right] =
        std::minmax_element(chart.begin(), chart.end(), [](EyePoint a, EyePoint b) { return a.x < b.x; });
    const auto [top, bottom] =
        std::minmax_element(chart.begin(), chart.end(), [](EyePoint a, EyePoint b) { return a.y < b.y; });
    for (int y = top->y; y < bottom->y; ++y) {
        const float py = y + 0.5f;
        for (int x = left->x; x < right->x; ++x) {
            const float px = x + 0.5f;
            bool inside = false;
            auto previous = chart.back();
            for (const auto point : chart) {
                if ((previous.y > py) != (point.y > py) &&
                    px < previous.x + (point.x - previous.x) * (py - previous.y) / (point.y - previous.y)) {
                    inside = !inside;
                }
                previous = point;
            }
            if (inside) {
                pixels[(static_cast<size_t>(y) * width + x) * 4 + 2] = 0;
            }
        }
    }
}

void PackShadowHairMask(std::span<uint8_t> pixels, int width, int height, ShadowHairLayout layout) {
    if (layout == ShadowHairLayout::YoungBaseline || layout == ShadowHairLayout::None) {
        PackBaselineHairMask(pixels, width, height);
    } else {
        // The other head hair textures are ash apart from the ear charts.
        for (size_t i = 2; i < pixels.size(); i += 4) {
            pixels[i] = 255;
        }
    }
    for (const auto chart : GetEarCharts(layout)) {
        ClearEarChart(pixels, width, chart);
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

std::shared_ptr<Texture> Texture::GetShadowVariant() {
    if (ShadowEyeShape == ShadowEyeLayout::None && !HasBaselineShadowHair && !HasBaselineShadowEyes) {
        return {};
    }
    std::call_once(mShadowInit, [this] {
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
        if (HasBaselineShadowHair || HasBaselineShadowEyes) {
            if (HasBaselineShadowHair) {
                const auto init = GetInitData();
                const auto layout = init ? FindShadowHairLayout(init->Path, Width, Height) : ShadowHairLayout::None;
                PackShadowHairMask({ pixels.get(), ImageDataSize }, Width, Height, layout);
            } else {
                const auto init = GetInitData();
                const std::string_view path = init ? std::string_view(init->Path) : std::string_view{};
                const bool open = path.ends_with("/eye_open") || path.ends_with("/eye_left") ||
                                  path.ends_with("/eye_right") || path.ends_with("/eye_up") ||
                                  path.ends_with("/eye_shock");
                for (size_t i = 0; i < ImageDataSize; i += 4) {
                    pixels[i] = 0;
                }
                FillBaselineEyeCutouts({ pixels.get(), ImageDataSize }, Width, Height, open);
            }
            copy->HasBaselineShadowHair = HasBaselineShadowHair;
            copy->HasShadowEyeCutout = HasBaselineShadowEyes;
            copy->HasShadowIrisAlpha = HasBaselineShadowEyes;
            copy->ImageData = pixels.release();
            mShadowVariant = std::move(copy);
            return;
        }
        // Separate Adult v6 sprites have transparent atlas corners. Rebuild
        // their shadow alpha from the eyelids, since the native sprite cuts
        // holes for the underlying pupils. Face atlases keep their skin alpha.
        copy->HasShadowEyeCutout = Width == 1024 && ImageData[3] == 0 && ImageData[ImageDataSize - 1] == 0;
        const auto storage = copy->HasShadowEyeCutout ? EyeMaskStorage::AtlasColorAndAlpha : EyeMaskStorage::AtlasColor;
        // The Shadow Player lights the skin from its geometry. Clear the
        // color channels on this copy for the aperture, scroll and flare.
        for (size_t i = 0; i < ImageDataSize; i += 4) {
            auto* pixel = pixels.get() + i;
            pixel[0] = pixel[1] = pixel[2] = 0;
            if (copy->HasShadowEyeCutout) {
                pixel[3] = 0;
            }
        }
        const auto contours = GetEyeContours(ShadowEyeShape);
        const bool youngSeasonal = ShadowEyeShape == ShadowEyeLayout::YoungOpen ||
                                   ShadowEyeShape == ShadowEyeLayout::YoungHalf;
        for (size_t i = 0; i < contours.size() && !contours[i].empty(); ++i) {
            // Use a tighter transition on the two split eye islands. One is
            // only a few texels wide and would lose its core at 1.8 texels.
            const float softness = i < 2 ? (Width == 512 ? 1.8f : 3.6f) : 0.7f;
            PaintEyeContour({ pixels.get(), ImageDataSize }, Width, Height, contours[i], softness,
                            youngSeasonal ? &kYoungEyeFlow[i] : &kAdultEyeFlow[i], storage);
        }
        if (ShadowEyeShape == ShadowEyeLayout::YoungOpen || ShadowEyeShape == ShadowEyeLayout::AdultOpen) {
            const std::span<const std::array<float, 2>> offsets = youngSeasonal
                ? std::span<const std::array<float, 2>>(kYoungFlareOffsets)
                : std::span<const std::array<float, 2>>(kAdultFlareOffsets);
            for (size_t i = 0; i < offsets.size(); ++i) {
                const auto [dx, dy] = offsets[i];
                const int margin = Width == 1024 ? 4 : 2;
                PackShadowEyeFlare({ pixels.get(), ImageDataSize }, Width, Height,
                                   MakeShadowEyeFlareChart(contours[i], margin, dx, dy), false);
            }
        }
        copy->ImageData = pixels.release();
        mShadowVariant = std::move(copy);
    });
    return mShadowVariant;
}

std::shared_ptr<Texture> Texture::GetHydromancerEyeVariant() {
    // Only accepted eye charts or authored iris coverage. Unknown face maps
    // intentionally get the body water shader instead of a guessed eye mask.
    if (Type != TextureType::RGBA32bpp || !ImageData ||
        ImageDataSize != size_t(Width) * Height * 4 ||
        (ShadowEyeShape == ShadowEyeLayout::None && !HasBaselineShadowEyes && !HasShadowIrisAlpha)) {
        return {};
    }
    std::call_once(mHydromancerEyeInit, [this] {
        auto chart = ShadowEyeShape != ShadowEyeLayout::None || HasBaselineShadowEyes ? GetShadowVariant() : nullptr;
        if ((ShadowEyeShape != ShadowEyeLayout::None || HasBaselineShadowEyes) && !chart) return;
        auto copy = std::make_shared<Texture>(GetInitData());
        copy->Type = Type;
        copy->Width = Width;
        copy->Height = Height;
        copy->Flags = Flags;
        copy->HByteScale = HByteScale;
        copy->VPixelScale = VPixelScale;
        copy->ImageDataSize = ImageDataSize;
        auto pixels = std::make_unique<uint8_t[]>(ImageDataSize);
        const auto* mask = chart ? chart->ImageData : ImageData;
        if (!PackHydromancerEyes({pixels.get(), ImageDataSize}, {ImageData, ImageDataSize},
                                 {mask, ImageDataSize}, Width, Height,
                                 !chart || HasBaselineShadowEyes,
                                 chart && chart->HasShadowEyeCutout,
                                 ShadowEyeShape == ShadowEyeLayout::AdultOpen ||
                                     ShadowEyeShape == ShadowEyeLayout::AdultHalf ||
                                     ShadowEyeShape == ShadowEyeLayout::AdultSquint ? 18 : 0)) return;
        copy->HasHydromancerEyeMask = true;
        copy->ImageData = pixels.release();
        mHydromancerEyeVariant = std::move(copy);
    });
    return mHydromancerEyeVariant;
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
