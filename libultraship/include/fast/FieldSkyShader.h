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
// The approved R5 volume bake packs light/rim and face/coverage in two RG tiles.
vec4 skyCloudTile(vec2 uv,int layer){
 vec2 at=vec2(1.5,float(layer)*208.+2.5)+clamp(uv,vec2(0.,0.),vec2(1.,1.))*vec2(509.,203.);
 vec2 lr=iceAtGrad(at/1024.,vec2(0.,0.),vec2(0.,0.));
 vec2 oa=iceAtGrad((at+vec2(512.,0.))/1024.,vec2(0.,0.),vec2(0.,0.));
 return vec4(lr.x,oa.x,lr.y,oa.y);
}
// A continuous two-axis tile: the atlas has no terminal latitude on the dome.
vec4 skyCloudSample(vec2 uv,int layer){
 vec2 f=fract(uv), alt=fract(f+.5);
 vec2 edge=1.-smoothstep(vec2(0.,0.),vec2(.13,.13),min(f,1.-f));
 vec4 v=skyCloudTile(f,layer);
 if(edge.x>0.)v=mix(v,skyCloudTile(vec2(alt.x,f.y),layer),edge.x);
 if(edge.y>0.){
   vec4 y=skyCloudTile(vec2(f.x,alt.y),layer);
   if(edge.x>0.)y=mix(y,skyCloudTile(alt,layer),edge.x);
   v=mix(v,y,edge.y);
 }
 return v;
}
// Nearest-cell distance and local facing produce soft volumetric billows
// without a per-pixel volume ray march. Domain warp breaks the cell grid.
vec3 skyPuff(vec2 p){
 vec2 cell=floor(p),f=fract(p),facing=vec2(0.,0.);
 float dd=4.,weight=0.;
 for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
   vec2 o=vec2(float(x),float(y)),id=cell+o;
   vec2 center=vec2(skyHash(id+5.),skyHash(id+19.))*.64+.18;
   vec2 d=o+center-f;
   float ds=dot(d,d);
   dd=min(dd,ds);
   // A smooth blend of neighbouring lobes avoids hard Voronoi lighting edges.
   float w=exp(-ds*5.2);
   weight+=w;
   facing+=w*d;
 }
 return vec3(1.-clamp(sqrt(dd),0.,1.),facing/max(.001,weight));
}
)sky" R"sky(
vec3 skyColor(vec2 p, vec3 ray, float time, float storm, float season, float mm, float clock, vec3 lunar, float flash, float pixel, vec3 base, float clouds, float stars){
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
 // Slow continuous cloud advection. Do not multiply elapsed time by a
 // changing weather strength: that teleports clouds on a weather change.
 // Retain the reference preview's cloud placement at its nine-second
 // reference pose, but drift slowly and continuously away from that pose.
 float cloudTime=9.+(time-9.)*.60;
 float cloudDrift=cloudTime*1.55+4.32*storm-2.61;
 // Native sun location in the same east/north/up convention as the camera.
 float angle=(clock-.5)*6.2831853;
 vec3 sunRay=normalize(vec3(-sin(angle),-cos(angle)/6.,cos(angle)));
 // Stereographic coordinates cover the whole upper hemisphere. Unlike
 // azimuth/elevation strips, every heading converges to the SAME zenith.
 vec2 dome=ray.xy/(1.+max(ray.z,0.));
 vec2 cloudDome=vec2(dome.x,-dome.y);
 float sd=acos(clamp(dot(ray,sunRay),-1.,1.));
 vec2 moon=vec2(-.08,.46);
 vec3 lightcol=mix(mix(vec3(1.,.96,.82),vec3(1.,.63,.29),warmSky),vec3(.56,.72,1.),night);

 // Dynamic Sky owns the atmosphere above the horizon; the native sky is
 // still the fallback, and the cloud-strength slider blends it back in.
 vec3 zen=mix(vec3(.028,.155,.48),vec3(.075,.23,.49),warmSky);
 vec3 hor=mix(vec3(.56,.81,.96),vec3(1.,.49,.24),warmSky);
 zen=mix(zen,vec3(.013,.024,.083),night);
 hor=mix(hor,vec3(.11,.19,.34),night);
 zen=mix(zen,mix(vec3(.10,.17,.27),vec3(.014,.023,.074),night),storm);
 hor=mix(hor,mix(vec3(.48,.57,.65),vec3(.15,.23,.34),night),storm);
 float h=max(p.y,.003);
 vec3 c=mix(base,mix(hor,zen,pow(max(ray.z,0.),.60)),clouds);
 float md=length(p-moon);
 float solar=1.-night;
 // The games draw their native sun after this pass. Only add a soft halo.
 c+=lightcol*solar*(.14*exp(-sd*3.2)+.19*exp(-sd*15.))*(1.-storm*.76);
 c+=lunar*night*(1.-mm)*(.13*exp(-md*4.8)+.16*exp(-md*17.));
 float moonMask=1.-skySmooth(.042,.044,md);
 float cres= skySmooth(.044,.046,length(p-moon-vec2(.013,.007)));
 c=mix(c,lunar,(1.-mm)*night*moonMask*cres*(1.-storm*.14));
 // The R5 preview's dusty, rotating band, extended across the dome.
 // Its plane now intersects the upper hemisphere, not just the horizon.
 // Separately colored emission filaments survive the moving cloud veil.
 vec3 celestial=vec3(0.,0.,0.);
 vec3 starLight=vec3(0.,0.,0.);
 float skyTransmission=1.;
 if(night>.001 && stars>.001){
   float spin=time*.008;
   vec2 stellar=dome*2.12;
   vec2 q=vec2(cos(spin)*stellar.x+sin(spin)*stellar.y,-sin(spin)*stellar.x+cos(spin)*stellar.y);
   vec2 axis=vec2(.66*cos(spin)+.40*sin(spin),.66*sin(spin)-.40*cos(spin));
   vec3 normal=normalize(vec3(axis,.47));
   float galLat=dot(ray,normal);
   float warp=(skyFB(q*4.+17.)-.5)*.12;
   float galDist=abs(galLat+warp);
   float width=.15+.085*skyNoise(q*10.);
   float band=exp(-pow(galDist/width,1.52));
   float glowBand=exp(-pow(galDist/(width*1.80),1.8));
   float dust=skyFB(q*vec2(15.,21.)+38.);
   float filament=skyRidge(q*vec2(32.,19.)+77.);
   float nebulaDensity=skySmooth(.22,.70,dust);
   float lane=skySmooth(.23,.63,skyFB(q*vec2(8.,27.)+21.));
   float split=abs(galLat+warp-(skyNoise(q*12.+56.)-.5)*.08);
   float darkLane=1.-.65*exp(-split*split/.0017)*lane;
   float colorNoise=skyFB(q*5.4+11.);
   vec3 spectrum=mix(vec3(.07,.57,1.00),vec3(.34,.20,1.00),skySmooth(.22,.53,colorNoise));
   spectrum=mix(spectrum,vec3(1.00,.21,.64),skySmooth(.50,.73,colorNoise));
   float warm=skySmooth(.57,.79,skyFB(q*5.+83.));
   spectrum=mix(spectrum,vec3(1.00,.68,.30),warm*.72);
   float electric=skySmooth(.55,.82,skyFB(q*vec2(11.,6.)+61.));
   spectrum=mix(spectrum,vec3(.15,1.00,.79),electric*.70);
   float core=skySmooth(.48,.80,dust)*skySmooth(.48,.91,filament);
   vec3 gal=spectrum*(.13*glowBand+band*(.24+1.05*nebulaDensity+.60*core)*darkLane);
   gal*=.47+.53*skySmooth(.20,.69,skyFB(q*vec2(42.,24.)+77.));
   gal+=band*core*.22*vec3(.78,.90,1.);
   // Keep the band visible above the distant terrain in a downward view.
   float grey=dot(gal,vec3(.2126,.7152,.0722));
   celestial=max(vec3(0.,0.,0.),mix(vec3(grey,grey,grey),gal,1.12))*skySmooth(.09,.315,h);

   // A single star catalog spans the full magnitude range. Every point
   // has the same optical point-spread model; bright stars are not a second
   // class of oversized glow sprites. Use the analytic angular footprint
   // at the actual viewport, so the bright points remain resolved at 480p.
   vec2 grid=stellar*46.;
   vec2 id=floor(grid);
   float r=skyHash(id+vec2(47.,11.));
   vec2 d=fract(grid)-mix(vec2(.34,.34),vec2(.66,.66),
                          vec2(skyHash(id+2.),skyHash(id+5.)));
   if(r>.68){
     float magnitude=pow(skySat((r-.68)/.32),3.1);
     float tier=skySmooth(.875,.998,r);
     float phase1=time*(2.1+2.6*skyHash(id+32.))+skyHash(id+18.)*128.;
     float phase2=time*(5.2+4.0*skyHash(id+43.))+skyHash(id+7.)*145.;
     float phase3=time*(.75+1.6*skyHash(id+51.))+r*243.;
     float scint=.5+.5*sin(phase1+.59*sin(phase3));
     float shimmer=.5+.5*sin(phase2+.31*sin(phase1));
     // R12: independent slow envelopes interrupt the fast scintillation.
     // Only apparent flux varies. Angular positions and core size stay fixed.
     float envelope=.5+.5*sin(phase3+.52*cos(phase1*.43));
     float turbulence=.53*scint+.28*shimmer+.19*envelope;
     float air=1.-skySmooth(.06,.83,ray.z);
     float variation=mix(.32,1.12,tier)*mix(.71,1.,air);
     float transient=skySmooth(.62,.94,turbulence)*tier;
     float flux=(.18+1.89*magnitude)*max(.13,.86+variation*(turbulence-.5)*1.94)
                +.74*transient;
     // A fixed, nearly pixel-sized stellar core. The soft optical halo
     // scales with magnitude, not with time, so a twinkle does not
     // inflate into a visibly growing orb.
     float footprint=clamp(pixel*46.,.010,.17);
     float radius=clamp(max(mix(.021,.067,tier),footprint*mix(.53,1.025,tier)),.021,.218);
     float dd=dot(d,d);
     float psf=exp(-dd/(radius*radius));
     float haloRadius=max(radius*1.58,.089*tier);
     float seeing=exp(-dd/(haloRadius*haloRadius))*(.055+.235*tier);
     float outer=exp(-dd/(haloRadius*haloRadius*2.0))*.021*tier;
     float hue=skyHash(id+8.);
     vec3 colorTemp=mix(vec3(.70,.85,1.),vec3(1.,.86,.68),hue);
     vec3 coreTemp=mix(colorTemp,vec3(1.,.99,.98),.72);
     vec3 haloTemp=colorTemp*vec3(.91+.09*sin(phase2*.83),.98,.91+.09*cos(phase2*1.17));
     float cut=1.-skySmooth(.25,.33,length(d));
     starLight=flux*cut*(psf*coreTemp+(seeing+outer)*haloTemp)*skySmooth(.02,.16,h);
   }
   // The approved fine dust returns at a higher density; only the band
   // has dense luminous clusters, while open sky stays dark and legible.
   vec2 fine=stellar*286.;vec2 fi=floor(fine);float sf=skyHash(fi);
   float fr=clamp(max(.105,pixel*286.*.50),.105,.30);
   vec2 fd=fract(fine)-.5;
   float fs=exp(-dot(fd,fd)/(fr*fr))*step(.958-.022*band,sf);
   float flux=min(1.,.18/fr);
   starLight+=fs*flux*(.17+.70*band)*(.715+.285*sin(time*1.8+sf*600.))*mix(vec3(.84,.92,1.),spectrum,.46*band);
 }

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
 c+=stars*wake*(vec3(.76,.91,1.)*exp(-dist/spread-14.*tail)+vec3(.15,.44,.94)*exp(-dist/(.005+.016*tail)-7.8*tail)+vec3(.18,.25,.54)*exp(-dist/.021-4.5*tail));
 vec2 rel=delta-dir*.79*age;
 float radius=length(rel);
 c+=stars*head*(vec3(1.,.97,.83)*1.9*exp(-radius*177.)+vec3(.34,.68,1.)*exp(-radius*55.)+vec3(.13,.20,.47)*exp(-radius*19.));
 for(int j=0;j<13;j++){
 float k=float(j),birth=.37+.063*k,dt=age-birth;
 vec2 part=dir*(birth*.79+dt*(.32+.27*skyHash(vec2(k,3.))))+side*dt*(skyHash(vec2(8.,k))-.5)*.31;
 float r=length(delta-part);
 c+=stars*vec3(1.,.74,.43)*skySmooth(0.,.03,dt)*(1.-skySmooth(.035,.30,dt))*exp(-r*330.)*1.19;
 }
 }
 // cold auroral curtains with layered, slowly undulating structure.
 float ay=.45+.10*sin(p.x*3.8+time*.31)+.05*sin(p.x*8.-time*.25);
 float rib=.56+.56*skyFB(vec2(p.x*6.+h*2.,h*4.+time*.15));
 float curtain=exp(-abs(h-ay)*6.)*skySmooth(ay-.035,ay+.012,h)*rib;
 c+=stars*winter*(1.-storm)*night*curtain*mix(vec3(.025,.57,.36),vec3(.36,.20,.61),skySmooth(ay+.03,ay+.25,h))*(.45+.55*skyFB(vec2(p.x*7.,h*2.+time*.04)));

)sky" R"sky(
 // The original R5 volume bake now travels across a continuous hemispherical
 // cloud sheet. A broad moving ceiling sits behind the three detailed layers,
 // so even a fully overcast sky has structure, light shafts and silver depth.
 vec3 cloudMoon=mix(lunar,vec3(.8,.9,1.),mm);
 // Two independently drifting cloud heights, viewed through a continuous
 // horizontal projection. Domain-warped cells provide rounded storm billows;
 // the offset optical sample lights the side facing the obscured sun.
 vec2 plane=cloudDome/(.56+.44*max(ray.z,0.));
 vec2 flow=plane*vec2(5.2,5.2)+vec2(cloudDrift*.035,-cloudDrift*.013);
 vec2 warp=vec2(skyFB(flow*.68+12.),skyFB(flow*.68+41.))-.5;
 vec2 field=flow+warp*2.4;
 float mass=skyFB(field+vec2(9.,17.));
 float billow=skyRidge(field*1.95+vec2(12.,4.));
 float strata=skyFB(field*3.9+vec2(3.,31.));
 vec3 large=skyPuff(field*.82+vec2(9.,17.));
 vec3 small=skyPuff(field*1.92+vec2(19.,11.));
 float body=skySat(.45*large.x+.19*small.x+.45*mass+.13*strata);
 float key=exp(-sd*.85);
 vec2 keyDir=normalize(vec2(.7,.32)+sunRay.xy*.45);
 float facing=skySat(.50+dot(large.yz,keyDir)*1.20+dot(small.yz,keyDir)*.55+1.5*(skyFB(field+vec2(9.52,17.33))-mass));
 float shape=skySmooth(.25,.72,body);
 float lightBreak=skySmooth(.19,.86,facing)*(.50+.50*key);
 vec3 stormDeep=mix(vec3(.105,.137,.19),vec3(.012,.025,.059),night);
 vec3 stormMid=mix(vec3(.29,.365,.45),vec3(.059,.091,.16),night);
 vec3 stormSilver=mix(vec3(.75,.82,.89),vec3(.26,.39,.59),night);
 // The high deck moves more slowly than the near scud. Compare two
 // densities along the light direction to shade the undersides of folds.
 vec2 anvil=plane*2.82+cloudDrift*vec2(.029,-.011)+warp*.62;
 float highCloud=skyFB(anvil+vec2(23.,13.));
 float downLight=skyFB(anvil+keyDir*.23+vec2(23.,13.));
 float hollow=skySmooth(.31,.72,highCloud+.15*(mass-.5));
 float relief=skySat(.44+(downLight-highCloud)*2.65+.28*(facing-.5));
 vec3 ceiling=mix(stormDeep,stormMid,shape);
 ceiling=mix(ceiling,stormSilver,lightBreak*skySmooth(.31,.71,body)*.88);
 ceiling+=stormSilver*.10*key*skySmooth(.48,.75,billow);
 vec3 underside=mix(stormDeep*.72,stormMid*1.09,relief);
 vec3 silverBreak=mix(stormMid,stormSilver,skySmooth(.25,.77,relief));
 ceiling=mix(ceiling,mix(silverBreak,underside,hollow),.62);
 ceiling+=stormSilver*mix(.22,.34,night)*(1.-hollow)*(.45+.55*key)*relief;
 // Nested, rounded lit bodies create a proper overhead cloud canopy.
 // During clear weather the same cap has open blue gaps instead of a deck.
 float cap=smoothstep(.35,.76,ray.z);
 float fairCover=skySmooth(.39,.68,body)*cap*.82;
 vec3 fairCloud=mix(mix(vec3(.19,.34,.55),vec3(.75,.86,.97),shape),
                   vec3(1.02,1.03,1.04),lightBreak*shape);
 fairCloud=mix(fairCloud,mix(vec3(.025,.045,.10),vec3(.19,.30,.49),shape),night);
 // In bright daylight, combine the large rounded lobes into a coherent
 // cumulus mass. Fine noise shapes its edge, rather than tinting every
 // cloud patch dark blue. Ease into this treatment during morning light;
 // fully overcast and night keep the original optics.
 float fairWeather=1.-skySmooth(.12,.65,storm);
 float fairDay=skySmooth(.25,.70,sunHeight)*fairWeather;
 float dayBody=skySat(.66*large.x+.48*mass+.08*small.x);
 float dayCover=skySmooth(.38,.64,dayBody)*cap*.86;
 float dayVolume=skySmooth(.32,.75,dayBody);
 float dayLight=skySat(.46+.85*(facing-.5)+.66*(relief-.5)+.17*(dayVolume-.5));
 vec3 dayCloud=mix(vec3(.37,.46,.58),vec3(.79,.84,.89),skySmooth(.11,.71,dayLight));
 dayCloud=mix(dayCloud,vec3(.97,.98,.97),dayVolume*skySmooth(.30,.82,dayLight));
 fairCover=mix(fairCover,dayCover,fairDay);
 fairCloud=mix(fairCloud,dayCloud,fairDay);
 float fairAlpha=clouds*(1.-storm)*fairCover*(1.-night*.54);
 float stormAlpha=clouds*storm*mix(.97,.10+.20*hollow,night);
 c=mix(c,fairCloud,fairAlpha);
 c=mix(c,ceiling,stormAlpha);
 skyTransmission*=(1.-fairAlpha)*(1.-stormAlpha);
 float cirrus=skySmooth(.49,.73,skyFB(cloudDome*vec2(9.,24.)+vec2(.027*cloudTime,2.)));
 c+=clouds*mix(vec3(.65,.82,1.),vec3(.18,.23,.38),night)*cirrus*mix(.22,.065,fairDay)*(1.-.75*storm);
 for(int i=0;i<3;i++){
   float t=float(i);
   float a=t*1.32;
   vec2 sheet=vec2(cos(a)*cloudDome.x-sin(a)*cloudDome.y,sin(a)*cloudDome.x+cos(a)*cloudDome.y);
   float scale=i==0?1.02:i==1?1.24:1.13;
   vec2 uv=vec2(.50,.56)+sheet*scale;
   uv+=vec2(.034*t,-.085*t);
   uv+=vec2((i==1?-.007:.009),.0015+ .001*t)*cloudDrift;
   uv+=night*vec2(.028,.10)*(i==0?1.:0.);
   float turbulence=skyFB(cloudDome*11.+cloudTime*.06+t*7.);
   uv+=vec2(.009*(turbulence-.5),.009*sin(.48*cloudTime+cloudDome.x*3.+t*2.));
   vec4 upper=skyCloudSample(uv,i);
   vec2 bank=vec2(.5+p.x*(3./7.5398224),p.y*.828125);
   bank.x+=(cloudDrift-3.78-1.44*storm)*(i==0?.009:i==1?-.009:.012);
   bank.y+=.008*sin(cloudTime*.48+cloudDome.x*3.+t*2.);
   if(i==0)bank+=night*vec2(.028,.119);
   vec4 lower=skyCloudSample(bank,i)*smoothstep(0.,.035,bank.y);
   // The side-on R5 bake provides distant banks. Its upper texture
   // contributes only fine wisps over the genuinely rounded cloud cap.
   vec4 v=mix(lower,upper*.46,cap);
   // Keep the side-on volume banks near the horizon, but avoid stretching
   // their baked strokes over the zenith in the high-contrast daylight sky.
   v=mix(v,mix(lower,upper*.39,skySmooth(.22,.69,ray.z)),fairDay);
   float lum=skySat(v.r/max(.01,v.a)),rim=skySat(v.b/max(.01,v.a));
   float face=skySat(v.g/max(.02,v.a));
   // The old discrete shot selected a whole warm/cold palette in one frame.
   // Retain that look in storms but smoothly light the clear dawn/dusk banks.
   float warm=mix(shot==1.?1.:autumn*.6,
                  mix(autumn*.6,1.,skySmooth(.10,.78,warmSky)),fairWeather);
   float silver=exp(-md*3.)*night;
   float back=exp(-sd*1.8)*solar;
   vec3 deep=mix(vec3(.16,.28,.45),vec3(.275,.158,.34),warm);
   vec3 mid=mix(vec3(.63,.76,.92),vec3(.9,.38,.28),warm);
   vec3 top=mix(vec3(1.08,1.06,1.015),vec3(1.38,.91,.44),warm);
   deep=mix(deep,vec3(.024,.043,.107),night);
   mid=mix(mid,vec3(.108,.165,.307)+cloudMoon*.19*silver,night);
   top=mix(top,vec3(.24,.34,.58)+cloudMoon*.56*silver,night);
   float bright=skySat(.81*lum+.28*face+.12*max(ray.z,0.)-.08);
   vec3 col=mix(deep,mid,skySmooth(.04,.46,bright));
   col=mix(col,top,skySmooth(.34,.90,bright));
   col+=rim*(solar*lightcol*(.11+.55*back)+cloudMoon*silver*.6);
   col+=back*lightcol*(.055+.24*(1.-v.a));
   col+=.055*night*cloudMoon*exp(-md*3.);
   if(i==1)col=mix(col,hor,.14);
   // The volume bake already contains occlusion and sunlight. In daylight
   // prefer soft silver-grey bases and ivory tops over the old saturated
   // blue tint and additive highlights. Keep their internal light detail.
   float daylight=pow(skySat(.91*lum+.26*face+.12*max(ray.z,0.)),.70);
   vec3 daylightCol=mix(vec3(.38,.46,.56),vec3(.76,.81,.86),skySmooth(.025,.55,daylight));
   daylightCol=mix(daylightCol,vec3(.98,.98,.97),skySmooth(.30,.90,daylight));
   daylightCol+=rim*lightcol*(.08+.16*back);
   daylightCol*=.91+.13*relief;
   daylightCol*=mix(vec3(1.,1.,1.),vec3(1.05,.89,.76),warmSky*.80);
   col=mix(col,daylightCol,fairDay);
   // Strong sculpted rain-cloud shadows, cool highlights and diffuse backlight.
   // The weather ceiling is continuous even where the baked shape is thin.
   float shade=pow(skySat(.92*lum+.26*face+.21*(turbulence-.5)),.63);
   vec3 rainCol=mix(stormDeep*.65,stormMid,skySmooth(.02,.56,shade));
   rainCol=mix(rainCol,stormSilver,skySmooth(.34,.86,shade)*(.74+.26*key));
   rainCol+=rim*mix(vec3(.65,.77,.89),cloudMoon*.25,night)*(.42+.4*key);
   rainCol+=stormSilver*(.065+.11*back)*skySmooth(.28,.75,turbulence);
   // Darken occluded masses and keep rims bright at thin optical edges.
   float edgeLight=skySmooth(.06,.36,v.a)*(1.-skySmooth(.36,.89,v.a));
   float shadow=skySat(hollow*.65+(1.-relief)*.35);
   rainCol*=1.05-mix(.30,.44,night)*shadow;
   rainCol+=stormSilver*edgeLight*(.14+mix(.17,.30,night)*key)*relief;
   col=mix(col,rainCol,storm);
   col+=flash*vec3(.65,.77,1.)*(.34+.66*key)*(.55+lum);
   float cover=v.a*(i==2?storm*.67:mix(1.-.42*night,.78,storm))*skySmooth(.025,.12,h);
   // Strengthen coherent distant banks, without adding a second mottled
   // field over the procedurally rounded overhead bodies.
   float dayOpacity=mix(v.a,skySmooth(.03,.82,v.a),.38)*mix(1.,.78,cap)*skySmooth(.025,.12,h);
   if(i<2)cover=mix(cover,dayOpacity,fairDay);
   if(shot==3.){
     // Keep a moving translucent opening through the storm for the galaxy.
     float thick=skySmooth(.22,.71,mass+.16*(turbulence-.5));
     cover=v.a*(i==2? .08+.27*thick : .31+.23*thick)*skySmooth(.025,.12,h);
   }
   float cloudAlpha=clouds*cover;
   c=mix(c,col,cloudAlpha);
   skyTransmission*=1.-cloudAlpha;
 }
 // Scattered nebular light is softer than starlight. A little spectral
 // glow penetrates thin rain clouds, while discrete stars respect opacity.
 float celestialGain=night*stars;
 // Scattered galaxy light has a wider path through the clouds than points.
 float pointTransmission=skyTransmission*skySmooth(.035,.24,skyTransmission);
 c+=celestialGain*(celestial*(.14+.86*skyTransmission)*(1.-.03*storm)
                    +starLight*pointTransmission*(1.-.04*storm));
 // A soft shoulder keeps the silver daylight ridges from clipping to white.
 float peak=max(c.r,max(c.g,c.b));
 float over=max(0.,peak-.76);
 c*=mix(1.,(min(peak,.76)+.24*(1.-exp(-over/.24)))/max(.0001,peak),storm*clouds*solar);
 c+=clouds*lightcol*solar*exp(-sd*12.)*.24*(1.-storm);

 if(shot==5.){
 vec2 ray=vec2(p.x,p.y*1.125)-vec2(.055,-.154);
 float rad=length(ray);
 float fog=skyFB(vec2(p.x*3.1+cloudTime*.072,p.y*1.6+15.));
 float mist=skyFB(vec2(p.x*14.+cloudTime*.135,p.y*2.+6.));
 float veil=skySmooth(.085,.35,h)*(.55+.45*skySmooth(.22,.75,fog))*(.73+.33*mist);
 float rw=clouds*skySmooth(.18,.68,phase)*veil*(1.-.51*skySmooth(.46,.79,dot(c,vec3(.30,.58,.12))))*(.65+.44*skySmooth(.29,.63,fog))*(1.-.29*skySmooth(.40,.84,p.x));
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
 vec3 color=skyColor(p,ray,time,storm,params[7].y,params[7].w,clock,params[12].rgb,params[8].y,pixel,base,clouds,stars);
 float night=1.-smoothstep(-.15,.19,cos((clock-.5)*6.2831853));
 float birds=0.;
 for(int j=0;j<8;j++)birds=max(birds,skyBird(p,float(j),time,storm,night));
 color=mix(color,vec3(.025,.041,.052),birds*clouds);
 // Blend the two azimuth sides only in the seam strip. Both approach
 // the same mean at +/-pi; retain clouds rather than fading to flat blue.
 float edge=smoothstep(3.57,3.7699112,abs(p.x));
 if(edge>0.){
   vec2 opposite=p-vec2(sign(p.x)*7.5398224,0.);
   vec3 seam=skyColor(opposite,ray,time,storm,params[7].y,params[7].w,clock,params[12].rgb,params[8].y,pixel,base,clouds,stars);
   color=mix(color,seam,.5*edge);
 }
 // 3D Market rooms may use legacy image-sky faces all the way below
 // the horizon. Continue the atmospheric horizon there instead of showing
 // their old texture; preserve the native fallback as cloud strength is lowered.
 float marketBackground=params[12].w;
 float horizon=smoothstep(-.025,.015,p.y);
 float coverage=mix(horizon,1.,marketBackground);
 return vec4(mix(base,clamp(color,0.,1.),coverage),1.);
}

)sky";
}
