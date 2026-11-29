// DAW loop over beats 0..2 with a loud kick on beat 0 and a soft one on beat 1, plus a tempo change.
// Run twice: host reports the loop points (exact), and host does not (fallback plays the step late).
#include <cstdio>
#include <cmath>
#include <vector>
#include <algorithm>
#include "EngineHost.h"
using namespace fmd;
static int run(bool reportLoop) {
  EngineHost h; h.Attach("/tmp/fmd_data"); h.Reset(48000);
  h.WithEngine([](const FmdApi& a) { FmdStep s; a.stepGet(0, 0, 0, &s); s.on = 1; s.velocity = 127; a.stepSet(0, 0, 0, &s); s.velocity = 30; a.stepSet(0, 0, 4, &s); });
  const int bs = 480; std::vector<float> L(bs), R(bs); float* o[2] = { L.data(), R.data() };
  HostTime t; t.valid = t.running = true; t.tempo = 120; t.ppq = 0; t.looping = reportLoop; t.loopStart = 0; t.loopEnd = 2;
  std::vector<float> all;
  std::vector<double> beatTimes; double tt = 0, ppq = 0;
  for (int b = 0; b < 600; b++) {
    if (b == 300) t.tempo = 90;
    h.Process(o, 2, bs, t, nullptr, 0, [](int, uint8_t, uint8_t, uint8_t) {});
    all.insert(all.end(), L.begin(), L.end());
    // expected hit times: every whole beat of the looped timeline
    for (int i = 0; i < bs; i++) { const double p0 = ppq; ppq += t.tempo / 60.0 / 48000.0; if (ppq >= 2.0) ppq -= 2.0; if (std::floor(p0) != std::floor(ppq)) beatTimes.push_back(tt); tt += 1 / 48000.0; }
    t.ppq += bs / 48000.0 * t.tempo / 60.0; if (t.ppq >= 2.0) t.ppq -= 2.0;
  }
  const int lat = h.LatencyHostSamples(); int bad = 0; double worst = 0;
  beatTimes.insert(beatTimes.begin(), 0.0);
  for (size_t k = 0; k + 1 < beatTimes.size(); k++) {
    // onset: first sample above threshold within +-30 ms of the expected beat
    const long c = (long)std::lround(beatTimes[k] * 48000) + lat;
    long on = -1; float pk = 0;
    for (long i = std::max(0l, c - 1440); i < std::min<long>((long)all.size(), c + 1440); i++) if (std::fabs(all[i]) > 0.01f) { on = i; break; }
    for (long i = std::max(0l, c - 1440); i < std::min<long>((long)all.size(), c + 2400); i++) pk = std::max(pk, std::fabs(all[i]));
    if (on < 0 || pk < 0.1f) bad++;
    else worst = std::max(worst, std::fabs((on - c) / 48.0));
  }
  // no extra hits between beats: count onsets with a 0.3 s hold
  int hits = 0, hold = 0; for (size_t i = 0; i < all.size(); i++) { if (hold) hold--; if (std::fabs(all[i]) > 0.01f && !hold) { hits++; hold = 14400; } }
  int expect = 0; for (double b : beatTimes) if ((long)std::lround(b * 48000) + lat < (long)all.size()) expect++;
  if (hits != expect) bad += std::abs(hits - expect);
  printf("%s: %zu beats, %d hits heard, %d wrong or missing, worst timing %.2f ms\n", reportLoop ? "host reports loop" : "no loop info", beatTimes.size() - 1, hits, bad, worst);
  return bad;
}
int main() { return run(true) + run(false) ? 1 : 0; }
