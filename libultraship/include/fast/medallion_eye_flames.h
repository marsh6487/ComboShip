#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Fast::MedallionEyes {

// This capture contains no resources or texture pointers. It records the actual
// transformed, interpolated eye surface from the native display-list path.
struct Point {
    float x = 0, y = 0, z = 0;
};
constexpr Point operator+(Point a, Point b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
constexpr Point operator-(Point a, Point b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
constexpr Point operator*(Point a, float s) { return {a.x*s, a.y*s, a.z*s}; }
inline float Dot(Point a, Point b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline float Length(Point a) { return std::sqrt(Dot(a,a)); }
inline Point Normalize(Point a) { const float n=Length(a); return n>0.0001f ? a*(1.0f/n) : Point{}; }
inline Point Cross(Point a, Point b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline bool Valid(Point a) { return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z); }

struct Eye {
    Point weighted{}, lo{}, hi{};
    float weight = 0, opacity = 0;
    Point Center() const { return weight>0 ? weighted*(1.0f/weight) : Point{}; }
    float Span() const {
        const Point d=hi-lo;
        return std::max({d.x,d.y,d.z});
    }
    void Add(Point p, float w, float a) {
        if (weight==0) lo=hi=p;
        lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        weighted=weighted+p*w;
        weight+=w;
        opacity=std::max(opacity,a);
    }
};

struct Capture {
    uint8_t mode = 0;
    uint16_t examined = 0;
    std::array<Eye, 2> eyes{};
    // Adult/young Din's two native eyes are only a few world units apart.
    // Spatial grouping works for the shared face charts AND mirrored eye
    // sprites; no frozen center/UV island coordinates or character guesses.
    void Add(Point p, float w, float opacity) {
        if (!Valid(p) || !std::isfinite(w) || w<0.000001f || opacity<0.05f) return;
        float d0=eyes[0].weight ? Length(p-eyes[0].Center()) : 0;
        float d1=eyes[1].weight ? Length(p-eyes[1].Center()) : 0;
        if (!eyes[0].weight || (d0<=1.85f && !eyes[1].weight)) eyes[0].Add(p,w,opacity);
        else if (!eyes[1].weight) eyes[1].Add(p,w,opacity);
        else if (std::min(d0,d1)<=2.4f) eyes[d1<d0].Add(p,w,opacity);
        // More distant samples cannot seed another effect or elongate an eye.
    }
};

struct SampleVertex {
    Point world;
    float u, v;
};

// Use the same normalized render UVs as the shader. The recognized Hydromancer
// variant stores exact approved aperture coverage in G; the halo in B and
// texture alpha aren't valid flame origins. A shut/blinking eye's coverage
// naturally contracts/disappears. Never infer from RGB or sample unknown charts.
inline void CaptureTriangle(Capture& cap, const std::array<SampleVertex,3>& v,
                            const uint8_t* rgba, size_t size, uint16_t width, uint16_t height,
                            float opacity) {
    if (!rgba || !width || !height || size!=size_t(width)*height*4 || cap.examined>=8192 ||
        opacity<0.05f) return;
    ++cap.examined;
    for (const auto& p: v) {
        if (!Valid(p.world) || !std::isfinite(p.u) || !std::isfinite(p.v)) return;
    }
    const float area=0.5f*Length(Cross(v[1].world-v[0].world,v[2].world-v[0].world));
    if (!std::isfinite(area) || area<0.000001f || area>1000.0f) return;
    // Uniform barycentric interior quadrature, no UV seam crossing/clamping:
    // unsupported tiled/offset UVs simply fail closed. On the dense Din face
    // most triangles require just a handful of texel lookups. The larger
    // native sprite/face triangles use a denser fixed quadrature.
    const int n=area>0.2f ? 12 : 6;
    for (int i=0;i<n;++i) for (int j=0;j<n-i;++j) {
        const float a=(i+0.30f)/n, b=(j+0.30f)/n, c=1-a-b;
        if (c<0) continue;
        const float u=v[0].u*a+v[1].u*b+v[2].u*c, t=v[0].v*a+v[1].v*b+v[2].v*c;
        if (u<0 || u>=1 || t<0 || t>=1) continue;
        const unsigned x=std::min<unsigned>(unsigned(u*width),width-1);
        const unsigned y=std::min<unsigned>(unsigned(t*height),height-1);
        const uint8_t mask=rgba[(size_t(y)*width+x)*4+1];
        if (mask<144) continue;
        cap.Add(v[0].world*a+v[1].world*b+v[2].world*c, area*float(mask)/(255.0f*n*n), opacity);
    }
}

struct Color { float r,g,b,a; };
struct Palette { Color outer, hot; };
constexpr Palette GetPalette(uint8_t mode) {
    switch(mode) {
        case 1: return {{0.035f,0.52f,1,1},{0.82f,1,1,1}};
        case 2: return {{1,0.60f,0.06f,1},{1,0.99f,0.76f,1}};
        case 3: return {{0.62f,0.23f,0.98f,1},{0.98f,0.86f,1,1}};
        case 4: return {{0.95f,0.34f,0.09f,1},{1,0.84f,0.49f,1}}; // distinguish echo
        case 5: return {{0.15f,0.88f,0.45f,1},{0.91f,1,0.88f,1}};
        case 6: case 7: case 8: return {{0.91f,0.012f,0.045f,1},{1,0.35f,0.34f,1}};
        default: return {{1,0.22f,0.015f,1},{1,0.92f,0.52f,1}};
    }
}
struct Vertex { Point pos; Color color; };
inline Color Tint(Palette p,float heat,float alpha) {
    return {p.outer.r+(p.hot.r-p.outer.r)*heat,p.outer.g+(p.hot.g-p.outer.g)*heat,
            p.outer.b+(p.hot.b-p.outer.b)*heat,alpha};
}

// R2's separate short, feathered flame: broad origin + a shorter secondary
// lobe, forward of the eye, curving outward and upward. Mesh animation and
// feathering are CPU-side (one untextured shade/alpha batch, no shader variants,
// no texture mutation, no extra persistent particle actors).
constexpr unsigned Rows=8, Cols=5;
constexpr unsigned MaxTriangles=2*2*(Rows-1)*(Cols-1)*2;
template<class Emit>
void BuildFlames(const Capture& capture, Point right, Point up, Point toward, float time, Emit emit) {
    if (capture.mode<1 || capture.mode>10 || capture.mode==9) return;
    right=Normalize(right); up=Normalize(up); toward=Normalize(toward);
    if (Length(right)<0.5f || Length(up)<0.5f || Length(toward)<0.5f || !std::isfinite(time)) return;
    const Palette palette=GetPalette(capture.mode);
    for (unsigned j=0;j<2;++j) {
        const Eye& eye=capture.eyes[j];
        if (eye.weight<0.003f || eye.Span()<0.12f || eye.Span()>5.0f) continue;
        const Eye& other=capture.eyes[1-j];
        const Point center=eye.Center();
        // Two clusters which actually belong to a single small aperture don't
        // produce a second independent flame. Side is based on the *actual*
        // opposing eye's projection, not arbitrary UV orientation.
        const bool pair=other.weight>=0.003f && Length(center-other.Center())>1.55f;
        if (!pair && j==1 && capture.eyes[0].weight>=eye.weight) continue;
        if (!pair && j==0 && other.weight>eye.weight) continue;
        const float sign=pair ? (Dot(center-other.Center(),right)<0 ? -1.0f : 1.0f) : 0;
        const float span=std::clamp(eye.Span(),0.75f,2.45f);
        const float width=0.49f*span, length=2.40f*span;
        const float strength=eye.opacity*(capture.mode==7?0.42f:capture.mode==8?0.65f:1.0f);
        const float seed=j*3.73f+capture.mode*0.97f;
        // R2: ~one eye-width forward, not recessed into the eyebrow geometry.
        const Point anchor=center+right*(sign*span*0.17f)+toward*(span*1.02f)-up*(span*0.09f);
        // Broad feathered lobe emitted first; hotter narrow secondary overlap.
        for (unsigned lobe=0;lobe<2;++lobe) {
            const float h=length*(lobe?0.68f:1.0f)*(1+0.15f*std::sin(time*10+seed+lobe*4.9f));
            const float w=width*(lobe?0.64f:1.0f);
            Vertex grid[Rows][Cols];
            for (unsigned r=0;r<Rows;++r) {
                const float y=float(r)/(Rows-1);
                const float noise=std::sin(time*14-y*9+seed+lobe*4.8f);
                const float widthCurve=(0.88f-0.72f*y+0.17f*std::sin(y*3.14159265f))*(1+0.19f*noise*y);
                const Point mid=anchor+up*(h*y)+right*(sign*(lobe?0.27f:0.50f)*h*y+
                    w*(0.17f*noise*y+0.06f*std::sin(time*18-y*17+seed)))+toward*(h*y*0.11f);
                const float endFade=r==Rows-1?0:r==0?0.32f:std::min(1.0f, (1-y)*3.0f);
                for (unsigned c=0;c<Cols;++c) {
                    const float x=2*float(c)/(Cols-1)-1;
                    const float edge=std::max(0.0f,1-std::abs(x));
                    const float alpha=endFade*strength*(lobe?0.73f:0.93f)*
                                      edge*(0.75f+0.25f*noise)*(r==0?0.8f:1.0f);
                    const float heat=std::clamp(edge*(1-0.58f*y)+(lobe?0.28f:0.05f),0.0f,1.0f);
                    grid[r][c]={mid+right*(x*w*widthCurve),Tint(palette,heat,alpha)};
                }
            }
            for (unsigned r=0;r<Rows-1;++r) for (unsigned c=0;c<Cols-1;++c) {
                emit(grid[r][c],grid[r][c+1],grid[r+1][c+1]);
                emit(grid[r][c],grid[r+1][c+1],grid[r+1][c]);
            }
        }
    }
}
} // namespace Fast::MedallionEyes
