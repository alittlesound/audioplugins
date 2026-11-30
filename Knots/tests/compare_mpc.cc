// Knots: checks that the Mac engine sounds exactly like the MPC version.
//
// The MPC engine (tests/reference/knots_engine_mpc.cc, unchanged from alittlesound/akaiplugins but for the name of
// its parameter header) and the Mac engine (engine/knots_engine.cc) play the same random sessions: parameter changes
// of every kind, notes, pedal, pitch bend, PLAY and HOLD, All Notes/Sound Off, a saved state loaded back, song
// positions, uneven block sizes. LFOs use only the MPC version's destinations (Decay is new). Their 16-bit outputs at
// 44.1 kHz must be identical, and the Mac engine's float output, rounded the MPC's way, must equal its 16-bit output.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

extern "C" {
#include "engine.h"
}
#include "knots_api.h"
#include "knots_params.h"
#include "stmlib/utils/random.h"

extern "C" const mpc_engine_t* mpc_engine_ref(void);

using namespace knots;

static uint32_t g_rand = 1;
static uint32_t Rand() { g_rand = g_rand * 1103515245u + 12345u; return g_rand >> 8; }
static float Uniform(float lo, float hi) { return lo + (hi - lo) * (Rand() % 100001) / 100000.0f; }

static void RandomParam(std::string* key, std::string* val) {
  char buf[64];
  const int pick = Rand() % 6;
  if (pick == 0 || pick == 1) {
    const KnobSpec& k = kKnobs[Rand() % K_LAST];
    *key = k.key;
    snprintf(buf, sizeof buf, "%g", Uniform(k.min, k.max));
  } else if (pick == 2) {
    const ChoiceSpec& c = kChoices[Rand() % C_LAST];
    *key = c.key;
    snprintf(buf, sizeof buf, "%d", static_cast<int>(Rand() % c.count));
  } else if (pick == 3 && Rand() % 3 == 0) {
    *key = Rand() % 2 ? "play" : "hold";
    snprintf(buf, sizeof buf, "%d", static_cast<int>(Rand() % 2));
  } else {
    static const char* const fields[] = { "dest", "shape", "mode", "follow", "speed", "amount" };
    static const int counts[] = { DEST_DECAY, SHAPE_LAST, MODE_LAST, 2, 0, 0 };   // the MPC's destinations
    const int f = Rand() % 6;
    snprintf(buf, sizeof buf, "lfo%d_%s", static_cast<int>(Rand() % kNumLfos) + 1, fields[f]);
    *key = buf;
    if (counts[f]) snprintf(buf, sizeof buf, "%d", static_cast<int>(Rand() % counts[f]));
    else snprintf(buf, sizeof buf, "%g", Uniform(0, 100));
  }
  *val = buf;
}

// One scripted session on one engine. which: 0 = MPC engine, 1 = Mac engine 16-bit, 2 = Mac engine float rounded
// the MPC's way. The braids/stmlib code keeps one random generator for the whole process, so each session starts it
// from the same value and runs on its own.
static std::vector<int16_t> Session(int seed, int which) {
  const mpc_engine_t* ref = mpc_engine_ref();
  stmlib::Random::Seed(0x21);
  g_rand = static_cast<uint32_t>(seed) * 7919u;
  void* e = which == 0 ? ref->create(NULL) : knots_create(44100.0);
  std::vector<int16_t> out;
  if (!e) return out;
  auto set = [&](const char* k, const char* v) { if (which == 0) ref->set_param(e, k, v); else knots_set(e, k, v); };
  auto midi = [&](const uint8_t* m) { if (which == 0) ref->midi(e, m, 3); else knots_midi(e, m, 3); };
  double ppq = 0.0;
  const double bpm = 80.0 + Rand() % 100;
  char st[8192];
  for (int block = 0; block < 2500; ++block) {
    const int frames = 1 + Rand() % 128;
    if (Rand() % 4 == 0) {
      std::string k, v;
      RandomParam(&k, &v);
      set(k.c_str(), v.c_str());
    }
    if (Rand() % 6 == 0) {
      uint8_t msg[3];
      const int kind = Rand() % 20;
      if (kind < 9) { msg[0] = 0x90; msg[1] = 30 + Rand() % 60; msg[2] = 1 + Rand() % 127; }
      else if (kind < 15) { msg[0] = 0x80; msg[1] = 30 + Rand() % 60; msg[2] = 0; }
      else if (kind < 17) { msg[0] = 0xE0; msg[1] = Rand() % 128; msg[2] = Rand() % 128; }
      else if (kind < 19) { msg[0] = 0xB0; msg[1] = 64; msg[2] = Rand() % 2 ? 127 : 0; }
      else { msg[0] = 0xB0; msg[1] = Rand() % 2 ? 123 : 120; msg[2] = 0; }
      midi(msg);
    }
    if (block == 1200) {
      if (which == 0) ref->get_param(e, "state", st, sizeof st); else knots_get(e, "state", st, sizeof st);
      set("state", st);
    }
    const int playing = (block / 400) % 2;
    if (which == 0) ref->song_pos(e, playing ? ppq : -1.0, bpm, playing, frames);
    else knots_song_pos(e, playing ? ppq : -1.0, bpm, playing);
    ppq += frames * bpm / 60.0 / 44100.0;

    int16_t o[256];
    if (which == 0) ref->render(e, o, frames);
    else if (which == 1) knots_render_i16(e, o, frames);
    else {
      float fl[128], fr[128];
      knots_render(e, fl, fr, frames);
      for (int i = 0; i < frames; ++i) {
        const float x = fl[i] * 32768.0f, y = fr[i] * 32768.0f;
        o[2 * i] = static_cast<int16_t>(lrintf(x < -32768.0f ? -32768.0f : (x > 32767.0f ? 32767.0f : x)));
        o[2 * i + 1] = static_cast<int16_t>(lrintf(y < -32768.0f ? -32768.0f : (y > 32767.0f ? 32767.0f : y)));
      }
    }
    out.insert(out.end(), o, o + 2 * frames);
  }
  if (which == 0) ref->destroy(e); else knots_destroy(e);
  return out;
}

int main() {
  long total = 0, nonzero = 0;
  for (int seed = 1; seed <= 24; ++seed) {
    const std::vector<int16_t> a = Session(seed, 0), b = Session(seed, 1), c = Session(seed, 2);
    if (a.empty() || a.size() != b.size() || a.size() != c.size()) { printf("FAIL: session %d did not run\n", seed); return 1; }
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i] != b[i]) { printf("FAIL seed %d sample %zu: MPC %d, Mac %d\n", seed, i, a[i], b[i]); return 1; }
      if (b[i] != c[i]) { printf("FAIL float path, seed %d sample %zu: %d vs %d\n", seed, i, b[i], c[i]); return 1; }
      nonzero += a[i] != 0;
    }
    total += static_cast<long>(a.size());
  }
  if (nonzero < total / 10) { printf("FAIL: mostly silent (%ld of %ld samples sound)\n", nonzero, total); return 1; }
  printf("compare_mpc: identical to the MPC engine over %ld samples (%ld non-zero), 24 random sessions\n", total, nonzero);
  return 0;
}
