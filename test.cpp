#include "Source/VoiceFX.h"
#include <cstdio>
#include <random>
using namespace vfx;
static double rmsDb(const std::vector<float>& x,double a,double b,double sr){size_t i0=a*sr,i1=b*sr;double e=0;for(size_t i=i0;i<i1;i++)e+=x[i]*x[i];return 10*log10(e/(i1-i0)+1e-12);}
int main(){
  const double sr=48000; const int n=sr*10; std::vector<float> x(n,0); std::mt19937 rng(1); std::uniform_real_distribution<float> U(-1,1);
  float lp=0,lp2=0,lb=0;
  for(int i=0;i<n;i++){double t=i/sr; float w=U(rng); lp=lp*0.6f+w*0.4f; lp2=lp2*0.97f+w*0.03f; lb=lb*0.85f+w*0.15f; float w2=U(rng);
    float v=0; bool voice=(t>1&&t<3)||(t>4.5&&t<6)||(t>8&&t<9.5);
    if(voice){for(int h=1;h<14;h++)v+=std::sin(2*kPi*160*h*t)/h; v*=0.25f;}
    float br=((t>3.3&&t<3.9)||(t>6.4&&t<7)) ? lb*0.2f:0;          // вдохи
    float ss=(t>9.6&&t<9.68)? (w-lp2*1.f)*0.15f:0;                      // «с»
    x[i]=v+br+ss+ w2*0.006f;                                      // фоновый шум (~-40 дБ)
  }
  auto run=[&](Params p){Engine e; e.prepare(sr); std::vector<float> y=x; int L=e.latency(p); std::vector<float> o(n);
    for(int i=0;i<n;i+=480){int m=std::min(480,n-i); float* ch[2]={y.data()+i,y.data()+i}; std::vector<float> c2(y.begin()+i,y.begin()+i+m); ch[1]=c2.data(); e.process(ch,2,m,p);}
    std::vector<float> out(n,0); for(int i=L;i<n;i++) out[i-L]=y[i]; return out;};
  Params off; off.hpf=20; off.nrOn=false; off.dbOn=false; off.dsOn=false; off.lvOn=false; off.cpOn=false; off.limCeil=0; off.outGain=0;
  auto ref=run(off); printf("passthru check: in vs out rms (voice 1-3s) %.2f / %.2f dB\n",rmsDb(x,1,3,sr),rmsDb(ref,1,3,sr));
  Params nr=off; nr.nrOn=true; auto y1=run(nr);
  printf("NR  noise 0.2-0.8s: %.1f -> %.1f dB | voice 1-3s: %.1f -> %.1f dB\n",rmsDb(x,.2,.8,sr),rmsDb(y1,.2,.8,sr),rmsDb(x,1,3,sr),rmsDb(y1,1,3,sr));
  Params db=off; db.dbOn=true; auto y2=run(db);
  printf("DeBreath breath1 3.4-3.8s: %.1f -> %.1f dB | breath2 6.5-6.9: %.1f -> %.1f | voice 1-3s: %.1f -> %.1f\n",rmsDb(x,3.4,3.8,sr),rmsDb(y2,3.4,3.8,sr),rmsDb(x,6.5,6.9,sr),rmsDb(y2,6.5,6.9,sr),rmsDb(x,1,3,sr),rmsDb(y2,1,3,sr));
  Params ds=off; ds.dsOn=true; ds.dsThr=-45; auto y3=run(ds);
  printf("DeEss 'c' 9.6-9.68s: %.1f -> %.1f dB | voice 1-3s: %.1f -> %.1f\n",rmsDb(x,9.6,9.68,sr),rmsDb(y3,9.6,9.68,sr),rmsDb(x,1,3,sr),rmsDb(y3,1,3,sr));
  Params all; auto y4=run(all); bool bad=false; float pk=0; for(float v:y4){if(!std::isfinite(v))bad=true;pk=std::max(pk,std::fabs(v));}
  printf("ALL: nan=%d peak=%.3f voice1: %.1f voice3: %.1f voice-silence(2.0-2.5 after pause?) noise0.2-0.8: %.1f\n",bad,pk,rmsDb(y4,1,3,sr),rmsDb(y4,8,9.5,sr),rmsDb(y4,.2,.8,sr));
}
