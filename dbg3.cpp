#define private public
#include "Source/VoiceFX.h"
#include <cstdio>
#include <random>
using namespace vfx;
int main(){ const double sr=48000; DeBreath d; d.prepare(sr); Params p; p.dbOn=true; std::mt19937 rng(1); std::uniform_real_distribution<float> U(-1,1); float lb=0;
 for(int i=0;i<(int)(sr*8);i++){double t=i/sr; float w=U(rng); lb=lb*0.85f+w*0.15f; float v=0; bool voice=(t>1&&t<3)||(t>4.5&&t<6);
  if(voice){for(int h=1;h<14;h++)v+=std::sin(2*kPi*160*h*t)/h; v*=0.25f;}
  float br=((t>3.3&&t<3.9)||(t>6.4&&t<7))?lb*0.2f:0; float x=v+br+U(rng)*0.006f; float l=x,r=x; d.process(l,r,p);
  if(i%(256*20)==0 && ((t>3.2&&t<4.1)||(t>2.5&&t<3.2))) printf("t=%.2f tgt=%.0f s=%.2f ref=%.1f\n",t,d.tgt,d.s,d.ref);
  if(i==(int)(sr*3.6)){ // признаки в разгар вдоха
    printf("---- at 3.6s flags tail: "); for(int k=200;k<256;k++)printf("%d",d.fl[k]); printf("\n");}
 }}
