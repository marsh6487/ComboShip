#pragma once
#include "fast/FieldWater.h"
#include "fast/FieldSkyShader.h"
#include "fast/FieldFogShader.h"
#include "fast/FieldEnvironmentShader.h"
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
out float fallCoverage;
void main() {
    gl_Position = position; place = world; surfaceClass = materialClass;
    fallCoverage = 1. - 4. * fract(materialClass * 16.);
}
)water";

inline constexpr char GLPrefix[] = R"water(#version 150
uniform sampler2D sceneTex, depthTex, waveTex;
uniform vec4 params[16], coverData[14], effectStrength[4];
in vec3 place;
flat in float surfaceClass;
in float fallCoverage;
out vec4 outputColor;
float readZ(vec2 q) { return textureLod(depthTex,q,0.).r; }
vec3 sceneAt(vec2 q) { return textureLod(sceneTex,q,0.).rgb; }
vec4 waveAt(vec2 q) { return texture(waveTex,q); }
vec4 waveAtLevel0(vec2 q) { return textureLod(waveTex,q,0.); }
vec4 waveAtGrad(vec2 q,vec2 dx,vec2 dy) { return textureGrad(waveTex,q,dx,dy); }
)water";
inline constexpr char DXPrefix[] = R"water(
cbuffer Water : register(b0) { float4 params[16]; float4 coverData[14]; float4 effectStrength[4]; };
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
float4 waveAtGrad(float2 q,float2 dx,float2 dy) { return waveTex.SampleGrad(waveSampler,q,dx,dy); }
struct Stream { float4 pos : SV_POSITION; float3 pointWS : TEXCOORD0; nointerpolation float surfaceClass : TEXCOORD1; float fallCoverage : TEXCOORD2; };
Stream WaterVS(float4 position : POSITION, float3 world : TEXCOORD0, float materialClass : TEXCOORD1) {
    Stream o; o.pos = position; o.pointWS = world; o.surfaceClass = materialClass;
    o.fallCoverage = 1. - 4. * frac(materialClass * 16.); return o;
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
inline constexpr char CelestialWater[] = R"water(
// Approximate the far hemisphere only when a wave looks outside the
// captured sky. Use the R12 stereographic projection and the same galaxy
// plane, star catalog and frame time, with a lower frequency dust field.
float waterStarHash(vec2 p) { return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453); }
vec3 distantWaterSky(vec3 r,float fade) {
    float h=max(r.z,0.);
    float storm=params[15].w;
    vec3 c=mix(vec3(.11,.19,.34),vec3(.013,.024,.083),pow(h,.60));
    float gain=params[13].w*smoothstep(.05,.32,h);
    if(gain<=0.) return c;
    float t=params[14].w;
    float ca=cos(t*.008),sa=sin(t*.008);
    vec2 stellar=r.xy*(2.12/(1.+h));
    vec2 q=vec2(ca*stellar.x+sa*stellar.y,-sa*stellar.x+ca*stellar.y);
    vec3 axis=normalize(vec3(.66*ca+.40*sa,.66*sa-.40*ca,.47));
    vec4 dust=waveAtLevel0(q*vec2(.25,.44)+vec2(.17,.41));
    float lat=dot(r,axis)+(dust.b-.5)*.10;
    float band=exp(-lat*lat*25.);
    vec3 spectrum=mix(vec3(.07,.57,1.),vec3(.34,.20,1.),smoothstep(.22,.53,dust.a));
    spectrum=mix(spectrum,vec3(1.,.21,.64),smoothstep(.50,.73,dust.a));
    spectrum=mix(spectrum,vec3(.15,1.,.79),.65*smoothstep(.65,.95,dust.r));
    c+=spectrum*band*(.09+.64*dust.b)*(1.-storm*.51)*gain;
    // Subpixel points cannot survive grazing-distance wave filtering.
    if(fade>.998) return c;
    vec2 grid=stellar*46.;
    vec2 id=floor(grid);
    float star=waterStarHash(id+vec2(47.,11.));
    if(star>.78) {
        vec2 sep=fract(grid)-.34-.32*vec2(waterStarHash(id+2.),waterStarHash(id+5.));
        float flux=.76+.24*sin(t*(2.1+star*2.6)+star*128.);
        c+=vec3(.79,.88,1.)*gain*(1.-.75*storm)*smoothstep(.78,1.,star)*flux*
            exp(-dot(sep,sep)*46.)*(1.-fade);
    }
    return c;
}
vec3 celestialWater(vec3 ray,float fade,vec2 bend) {
    vec4 vp=params[5];
    float along=dot(params[3].xyz,ray);
    vec3 c=vec3(0.,0.,0.);
    float inSky=0.;
    if(along>.05) {
        vec2 off=vec2(dot(params[1].xyz,ray)*params[1].w,dot(params[2].xyz,ray)*params[2].w)/along;
        vec2 q=vp.xy+vp.zw*off;
        if(!anyOutside(q,vp.xy,abs(vp.zw)) && readZ(q)>=.999999) {
            inSky=1.-smoothstep(.83,.997,max(abs(off.x),abs(off.y)));
            c=sceneAt(q);
        }
    }
    if(inSky<1.) c=mix(distantWaterSky(ray,fade),c,inSky);
    // OoT's crescent is at (-.08, .46) in the angular sky projection.
    // Keep the silver path broken by the existing surface wave field.
    if(params[12].w>=0. && ray.y>0. && abs(ray.x)<.40 && abs(ray.z-.40610)<.39) {
        float az=dot(ray.xy,vec2(.9977786,.0666173));
        float dy=ray.z-.40610;
        float width=.033+.085*smoothstep(.0,.55,ray.z);
        float path=exp(-az*az/(width*width)-dy*dy/.0182);
        float glitter=pow(clamp(.51+4.5*bend.y+1.95*bend.x,0.,1.),5.);
        float rgb=params[12].w;
        vec3 moon=vec3(floor(rgb/65536.),floor(rgb/256.)-256.*floor(rgb/65536.),rgb-256.*floor(rgb/256.))/255.;
        float visibility=mix(1.-.67*params[15].w,.25+.75*smoothstep(.22,.77,c.g),inSky);
        c+=moon*visibility*path*(.12+3.15*glitter);
    }
    return c;
}
)water";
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
vec4 waterHit(vec2 uv, vec3 ray, float d, bool celestial) {
    vec4 vp=params[5];
    float along=dot(params[3].xyz,ray);
    if (along<.05) return vec4(0.,0.,0.,0.);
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
        float depth=readZ(q);
        // Clear depth is sky, not an opaque wall at the far plane. Leave
        // those rays to the celestial sampler instead of refining a false hit.
        if(celestial && depth>=.999999) { last=k; continue; }
        float sceneD=distanceFromDepth(depth);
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
            return vec4(sceneAt(q),confidence);
        }
        last=k;
    }
    return vec4(0.,0.,0.,0.);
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
    float width=.018+.013*age+.012*smoothstep(4.,17.,d);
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
    bool poison=params[7].w>.5;
    vec3 rainLight=(poison ? vec3(.93,.76,1.) : vec3(.76,.91,1.))*(.18*drop.z+.58*drop.w);
    vec4 a=waveAt(p*.108+timeSec*vec2(.044,-.016));
    vec4 b=waveAt(vec2(.77*p.x+.64*p.y,-.64*p.x+.77*p.y)*.196+timeSec*vec2(.027,-.04)+a.rg*.024);
    // No scene or depth copy for this uniform branch. Hardware alpha
    // blending supplies the undistorted bed underneath the surface.
    if (params[6].w<-.5) {
        vec2 slopes=(a.rg-.5)*.29+(b.rg-.5)*.21;
        vec3 normalLite=normalize(vec3(slopes+drop.xy*.26,1.));
        float rim=1.-clamp(dot(viewDir,normalLite),0.,1.);
        vec3 tint=poison ? mix(vec3(.47,.072,.61),vec3(.86,.61,.96),rim*rim*rim)
                         : mix(vec3(.016,.50,.58),vec3(.67,.86,.95),rim*rim*rim);
        float sparkle=clamp(dot(normalLite,normalize(viewDir+normalize(vec3(-.83,.56,.37)))),0.,1.);
        float gleam=pow(sparkle,680.)*smoothstep(.52,.98,illumination);
        tint+=vec3(.96,.92,.78)*gleam+(poison ? vec3(.14,.052,.17) : vec3(.02,.08,.092))*(a.b+b.b-.9);
        tint+=waterLocalGlint(worldPos,normalLite,viewDir)+rainLight;
        return vec4(mix(tint*illumination,params[6].xyz,smoothstep(29.,129.,d)*.8),
                    clamp((poison ? .69 : .51)+.42*rim*rim+.5*gleam,.0,1.));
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
    // Keep the poisonous hue even over the shallow, bright swamp floor.
    // Reuse the wave samples for drifting violet variation without another lookup.
    if(poison) {
        bottom=bottom*vec3(.83,.38,.91)+vec3(.40,.045,.59)*(.34+.20*pattern)*illumination;
    } else {
        bottom=bottom*vec3(.78,1.06,1.04)+vec3(.44,.81,.66)*pattern*(params[7].z>.5 ? .055 : .37)*illumination;
    }
    float optical=min(6.,.58*path+.86*shore);
    vec3 transmission=exp(-vec3(1.43,.56,.44)*optical);
    vec3 deep=vec3(.024,.379,.475)+.14*vec3(0.,1.,.69)*exp(-shore*.79);
    if(poison) {
        float drift=smoothstep(.44,1.50,a.b+b.b);
        transmission=exp(-vec3(.63,1.92,.54)*(optical+.40));
        deep=mix(vec3(.235,.037,.32),vec3(.47,.092,.57),drift)+vec3(.078,.025,.083)*exp(-shore*.79);
    }
    vec3 color=mix(deep*illumination,bottom,transmission);
    color+=(poison ? vec3(.055,.012,.082) : vec3(0.,.051,.075))*(1.-facing)*illumination;
    vec3 sky=mix(vec3(.77,.89,.96),vec3(.24,.60,.86),clamp(viewDir.z,0.,1.))*illumination;
    if(params[6].w>.5 && viewDir.z>.001) {
        vec3 ray=reflect(-viewDir,normalize(vec3(bend*.31,1.)));
        // A successful dynamic sky packet supplies the night factor. Do
        // not alter toxic pools or the cheaper non-reflective water modes.
        float night=params[7].x;
        bool celestial=night>.001 && !poison;
        vec4 hit=waterHit(uv,ray,d,celestial);
        if(celestial) {
            // Opaque reflection fully covers the sky, skip all sky work.
            if(hit.a<1.) sky=mix(sky,celestialWater(ray,fade,bend),night);
            float depth=1.-exp(-.50*path);
            color=mix(color,vec3(.011,.048,.115)+vec3(.008,.155,.144)*exp(-.32*path),night*depth*.81);
            float grazing=pow(1.-clamp(viewDir.z,0.,1.),3.);
            fresnel=mix(fresnel,.47+.48*grazing,night*(.42+.58*depth));
        }
        sky=mix(sky,hit.rgb,hit.a);
    }
    if(poison) {
        sky*=vec3(1.,.81,1.);
        fresnel*=.82;
    }
    color=mix(color,sky*vec3(.98,1.,1.03),fresnel);
    vec3 halfV=normalize(viewDir+normalize(vec3(-.83,.56,.37)));
    float spec=clamp(dot(halfV,n),0.,1.);
    if(illumination>.52)
        color+=vec3(1.,.91,.66)*(.14*pow(spec,97.)+2.22*pow(spec,1450.))*(1.-fade*.86)*smoothstep(.52,.98,illumination);
    float band=max(.006,.024+.075*a.b+.026*sin(timeSec*3.+b.a*6.+p.x*3.));
    float foam=(1.-smoothstep(0.,band,shore))*smoothstep(.46,1.06,b.a+.36*c.a);
    float edging=(1.-smoothstep(.003,.019,abs(shore-band)))*smoothstep(.76,1.14,c.a+b.b);
    vec3 froth=poison ? vec3(.91,.68,.98) : vec3(.89,1.,.974);
    color=mix(color,froth*illumination,clamp(foam*.81+edging*.44,0.,1.));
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
// Broad storm light on damp masonry and a more directional sky
// highlight on rippled paving. The existing reflected-scene sample
// carries the lit buildings. A low diffuse floor keeps wet brick readable.
vec3 stormResponse(vec3 base,vec3 normal,vec3 viewDir,float coat,float pool,float flash) {
    vec3 source=normalize(vec3(-.38,.79,.54));
    float diffuse=.26+.74*max(0.,dot(normal,source));
    float sky=clamp(dot(reflect(-viewDir,normal),source),0.,1.);
    float gloss=pow(sky,8.)*.38+pow(sky,46.)*.56;
    vec3 silver=vec3(.65,.78,1.);
    vec3 porous=(.13+.94*sqrt(max(base,vec3(0.,0.,0.))))*diffuse;
    float fill=(.035+.42*sqrt(max(0.,dot(base,vec3(.25,.64,.11)))))*coat;
    return silver*flash*(fill+porous*(.72*coat+.38*pool)+(.15*coat+.57*pool)*gloss);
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
    if(d<=.01 || d>=48. || abs(distanceAt(uv)-d)>.026+.006*d)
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
    bool sceneLighting=params[6].w>=2.25 && params[6].w<2.5;
    if(sceneLighting) {
        float mask=floor((params[6].w-2.25)*16.+.5);
        bool receivesFilm=architecture ? mask>=2. : (mask==1. || mask==3.);
        if(!receivesFilm) { wet=0.; rain=0.; }
    }
    if(wet<=0. && params[8].w<=0. && params[9].w<=0. && params[10].w<=0. && params[11].w<=0.)
        return vec4(base,1.);
    bool wall=(material>6.5 && material<7.5) || (material>8.5 && material<10.5);
    bool floorReceiver=!architecture && !wall && slope>=.7;
    if(!floorReceiver) { if(dot(n,-incident)<0.) n=-n; }
    else if(n.z<0.) n=-n;
    vec3 viewDir=-incident/max(.0001,length(incident));
    if(dot(n,viewDir)<=0.) return vec4(base,1.);
    // Heights are shared with falling rain. Preserve naturally damp stone.
    if (floorReceiver && !domain && coverData[0].z > .5) {
        vec2 grid=(vec2(worldPos.x,-worldPos.y)-coverData[0].xy)/1.5;
        if(min(grid.x,grid.y)>=0. && max(grid.x,grid.y)<7.) {
            int cell=int(grid.y)*7+int(grid.x);
            float roof=coverData[1+cell/4][cell%4];
            float shade=smoothstep(.62,1.28,roof-worldPos.z);
            wet*=1.-shade;
            rain*=1.-shade;
        }
    }
    float turf=material<1.5?1.:0.;
    float soil=(material>2.5 && material<3.5)?1.:0.;
    vec2 p=worldPos.xy;
    float timeSec=params[0].w;
    float fade=1.-smoothstep(19.,48.,d);
    // Damp surface remains opaque with its original paving, dirt and grass
    // texture. Depression field is world-anchored and never follows camera.
    float absorb=.14+.10*turf+.14*soil+(wall?.09:0.);
    if(domain) absorb=wall ? .31 : .29;
    if(architecture) absorb=wall ? .18 : .16;
    vec3 color=base*(1.-wet*absorb);
    vec3 wetNormal=n;
    float coatGloss=0.;
    if(architecture && wet>0.) {
        // A continuous film follows the surface. Only the small beads move,
        // along projected gravity. Rain changes their strength, never phase.
        vec3 gravity=vec3(0.,0.,-1.);
        vec3 downhill=gravity-n*dot(n,gravity);
        float grade=length(downhill);
        downhill=grade>.001 ? downhill/grade : vec3(1.,0.,0.);
        vec3 across=normalize(cross(n,downhill));
        vec2 flowUV=vec2(dot(worldPos,across),dot(worldPos,downhill));
        // Static capillary patches leave mortar and sheltered pores rough.
        // Distort the downhill flow across these patches, without moving the
        // substrate. The two advection rates wrap on the 12000 second clock.
        vec4 patches=waveAtLevel0(flowUV*vec2(.057,.024));
        vec4 pores=waveAtLevel0(flowUV*vec2(.27,.11)+patches.rg*.021);
        float albedo=dot(base,vec3(.2126,.7152,.0722));
        float grain=smoothstep(.018,.24,albedo);
        float film=smoothstep(.27,.72,patches.b*.55+pores.b*.29+grain*.16);
        float close=1.-smoothstep(12.,35.,d);
        float live=close*rain*smoothstep(.04,.40,grade);
        vec2 track=flowUV+vec2((patches.b-.5)*.19+(pores.b-.5)*.038,(pores.b-.5)*.08);
        float clockPhase=fract(timeSec/1000.);
        vec4 beads=vec4(.5,.5,.5,.5), sheet=beads;
        if(live>0.) {
            beads=waveAtLevel0(track*vec2(.46,.205)-vec2(0.,fract(clockPhase*(wall ? 72. : 51.))));
            sheet=waveAtLevel0(track*vec2(.17,.048)-vec2(0.,fract(clockPhase*(wall ? 21. : 15.))));
        }
        // Fixed channels collect water. Only the thickness and local normal
        // vary as rain arrives. Never paint bright moving beads on the wall.
        float channel=smoothstep(.30,.72,patches.b*.42+pores.b*.40+grain*.18);
        float flow=live*channel*smoothstep(.29,.69,sheet.b*.72+beads.b*.28);
        float smoothFilm=clamp(.29+.64*film+.18*flow,0.,1.);
        vec2 tilt=(pores.rg-.5)*mix(.09,.018,smoothFilm)+(patches.rg-.5)*.052;
        tilt+=live*(.18+.82*channel)*((sheet.rg-.5)*.082+(beads.rg-.5)*.036);
        wetNormal=normalize(n+across*tilt.x+downhill*tilt.y);
        vec3 ray=reflect(-viewDir,wetNormal);
        float fresnel=.16+.84*pow(1.-clamp(dot(wetNormal,viewDir),0.,1.),3.);
        float coat=wet*(.46+.54*grain)*(.42+.63*smoothFilm);
        coatGloss=coat*close;
        vec3 sky=mix(vec3(.53,.58,.62),vec3(.33,.44,.56),clamp(ray.z,0.,1.));
        sky=mix(sky,params[6].xyz,.55)*params[3].w;
        float skyView=smoothstep(-.25,.62,ray.z);
        // Grazing roof tiles catch more sky. Vertical faces keep the native
        // grain under a broken, cool reflection when scenery is off screen.
        // Let saturated patches pick up the same sky and scene as paving.
        // Keep the grain visible in the gaps between rivulets.
        float polish=smoothstep(.24,.94,smoothFilm);
        // Use the native luminance as a local exposure estimate in shadow.
        sky*=.25+.75*smoothstep(.008,.19,albedo);
        vec3 reflected=mix(base*.86,sky,(wall ? .12 : .14)+.15*skyView+.13*polish);
        float weight=coat*(.17+.56*fresnel)*(.74+.26*polish);
        float reach=close*smoothstep(.27,.56,wet)*smoothstep(.065,.16,weight);
        if(reach>.001 && dot(ray,n)>.015) {
            vec4 hit=wetReflection(uv,worldPos,ray,n,d,.035);
            vec3 localHit=hit.rgb/(1.+.65*max(hit.r,max(hit.g,hit.b)));
            reflected=mix(reflected,localHit,reach*hit.a*(wall ? .46 : .62)*(.62+.38*polish));
        }
        color*=1.+wet*(.032-.143*film-.089*flow);
        color=mix(color,reflected,min(weight,.72));
        float glint=pow(clamp(dot(ray,normalize(vec3(-.25,.57,.78))),0.,1.),28.);
        color+=sky*coat*(.08*glint+.038*flow*fresnel);
    }
    if(wall && !architecture) {
        // A damp stone film glances along the wall rather than creating
        // impossible horizontal puddles on the rock face.
        float rim=pow(1.-clamp(dot(n,viewDir),0.,1.),3.);
        color+=wet*rim*mix(base,params[6].xyz,.22)*.15;
    }
)wet";
// MSVC limits each source literal. Join at runtime without changing shader whitespace.
inline constexpr char WetPuddles[] = R"wet(    float pool=0.;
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
                // Circular, continuously shaded water displacement, with
                // subtle asymmetric crest brightness rather than six faces.
                float arc=.5+.5*dot(dir,vec2(.6,.8));
                // Boot-scale displaced water: an uneven widening front,
                // a darker trough and two thin wakes. The normal drives
                // the same scene reflection as the untouched puddle.
                float front=radius-(.045+age*.69);
                float px=clamp((abs(dFdx(radius))+abs(dFdy(radius)))*.55,.003,.022);
                float life=(1.-smoothstep(.20,.60,age))*sameFloor;
                float crest=1.-smoothstep(.006,.014+px,abs(front));
                float trough=1.-smoothstep(.009,.026+px,abs(front+.033));
                float echo=(1.-smoothstep(.003,.012+px,abs(front+.070)))*smoothstep(.07,.18,age);
                float wake=(1.-smoothstep(.003,.010+px,abs(front+.115)))*smoothstep(.16,.30,age);
                float kick=(1.-smoothstep(.018,.095,radius))*(1.-smoothstep(.035,.18,age));
                // Short crown bursts travel outward and break into beads.
                float crown=1.-smoothstep(.005,.018+px,abs(radius-(.028+age*.43)));
                float splash=crown*(.32+.28*arc)*(1.-smoothstep(.065,.23,age));
                float lightArc=.52+.48*abs(dot(dir,normalize(vec2(-.35,.81))));
                ripple+=dir*(crest-.82*trough+.48*echo-.22*wake)*life*.19;
                rings+=(crest*(.70+.62*lightArc)-trough*.36+echo*.41+wake*.21+kick*.54+splash*.65)*life;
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
            // Reflection contrast plus a narrow, exposure-dependent glint.
            vec3 contactTint=mix(vec3(.25,.31,.36),sky,.36);
            color+=contactTint*rings*pool*(.55+.45*params[3].w);
            // Natural impacts must remain readable over reflected buildings,
            // including at night. Ring crests and the brief crown are
            // separate from the player's much broader contact wake.
            float rainGlint=clamp(.48*drop.z+.52*drop.w,0.,.8);
            color=mix(color,vec3(.73,.84,.90),rainGlint*pool*.70);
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
        // Preserve the texture in shadow and roll off smoothly at the native radius.
        if(sceneLighting) {
            vec3 diffuse=sqrt(max(base,vec3(0.,0.,0.)))*(vec3(1.,1.,1.)-base);
            color+=diffuse*lightColor*(strength*1.18)*(1.-.25*turf);
        }
        color+=base*lightColor*strength*(.12+.08*wet)*(1.-.30*turf);
        if(turf<.5) {
            vec3 hv=lightDir+viewDir;
            hv/=max(.0001,length(hv));
            float drySpec=pow(clamp(dot(hv,n),0.,1.),18.)*.035;
            float filmSpec=pow(clamp(dot(hv,wetNormal),0.,1.),domain ? 22. : 38.)*wet*(domain ? .48 : .17);
            if(architecture && coatGloss>0.) {
                float shine=clamp(dot(hv,wetNormal),0.,1.);
                filmSpec+=coatGloss*(.33*pow(shine,24.)+.97*pow(shine,121.));
            }
            float puddleSpec=pow(clamp(dot(hv,wetNormal),0.,1.),96.)*pool*(domain ? .48 : 1.55);
            vec3 specColor=domain && wall ? mix(base,vec3(1.,1.,1.),.18) : vec3(1.,1.,1.);
            color+=specColor*lightColor*strength*(drySpec+filmSpec+puddleSpec)*(1.-.47*soil);
        }
    }
    float strike=clamp(params[3].w-1.,0.,1.);
    if(strike>0. && wet>0. && !domain) {
        float coat=architecture ? wet*(.60+.40*coatGloss) : wet*(wall ? .6 : .20);
        color+=stormResponse(base,wetNormal,viewDir,coat,pool,strike);
    }
    float visibility=1.-smoothstep(architecture ? 10. : 19.,architecture ? 32. : 48.,d);
    return vec4(mix(base,clamp(color,0.,1.),visibility),1.);
}
)wet";
static_assert(sizeof(WetSurface) <= 16000 && sizeof(WetPuddles) <= 16000,
              "Split large wetness shader fragments before reaching the MSVC literal limit.");
