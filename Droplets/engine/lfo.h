// Droplets: one modulation LFO. Output is -1..+1. It is stepped once per engine block (4000 times a second, the
// rate at which the original module reads its control inputs), and once per sample when it drives the Seed gate
// (a gate input, which the module reads at the audio rate).
#ifndef DROPLETS_LFO_H_
#define DROPLETS_LFO_H_

#include <math.h>
#include <stdint.h>

#include "droplets_params.h"

namespace droplets {

inline float FreeHz(float speed01) {
  return kFreeMinHz * powf(kFreeMaxHz / kFreeMinHz, speed01);
}
inline float AudioHz(float speed01) {
  return kAudioMinHz * powf(kAudioMaxHz / kAudioMinHz, speed01);
}
inline int DivisionIndex(float speed01) {
  return static_cast<int>(speed01 * (kNumDivisions - 1) + 0.5f);
}
inline int RatioIndex(float speed01) {
  return static_cast<int>(speed01 * (kNumRatios - 1) + 0.5f);
}

struct Lfo {
  // Settings (set from the parameters).
  int dest, shape, mode, follow;
  float speed;    // 0..100
  float amount;   // 0..100

  // State.
  double phase;       // 0..1
  float held;         // sample and hold value
  uint32_t random;
  float value;

  void Init(uint32_t seed) {
    dest = DEST_NONE;
    shape = SHAPE_SINE;
    mode = MODE_FREE;
    follow = 0;
    speed = kDefaultLfoSpeed;
    amount = kDefaultLfoAmount;
    phase = 0.0;
    random = seed;
    held = NextRandom();
    value = 0.0f;
  }

  float NextRandom() {
    random = random * 1664525u + 1013904223u;
    return static_cast<float>(random >> 8) * (2.0f / 16777216.0f) - 1.0f;
  }

  // dt: seconds since the last call. note_hz: pitch of the Root note. bpm: tempo.
  // song_beats: the song position when the transport is running, else a negative number.
  void Step(float dt, float note_hz, float bpm, double song_beats) {
    const float x = speed * 0.01f;
    if (mode == MODE_SYNC && song_beats >= 0.0) {
      // Locked to the song position.
      const double cycles = song_beats / kDivisions[DivisionIndex(x)].beats;
      const double next = cycles - floor(cycles);
      if (next < phase - 0.5) held = NextRandom();
      phase = next;
      value = Shape01(static_cast<float>(phase));
      return;
    }
    value = Shape01(static_cast<float>(phase));
    float hz;
    if (mode == MODE_SYNC) {
      hz = bpm / 60.0f / kDivisions[DivisionIndex(x)].beats;
    } else if (mode == MODE_AUDIO) {
      hz = follow ? note_hz * kRatios[RatioIndex(x)] : AudioHz(x);
    } else {
      hz = FreeHz(x);
    }
    phase += static_cast<double>(hz) * dt;
    if (phase >= 1.0) {
      phase -= floor(phase);
      held = NextRandom();
    }
  }

  float Shape01(float p) const {
    switch (shape) {
      case SHAPE_TRIANGLE:
        return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
      case SHAPE_SQUARE:
        return p < 0.5f ? 1.0f : -1.0f;
      case SHAPE_SAW:
        return 2.0f * p - 1.0f;
      case SHAPE_SH:
        return held;
      default:
        return sinf(6.28318530718f * p);
    }
  }
};

}  // namespace droplets

#endif  // DROPLETS_LFO_H_
