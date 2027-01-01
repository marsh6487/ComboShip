#pragma once

namespace Fast::FieldFog {
// Room and outdoor extension of the existing depth / color pass. World axes are
// east, north, up in 60-unit lengths. Fog packet RGB and all other draw
// packets retain their original meanings. Bit order matches FieldEnvironmentHost.
inline constexpr char EnvironmentBody[] = R"env(
float envDepth(vec2 q) {
    return -params[4].y/max(.000001,params[4].x+1.-2.*readZ(q));
}
vec2 envBound(vec2 q) {
    vec2 extent=max(vec2(0.,0.),abs(params[5].zw)-.501*params[4].zw);
    return clamp(q,params[5].xy-extent,params[5].xy+extent);
}
vec3 envVector(vec2 q) {
    vec2 s=(q-params[5].xy)/params[5].zw;
    return params[3].xyz+params[1].xyz*(s.x/params[1].w)+params[2].xyz*(s.y/params[2].w);
}
// A fixed spiral in projected world units. Integrate broad near-field shade
// without a frame-varying kernel or a full-screen blur over silhouettes.
float envContact(vec2 uv,vec3 relative,vec3 n,float z) {
    float fade=1.-smoothstep(18.,42.,z);
    if(fade<=0. || dot(n,n)<.001) return 0.;
    // A small, deterministic angular offset breaks up repeated silhouettes.
    // Sample positions are stable for a stationary camera, with no clock seed.
    float offset=fract(52.982*fract(dot(floor(uv/params[4].zw),vec2(.067111,.005837))));
    float angle=.29+.68*offset;
    vec2 dir=vec2(cos(angle),sin(angle));
    vec2 pixels=params[4].zw;
    vec2 proj=params[5].zw*vec2(params[1].w,params[2].w)/max(z,2.);
    // Keep the radius and mean strength in both modes. The sample count
    // is constant over the frame so camera movement cannot switch kernels.
    bool lite=effectStrength[3].w<.5;
    int taps=lite?10:20;
    float sum=0.;
    for(int i=0;i<taps;++i) {
        float r=(float(i)+.5)/float(taps);
        vec2 q=uv+dir*proj*(.08+1.51*r);
        // Compare positions at the centers of the texels actually read.
        // Off-viewport taps contribute unoccluded sky, not repeated edge taps.
        q=(floor(q/pixels)+.5)*pixels;
        vec2 bound=envBound(q);
        float inside=1.-step(.25,length((bound-q)/pixels));
        float depth=envDepth(bound);
        vec3 v=envVector(bound)*depth-relative;
        float len2=dot(v,v);
        float facing=(dot(n,v)-.013)*rsqrtCompat(max(.004,len2));
        float weight=1.-smoothstep(.13,4.41,len2);
        sum+=inside*weight*smoothstep(.035,.83,facing);
        dir=vec2(-.73737*dir.x-.67549*dir.y,.67549*dir.x-.73737*dir.y);
    }
    return .44*(1.-exp((lite?-.316:-.158)*sum))*fade;
}
// Fixed lamps use the last four vectors in the existing environment upload.
// Follow the wet paving's half-vector for warm, angle-dependent highlights.
vec3 envCourtyard(vec3 base,vec3 p,vec3 n,vec3 ray,float rain) {
    vec3 energy=vec3(0.,0.,0.);
    // Fade past the walls and the south approach so the other streets
    // in the same room do not receive the courtyard light through a wall.
    vec2 outside=abs(p.xy-vec2(1100.,1690.)/60.)-vec2(300.,330.)/60.;
    float extent=max(outside.x,outside.y);
    if(extent>=1.5) return energy;
    float albedo=dot(base,vec3(.27,.57,.16));
    // Give the long specular lobe to the rain-exposed stone floor. The
    // upright walls and the eaves receive a softer sheen.
    float floorFilm=smoothstep(.8,.98,n.z)*(1.-smoothstep(.08,.65,abs(p.z-200./60.)));
    float grazing=1.-max(0.,dot(n,-ray));
    for(int i=0;i<4;++i) {
        if(float(i)>=coverData[0].w) break;
        vec4 lamp=coverData[10+i];
        vec3 delta=lamp.xyz-p;
        float rr=dot(delta,delta);
        if(rr>=100.) continue;
        vec3 l=delta*rsqrtCompat(max(.00001,rr));
        float edge=1.-rr/100.;
        float wrap=.24+.76*max(0.,dot(l,n));
        float diffuse=(.15+albedo*1.57)*wrap*(1.-.12*floorFilm*rain);
        vec3 h=l-ray;
        float spec=clamp(dot(n,h)*rsqrtCompat(max(.00001,dot(h,h))),0.,1.);
        float attenuation=lamp.w*edge*edge/(1.+rr*.075);
        float sheen=rain*(.32*pow(spec,18.)+.22*pow(spec,72.));
        energy+=attenuation*(vec3(1.,.575,.105)*diffuse+vec3(1.,.64,.17)*sheen);
        if(floorFilm*rain>0.) {
            float glint=.57*pow(spec,46.)+1.87*pow(spec,205.);
            energy+=vec3(1.,.69,.17)*glint*lamp.w*edge*floorFilm*rain*(.35+grazing*grazing);
        }
    }
    return energy*(1.-smoothstep(0.,1.5,extent));
}
// Native lamps keep the same response outside and inside the district.
// Soft shoulders widen the pool without clipping the existing hot core.
vec3 envLamps(vec3 base,vec3 p,vec3 n,vec3 ray,float rain) {
    vec3 energy=vec3(0.,0.,0.);
    for(int i=0;i<4;++i) {
        // The native actor may also have supplied a point lamp in this slot.
        if((int(coverData[0].y+.5)&(1<<i))!=0) continue;
        vec4 lamp=params[8+i];
        vec3 delta=lamp.xyz-p;
        float rr=dot(delta,delta);
        float rangeR=min(12.,lamp.w*2.72);
        if(rangeR<=0. || rr>=rangeR*rangeR) continue;
        vec3 l=delta*rsqrtCompat(max(.00001,rr));
        float edge=1.-rr/(rangeR*rangeR);
        float wrap=clamp(.30+.70*max(0.,dot(l,n)),0.,1.);
        vec3 h=l-ray;
        float spec=clamp(dot(n,h)*rsqrtCompat(max(.00001,dot(h,h))),0.,1.);
        float area=wrap*edge*edge/(1.+rr*.056);
        vec3 bounce=(1.-base)*sqrt(max(base,vec3(0.,0.,0.)))*1.94;
        float sheen=rain*(.37*pow(spec,20.)+.76*pow(spec,96.));
        energy+=params[12+i].rgb*area*(bounce+.056+sheen);
    }
    if(coverData[0].w>0.)
        energy+=envCourtyard(base,p,n,ray,rain);
    return (1.-base)*(1.-exp(-energy*.65));
}
// Look up a liquid surface on the supplied side of a bank. Never use
// clamped edge texels, invalid receivers or a frozen pool as a light source.
float envPool(vec3 p,vec2 offset,float wall) {
    vec2 q=(p.xy+offset-params[7].zw)/64.;
    vec2 edge=min(q,1.-q);
    float inside=smoothstep(.002,.037,min(edge.x,edge.y));
    if(inside<=0.) return 0.;
    vec4 cell=fogAt(q);
    float below=cell.r/max(.001,cell.b)-p.z;
    float water=smoothstep(.018,.16,cell.g)*smoothstep(.15,.7,cell.b);
    return inside*water*smoothstep(-.08-1.25*wall,.02,below)*(1.-smoothstep(2.2,7.5,below));
}
float envCaustics(vec3 p,vec3 n,float t) {
    float wall=(1.-smoothstep(.25,.75,abs(n.z)))*clamp(dot(n,n),0.,1.);
    float hit=envPool(p,vec2(0.,0.),wall);
    if(wall>.01) hit=max(hit,wall*envPool(p,n.xy*.62,wall));
    if(hit<.001) return 0.;
    vec2 q=(p.xy+p.z*vec2(.37,-.52))*.069;
    vec2 bend=fogNoiseAt(q*.86+vec2(.021,-.019)*t).rg-.5;
    float a=fogNoiseAt(q+bend*.023+vec2(.038,-.021)*t).b-.5;
    float b=fogNoiseAt(vec2(q.y,-q.x)*1.33+vec2(-.021,.032)*t).b-.5;
    float lineA=1.-smoothstep(.0,.065,abs(a+.48*b));
    float lineB=1.-smoothstep(.0,.045,abs(b-.54*a));
    return hit*(1.-.48*wall)*(.025+.45*lineA*lineA+.22*lineB*lineB);
}
// Project each canopy opening into light space. Only small leaf detail moves.
vec3 envGap(vec2 cell) {
    vec2 seed=fogNoiseAt((cell*37.+vec2(61.5,19.5))/256.).rg;
    return vec3((cell+.5+(seed-.5)*.44)*4.,.76+.31*seed.x);
}
float envLeaves(vec2 q,float t) {
    vec3 gap=envGap(floor(q*.25));
    vec2 delta=(q-gap.xy)/gap.z;
    float beam=max(0.,1.-dot(delta,delta));
    float broad=fogNoiseAt(q*.044).b;
    float fine=fogNoiseAt(q*.16+vec2(.0024*sin(.81*t+q.y),.0019*sin(t+q.x))).b;
    return clamp(smoothstep(.31,.77,.65*broad+.35*fine)*.73+beam*beam*.72,0.,1.);
}
// Integral of (1-x*x)^2 over a clipped chord.
float envChord(float x) {
    x=clamp(x,-1.,1.);
    return x*(1.+x*x*(-.66666667+.2*x*x));
}
// Light transmission can change a little without translating the silhouette.
float envTransmission(vec2 aperture,float t) {
    return .985+.015*sin(dot(aperture,vec2(.73,.51))+.91*t);
}
float envShafts(vec3 eye,vec3 ray,vec2 slope,float d,float t) {
    vec2 q=eye.xy-eye.z*slope;
    vec2 v=ray.xy-ray.z*slope;
    float endT=min(d,10.8);
    float speed=length(v);
    if(speed<.0001) {
        vec3 hole=envGap(floor(q*.25));
        vec2 a=(q-hole.xy)/hole.z;
        float k=max(0.,1.-dot(a,a));
        return min(.60,.134*k*k*endT*envTransmission(hole.xy,t));
    }
    vec2 dir=v/speed;
    vec2 cell=floor(q*.25);
    vec2 side=step(vec2(0.,0.),dir);
    vec2 inc=2.*side-1.;
    vec2 stride=4./max(abs(dir),vec2(.000001,.000001));
    vec2 edge=abs(cell+side-q*.25)*stride;
    float sum=0.;
    // Projected span is bounded by the 10.8 unit depth limit and sun slope.
    // Each radius fits inside its cell. No screen-space phase or depth steps.
    for(int i=0;i<12;++i) {
        vec3 gap=envGap(cell);
        vec2 offset=gap.xy-q;
        float centre=dot(offset,dir);
        float crossD=dot(offset,vec2(dir.y,-dir.x))/gap.z;
        float height=1.-crossD*crossD;
        if(height>.00001) {
            float halfSpan=gap.z*sqrt(height);
            float mass=envChord((endT*speed-centre)/halfSpan)-envChord(-centre/halfSpan);
            sum+=mass*height*height*halfSpan*envTransmission(gap.xy,t);
        }
        if(min(edge.x,edge.y)>=endT*speed) break;
        if(edge.x<edge.y) { cell.x+=inc.x; edge.x+=stride.x; }
        else { cell.y+=inc.y; edge.y+=stride.y; }
    }
    return min(.60,.134*sum/speed);
}
// Two sets of fixed world planes. Drift the motes within each cell, fade
// near grazing incidence, and stop at the actual foreground depth.
float envMotes(vec3 eye,vec3 ray,float d,float t,float dusk) {
    float sum=0.;
    for(int i=0;i<6;++i) {
        bool east=i>=3;
        float dir=east?ray.x:ray.y;
        float origin=east?eye.x:eye.y;
        if(abs(dir)<.18) continue;
        float layer=floor(origin/2.)+(dir>0. ? 1. : 0.)+sign(dir)*float(i%3);
        float along=(layer*2.-origin)/dir;
        if(along>=d || along>8. || along<.27) continue;
        vec3 v=eye+ray*along;
        vec2 q=vec2(east?v.y:v.x,v.z)*1.73;
        vec2 cell=floor(q);
        vec4 seed=fogNoiseAt((cell+vec2(layer*37.,east?72.:11.)+.5)/256.);
        float phase=t*(.71+seed.r)+seed.b*41.;
        vec2 delta=fract(q)-.5-.21*vec2(sin(phase),cos(phase*.74))-.38*(seed.rg-.5);
        float r2=dot(delta,delta);
        // Keep the flight path anchored to its cell. A subset glows after dusk.
        // Vary the duty cycle by cell so the whole forest never blinks together.
        float insect=dusk*smoothstep(.59,.76,seed.a);
        float pulse=.5+.5*sin(phase*(1.4+.36*seed.g)+seed.a*15.);
        float halo=.22*exp(-r2*mix(620.,87.,insect))+exp(-r2*mix(7400.,2850.,insect));
        float brightness=mix(.64+.36*sin(phase*1.4),.08+1.85*pulse*pulse*pulse,insect);
        sum+=halo*smoothstep(.51,.68,seed.a)*brightness*
             smoothstep(.18,.54,abs(dir))*smoothstep(.27,1.,along)*(1.-smoothstep(5.,8.,along));
    }
    return sum;
}
)env";
// Keep independent raw strings below MSVC C2026's 16,380-byte literal limit.
inline constexpr char EnvironmentLighting[] =
    R"env(// Follow the segment towards a moving source through the existing depth snapshot.