inline constexpr char RainOverlay[] = R"rain(
vec4 rainOverlay(vec2 uv,vec3 p,float material) {
    if(material>16.5) {
        if(material<17.5 || material>=19.) {
            // Broaden the optical profile by the pixel footprint, conserving
            // its integrated brightness. This avoids dotted distant streaks.
            float pixel=clamp(abs(dFdx(p.x))+abs(dFdy(p.x)),.002,2.);
            float alongPixel=clamp(abs(dFdx(p.y))+abs(dFdy(p.y)),.002,.6);
            float along=smoothstep(-1.,-.55+alongPixel*.25,p.y)*
                        (1.-smoothstep(.05-alongPixel*.25,1.,p.y));
            // A bright moving head and a softer tail share a finite exposure.
            float tip=1.-smoothstep(-.62,.77,p.y);
            float sigma=.095+.134*tip;
            float broad=sqrt(sigma*sigma+pixel*pixel*.0833);
            float x=p.x/broad;
            float core=exp(-.5*x*x)*sigma/broad;
            float halo=exp(-4.8*p.x*p.x);
            float glint=exp(-1.8*(x-.55)*(x-.55))*sigma/broad;
            float support=1.-smoothstep(.68,1.,abs(p.x));
            float energy=(.77*core+.075*halo+.155*glint)*support*(.59+.75*tip);
            // Share the wet surface sky tint and light envelope. Local lamps
            // were resolved per drop, without a scene copy or per-pixel loop.
            float detail=0.;
            float lightCode=floor((material-17.)*640.+.5);
            if(material>=19.) {
                float code=floor((material-(material>=19.5 ? 19.5 : 19.))*4096.+.5);
                detail=floor(code/256.)/7.;
                lightCode=code-floor(code/256.)*256.;
            }
            float lamp=floor(lightCode/16.)/15.;
            float warmth=(lightCode-floor(lightCode/16.)*16.)/7.5-1.;
            vec3 sky=mix(vec3(.53,.58,.62),params[6].xyz,.55);
            sky=mix(vec3(.25,.38,.46),sky,.72);
            vec3 lampTint=mix(vec3(.62,.83,1.),vec3(1.,.75,.46),.5+.5*warmth);
            // Condensed highlights reflect a much brighter part of the
            // sky than the diffuse distance fog. Keep the tail translucent.
            vec3 tint=mix(sky,vec3(.91,.96,1.),.42+.17*tip+.32*glint);
            tint=mix(tint,lampTint,min(.72,lamp*.72));
            float sceneLight=clamp(params[3].w,1.,2.);
            tint=mix(tint,vec3(.69,.82,1.),(sceneLight-1.)*.65);
            vec4 streak=vec4(clamp(tint,0.,1.),min(.86,p.z*along*energy*sceneLight));
            if(detail>0.) {
                // Match the four-section silhouette on compact quads when
                // a full storm has no triangle budget left for subdivision.
                float edge=p.y<-.80 ? .32+3.4*(p.y+1.) :
                           p.y<-.52 ? 1.-(.06/.28)*(p.y+.80) :
                           p.y<-.19 ? .94-(.30/.33)*(p.y+.52) :
                                      .64-(.43/1.19)*(p.y+.19);
                if(abs(p.x)>edge) return vec4(0.,0.,0.,0.);
                // A short, convex falling head with a wet lower rim. The
                // remaining path is shutter exposure, never a second bead.
                vec2 q=vec2(p.x*1.32,(p.y+.678)*3.50);
                q.x*=1.+.105*q.y;
                float r=length(q);
                float aa=clamp(.38*(pixel*1.32+alongPixel*3.5),.035,.38);
                float body=1.-smoothstep(1.-aa,1.+aa*.38,r);
                float rim=smoothstep(.48,.90,r);
                float cap=(1.-smoothstep(.05,.27+aa*.32,abs(r-.75)))*
                          smoothstep(.23,.82,dot(q,vec2(-.68,.73)));
                float focus=exp(-dot((q-vec2(.22,-.51))*vec2(2.9,5.4),(q-vec2(.22,-.51))*vec2(2.9,5.4)));
                float shine=clamp(.86*cap+.61*focus+.23*rim,0.,1.);
                vec3 color=mix(tint*.66,vec3(.93,.99,1.),shine);
                float alpha=body*p.z*(.12+.81*shine);
                bool hasCopy=material<19.5 && params[6].w< -1.5;
                if(hasCopy) {
                    // At most 2.5 pixels of distortion, within the existing
                    // padded local color snapshot. No depth copy or SSR.
                    vec2 shift=clamp(-q*(1.1+1.4*rim),-2.5,2.5);
                    shift.y*=sign(dFdy(p.y));
                    vec2 low=params[5].xy-abs(params[5].zw)+params[4].zw*.5;
                    vec2 high=params[5].xy+abs(params[5].zw)-params[4].zw*.5;
                    vec3 through=sceneAt(clamp(uv+shift*params[4].zw,low,high));
                    color=mix(through*(1.-.27*rim),color,shine);
                    alpha=body*p.z*(.66+.29*shine);
                }
                // Avoid a visible change of material if a local copy was
                // unavailable. Keep both a faint motion trail and the rim.
                float optics=detail*(hasCopy ? .84 : .62);
                vec3 refracted=mix(color,tint,min(.45,.18*lamp+.20*(sceneLight-1.)));
                float trail=streak.a*(1.-detail*(.21+.62*body));
                float bead=alpha*optics;
                float total=bead+trail*(1.-bead);
                return vec4((refracted*bead+streak.rgb*trail*(1.-bead))/max(.001,total),min(.9,total));
            }
            return streak;
        }
        // One expanding quad contains both the short upward spray and
        // the softer cloud left behind it. Its age is flat per triangle.
        float age=(material-18.)*2.;
        vec2 q=vec2(abs(p.x),p.y);
        float plume=max(0.,1.-dot(q,q));
        vec2 spray=q-vec2(.36+.26*age,.09+.23*sign(p.x)-age*age*.64);
        float bead=max(0.,1.-dot(spray*spray,vec2(96.,32.)));
        float sprayCore=max(0.,1.-dot(q*q,vec2(36.,4.)));
        float alpha=.22*plume*plume+(.83*bead+.66*sprayCore)*(1.-age);
        return vec4(.80,.89,.94,p.z*alpha);
    }
    if(material<13.5) {
        // Rounded hanging cap, thinning neck and directional edge glint.
        float neck=smoothstep(.08,.65,p.y);
        float radius=(.13+.78*neck)*sqrt(max(0.,1.-pow(max(0.,(p.y-.65)/.35),2.)));
        float side=p.x/max(.04,radius);
        float mask=(1.-smoothstep(.51,1.,abs(side)))*smoothstep(0.,.10,p.y);
        float spec=1.-smoothstep(.06,.42,abs(side+.35));
        float focus=smoothstep(.73,.94,p.y);
        vec3 color=mix(vec3(.12,.19,.23),vec3(.81,.91,.99),.18+.53*spec+.28*focus);
        return vec4(color,mask*p.z*(.31+.56*neck));
    }
    // A convex cap with a slightly wider lower half. Leave space inside
    // the quad for the contact line so the silhouette never gets clipped.
    vec2 q=vec2(p.x*(1.+.105*p.y)+.042*sin(4.1*p.y),
                p.y+.040*sin(4.8*p.x)-.034*p.x)*1.14;
    float r=length(q);
    float aa=clamp(.48*(length(dFdx(q))+length(dFdy(q))),.025,.22);
    float body=1.-smoothstep(1.-aa,1.+aa*.25,r);
    float rim=smoothstep(.62,.88,r)*(1.-smoothstep(.90,1.06,r));
    // A broken sky reflection, small hot glint and light focused opposite
    // it give a clear lens shape over both dark masonry and bright sky.
    float h=.85*q.y-.52*q.x;
    float arc=(1.-smoothstep(.025,.12+aa*.45,abs(r-.73)))*smoothstep(.41,.71,h);
    vec2 spec=(q-vec2(-.30,.47))*vec2(.86,1.18);
    float glint=1.-smoothstep(.035,.14+aa*.38,length(spec));
    float caustic=(1.-smoothstep(.045,.25,abs(r-.67)))*smoothstep(.21,.64,-h);
    float shine=.46*arc+.83*glint+.34*caustic;
    vec3 daylight=vec3(.86,.94,1.);
    if(params[6].w< -1.5) {
        // The interior is an optical image of the scene, compressed and
        // curved by the convex surface. The maximum displacement matches
        // LensSnapshotRects' local color copy padding.
        float sy=dFdy(p.y);
        vec2 scale=vec2(1./max(abs(dFdx(p.x)),.001),sign(sy)/max(abs(sy),.001));
        float cap=clamp(.008/max(params[4].w,.00001),.5,8.);
        vec2 shift=clamp((vec2(.04,.15)-q*(.61+.89*smoothstep(.16,.87,r)))*scale,-cap,cap);
        vec2 low=params[5].xy-abs(params[5].zw)+params[4].zw*.5;
        vec2 high=params[5].xy+abs(params[5].zw)-params[4].zw*.5;
        vec2 refUV=clamp(uv+shift*params[4].zw,low,high);
        vec3 scene=sceneAt(refUV);
        vec3 soft=sceneAt(clamp(refUV+params[4].zw*vec2(.85,-.65),low,high));
        scene=mix(scene,soft,.18);
        vec3 color=scene*(1.-.63*rim-.12*smoothstep(.06,.61,h));
        color=mix(color,daylight,clamp(shine+.038*(1.-r),0.,1.));
        return vec4(color,body*(.86+.13*rim)*p.z);
    }
    // The MSAA fallback has no color snapshot. Keep the same directional
    // highlights and leave the interior clear without a full-frame resolve.
    float opacity=.032+.54*rim+shine;
    vec3 color=mix(vec3(.022,.035,.045),daylight,shine/opacity);
    return vec4(color,body*min(1.,opacity)*p.z);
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
vec4 iceCascadeSurface(vec2 uv,vec3 world,float kind,float fragmentDepth,float coverage) {
    // Capture the triangle's world gradients before any per-pixel depth test.
    // Odd viewport origins can place helper lanes outside the native receiver.
    vec3 worldDx=dFdx(world), worldDy=dFdy(world);
    vec3 area=cross(worldDx,worldDy);
    vec3 n=dot(area,area)>0. ? normalize(area) : vec3(0.,0.,0.);
    vec3 base=sceneAt(uv);
    vec3 eye=params[0].xyz-world;
    // Replay exactly the raster depth of the visible native receiver. Reconstructing
    // from the eye vector can clip a curtain when the camera or viewport moves.
    float d=distanceFromDepth(clamp(fragmentDepth,0.,1.));
    // The authored Lake Hylia cliff spans thousands of world units.
    // Preserve the same waterfall material across the lake, not only at its foot.
    bool wideFall=kind>5.03 && kind<5.10;
    bool river=kind>5.10 && kind<5.20;
    bool impact=kind>5.20 && kind<5.5;
    if(d<=.01 || d>((wideFall || impact) ? 185. : 125.)) return vec4(base,1.);
    float captured=distanceAt(uv);
    // Opaque native ice is replayed only at equal scene depth; translucent
    // native sheets use hardware LEQUAL and a foreground rejection.
    // A viewport with an odd origin can share a 2x2 derivative quad with
    // cleared depth outside the view. Ice uses explicit world gradients below
    // so no surviving lane differentiates a depth-rejected helper's result.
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
        // Aerated water: coherent, descending ribbons with a quiet
        // transparent core and restrained fine highlights. Preserve the native
        // material instead of painting an opaque white/cyan curtain.
        // Anchor both projections to the world, independent of the current
        // triangle normal. Folds and curved lips then share a continuous phase.
        fade*=clamp(coverage,0.,1.);
        vec2 p=vec2(world.x+.73*world.y,world.z);
        float crossFlow=world.y-.61*world.x;
        // Only accelerate the downward ribbons, at 2.4 times the old quarter rate.
        // Keep impact foam independently animated; neither affects native
        // texture scroll, pools, ice, or the shared scene clock.
        float t=params[0].w*.60;
        if(impact) {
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
            return vec4(clamp(mix(base,mist,mask*fade*.36),0.,1.),1.);
        }
        // The Lake Hylia R14 froth tile and depth-of-fall color ramp travel
        // with the water. Slot 3 is shared with ice in disjoint batches.
        // Negative scale distinguishes the fall profile from rain shelter.
        vec4 profile=coverData[0];
        if(profile.z<0. && params[7].z>1.5) {
            float descent=clamp((profile.x-world.z)*profile.y,0.,1.);
            float across=profile.w<0. ? world.y : world.x;
            float along=profile.x-world.z-abs(profile.w)*params[0].w;
            float scale=-profile.z;
            vec2 q=vec2(across,along*.73)*scale;
            // Two non-aligned samples break horizontal repetition. Both
            // follow exactly the same vertical speed and the pause clock.
            vec4 eddy=waveAt(vec2(q.x*.47,q.y*.39)+vec2(.37,.19));
            vec2 drift=(eddy.rg-.5)*vec2(.026,.047);
            vec2 plume=iceAt(q+drift);
            vec2 detail=iceAt(q*vec2(2.13,1.69)+vec2(.37,.61)-drift*.55);
            float mass=clamp(.70*plume.x+.30*detail.x,0.,1.);
            float spray=smoothstep(.28,.95,.62*plume.y+.38*detail.y);
            // R14 crest, falling core, aerated toe. Advect the grain but
            // keep the wide channels stationary along the lip.
            float channel=waveAt(vec2(q.x*.58,descent*.072+.32)).b;
            float white=clamp(1.32*(channel-.50)+.28*sqrt(descent)+.12*spray,0.,.94);
            vec3 water=mix(vec3(.21,.61,.56),vec3(.63,.835,.804),smoothstep(0.,.18,descent));
            water=mix(water,vec3(.82,.906,.902),smoothstep(.18,.61,descent));
            water=mix(water,vec3(.915,.969,.973),smoothstep(.61,1.,descent));
            water=mix(water,vec3(1.,1.,.992),white);
            vec3 tile=mix(vec3(.557,.698,.678),vec3(1.,1.,1.),mass);
            // The clear channels pick up the same cool shadows as the pool.
            float clearWater=(1.-smoothstep(.26,.82,mass))*(1.-.69*descent);
            vec3 aerated=mix(water*tile,vec3(.07,.40,.43),.56*clearWater);
            aerated+=vec3(.055,.056,.051)*spray;
            aerated*=.20+.80*light;
            aerated+=waterLocalGlint(world,n,v)*.23;
            aerated=mix(aerated,params[6].xyz,smoothstep(29.,129.,d)*.80);
            return vec4(clamp(mix(base,aerated,river ? fade : min(1.,fade*1.19)),0.,1.),1.);
        }
)surface";
// Append independently to avoid MSVC C2026; the generated shader stays contiguous.
inline constexpr char IceCascadeFinish[] =
    R"surface(        // The native curtain remains the primary color and texture.
        // All three spatial scales advect together at approximately .64
        // world-scale units/s. Keep fine highlights restrained to avoid flicker.
        // Stretch the vertical patterns so they read as long liquid ribbons
        // instead of many tiny flashes. Halve phase coefficients with spatial
        // frequency to retain the same world-space travel rate.
        vec4 broad=waveAt(p*vec2(.28,.036)+vec2(0.,t*.037));
        vec2 flow=p+vec2((broad.r-.5)*.07,0.);
        vec4 curtain=waveAt(flow*vec2(.75,.059)+vec2(broad.r*.012,t*.065));
        vec4 strands=waveAt(vec2(crossFlow,flow.y)*vec2(1.55,.105)+vec2(curtain.r*.018,t*.1125));
        // High-frequency pearls are subpixel at distant falls. Fade to
        // the tile mean before dropping that fourth fetch.
        float pearlDetail=1.-smoothstep(28.,65.,d);
        vec4 pearls=vec4(.5,.5,.5,.5);
        if(pearlDetail>0.) pearls=mix(pearls,waveAt(flow*vec2(2.35,.155)+vec2(0.,t*.165)),pearlDetail);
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
        float sheen=(.014+lace*.042+glint*.022+rim*.014)*smoothstep(.06,.38,luma);
        // Leave headroom in bright Kokiri and Valley sheets. The River
        // curtain has a dedicated, stronger stream of aerated water.
        float headroom=1.-smoothstep(.66,1.,luma);
        float gain=river ? .38 : .26;
        vec3 color=base*(1.+ribbon*gain*(.45+.55*headroom));
        color+=vec3(.35,.56,.60)*sheen*(.65+.35*light)*headroom;
        if(river) {
            float trail=smoothstep(.44,.77,.56*broad.b+.44*curtain.b);
            color=mix(color,vec3(.80,.94,.97)*(.52+.48*light),trail*.30*headroom);
        }
        color+=waterLocalGlint(world,normal,v)*.15;
        return vec4(clamp(mix(base,color,fade),0.,1.),1.);
    }
    // Polished ice: transmit the native composite and reflect actual visible
    // geometry through a stationary fractured surface.
    // Opaque native ice still owns its depth; the translucent variant retains
    // the already-composited view of the substrate.
    bool flatIce=abs(n.z)>.68;
    vec2 p=flatIce ? world.xy : vec2(dot(world.xy,axis),world.z);
    vec2 pDx=flatIce ? worldDx.xy : vec2(dot(worldDx.xy,axis),worldDx.z);
    vec2 pDy=flatIce ? worldDy.xy : vec2(dot(worldDy.xy,axis),worldDy.z);
    vec3 tangent=normalize(vec3(axis,0.));
    vec3 bitangent=normalize(cross(n,tangent));
    vec4 grain=waveAtGrad(p*.076+vec2(.31,.63),pDx*.076,pDy*.076);
    vec4 micro=waveAtGrad(p*.56+vec2(.21,.37),pDx*.56,pDy*.56);
    // Seasonal lakes supply native water, not the cavern's authored ice.
    // Generate static clear plates with a buried vein and a beveled edge.
    vec2 stress=vec2(.67*p.x+.742*p.y,.67*p.y-.742*p.x);
    vec2 p0=stress*vec2(.36,.68)+(grain.rg-.5)*.068+(micro.rg-.5)*.008;
    vec4 fracture=crystalFacet(p0);
    vec2 stressDx=vec2(.67*pDx.x+.742*pDx.y,.67*pDx.y-.742*pDx.x);
    vec2 stressDy=vec2(.67*pDy.x+.742*pDy.y,.67*pDy.y-.742*pDy.x);
    // Analytic crystal footprint: do not differentiate sampled noise across
    // a depth discontinuity. Keep stationary detail and mip filtering.
    float px=clamp(length(stressDx*vec2(.36,.68))+length(stressDy*vec2(.36,.68)),.002,.095);
    vec4 strata=waveAtGrad(stress*vec2(.034,.113)+vec2(.39,.71),
                           stressDx*vec2(.034,.113),stressDy*vec2(.034,.113));
    // SDC_ICE_CAVERN segments 09/0A. Tile offsets are quarter texels,
    // 32x32 tiles, S/T shifts (14,15) and (15,14). Project the first
    // room's UV gradient onto other sheets. Only buried detail scrolls.
    float glacial=0.;
    if(params[7].z==2.) {
        float phase=fract(params[0].w*(20./128.));
        vec2 tileScale=vec2(-2276.,2275.)*(60./(800.*1024.));
        vec2 tile=p*tileScale+vec2(455.,4095.)/1024.;
        vec2 tileDx=pDx*tileScale, tileDy=pDy*tileScale;
        float deep=iceAtGrad(tile*vec2(4.,2.)-vec2(127./128.-phase,phase),
                             tileDx*vec2(4.,2.),tileDy*vec2(4.,2.)).r;
        float nearLayer=iceAtGrad(tile*vec2(2.,4.)-vec2(phase,phase),
                                  tileDx*vec2(2.,4.),tileDy*vec2(2.,4.)).g;
        // The HD pair has low contrast. Keep the motion below a stationary normal.
        glacial=clamp((deep*.54+nearLayer*.46-.44)*3.65,-.32,.32);
    } else if(params[7].z==3.) {
        float phase=fract(params[0].w*(20./128.));
        float deep=waveAtGrad(p*vec2(.56,.28)+vec2(phase,-phase),pDx*vec2(.56,.28),pDy*vec2(.56,.28)).b;
        float shallow=waveAtGrad(p*vec2(.28,.56)-vec2(phase,phase),pDx*vec2(.28,.56),pDy*vec2(.28,.56)).b;
        glacial=clamp((deep*.54+shallow*.46-.50)*1.48,-.27,.27);
    }
    float lineWidth=.005+px*.31;
    float split=1.-smoothstep(.0001,lineWidth,fracture.z);
    float bevel=1.-smoothstep(lineWidth*.62,.012+px*.48,fracture.z);
    float frost=1.-smoothstep(.006,.068,fracture.z);
    float breakup=smoothstep(.25,.69,grain.b*.42+strata.b*.36+fracture.x*.22);
    float detail=(1.-smoothstep(.025,.094,px))*(kind<4.5 ? 1. : .62);
    float darkCrack=split*breakup*detail;
    float edgeGlint=(bevel-split)*breakup*(.48+.52*fracture.y)*detail;
    float trapped=frost*breakup*smoothstep(.32,.79,micro.b)*detail;
    // Hairline stress splinters taper away from the principal fractures.
    float splinter=abs(fract(stress.x*1.8+stress.y*.59+fracture.z*2.3+
                        .12*grain.b+.008*micro.b)-.5);
    float vein=(1.-smoothstep(.002,.012+px*.63,splinter))*
               smoothstep(.43,.82,strata.b)*(1.-smoothstep(.02,.23,fracture.z))*detail;
    float flecks=smoothstep(.72,.85,micro.a)*smoothstep(.57,.84,strata.b)*detail;
    // Frozen sheets own their color. Native depth and real reflected
    // geometry remain usable, but the old frozen diffuse cannot bleed in.
    bool strataSheet=params[7].z>=2. && (kind<4.5 || abs(n.z)>.68);
    vec3 transmitted=base;
    if(strataSheet) {
        float frostDepth=.65*strata.b+.35*grain.b-.5;
        transmitted=(vec3(.32,.48,.59)+vec3(.16,.21,.23)*frostDepth)*(.24+.76*light);
    } else if(kind<4.5) {
        // The frozen pool still has native translucent depth. Bend the
        // already-composited view below it by a few display pixels, without
        // pulling any foreground geometry through the ice or over the edge.
        // Distortion is static in world space and stronger at fracture rims.
        float pixels=clamp(1./(1080.*abs(params[4].w)),.45,1.5);
        vec2 bend=(fracture.xy-.5)*(.36+edgeGlint*1.45)+(grain.rg-.5)*.24;
        bend+=vec2(dot(v,tangent),dot(v,bitangent))*.32;
        vec2 offset=bend*params[4].zw*3.2*pixels;
        offset.y*=sign(params[5].w);
        transmitted=mix(base,surfaceRefraction(uv,offset,d,base),.67);
    }
    float luminance=dot(transmitted,vec3(.2126,.7152,.0722));
    vec3 transmission=mix(transmitted,vec3(luminance,luminance,luminance),kind<4.5 ? .46 : .13);
    transmission*=vec3(.74,.85,.93);
    transmission+=vec3(.65,.85,1.)*glacial*(.68+.22*light);
    // Slightly different fixed normals per plate. Keep a broad sky lobe
    // even at steep camera angles where reflected geometry leaves the view.
    vec2 tilt=(fracture.xy-.5)*.024+(grain.rg-.5)*.015;
    vec3 normal=normalize(n+tangent*tilt.x+bitangent*tilt.y);
    vec3 reflected=reflect(-v,normal);
    float fresnel=.21+.71*pow(1.-clamp(dot(normal,v),0.,1.),2.);
    vec3 ambient=mix(vec3(.46,.57,.65),params[6].rgb,.36);
    float skyFacing=smoothstep(-.12,.92,reflected.z);
    vec3 environment=ambient*mix(.65,1.12,skyFacing)*light;
    // A steep lake reflection often sees sky outside the captured view.
    // Vary the sky by world direction, independent of the scrolling strata.
    float lakeSky=kind<4.5 ? smoothstep(.12,.76,reflected.z) : 0.;
    if(lakeSky>0.) {
        vec2 dome=reflected.xy/(1.+reflected.z);
        vec4 cloud=waveAtLevel0(dome*.83+vec2(.39,.17));
        float haze=waveAtLevel0(dome*2.19+cloud.rg*.036).b;
        float cover=smoothstep(.32,.69,.74*cloud.b+.26*haze);
        environment*=mix(1.,.74+.62*cover,lakeSky);
    }
    float plate=.45*fracture.y+.35*strata.b+.20*grain.b;
    float film=(kind<4.5 ? .24 : .095)+.24*fresnel+.16*(plate-.5);
    film+=lakeSky*(.12+.06*(plate-.5));
    vec3 color=mix(transmission,environment,film);
    // Only ice snapshots request a full scene copy; falls/spray still use
    // local bounds. The shared reflection routine rejects hits below the
    // receiver plane and fades at screen edges. No extra render target.
    float reflectionReach=1.-smoothstep(20.,42.,d);
    if(reflectionReach>.001) {
        vec4 hit=wetReflection(uv,world,reflected,n,d,.105);
        float reflectWeight=(.34+.46*fresnel+.11*lakeSky)*hit.a*reflectionReach;
        color=mix(color,hit.rgb*mix(.87,1.,light),reflectWeight);
    }
    vec3 halfV=normalize(v+normalize(vec3(-.34,.63,.70)));
    float shine=pow(clamp(dot(normal,halfV),0.,1.),148.);
    float gloss=pow(clamp(dot(normal,halfV),0.,1.),48.);
    // Draw fracture detail after reflection so a hit cannot erase the ice.
    color*=1.-.068*darkCrack;
    color+=vec3(.65,.85,.97)*(edgeGlint*.053+trapped*.079+vein*.027+flecks*.068+gloss*.13+shine*.48)*light;
    color+=waterLocalGlint(world,normal,v)*.93;
    // Keep native colored highlights without flooding the surrounding ice.
    float red=strataSheet ? 0. : smoothstep(.075,.29,base.r-max(base.g,base.b));
    color=mix(color,base*.96+vec3(.39,.23,.28)*(edgeGlint*.019+shine*.35),red*.94);
    if(strataSheet) {
        // Fade into atmospheric color, never back into the legacy texture.
        color=mix(params[6].rgb,color,fade);
    } else color=mix(base,color,fade*.96);
    return vec4(hiddenIce ? base : clamp(color,0.,1.),1.);
}
)surface";
inline std::string Source(bool dx, bool msaa = false, bool fog = false, bool sky = false) {
    std::string s = dx && msaa ? "#define WATER_MS 1\n" : "";
    s += dx ? DXPrefix : GLPrefix;
    if (sky) {
        s += dx ? "Texture2D<float2> iceTex : register(t3);\n"
                  "float2 iceAtGrad(float2 q,float2 dx,float2 dy){return iceTex.SampleGrad(borderSampler,q,dx,dy);}"
                  "float skyAtan(float y,float x){return atan2(y,x);}"
                : "uniform sampler2D iceTex;\n"
                  "vec2 iceAtGrad(vec2 q,vec2 dx,vec2 dy){return textureGrad(iceTex,q,dx,dy).rg;}"
                  "float skyAtan(float y,float x){return atan(y,x);}";
        s += Fast::FieldSky::Body;
        s += dx ? "float4 WaterPS(Stream i):SV_TARGET {return skySurface(i.pointWS,i.pos.xy*params[4].zw);}"
                : "void main(){outputColor=skySurface(place,gl_FragCoord.xy*params[4].zw);}";
        return s;
    }
    if (fog) {
        s += dx ? R"fog(
Texture2D<float4> fogTex : register(t3);
float4 fogAt(float2 q) { return fogTex.SampleLevel(borderSampler,q,0); }
float4 fogNearestAt(float2 q) { return fogTex.Load(int3(clamp(int2(q*128.),int2(0,0),int2(127,127)),0)); }
float4 fogNoiseAt(float2 q) { return waveTex.SampleLevel(waveSampler,q,0); }
float4 fogNoiseLOD(float2 q,float lod) { return waveTex.SampleLevel(waveSampler,q,lod); }
float fogDepthAt(float2 q) {
#ifdef WATER_MS
    // Resolve to the nearest actual depth, never blend two unrelated surfaces.
    uint width,height,samples;
    depthTex.GetDimensions(width,height,samples);
    int2 pixel=clamp(int2(q/params[4].zw),int2(0,0),int2(width-1,height-1));
    float depth=1.;
    for(uint i=0;i<samples;++i) depth=min(depth,depthTex.Load(pixel,i));
    return depth;
#else
    return readZ(q);
#endif
}
float rsqrtCompat(float q) { return rsqrt(q); }
)fog"
                : R"fog(
uniform sampler2D fogTex;
vec4 fogAt(vec2 q) { return textureLod(fogTex,q,0.); }
vec4 fogNearestAt(vec2 q) { return texelFetch(fogTex,clamp(ivec2(q*128.),ivec2(0),ivec2(127)),0); }
vec4 fogNoiseAt(vec2 q) { return textureLod(waveTex,q,0.); }
vec4 fogNoiseLOD(vec2 q,float lod) { return textureLod(waveTex,q,lod); }
float fogDepthAt(vec2 q) { return readZ(q); }
float rsqrtCompat(float q) { return inversesqrt(q); }
)fog";
        // The native projection is OpenGL-style before Fast3D's clip
        // conversion. Factor its exact inverse into the existing orthonormal
        // camera basis and D3D/hardware [0,1] depth coefficients.
        s += R"fog(
