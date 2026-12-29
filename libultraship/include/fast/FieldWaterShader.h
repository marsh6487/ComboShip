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
            uint32_t h = (u & (nx - 1)) * 0x9e3779b9u ^ (v & (ny - 1)) * 0x85ebca6bu ^ seed;
            h ^= h >> 16;
            h *= 0x7feb352du;
            h ^= h >> 15;
            h *= 0x846ca68bu;
            h ^= h >> 16;
            return float(h >> 8) / 8388608.f - 1.f;
        };
        float u = float(x * nx) / Tile, v = float(y * ny) / Tile;
        int i = int(std::floor(u)), j = int(std::floor(v));
        u -= i;
        v -= j;
        u = u * u * (3 - 2 * u);
        v = v * v * (3 - 2 * v);
        return ((1 - u) * value(i, j) + u * value(i + 1, j)) * (1 - v) +
               ((1 - u) * value(i, j + 1) + u * value(i + 1, j + 1)) * v;
    };
    auto height = [&](int x, int y) {
        return noise(x, y, 16, 32, 1171) + noise(x, y, 32, 64, 2137) * .65f + noise(x, y, 64, 128, 4141) * .14f +
               noise(x, y, 16, 16, 973) * .4f;
    };
    std::vector<uint8_t> result(Tile * Tile * 4);
    auto byte = [](float x) { return uint8_t(std::clamp(128.f + x, 0.f, 255.f)); };
    for (int y = 0; y < Tile; ++y)
        for (int x = 0; x < Tile; ++x) {
            int i = (y * Tile + x) * 4;
            result[i] = byte((height(x + 1, y) - height(x - 1, y)) * 196.f);
            result[i + 1] = byte((height(x, y + 1) - height(x, y - 1)) * 138.f);
            result[i + 2] = byte(height(x, y) * 70.f);
            result[i + 3] = byte(noise(x, y, 64, 64, 734) * 91.f);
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
vec4 waveAtLevel0(vec2 q) { return textureLod(waveTex,q,0.); }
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
float4 waveAtLevel0(float2 q) { return waveTex.SampleLevel(waveSampler,q,0.); }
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
// The cross product measures world area per pixel. Its magnitude shrinks
// near the camera and at higher resolutions. Only a degenerate face has
// no direction. A fixed denominator floor would turn flat ground into walls.
vec3 receiverNormal(vec3 world) {
    vec3 area=cross(dFdx(world),dFdy(world));
    if(!(dot(area,area)>0.)) return vec3(0.,0.,0.);
    return normalize(area);
}
float distanceFromDepth(float depth) {
    return -params[4].y/max(.000001,params[4].x+1.-2.*depth);
}
float distanceAt(vec2 q) {
    return distanceFromDepth(readZ(q));
}
vec3 reflection(vec2 uv, vec3 ray, float d, vec3 fallback) {
    vec4 vp=params[5];
    float along=dot(params[3].xyz,ray);
    if (along<.05) return fallback;
    vec2 endUV=vp.xy+vp.zw*vec2(dot(params[1].xyz,ray)*params[1].w,dot(params[2].xyz,ray)*params[2].w)/along;
    vec2 delta=endUV-uv;
    vec2 edge=min(vec2(.499,.499),abs(vp.zw));
    float last=0.;
    // Keep the full near-water march; the distant optics are already
    // subdued by fog and wave LOD. Traverse the same projected segment.
    float budget=mix(10.,7.,smoothstep(10.,17.,d));
    budget=mix(budget,4.,smoothstep(25.,40.,d));
    int probes=int(ceil(budget));
    for (int i=1; i<=probes; ++i) {
        float k=.98*min(1.,float(i)/budget);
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
        float d2=dot(delta,delta);
        if(d2>=lamp.w*lamp.w || delta.z<=0. || d2<.000004) continue;
        float d=sqrt(d2);
        vec3 l=delta/d;
        vec3 hv=l+viewDir;
        hv/=max(.0001,length(hv));
        float strength=1.-d/lamp.w;
        float highlight=pow(clamp(dot(normal,hv),0.,1.),48.);
        glint+=params[12+i].rgb*strength*strength*(.065*max(0.,dot(normal,l))+1.05*highlight);
    }
    return glint;
}
// One event per cell, jittered in time and space on every strike. The
// outer front dies before the cell boundary. XY slope, Z crest, W splash.
float dropHash(vec2 p) {
    vec3 h=fract(vec3(p.x,p.y,p.x)*vec3(.1031,.1030,.0973));
    h+=dot(h,h.yzx+33.33);
    return fract((h.x+h.y)*h.z);
}
vec4 rainStrike(vec2 p,float timeSec,float rain,float d) {
    if(rain<=0. || d>=24.) return vec4(0.,0.,0.,0.);
    vec2 q=p*1.58;
    vec2 cell=floor(q);
    float clock=timeSec*.91+dropHash(cell+vec2(5.,91.));
    vec2 key=cell+(floor(clock)-256.*floor(clock/256.))*vec2(7.,19.);
    float seed=dropHash(key+vec2(19.,24.));
    float live=smoothstep(seed-.12,seed+.06,rain)*smoothstep(0.,.14,rain);
    float age=fract(clock)*1.48;
    if(live<=0. || age>=1.) return vec4(0.,0.,0.,0.);
    vec2 rel=fract(q)-.32-.36*vec2(dropHash(key),dropHash(key+vec2(53.,9.)));
    float r=length(rel);
    float front=r-(.019+age*(.36-.085*age));
    float width=.012+.012*age+.010*smoothstep(4.,17.,d);
    float crest=1.-smoothstep(.0,width,abs(front));
    float echo=(1.-smoothstep(.0,width,abs(front+.054)))*smoothstep(.17,.35,age);
    float life=live*(1.-smoothstep(.34,1.,age))*(1.-smoothstep(9.,24.,d));
    float pulse=(crest+.48*echo)*life;
    float splash=(1.-smoothstep(.11,.28,age))*(1.-smoothstep(.006,.034,r))*live;
    vec2 dir=rel/max(r,.001);
    float petals=abs(dir.x*(dir.x*dir.x-3.*dir.y*dir.y));
    splash+=smoothstep(.68,.98,petals)*(1.-smoothstep(.004,.016,abs(r-age*.29)))*
            (1.-smoothstep(.12,.33,age))*live;
    float crown=(1.-smoothstep(.08,.31,age))*crest*live;
    float slope=sin(front*88.)*pulse;
    return vec4(rel/max(r,.001)*slope,pulse,(splash+crown*.6)*(1.-smoothstep(6.,17.,d)));
}
vec4 rainImpacts(vec2 p,float timeSec,float rain,float d) {
    vec4 drops=rainStrike(p,timeSec,rain,d);
    if(rain>.38 && d<14.) {
        // Offset a smaller set of hits in heavy rain. Rotate the slope back.
        vec2 q=vec2(.8*p.x-.6*p.y,.6*p.x+.8*p.y)*1.22;
        vec4 fine=rainStrike(q+vec2(13.1,4.3),timeSec*1.19,rain,d);
        fine.xy=vec2(.8*fine.x+.6*fine.y,-.6*fine.x+.8*fine.y);
        drops+=fine*.76*smoothstep(.38,.94,rain)*(1.-smoothstep(8.,14.,d));
    }
    return drops;
}
vec4 waterSurface(vec2 uv,vec3 worldPos) {
    vec3 incident=worldPos-params[0].xyz;
    float d=max(.001,dot(incident,params[3].xyz));
    vec3 viewDir=normalize(-incident);
    float timeSec=params[0].w;
    float illumination=params[3].w;
    vec2 p=worldPos.xy;
    vec4 drop=rainImpacts(p,timeSec,clamp(params[7].y,0.,1.),d);
    vec3 rainLight=vec3(.76,.91,1.)*(.18*drop.z+.58*drop.w);
    vec4 a=waveAt(p*.108+timeSec*vec2(.044,-.016));
    vec4 b=waveAt(vec2(.77*p.x+.64*p.y,-.64*p.x+.77*p.y)*.196+timeSec*vec2(.027,-.04)+a.rg*.024);
    // No scene or depth copy for this uniform branch. Hardware alpha
    // blending supplies the undistorted bed underneath the surface.
    if (params[6].w<-.5) {
        vec2 slopes=(a.rg-.5)*.29+(b.rg-.5)*.21;
        vec3 normalLite=normalize(vec3(slopes+drop.xy*.26,1.));
        float rim=1.-clamp(dot(viewDir,normalLite),0.,1.);
        vec3 tint=mix(vec3(.016,.50,.58),vec3(.67,.86,.95),rim*rim*rim);
        float sparkle=clamp(dot(normalLite,normalize(viewDir+normalize(vec3(-.83,.56,.37)))),0.,1.);
        float gleam=pow(sparkle,680.)*smoothstep(.52,.98,illumination);
        tint+=vec3(.96,.92,.78)*gleam+vec3(.02,.08,.092)*(a.b+b.b-.9);
        tint+=waterLocalGlint(worldPos,normalLite,viewDir)+rainLight;
        return vec4(mix(tint*illumination,params[6].xyz,smoothstep(29.,129.,d)*.8),
                    clamp(.51+.42*rim*rim+.5*gleam,.0,1.));
    }
    vec4 c=waveAt(vec2(.42*p.x-.91*p.y,.91*p.x+.42*p.y)*.51+timeSec*vec2(-.027,.102)+b.rg*.026);
    float fade=smoothstep(3.,36.,length(incident));
    vec2 bend=((a.rg-.5)*.29+(b.rg-.5)*.22+(c.rg-.5)*.109)*(1.-fade*.6);
    bend+=drop.xy*.26;
    vec3 n=normalize(vec3(bend,1.));
    float facing=clamp(dot(viewDir,n),0.,1.);
    float fresnel=.084+.89*pow(1.-facing,2.9);
    float path=max(0.,distanceAt(uv)-d);
    float shore=path*max(.13,viewDir.z);
    vec2 slope=vec2(dot(params[1].xy,bend),dot(bend,viewDir.xy+params[2].xy*.45));
    vec2 refUV=clamp(uv+params[5].zw*slope*.23*smoothstep(.012,.58,shore),.002,.998);
    if(distanceAt(refUV)<d+.02) refUV=uv;
    vec3 bottom=sceneAt(refUV);
    if(params[7].z>.5 && shore>.012) {
        // Cove optics: the refracted bed shifts with the combined surface slopes,
        // and converging gradients produce narrow moving caustic highlights.
        vec2 q=refUV+params[5].zw*slope*.15*smoothstep(.018,.55,shore);
        if(!anyOutside(q,params[5].xy,abs(params[5].zw)) && distanceAt(q)>=d+.02)
            bottom=mix(bottom,sceneAt(q),.45);
        vec2 focal=p+bend*mix(.8,2.8,clamp(shore,0.,1.));
        float ca=(waveAt(focal*.23+timeSec*vec2(.033,-.022)).b-.5);
        float cb=(waveAt(vec2(.74*focal.x-.67*focal.y,.67*focal.x+.74*focal.y)*.36+
                         timeSec*vec2(-.029,.018)).b-.5);
        float focus=pow(clamp(1.-abs(ca+cb)*8.5,0.,1.),4.);
        bottom*=1.+focus*.28*exp(-shore*.19)*illumination;
    }
    float pattern=pow(max(0.,1.-abs(a.b+b.b+c.b*.35-1.24)*4.5),3.);
    bottom=bottom*vec3(.78,1.06,1.04)+vec3(.44,.81,.66)*pattern*(params[7].z>.5 ? .055 : .37)*illumination;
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
    color+=waterLocalGlint(worldPos,n,viewDir)+rainLight*illumination;
    return vec4(mix(color,params[6].xyz,smoothstep(29.,129.,d)*.8),1.);
}
)water";
// Deferred land-only pass. The caller captures eligible opaque ground and
// submits after opaque scene and actors. Sample that completed scene once:
// puddles can reflect visible geometry, not just a generic sky texture.
inline constexpr char WetSurface[] = R"wet(
vec4 wetReflection(vec2 uv,vec3 world,vec3 ray,vec3 groundNormal,float d,float edgeFade) {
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
    // Plane-height rejection is affine along this projected ray. Compute
    // the world-space dot products once, not at every depth probe.
    vec2 invViewport=1./vp.zw;
    vec2 q0=(uv-vp.xy)*invViewport;
    vec2 qStep=delta*invViewport;
    vec2 planeAxes=vec2(dot(params[1].xyz,groundNormal)/params[1].w,
                        dot(params[2].xyz,groundNormal)/params[2].w);
    float planeOrigin=dot(params[0].xyz-world,groundNormal);
    float planeStart=dot(params[3].xyz,groundNormal)+dot(planeAxes,q0);
    float planeStep=dot(planeAxes,qStep);
    // Preserve 14 probes close to the player and spend fewer on tiny
    // distant reflections. No new texture, render target or temporal cache.
    float budget=mix(14.,9.,smoothstep(7.,13.,d));
    budget=mix(budget,5.,smoothstep(16.,28.,d));
    int steps=int(ceil(budget));
    int refinements=int(ceil(mix(4.,2.,smoothstep(7.,13.,d))));
    for(int i=1;i<=steps;++i) {
        float t=min(1.,float(i)/budget);
        float k=t*t;
        vec2 q=uv+delta*k;
        if(anyOutside(q,vp.xy,edge)) break;
        float testD=distanceAt(q);
        float invRay=mix(nearInv,farInv,k);
        if(testD*invRay<1. && testD<170. && testD>.01 &&
           planeOrigin+testD*(planeStart+k*planeStep)>.045) {
            for(int j=0;j<refinements;++j) {
                float m=(last+k)*.5;
                float md=distanceAt(uv+delta*m);
                if(md*mix(nearInv,farInv,m)<1. &&
                   planeOrigin+md*(planeStart+m*planeStep)>.045) k=m;
                else last=m;
            }
            q=uv+delta*k;
            testD=distanceAt(q);
            float rayD=1./mix(nearInv,farInv,k);
            float gap=abs(rayD-testD);
            float thickness=.09+.021*rayD;
            vec2 border=edge-abs(q-vp.xy);
            float confidence=smoothstep(.0,edgeFade,min(border.x,border.y))*
                (1.-smoothstep(thickness,thickness*3.5,gap));
            confidence*=smoothstep(.025,.10,planeOrigin+testD*(planeStart+k*planeStep));
            if(confidence>.001) return vec4(sceneAt(q),confidence);
        }
        last=k;
    }
    return vec4(0.,0.,0.,0.);
}
vec4 wetSurface(vec2 uv,vec3 worldPos,float material,float fragmentDepth) {
    vec3 n=receiverNormal(worldPos);
    vec3 base=sceneAt(uv);
    vec3 incident=worldPos-params[0].xyz;
    float d=distanceFromDepth(clamp(fragmentDepth,0.,1.));
    // Use the identical raster depth for receiver coverage, not a second
    // world/camera dot product that can disagree near the camera.
    // Depth equality guards the delayed replay against foreground actors,
    // transparent holes, and tiles that were covered by a later opaque draw.
    // LEQUAL still tests actual raster coverage with the unchanged positions.
    if(d<=.01 || d>100. || abs(distanceAt(uv)-d)>.026+.006*d)
        return vec4(base,1.);
    float wet=clamp(params[7].x,0.,1.);
    float rain=clamp(params[7].y,0.,1.);
    // FieldWater vertices map native (x,y,z) to (x,-z,y). The interpolated
    // world position therefore carries native normal.y as abs(n.z), with
    // no new vertex attribute, uniform or backend layout. Named roofs and
    // walls remain film-only even when a texture is on a shallow face.
    float slope=abs(n.z);
    bool domain=material>7.5 && material<9.5;
    bool architecture=material>9.5;
    bool wall=(material>6.5 && material<7.5) || (material>8.5 && material<10.5);
    bool floorReceiver=!architecture && !wall && slope>=.7;
    if(!floorReceiver) { if(dot(n,-incident)<0.) n=-n; }
    else if(n.z<0.) n=-n;
    vec3 viewDir=-incident/max(.0001,length(incident));
    if(dot(n,viewDir)<=0.) return vec4(base,1.);
    float turf=material<1.5?1.:0.;
    float soil=(material>2.5 && material<3.5)?1.:0.;
    vec2 p=worldPos.xy;
    float timeSec=params[0].w;
    float fade=1.-smoothstep(19.,48.,d);
    // Damp surface remains opaque with its original paving, dirt and grass
    // texture. Depression field is world-anchored and never follows camera.
    float absorb=.14+.10*turf+.14*soil+(wall?.09:0.);
    if(domain) absorb=wall ? .31 : .29;
    if(architecture) absorb=wall ? .30 : .25;
    vec3 color=base*(1.-wet*absorb);
    if(architecture && wet>0.) {
        // Gravity projected onto the receiving plane. World-space lanes
        // continue across neighboring triangles and roof slopes, and run
        // downhill rather than following the camera or UV seams.
        vec3 gravity=vec3(0.,0.,-1.);
        vec3 downhill=gravity-n*dot(n,gravity);
        float grade=length(downhill);
        downhill=grade>.001 ? downhill/grade : vec3(1.,0.,0.);
        vec3 across=normalize(cross(n,downhill));
        vec2 flowUV=vec2(dot(worldPos,across),dot(worldPos,downhill));
        float lane=flowUV.x*(wall ? 3.8 : 3.25);
        float laneID=floor(lane);
        float seed=fract(sin(laneID*77.31+14.71)*43758.5453);
        float wobble=waveAtLevel0(vec2(laneID*.071,flowUV.y*.095)).r-.5;
        float center=.2+.6*seed+.11*wobble;
        float stream=1.-smoothstep(.045,wall ? .19 : .15,abs(fract(lane)-center));
        float live=smoothstep(.15,.72,seed)*smoothstep(.045,.6,rain);
        float travel=flowUV.y*(wall ? 1.8 : 1.35)-timeSec*(wall ? .57 : .82)*(.55+.6*rain);
        float beads=smoothstep(.30,.77,fract(travel+seed));
        float close=1.-smoothstep(22.,50.,d);
        float runoff=stream*live*(.42+.58*beads)*close*smoothstep(.09,.48,wet);
        float fresnel=.15+.70*pow(1.-clamp(dot(n,viewDir),0.,1.),2.4);
        vec3 hv=normalize(viewDir+normalize(vec3(-.25,.57,.78)));
        vec3 flowNormal=normalize(n+across*(stream-.5)*.14*rain);
        float gloss=pow(clamp(dot(flowNormal,hv),0.,1.),wall ? 12. : 18.);
        vec3 tint=mix(vec3(.49,.57,.61),params[6].xyz,.32);
        float albedo=dot(base,vec3(.2126,.7152,.0722));
        float textureWeight=.24+.76*smoothstep(.015,.55,albedo);
        // Dark, wet stone/wood retains its texture. Narrow animated
        // glints are visible at low light without broad white slabs.
        color*=1.-.12*wet*stream*(.4+.6*live);
        color+=wet*textureWeight*tint*(.20*fresnel+.35*gloss)*params[3].w;
        color+=runoff*((wall ? .22 : .10)+.16*fresnel+.29*gloss)*tint;
    }
    if(wall && !architecture) {
        // A damp stone film glances along the wall rather than creating
        // impossible horizontal puddles on the rock face.
        float rim=pow(1.-clamp(dot(n,viewDir),0.,1.),3.);
        color+=wet*rim*mix(base,params[6].xyz,.22)*.15;
    }
    float pool=0.;
    vec3 wetNormal=n;
    float rings=0.;
    vec4 drop=vec4(0.,0.,0.,0.);
    if(floorReceiver && wet>0. && rain>0. && d<24.) drop=rainImpacts(p,timeSec,rain,d);
    float film=smoothstep(0.,.12,wet)*(1.-.38*soil-.65*turf);
    if(domain && wet>0.) {
        // Continuous damp stone, even without rainfall: a low-frequency
        // reflective film across the rock, with the original texture left
        // visible. Vertical film follows gravity rather than acting as pools.
        vec2 tangent=vec2(n.y,-n.x);
        tangent=length(tangent)>.001 ? normalize(tangent) : vec2(1.,0.);
        vec2 stoneUV=wall ? vec2(dot(worldPos.xy,tangent),worldPos.z*.23) : p;
        vec4 grain=waveAtLevel0(stoneUV*.16);
        float sheen=clamp(.48+.58*grain.b,0.,1.);
        float grazing=pow(1.-clamp(dot(n,viewDir),0.,1.),2.4);
        vec3 filmNormal=normalize(n+vec3((grain.rg-.5)*.10,0.));
        vec3 halfV=normalize(viewDir+normalize(vec3(-.25,.57,.78)));
        float gloss=pow(clamp(dot(filmNormal,halfV),0.,1.),14.);
        vec3 sky=mix(vec3(.43,.53,.57),params[6].xyz,.48);
        if(wall) {
            // Reflections on exposed rough stone are small, high-contrast
            // glints, not a broad blue/white sky wash. Modulate the existing
            // rock color; keep crevices dark and preserve texture contrast.
            color+=base*wet*sheen*(.10*grazing+.36*pow(gloss,2.));
        } else {
            // Preserve the stone texture under a continuous cave film.
            // Avoid laying a bright sky tint over dark floor polygons.
            float reflectance=wet*(.08+.20*grazing+.14*gloss)*sheen;
            color=mix(color,base*(.68+sky*.62),reflectance);
            color+=wet*vec3(.14,.21,.22)*gloss*sheen*.32;
        }
    }
    // A rough directional sheen remains even if there is no screen-space
    // hit or pooled depression. Keep turf and rough soil subdued; the
    // Domain's dedicated stone film above already has its own glints.
    if(!domain && floorReceiver && turf<.5 && wet>0.) {
        vec3 halfV=viewDir+normalize(vec3(-.25,.57,.78));
        halfV/=max(.0001,length(halfV));
        float spec=pow(clamp(dot(n,halfV),0.,1.),12.);
        color+=vec3(.24,.29,.34)*wet*film*fade*(.035+.22*spec)*
               (1.-.55*soil)*params[3].w;
    }
    color+=vec3(.74,.86,.94)*drop.w*film*.43;
    if(wet>.27 && turf<.5 && floorReceiver && fade>.001) {
        float depression=waveAtLevel0(p*.024).b*.72+
            waveAtLevel0(vec2(.8*p.x-.6*p.y,.6*p.x+.8*p.y)*.051).b*.28;
        float threshold=mix(.86,.40,wet)+.10*soil;
        pool=smoothstep(threshold,threshold+.055,depression)*
             smoothstep(.34,.70,wet)*fade;
        // Domain stone has a thinner reflective film between the pooled
        // depressions. Reuse the same ray march rather than adding a second
        // reflection pass. Foot contacts and splash crests remain pool-only.
        float thinFilm=domain ? wet*.48*fade*smoothstep(.72,.92,n.z) : 0.;
        if(max(pool,thinFilm)>.001) {
            vec2 micro=(waveAt(p*.27+vec2(.038,-.031)*timeSec).rg-.5)*.015;
            vec2 ripple=drop.xy*.20;
            // Small wet-foot disturbance, shaded into the depth-tested
            // receiver itself. Height is encoded with the contact age; a
            // different stair, floor or roof cannot receive the same impact.
            for(int i=0;i<2;++i) {
                float impactCode=i==0 ? params[12].w : params[15].w;
                if(impactCode<32.) continue;
                float heightCode=floor(impactCode/16.);
                float age=(impactCode-heightCode*16.-1.)*.05;
                float floorHeight=(heightCode-32770.)/60.;
                if(age<0. || age>.60) continue;
                float sameFloor=1.-smoothstep(.075,.21,abs(worldPos.z-floorHeight));
                if(sameFloor<=0.) continue;
                vec2 center=i==0 ? params[7].zw : vec2(params[13].w,params[14].w);
                vec2 r=p-center;
                float radius2=dot(r,r);
                if(radius2>.25) continue;
                float radius=sqrt(radius2);
                vec2 dir=r/max(radius,.002);
                float petals=abs(dir.x*(dir.x*dir.x-3.*dir.y*dir.y));
                // Fine, uneven concentric ripples travel a few boot widths,
                // rather than one bright ground-spanning shockwave.
                float front=radius-(.045+age*.60)+.011*(petals-.5);
                float life=(1.-smoothstep(.15,.60,age))*sameFloor;
                float crest=1.-smoothstep(.008,.027,abs(front));
                float trough=1.-smoothstep(.009,.029,abs(front+.043));
                float echo=(1.-smoothstep(.007,.022,abs(front+.082)))*smoothstep(.10,.24,age);
                float kick=(1.-smoothstep(.045,.135,radius))*(1.-smoothstep(.045,.20,age));
                float splash=smoothstep(.64,.93,petals)*kick;
                ripple+=dir*(crest-.72*trough+.38*echo)*life*.095;
                rings+=(crest*.36-trough*.18+echo*.12+kick*.42+splash*.36)*life;
            }
            wetNormal=normalize(n+vec3(micro*max(pool,thinFilm)+ripple*pool,0.));
            float facing=clamp(dot(viewDir,wetNormal),0.,1.);
            float fresnel=.16+.84*pow(1.-facing,3.);
            vec3 ray=reflect(-viewDir,wetNormal);

            // Keep an environment sheen even when the screen-space ray
            // misses (especially when looking down). Use native sky/fog
            // tint and illumination; this is a rough, tinted fallback, not
            // a flat white mirror or an additional scene capture.
            color*=1.-pool*(.065+.035*soil+(domain ? 0. : .145*rain));
            float skyUp=clamp(ray.z,0.,1.);
            vec3 sky=mix(vec3(.53,.58,.62),vec3(.33,.44,.56),skyUp);
            sky=mix(sky,params[6].xyz,.55)*params[3].w;
            vec3 ambient=mix(color,sky,.55);
            float grout=.50+.50*smoothstep(.04,.23,dot(base,vec3(.2126,.7152,.0722)));
            float weight=pool*(.25+.58*fresnel)*grout*(1.-.40*soil);
            if(domain) {
                // Broken SSR hits should not jump between a white sky and
                // black stone. Keep a soft reflection even between puddles.
                ambient=color*(.93+sky*.20);
                weight=min(.46,thinFilm*(.38+.45*fresnel)*grout+weight*.42);
            }
            // Skip a ray that would be invisible at this roughness/coverage.
            // Fade its contribution into the existing subdued ambient film.
            vec4 refl=vec4(0.,0.,0.,0.);
            if(weight>.018) {
                refl=wetReflection(uv,worldPos,ray,n,d,.035);
                refl.a*=smoothstep(.018,.05,weight);
            }
            if(domain) {
                float luminance=dot(refl.rgb,vec3(.2126,.7152,.0722));
                refl.rgb*=1./(1.+1.25*luminance);
            }
            vec3 reflected=mix(ambient,refl.rgb,refl.a);
            color=mix(color,reflected,weight);
            color+=vec3(.15,.17,.18)*rings*pool;
            color+=vec3(.74,.86,.94)*(.18*drop.z+.20*drop.w)*pool;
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
        float dist2=dot(toLight,toLight);
        if(dist2>=radius*radius || dot(n,toLight)<=0. || dist2<.000004) continue;
        float dist=sqrt(dist2);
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
            float filmSpec=pow(clamp(dot(hv,wetNormal),0.,1.),domain ? 22. : 38.)*wet*(domain ? .48 : .17);
            float puddleSpec=pow(clamp(dot(hv,wetNormal),0.,1.),96.)*pool*(domain ? .48 : 1.55);
            vec3 specColor=domain && wall ? mix(base,vec3(1.,1.,1.),.18) : vec3(1.,1.,1.);
            color+=specColor*lightColor*strength*(drySpec+filmSpec+puddleSpec)*(1.-.47*soil);
        }
    }
    return vec4(clamp(color,0.,1.),1.);
}
)wet";
inline constexpr char RainOverlay[] = R"rain(
vec4 rainOverlay(vec2 uv,vec3 p,float material) {
    if(material<13.5) {
        float taper=mix(.26,1.,smoothstep(0.,.65,p.y))*(1.-.78*smoothstep(.83,1.,p.y));
        float edge=1.-smoothstep(taper*.32,taper,abs(p.x));
        float light=1.-smoothstep(.0,.38,abs(p.x+.14));
        float mask=edge*smoothstep(0.,.13,p.y)*(1.-smoothstep(.94,1.,p.y));
        return vec4(mix(vec3(.36,.53,.60),vec3(.80,.92,.96),light),mask*p.z*.78);
    }
    // A pinned droplet is a tiny lens, not a luminous sphere or trail.
    // Asymmetric surface tension creates an irregular oval; the dark
    // total-internal-reflection band and a bent image inside it are the
    // visible cues. Use screen derivatives for pixel AA on either API.
    vec2 q=vec2(p.x+.075*sin(p.y*4.2)+.060*p.y,
               p.y+.050*sin(p.x*4.8)-.025*p.x);
    float theta=atan(q.y/(abs(q.x)+.0001));
    float r=length(q)/(1.+.065*sin(theta*3.+.8)+.033*sin(theta*6.+1.2));
    float aa=clamp(.55*(length(dFdx(q))+length(dFdy(q))),.025,.20);
    float body=1.-smoothstep(1.-aa,1.,r);
    float meniscus=smoothstep(.59,.79,r)*(1.-smoothstep(.94,1.,r));
    // Darker on the lower-left, slightly clearer on the upper-right.
    float shadow=.74+.25*clamp(.5-.32*q.y-.22*q.x,0.,1.);
    float rim=meniscus*shadow;
    float crescent=(1.-smoothstep(.055,.19,abs(r-.78)))*
                   smoothstep(.35,.82,q.y)*smoothstep(-.76,-.15,q.x);
    if(params[6].w< -1.5) {
        // The interior is an optical image of the scene, compressed and
        // curved by the convex surface. The maximum displacement matches
        // LensSnapshotRects' local color copy padding.
        float sy=dFdy(p.y);
        vec2 scale=vec2(1./max(abs(dFdx(p.x)),.001),sign(sy)/max(abs(sy),.001));
        float cap=clamp(.008/max(params[4].w,.00001),.5,8.);
        vec2 shift=clamp(-q*scale*(.72+.38*smoothstep(.25,.88,r)),-cap,cap);
        vec2 low=params[5].xy-abs(params[5].zw)+params[4].zw*.5;
        vec2 high=params[5].xy+abs(params[5].zw)-params[4].zw*.5;
        vec2 refUV=clamp(uv+shift*params[4].zw,low,high);
        vec3 scene=sceneAt(refUV);
        vec3 soft=sceneAt(clamp(refUV+params[4].zw*vec2(.85,-.65),low,high));
        scene=mix(scene,soft,.18);
        vec3 color=scene*(1.-.94*rim);
        // A broad, weak reflection of ambient light, not a white sparkle.
        color+=vec3(.31,.37,.41)*crescent*.13;
        return vec4(clamp(color,0.,1.),body*(.84+.15*rim)*p.z);
    }
    // MSAA fallback retains the dark meniscus and faint reflected arc,
    // without resolving the entire framebuffer or sampling stale color.
    vec3 color=mix(vec3(.025,.035,.043),vec3(.35,.41,.45),crescent*.65);
    return vec4(color,body*(.045+.78*rim+.075*crescent)*p.z);
}
)rain";
// Material overlays preserve native geometry, illumination, tint and depth.
// Static ice has crystalline veins/frost and view-dependent clear glints;
// vertical liquid has gravity-aligned ribbons and broken descending foam.
inline constexpr char IceCascade[] = R"surface(
vec2 crystalHash(vec2 p) {
    return fract(sin(vec2(dot(p,vec2(127.1,311.7)),dot(p,vec2(269.5,183.3))))*43758.5453);
}
// Nearest crystal nucleus and bisector distance. Return a fixed per-cell
// facet seed rather than a scrolling noise field.
vec4 crystalFacet(vec2 p) {
    vec2 cell=floor(p), rel=fract(p), seed=vec2(0.,0.);
    float first=10., second=10.;
    vec2 closest=vec2(0.,0.), runner=vec2(0.,0.);
    for(int i=-1;i<=1;++i) for(int j=-1;j<=1;++j) {
        vec2 o=vec2(float(i),float(j));
        vec2 h=crystalHash(cell+o);
        vec2 delta=o+.13+.74*h-rel;
        float d=dot(delta,delta);
        if(d<first) {
            second=first; runner=closest; first=d; closest=delta; seed=h;
        } else if(d<second) {second=d; runner=delta;}
    }
    float seam=.5*(second-first)/max(.08,length(runner-closest));
    return vec4(seed, max(0.,seam),sqrt(first));
}
vec3 surfaceRefraction(vec2 uv,vec2 shift,float d,vec3 base) {
    vec2 q=uv+shift;
    if(anyOutside(q,params[5].xy,abs(params[5].zw))) return base;
    float z=distanceAt(q);
    // Only bend light through the surface, never pull foreground geometry
    // across the edge. Limit shifts to a few pixels at normal distances.
    if(z<d-.035-.006*d) return base;
    return sceneAt(q);
}
vec4 iceCascadeSurface(vec2 uv,vec3 world,float kind,float fragmentDepth) {
    vec3 n=receiverNormal(world);
    vec3 base=sceneAt(uv);
    vec3 eye=params[0].xyz-world;
    float d=-dot(eye,params[3].xyz);
    // Ice replays the identical native raster triangles. Use the actual
    // raster depth, not an independently reconstructed camera/position
    // dot product, for receiver visibility and distance. In particular,
    // a small camera reconstruction mismatch must not cause a moving
    // horizontal seam across the translucent frozen lake. Leave fall
    // optics on their existing path.
    if(kind<4.5 || kind>5.5) d=distanceFromDepth(clamp(fragmentDepth,0.,1.));
    // The authored Lake Hylia cliff spans thousands of world units.
    // Preserve the same waterfall material across the lake, not only at its foot.
    bool wideFall=kind>5.03 && kind<5.10;
    bool impact=kind>5.1 && kind<5.5;
    if(d<=.01 || d>((wideFall || impact) ? 185. : 125.)) return vec4(base,1.);
    float captured=distanceAt(uv);
    // Opaque native ice is replayed only at equal scene depth; translucent
    // native sheets use hardware LEQUAL and a foreground rejection.
    // A viewport with an odd origin can share a 2x2 derivative quad with
    // cleared depth outside the view. Keep ice helper lanes alive through
    // the mip samples and crack footprint, even when depth differs there.
    bool hiddenIce=captured<d-.025-.004*d || (kind>5.5 && abs(captured-d)>.026+.006*d);
    if(kind>4.5 && kind<5.5 && hiddenIce) return vec4(base,1.);
    vec3 v=eye/max(.0001,length(eye));
    if(dot(n,n)==0.) return vec4(base,1.);
    if(dot(n,v)<0.) n=-n;
    float facing=clamp(dot(n,v),0.,1.);
    float light=params[3].w;
    float fade=(wideFall || impact) ? 1.-smoothstep(85.,185.,d) : 1.-smoothstep(22.,70.,d);
    vec2 axis=vec2(n.y,-n.x);
    axis=length(axis)>.001 ? normalize(axis) : vec2(1.,0.);
    // Keep adjacent triangles consistently oriented across a two-sided sheet.
    if(axis.x<0. || (abs(axis.x)<.001 && axis.y<0.)) axis=-axis;
    if(kind>4.5 && kind<5.5) {
        // Aerated water: coherent, slowly descending ribbons with a quiet
        // transparent core and restrained fine highlights. Preserve the native
        // material instead of painting an opaque white/cyan curtain.
        vec2 p=vec2(dot(world.xy,axis),world.z);
        // Review pass: gravity bands move at one quarter of R11's phase rate.
        // Keep impact foam independently animated; neither affects native
        // texture scroll, pools, ice, or the shared scene clock.
        float t=params[0].w*.25;
        if(kind>5.1) {
            t=params[0].w*.40;
            // Known impact/spray geometry already has native alpha/tint. Use
            // the native composite to gate new white highlights so transparent
            // borders and gaps never become an opaque flat rectangle.
            vec4 billow=waveAt(world.xy*.17+vec2(t*.045,-t*.03));
            vec4 bubbles=waveAt(world.xy*.69+vec2(-t*.10,t*.085));
            float lum=dot(base,vec3(.24,.53,.23));
            float mask=smoothstep(.44,.84,lum);
            float froth=smoothstep(.40,.77,billow.b*.64+bubbles.b*.36);
            // Breaking whitewater continues in clear weather. Sample the
            // vertical component too, so upright spray does not smear.
            vec2 jetUV=world.xy+vec2(.29,.61)*world.z;
            float jet=waveAt(jetUV*.86+vec2(.11,-.62)*t).b;
            float flecks=smoothstep(.54,.75,jet*.72+bubbles.b*.28);
            vec3 mist=mix(base,vec3(.90,.98,1.),.08+froth*.36+flecks*.29);
            mist+=vec3(.12,.14,.15)*flecks*froth;
            return vec4(clamp(mix(base,mist,mask*fade*.65),0.,1.),1.);
        }
        // The native curtain remains the primary color and texture.
        // All three spatial scales advect together at approximately .27
        // world-scale units/s (about one quarter of R11), reducing flicker.
        // Stretch the vertical patterns so they read as long liquid ribbons
        // instead of many tiny flashes. Halve phase coefficients with spatial
        // frequency to retain the slower world-space travel rate.
        vec4 broad=waveAt(p*vec2(.28,.036)+vec2(0.,t*.037));
        vec2 flow=p+vec2((broad.r-.5)*.07,0.);
        vec4 curtain=waveAt(flow*vec2(.75,.059)+vec2(broad.r*.012,t*.065));
        vec4 strands=waveAt(flow*vec2(1.55,.105)+vec2(curtain.r*.018,t*.1125));
        vec4 pearls=waveAt(flow*vec2(2.35,.155)+vec2(0.,t*.165));
        float luma=dot(base,vec3(.2126,.7152,.0722));
        float ribbon=(curtain.b-.5)*.62+(strands.b-.5)*.30+(pearls.b-.5)*.08;
        float rim=pow(1.-facing,2.4);
        // Very small local changes to the *existing* texture. Do not read a
        // shifted scene color across the edge of an alpha waterfall curtain.
        vec3 normal=normalize(n+vec3(axis,0.)*(curtain.r-.5)*.26+
                              vec3(0.,0.,(strands.g-.5)*.16));
        vec3 halfV=normalize(v+normalize(vec3(-.37,.54,.76)));
        float glint=pow(clamp(dot(normal,halfV),0.,1.),38.);
        float lace=smoothstep(.52,.83,curtain.b*.24+strands.b*.64+pearls.b*.12);
        float sheen=(.025+lace*.046+glint*.028+rim*.024)*smoothstep(.06,.38,luma);
        vec3 color=base*(1.+ribbon*.32)+vec3(.35,.56,.60)*sheen*(.65+.35*light);
        color+=waterLocalGlint(world,normal,v)*.15;
        return vec4(clamp(mix(base,color,fade),0.,1.),1.);
    }
    // Polished ice: transmit the native composite and reflect actual visible
    // geometry. The material is clear, not a diffuse blue/frosted coating.
    // Opaque native ice still owns its depth; the translucent variant retains
    // the already-composited view of the substrate.
    vec2 p=abs(n.z)>.68 ? world.xy : vec2(dot(world.xy,axis),world.z);
    vec3 tangent=normalize(vec3(axis,0.));
    vec3 bitangent=normalize(cross(n,tangent));
    vec4 grain=waveAt(p*.076+vec2(.31,.63));
    vec4 micro=waveAt(p*.56+vec2(.21,.37));
    // Only a sparse stationary fracture layer. The authored ice texture
    // already includes larger veins; do not paint a second white lattice.
    vec2 p0=p*vec2(.255,.47)+(grain.rg-.5)*.125;
    vec4 fracture=crystalFacet(p0);
    float px=max(.003,min(.08,length(dFdx(p0))+length(dFdy(p0))));
    if(hiddenIce) return vec4(base,1.);
    float split=1.-smoothstep(.001,.004+px*.35,fracture.z);
    float bevel=smoothstep(.001,.004+px*.10,fracture.z)*
                (1.-smoothstep(.005,.010+px*.17,fracture.z));
    float breakup=smoothstep(.43,.76,grain.b*.53+micro.b*.24+fracture.x*.23);
    float darkCrack=split*breakup;
    float edgeGlint=bevel*breakup*(.15+.85*fracture.y);

    // Preserve the detail below the surface. Neutral absorption, without
    // adding any milky scattering or opaque blue volume color.
    vec3 transmitted=base;
    if(kind<4.5) {
        // The frozen pool still has native translucent depth. Bend the
        // already-composited view below it by a few display pixels, without
        // pulling any foreground geometry through the ice or over the edge.
        // Distortion is static in world space and stronger at fracture rims.
        float pixels=clamp(1./(1080.*abs(params[4].w)),.45,1.5);
        vec2 bend=(micro.rg-.5)*1.25+(grain.rg-.5)*.52+
                  (fracture.xy-.5)*edgeGlint*1.7;
        bend+=vec2(dot(v,tangent),dot(v,bitangent))*.36;
        vec2 offset=bend*params[4].zw*4.2*pixels;
        offset.y*=sign(params[5].w);
        transmitted=mix(base,surfaceRefraction(uv,offset,d,base),.74);
    }
    float luminance=dot(transmitted,vec3(.2126,.7152,.0722));
    vec3 transmission=mix(transmitted,vec3(luminance,luminance,luminance),.11)*vec3(.75,.83,.88);
    transmission*=1.-darkCrack*.22;

    // A near-flat normal makes real reflections recognizable instead of
    // rippled like water. Reflection misses smoothly return to transmission
    // and a narrow, neutral environment highlight.
    vec3 normal=normalize(n+tangent*((micro.r-.5)*.014+(grain.r-.5)*.020)+
                          bitangent*(micro.g-.5)*.016);
    vec3 reflected=reflect(-v,normal);
    float fresnel=.12+.85*pow(1.-clamp(dot(normal,v),0.,1.),2.5);
    vec3 ambient=mix(vec3(.39,.42,.44),params[6].rgb,.30);
    float skyFacing=smoothstep(-.12,.92,reflected.z);
    vec3 environment=ambient*mix(.55,1.15,skyFacing)*light;
    vec3 color=mix(transmission,environment,.045+.24*fresnel);
    // Only ice snapshots request a full scene copy; falls/spray still use
    // local bounds. The shared reflection routine rejects hits below the
    // receiver plane and fades at screen edges. No extra render target.
    float reflectionReach=1.-smoothstep(20.,42.,d);
    if(reflectionReach>.001) {
        vec4 hit=wetReflection(uv,world,reflected,n,d,.105);
        float reflectWeight=(.72+.26*fresnel)*hit.a*reflectionReach;
        color=mix(color,hit.rgb*mix(.87,1.,light),reflectWeight);
    }
    vec3 halfV=normalize(v+normalize(vec3(-.34,.63,.70)));
    float shine=pow(clamp(dot(normal,halfV),0.,1.),148.);
    float gloss=pow(clamp(dot(normal,halfV),0.,1.),48.);
    color+=vec3(.74,.80,.83)*(edgeGlint*.19+gloss*.055+shine*.46)*light;
    color+=waterLocalGlint(world,normal,v)*.93;
    // Keep native colored highlights without flooding the surrounding ice.
    float red=smoothstep(.075,.29,base.r-max(base.g,base.b));
    color=mix(color,base*.96+vec3(.39,.23,.28)*(edgeGlint*.12+shine*.35),red*.94);
    color=mix(base,color,fade*.96);
    return vec4(clamp(color,0.,1.),1.);
}
)surface";
inline std::string Source(bool dx, bool msaa = false, bool fog = false) {
    std::string s = dx && msaa ? "#define WATER_MS 1\n" : "";
    s += dx ? DXPrefix : GLPrefix;
    if (fog) {
        s += dx ? R"fog(
Texture2D<float4> fogTex : register(t3);
float4 fogAt(float2 q) { return fogTex.SampleLevel(borderSampler,q,0); }
float4 fogNoiseAt(float2 q) { return waveTex.SampleLevel(waveSampler,q,0); }
float rsqrtCompat(float q) { return rsqrt(q); }
)fog"
                : R"fog(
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
    s += IceCascade;
    s += RainOverlay;
    s +=
        dx ? "float4 WaterPS(Stream i):SV_TARGET {float2 uv=i.pos.xy*params[4].zw; if(i.surfaceClass>12.5) return "
             "rainOverlay(uv,i.pointWS,i.surfaceClass); if(i.surfaceClass>3.5 && i.surfaceClass<6.5) return "
             "iceCascadeSurface(uv,i.pointWS,i.surfaceClass,i.pos.z); if(params[6].w>1.5) return "
             "wetSurface(uv,i.pointWS,i.surfaceClass,i.pos.z); return waterSurface(uv,i.pointWS);}"
           : "void main(){ vec2 uv=gl_FragCoord.xy*params[4].zw; if(surfaceClass>12.5) "
             "outputColor=rainOverlay(uv,place,surfaceClass); else if(surfaceClass>3.5 && surfaceClass<6.5) "
             "outputColor=iceCascadeSurface(uv,place,surfaceClass,gl_FragCoord.z); else if(params[6].w>1.5) "
             "outputColor=wetSurface(uv,place,surfaceClass,gl_FragCoord.z); else outputColor=waterSurface(uv,place); }";
    return s;
}
} // namespace Fast::FieldWater