// Only a nearby depth crossing blocks light. Remote foreground silhouettes are
// handled separately by the camera ray, avoiding shadows dragged along by it.
float envTrace(vec3 receiver,vec3 toLamp) {
    float coverage=0.;
    for(int j=0;j<5;++j) {
        vec3 v=receiver+toLamp*(.13+.18*float(j));
        float depth=dot(params[3].xyz,v);
        if(depth<=.08) break;
        vec2 projected=vec2(dot(params[1].xyz,v)*params[1].w,dot(params[2].xyz,v)*params[2].w)/depth;
        if(max(abs(projected.x),abs(projected.y))>.998) break;
        float gap=depth-envDepth(envBound(params[5].xy+params[5].zw*projected));
        coverage=max(coverage,smoothstep(.052,.20,gap)*(1.-smoothstep(1.5,3.8,gap)));
    }
    return 1.-.88*coverage;
}
// The second constant block is private to this fog draw. A light's own world
// position, the visible surface and the view ray determine three distinct
// contributions: diffuse bounce, reflected light, and scattering close to it.
vec3 envMoving(vec3 base,vec3 relative,vec3 n,vec3 ray,float d,float rain,float t,float day,bool solid) {
    vec3 sum=vec3(0.,0.,0.);
    float wet=0.;
    vec3 normalWet=n;
    if(solid && rain>.015 && n.z>.32) {
        vec2 paving=params[0].xy+relative.xy;
        vec4 ripple=fogNoiseAt(paving*vec2(.39,1.52)+vec2(.012,-.092)*t);
        wet=rain*smoothstep(.32,.94,n.z)*(.36+.95*ripple.b);
        normalWet=normalize(n+vec3((ripple.rg-.5)*vec2(.056,.079)*rain,0.));
    }
    for(int i=0;i<4;++i) {
        if(float(i)>=coverData[0].x) break;
        vec4 lamp=coverData[1+i*2];
        vec4 rgb=coverData[2+i*2];
        vec3 center=lamp.xyz-params[0].xyz;
        float along=dot(center,ray);
        vec3 offset=center-along*ray;
        float r2=dot(offset,offset);
        float visibility=smoothstep(.10,.62,along)*smoothstep(-.03,.16,d-along);
        if(r2<.90 && visibility>0.) {
            float halo=.33*exp(-r2*25.)+(.036+.083*rain)*exp(-r2*5.8);
            sum+=rgb.rgb*(rgb.w*visibility*halo);
        }
        if(!solid) continue;
        vec3 delta=center-relative;
        float rr=dot(delta,delta);
        if(rr>=lamp.w*lamp.w) continue;
        vec3 l=delta*rsqrtCompat(max(.00001,rr));
        float facing=dot(n,l);
        if(facing<-.09) continue;
        float fade=1.-rr/(lamp.w*lamp.w);
        float diff=(.17+.92*max(0.,facing))*fade*fade/(1.+.26*rr);
        vec3 halfWay=l-ray;
        float spec=clamp(dot(normalWet,halfWay)*rsqrtCompat(max(.00001,dot(halfWay,halfWay))),0.,1.);
        float gloss=wet*fade*(.46*pow(spec,28.)+2.95*pow(spec,244.));
        float shade=envTrace(relative+n*.032,delta);
        vec3 diffuse=vec3(.24,.24,.24)+sqrt(max(base,vec3(0.,0.,0.)))*1.18;
        sum+=rgb.rgb*(rgb.w*shade*smoothstep(-.09,.055,facing))*(diffuse*diff+gloss);
    }
    return (1.-base)*(1.-exp(-sum*(.60-.20*day)));
}
// One screen-space directional light per *native* flash. Reuse the room
// snapshot for both the blocker search and the reflected sky. No new flash
// timer, shadow atlas, extra scene traversal or camera-space rain curtain.
vec3 envStorm(vec3 base,vec3 p,vec3 relative,vec3 n,vec3 ray,float rain,float t,bool solid) {
    float flash=clamp(params[3].w-1.,0.,1.);
    vec3 skyDir=normalize(vec3(coverData[9].zw,.68));
    vec3 hue=vec3(.53,.72,1.);
    float sheet=pow(max(0.,dot(ray,skyDir)),5.);
    if(!solid) return hue*(.085+.23*sheet)*flash;
    float facing=clamp(dot(n,skyDir),0.,1.);
    float exposed=1.;
    if(facing>.01) {
        // Reject remote depth discontinuities, keep short cast silhouettes.
        for(int k=0;k<8;k++) {
            float f=float(k+1)*.125;
            vec3 test=relative+skyDir*(.085+7.8*f*f)+n*.048;
            float z=dot(test,params[3].xyz);
            if(z<.1) break;
            vec2 ndc=vec2(dot(test,params[1].xyz)*params[1].w,dot(test,params[2].xyz)*params[2].w)/z;
            if(max(abs(ndc.x),abs(ndc.y))>.996) break;
            float gap=z-envDepth(envBound(params[5].xy+params[5].zw*ndc));
            float block=smoothstep(.065,.18+.10*f,gap)*(1.-smoothstep(2.5,5.5,gap));
            exposed=min(exposed,1.-.90*block);
            if(exposed<.14) break;
        }
    }
    vec3 bounce=hue*(.033+.012*sheet);
    vec3 sunlit=hue*(.15+.42*sqrt(max(0.,dot(base,vec3(.24,.64,.12)))))*facing;
    if(n.z>.58 && rain>.01 && length(relative)<38.) {
        vec4 wave=fogNoiseAt(p.xy*vec2(.38,1.43)+vec2(.032,-.087)*t);
        vec3 wr=reflect(ray,normalize(n+vec3((wave.rg-.5)*vec2(.085,.14),0.)));
        float glint=pow(max(0.,dot(wr,skyDir)),15.);
        float sheen=rain*smoothstep(.58,.95,n.z)*(.32+.65*wave.b);
        float fres=.14+.86*pow(1.-clamp(-dot(n,ray),0.,1.),2.);
        // Energy stays on upward wet receivers. Read only valid, sky-facing
        // samples of the existing snapshot and attenuate at the viewport edge.
        float w=dot(wr,params[3].xyz);
        vec3 reflected=vec3(0.,0.,0.);
        if(w>.06) {
            vec2 xy=vec2(dot(wr,params[1].xyz)*params[1].w,dot(wr,params[2].xyz)*params[2].w)/w;
            float weight=1.-smoothstep(.82,.99,max(abs(xy.x),abs(xy.y)));
            vec2 q=envBound(params[5].xy+params[5].zw*xy);
            reflected=sceneAt(q)*weight*smoothstep(12.,44.,envDepth(q));
        }
        sunlit+=sheen*(hue*(.10+.65*glint)+reflected*.53)*(.37+.90*fres);
    }
    return (bounce+sunlit*exposed)*flash*(1.-clamp(base,0.,1.));
}

