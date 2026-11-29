// Main stereo + 6 mono voice outputs through EngineHost: a voice set to "Dir" plays on its own
// output when the host connects it, and on the main pair when it does not.
#include <cstdio>
#include <vector>
#include "EngineHost.h"
#include "fmd_xparams.h"
using namespace fmd;
static const int PAR_AUDIO_OUT1 = 215; // generated/Layout.h
static void run(EngineHost& h, bool connectAll, double e[16])
{
  std::vector<std::vector<float>> buf(8, std::vector<float>(480));
  float* o[8]; for (int c = 0; c < 8; c++) o[c] = (connectAll || c < 2) ? buf[c].data() : nullptr;
  HostTime t; t.valid = true; t.running = false;
  for (int c = 0; c < 8; c++) e[c] = 0;
  h.PostTrigger(0, 120);
  for (int b = 0; b < 50; b++) {
    h.Process(o, 8, 480, t, nullptr, 0, [](int, uint8_t, uint8_t, uint8_t) {});
    for (int c = 0; c < 8; c++) if (o[c]) for (float v : buf[c]) e[c] += v * v;
  }
}
int main()
{
  EngineHost h; h.Attach("/tmp/fmd_data"); h.Reset(48000);
  h.PostParam(PAR_AUDIO_OUT1, FMD_OUT_DIRECT);
  double e[8];
  run(h, true, e);
  printf("all outputs connected: main %.3f, drum 1 out %.3f, others %.3f\n", e[0] + e[1], e[2], e[3] + e[4] + e[5] + e[6] + e[7]);
  const bool ok1 = e[2] > 1e-2 && e[0] + e[1] < 1e-9 && e[3] + e[4] + e[5] + e[6] + e[7] == 0;
  run(h, false, e);
  printf("only main connected: main %.3f\n", e[0] + e[1]);
  const bool ok2 = e[0] + e[1] > 1e-2;
  return ok1 && ok2 ? 0 : 1;
}
