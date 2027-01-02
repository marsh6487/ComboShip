#pragma once

// Shared geometry and readback assertions for the Windows WARP and native
// GL passes. This is a generic scene, not game assets or a gameplay capture.
#include "fast/FieldWetness.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <utility>
#include <stdexcept>
#include <vector>

namespace ThirdPersonReceiver {
using Fast::FieldWater::Batch;
using Fast::FieldWater::Vertex;
#ifdef COMBOSHIP_RECEIVER_HD
inline constexpr int Width = 1920, Height = 1080;
#else
inline constexpr int Width = 320, Height = 180;
#endif
inline constexpr float Sy = 1.55f, Sx = Sy * Height / Width;
inline constexpr float Pitch = 0.5235987756f; // exactly 30 degrees
inline constexpr float PlayerY = 0.f;
inline constexpr std::array<float, 4> GroundColor{ .51f, .48f, .39f, 1.f };
inline constexpr std::array<float, 4> PlayerColor{ .90f, .18f, .14f, 1.f };

struct Pose {
    float x, y, z, nearPlane;
    const char* name;
};
inline constexpr Pose Poses[] = {
#ifdef COMBOSHIP_RECEIVER_HD
    // Small world-space pixel footprints expose resolution-dependent normals.
    {0.f, -1.90f, 1.90f, 10.f / 60.f, "30deg-HD"},
    {0.f, -1.15f, 1.15f, 10.f / 60.f, "30deg-close"},
#else
    {0.f, -2.50f, 2.50f, 10.f / 60.f, "30deg-normal"},
    {.65f, -3.00f, 3.00f, 10.f / 60.f, "30deg-moved"},
    // Separate stress case: the near plane crosses the foreground. Native
    // Fast3D depth clamp preserves it; this is not the usual game near plane.
    {0.f, -2.50f, 2.50f, 2.7f, "30deg-near-crossing"},
#endif
};

struct Scene {
    Batch receiver;
    std::vector<Vertex> ground, substrate, player;
};

inline Scene Build(Pose pose, float material, bool d3d) {
    const float fy = std::cos(Pitch), fz = -std::sin(Pitch);
    const float uy = -fz, uz = fy, farPlane = 190.f;
    const float A = (farPlane + pose.nearPlane) / (farPlane - pose.nearPlane);
    const float B = -2.f * farPlane * pose.nearPlane / (farPlane - pose.nearPlane);
    Scene scene;
    auto& b = scene.receiver;
    // Exactly the native matrix decomposition and clip-space conversion.
    // Engine coordinates are east/up/south, shader east/north/up.
    float p[4][4]{};
    p[0][0] = Sx;
    p[1][1] = Sy * uz;
    p[2][1] = -Sy * uy;
    p[1][3] = fz;
    p[2][3] = -fy;
    p[3][0] = -60.f * Sx * pose.x;
    p[3][1] = -60.f * Sy * (pose.y * uy + pose.z * uz);
    p[3][3] = -60.f * (pose.y * fy + pose.z * fz);
    for (int i = 0; i < 4; ++i)
        p[i][2] = A * p[i][3];
    p[3][2] += B * 60.f;
    struct Rect {
        int x, y, width, height;
    } viewport{ 0, 0, Width, Height };
    struct Color {
        int r, g, b;
    } fog{ 90, 105, 120 };
    struct V {
        float x, y, z, w, wx, wy, wz;
    };
    auto vertex = [&](float x, float y, float z) {
        const float w = (y - pose.y) * fy + (z - pose.z) * fz;
        return V{ (x - pose.x) * Sx * 60.f,
                  ((y - pose.y) * uy + (z - pose.z) * uz) * Sy * 60.f,
                  (A * w + B) * 60.f,
                  w * 60.f,
                  x * 60.f,
                  z * 60.f,
                  -y * 60.f };
    };
    auto pack = [&](const std::vector<V>& input, float kind) {
        Batch native;
        for (const V& v : input)
            native.Add(v, false, d3d, kind);
        return std::move(native.vertices);
    };
    auto floor = [&](float z) {
        // Ground continuous from BEHIND the camera to far past player.
        // Use strips crossing eye/near plane and the player plane.
        std::vector<V> out;
        constexpr float ys[] = { -18.f, -6.f, -3.f, -1.f, 0.f, 3.f, 12.f, 60.f };
        for (size_t i = 1; i < std::size(ys); ++i) {
            float a = ys[i - 1], c = ys[i];
            out.insert(out.end(), { vertex(-36.f, a, z), vertex(36.f, a, z), vertex(36.f, c, z), vertex(-36.f, a, z),
                                    vertex(36.f, c, z), vertex(-36.f, c, z) });
        }
        return out;
    };
    auto ground = floor(0.f);
    if (material == 10.f) {
      // Tall vertical building face rises above the camera.
      ground = {vertex(-12.f, 2.5f, -.3f), vertex(12.f, 2.5f, -.3f),
                vertex(12.f, 2.5f, 8.f),   vertex(-12.f, 2.5f, -.3f),
                vertex(12.f, 2.5f, 8.f),   vertex(-12.f, 2.5f, 8.f)};
    } else if (material == 11.f) {
      // Shallow exposed roof: normal.y > .7, but its texture identity
      // must keep it film-only. The upper part exceeds the camera height.
      const auto a = vertex(-12.f, -1.4f, .7f - .45f * 1.4f),
                 c = vertex(12.f, -1.4f, .7f - .45f * 1.4f);
      const auto d = vertex(12.f, 10.f, 5.2f), e = vertex(-12.f, 10.f, 5.2f);
      ground = {a, c, d, a, d, e};
    }
    // Normal scene draws are independent of receiver selection. If the
    // production capture drops a triangle, it remains visible native floor.
    scene.ground = pack(ground, material);
    if (material == 4.f)
        scene.substrate = pack(floor(-.18f), material);
    scene.player =
        pack({vertex(-.33f, PlayerY, 0.f), vertex(.33f, PlayerY, 0.f),
              vertex(.33f, PlayerY, 1.25f), vertex(-.33f, PlayerY, 0.f),
              vertex(.33f, PlayerY, 1.25f), vertex(-.33f, PlayerY, 1.25f)},
             20.f);
    if (material == 2.f || material == 6.f || material == 10.f ||
        material == 11.f) {
      // Exercise actual Clock Town and authored cavern capture methods,
      // not just manually labeled vertices sent straight into the shader.
      Fast::FieldWetness::Capture capture;
      capture.Begin(uint16_t(255u | (204u << 8)), 0);
      const unsigned mode = material == 6.f ? 4u : 1u;
      capture.Floor(mode, 0);
      const auto kind = Fast::FieldWetness::Material(
          material == 2.f    ? "@mm:scenes/nonmq/Z2_TOWN/paving_fixture"
          : material == 10.f ? "@mm:scenes/nonmq/Z2_TOWN/wood_wall"
          : material == 11.f
              ? "@mm:scenes/nonmq/Z2_TOWN/roof_tile"
              : "scenes/nonmq/ice_doukutu_scene/cor_ice_cavern_wolfos_floor",
          mode);
      if (kind != unsigned(material))
        throw std::runtime_error("fixture material routing rejected");
      for (size_t i = 0; i < ground.size(); i += 3) {
        const auto &a = ground[i];
        const auto &c = ground[i + 1];
        const auto &d = ground[i + 2];
        if (capture.Eligible(a, c, d, kind) &&
            capture.Camera(p, 1.f, viewport, fog))
          capture.Add(a, c, d, kind, false, d3d);
      }
      capture.End();
      if (!capture.Ready())
        throw std::runtime_error("native wet/ice capture not ready");
      b = std::move(capture.batch);
    } else {
      b.Begin(FIELD_SURFACE_ACTOR | FIELD_SURFACE_ICE | FIELD_SURFACE_ONLY |
                  512u | 205u,
              0, 0.f);
      if (!b.Camera(p, 1.f, viewport, fog))
        throw std::runtime_error("ice camera decomposition failed");
      for (size_t i = 0; i < ground.size(); i += 3) {
        const auto &a = ground[i];
        const auto &c = ground[i + 1];
        const auto &d = ground[i + 2];
        const float kind =
            b.Material(a, c, d, false, true, "ice_fixture", false);
        if (kind == 4.f) {
          b.Add(a, false, d3d, kind);
          b.Add(c, false, d3d, kind);
          b.Add(d, false, d3d, kind);
        }
      }
    }
    if (std::abs(b.params.eyeTime[0] - pose.x) > .001f || std::abs(b.params.eyeTime[1] - pose.y) > .001f ||
        std::abs(b.params.eyeTime[2] - pose.z) > .001f)
        throw std::runtime_error("wrong reconstructed third-person eye");
    if (b.vertices.size() != scene.ground.size())
        throw std::runtime_error("receiver omitted native ground triangles");
    return scene;
}

inline const unsigned char* Pixel(const std::vector<unsigned char>& rgba, int x, int y, bool topLeft) {
    return rgba.data() + 4 * ((topLeft ? y : Height - 1 - y) * Width + x);
}

inline unsigned Delta(const unsigned char* a, const unsigned char* b) {
    unsigned d = 0;
    for (int c = 0; c < 3; ++c)
        d = std::max(d, unsigned(std::abs(int(a[c]) - int(b[c]))));
    return d;
}

// Actual native and replay render on the same architectural geometry.
// With physically wet material held constant, rain/time/contact cannot
// change a single color sample. The original opaque marker stays untouched.
inline bool ValidateArchitecture(const char *backend, float material,
                                 const std::vector<unsigned char> &before,
                                 const std::vector<unsigned char> &wet,
                                 const std::vector<unsigned char> &clear,
                                 const std::vector<unsigned char> &dry,
                                 const std::vector<unsigned char> &contact) {
  unsigned surface = 0, affected = 0, rainChanges = 0, leaks = 0, dryDamage = 0, otherDamage = 0;
  for (size_t i = 0; i < before.size(); i += 4) {
    const auto *b = before.data() + i;
    const auto *w = wet.data() + i;
    if (std::abs(int(b[0]) - 130) <= 1 && std::abs(int(b[1]) - 122) <= 1 &&
        std::abs(int(b[2]) - 99) <= 1) {
      ++surface;
      affected += Delta(b, w) > 3;
      rainChanges += Delta(w, clear.data() + i) > 1;
      leaks += Delta(w, contact.data() + i) > 1;
      dryDamage += Delta(b, dry.data() + i) > 1;
    } else {
      otherDamage += Delta(b, w) > 1;
    }
  }
  const bool ok = surface > 1000 && affected * 100 >= surface * 95 && rainChanges > 10 && !leaks &&
                  !dryDamage && !otherDamage;
  std::printf("%s %s architecture mat %.0f: %u/%u affected, %u rain changes, %u "
              "contact leaks, %u dry changes, %u other changes\n",
              ok ? "PASS" : "FAIL", backend, material, affected, surface, rainChanges, leaks,
              dryDamage, otherDamage);
  return ok;
}

// Convert each pixel row to a ground intersection. The player's feet
// project about 71% down the image (as in the reported screenshot).
// Four screen bands subdivide *only* visible foreground ground, not sky or
// the area beyond the character. The fifth is the ground just ahead.
inline int Band(Pose pose, int y) {
    const float fy = std::cos(Pitch), fz = -std::sin(Pitch), uy = -fz, uz = fy;
    const float ndcY = 1.f - 2.f * (float(y) + .5f) / Height;
    const float rayZ = fz + uz * ndcY / Sy;
    if (rayZ >= -.0001f)
        return -1;
    const float distance = -pose.z / rayZ;
    const float groundY = pose.y + distance * (fy + uy * ndcY / Sy);
    const float t = (groundY - pose.y) / (PlayerY - pose.y);
    const float feetD = (PlayerY - pose.y) * fy - pose.z * fz;
    const float feetNdc = ((PlayerY - pose.y) * uy - pose.z * uz) * Sy / feetD;
    const float feetRow = (1.f - feetNdc) * .5f * Height;
    if (t >= 0.f && t < 1.f) {
        float fromBottom = (Height - float(y) - .5f) / (Height - feetRow);
        return std::clamp(int(fromBottom * 4.f), 0, 3);
    }
    return t >= 1.f && t < 1.6f ? 4 : -1;
}

// Check every horizontal scanline, separately from aggregate percentages:
// an entire dry banner cannot be concealed by many valid distant pixels.
inline bool Validate(const char* backend, Pose pose, float material, bool topLeft,
                     const std::vector<unsigned char>& before, const std::vector<unsigned char>& after,
                     bool report = true) {
    unsigned samples[5]{}, hits[5]{}, marker = 0, markerDamage = 0, missing = 0;
    unsigned rowCount = 0;
    unsigned maxSeamPixels = 0;
    float worstRow = 1.f;
    for (int y = 0; y < Height; ++y) {
        int band = Band(pose, y);
        unsigned n = 0, hit = 0, seam = 0;
        for (int x = 2; x < Width - 2; ++x) {
            const auto* a = Pixel(before, x, y, topLeft);
            const auto* b = Pixel(after, x, y, topLeft);
            const unsigned delta = Delta(a, b);
            if (a[0] > 210 && a[1] < 70) {
                ++marker;
                markerDamage += delta > 1;
                continue;
            }
            if (band < 0)
                continue;
            // Expected native floor is a solid opaque color even for the
            // translucent mode (same base color over its substrate).
            // Never silently ignore a missing native receiver scanline.
            if (std::abs(int(a[0]) - 130) > 1 || std::abs(int(a[1]) - 122) > 1 || std::abs(int(a[2]) - 99) > 1) {
                ++missing;
                continue;
            }
            // A flat ice sheet should never switch to wall coordinates
            // across most of a scanline. Color coverage alone misses this.
            if (Height >= 1080 && material >= 4.f && band < 4 && y + 1 < Height)
              seam += Delta(b, Pixel(after, x, y + 1, topLeft)) > 10;
            ++samples[band];
            ++n;
            if (delta > 3) {
                ++hits[band];
                ++hit;
            }
        }
        if (band >= 0 && band < 4 && n >= 20) {
          maxSeamPixels = std::max(maxSeamPixels, seam);
          ++rowCount;
          worstRow = std::min(worstRow, float(hit) / n);
        }
    }
    if (Height >= 1080 && material >= 4.f && report)
      std::printf(
          "%s %s %s ice continuity mat %.0f: peak adjacent-row jumps %u/%d\n",
          maxSeamPixels < Width / 4 ? "PASS" : "FAIL", backend, pose.name,
          material, maxSeamPixels, Width - 4);
    bool ok = maxSeamPixels < Width / 4 && marker > 20 && markerDamage == 0 &&
              missing == 0 && rowCount > 20 && worstRow >= .98f;
    for (int i = 0; i < 5; ++i)
        ok &= samples[i] > 200 && float(hits[i]) / samples[i] >= .98f;
    if (report)
        std::printf("%s %s %s mat %.0f: foreground near-to-player [%u/%u, %u/%u, %u/%u, %u/%u]; "
                    "ahead %u/%u; worst of %u foreground rows %.2f%%; marker %u unchanged/%u, missing %u\n",
                    ok ? "PASS" : "FAIL", backend, pose.name, material, hits[0], samples[0], hits[1], samples[1],
                    hits[2], samples[2], hits[3], samples[3], hits[4], samples[4], rowCount, 100.f * worstRow,
                    marker - markerDamage, marker, missing);
    std::fflush(stdout);
    return ok;
}

// Even if darkening is intact, a separate rain/reflection response must
// remain visible in each of the four near-to-player bands. Probe actual
// generated waves and native scene snapshot, not a forced puddle mask.
inline bool ValidateOptics(const char* backend, Pose pose, bool topLeft, const std::vector<unsigned char>& before,
                           const std::vector<unsigned char>& rainy, const std::vector<unsigned char>& still,
                           const std::vector<unsigned char>& alternateSky, bool report = true) {
    unsigned rain[5]{}, reflection[5]{};
    unsigned responsiveRows = 0, foregroundRows = 0;
    for (int y = 0; y < Height; ++y) {
        int band = Band(pose, y);
        if (band < 0)
            continue;
        unsigned priorRain = rain[band], priorReflection = reflection[band];
        for (int x = 2; x < Width - 2; ++x) {
            const auto* base = Pixel(before, x, y, topLeft);
            if (base[0] > 210 && base[1] < 70)
                continue;
            const auto* a = Pixel(rainy, x, y, topLeft);
            rain[band] += Delta(a, Pixel(still, x, y, topLeft)) > 2;
            reflection[band] += Delta(a, Pixel(alternateSky, x, y, topLeft)) > 2;
        }
        if (band < 4) {
          ++foregroundRows;
          responsiveRows +=
              rain[band] > priorRain && reflection[band] > priorReflection;
        }
    }
    // A real depression mask can have dry spots; require a visible
    // response in every band, not every single stone pixel.
    bool ok = Height < 1080 ||
              (foregroundRows > 0 && responsiveRows == foregroundRows);
    if (Height >= 1080 && report)
      std::printf("%s %s %s rain and reflection rows %u/%u\n",
                  ok ? "PASS" : "FAIL", backend, pose.name, responsiveRows,
                  foregroundRows);
    for (int i = 0; i < 5; ++i)
        ok &= rain[i] > 10 && reflection[i] > 10;
    if (report)
        std::printf("%s %s %s optics: rain-responsive [%u %u %u %u | %u], "
                    "environment-reflection-responsive [%u %u %u %u | %u]\n",
                    ok ? "PASS" : "FAIL", backend, pose.name, rain[0], rain[1], rain[2], rain[3], rain[4],
                    reflection[0], reflection[1], reflection[2], reflection[3], reflection[4]);
    std::fflush(stdout);
    return ok;
}

// Validate the validator on deliberately corrupted readbacks. Not a
// reproduced game defect: removing just the camera-side bands must fail
// both the material coverage and optical response checks.
inline bool RejectInjectedBanner(const char* backend, Pose pose, bool topLeft, const std::vector<unsigned char>& native,
                                 const std::vector<unsigned char>& rainy, const std::vector<unsigned char>& still,
                                 const std::vector<unsigned char>& sky) {
    auto dry = rainy, flatStill = still, flatSky = sky;
    for (int y = 0; y < Height; ++y) {
        const int band = Band(pose, y);
        if (band != 0 && band != 1)
            continue;
        const size_t start = size_t(topLeft ? y : Height - 1 - y) * Width * 4;
        std::copy_n(native.begin() + start, Width * 4, dry.begin() + start);
        std::copy_n(rainy.begin() + start, Width * 4, flatStill.begin() + start);
        std::copy_n(rainy.begin() + start, Width * 4, flatSky.begin() + start);
    }
    const bool ok = !Validate(backend, pose, 2.f, topLeft, native, dry, false) &&
                    !ValidateOptics(backend, pose, topLeft, native, rainy, flatStill, flatSky, false);
    std::printf("%s %s validator rejects injected camera-side coverage and optics loss (deliberate test-only fault)\n",
                ok ? "PASS" : "FAIL", backend);
    std::fflush(stdout);
    return ok;
}

inline void SavePpm(const char* path, const std::vector<unsigned char>& rgba, bool topLeft) {
    if (auto* f = std::fopen(path, "wb")) {
        std::fprintf(f, "P6\n%d %d\n255\n", Width, Height);
        for (int y = 0; y < Height; ++y)
            for (int x = 0; x < Width; ++x)
                std::fwrite(Pixel(rgba, x, y, topLeft), 1, 3, f);
        std::fclose(f);
    } else
        throw std::runtime_error("unable to write receiver preview");
}
} // namespace ThirdPersonReceiver
