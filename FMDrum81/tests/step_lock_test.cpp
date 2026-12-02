// A step's decay lock (what the step row's Decay field writes) changes how long that hit rings.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "EngineHost.h"
using namespace fmd;
static double play(EngineHost& h, double sec){ std::vector<float> L(480),R(480); float* o[2]={L.data(),R.data()}; HostTime t; t.valid=t.running=true; t.tempo=120; t.ppq=0; double e=0;
  for(int b=0;b<(int)(sec*100);b++){ h.Process(o,2,480,t,nullptr,0,[](int,uint8_t,uint8_t,uint8_t){}); for(float v:L) e+=v*v; t.ppq+=0.02; }
  t.running=false; h.Process(o,2,480,t,nullptr,0,[](int,uint8_t,uint8_t,uint8_t){}); return e; }
static double run(int lockValue) {
  EngineHost h; h.Attach("/tmp/fmd_data"); h.Reset(48000);
  const FmdApi* a = h.Api();
  int tg = 0; char n[40];
  for (int i = 1; i < a->modTargetCount(); i++) { a->modTargetName(i, n, 40); if (a->modTargetVoice(i) == 1 && !strcmp(n, "Veloc EG Decay")) { tg = i; break; } }
  if (!tg) { printf("no decay target for voice 1\n"); return -1; }
  FmdStep st; a->stepGet(0, 0, 0, &st); st.on = 1; st.velocity = 110;
  if (lockValue >= 0) { st.lock1Target = (uint8_t)tg; st.lock1Value = (uint8_t)lockValue; }
  h.PostCmd(EngineHost::kCmdStep, 0, 0, 0, 0, &st);
  h.PostCmd(EngineHost::kCmdTrackLength, 0, 0, 64);   // one hit per 4 bars
  return play(h, 1.5);
}
int main() {
  const double none = run(-1), shortD = run(10), longD = run(110);
  printf("energy of one hit: kit decay %.1f, step decay 10 -> %.1f, step decay 110 -> %.1f\n", none, shortD, longD);
  return (shortD > 0 && shortD < none * 0.8 && longD > none * 1.2) ? 0 : 1;
}
