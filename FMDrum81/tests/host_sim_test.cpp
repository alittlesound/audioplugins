// Simulates a host: 48 kHz, transport running at 120 BPM from bar 1, kick on every beat.
// Checks onsets land on the beat (after removing the reported latency), and a mid-song start/loop.
#include <cstdio>
#include <cmath>
#include <vector>
#include "EngineHost.h"
using namespace fmd;
static std::vector<double> run(EngineHost& h, double fs, double startPpq, double seconds, double loopAt = -1, double loopTo = 0) {
  const int bs = 512; std::vector<float> L(bs), R(bs); float* outs[2] = { L.data(), R.data() };
  HostTime t; t.valid = true; t.running = true; t.tempo = 120; t.ppq = startPpq;
  std::vector<double> onsets; double prevE = 0; long long n = 0; int hold = 0;
  for (int b = 0; b < (int)(seconds * fs / bs); b++) {
    h.Process(outs, 2, bs, t, nullptr, 0, [](int, uint8_t, uint8_t, uint8_t) {});
    for (int i = 0; i < bs; i++, n++) {
      const double e = std::fabs(L[i]);
      if (hold > 0) hold--;
      if (e > 0.02 && hold == 0) { onsets.push_back((n - h.LatencyHostSamples()) / fs); hold = (int)(0.3 * fs); }
      (void)prevE;
    }
    t.ppq += bs / fs * 2.0;
    if (loopAt > 0 && t.ppq >= loopAt) t.ppq = loopTo + (t.ppq - loopAt);
  }
  return onsets;
}
int main() {
  EngineHost h; if (!h.Attach("/tmp/fmd_data")) return 1;
  h.Reset(48000);
  h.WithEngine([](const FmdApi& a) {
    FmdStep s; a.stepGet(0, 0, 0, &s); s.on = 1; s.velocity = 127;
    for (int k = 0; k < 16; k += 4) a.stepSet(0, 0, k, &s);
  });
  printf("latency %d samples\n", h.LatencyHostSamples());
  auto on = run(h, 48000, 0, 2.6);
  printf("from bar start:"); for (double o : on) printf(" %.4f", o); printf("\n");
  double worst = 0; for (size_t i = 0; i < on.size(); i++) worst = std::fmax(worst, std::fabs(on[i] - 0.5 * i));
  printf("worst deviation from beat grid: %.2f ms\n", worst * 1000);
  EngineHost h2; h2.Attach("/tmp/fmd_data"); h2.Reset(44100);
  h2.WithEngine([](const FmdApi& a) { FmdStep s; a.stepGet(0, 0, 0, &s); s.on = 1; s.velocity = 127; for (int k = 0; k < 16; k += 4) a.stepSet(0, 0, k, &s); });
  auto on2 = run(h2, 44100, 1.5, 2.6); // start half way through beat 2: next kick at ppq 2 = 0.25 s
  printf("mid-song start (44.1k):"); for (double o : on2) printf(" %.4f", o); printf("  (expect 0.25 0.75 ...)\n");
  return worst < 0.003 ? 0 : 2;
}
