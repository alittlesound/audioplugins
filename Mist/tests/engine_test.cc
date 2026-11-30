// Mist engine checks for the Mac: every common host rate (dry level, the delay the plug-in reports to the DAW, no
// output running short at any block size), the MIDI channels for Pitch Follow and TRIG, several instances.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "mist_api.h"

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); g_fail = 1; } } while (0)

static void Note(void* h, int channel, int note, int vel) {
  const uint8_t m[3] = { (uint8_t)(0x90 | (channel - 1)), (uint8_t)note, (uint8_t)vel };
  mist_midi(h, m, 3);
}

// Runs `seconds` of input through, in blocks of `block`; returns the output (left).
static std::vector<float> Run(void* h, double rate, double seconds, int block, const std::vector<float>& in) {
  std::vector<float> out;
  const long total = static_cast<long>(rate * seconds);
  std::vector<float> il(block), ir(block), ol(block), orr(block);
  for (long done = 0; done < total; done += block) {
    const int n = static_cast<int>(total - done < block ? total - done : block);
    for (int i = 0; i < n; ++i) il[i] = ir[i] = (done + i) < (long)in.size() ? in[done + i] : 0.0f;
    mist_process(h, il.data(), ir.data(), ol.data(), orr.data(), n);
    out.insert(out.end(), ol.begin(), ol.begin() + n);
  }
  return out;
}

int main() {
  // 1. Every rate: fully dry, the output is the input, delayed by what the plug-in reports; never short.
  const double rates[] = { 44100, 48000, 88200, 96000, 176400, 192000 };
  for (double rate : rates) {
    void* h = mist_create(rate);
    CHECK(h, "create at %g", rate);
    mist_set(h, "drywet", "0"); mist_set(h, "reverb", "0"); mist_set(h, "feedback", "0");
    std::vector<float> in(static_cast<size_t>(rate * 0.6), 0.0f);
    in[static_cast<size_t>(rate * 0.4)] = 0.5f;          // an impulse, once the knobs have settled
    const std::vector<float> out = Run(h, rate, 0.6, 333, in);
    size_t peak = 0;
    for (size_t i = 1; i < out.size(); ++i) if (fabsf(out[i]) > fabsf(out[peak])) peak = i;
    const long delay = static_cast<long>(peak) - static_cast<long>(rate * 0.4);
    const long reported = lround(mist_latency_seconds() * rate);
    CHECK(labs(delay - reported) <= 2, "%g Hz: delay %ld samples, reported %ld", rate, delay, reported);
    // Level: a 200 Hz tone comes out dry at the level it went in (the DSP runs at 32 kHz, so a click would not).
    {
      std::vector<float> tone(static_cast<size_t>(rate * 0.5));
      for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.4f * sinf(2 * (float)M_PI * 200 * i / (float)rate);
      const std::vector<float> o = Run(h, rate, 0.5, 256, tone);
      double si = 0, so = 0;
      for (size_t i = tone.size() / 2; i < tone.size(); ++i) { si += tone[i] * tone[i]; so += o[i] * o[i]; }
      CHECK(fabs(sqrt(so / si) - 1.0) < 0.05, "%g Hz: dry level %.3f of the input", rate, sqrt(so / si));
    }
    // Wet, any block size: the output never runs short.
    mist_set(h, "drywet", "100"); mist_set(h, "reverb", "40");
    std::vector<float> noise(static_cast<size_t>(rate));
    for (size_t i = 0; i < noise.size(); ++i) noise[i] = 0.2f * sinf(i * 0.05f);
    const int blocks[] = { 1, 7, 64, 128, 129, 512, 1000, 4096 };
    for (int b : blocks) Run(h, rate, 0.25, b, noise);
    CHECK(mist_underruns(h) == 0, "%g Hz: %ld blocks came up short", rate, mist_underruns(h));
    mist_destroy(h);
  }

  // 2. MIDI: Pitch Follow's note, by channel. Root until the first note; note-offs and velocity 0 change nothing.
  {
    void* h = mist_create(48000);
    CHECK(mist_note(h) == -1, "no note before the first one");
    Note(h, 1, 52, 100);
    CHECK(mist_note(h) == 52, "any channel: note 52 (got %d)", mist_note(h));
    Note(h, 1, 60, 0);
    CHECK(mist_note(h) == 52, "velocity 0 is a note-off: still 52 (got %d)", mist_note(h));
    mist_set(h, "midi_pitch", "2");
    Note(h, 1, 40, 100);
    CHECK(mist_note(h) == 52, "channel 2 only: a note on channel 1 is ignored (got %d)", mist_note(h));
    Note(h, 2, 45, 100);
    CHECK(mist_note(h) == 45, "channel 2: note 45 (got %d)", mist_note(h));
    // TRIG: off by default; any channel; one channel.
    Note(h, 2, 60, 100);
    CHECK(mist_midi_trigs(h) == 0, "TRIG from MIDI is off by default");
    mist_set(h, "midi_trig", "1");
    Note(h, 5, 60, 100);
    CHECK(mist_midi_trigs(h) == 1, "TRIG from any channel");
    mist_set(h, "midi_trig", "11");   // channel 10
    Note(h, 9, 60, 100); Note(h, 10, 60, 100); Note(h, 10, 62, 0);
    CHECK(mist_midi_trigs(h) == 2, "TRIG from channel 10 only (got %ld)", mist_midi_trigs(h));
    // The same channel for both: one note does both.
    mist_set(h, "midi_pitch", "10");
    Note(h, 10, 57, 90);
    CHECK(mist_note(h) == 57 && mist_midi_trigs(h) == 3, "one channel for both");
    mist_destroy(h);
  }

  // 3. Several instances keep their own sound.
  {
    void* h[4];
    for (int i = 0; i < 4; ++i) { h[i] = mist_create(48000); char m[4]; snprintf(m, sizeof m, "%d", i); mist_set(h[i], "mode", m); }
    std::vector<float> tone(48000);
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.3f * sinf(i * 0.03f);
    std::vector<float> silent(48000, 0.0f);
    double rms[4];
    for (int i = 0; i < 4; ++i) {
      const std::vector<float> o = Run(h[i], 48000, 1.0, 256, i % 2 ? silent : tone);
      double s = 0; for (float x : o) s += x * x; rms[i] = sqrt(s / o.size());
    }
    for (int i = 0; i < 4; ++i) CHECK((i % 2 == 0) == (rms[i] > 1e-4), "instance %d %s (rms %g)", i, i % 2 ? "should be silent" : "should sound", rms[i]);
    for (int i = 0; i < 4; ++i) mist_destroy(h[i]);
  }

  printf(g_fail ? "engine_test: FAILED\n" : "engine_test: all passed\n");
  return g_fail;
}
