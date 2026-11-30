// Edit pattern 0, switch to 1 and edit, switch back: both must keep their steps and play.
#include <cstdio>
#include <cmath>
#include <vector>
#include "EngineHost.h"
using namespace fmd;
static double play(EngineHost& h, double sec){ std::vector<float> L(480),R(480); float* o[2]={L.data(),R.data()}; HostTime t; t.valid=t.running=true; t.tempo=120; t.ppq=0; double e=0;
  for(int b=0;b<(int)(sec*100);b++){ h.Process(o,2,480,t,nullptr,0,[](int,uint8_t,uint8_t,uint8_t){}); for(float v:L) e+=v*v; t.ppq+=0.02; } 
  t.running=false; h.Process(o,2,480,t,nullptr,0,[](int,uint8_t,uint8_t,uint8_t){}); return e; }
int main(){ EngineHost h; h.Attach("/tmp/fmd_data"); h.Reset(48000);
 auto on=[&](int pat,int tr,int s){ FmdStep st; h.Api()->stepGet(pat,tr,s,&st); st.on=1; st.velocity=110; h.PostCmd(EngineHost::kCmdStep,pat,tr,s,0,&st); };
 on(0,0,0); on(0,0,8); double e0=play(h,1.0);
 h.PostCmd(EngineHost::kCmdNextPattern,1); play(h,0.05); on(1,3,4); double e1=play(h,1.0);
 h.PostCmd(EngineHost::kCmdNextPattern,0); play(h,0.05);
 FmdStep st; h.Api()->stepGet(0,0,0,&st); int len=h.Api()->trackLength(0,0);
 double e0b=play(h,1.0);
 h.Api()->stepGet(1,3,4,&st); int p1=st.on;
 printf("pattern 1 energy %.1f | pattern 2 %.1f | back to 1: step0 on=%d len=%d energy %.1f | pattern 2 step kept=%d\n", e0, e1, (h.Api()->stepGet(0,0,0,&st), st.on), len, e0b, p1);
 return (e0b > 1 && p1) ? 0 : 1; }
