#pragma once
#include "fast/FieldWater.h"
#include <string>

namespace Fast::FieldWater {
// A small seamless slope/height/foam tile. Built once at first use. Its
// three scrolling samples use the world scale and weights of the field POC.
constexpr int Tile = 256;
inline std::vector<uint8_t> Waves() {
    auto noise = [](int x, int y, int nx, int ny, uint32_t seed) {
        auto value = [&](int u, int v) {
            uint32_t h = (u & (nx-1))*0x9e3779b9u ^ (v & (ny-1))*0x85ebca6bu ^ seed;
            h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
            return float(h >> 8) / 8388608.f - 1.f;
        };
        float u=float(x*nx)/Tile, v=float(y*ny)/Tile;
        int i=int(std::floor(u)), j=int(std::floor(v));
        u-=i; v-=j;
        u=u*u*(3-2*u); v=v*v*(3-2*v);
        return ((1-u)*value(i,j)+u*value(i+1,j))*(1-v)+((1-u)*value(i,j+1)+u*value(i+1,j+1))*v;
    };
    auto height = [&](int x, int y) {
        return noise(x,y,16,32,1171)+noise(x,y,32,64,2137)*.65f+
               noise(x,y,64,128,4141)*.14f+noise(x,y,16,16,973)*.4f;
    };
    std::vector<uint8_t> result(Tile*Tile*4);
    auto byte = [](float x) { return uint8_t(std::clamp(128.f+x,0.f,255.f)); };
    for (int y=0; y<Tile; ++y) for (int x=0; x<Tile; ++x) {
        int i=(y*Tile+x)*4;
        result[i]=byte((height(x+1,y)-height(x-1,y))*196.f);
        result[i+1]=byte((height(x,y+1)-height(x,y-1))*138.f);
        result[i+2]=byte(height(x,y)*70.f);
        result[i+3]=byte(noise(x,y,64,64,734)*91.f);
    }
    return result;
}

inline constexpr char GLVertex[] = R"water(#version 150
in vec4 position;
in vec3 world;
out vec3 place;
void main() { gl_Position = position; place = world; }
)water";

inline constexpr char GLPrefix[] = R"water(#version 150
uniform sampler2D sceneTex, depthTex, waveTex;
uniform vec4 params[7];
in vec3 place;
out vec4 outputColor;
float readZ(vec2 q) { return textureLod(depthTex,q,0.).r; }
vec3 sceneAt(vec2 q) { return textureLod(sceneTex,q,0.).rgb; }
vec4 waveAt(vec2 q) { return texture(waveTex,q); }
)water";
inline constexpr char DXPrefix[] = R"water(
cbuffer Water : register(b0) { float4 params[7]; };
Texture2D<float4> sceneTex : register(t0);
Texture2D<float4> waveTex : register(t2);
SamplerState borderSampler : register(s0);
SamplerState waveSampler : register(s1);
#ifdef WATER_MS
Texture2DMS<float> depthTex : register(t1);
float readZ(float2 q) { return depthTex.Load(int2(q/params[4].zw),0); }
#else
Texture2D<float> depthTex : register(t1);
float readZ(float2 q) { return depthTex.Load(int3(q/params[4].zw,0)); }
#endif
float3 sceneAt(float2 q) { return sceneTex.SampleLevel(borderSampler,q,0).rgb; }
float4 waveAt(float2 q) { return waveTex.Sample(waveSampler,q); }
struct Stream { float4 pos : SV_POSITION; float3 pointWS : TEXCOORD0; };
Stream WaterVS(float4 position : POSITION, float3 world : TEXCOORD0) {
    Stream o; o.pos = position; o.pointWS = world; return o;
}
#define vec2 float2
#define vec3 float3
#define vec4 float4
#define mix lerp
)water";

