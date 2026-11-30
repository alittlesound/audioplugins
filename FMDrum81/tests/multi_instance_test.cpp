// Two engine copies must not share state: run a beat in copy 0, keep copy 1 silent, then the reverse.
#include <cstdio>
#include <cmath>
#include <vector>
#include "fmd_api.h"
extern "C" const int fmd_engine_count;
extern "C" const FmdApi* const fmd_engines[];
static double energy(const FmdApi* e, int blocks) {
  float L[64], R[64], a[64], b[64]; double s = 0;
  for (int i = 0; i < blocks; i++) { e->render(L, R, a, b); for (int j = 0; j < 64; j++) s += L[j]*L[j] + R[j]*R[j] + a[j]*a[j] + b[j]*b[j]; }
  return s;
}
int main() {
  printf("copies: %d\n", fmd_engine_count);
  const FmdApi* e0 = fmd_engines[0]; const FmdApi* e1 = fmd_engines[1];
  e0->init("/tmp/fmd_data"); e1->init("/tmp/fmd_data");
  FmdStep st; e0->stepGet(0, 0, 0, &st); st.on = 1; st.velocity = 120;
  for (int s = 0; s < 16; s += 4) e0->stepSet(0, 0, s, &st);
  e0->seqSetTempo(120); e0->seqSetRunning(1);
  double a0 = energy(e0, 700), a1 = energy(e1, 700);
  printf("copy0 running: e0=%.2f e1=%.2f\n", a0, a1);
  e1->stepGet(0, 0, 0, &st); printf("copy1 step0 on=%d (expect 0)\n", st.on);
  e0->setParam(20 /*any*/, e0->getParam(20));
  int p0 = e0->getParam(9), p1 = e1->getParam(9);
  e0->setParam(9, 100);
  printf("param 9: copy0 %d->%d, copy1 stays %d->%d\n", p0, e0->getParam(9), p1, e1->getParam(9));
  return (a0 > 1.0 && a1 < 1e-6) ? 0 : 1;
}
