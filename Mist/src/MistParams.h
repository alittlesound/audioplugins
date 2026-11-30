// Mist - the plug-in's parameters: their order (saved in projects: only ever add at the end), the engine key each
// drives, and how each is shown. Ranges, defaults, names and value texts are the MPC version's (engine/mist_params.h);
// the two MIDI channels and the LFO switches are the Mac version's.
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdio>
#include <cmath>
#include "mist_params.h"
#include "lfo.h"
#include "clouds/resources.h"
#include "stmlib/dsp/dsp.h"

namespace mistplug {

using namespace mist;

enum EParams {
  kFirstKnob = 0,                     // K_POSITION ... K_ROOT
  kMode = kFirstKnob + K_LAST,
  kQuality,
  kFreeze,
  kTrig,
  kMidiPitch,                         // 0 = any channel, 1..16
  kMidiTrig,                          // 0 = off, 1 = any channel, 2..17 = channels 1..16
  kLfoFirst,
  kDestOnFirst = kLfoFirst + kNumLfos * 6,
  kNumParams = kDestOnFirst + DEST_LAST - 1
};
inline int KnobParam(int k) { return kFirstKnob + k; }

enum ELfoField { kLfoDest = 0, kLfoShape, kLfoMode, kLfoFollow, kLfoSpeed, kLfoAmount, kLfoFields };
inline int LfoParam(int lfo, int field) { return kLfoFirst + lfo * kLfoFields + field; }
inline int DestOnParam(int dest) { return kDestOnFirst + dest - 1; }      // dest 1 .. DEST_LAST - 1
inline bool IsLfoDest(int idx) { return idx >= kLfoFirst && idx < kDestOnFirst && (idx - kLfoFirst) % kLfoFields == kLfoDest; }
inline bool IsKnob(int idx) { return idx >= kFirstKnob && idx < kMode; }

// Engine key for a parameter: "position", "mode", "midi_trig", "lfo12_speed" ...
inline void EngineKey(int idx, char* buf, int len) {
  static const char* const kFieldKeys[kLfoFields] = { "dest", "shape", "mode", "follow", "speed", "amount" };
  static const char* const kOther[] = { "mode", "quality", "freeze", "trig", "midi_pitch", "midi_trig" };
  if (IsKnob(idx)) snprintf(buf, len, "%s", kKnobs[idx - kFirstKnob].key);
  else if (idx < kLfoFirst) snprintf(buf, len, "%s", kOther[idx - kMode]);
  else snprintf(buf, len, "lfo%d_%s", (idx - kLfoFirst) / kLfoFields + 1, kFieldKeys[(idx - kLfoFirst) % kLfoFields]);
}

// A note name the MPC's way: 60 = "C3".
inline void NoteName(int note, char* buf, int len) {
  static const char* const kNotes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
  snprintf(buf, len, "%s%d", kNotes[note % 12], note / 12 - 2);
}

// The value text the MPC version shows (mist_engine.cc KnobDisplay). Pitch has the module's own curve, with flat
// spots on the musical intervals.
inline void KnobText(int k, double v, char* buf, int len) {
  const int r = (int)std::lround(v);
  if (k == K_PITCH) {
    const float x = std::fmin(std::fmax((float)v * 0.01f, 0.f), 0.9999f);
    const float st = stmlib::Interpolate(clouds::lut_quantized_pitch, x, 1024.0f);
    if (std::fabs(st) < 0.005f) snprintf(buf, len, "0 st"); else snprintf(buf, len, "%+.2f st", st);
    return;
  }
  if (k >= K_ATT_POSITION && k <= K_ATT_REVERB) { snprintf(buf, len, r ? "%+d %%" : "%d %%", r); return; }
  if (k == K_INPUT) {
    if (v <= -59.95) snprintf(buf, len, "Off");
    else snprintf(buf, len, std::fabs(v) < 0.05 ? "0.0 dB" : "%+.1f dB", v);
    return;
  }
  if (k == K_ROOT) { NoteName(r, buf, len); return; }
  snprintf(buf, len, "%d %%", r);
}

inline void SpeedText(double speed, int mode, bool follow, char* buf, int len) {
  const float x = (float)speed * 0.01f;
  if (mode == MODE_SYNC) snprintf(buf, len, "%s", kDivisions[DivisionIndex(x)].name);
  else if (mode == MODE_AUDIO && follow) {
    const float ratio = kRatios[RatioIndex(x)];
    snprintf(buf, len, ratio < 0.2f ? "x %.3f" : "x %.2f", ratio);
  } else if (mode == MODE_AUDIO) snprintf(buf, len, "%.0f Hz", AudioHz(x));
  else snprintf(buf, len, "%.2f Hz", FreeHz(x));
}

inline const char* SpeedCaption(int mode, bool follow) {
  return mode == MODE_SYNC ? "DIVISION" : (mode == MODE_AUDIO && follow ? "RATIO" : "SPEED");
}

}  // namespace mistplug
