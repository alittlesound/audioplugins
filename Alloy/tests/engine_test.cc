// Alloy engine checks for the Mac: every common host rate, block sizes, state save and load, several instances,
// HOLD let go by All Sound Off, every model sounding, and no voice recoveries.
#include <math.h>
#include <cmath>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "alloy_api.h"
#include "alloy_params.h"

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); g_fail = 1; } } while (0)

static void Midi3(void* h, int a, int b, int c) { const uint8_t m[3] = { (uint8_t)a, (uint8_t)b, (uint8_t)c }; alloy_midi(h, m, 3); }

static double RenderRms(void* h, double rate, double seconds, int block, bool* finite, std::vector<float>* keep = nullptr) {
  std::vector<float> l(block), r(block);
  const long total = static_cast<long>(rate * seconds);
  double sum = 0;
  for (long done = 0; done < total; done += block) {
    const int n = static_cast<int>(total - done < block ? total - done : block);
    alloy_render(h, l.data(), r.data(), n);
    for (int i = 0; i < n; ++i) {
      if (!std::isfinite(l[i]) || !std::isfinite(r[i])) *finite = false;
      sum += l[i] * l[i];
      if (keep) keep->push_back(l[i]);
    }
  }
  return sqrt(sum / total);
}

int main() {
  bool f = true;
  // 1. Every common rate gives the same level.
  const double rates[] = { 44100, 48000, 88200, 96000, 176400, 192000 };
  double base = 0;
  for (double rate : rates) {
    void* h = alloy_create(rate);
    CHECK(h, "create at %g", rate);
    CHECK(RenderRms(h, rate, 0.1, 512, &f) == 0.0, "silent before the first note at %g Hz", rate);
    Midi3(h, 0x90, 57, 100);
    const double rms = RenderRms(h, rate, 0.5, 512, &f);
    CHECK(f, "finite output at %g Hz", rate);
    CHECK(rms > 0.01, "sound at %g Hz (rms %g)", rate, rms);
    if (base == 0) base = rms;
    CHECK(fabs(rms / base - 1.0) < 0.05, "level at %g Hz is %.3f of 44.1 kHz", rate, rms / base);
    alloy_destroy(h);
  }

  // 2. Block size does not change the sound.
  {
    void* a = alloy_create(48000), *b = alloy_create(48000);
    Midi3(a, 0x90, 60, 90); Midi3(b, 0x90, 60, 90);
    std::vector<float> xa, xb;
    RenderRms(a, 48000, 0.3, 64, &f, &xa);
    RenderRms(b, 48000, 0.3, 1000, &f, &xb);
    CHECK(xa == xb, "block size 64 and 1000 give the same output");
    alloy_destroy(a); alloy_destroy(b);
  }

  // 3. State save and load.
  {
    void* a = alloy_create(48000);
    alloy_set(a, "model", "3"); alloy_set(a, "newnote", "1"); alloy_set(a, "geometry", "71.5");
    alloy_set(a, "lfo4_dest", "13"); alloy_set(a, "lfo4_mode", "1"); alloy_set(a, "coarse", "-12");
    char s1[8192], s2[8192], v[64];
    alloy_get(a, "state", s1, sizeof s1);
    void* b = alloy_create(96000);
    alloy_set(b, "state", s1);
    alloy_get(b, "state", s2, sizeof s2);
    CHECK(!strcmp(s1, s2), "state round trip");
    alloy_get(b, "lfo4_dest", v, sizeof v); CHECK(!strcmp(v, "Play"), "lfo4 destination after load: %s", v);
    alloy_get(b, "model", v, sizeof v); CHECK(!strcmp(v, "Dark Voice"), "model after load: %s", v);
    alloy_destroy(a); alloy_destroy(b);
  }

  // 4. Several instances keep their own sound.
  {
    void* h[6];
    for (int i = 0; i < 6; ++i) h[i] = alloy_create(48000);
    for (int i = 0; i < 6; i += 2) Midi3(h[i], 0x90, 40 + i, 100);
    double rms[6];
    for (int k = 0; k < 10; ++k) for (int i = 0; i < 6; ++i) rms[i] = RenderRms(h[i], 48000, 0.02, 256, &f);
    for (int i = 0; i < 6; ++i) CHECK((i % 2 == 0) == (rms[i] > 0.0), "instance %d %s", i, i % 2 ? "should be silent" : "should sound");
    for (int i = 0; i < 6; ++i) alloy_destroy(h[i]);
  }

  // 5. HOLD: on from the panel, let go by All Sound Off (the plug-in then turns its button off).
  {
    void* h = alloy_create(44100);
    alloy_set(h, "hold", "1");
    CHECK(alloy_hold(h) == 1, "hold on");
    Midi3(h, 0xB0, 120, 0);
    CHECK(alloy_hold(h) == 0, "All Sound Off lets HOLD go");
    alloy_destroy(h);
  }

  // 6. Every model sounds, bowed, blown and struck, with no voice recoveries.
  {
    for (int model = 0; model < 4; ++model) {
      void* h = alloy_create(48000);
      char m[4]; snprintf(m, sizeof m, "%d", model);
      alloy_set(h, "model", m); alloy_set(h, "bow", "60"); alloy_set(h, "blow", "40"); alloy_set(h, "strike", "80");
      Midi3(h, 0x90, 48, 110);
      const double rms = RenderRms(h, 48000, 1.0, 256, &f);
      CHECK(rms > 0.005, "model %d sounds (rms %g)", model, rms);
      CHECK(alloy_resets(h) == 0, "model %d: no voice recoveries", model);
      alloy_destroy(h);
    }
  }

  // 7. PLAY strikes once per press; slurred notes do not strike again.
  {
    void* h = alloy_create(48000);
    alloy_set(h, "play", "1"); RenderRms(h, 48000, 0.05, 256, &f); alloy_set(h, "play", "0");
    CHECK(alloy_strikes(h) == 1, "PLAY: one strike (got %ld)", alloy_strikes(h));
    RenderRms(h, 48000, 1.0, 256, &f);
    alloy_set(h, "newnote", "1");
    Midi3(h, 0x90, 60, 100); RenderRms(h, 48000, 0.05, 256, &f);
    Midi3(h, 0x90, 64, 100); RenderRms(h, 48000, 0.05, 256, &f);
    CHECK(alloy_strikes(h) == 2, "slur: the second note does not strike (got %ld)", alloy_strikes(h));
    alloy_destroy(h);
  }

  CHECK(f, "all output finite");
  printf(g_fail ? "engine_test: FAILED\n" : "engine_test: all passed\n");
  return g_fail;
}
