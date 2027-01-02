#pragma once

namespace Fast::FieldFog {
// The color and depth snapshot includes opaque actors and the room's water.
// Translucent actor effects draw afterwards, so foreground sprites never
// inherit fog from a distant background depth. This pass writes no depth.
inline constexpr char Body[] = R"fog(
vec3 fogAmbient() {
    // Keep a cool muted night tint, while adapting to native sky/fog color.
    bool cold=params[6].w>3.5;
    bool cavern=params[6].w>4.5;
    vec3 ambient=cold ? mix(cavern ? vec3(.63,.79,.86) : vec3(.54,.68,.75),params[6].xyz,.23)
                      : mix(vec3(.325,.337,.51),params[6].xyz,.38);
    float strike=clamp(params[3].w-1.,0.,1.);
    return ambient+vec3(.44,.56,.82)*strike;
}
vec3 fogLight(vec3 p,vec3 ray,vec3 ambient) {
    for(int i=0;i<4;++i) {
        vec4 lamp=params[8+i];
        if(lamp.w<=0.) continue;
        vec3 delta=lamp.xyz-p;
        float d2=dot(delta,delta);
        if(d2>=lamp.w*lamp.w) continue;
        float phase=.76+.60*pow(clamp(dot(delta*rsqrtCompat(max(d2,.025)),ray)*.5+.5,0.,1.),2.);
        float edge=1.-d2/(lamp.w*lamp.w);
        ambient+=params[12+i].rgb*(phase*edge*edge/(.55+.53*d2))*1.25;
    }
    return min(ambient,vec3(2.1,2.1,2.1));
}
// Integral of a smooth ramp, used to average the outdoor fog layer
// across each march interval. Prevents thin fog disappearing between steps.
float rampIntegral(float x,float a,float b) {
    float width=max(.0001,b-a);
    float u=clamp((x-a)/width,0.,1.);
    return width*u*u*u*(1.-.5*u)+max(0.,x-b);
}
float layerAverage(float h,float halfSpan,float top) {
    float low=h-halfSpan, high=h+halfSpan;
    if(halfSpan<.0002) return smoothstep(-.055,.025,h)-smoothstep(.025,top,h);
    return clamp((rampIntegral(high,-.055,.025)-rampIntegral(low,-.055,.025)
                -rampIntegral(high,.025,top)+rampIntegral(low,.025,top))/(2.*halfSpan),0.,1.);
}
vec4 mistSurface(vec2 uv) {
    vec3 original=sceneAt(uv);
    vec2 viewCoord=(uv-params[5].xy)/params[5].zw;
    if(max(abs(viewCoord.x),abs(viewCoord.y))>1.001) return vec4(original,1.);
    vec3 rayVector=fogViewRay(uv);
    float rayLength=length(rayVector);
    vec3 ray=rayVector/max(.0001,rayLength);
    float depth=fogDepthAt(uv);
    float sceneDepth=fogDistance01(depth);
    vec3 hitRelative=fogRelative(uv,depth);
    float hitT=length(hitRelative);
    float farT=min(43.,max(0.,hitT-(params[6].w>4.5 ? .012 : .001)));
    // ddx/ddy of inverse-VP positions. Face the camera so the cross
    // product has the same orientation with GL and top-down D3D11 UVs.
    vec3 dx=dFdx(hitRelative),dy=dFdy(hitRelative);
    vec3 area=cross(dx,dy);
    vec3 normal=area*rsqrtCompat(max(dot(area,area),1.e-20));
    if(dot(normal,ray)>0.) normal=-normal;
    float footprint=max(.0001,sceneDepth*params[4].w/(abs(params[5].w)*params[2].w));
    float reliable=(depth<.999999 ? 1. : 0.)*smoothstep(.00001,.1,dot(normal,normal));
    reliable*=1.-smoothstep(4.,14.,max(length(dx),length(dy))/footprint);
    float groundFacing=smoothstep(.24,.82,normal.z);
    // Ray angular footprint is independent of geometry discontinuities.
    float rayPixel=max(length(dFdx(ray)),length(dFdy(ray)));
    if(params[12].w>.5 && params[15].w>0. && (params[6].w<4.5 || (int(params[12].w+.5)&3068)==0))
        original=environmentColor(uv,original,rayVector,sceneDepth);
    vec3 eye=params[0].xyz;
    float timeSec=params[0].w;
    float amount=clamp(params[7].x,0.,1.);
    if(amount<=0. || farT<=.0001) return vec4(original,1.);
    float rain=clamp(params[7].y,0.,1.);
    bool cold=params[6].w>3.5;
    bool cavern=params[6].w>4.5;
    vec3 ambient=fogAmbient();
    // The low ground bank is separate from distance haze. At 100% retain
    // the previous profile and camera response. Older uploads use zero.
    float heightScale=cavern || coverData[0].z<=0. ? 1. : clamp(coverData[0].z,.35,1.);
    float lowBank=clamp((1.-heightScale)*2.4,0.,1.);
    vec2 windDrift=cavern ? vec2(0.,0.) : coverData[9].xy;
    float strike=clamp(params[3].w-1.,0.,1.);
    if(!cavern && (int(params[12].w+.5)&2048)!=0) {
        float beam=max(0.,dot(ray,normalize(vec3(coverData[9].zw,.68))));
        // Shift part of the omnidirectional flash into the beam. A low
        // bank should retain its detail instead of clipping to a blue strip.
        ambient+=strike*effectStrength[3].z*(vec3(.135,.18,.25)*pow(beam,4.)*params[15].w-vec3(.22,.29,.465));
    }
    bool lit=params[8].w>0. || params[9].w>0. || params[10].w>0. || params[11].w>0.;
    float opticalDepth=0.;
    float transmittance=1.;
    vec3 scatter=vec3(0.,0.,0.);
    // Retain the small native cavern dither only. Outdoor intervals have
    // fixed interval sampling and a world-space filtered footprint.
    float jitter=fract(sin(dot(floor(uv/params[4].zw),vec2(12.9898,78.233)))*43758.5453);
    float previous=0.;
    const int STEPS=24;
    for(int step=0;step<STEPS;++step) {
        float f=float(step+1)/float(STEPS);
        // Resolve the thin layer next to the depth hit in the cavern.
        // Outdoor step boundaries are anchored to the camera, not the
        // depth hit. A curved object can no longer rephase the entire ray.
        // Close samples are short; the far interval grows smoothly.
        float boundary=cold ? farT*f*(cavern ? 1.72-.72*f : .34+.66*f)
                            : 43.*f*(.30+.70*f);
        float next=min(farT,boundary);
        if(next<=previous+.00001) break;
        float sampleT=cavern ? mix(previous,next,.31+.38*jitter) : cold ? .5*(previous+next) : previous;
        float nominalSpan=boundary-previous;
        float ds=next-previous;
        previous=next;
        vec3 p=eye+ray*sampleT;
        vec2 tex=(p.xy-params[7].zw)/64.;
        vec2 edge=min(tex,vec2(1.,1.)-tex);
        if(min(edge.x,edge.y)<=0.) continue;
        vec4 ground=fogAt(tex);
        if(ground.b<.02) continue;
        if(!cavern) {
            // Weighted bilinear heights across a rail, cliff or stall edge
            // invent a tall sloped surface. Preserve smooth terrain, but
            // choose the actual nearest height across a discontinuity.
            vec4 nearest=fogNearestAt(tex);
            if(nearest.b>.025) {
                float h=ground.r/max(.025,ground.b);
                float n=nearest.r/max(.025,nearest.b);
                float split=smoothstep(.16,.50,abs(h-n));
                ground.r=mix(h,n,split)*ground.b;
            }
        }
        float inv=1./max(.025,ground.b);
        float above=p.z-ground.r*inv;
        float moisture=ground.g*inv;
        float water=smoothstep(.05,.21,moisture);
        // Native water display lists sometimes do not update depth. Stop at
        // the recorded live water level when the visible depth is farther
        // away; do not scatter mist from underneath the lake.
        if(water>.75 && ray.z<0. && above<-.07 && eye.z>ground.r*inv) break;
        // Profile 5 reserves the dry shore channel for the reach of
        // actual Ice Cavern walls. Respect the same depth and tile bounds.
        float wallRise=cavern ? max(0.,-moisture) : 0.;
        float halfSpan=.5*ds*abs(ray.z);
        float pad=cold ? 0. : 2.*halfSpan;
        if(above+pad<-.055 || above-pad>(cold ? max(1.9,wallRise) : .98)) continue;
        vec2 wind=(cold ? vec2(-.025,.012) : vec2(-.0105,.0054))*timeSec+windDrift;
        vec2 q=p.xy*.057+wind;
        float wall=smoothstep(.0,.92,wallRise);
        if(cavern) {
            // Gravity pulls filaments down the stone before they roll out
            // over the floor. Reuse the same four noise reads per sample.
            q=q*.68+wall*vec2(-.018,.038)*p.z;
        }
        // Use the generated mip chain with a physical world/segment
        // footprint. A camera pan cannot resample tiny level-zero texels
        // at distant, undersampled marching intervals.
        float noiseWidth=max(nominalSpan*.44*length(ray.xy),sampleT*rayPixel)*.057*256.;
        float lod=clamp(log2(max(1.,noiseWidth)),0.,5.);
        float coarse=fogNoiseLOD(q*.52+vec2(.13,.71),(cavern ? 0. : max(0.,lod-.94))).b;
        float ribbons=fogNoiseLOD(vec2(q.x*.83+q.y*.15,q.y*1.27)-wind*.22,(cavern ? 0. : min(5.,lod+.35))).a;
        // Fine detail is only visible in nearby mist. Fade to its mean
        // before skipping the high-frequency texture fetch at distance.
        float fineWeight=1.-smoothstep(8.,18.,sampleT);
        float fine=.5;
        if(cold || fineWeight>.001) fine=mix(.5,fogNoiseLOD(q*1.91+vec2(.31,.43),(cavern ? 0. : min(5.,lod+.94))).b,cold?1.:fineWeight);
        float pocket=0.;
        if(cold) {
            // Wisps stretch over the frozen ground. A disjoint second
            // flow field makes rolling banks, rather than uniform haze.
            float roll=fogNoiseLOD(vec2(q.x*.64+q.y*.24,q.y*1.85)*1.36+
                          vec2(.39,-.16)-wind*.52,(cavern ? 0. : min(5.,lod+1.25))).b;
            pocket=smoothstep(.22,.74,coarse*.36+ribbons*.37+roll*.22+fine*.05);
        }
        float damp=cavern ? water : max(water,clamp(-moisture,0.,1.)*.6);
        // The close layer is still volumetric, not a camera-facing sprite:
        // reinforce real receiver-adjacent wisps where rays cross less fog.
        // Winter outdoors has a lower, lighter profile than cavern mist.
        float nearField=1.-smoothstep(2.,10.,sampleT);
        float vertical=0.;
        float density=0.;
        // Cold profiles alone use exponential vertical wisps. Outdoor
        // fog instead integrates its finite layer across the segment.
        if(cold) {
            float thickness=(cavern ? mix(.30,.78,pocket) : mix(.22,.56,pocket))+.08*nearField;
            thickness*=heightScale;
            vertical=smoothstep(-.055,.035,above)*exp(-max(0.,above)/(thickness*.78));
            vertical*=1.-smoothstep(thickness*.8,thickness*2.1+.12,above);
            if(cavern) {
                float veil=wall*(1.-smoothstep(wallRise*.52,max(.01,wallRise),above));
                vertical=max(vertical,veil*(.22+.46*pocket));
            }
            density=mix(.115,1.13,pow(pocket,1.30))*(1.+.22*damp+.20*rain);
            density*=1.+.25*nearField;
            density*=mix(1.,mix(.52,.12,clamp(moisture,0.,1.)),water);
        }
        float wake=clamp(ground.a,0.,1.);
        // The carved wake has a subtle thicker outer rim and decays in world
        // space; the player does not carry a permanent screen-space hole.
        float rim=smoothstep(.045,.16,wake)*(1.-smoothstep(.16,.37,wake));
        if(cold) {
            // Low wisps part around moving feet and gather into a faint
            // rolling fringe. The larger CPU wake remains world anchored.
            float lifted=smoothstep(.08,.42,wake)*(1.-smoothstep(.42,.72,wake));
            density*=(cavern ? 1.17 : .78)*max(.15,1.-.89*wake+.24*rim);
            density+=lifted*vertical*.09;
        } else {
            // A translucent ankle-high sheet with soft banks at the sides
            // of a swept path. Reuse the sampled noise and the wake channel.
            float drift=smoothstep(.21,.77,.65*coarse+.35*ribbons);
            float gap=smoothstep(.055,.74,wake);
            float curl=rim*(.55+.45*fine);
            float top=(.37+.29*drift+.12*damp+.07*rain+.13*curl)*heightScale;
            vertical=layerAverage(above+.5*ds*ray.z,halfSpan,top);
            density=(.88+1.21*drift+.30*rain)*(1.-.63*gap+.43*curl);
            density*=mix(1.,mix(.52,.12,clamp(moisture,0.,1.)),water);
        }
        if(!cavern) {
            // Mask the surface-attached portion only: ordinary fog in
            // front of a distant wall remains physically visible.
            float receiver=1.-smoothstep(.08,.93,max(0.,hitT-sampleT-.5*ds));
            density*=mix(1.,.08+.92*groundFacing,receiver*reliable);
        }
        // Lower bank should not also erase the camera-side layer. Keep a
        // gentle foot wake rather than an empty foreground radius.
        density*=mix(1.,.86+.18*smoothstep(.35,5.,sampleT),lowBank);
        density*=amount*.82*vertical*smoothstep(.025,.72,ground.b)*smoothstep(.0,.045,min(edge.x,edge.y));
        if(density>.0005) {
            if(lit) {
                float nextT=exp(-density*ds);
                scatter+=transmittance*(1.-nextT)*fogLight(p,ray,ambient);
                transmittance*=nextT;
            } else {
                opticalDepth+=density*ds;
            }
        }
        if(transmittance<.009 || opticalDepth>4.72) break;
    }
    if(!lit) {
        transmittance=exp(-opticalDepth);
        scatter=(1.-transmittance)*ambient;
    }
    return vec4(clamp(original*transmittance+scatter,0.,1.),1.);
}
)fog";
} // namespace Fast::FieldFog
