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
vec3 skyColor(vec2 p, float time, float storm, float season, float mm, float clock, vec3 lunar, float flash){
 float sunHeight=cos((clock-.5)*6.2831853);
 float night=1.-smoothstep(-.15,.19,sunHeight);
 float winter=1.-step(.1,abs(season-3.));
 float autumn=1.-step(.1,abs(season-2.));
 float warmSky=(1.-smoothstep(.05,.60,abs(sunHeight)))*(1.-night);
 float shot=night>.72?2.:warmSky>.38?1.:0.;
 if(storm>.05 && night>.5)shot=3.;
 if(night>.85 && winter>.5 && storm<.1)shot=4.;
 if(night<.3 && storm>.06 && storm<.65 && warmSky>.35)shot=5.;
 float wind=.26+.48*storm;
 float phase=1.-storm;
 float sunY=.18+.62*max(sunHeight,0.);
 vec2 sun=vec2(-.30,sunY),moon=vec2(-.08,.46);
 vec3 zen=mix(vec3(.095,.36,.68),vec3(.075,.23,.49),warmSky);
 vec3 hor=mix(vec3(.68,.86,.91),vec3(1.,.49,.24),warmSky);
 zen=mix(zen,vec3(.013,.024,.083),night);
 hor=mix(hor,vec3(.11,.19,.34),night);
 vec3 lightcol=mix(mix(vec3(1.,.96,.82),vec3(1.,.63,.29),warmSky),vec3(.56,.72,1.),night);

 float h=max(p.y,.003);vec3 c=mix(hor,zen,pow(skySat(h),.48));
 float sd=length((p-sun)*vec2(1.,1.));float md=length(p-moon);
 float solar=1.-night;
 c+=lightcol*solar*(.23*exp(-sd*3.8)+.40*exp(-sd*15.));
 c=mix(c,vec3(1.,.96,.78),(1.-mm)*solar*(1.-skySmooth(.038,.045,sd))*(1.-storm));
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
 c+=night*(1.-.13*storm)*skySmooth(.08,.34,h)*gal;
 vec2 grid=q*vec2(145.,145.);vec2 id=floor(grid);vec2 d=fract(grid)-vec2(skyHash(id+2.),skyHash(id+5.));float r=skyHash(id);
 float star=exp(-dot(d,d)*mix(40.,150.,r))*step(.925,r);
 float twinkle=.55+.45*sin(time*(1.2+r*3.)+r*900.);
 c+=night*(1.-.13*storm)*skySmooth(.02,.16,h)*star*(.5+.5*twinkle)*mix(vec3(.72,.82,1.),vec3(1.,.8,.57),skyHash(id+8.));
 vec2 fine=q*320.;vec2 fi=floor(fine);float sf=skyHash(fi);float fs=exp(-dot(fract(fine)-.5,fract(fine)-.5)*45.)*step(.94,sf);
 c+=night*(1.-.13*storm)*fs*(.20+.65*band)*(.5+.5*sin(time*1.8+sf*600.));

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
 c+=wake*(vec3(.76,.91,1.)*exp(-dist/spread-14.*tail)+vec3(.15,.44,.94)*exp(-dist/(.005+.016*tail)-7.8*tail)+vec3(.18,.25,.54)*exp(-dist/.021-4.5*tail));
 vec2 rel=delta-dir*.79*age;
 float radius=length(rel);
 c+=head*(vec3(1.,.97,.83)*1.9*exp(-radius*177.)+vec3(.34,.68,1.)*exp(-radius*55.)+vec3(.13,.20,.47)*exp(-radius*19.));
 for(int j=0;j<13;j++){
 float k=float(j),birth=.37+.063*k,dt=age-birth;
 vec2 part=dir*(birth*.79+dt*(.32+.27*skyHash(vec2(k,3.))))+side*dt*(skyHash(vec2(8.,k))-.5)*.31;
 float r=length(delta-part);
 c+=vec3(1.,.74,.43)*skySmooth(0.,.03,dt)*(1.-skySmooth(.035,.30,dt))*exp(-r*330.)*1.19;
 }
 }
 // cold auroral curtains with layered, slowly undulating structure.
 float ay=.45+.10*sin(p.x*3.8+time*.31)+.05*sin(p.x*8.-time*.25);
 float rib=.56+.56*skyFB(vec2(p.x*6.+h*2.,h*4.+time*.15));
 float curtain=exp(-abs(h-ay)*6.)*skySmooth(ay-.035,ay+.012,h)*rib;
 c+=winter*(1.-storm)*night*curtain*mix(vec3(.025,.57,.36),vec3(.36,.20,.61),skySmooth(ay+.03,ay+.25,h))*(.45+.55*skyFB(vec2(p.x*7.,h*2.+time*.04)));

 c+=mix(vec3(.78,.90,1.),vec3(.18,.23,.38),night)*skySmooth(.49,.71,skyFB(p*vec2(3.,14.)+vec2(.021*time,2.)))*.20;
 for(int i=0;i<3;i++){
 float cloudX=fract((p.x+1.49)/2.98)*2.98-1.49;
 vec2 uv=vec2(.5,0.)+vec2(cloudX,p.y)*vec2(.33125,.828125);
 uv.x+=(time-3.)*(i==0?.009:i==1?.004:.012)*(1.+wind);
 uv.y+=.006*sin(p.x*4.+time*.5)+.008*skyFB(p*18.+time*.06);
 if(i==0){uv.x+=night*.028;uv.y+=night*.085;}
 if(true){
 float drift=sin(.48*time+3.*p.x+float(i)*2.);
 uv.y+=.010*drift+.009*(skyFB(p*9.+vec2(time*.12,0.))-.5);
 uv.x+=.007*(skyFB(p*17.+vec2(0.,time*.15))-.5);
 if(i==1)uv.x-=.013*(time-3.);
 if(i==0)uv.y+=.044*night;
 }
 vec2 at=vec2(1.5, float(i)*208.+2.5)+clamp(uv,vec2(0.,0.),vec2(1.,1.))*vec2(509.,203.);
 vec2 lr=iceAtGrad(at/1024.,vec2(0.,0.),vec2(0.,0.));
 vec2 oa=iceAtGrad((at+vec2(512.,0.))/1024.,vec2(0.,0.),vec2(0.,0.));
 vec4 v=vec4(lr.x,oa.x,lr.y,oa.y);
 v.a*=smoothstep(0.,.04,uv.x)*(1.-smoothstep(.96,1.,uv.x))*smoothstep(0.,.04,uv.y)*(1.-smoothstep(.96,1.,uv.y));
 float lum=v.r/max(.01,v.a),rim=v.b/max(.01,v.a);
 float warm=shot==1.?1.:autumn*.6;
 vec3 shade=mix(vec3(.36,.50,.72),vec3(.36,.22,.35),warm);
 vec3 lit=mix(vec3(1.07,1.065,1.04),vec3(1.38,.77,.32),warm);
 shade=mix(shade,vec3(.033,.064,.147),night);lit=mix(lit,vec3(.36,.48,.71),night);
 vec3 col=mix(shade,lit,pow(lum,.72));
 col+=rim*lightcol*(.20+.9*exp(-sd*4.))*(1.-night*.78);
 col+=lightcol*solar*exp(-sd*4.2)*(.27+.75*(1.-v.a));
 if(true){
 float face=v.g/max(v.a,.02);
 float hgt=skySmooth(.19,.80,h);
 float silver=exp(-md*3.)*night;
 float back=exp(-sd*2.4)*solar;
 vec3 deep=mix(vec3(.235,.355,.585),vec3(.275,.158,.34),warm);
 vec3 mid=mix(vec3(.67,.79,.925),vec3(.9,.38,.28),warm);
 vec3 top=mix(vec3(1.04,1.035,1.),vec3(1.38,.91,.44),warm);
 deep=mix(deep,vec3(.024,.043,.107),night);
 mid=mix(mid,vec3(.108,.165,.307)+lunar*.19*silver,night);
 top=mix(top,vec3(.24,.34,.58)+lunar*.56*silver,night);
 float bright=skySat(.75*lum+.26*face+.20*hgt-.09);
 col=mix(deep,mid,skySmooth(.00,.45,bright));
 col=mix(col,top,skySmooth(.32,.90,bright));
 col+=rim*(solar*lightcol*(.09+.65*back)+lunar*silver*.6);
 col+=back*lightcol*(.15+.52*(1.-v.a));
 col+=.055*night*lunar*exp(-md*3.);
 if(i==1)col=mix(col,hor,.21);
 }
 col=mix(col,vec3(.056,.076,.121)+vec3(.35,.39,.46)*lum+vec3(.15,.18,.23)*v.g,storm);
 col+=flash*vec3(.65,.77,1.)*exp(-length(p-vec2(.31,.47))*2.8)*(.55+lum);
 float cover=v.a*(i==2?storm*.90:1.-.42*night*(1.-storm))*skySmooth(.025,.12,h);
 if(shot==3.){
 float turbulent=skyFB(p*vec2(3.7,5.)+vec2(.11*time,13.));
 float gap=length((p-vec2(.03+.13*sin(time*.56),.50))*vec2(.86,1.7))+.48*(turbulent-.5);
 float thick=skySmooth(.19,.62,gap+.08*sin(.81*time));
 if(i==2)cover=v.a*(.035+.93*thick)*skySmooth(.04,.20,h);
 else cover=v.a*(.72+.27*thick)*skySmooth(.025,.12,h);
 col+=lunar*.095*exp(-md*4.)*(.24+lum);
 }
 c=mix(c,col,cover);
 }
 c+=lightcol*solar*exp(-sd*12.)*.36*(1.-storm);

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


