#define private public
#include "Source/VoiceFX.h"
#include <cstdio>
#include <random>
using namespace vfx;
int main(){ NoiseReducer nr; std::mt19937 r(1); std::uniform_real_distribution<float> U(-1,1);
 for(int i=0;i<48000*3;i++){nr.process(U(r)*0.01f,true,12.f,1.2f);}
 double sg=0,sp=0,sn=0,sx=0;for(int k=5;k<500;k++){sg+=nr.gs[k];sp+=nr.ps[k];sn+=nr.pn[k];sx+=nr.g[k];}
 printf("mean gs %.3f  g %.3f  ps %.3e pn %.3e ratio ps/pn %.2f\n",sg/495,sx/495,sp/495,sn/495,sp/sn);}
