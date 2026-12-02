// Halo engine checks for the Mac's float output: every common host rate, state save and load, several
// instances at once, silence before the first note, recovery after All Sound Off.
#include <math.h>
#include <cmath>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "halo_api.h"

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); g_fail = 1; } } while (0)

static void Note(void* h, int note, int vel) { const uint8_t m[3] = { 0x90, (uint8_t)note, (uint8_t)vel }; halo_midi(h, m, 3); }

// Renders `seconds` in host blocks of `block` frames; returns RMS of the left channel, flags non-finite output.
static double RenderRms(void* h, double rate, double seconds, int block, bool* finite, std::vector<float>* keep = nullptr) {
  std::vector<float> l(block), r(block);
  const long total = static_cast<long>(rate * seconds);
  double sum = 0;
  for (long done = 0; done < total; done += block) {
    const int n = static_cast<int>(total - done < block ? total - done : block);
    halo_render(h, l.data(), r.data(), n);
    for (int i = 0; i < n; ++i) {
      if (!std::isfinite(l[i]) || !std::isfinite(r[i])) *finite = false;
      sum += l[i] * l[i];
      if (keep) keep->push_back(l[i]);
    }
  }
  return sqrt(sum / total);
}

int main() {
  // 1. Every common rate gives the same level (the converter only changes the rate).
  const double rates[] = { 44100, 48000, 88200, 96000, 176400, 192000 };
  double base = 0;
  for (double rate : rates) {
    void* h = halo_create(rate);
    CHECK(h, "create at %g", rate);
    bool finite = true;
    const double before = RenderRms(h, rate, 0.2, 512, &finite);
    CHECK(before == 0.0, "silent before the first note at %g Hz", rate);
    Note(h, 48, 100);
    const double rms = RenderRms(h, rate, 1.0, 512, &finite);
    CHECK(finite, "finite output at %g Hz", rate);
    CHECK(rms > 0.005, "sound at %g Hz (rms %g)", rate, rms);
    if (base == 0) base = rms;
    CHECK(fabs(rms / base - 1.0) < 0.05, "level at %g Hz is %.3f of 44.1 kHz", rate, rms / base);
    halo_destroy(h);
  }

  // 2. Block size does not change the sound (sample-accurate engine).
  {
    void* a = halo_create(48000), *b = halo_create(48000);
    Note(a, 55, 90); Note(b, 55, 90);
    std::vector<float> xa, xb; bool f = true;
    RenderRms(a, 48000, 0.5, 64, &f, &xa);
    RenderRms(b, 48000, 0.5, 1000, &f, &xb);
    CHECK(xa == xb, "block size 64 and 1000 give the same output");
    halo_destroy(a); halo_destroy(b);
  }

  // 3. State save and load: every setting comes back.
  {
    void* a = halo_create(48000);
    halo_set(a, "model", "3"); halo_set(a, "voices", "2"); halo_set(a, "structure", "71.5");
    halo_set(a, "lfo4_dest", "3"); halo_set(a, "lfo4_mode", "2"); halo_set(a, "lfo4_follow", "1");
    halo_set(a, "lfo4_speed", "12.25"); halo_set(a, "volume", "-6.5");
    char s1[4096], s2[4096];
    halo_get(a, "state", s1, sizeof s1);
    void* b = halo_create(96000);
    halo_set(b, "state", s1);
    halo_get(b, "state", s2, sizeof s2);
    CHECK(!strcmp(s1, s2), "state round trip\n  %s\n  %s", s1, s2);
    char v[64];
    halo_get(b, "model", v, sizeof v); CHECK(!strcmp(v, "FM Voice"), "model after load: %s", v);
    halo_get(b, "lfo4_follow", v, sizeof v); CHECK(!strcmp(v, "On"), "lfo4 follow after load: %s", v);
    halo_destroy(a); halo_destroy(b);
  }

  // 4. Several instances: each keeps its own sound.
  {
    void* h[6];
    for (int i = 0; i < 6; ++i) { h[i] = halo_create(48000); char m[4]; snprintf(m, sizeof m, "%d", i); halo_set(h[i], "model", m); }
    for (int i = 0; i < 6; i += 2) Note(h[i], 40 + i, 100);
    double rms[6]; bool f = true;
    for (int k = 0; k < 20; ++k) for (int i = 0; i < 6; ++i) rms[i] = RenderRms(h[i], 48000, 0.02, 256, &f);
    for (int i = 0; i < 6; ++i) CHECK((i % 2 == 0) == (rms[i] > 0.0), "instance %d %s", i, i % 2 ? "should be silent" : "should sound");
    for (int i = 0; i < 6; ++i) halo_destroy(h[i]);
  }

  // 5. All Sound Off silences at once, and the next note plays again.
  {
    void* h = halo_create(44100); bool f = true;
    halo_set(h, "damping", "100");
    Note(h, 60, 127);
    RenderRms(h, 44100, 0.3, 512, &f);
    const uint8_t off[3] = { 0xB0, 120, 0 };
    halo_midi(h, off, 3);
    RenderRms(h, 44100, 0.002, 88, &f);   // the converter's few samples already in hand
    CHECK(RenderRms(h, 44100, 0.1, 512, &f) == 0.0, "silent after All Sound Off");
    Note(h, 60, 127);
    CHECK(RenderRms(h, 44100, 0.3, 512, &f) > 0.005, "plays after All Sound Off");
    halo_destroy(h);
  }

  printf(g_fail ? "engine_test: FAILED\n" : "engine_test: all passed\n");
  return g_fail;
}
