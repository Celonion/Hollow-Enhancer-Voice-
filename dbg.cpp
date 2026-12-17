#include "Source/VoiceFX.h"
#include <cstdio>
#include <random>
using namespace vfx;
int main(){ NoiseReducer nr; std::mt19937 r(1); std::uniform_real_distribution<float> U(-1,1); double ei=0,eo=0; const int n=48000*3;
 for(int i=0;i<n;i++){float x=U(r)*0.01f; float y=nr.process(x,true,12.f,1.2f); if(i>48000){ei+=x*x;eo+=y*y;}}
 printf("in %.1f out %.1f dB\n",10*log10(ei/(n-48000)),10*log10(eo/(n-48000)));
 // passthrough with on=false
 NoiseReducer n2; ei=eo=0; for(int i=0;i<n;i++){float x=U(r)*0.01f; float y=n2.process(x,false,12.f,1.2f); if(i>48000){eo+=y*y;ei+=x*x;}} printf("off: in %.1f out %.1f\n",10*log10(ei/(n-48000)),10*log10(eo/(n-48000)));
}