// Both backends use [0,1] depth snapshots. March in projected space where
// reciprocal depth is linear, then refine the first crossing. Discard hits
// beyond the viewport or in front of the water. Unseen sky uses a gradient.
inline constexpr char Surface[] = R"water(
float distanceAt(vec2 q) {
    return -params[4].y/max(.000001,params[4].x+1.-2.*readZ(q));
}
vec3 reflection(vec2 uv, vec3 ray, float d, vec3 fallback) {
    vec4 vp=params[5];
    float along=dot(params[3].xyz,ray);
    if (along<.05) return fallback;
    vec2 endUV=vp.xy+vp.zw*vec2(dot(params[1].xyz,ray)*params[1].w,dot(params[2].xyz,ray)*params[2].w)/along;
    vec2 delta=endUV-uv;
    vec2 edge=min(vec2(.499,.499),abs(vp.zw));
    float last=0.;
    for (int i=1; i<=10; ++i) {
        float k=float(i)*.098;
        vec2 q=uv+delta*k;
        if (anyOutside(q,vp.xy,edge)) break;
        float sceneD=distanceAt(q);
        if (sceneD>d-.035 && sceneD*(1.-k)<d) {
            for(int j=0;j<3;++j) {
                float m=(last+k)*.5;
                float testD=distanceAt(uv+delta*m);
                if(testD*(1.-m)<d && testD>d-.035) k=m;
                else last=m;
            }
            q=uv+delta*k;
            vec2 border=edge-abs(q-vp.xy);
            float confidence=smoothstep(.0,.033,min(border.x,border.y))*
                (1.-smoothstep(.07,.4,abs(distanceAt(q)*(1.-k)/d-1.)));
            return mix(fallback,sceneAt(q),confidence);
        }
        last=k;
    }
    return fallback;
}
vec4 waterSurface(vec2 uv,vec3 worldPos) {
    vec3 incident=worldPos-params[0].xyz;
    float d=max(.001,dot(incident,params[3].xyz));
    vec3 viewDir=normalize(-incident);
    float timeSec=params[0].w;
    float illumination=params[3].w;
    vec2 p=worldPos.xy;
    vec4 a=waveAt(p*.108+timeSec*vec2(.044,-.016));
    vec4 b=waveAt(vec2(.77*p.x+.64*p.y,-.64*p.x+.77*p.y)*.196+timeSec*vec2(.027,-.04)+a.rg*.024);
    // No scene or depth copy for this uniform branch. Hardware alpha
    // blending supplies the undistorted bed underneath the surface.
    if (params[6].w<-.5) {
        vec2 slopes=(a.rg-.5)*.29+(b.rg-.5)*.21;
        vec3 normalLite=normalize(vec3(slopes,1.));
        float rim=1.-clamp(dot(viewDir,normalLite),0.,1.);
        vec3 tint=mix(vec3(.016,.50,.58),vec3(.67,.86,.95),rim*rim*rim);
        float sparkle=clamp(dot(normalLite,normalize(viewDir+normalize(vec3(-.83,.56,.37)))),0.,1.);
        float gleam=pow(sparkle,680.)*smoothstep(.52,.98,illumination);
        tint+=vec3(.96,.92,.78)*gleam+vec3(.02,.08,.092)*(a.b+b.b-.9);
        return vec4(mix(tint*illumination,params[6].xyz,smoothstep(29.,129.,d)*.8),
                    clamp(.51+.42*rim*rim+.5*gleam,.0,1.));
    }
    vec4 c=waveAt(vec2(.42*p.x-.91*p.y,.91*p.x+.42*p.y)*.51+timeSec*vec2(-.027,.102)+b.rg*.026);
    float fade=smoothstep(3.,36.,length(incident));
    vec2 bend=((a.rg-.5)*.29+(b.rg-.5)*.22+(c.rg-.5)*.109)*(1.-fade*.6);
    vec3 n=normalize(vec3(bend,1.));
    float facing=clamp(dot(viewDir,n),0.,1.);
    float fresnel=.084+.89*pow(1.-facing,2.9);
    float path=max(0.,distanceAt(uv)-d);
    float shore=path*max(.13,viewDir.z);
    vec2 slope=vec2(dot(params[1].xy,bend),dot(bend,viewDir.xy+params[2].xy*.45));
    vec2 refUV=clamp(uv+params[5].zw*slope*.23*smoothstep(.012,.58,shore),.002,.998);
    if(distanceAt(refUV)<d+.02) refUV=uv;
    vec3 bottom=sceneAt(refUV);
    float pattern=pow(max(0.,1.-abs(a.b+b.b+c.b*.35-1.24)*4.5),3.);
    bottom=bottom*vec3(.78,1.06,1.04)+vec3(.44,.81,.66)*pattern*.37*illumination;
    float optical=min(6.,.58*path+.86*shore);
    vec3 transmission=exp(-vec3(1.43,.56,.44)*optical);
    vec3 deep=vec3(.024,.379,.475)+.14*vec3(0.,1.,.69)*exp(-shore*.79);
    vec3 color=mix(deep*illumination,bottom,transmission);
    color+=vec3(0.,.051,.075)*(1.-facing)*illumination;
    vec3 sky=mix(vec3(.77,.89,.96),vec3(.24,.60,.86),clamp(viewDir.z,0.,1.))*illumination;
    if(params[6].w>.5 && viewDir.z>.001) {
        vec3 ray=reflect(-viewDir,normalize(vec3(bend*.31,1.)));
        sky=reflection(uv,ray,d,sky);
    }
    color=mix(color,sky*vec3(.98,1.,1.03),fresnel);
    vec3 halfV=normalize(viewDir+normalize(vec3(-.83,.56,.37)));
    float spec=clamp(dot(halfV,n),0.,1.);
    color+=vec3(1.,.91,.66)*(.14*pow(spec,97.)+2.22*pow(spec,1450.))*(1.-fade*.86)*smoothstep(.52,.98,illumination);
    float band=max(.006,.024+.075*a.b+.026*sin(timeSec*3.+b.a*6.+p.x*3.));
    float foam=(1.-smoothstep(0.,band,shore))*smoothstep(.46,1.06,b.a+.36*c.a);
    float edging=(1.-smoothstep(.003,.019,abs(shore-band)))*smoothstep(.76,1.14,c.a+b.b);
    color=mix(color,vec3(.89,1.,.974)*illumination,clamp(foam*.81+edging*.44,0.,1.));
    return vec4(mix(color,params[6].xyz,smoothstep(29.,129.,d)*.8),1.);
}
)water";
inline std::string Source(bool dx, bool msaa = false) {
    std::string s = dx && msaa ? "#define WATER_MS 1\n" : "";
    s += dx ? DXPrefix : GLPrefix;
    s += R"water(
bool anyOutside(vec2 q,vec2 centerUV,vec2 extent) {
    vec2 gap=abs(q-centerUV)-extent;
    return max(gap.x,gap.y)>=0. || min(q.x,q.y)<=.001 || max(q.x,q.y)>=.999;
}
)water";
    s += Surface;
    s += dx ? "float4 WaterPS(Stream i):SV_TARGET {return waterSurface(i.pos.xy*params[4].zw,i.pointWS);}"
            : "void main(){ outputColor=waterSurface(gl_FragCoord.xy*params[4].zw,place); }";
    return s;
}
} // namespace Fast::FieldWater
