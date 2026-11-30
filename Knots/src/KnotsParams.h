// Knots - the plug-in's parameters: their order (saved in projects: only ever add at the end), the engine key each
// drives, and how each is shown. Ranges, defaults, names and value texts are the MPC version's (engine/knots_params.h).
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdio>
#include <cmath>
#include "knots_params.h"
#include "lfo.h"

namespace knotsplug {

using namespace knots;

enum EParams {
  kFirstKnob = 0,                       // K_TIMBRE ... K_ENV_COLOR
  kFirstChoice = kFirstKnob + K_LAST,   // C_MODEL ... C_FLATTEN
  kPlay = kFirstChoice + C_LAST,
  kHold,
  kLfoFirst,
  kDestOnFirst = kLfoFirst + kNumLfos * 6,    // LFOs to each destination switched on (1) or off (0); added in 1.0.2
  kNumParams = kDestOnFirst + DEST_LAST - 1
};
inline int KnobParam(int k) { return kFirstKnob + k; }
inline int ChoiceParam(int c) { return kFirstChoice + c; }

enum ELfoField { kLfoDest = 0, kLfoShape, kLfoMode, kLfoFollow, kLfoSpeed, kLfoAmount, kLfoFields };
inline int LfoParam(int lfo, int field) { return kLfoFirst + lfo * kLfoFields + field; }
inline int DestOnParam(int dest) { return kDestOnFirst + dest - 1; }      // dest 1 .. DEST_LAST - 1
inline bool IsLfoDest(int idx) { return idx >= kLfoFirst && idx < kDestOnFirst && (idx - kLfoFirst) % kLfoFields == kLfoDest; }

inline bool IsKnob(int idx) { return idx >= kFirstKnob && idx < kFirstChoice; }

// Engine key for a parameter: "timbre", "decay", "play", "lfo3_speed" ...
inline void EngineKey(int idx, char* buf, int len) {
  static const char* const kFieldKeys[kLfoFields] = { "dest", "shape", "mode", "follow", "speed", "amount" };
  if (IsKnob(idx)) snprintf(buf, len, "%s", kKnobs[idx - kFirstKnob].key);
  else if (idx < kPlay) snprintf(buf, len, "%s", kChoices[idx - kFirstChoice].key);
  else if (idx == kPlay) snprintf(buf, len, "play");
  else if (idx == kHold) snprintf(buf, len, "hold");
  else snprintf(buf, len, "lfo%d_%s", (idx - kLfoFirst) / kLfoFields + 1, kFieldKeys[(idx - kLfoFirst) % kLfoFields]);
}

// The value text the MPC version shows (knots_engine.cc KnobDisplay), for knob k at value v.
inline void KnobText(int k, double v, char* buf, int len) {
  const int r = (int)std::lround(v);
  switch (k) {
    case K_ATT_TIMBRE: case K_ATT_COLOR: case K_ATT_MODEL: case K_FM:
      snprintf(buf, len, r ? "%+d %%" : "%d %%", r); break;
    case K_COARSE: snprintf(buf, len, r ? "%+d st" : "%d st", r); break;
    case K_FINE:
      if (std::fabs(v) < 0.5) snprintf(buf, len, "0.00 st");
      else snprintf(buf, len, "%+.2f st", v * 0.01);
      break;
    case K_VOLUME:
      if (v <= -59.95) snprintf(buf, len, "Off");
      else if (std::fabs(v) < 0.05) snprintf(buf, len, "0.0 dB");
      else snprintf(buf, len, "%+.1f dB", v);
      break;
    case K_ENV_FM: case K_ENV_TIMBRE: case K_ENV_COLOR: snprintf(buf, len, "%d", r); break;
    default: snprintf(buf, len, "%d %%", r);
  }
}

// LFO speed text for its mode (knots_engine.cc SpeedDisplay).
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

}  // namespace knotsplug
