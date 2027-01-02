#pragma once

#include "fast/FieldRainRunoff.h"
#include "fast/FieldMovingLights.h"

namespace Fast::FieldRain {
inline constexpr float Streak = 17.f, Mist = 18.f, Foreground = 19.f;
struct WeatherColumns {
    static constexpr unsigned MaxColumns = 49, Sites = 9, MaxQuads = MaxColumns * Sites, MaxForeground = 12;
    struct Column {
        int16_t x, y, z;
    };
    std::array<Column, MaxColumns> columns{};
    unsigned count = 0;
    uint32_t tick = 0;
    float rain = 0.f, lensRain = 0.f;
    uint32_t shelterStart = 0;
    bool sheltered = false, active = false;
    FieldWater::Batch batch;
    FieldWater::MovingLights moving;
    float movingStrength = 0.f, strike = 0.f;
    void Begin(unsigned flags, uint32_t now) {
        moving = {};
        movingStrength = 0.f;
        strike = float((flags & FIELD_STORM_MASK) >> FIELD_STORM_SHIFT) / 31.f;
        const bool covered = (flags & 256u) != 0;
        if (!active || now < tick || now - tick > 3) {
            sheltered = false;
            lensRain = 0.f;
        }
        rain = float(flags & 255u) / 255.f;
        if (!covered)
            lensRain = rain;
        if (covered && !sheltered)
            shelterStart = now;
        if (covered && !active)
            lensRain = 0.f;
        sheltered = covered;
        tick = now;
        active = true;
        count = 0;
    }
    float LensRain(uint32_t now, float native) const {
        if (!active || now < tick || now - tick > 3 || !sheltered)
            return native;
        return lensRain;
    }
    float LensCutoff(uint32_t now) const {
        if (!active || now < tick || now - tick > 3 || !sheltered)
            return -1.f;
        return float(shelterStart % 240000u) * .05f;
    }
    void Add(uint16_t height, uint32_t position) {
        for (unsigned i = 0; i < count; ++i) {
            if (columns[i].x == int16_t(position >> 16) && columns[i].z == int16_t(position)) {
                columns[i].y = int16_t(height);
                return;
            }
        }
        if (count < MaxColumns)
            columns[count++] = { int16_t(position >> 16), int16_t(height), int16_t(position) };
    }
    // The wet pass closes before translucent rain. Keep only complete lamps
    // for one draw, never foot contacts or a previous room's lighting.
    void Lamps(const FieldWater::Uniforms& wet, const std::array<uint8_t, 4>& fields, float sceneLight = 1.f) {
        batch.light = std::clamp(sceneLight, 1.f, 2.f);
        for (unsigned i = 0; i < 4; ++i) {
            auto& dst = batch.params;
            std::copy_n(wet.lightPosition[i], 4, dst.lightPosition[i]);
            std::copy_n(wet.lightColor[i], 3, dst.lightColor[i]);
            if (fields[i] != 7)
                dst.lightPosition[i][3] = 0.f;
        }
    }
    void ClearLamps() {
        moving = {};
        movingStrength = 0.f;
        strike = 0.f;
        batch.light = 1.f;
        for (auto& lamp : batch.params.lightPosition)
            lamp[3] = 0.f;
    }
    // Pack a small light level and spectral bias in the flat material class.
    // The zero-light class stays exactly 17, and mist keeps its own class.
    static float StreakMaterial(float illumination, float warmth) {
        const int power = int(std::clamp(illumination, 0.f, 1.f) * 15.f + .5f);
        if (!power)
            return Streak;
        const int tint = int((std::clamp(warmth / std::max(illumination, .001f), -1.f, 1.f) + 1.f) * 7.5f + .5f);
        return Streak + float(power * 16 + tint) / 640.f;
    }
    // Same hash and clock as the primary wetness shader rainStrike().
    static float DropHash(float x, float y) {
        float a = Fract(x * .1031f), b = Fract(y * .1030f), c = Fract(x * .0973f);
        const float d = a * (b + 33.33f) + b * (c + 33.33f) + c * (a + 33.33f);
        return Fract(((a + d) + (b + d)) * (c + d));
    }
    void LightAt(const Point& p, float& illumination, float& warmth) const {
        const auto& u = batch.params;
        illumination = warmth = 0.f;
        for (unsigned l = 0; l < 4; ++l) {
            const auto& pos = u.lightPosition[l];
            if (pos[3] <= 0.f)
                continue;
            const float rx = p[0] - pos[0], ry = p[1] - pos[1], rz = p[2] - pos[2];
            const float atten = std::max(0.f, 1.f - (rx * rx + ry * ry + rz * rz) / (pos[3] * pos[3]));
            const auto& rgb = u.lightColor[l];
            // Droplets predominantly scatter light coming from behind.
            const float back = -(rx * u.forwardLight[0] + ry * u.forwardLight[1] + rz * u.forwardLight[2]);
            const float phase = .68f + .65f * std::clamp(back / pos[3] + .28f, 0.f, 1.f);
            illumination += phase * atten * atten * (.3f * rgb[0] + .6f * rgb[1] + .1f * rgb[2]);
            warmth += atten * atten * (rgb[0] - rgb[2]);
        }
        for (unsigned l = 0; l < moving.count; ++l) {
            const auto& lamp = moving.entries[l];
            const auto& pos = lamp.position;
            const auto& rgb = lamp.color;
            const float rr = FieldWater::MovingLights::Distance(p.data(), pos.data());
            const float a0 = std::max(0.f, 1.f - rr / (pos[3] * pos[3]));
            const float gain = 1.6f * a0 * a0 * rgb[3] * movingStrength;
            illumination += gain * (.3f * rgb[0] + .6f * rgb[1] + .1f * rgb[2]);
            warmth += gain * (rgb[0] - rgb[2]);
        }
    }
    // A single ray can hit a narrow rail. It still intercepts rain, but it
    // must not place a whole 90-unit square of spray in the air beside it.
    // Use the existing collision samples and leave the impact clocks alone.
    bool SplashSurface(unsigned index) const {
        const auto& c = columns[index];
        if (c.y == -32768)
            return false;
        int level = 0, drops = 0;
        for (unsigned j = 0; j < count; ++j) {
            const auto& other = columns[j];
            if (!((other.x == c.x && std::abs(c.z - other.z) == 90) ||
                  (other.z == c.z && std::abs(c.x - other.x) == 90)))
                continue;
            if (std::abs(c.y - other.y) <= 24) {
                if (++level == 2)
                    return true;
            } else if (other.y < c.y) {
                ++drops;
            }
        }
        return drops < 2;
    }
    // Reserve before drawing, so an oversized drop loses only its own
    // refraction. Use the viewport as a conservative framebuffer budget.
    // The backend still validates the final clipped rectangles.
    static bool ReserveOptics(const std::array<FieldWater::Vertex, 4>& quad, const float* vp, float& remaining) {
        float left = 1.e10f, right = -1.e10f, bottom = 1.e10f, top = -1.e10f;
        for (const auto& v : quad) {
            if (!(v.clip[3] > .001f))
                return false;
            const float x = v.clip[0] / v.clip[3], y = v.clip[1] / v.clip[3];
            left = std::min(left, x);
            right = std::max(right, x);
            bottom = std::min(bottom, y);
            top = std::max(top, y);
        }
        if (right < -1.f || left > 1.f || top < -1.f || bottom > 1.f)
            return false;
        // Allow outward pixel rounding and padding on both sides.
        constexpr float extra = 2.f * (1.f + FieldWater::RainCopyPadding);
        const float cost = (.5f * vp[2] * (right - left) + extra) * (.5f * vp[3] * (top - bottom) + extra);
        if (!(cost <= remaining))
            return false;
        remaining -= cost;
        return true;
    }
    // Far rain is a sparse world volume. It never generates impacts, copies
    // scene color or casts more collision rays. The same depth test clips it
    // against player and room geometry. Fewer drops remain in the distance
    // when the near field uses most of the fixed triangle budget.
    void Background(float windX, float windY, bool flip, bool d3d, FieldWater::ReceiverScissor scissor) {
        if (sheltered || count < 14 || rain <= .075f || batch.vertices.size() >= MaxQuads * 6)
            return;
        const auto& u = batch.params;
        const float t = u.eyeTime[3];
        constexpr float pitch = 2.f, span = 12.f, radius = 15.5f;
        auto ease = [](float v) {
            v = std::clamp(v, 0.f, 1.f);
            return v * v * (3.f - 2.f * v);
        };
        const int ix = int(std::floor(u.eyeTime[0] / pitch)), iy = int(std::floor(u.eyeTime[1] / pitch));
        const int low = int(std::floor((u.eyeTime[2] - 10.f) / span));
        const int high = int(std::floor((u.eyeTime[2] + 10.f) / span));
        const float power = ease((rain - .075f) / .56f) * std::min(1.f, float(count - 7) / 42.f);
        // Uniformly interleave world cells to avoid a directional density
        // edge on wide displays. Phase is independent of the camera.
        for (int index = 0; index < 289; ++index) {
            const int tile = (index * 107) % 289;
            // Anchor visitation order to world-space residues too. At the
            // budget limit crossing a cell must not reshuffle the whole sky.
            const int x = ix - 8 + (tile % 17 + 25 - ix % 17) % 17;
            const int y = iy - 8 + (tile / 17 + 25 - iy % 17) % 17;
            const float dx = (float(x) + .5f) * pitch - u.eyeTime[0], dy = (float(y) + .5f) * pitch - u.eyeTime[1];
            const float flat = dx * dx + dy * dy;
            if (flat > 19.f * 19.f || flat < 2.25f)
                continue;
            const float ahead = dx * u.forwardLight[0] + dy * u.forwardLight[1];
            const float side = dx * u.rightX[0] + dy * u.rightX[1];
            if (ahead + 4.6f + 10.f * std::abs(u.forwardLight[2]) < std::abs(side) * u.rightX[3] - 4.6f * u.rightX[3])
                continue;
            for (int z = low; z <= high; ++z) {
                const uint32_t seed =
                    Hash(uint32_t(x) * 0x83d2e13bu ^ uint32_t(y) * 0xf3b28d65u ^ uint32_t(z) * 0x9e3779b9u);
                for (unsigned k = 0; k < 5; k++) {
                    const uint32_t id = Hash(seed + k);
                    const float live = ease((rain + .12f - Random(id + 3)) / .23f);
                    if (live < .005f)
                        continue;
                    const float size = Random(id + 7);
                    const float speed = 5.1f + 3.4f * size;
                    const float phase = Fract(t * (speed / span) + Random(id + 11));
                    const float h = (float(z) + 1.f - phase) * span, dz = h - u.eyeTime[2];
                    if (std::abs(dz) >= 10.f)
                        continue;
                    const float fall = (phase - .5f) * span / speed;
                    const float vx = windX + .15f * (size - .5f), vy = windY + .15f * (Random(id + 1) - .5f);
                    Point p{ (float(x) + Random(id + 13)) * pitch + vx * fall,
                             (float(y) + Random(id + 17)) * pitch + vy * fall, h };
                    Point delta{ p[0] - u.eyeTime[0], p[1] - u.eyeTime[1], dz };
                    const float depth = Dot(delta, u.forwardLight);
                    if (depth < 3.9f || depth >= radius ||
                        std::abs(Dot(delta, u.rightX) * u.rightX[3]) > depth + .25f ||
                        std::abs(Dot(delta, u.upY) * u.upY[3]) > depth + .25f)
                        continue;
                    const float fade = power * live * ease((depth - 3.9f) / 2.35f) * ease((radius - depth) / 5.2f) *
                                       ease((10.f - std::abs(dz)) * .45f) * ease(std::min(phase, 1.f - phase) * 9.f);
                    if (fade < .025f)
                        continue;
                    float illumination, warmth;
                    LightAt(p, illumination, warmth);
                    const float material = StreakMaterial(illumination, warmth);
                    const float width = .00228f * depth + .00105f * size;
                    const float support = std::max(width, 3.2f * depth / std::max(1.f, u.viewport[2] * u.rightX[3]));
                    const float alpha =
                        fade * (.29f + .35f * size) * (.92f + .66f * std::min(1.f, illumination)) * width / support;
                    const float length = speed * (.021f + .019f * size);
                    std::array<FieldWater::Vertex, 4> quad;
                    for (unsigned v = 0; v < 4; v++) {
                        const float across = (v == 0 || v == 3) ? -1.f : 1.f, tail = v < 2 ? 0.f : length;
                        Point q{ p[0] - tail * vx / speed, p[1] - tail * vy / speed, p[2] + tail };
                        for (unsigned j = 0; j < 3; j++)
                            q[j] += across * support * u.rightX[j];
                        quad[v] = Project(u, q, { across, v < 2 ? -1.f : 1.f, alpha }, flip, d3d);
                        quad[v].material = material;
                    }
                    Quad(batch, quad, scissor);
                    if (batch.vertices.size() >= MaxQuads * 6)
                        return;
                }
            }
        }
    }
    void Build(float wx, float wz, bool flip, bool d3d, FieldWater::ReceiverScissor scissor) {
        auto& b = batch;
        b.vertices.clear();
        b.receiverRanges.clear();
        b.rainOverlay = true;
        b.params.fog[3] = -1.f;
        // Camera() has applied the surface lighting. Also honor a native
        // flash when wetness, lamps and interactive fog are all off.
        b.params.forwardLight[3] = std::max(batch.light, 1.f + strike);
        unsigned foregroundCount = 0;
        std::array<size_t, MaxForeground> closeDrops;
        float copyBudget = b.params.viewport[2] * b.params.viewport[3] / 32.f;
        if (rain < .025f || !count)
            return;
        const auto& u = b.params;
        const float t = u.eyeTime[3];
        b.vertices.reserve(MaxQuads * 6);
        const Point right{ u.rightX[0], u.rightX[1], u.rightX[2] };
        const Point up{ u.upY[0], u.upY[1], u.upY[2] };
        std::array<bool, MaxColumns> splashes{};
        for (unsigned i = 0; i < count; ++i)
            splashes[i] = SplashSurface(i);
        // The two impact lattices are the ones in rainImpacts. Visit the
        // primary lattice first so heavy weather never crowds it out.
        auto ease = [](float x) {
            x = std::clamp(x, 0.f, 1.f);
            return x * x * (3.f - 2.f * x);
        };
        const float gust = .24f * std::sin(.87f * t) + .12f * std::sin(1.83f * t);
        const float windX = std::clamp(wx * .011f, -1.7f, 1.7f) + gust;
        const float windY = std::clamp(-wz * .011f, -1.7f, 1.7f) - gust * .36f;
        for (int layer = 0; layer < (rain > .38f ? 2 : 1); ++layer) {
            const bool fine = layer != 0;
            const float strength = fine ? .76f * ease((rain - .38f) / .56f) : 1.f;
            const float rate = fine ? 1.19f : 1.f;
            const float now = t * rate * .91f;
            for (unsigned i = 0; i < count; ++i) {
                const auto& c = columns[i];
                const bool receiver = c.y != -32768;
                const float floor = receiver ? c.y / 60.f : u.eyeTime[2] - 3.f;
                const float x = c.x / 60.f, y = -c.z / 60.f;
                const float dx = x - u.eyeTime[0], dy = y - u.eyeTime[1];
                if (dx * dx + dy * dy > 55.f || floor > u.eyeTime[2] + 5.f)
                    continue;
                const float sx = (fine ? (.8f * x - .6f * y) * 1.22f + 13.1f : x) * 1.58f;
                const float sy = (fine ? (.6f * x + .8f * y) * 1.22f + 4.3f : y) * 1.58f;
                // Include edge cells, then assign each actual hit to exactly
                // one column. A rotated secondary cell can span two borders.
                const float radius = fine ? 2.025f : 1.185f;
                const int left = int(std::floor(sx - radius + .32f)), rightCell = int(std::floor(sx + radius - .32f));
                const int low = int(std::floor(sy - radius + .32f)), high = int(std::floor(sy + radius - .32f));
                for (int j = low; j <= high; ++j)
                    for (int k = left; k <= rightCell; ++k) {
                        const float cx = float(k), cy = float(j);
                        const float clock = now + DropHash(cx + 5.f, cy + 91.f);
                        const float age = Fract(clock) * 1.48f;
                        const bool mist = age < .31f;
                        if (mist && !splashes[i])
                            continue;
                        const float target = std::floor(clock) + (mist ? 0.f : 1.f);
                        const float cycle = target - 256.f * std::floor(target / 256.f);
                        const float kx = cx + cycle * 7.f, ky = cy + cycle * 19.f;
                        const float seed = DropHash(kx + 19.f, ky + 24.f);
                        const float live = ease((rain - seed + .12f) / .18f) * ease(rain / .14f);
                        if (live <= .001f)
                            continue;
                        const float a = (cx + .32f + .36f * DropHash(kx, ky)) / 1.58f;
                        const float b0 = (cy + .32f + .36f * DropHash(kx + 53.f, ky + 9.f)) / 1.58f;
                        const float px = fine ? (.8f * (a - 13.1f) + .6f * (b0 - 4.3f)) / 1.22f : a;
                        const float py = fine ? (-.6f * (a - 13.1f) + .8f * (b0 - 4.3f)) / 1.22f : b0;
                        if (px < x - .75f || px >= x + .75f || py < y - .75f || py >= y + .75f)
                            continue;
                        const float size = DropHash(kx + 3.f, ky + 61.f);
                        const float flight = (1.f - Fract(clock)) / (.91f * rate);
                        const float speed = fine ? 4.2f + 2.3f * size : 5.4f + 3.5f * size;
                        const float vx = windX + (.22f * seed - .11f), vy = windY + .14f * (size - .5f);
                        const float life = age / .31f;
                        const float rise = (.06f + .065f * size) * life * (2.f - life);
                        Point p = mist ? Point{ px + vx * .055f * life, py + vy * .055f * life, floor + .018f + rise }
                                       : Point{ px - vx * flight, py - vy * flight, floor + speed * flight };
                        Point delta{ p[0] - u.eyeTime[0], p[1] - u.eyeTime[1], p[2] - u.eyeTime[2] };
                        const float depth = Dot(delta, u.forwardLight);
                        if (depth < .48f || depth >= 10.f ||
                            std::abs(Dot(delta, u.rightX) * u.rightX[3]) > depth + .55f ||
                            std::abs(Dot(delta, u.upY) * u.upY[3]) > depth + .55f)
                            continue;
                        const float nearFade = ease((depth - .48f) / .76f);
                        const float fade = nearFade * ease((10.f - depth) / 5.5f) * strength * live;
                        // Maximum possible light multiplier is 1.58, and
                        // neither opacity profile can exceed 0.72. Reject
                        // invisible candidates before quad/lighting work.
                        if (fade * 1.58f * .72f < .006f)
                            continue;
                        // A short exposure integrates along velocity. Limit the
                        // screen footprint of defocused drops close to the eye.
                        const float blur = 1.f - ease((depth - .6f) / 1.6f);
                        const float opticalWidth =
                            mist ? .044f + life * (.11f + .06f * size)
                                 : (.00118f + .00208f * size + .00205f * depth) * (1.f + .54f * blur);
                        // Pad only the streak footprint to cover subpixel centers. Scale
                        // its opacity inversely so padding does not add rain energy.
                        const float pixelSupport = 3.2f * depth / std::max(1.f, u.viewport[2] * u.rightX[3]);
                        // Upgrade only a bounded set of existing close drops. No new
                        // sites, draw calls, flight timing or splash receivers.
                        const unsigned detail = !mist && foregroundCount < MaxForeground && size > .40f
                                                    ? unsigned(7.f * ease((2.6f - depth) / 1.35f) + .5f)
                                                    : 0;
                        const float nearDetail = float(detail) / 7.f;
                        const float wide = opticalWidth + nearDetail * (.0063f + .0048f * size);
                        const float width = mist ? opticalWidth : std::max(wide, pixelSupport);
                        const float length =
                            mist ? .038f + .085f * life : speed * (.019f + .018f * size + .002f * blur) * (1.f - .43f * nearDetail);
                        const float flash = .5f + .5f * std::sin(seed * 31.f + 2.8f * p[2] + t * 2.3f);
                        // Resolve nearby point lighting once per visible drop.
                        // Fractional class carries illumination and warmth without an extra stream.
                        float illumination, warmth;
                        LightAt(p, illumination, warmth);
                        const float opacity = fade * (1.f + .58f * std::min(illumination, 1.f)) *
                                              (mist ? (.49f + .23f * size) * (1.f - ease(life))
                                                    : (.25f + .29f * size + .18f * flash) * (1.f - .49f * blur) *
                                                          ease((age - .31f) / .14f));
                        if (opacity < .006f)
                            continue;
                        if (b.vertices.size() >= MaxQuads * 6)
                            return;
                        // Retain the original visibility cutoff so extra glints
                        // cannot admit another site at the expense of far rain.
                        const float shaped = fade * (1.f + .58f * std::min(illumination, 1.f)) *
                                             (.29f + .28f * size + .15f * flash) * (1.f - .32f * blur) *
                                             ease((age - .31f) / .14f);
                        const float alpha = mist ? opacity : shaped * wide / width;
                        float material = mist ? Mist + .5f * life : StreakMaterial(illumination, warmth);
                        if (detail) {
                            const unsigned lightCode = unsigned((material - Streak) * 640.f + .5f);
                            material = Foreground + float(detail * 256 + lightCode) / 4096.f;
                            closeDrops[foregroundCount++] = b.vertices.size();
                            b.params.fog[3] = -2.f; // Reuse bounded, color-only lens copies.
                        }
                        std::array<FieldWater::Vertex, 4> quad;
                        for (unsigned corner = 0; corner < 4; ++corner) {
                            const float side = (corner == 0 || corner == 3) ? -1.f : 1.f, h = corner < 2 ? -1.f : 1.f;
                            Point q = p;
                            for (unsigned m = 0; m < 3; ++m)
                                q[m] += side * width * right[m];
                            if (mist) {
                                for (unsigned m = 0; m < 3; ++m)
                                    q[m] += h * length * up[m];
                            } else {
                                const float trail = (h + 1.f) * .5f * length;
                                q[0] -= trail * vx / speed;
                                q[1] -= trail * vy / speed;
                                q[2] += trail;
                            }
                            quad[corner] = Project(u, q, { side, h, alpha }, flip, d3d);
                            quad[corner].material = material;
                        }
                        if (detail && !ReserveOptics(quad, u.viewport, copyBudget)) {
                            // [19.5,20) keeps the same packed shape and light
                            // but never samples an unreserved color rectangle.
                            for (auto& v : quad)
                                v.material += .5f;
                        }
                        Quad(b, quad, scissor);
                    }
            }
        }
        Background(windX, windY, flip, d3d, scissor);
        // Allocate every visible drop first. Spend only the remaining budget on
        // extra sections, never on replacing distant streaks or impact mist.
        auto& vertices = b.vertices;
        constexpr size_t extra = 6 * (FieldWater::RainSections - 1);
        size_t end = vertices.size();
        size_t countToSplit = std::min<size_t>(foregroundCount, (MaxQuads * 6 - end) / extra);
        if (!countToSplit)
            return;
        // One scissor covers this draw. Expand backwards to preserve blend
        // order and move each intervening run only once, within reserve().
        vertices.resize(end + extra * countToSplit);
        b.receiverRanges.back().count = vertices.size();
        for (size_t i = countToSplit; i > 0; --i) {
            const size_t first = closeDrops[i - 1];
            const std::array<FieldWater::Vertex, 4> quad{ vertices[first], vertices[first + 1],
                                                          vertices[first + 2], vertices[first + 5] };
            std::move_backward(vertices.begin() + first + 6, vertices.begin() + end, vertices.begin() + end + i * extra);
            end = first;
            size_t write = first + (i - 1) * extra;
            // Clip-space interpolation before perspective division follows
            // the flight vector. Stay within the reserved optical bounds.
            constexpr float rows[] = { -1.f, -.80f, -.52f, -.19f, 1.f };
            constexpr float widths[] = { .32f, 1.f, .94f, .64f, .21f };
            static_assert(FieldWater::RainSections == 4);
            auto sample = [&](unsigned row, float side) {
                FieldWater::Vertex out{};
                const float t = (rows[row] + 1.f) * .5f;
                const float x = side * widths[row];
                for (unsigned k = 0; k < 4; ++k) {
                    const float l = quad[0].clip[k] * (1.f - t) + quad[3].clip[k] * t;
                    const float r = quad[1].clip[k] * (1.f - t) + quad[2].clip[k] * t;
                    out.clip[k] = .5f * ((1.f - x) * l + (1.f + x) * r);
                }
                out.world[0] = x;
                out.world[1] = rows[row];
                out.world[2] = quad[0].world[2];
                out.material = quad[0].material;
                return out;
            };
            auto leftEdge = sample(0, -1.f), rightEdge = sample(0, 1.f);
            for (unsigned row = 1; row <= FieldWater::RainSections; ++row) {
                auto nextLeft = sample(row, -1.f), nextRight = sample(row, 1.f);
                for (const auto& v : { leftEdge, rightEdge, nextRight, leftEdge, nextRight, nextLeft })
                    vertices[write++] = v;
                leftEdge = nextLeft;
                rightEdge = nextRight;
            }
        }
    }
};
} // namespace Fast::FieldRain
