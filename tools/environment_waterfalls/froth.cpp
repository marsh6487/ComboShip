#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstdio>
using namespace std;
double hash2(int i,int j){
 uint32_t n=i*1597334677u+j*3812015801u+17379u;
 n=(n^(n>>16))*2246822519u;n=(n^(n>>13))*3266489917u;
 return (n^(n>>16))*(2./4294967296.)-1;
}
double mix(double a,double b,double t){return a+(b-a)*t;}
double noise(double u,double v,int w,int h){
 u=(u-floor(u))*w;v=(v-floor(v))*h;
 int x=floor(u),y=floor(v);double a=u-x,b=v-y;a=a*a*(3-2*a);b=b*b*(3-2*b);
 return mix(mix(hash2(x,y),hash2((x+1)%w,y),a),mix(hash2(x,(y+1)%h),hash2((x+1)%w,(y+1)%h),a),b);
}
double fb(double u,double v,int w,int h){
 double f=0,s=.56;
 for(int i=0;i<5;i++){f+=s*noise(u,v,w,h);s*=.62;w*=2;h*=2;}return f;
}
int main(){
 for(int y=0;y<512;y++)for(int x=0;x<512;x++){
 double u=x/512.,v=y/512.;
 double a=fb(u,v,9,5), b=fb(u+.38,v,16,13);
 double s=u+.021*a+.010*b,t=v+.058*b+.023*a;
 double plume=fb(s,t,17,4),grain=fb(s,t,57,32), fine=fb(u,v,155,142);
 double l=clamp(.72+.46*plume+.26*grain+.21*fine+.16*a+.19*b,0.,1.);
 double foam=clamp(3.*(grain+.36*b+.2*fine+.1*a-.185),0.,1.);
 for(double channel:{(142+113*l),(178+77*l),(173+82*l),(201+54*l)})putchar(lround(mix(channel,255.,foam)));
 }
}