float fogDistance01(float depth) {
    float a01=.5*(params[4].x+1.);
    float b01=.5*params[4].y;
    return -b01/max(.0000005,a01-depth);
}
vec3 fogViewRay(vec2 uv) {
    // Target() converts the captured viewport to normalized center and
    // signed half-extents. DX11's negative Y half-extent is exactly the
    // top-down NDC transform: y = 1 - 2 * viewport-local V.
    vec2 ndc=(uv-params[5].xy)/params[5].zw;
    return params[3].xyz+params[1].xyz*ndc.x/params[1].w+
                         params[2].xyz*ndc.y/params[2].w;
}
vec3 fogRelative(vec2 uv,float depth) {
    // Inverse VP in camera-relative east/north/up tile coordinates.
    return fogViewRay(uv)*fogDistance01(depth);
}
)fog";
        s += FieldFog::EnvironmentBody;
        s += FieldFog::EnvironmentLighting;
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
    s += CelestialWater;
    s += Surface;
    s += WetSurface;
    s += WetPuddles;
    s += dx ? R"ice(
Texture2D<float2> iceTex : register(t3);
float2 iceAt(float2 q) { return iceTex.Sample(waveSampler,q); }
float2 iceAtGrad(float2 q,float2 dx,float2 dy) { return iceTex.SampleGrad(waveSampler,q,dx,dy); }
)ice"
            : R"ice(
