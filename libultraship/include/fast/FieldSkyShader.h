#pragma once
namespace Fast::FieldSky {
inline constexpr char Body[] = R"sky(
float skySat(float x){return clamp(x,0.,1.);}
float skyHash(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float skyNoise(vec2 p){return iceAtGrad((vec2(1.,641.)+fract(p/128.)*128.)/1024.,vec2(0.,0.),vec2(0.,0.)).r;}
float skyFB(vec2 p){float a=0.,w=.5; for(int i=0;i<5;i++){a+=w*skyNoise(p);p=vec2(1.66*p.x-1.16*p.y,1.16*p.x+1.66*p.y)+17.3;w*=.5;}return a;}
float skyRidge(vec2 p){return 1.-abs(2.*skyFB(p)-1.);}
float skySmooth(float a,float b,float x){return smoothstep(a,b,x);}
float skyLine(vec2 p,vec2 a,vec2 b){vec2 d=b-a;return length(p-a-d*clamp(dot(p-a,d)/dot(d,d),0.,1.));}
vec3 skyColor(vec2 p, float time, float storm, float season, float mm, float clock, vec3 lunar, float flash, float pixel, vec3 base, float clouds, float stars){
 float sunHeight=cos((clock-.5)*6.2831853);
 float night=1.-smoothstep(-.15,.19,sunHeight);
 float winter=1.-step(.1,abs(season-3.));
 float autumn=1.-step(.1,abs(season-2.));
 float warmSky=(1.-smoothstep(.05,.60,abs(sunHeight)))*(1.-night);
 float shot=night>.72?2.:warmSky>.38?1.:0.;
 if(storm>.05 && night>.5)shot=3.;
 if(night>.85 && winter>.5 && storm<.1)shot=4.;
 if(night<.3 && storm>.06 && storm<.65 && warmSky>.35)shot=5.;
 float phase=1.-storm;
 // Native sun location in the same east/north/up convention as the camera.
 float angle=(clock-.5)*6.2831853;
 vec3 sunRay=normalize(vec3(-sin(angle),-cos(angle)/6.,cos(angle)));
 vec2 sun=vec2(skyAtan(sunRay.x,sunRay.y)*1.20,asin(sunRay.z)*1.10);
 vec2 moon=vec2(-.08,.46);
 vec3 lightcol=mix(mix(vec3(1.,.96,.82),vec3(1.,.63,.29),warmSky),vec3(.56,.72,1.),night);

 // The base is the actual composited native skybox, with the user's selected
 // texture pack and weather/time blend already applied. Never replace it.
 float h=max(p.y,.003);vec3 c=base;
 float gap=1.-smoothstep(.035,.18,dot(base,vec3(.27,.60,.13)));
 float sd=length((p-sun)*vec2(1.,1.));float md=length(p-moon);
 float solar=1.-night;
 // The games draw their native sun after this pass. Only add a soft halo.
 c+=lightcol*solar*(.12*exp(-sd*3.8)+.16*exp(-sd*15.))*(1.-storm*.7);
 c+=lunar*night*(1.-mm)*(.13*exp(-md*4.8)+.16*exp(-md*17.));
 float moonMask=1.-skySmooth(.042,.044,md);
 float cres= skySmooth(.044,.046,length(p-moon-vec2(.013,.007)));
 c=mix(c,lunar,(1.-mm)*night*moonMask*cres*(1.-storm*.14));
 // A rotating, dusty galactic band, with clustered stars.
 float spin=time*.008;vec2 q=vec2(cos(spin)*p.x+sin(spin)*p.y,-sin(spin)*p.x+cos(spin)*p.y);
 float galaxyDist=abs(q.y-.40-.39*q.x);
 float band=exp(-pow(galaxyDist/(.13+.055*skyNoise(q*10.)),1.55));
 float dust=skyFB(q*vec2(15.,21.)+38.);
 float core=exp(-length((q-vec2(-.35,.28))*vec2(.9,2.0))*2.);
 vec3 gal=mix(vec3(.18,.22,.52),vec3(.53,.30,.43),skyFB(q*7.+11.))*band*(.55+core)*pow(skySat(dust*1.6),2.6);
 gal*=.35+.65*skySmooth(.26,.57,skyFB(q*vec2(42.,24.)+77.));
 c+=night*gap*.48*stars*(1.-.13*storm)*skySmooth(.08,.34,h)*gal;
 // Bright, individually readable stars. A screen-footprint floor keeps the
 // core from collapsing between pixel centres at native resolution. Jitter
 // stays away from cell edges so a wider core cannot be cut off by the hash.
 vec2 grid=q*95.;vec2 id=floor(grid);
 vec2 d=fract(grid)-mix(vec2(.28,.28),vec2(.72,.72),vec2(skyHash(id+2.),skyHash(id+5.)));
 float r=skyHash(id);
 float tier=skySmooth(.955,.997,r);
 float radius=clamp(max(mix(.055,.115,tier),pixel*95.*.78),.055,.205);
 float dd=dot(d,d);
 float star=exp(-dd/(radius*radius));
 float edgeFade=1.-skySmooth(.19,.275,length(d));
 float halo=exp(-dd/(radius*radius*2.8))*.23*tier;
 float flare=(exp(-abs(d.x)/(.035+radius*.18)-abs(d.y)/.12)
             +exp(-abs(d.y)/(.035+radius*.18)-abs(d.x)/.12))*.21*step(.991,r);
 float twinkle=.77+.23*sin(time*(.8+r*1.6)+r*900.);
 vec3 tint=mix(vec3(.67,.81,1.),vec3(1.,.85,.65),skyHash(id+8.));
 c+=night*gap*.62*stars*(1.-.13*storm)*skySmooth(.02,.16,h)*step(.916,r)*edgeFade*
    ((star+halo+flare)*mix(.46,1.19,tier))*twinkle*tint;
 // Fine galactic dust remains secondary; filter its footprint and reduce its
 // amplitude as it becomes subpixel, rather than let it alias into noise.
 vec2 fine=q*250.;vec2 fi=floor(fine);float sf=skyHash(fi);
 float fr=clamp(max(.105,pixel*250.*.52),.105,.30);
 vec2 fd=fract(fine)-.5;
 float fs=exp(-dot(fd,fd)/(fr*fr))*step(.966,sf);
 float flux=min(1.,.14/fr);
 c+=night*gap*.30*stars*(1.-.13*storm)*fs*flux*(.13+.42*band)*(.78+.22*sin(time*1.2+sf*600.));

 if(night>.85 && storm<.55){
 float age=fract(time/83.)*83.-1.84;
 vec2 dir=normalize(vec2(-1.,-.52)),side=vec2(-dir.y,dir.x);
 vec2 delta=p-vec2(.64,.92);
 float along=dot(delta,dir),crossDist=dot(delta,side);
 float born=along/.79,lag=age-born;
 float glow=skySmooth(.0,.19,born)*(1.-skySmooth(1.12,1.42,born))*(.85+.55*exp(-pow(abs(born-1.03)*11.,2.)));
 float head=skySmooth(0.,.17,age)*(1.-skySmooth(1.12,1.43,age))*(1.+.54*exp(-pow(abs(age-1.03)*10.,2.)));
 float tail=max(0.,lag);
 float spread=.0011+.009*tail;
 float dist=abs(crossDist+.009*tail*sin(along*36.+time));
 float wake=glow*skySmooth(-.008,.007,lag);
 c+=gap*stars*wake*(vec3(.76,.91,1.)*exp(-dist/spread-14.*tail)+vec3(.15,.44,.94)*exp(-dist/(.005+.016*tail)-7.8*tail)+vec3(.18,.25,.54)*exp(-dist/.021-4.5*tail));
 vec2 rel=delta-dir*.79*age;
 float radius=length(rel);
 c+=gap*stars*head*(vec3(1.,.97,.83)*1.9*exp(-radius*177.)+vec3(.34,.68,1.)*exp(-radius*55.)+vec3(.13,.20,.47)*exp(-radius*19.));
 for(int j=0;j<13;j++){
 float k=float(j),birth=.37+.063*k,dt=age-birth;
 vec2 part=dir*(birth*.79+dt*(.32+.27*skyHash(vec2(k,3.))))+side*dt*(skyHash(vec2(8.,k))-.5)*.31;
 float r=length(delta-part);
 c+=gap*stars*vec3(1.,.74,.43)*skySmooth(0.,.03,dt)*(1.-skySmooth(.035,.30,dt))*exp(-r*330.)*1.19;
 }
 }
 // cold auroral curtains with layered, slowly undulating structure.
 float ay=.45+.10*sin(p.x*3.8+time*.31)+.05*sin(p.x*8.-time*.25);
 float rib=.56+.56*skyFB(vec2(p.x*6.+h*2.,h*4.+time*.15));
 float curtain=exp(-abs(h-ay)*6.)*skySmooth(ay-.035,ay+.012,h)*rib;
 c+=stars*gap*winter*(1.-storm)*night*curtain*mix(vec3(.025,.57,.36),vec3(.36,.20,.61),skySmooth(ay+.03,ay+.25,h))*(.45+.55*skyFB(vec2(p.x*7.,h*2.+time*.04)));

 // The accepted artwork-first POC is a delicate veil, not an opaque
 // projection of a second cloud bank. Retain native cloud silhouettes.
 // A second, broad storm layer moves independently at low opacity.
 float veil=skySmooth(.48,.79,skyFB(p*vec2(3.,14.)+vec2(.021*time,2.)));
 c=mix(c,mix(vec3(.78,.90,1.),vec3(.14,.22,.40),night),clouds*veil*.08*(1.-night*.7));
 float rainVeil=skySmooth(.38,.73,skyFB(p*vec2(4.,7.)-vec2(time*.043,9.)));
 c=mix(c,mix(vec3(.38,.47,.59),vec3(.075,.12,.22),night),clouds*storm*rainVeil*.11);
 c+=flash*vec3(.65,.77,1.)*exp(-length(p-vec2(.31,.47))*2.8)*(.075+.10*veil);

 if(shot==5.){
 vec2 ray=vec2(p.x,p.y*1.125)-vec2(.055,-.154);
 float rad=length(ray);
 float fog=skyFB(vec2(p.x*3.1+time*.072,p.y*1.6+15.));
 float mist=skyFB(vec2(p.x*14.+time*.135,p.y*2.+6.));
 float veil=skySmooth(.085,.35,h)*(.55+.45*skySmooth(.22,.75,fog))*(.73+.33*mist);
 float rw=skySmooth(.18,.68,phase)*veil*(1.-.51*skySmooth(.46,.79,dot(c,vec3(.30,.58,.12))))*(.65+.44*skySmooth(.29,.63,fog))*(1.-.29*skySmooth(.40,.84,p.x));
 float b=(rad-.893)/.044;
 vec3 bow=vec3(0.,0.,0.);
 for(int i=0;i<15;i++){
 float t=float(i)/14.;
 vec3 col=mix(vec3(.55,.18,1.),vec3(.04,.58,1.),skySmooth(.0,.26,t));
 col=mix(col,vec3(.16,1.,.52),skySmooth(.25,.46,t));
 col=mix(col,vec3(1.,.90,.12),skySmooth(.45,.68,t));
 col=mix(col,vec3(1.,.18,.045),skySmooth(.67,.92,t));
 float d=b-(t*2.-1.);
 float e=(rad-1.072)/.062+(t*2.-1.);
 bow+=col*(exp(-d*d*6.2)+.13*exp(-e*e*5.))*.197;
 }
 float inner=1.-skySmooth(.844,.932,rad);
 c*=1.-.19*rw*skySmooth(.88,.956,rad)*(1.-skySmooth(1.01,1.13,rad));
 c=mix(c,vec3(.94,.91,.87),rw*(.14*inner+.065*exp(-b*b*.35)));
 c+=rw*bow*(vec3(1.,1.,1.)-c*.72)*.51;
 }
 return c;
}
float skyBird(vec2 p,float index,float time,float storm,float night){
 float t=time*.115+.37;float xx=fract((t+index*.097)/2.7)*2.7-1.35;
 float yy=.46+.065*sin(index*2.8)+.03*sin(t*4.+index);
 if(index>4.){xx=.39+.23*cos(time*.65+index);yy=.47+.06*sin(time*.65+index);}
 vec2 b=(p-vec2(xx,yy))*(index>4.?115.:145.);
 float flap=index>4.?.24:.8*sin(time*6.7+index*1.3)*smoothstep(-.4,.5,sin(time*2.+index));
 float d=min(skyLine(b,vec2(0,0),vec2(-.9,.55+flap)),skyLine(b,vec2(0,0),vec2(.9,.55+flap)));
 d=min(d,min(skyLine(b,vec2(-.9,.55+flap),vec2(-1.8,.05+flap*.6)),skyLine(b,vec2(.9,.55+flap),vec2(1.8,.05+flap*.6))));
 return (1.-skySmooth(.075,.19,d))*(1.-storm)*(1.-night*.85);
}


vec4 skySurface(vec3 pos, vec2 uv){
 if(params[7].z<1.5) return vec4(0.,0.,0.,0.);
 vec3 ray=normalize(params[3].xyz+params[1].xyz*pos.x/max(.01,params[1].w)+params[2].xyz*pos.y/max(.01,params[2].w));
 float yaw=skyAtan(ray.x,ray.y);
 vec2 p=vec2(yaw*1.20,asin(clamp(ray.z,-1.,1.))*1.10);
 // Angular pixel footprint from the continuous direction, not discontinuous
 // yaw at the seam. Evaluate derivatives before the conditional seam sample.
 float pixel=clamp(1.2*max(length(dFdx(ray)),length(dFdy(ray))),.00015,.008);
 float time=params[0].w,storm=params[7].x,clock=params[8].x;
 vec3 base=sceneAt(uv);
 float clouds=params[8].z, stars=params[8].w;
 vec3 color=skyColor(p,time,storm,params[7].y,params[7].w,clock,params[12].rgb,params[8].y,pixel,base,clouds,stars);
 float night=1.-smoothstep(-.15,.19,cos((clock-.5)*6.2831853));
 float birds=0.;
 for(int j=0;j<8;j++)birds=max(birds,skyBird(p,float(j),time,storm,night));
 color=mix(color,vec3(.025,.041,.052),birds);
 // Blend the two azimuth sides only in the seam strip. Both approach
 // the same mean at +/-pi; retain clouds rather than fading to flat blue.
 float edge=smoothstep(3.57,3.7699112,abs(p.x));
 if(edge>0.){
   vec2 opposite=p-vec2(sign(p.x)*7.5398224,0.);
   vec3 seam=skyColor(opposite,time,storm,params[7].y,params[7].w,clock,params[12].rgb,params[8].y,pixel,base,clouds,stars);
   color=mix(color,seam,.5*edge);
 }
 // Below the horizon the existing skybox is still the authority.
 return vec4(mix(base,clamp(color,0.,1.),smoothstep(-.025,.015,p.y)),1.);
}

)sky";
}
