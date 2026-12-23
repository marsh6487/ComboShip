#pragma once
#include <algorithm>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Fast::FieldWater {
// spot00_room_0Vtx_014828 in the translucent 014E28 list. The same vertex
// resource is used by alternate time-of-day setups. Never match by tint.
inline constexpr uint64_t SurfaceHash = 0xb9cdbe68a4388a87ULL;
struct Vertex {
    float clip[4];
    float world[3]; // east, north, up in 60-unit lengths
};
struct Uniforms {
    float eyeTime[4], rightX[4], upY[4], forwardLight[4];
    float depthMode[4], viewport[4], fog[4];
    void Target(float width, float height, bool flip) {
        depthMode[2] = 1.f / width;
        depthMode[3] = 1.f / height;
        viewport[0] = (viewport[0] + .5f * viewport[2]) / width;
        viewport[1] = (viewport[1] + .5f * viewport[3]) / height;
        if (flip) viewport[1] = 1.f - viewport[1];
        viewport[2] *= .5f / width;
        viewport[3] *= (flip ? -.5f : .5f) / height;
    }
};
static_assert(sizeof(Uniforms) == 112 && sizeof(Vertex) == 28);
struct Batch {
    Uniforms params{};
    std::vector<Vertex> vertices;
    uint64_t slots = 0;
    bool active = false;
    bool reflect = true, lightMode = false;
    float seconds = 0, light = 1;
    void Reset() { active = false; slots = 0; vertices.clear(); }
    void Begin(uint32_t flags, uint32_t tick, float interpolation) {
        Reset();
        active = true;
        lightMode = (flags & 2048) != 0;
        reflect = !lightMode && (flags & 512) != 0;
        light = std::clamp(float(flags & 511) / 205.f, .30f, 1.06f);
        if (!(flags & 1024)) seconds = (tick + std::clamp(interpolation, 0.f, 1.f)) * .05f;
    }
    void Mark(size_t start, size_t count, bool surface) {
        if (!active || !count || start >= 64 || count > 64 - start) return;
        uint64_t mask = (~uint64_t(0) >> (64-count)) << start;
        slots = (slots & ~mask) | (surface ? mask : 0);
    }
    bool Match(unsigned a, unsigned b, unsigned c) const {
        return a < 64 && b < 64 && c < 64 && ((slots >> a) & (slots >> b) & (slots >> c) & 1);
    }
    // Fast3D stores the camera in P. Recover the interpolated eye and the
    // depth relation ndcZ = A + B / viewDistance for this projection.
    template <typename Matrix, typename Rect, typename Color>
    bool Camera(const Matrix& p, float aspect, const Rect& v, const Color& fog) {
        if (v.width <= 0 || v.height <= 0) return false;
        auto dot = [&](int i, int j) { return p[0][i]*p[0][j]+p[1][i]*p[1][j]+p[2][i]*p[2][j]; };
        float sx = std::sqrt(dot(0,0)), sy = std::sqrt(dot(1,1)), sw = std::sqrt(dot(3,3));
        if (!(sx > 0 && sy > 0 && sw > 0 && aspect > 0)) return false;
        float a = dot(2,3)/(sw*sw), b = (p[3][2]-a*p[3][3])/(sw*60.f);
        if (!(b < 0 && std::isfinite(a+b+aspect+sx+sy+sw))) return false;
        for (int i=0; i<3; ++i) {
            int j = i == 0 ? 0 : 3-i;
            float sign = i == 1 ? -1.f : 1.f;
            params.rightX[i] = sign*p[j][0]/sx;
            params.upY[i] = sign*p[j][1]/sy;
            params.forwardLight[i] = sign*p[j][3]/sw;
            params.eyeTime[i] = -(params.rightX[i]*p[3][0]/sx + params.upY[i]*p[3][1]/sy +
                                  params.forwardLight[i]*p[3][3]/sw)/60.f;
            if (!std::isfinite(params.eyeTime[i])) return false;
        }
        params.eyeTime[3] = seconds;
        params.rightX[3] = sx*aspect/sw;
        params.upY[3] = sy/sw;
        params.forwardLight[3] = light;
        params.depthMode[0] = a;
        params.depthMode[1] = b;
        params.viewport[0]=float(v.x); params.viewport[1]=float(v.y);
        params.viewport[2]=float(v.width); params.viewport[3]=float(v.height);
        params.fog[0]=fog.r/255.f; params.fog[1]=fog.g/255.f; params.fog[2]=fog.b/255.f;
        params.fog[3]=lightMode ? -1.f : (reflect ? 1.f : 0.f);
        return true;
    }
    template <typename V> void Add(const V& v, bool invertY, bool d3d) {
        vertices.push_back({{v.x, invertY ? -v.y : v.y, d3d ? .5f*(v.z+v.w) : v.z, v.w},
                            {v.wx/60.f, -v.wz/60.f, v.wy/60.f}});
    }
};
// End-of-present intervals include pacing and waits. This is not a GPU timer.
// A setting, size, or scene transition starts a new sample window.
struct FrameProbe {
    static constexpr int Window = 180;
    uint32_t mode = 0, previous = 0, width = 0, height = 0, samples = 0;
    bool water = false, grass = false;
    int count = 0, waterFrames = 0, grassFrames = 0;
    uint64_t last = 0;
    double times[Window]{}, median = 0, p95 = 0, fps = 0;
    void Start() { mode = 0; water = grass = false; }
    bool Finish(uint64_t now, uint32_t w, uint32_t h, uint32_t msaa) {
        if (!mode || mode != previous || w != width || h != height || msaa != samples ||
            now <= last || now - last > 1000000000ULL) {
            count = waterFrames = grassFrames = 0;
            last = now;
            previous = mode;
            width = w; height = h; samples = msaa;
            return false;
        }
        times[count++] = double(now - last) * .000001;
        last = now;
        waterFrames += water;
        grassFrames += grass;
        if (count < Window) return false;
        std::sort(times, times+Window);
        median = .5*(times[89]+times[90]);
        p95 = times[170];
        double total = 0;
        for (auto t : times) total += t;
        fps = 1000.*Window/total;
        previous = 0;
        return true;
    }
};
} // namespace Fast::FieldWater
