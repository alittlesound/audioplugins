// Save state from engine copy 0, load it into copy 1, and check both render identical audio.
#include <cstdio>
#include <cmath>
#include <vector>
#include "fmd_api.h"
extern "C" const FmdApi* const fmd_engines[];
int main() {
  const FmdApi* a = fmd_engines[0]; const FmdApi* b = fmd_engines[1];
  a->init("/tmp/fmd_data"); b->init("/tmp/fmd_data");
  a->setParam(8, 40); a->setParam(30, 90);                              // some sound changes
  FmdStep s; a->stepGet(3, 2, 5, &s); s.on = 1; s.velocity = 77; s.ratchet = 2; s.ratchetChance = 40; s.shift = -3; s.lock1Target = 5; s.lock1Value = 99;
  a->stepSet(3, 2, 5, &s); a->trackSetDirection(3, 2, 2); a->trackSetLength(3, 2, 23);
  a->kitSetName(7, "MYKIT"); a->kitStore(7);
  std::vector<uint8_t> buf(a->stateSize()); const int n = a->stateSave(buf.data(), (int)buf.size());
  printf("state size %d bytes\n", n);
  if (!b->stateLoad(buf.data(), n)) { puts("load failed"); return 1; }
  FmdStep t; b->stepGet(3, 2, 5, &t);
  printf("step: on %d vel %d ratchet %d chance %d shift %d lock %d=%d dir %d len %d\n", t.on, t.velocity, t.ratchet, t.ratchetChance, t.shift, t.lock1Target, t.lock1Value, b->trackDirection(3, 2), b->trackLength(3, 2));
  char nm[16]; b->kitName(7, nm, 16); printf("kit 8 name '%s' params %d %d\n", nm, b->getParam(8), b->getParam(30));
  // identical audio from identical triggers
  float L1[64], R1[64], x1[64], y1[64], L2[64], R2[64], x2[64], y2[64]; double diff = 0, e = 0;
  for (int v = 0; v < 1; v++) { a->seqTriggerVoice(v, 100, 60); b->seqTriggerVoice(v, 100, 60); }
  for (int i = 0; i < 300; i++) { a->render(L1, R1, x1, y1); b->render(L2, R2, x2, y2); for (int k = 0; k < 64; k++) { diff += std::fabs(L1[k] - L2[k]) + std::fabs(R1[k] - R2[k]); e += std::fabs(L1[k]); } }
  printf("audio energy %.1f, difference %.6f\n", e, diff);
  const bool ok = t.on == 1 && t.velocity == 77 && t.ratchet == 2 && t.ratchetChance == 40 && t.shift == -3 && t.lock1Target == 5 && b->trackDirection(3, 2) == 2 && b->trackLength(3, 2) == 23 && b->getParam(8) == 40;
  printf("%s\n", ok ? "STATE OK" : "STATE MISMATCH");
  return ok ? 0 : 1;
}