vec3 environmentColor(vec2 uv,vec3 original,vec3 rayVector,float z) {
    int mask=int(params[12].w+.5);
    float clock=params[13].w;
    float season=params[14].w;
    float t=params[0].w;
    float rain=clamp(params[7].y,0.,1.);
    float day=1.-smoothstep(.186,.294,abs(clock-.5));
    float sun=day*(1.-.89*rain);
    vec3 relative=rayVector*z;
    vec3 p=params[0].xyz+relative;
    float d=length(relative);
    vec3 ray=relative/max(d,.0001);
    vec3 dx=dFdx(relative),dy=dFdy(relative);
    vec3 area=cross(dx,dy);
    vec3 n=area*rsqrtCompat(max(dot(area,area),1.e-20));
    if(dot(n,ray)>0.) n=-n;
    // Cross-quad derivatives can span a silhouette at sharp depth edges.
    // Fade the normal there so it cannot create a false wet highlight.
    float footprint=max(.0001,z*params[4].w/(abs(params[5].w)*params[2].w));
    n*=1.-smoothstep(4.,15.,max(length(dx),length(dy))/footprint);
    vec2 slope=vec2(.28+(clock-.5)*2.7,.68);
    vec2 q=p.xy-p.z*slope;
    vec3 color=original;
    bool solid=readZ(uv)<.999999 && z>.01;
    if(solid) {
        if((mask&128)!=0 && season==1. && rain<.06 && d>10. && day>.4) {
            float hot=smoothstep(10.,27.,d)*(1.-smoothstep(.01,.28,ray.z))*sun;
            vec2 field=q*vec2(.076,.038)+vec2(.045,-.14)*t;
            vec2 warp=fogNoiseAt(field).rg-.5;
            vec2 dest=envBound(uv+warp*params[5].zw*vec2(.013,.025)*hot);
            float other=envDepth(dest);
            if(other>8. && abs(other-z)<.28*z)
                color=mix(color,sceneAt(dest),hot*effectStrength[1].w);
        }
        if((mask&2)!=0 && d<43. && effectStrength[0].y>0.) color*=1.-envContact(uv,relative,n,z)*effectStrength[0].y;
        if((mask&512)!=0 && season<3.5) {
            vec3 grade=season<.5 ? vec3(.982,1.075,1.035) :
                       season<1.5 ? vec3(1.13,1.06,.94) :
                       season<2.5 ? vec3(1.26,.956,.78) : vec3(.895,1.047,1.19);
            float luma=dot(color,vec3(.26,.64,.1));
            if(season>2.5) color=mix(color,vec3(luma,luma,luma),.24*day*effectStrength[2].y);
            color=mix(color,color*grade,(.16+.84*day)*(1.-.32*rain)*effectStrength[2].y);
        }
        if((mask&256)!=0 && sun>.01) {
            vec2 drift=q*.007+vec2(.019,-.009)*t;
            float cover=.74*fogNoiseAt(drift).b+.26*fogNoiseAt(drift*2.09).b;
            color*=1.-.33*sun*smoothstep(.36,.69,cover)*(.36+.64*max(0.,n.z))*effectStrength[2].x;
        }
        if((mask&16)!=0 && sun>.01) {
            float leaf=envLeaves(q,t);
            float slopeLight=.24+.76*max(0.,dot(n,normalize(vec3(slope,1.))));
            color+=effectStrength[1].x*sun*slopeLight*color*(leaf*vec3(.70,.64,.46)-vec3(.225,.22,.18));
        }
        if((mask&4)!=0 && d<53.) {
            float pattern=envCaustics(p,n,t)*(.27+.73*sun);
            color+=(1.-color)*vec3(.24,.83,.82)*pattern*effectStrength[0].z;
        }
        if((mask&1)!=0 && d<40.)
            color+=envLamps(clamp(color,0.,1.),p,n,ray,rain)*(.97-.58*day)*effectStrength[0].x;
        if((mask&64)!=0) {
            vec3 haze=mix(vec3(.13,.19,.30),vec3(.66,.815,.92),day);
            if((mask&512)!=0 && season==2.) haze+=vec3(.22,-.08,-.21)*day*effectStrength[2].y;
            haze=mix(haze,params[6].rgb,.41);
            color=mix(color,haze,.49*(1.-exp(-max(d-6.,0.)*.018))*effectStrength[1].z);
        }
    }
    if((mask&2048)!=0)
        color+=envStorm(color,p,relative,n,ray,rain,t,solid)*effectStrength[3].z;
    if((mask&1024)!=0)
        color+=envMoving(clamp(color,0.,1.),relative,n,ray,d,rain,t,day,solid);
    if((mask&8)!=0 && sun>.01)
        color+=vec3(1.,.91,.56)*sun*envShafts(params[0].xyz,ray,slope,d,t)*effectStrength[0].w;
    if((mask&32)!=0 && rain<.65)
        color+=mix(vec3(.85,1.,.27),vec3(1.,.84,.39),day)*envMotes(params[0].xyz,ray,d,t,1.-day)*
               (1.-rain)*effectStrength[1].y;
    return mix(original,clamp(color,0.,1.),params[15].w);
}
)env";
} // namespace Fast::FieldFog