uniform sampler2D iceTex;
vec2 iceAt(vec2 q) { return texture(iceTex,q).rg; }
vec2 iceAtGrad(vec2 q,vec2 dx,vec2 dy) { return textureGrad(iceTex,q,dx,dy).rg; }
)ice";
    s += IceCascade;
    s += IceCascadeFinish;
    s += RainOverlay;
    s +=
        dx ? "float4 WaterPS(Stream i):SV_TARGET {float2 uv=i.pos.xy*params[4].zw; if(i.surfaceClass>12.5) return "
             "rainOverlay(uv,i.pointWS,i.surfaceClass); if(i.surfaceClass>3.5 && i.surfaceClass<6.5) return "
             "iceCascadeSurface(uv,i.pointWS,i.surfaceClass,i.pos.z,i.fallCoverage); if(params[6].w>1.5) return "
             "wetSurface(uv,i.pointWS,i.surfaceClass,i.pos.z); return waterSurface(uv,i.pointWS);}"
           : "void main(){ vec2 uv=gl_FragCoord.xy*params[4].zw; if(surfaceClass>12.5) "
             "outputColor=rainOverlay(uv,place,surfaceClass); else if(surfaceClass>3.5 && surfaceClass<6.5) "
             "outputColor=iceCascadeSurface(uv,place,surfaceClass,gl_FragCoord.z,fallCoverage); else "
             "if(params[6].w>1.5) "
             "outputColor=wetSurface(uv,place,surfaceClass,gl_FragCoord.z); else outputColor=waterSurface(uv,place); }";
    return s;
}
} // namespace Fast::FieldWater