vec4 skySurface(vec3 pos){
 if(params[7].z<1.5) return vec4(0.,0.,0.,0.);
 vec3 ray=normalize(params[3].xyz+params[1].xyz*pos.x/max(.01,params[1].w)+params[2].xyz*pos.y/max(.01,params[2].w));
 float yaw=skyAtan(ray.x,ray.y);
 vec2 p=vec2(yaw*1.20,asin(clamp(ray.z,-1.,1.))*1.10);
 float time=params[0].w,storm=params[7].x,clock=params[8].x;
 vec3 color=skyColor(p,time,storm,params[7].y,params[7].w,clock,params[12].rgb,params[8].y);
 float night=1.-smoothstep(-.15,.19,cos((clock-.5)*6.2831853));
 float birds=0.;
 for(int j=0;j<8;j++)birds=max(birds,skyBird(p,float(j),time,storm,night));
 color=mix(color,vec3(.025,.041,.052),birds);
 // Fade the azimuth seam to the atmospheric horizon/zenith colors.
 float edge=smoothstep(3.57,3.77,abs(p.x));
 color=mix(color,mix(vec3(.27,.48,.72),vec3(.025,.043,.12),night),edge);
 color=mix(color,mix(vec3(.68,.86,.91),vec3(.11,.19,.34),night),1.-smoothstep(-.15,.015,p.y));
 return vec4(clamp(color,0.,1.),1.);
}

)sky";
}
