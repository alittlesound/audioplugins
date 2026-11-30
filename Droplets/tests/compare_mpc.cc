// Droplets: checks that the Mac engine sounds exactly like the MPC version.
//
// The MPC engine (tests/reference/droplets_engine_mpc.cc, unchanged from alittlesound/akaiplugins) and the Mac engine
// (engine/droplets_engine.cc) process the same input (tones, noise and silence) with the same random parameter changes:
// every knob, seed mode, quality, buffer, FREEZE, SEED, every LFO setting, a saved state loaded back, song positions, uneven block
// sizes. No MIDI (the MPC version hears none). Their 16-bit outputs at 44.1 kHz must be identical, and the Mac engine's
// float output, given the same input and rounded the MPC's way, must equal its 16-bit output.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

extern "C" {
#include "engine.h"
}
#include "droplets_api.h"
#include "droplets_params.h"
#include "stmlib/utils/random.h"

extern "C" const mpc_engine_t* mpc_engine_ref(void);

using namespace droplets;

static uint32_t g_rand = 1;
static uint32_t Rand() { g_rand = g_rand * 1103515245u + 12345u; return g_rand >> 8; }
static float Uniform(float lo, float hi) { return lo + (hi - lo) * (Rand() % 100001) / 100000.0f; }

static void RandomParam(std::string* key, std::string* val) {
  char buf[64];
  const int pick = Rand() % 6;
  if (pick <= 1) {
    const KnobSpec& k = kKnobs[Rand() % K_LAST];
    *key = k.key;
    snprintf(buf, sizeof buf, "%g", Uniform(k.min, k.max));
    if (!strcmp(k.key, "size") && Rand() % 3 == 0) snprintf(buf, sizeof buf, "100");   // delay mode
  } else if (pick == 2) {
    static const char* const keys[] = { "seed_mode", "quality", "channels", "freeze", "seed" };
    static const int counts[] = { 2, kNumQualities, 2, 2, 2 };
    const int i = Rand() % 5;
    if (i >= 1 && i <= 2 && Rand() % 3) { *key = "seed"; snprintf(buf, sizeof buf, "1"); *val = buf; return; }
    *key = keys[i];
    snprintf(buf, sizeof buf, "%d", static_cast<int>(Rand() % counts[i]));
  } else {
    static const char* const fields[] = { "dest", "shape", "mode", "follow", "speed", "amount" };
    static const int counts[] = { DEST_LAST, SHAPE_LAST, MODE_LAST, 2, 0, 0 };
    const int f = Rand() % 6;
    snprintf(buf, sizeof buf, "lfo%d_%s", static_cast<int>(Rand() % kNumLfos) + 1, fields[f]);
    *key = buf;
    if (counts[f]) snprintf(buf, sizeof buf, "%d", static_cast<int>(Rand() % counts[f]));
    else snprintf(buf, sizeof buf, "%g", Uniform(0, 100));
  }
  *val = buf;
}

// The test input: a few seconds of changing tones, noise bursts and silence (16-bit, as the MPC gets it).
static int16_t Input(long n, int ch) {
  const double t = n / 44100.0;
  const int part = static_cast<int>(t * 2) % 4;
  double x = 0;
  if (part == 0) x = 0.5 * sin(2 * M_PI * (220 + 40 * ch) * t);
  else if (part == 1) x = 0.3 * sin(2 * M_PI * 330 * t) + 0.2 * sin(2 * M_PI * 1250 * t + ch);
  else if (part == 2) x = ((n * 2654435761u + ch * 97) % 2001) / 1000.0 - 1.0, x *= 0.25;
  return static_cast<int16_t>(lrint(x * 32767.0));
}

static std::vector<int16_t> Session(int seed, int which) {
  const mpc_engine_t* ref = mpc_engine_ref();
  stmlib::Random::Seed(0x21);
  g_rand = static_cast<uint32_t>(seed) * 7919u;
  void* e = which == 0 ? ref->create(NULL) : droplets_create(44100.0);
  std::vector<int16_t> out;
  if (!e) return out;
  auto set = [&](const char* k, const char* v) { if (which == 0) ref->set_param(e, k, v); else droplets_set(e, k, v); };
  double ppq = 0.0;
  const double bpm = 80.0 + Rand() % 100;
  long pos = 0;
  static char st[8192];
  for (int block = 0; block < 1500; ++block) {
    const int frames = 1 + Rand() % 128;
    if (Rand() % 4 == 0) {
      std::string k, v;
      RandomParam(&k, &v);
      set(k.c_str(), v.c_str());
    }
    if (block == 700) {
      if (which == 0) ref->get_param(e, "state", st, sizeof st); else droplets_get(e, "state", st, sizeof st);
      set("state", st);
    }
    const int playing = (block / 300) % 2;
    if (which == 0) ref->song_pos(e, playing ? ppq : -1.0, bpm, playing, frames);
    else droplets_song_pos(e, playing ? ppq : -1.0, bpm, playing);
    ppq += frames * bpm / 60.0 / 44100.0;

    int16_t in[256], o[256];
    for (int i = 0; i < frames; ++i) { in[2 * i] = Input(pos + i, 0); in[2 * i + 1] = Input(pos + i, 1); }
    pos += frames;
    if (which == 0) ref->process(e, in, o, frames);
    else if (which == 1) droplets_process_i16(e, in, o, frames);
    else {
      float il[128], ir[128], fl[128], fr[128];
      for (int i = 0; i < frames; ++i) { il[i] = in[2 * i] / 32768.0f; ir[i] = in[2 * i + 1] / 32768.0f; }
      droplets_process(e, il, ir, fl, fr, frames);
      for (int i = 0; i < frames; ++i) {
        const float x = fl[i] * 32768.0f, y = fr[i] * 32768.0f;
        o[2 * i] = static_cast<int16_t>(lrintf(x < -32768.0f ? -32768.0f : (x > 32767.0f ? 32767.0f : x)));
        o[2 * i + 1] = static_cast<int16_t>(lrintf(y < -32768.0f ? -32768.0f : (y > 32767.0f ? 32767.0f : y)));
      }
    }
    out.insert(out.end(), o, o + 2 * frames);
  }
  if (which == 0) ref->destroy(e); else droplets_destroy(e);
  return out;
}

int main() {
  long total = 0, nonzero = 0;
  for (int seed = 1; seed <= 16; ++seed) {
    const std::vector<int16_t> a = Session(seed, 0), b = Session(seed, 1), c = Session(seed, 2);
    if (a.empty() || a.size() != b.size() || a.size() != c.size()) { printf("FAIL: session %d did not run\n", seed); return 1; }
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i] != b[i]) { printf("FAIL seed %d sample %zu: MPC %d, Mac %d\n", seed, i, a[i], b[i]); return 1; }
      if (b[i] != c[i]) { printf("FAIL float path, seed %d sample %zu: %d vs %d\n", seed, i, b[i], c[i]); return 1; }
      nonzero += a[i] != 0;
    }
    total += static_cast<long>(a.size());
  }
  if (nonzero < total / 4) { printf("FAIL: mostly silent (%ld of %ld samples sound)\n", nonzero, total); return 1; }
  printf("compare_mpc: identical to the MPC engine over %ld samples (%ld non-zero), 16 random sessions\n", total, nonzero);
  return 0;
}
