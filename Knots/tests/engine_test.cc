// Knots engine checks for the Mac: every common host rate, block sizes, state save and load, several instances,
// HOLD let go by All Sound Off, and the new LFO destination Decay (range, and that it really changes the sound).
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "knots_api.h"
#include "knots_params.h"

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); g_fail = 1; } } while (0)

static void Midi3(void* h, int a, int b, int c) { const uint8_t m[3] = { (uint8_t)a, (uint8_t)b, (uint8_t)c }; knots_midi(h, m, 3); }

static double RenderRms(void* h, double rate, double seconds, int block, bool* finite, std::vector<float>* keep = nullptr) {
  std::vector<float> l(block), r(block);
  const long total = static_cast<long>(rate * seconds);
  double sum = 0;
  for (long done = 0; done < total; done += block) {
    const int n = static_cast<int>(total - done < block ? total - done : block);
    knots_render(h, l.data(), r.data(), n);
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
    void* h = knots_create(rate);
    CHECK(h, "create at %g", rate);
    CHECK(RenderRms(h, rate, 0.1, 512, &f) == 0.0, "silent before the first note at %g Hz", rate);
    Midi3(h, 0x90, 57, 100);
    const double rms = RenderRms(h, rate, 0.5, 512, &f);
    CHECK(f, "finite output at %g Hz", rate);
    CHECK(rms > 0.01, "sound at %g Hz (rms %g)", rate, rms);
    if (base == 0) base = rms;
    CHECK(fabs(rms / base - 1.0) < 0.05, "level at %g Hz is %.3f of 44.1 kHz", rate, rms / base);
    knots_destroy(h);
  }

  // 2. Block size does not change the sound.
  {
    void* a = knots_create(48000), *b = knots_create(48000);
    Midi3(a, 0x90, 60, 90); Midi3(b, 0x90, 60, 90);
    std::vector<float> xa, xb;
    RenderRms(a, 48000, 0.3, 64, &f, &xa);
    RenderRms(b, 48000, 0.3, 1000, &f, &xb);
    CHECK(xa == xb, "block size 64 and 1000 give the same output");
    knots_destroy(a); knots_destroy(b);
  }

  // 3. State save and load, Decay destination included.
  {
    void* a = knots_create(48000);
    knots_set(a, "model", "25"); knots_set(a, "voices", "2"); knots_set(a, "timbre", "71.5");
    knots_set(a, "lfo4_dest", "6"); knots_set(a, "lfo4_mode", "1"); knots_set(a, "scale", "12");
    char s1[8192], s2[8192], v[64];
    knots_get(a, "state", s1, sizeof s1);
    void* b = knots_create(96000);
    knots_set(b, "state", s1);
    knots_get(b, "state", s2, sizeof s2);
    CHECK(!strcmp(s1, s2), "state round trip");
    knots_get(b, "lfo4_dest", v, sizeof v); CHECK(!strcmp(v, "Decay"), "lfo4 destination after load: %s", v);
    knots_get(b, "model", v, sizeof v); CHECK(!strcmp(v, "FM"), "model after load: %s", v);
    knots_destroy(a); knots_destroy(b);
  }

  // 4. Several instances keep their own sound.
  {
    void* h[6];
    for (int i = 0; i < 6; ++i) h[i] = knots_create(48000);
    for (int i = 0; i < 6; i += 2) Midi3(h[i], 0x90, 40 + i, 100);
    double rms[6];
    for (int k = 0; k < 10; ++k) for (int i = 0; i < 6; ++i) rms[i] = RenderRms(h[i], 48000, 0.02, 256, &f);
    for (int i = 0; i < 6; ++i) CHECK((i % 2 == 0) == (rms[i] > 0.0), "instance %d %s", i, i % 2 ? "should be silent" : "should sound");
    for (int i = 0; i < 6; ++i) knots_destroy(h[i]);
  }

  // 5. HOLD: on from the panel, let go by All Sound Off (the plug-in then turns its button off).
  {
    void* h = knots_create(44100);
    knots_set(h, "hold", "1");
    CHECK(knots_hold(h) == 1, "hold on");
    Midi3(h, 0xB0, 120, 0);
    CHECK(knots_hold(h) == 0, "All Sound Off lets HOLD go");
    knots_destroy(h);
  }

  // 6. Decay as an LFO destination: the sweep starts at "decay_start" and goes up by Amount x 15 steps.
  {
    auto range = [&](void* h, int* lo, int* hi) {
      *lo = 999; *hi = -1;
      for (int i = 0; i < 400; ++i) {
        RenderRms(h, 48000, 0.005, 240, &f);
        const int d = knots_decay_index(h);
        *lo = d < *lo ? d : *lo; *hi = d > *hi ? d : *hi;
      }
    };
    int lo, hi;
    // No LFO on Decay: the envelope gets exactly the knob's setting, as on the MPC.
    void* h = knots_create(48000);
    knots_set(h, "decay", "9"); knots_set(h, "level", "1"); knots_set(h, "decay_start", "4");
    Midi3(h, 0x90, 60, 100);
    range(h, &lo, &hi);
    CHECK(lo == 72 && hi == 72, "decay 9 without modulation is table entry 72 (got %d..%d)", lo, hi);
    // A square LFO at 50 %: from the start step (0) up 7.5 steps; the Decay knob is not used meanwhile.
    knots_set(h, "decay_start", "0");
    knots_set(h, "lfo1_dest", "6"); knots_set(h, "lfo1_shape", "2"); knots_set(h, "lfo1_amount", "50"); knots_set(h, "lfo1_speed", "70");
    range(h, &lo, &hi);
    CHECK(lo == 0 && hi == 60, "start 0, Amount 50 %%: entries 0..60 (got %d..%d)", lo, hi);
    // Start at step 10, full Amount: 80 up, kept inside the table.
    knots_set(h, "decay_start", "10"); knots_set(h, "lfo1_amount", "100");
    range(h, &lo, &hi);
    CHECK(lo == 80 && hi == 127, "start 10, Amount 100 %%: entries 80..127 (got %d..%d)", lo, hi);
    // Two LFOs stack: 25 % + 25 % reach as far as one at 50 %.
    knots_set(h, "decay_start", "2"); knots_set(h, "lfo1_amount", "25");
    knots_set(h, "lfo2_dest", "6"); knots_set(h, "lfo2_shape", "2"); knots_set(h, "lfo2_amount", "25"); knots_set(h, "lfo2_speed", "70");
    range(h, &lo, &hi);
    CHECK(lo == 16 && hi == 76, "start 2, two LFOs at 25 %%: entries 16..76 (got %d..%d)", lo, hi);
    // LFOs taken off Decay: back to the knob.
    knots_set(h, "lfo1_dest", "0"); knots_set(h, "lfo2_dest", "0");
    range(h, &lo, &hi);
    CHECK(lo == 72 && hi == 72, "back to the Decay knob (got %d..%d)", lo, hi);
    knots_destroy(h);

    // It changes the sound: a note with a long decay dies away much faster with the LFO starting at the shortest.
    void* a = knots_create(48000), *b = knots_create(48000);
    for (void* x : { a, b }) { knots_set(x, "level", "1"); knots_set(x, "decay", "12"); }
    knots_set(b, "lfo1_dest", "6"); knots_set(b, "lfo1_amount", "20"); knots_set(b, "decay_start", "0");
    Midi3(a, 0x90, 60, 100); Midi3(b, 0x90, 60, 100);
    Midi3(a, 0x80, 60, 0); Midi3(b, 0x80, 60, 0);
    RenderRms(a, 48000, 0.3, 256, &f); RenderRms(b, 48000, 0.3, 256, &f);
    const double ta = RenderRms(a, 48000, 0.5, 256, &f), tb = RenderRms(b, 48000, 0.5, 256, &f);
    CHECK(tb < ta * 0.5, "a short decay from the LFO shortens the tail (%.4f vs %.4f)", tb, ta);
    knots_destroy(a); knots_destroy(b);
  }

  CHECK(f, "all output finite");
  printf(g_fail ? "engine_test: FAILED\n" : "engine_test: all passed\n");
  return g_fail;
}
