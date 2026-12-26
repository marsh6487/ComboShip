#pragma once
#include "fast/FieldWater.h"
#include "fast/FieldFogShader.h"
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
in float materialClass;
out vec3 place;
flat out float surfaceClass;
void main() { gl_Position = position; place = world; surfaceClass = materialClass; }
)water";

inline constexpr char GLPrefix[] = R"water(#version 150
uniform sampler2D sceneTex, depthTex, waveTex;
uniform vec4 params[16];
in vec3 place;
flat in float surfaceClass;
out vec4 outputColor;
float readZ(vec2 q) { return textureLod(depthTex,q,0.).r; }
vec3 sceneAt(vec2 q) { return textureLod(sceneTex,q,0.).rgb; }
vec4 waveAt(vec2 q) { return texture(waveTex,q); }
)water";
inline constexpr char DXPrefix[] = R"water(
cbuffer Water : register(b0) { float4 params[16]; };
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
struct Stream { float4 pos : SV_POSITION; float3 pointWS : TEXCOORD0; nointerpolation float surfaceClass : TEXCOORD1; };
Stream WaterVS(float4 position : POSITION, float3 world : TEXCOORD0, float materialClass : TEXCOORD1) {
    Stream o; o.pos = position; o.pointWS = world; o.surfaceClass = materialClass; return o;
}
#define vec2 float2
#define vec3 float3
#define vec4 float4
#define mix lerp
#define fract frac
#define dFdx ddx
#define dFdy ddy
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
vec3 waterLocalGlint(vec3 worldPos,vec3 normal,vec3 viewDir) {
    vec3 glint=vec3(0.,0.,0.);
    for(int i=0;i<4;++i) {
        vec4 lamp=params[8+i];
        if(lamp.w<=0.) continue;
        vec3 delta=lamp.xyz-worldPos;
        float d=length(delta);
        if(d>=lamp.w || delta.z<=0. || d<.002) continue;
        vec3 l=delta/d;
        vec3 hv=l+viewDir;
        hv/=max(.0001,length(hv));
        float strength=1.-d/lamp.w;
        float highlight=pow(clamp(dot(normal,hv),0.,1.),48.);
        glint+=params[12+i].rgb*strength*strength*(.065*max(0.,dot(normal,l))+1.05*highlight);
    }
    return glint;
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
        tint+=waterLocalGlint(worldPos,normalLite,viewDir);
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
    color+=waterLocalGlint(worldPos,n,viewDir);
    return vec4(mix(color,params[6].xyz,smoothstep(29.,129.,d)*.8),1.);
}
)water";
// Deferred land-only pass. The caller captures eligible opaque ground and
// submits after opaque scene and actors. Sample that completed scene once:
// puddles can reflect visible geometry, not just a generic sky texture.
inline constexpr char WetSurface[] = R"wet(
float wetHash(vec2 p) {
    return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);
}
vec3 wetScenePoint(vec2 q,float d) {
    vec2 p=(q-params[5].xy)/params[5].zw;
    return params[0].xyz+d*(params[3].xyz+params[1].xyz*p.x/params[1].w
                                           +params[2].xyz*p.y/params[2].w);
}
vec4 wetReflection(vec2 uv,vec3 world,vec3 ray,vec3 groundNormal,float d) {
    vec4 vp=params[5];
    // Finite ray segment supports upward, grazing and camera-facing rays.
    // Reciprocal depth is linear over the resulting projected segment.
    float along=dot(params[3].xyz,ray);
    float reach=min(36.,14.+d*.8);
    if(along<0.) reach=min(reach,.87*d/max(.0001,-along));
    float farD=d+reach*along;
    if(farD<=.01 || reach<.03) return vec4(0.,0.,0.,0.);
    vec3 end=world+reach*ray-params[0].xyz;
    vec2 endUV=vp.xy+vp.zw*vec2(dot(params[1].xyz,end)*params[1].w,
                               dot(params[2].xyz,end)*params[2].w)/farD;
    vec2 delta=endUV-uv;
    vec2 edge=min(vec2(.499,.499),abs(vp.zw));
    if(dot(delta,delta)<.000004) return vec4(0.,0.,0.,0.);
    float nearInv=1./d, farInv=1./farD;
    float last=0.;
    // A fixed 14 probes, and refine only the first valid crossing.
    for(int i=1;i<=14;++i) {
        float t=float(i)/14.;
        float k=t*t; // more samples near the foot of the reflected object
        vec2 q=uv+delta*k;
        if(anyOutside(q,vp.xy,edge)) break;
        float testD=distanceAt(q);
        float rayD=1./mix(nearInv,farInv,k);
        if(testD<rayD && testD<170. && testD>.01 &&
           dot(wetScenePoint(q,testD)-world,groundNormal)>.045) {
            for(int j=0;j<4;++j) {
                float m=(last+k)*.5;
                vec2 mq=uv+delta*m;
                float md=distanceAt(mq);
                if(md<1./mix(nearInv,farInv,m) &&
                   dot(wetScenePoint(mq,md)-world,groundNormal)>.045) k=m;
                else last=m;
            }
            q=uv+delta*k;
            testD=distanceAt(q);
            rayD=1./mix(nearInv,farInv,k);
            float gap=abs(rayD-testD);
            float thickness=.09+.021*rayD;
            vec2 border=edge-abs(q-vp.xy);
            float confidence=smoothstep(.0,.035,min(border.x,border.y))*
                (1.-smoothstep(thickness,thickness*3.5,gap));
            confidence*=smoothstep(.025,.10,dot(wetScenePoint(q,testD)-world,groundNormal));
            if(confidence>.001) return vec4(sceneAt(q),confidence);
        }
        last=k;
    }
    return vec4(0.,0.,0.,0.);
}
vec4 wetSurface(vec2 uv,vec3 worldPos,float material) {
    vec3 base=sceneAt(uv);
    vec3 incident=worldPos-params[0].xyz;
    float d=dot(incident,params[3].xyz);
    // Depth equality guards the delayed replay against foreground actors,
    // transparent holes, and tiles that were covered by a later opaque draw.
    // LEQUAL still tests actual raster coverage with the unchanged positions.
    if(d<=.01 || d>100. || abs(distanceAt(uv)-d)>.026+.006*d)
        return vec4(base,1.);
    float wet=clamp(params[7].x,0.,1.);
    float rain=clamp(params[7].y,0.,1.);
    vec3 rawNormal=cross(dFdx(worldPos),dFdy(worldPos));
    vec3 n=rawNormal/max(.00001,length(rawNormal));
    if(n.z<0.) n=-n;
    if(n.z<.2) n=vec3(0.,0.,1.);
    vec3 viewDir=-incident/max(.0001,length(incident));
    if(dot(n,viewDir)<=0.) return vec4(base,1.);
    float turf=material<1.5?1.:0.;
    float soil=material>2.5?1.:0.;
    vec2 p=worldPos.xy;
    float timeSec=params[0].w;
    float fade=1.-smoothstep(19.,48.,d);
    // Damp surface remains opaque with its original paving, dirt and grass
    // texture. Depression field is world-anchored and never follows camera.
    float absorb=.14+.10*turf+.14*soil;
    vec3 color=base*(1.-wet*absorb);
    float pool=0.;
    vec3 wetNormal=n;
    float rings=0.;
    if(wet>.27 && turf<.5 && fade>.001) {
        float depression=waveAt(p*.024).b*.72+
            waveAt(vec2(.8*p.x-.6*p.y,.6*p.x+.8*p.y)*.051).b*.28;
        float threshold=mix(.86,.40,wet)+.10*soil;
        pool=smoothstep(threshold,threshold+.055,depression)*
             smoothstep(.34,.70,wet)*smoothstep(.91,.99,n.z)*fade;
        if(pool>.001) {
            // Small radial rain impacts with deterministic locations and
            // independent phases. No motion when the logic clock is paused.
            vec2 grid=p*3.5, cell=floor(grid);
            vec2 origin=vec2(.30+.40*wetHash(cell+vec2(7.,13.)),
                              .30+.40*wetHash(cell+vec2(21.,-11.)));
            vec2 rel=fract(grid)-origin;
            float rad=length(rel);
            float phase=fract(timeSec*1.25+wetHash(cell+vec2(18.,31.)));
            float ringDist=rad-mix(.025,.27,phase);
            rings=(1.-smoothstep(.009,.036,abs(ringDist)))*
                  (1.-smoothstep(.48,1.,phase))*rain;
            vec2 radial=rel/max(.002,rad);
            vec2 micro=(waveAt(p*.27+vec2(.038,-.031)*timeSec).rg-.5)*.015;
            vec2 ripple=radial*sin(ringDist*95.)*rings*.065;
            wetNormal=normalize(n+vec3((micro+ripple)*pool,0.));
            float facing=clamp(dot(viewDir,wetNormal),0.,1.);
            float fresnel=.045+.955*pow(1.-facing,4.);
            vec3 ray=reflect(-viewDir,wetNormal);
            vec4 refl=wetReflection(uv,worldPos,ray,n,d);
            // An invalid/off-screen ray contributes a subdued ambient film
            // only. Do not substitute a uniform bright mirror over tiles.
            color*=1.-pool*(.065+.035*soil);
            vec3 ambient=mix(color,params[6].xyz,.24);
            vec3 reflected=mix(ambient,refl.rgb,refl.a);
            float grout=.50+.50*smoothstep(.04,.23,dot(base,vec3(.2126,.7152,.0722)));
            float weight=pool*(.25+.58*fresnel)*grout*(1.-.40*soil);
            color=mix(color,reflected,weight);
            color+=vec3(.024,.027,.030)*rings*pool;
        }
    }
    // Four actual, world-space point lights selected by the game. Their
    // attenuation and camera-dependent half-vector put the highlights at
    // the reflected light position, not a sprite glued under its emitter.
    for(int i=0;i<4;++i) {
        vec4 lamp=params[8+i];
        float radius=lamp.w;
        if(radius<=0.) continue;
        vec3 toLight=lamp.xyz-worldPos;
        float dist=length(toLight);
        if(dist>=radius || dot(n,toLight)<=0. || dist<.002) continue;
        vec3 lightDir=toLight/dist;
        vec3 lightColor=params[12+i].rgb;
        float falloff=1.-dist/radius;
        float strength=falloff*falloff*clamp(dot(n,lightDir),0.,1.);
        // Restrained on dry paving (which may already have native lighting).
        color+=base*lightColor*strength*(.12+.08*wet)*(1.-.30*turf);
        if(turf<.5) {
            vec3 hv=lightDir+viewDir;
            hv/=max(.0001,length(hv));
            float drySpec=pow(clamp(dot(hv,n),0.,1.),18.)*.035;
            float filmSpec=pow(clamp(dot(hv,wetNormal),0.,1.),38.)*wet*.17;
            float puddleSpec=pow(clamp(dot(hv,wetNormal),0.,1.),96.)*pool*1.55;
            color+=lightColor*strength*(drySpec+filmSpec+puddleSpec)*(1.-.47*soil);
        }
    }
    return vec4(clamp(color,0.,1.),1.);
}
)wet";
inline std::string Source(bool dx, bool msaa = false, bool fog = false) {
    std::string s = dx && msaa ? "#define WATER_MS 1\n" : "";
    s += dx ? DXPrefix : GLPrefix;
    if (fog) {
        s += dx ? R"fog(
Texture2D<float4> fogTex : register(t3);
float4 fogAt(float2 q) { return fogTex.SampleLevel(borderSampler,q,0); }
float4 fogNoiseAt(float2 q) { return waveTex.SampleLevel(waveSampler,q,0); }
float rsqrtCompat(float q) { return rsqrt(q); }
)fog" : R"fog(
uniform sampler2D fogTex;
vec4 fogAt(vec2 q) { return textureLod(fogTex,q,0.); }
vec4 fogNoiseAt(vec2 q) { return textureLod(waveTex,q,0.); }
float rsqrtCompat(float q) { return inversesqrt(q); }
)fog";
        s += FieldFog::Body;
        s += dx ? "float4 WaterPS(Stream i):SV_TARGET { return mistSurface(i.pos.xy*params[4].zw); }"
                : "void main(){ outputColor=mistSurface(gl_FragCoord.xy*params[4].zw); }";
        return s;
    }
    s += R"water(
bool anyOutside(vec2 q,vec2 centerUV,vec2 extent) {
    vec2 gap=abs(q-centerUV)-extent;
    return max(gap.x,gap.y)>=0. || min(q.x,q.y)<=.001 || max(q.x,q.y)>=.999;
}
)water";
    s += Surface;
    s += WetSurface;
    s += dx ? "float4 WaterPS(Stream i):SV_TARGET {float2 uv=i.pos.xy*params[4].zw; if(params[6].w>1.5) return wetSurface(uv,i.pointWS,i.surfaceClass); return waterSurface(uv,i.pointWS);}"
            : "void main(){ vec2 uv=gl_FragCoord.xy*params[4].zw; if(params[6].w>1.5) outputColor=wetSurface(uv,place,surfaceClass); else outputColor=waterSurface(uv,place); }";
    return s;
}
} // namespace Fast::FieldWater
