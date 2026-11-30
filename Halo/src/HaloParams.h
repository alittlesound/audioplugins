// Halo - the plug-in's parameters: their order (saved in projects: only ever add at the end), the engine key
// each one drives, and how each is shown. Ranges, defaults and names are the MPC version's (engine/halo_params.h).
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdio>
#include <cmath>
#include "halo_params.h"
#include "lfo.h"

namespace haloplug {

using namespace halo;

enum EParams {
  kFrequency = 0, kStructure, kBrightness, kDamping, kPosition,
  kAttFrequency, kAttStructure, kAttBrightness, kAttDamping, kAttPosition,
  kFine, kVelocity, kStrike, kVolume,
  kModel, kVoices,
  kLfoFirst,
  kDestOnFirst = kLfoFirst + kNumLfos * 6,    // LFOs to each destination switched on (1) or off (0); added in 1.0.2
  kNumParams = kDestOnFirst + DEST_LAST - 1
};
static_assert(kVolume == K_VOLUME, "knob parameters follow the engine's knob order");

enum ELfoField { kLfoDest = 0, kLfoShape, kLfoMode, kLfoFollow, kLfoSpeed, kLfoAmount, kLfoFields };
inline int LfoParam(int lfo, int field) { return kLfoFirst + lfo * kLfoFields + field; }
inline int DestOnParam(int dest) { return kDestOnFirst + dest - 1; }      // dest 1 .. DEST_LAST - 1
inline bool IsLfoDest(int idx) { return idx >= kLfoFirst && idx < kDestOnFirst && (idx - kLfoFirst) % kLfoFields == kLfoDest; }

// Engine key for a parameter: "structure", "model", "lfo3_speed" ...
inline void EngineKey(int idx, char* buf, int len) {
  static const char* const kFieldKeys[kLfoFields] = { "dest", "shape", "mode", "follow", "speed", "amount" };
  if (idx < K_LAST) snprintf(buf, len, "%s", kKnobs[idx].key);
  else if (idx == kModel) snprintf(buf, len, "model");
  else if (idx == kVoices) snprintf(buf, len, "voices");
  else snprintf(buf, len, "lfo%d_%s", (idx - kLfoFirst) / kLfoFields + 1, kFieldKeys[(idx - kLfoFirst) % kLfoFields]);
}

// The value text the MPC version shows (halo_engine.cc KnobDisplay), for knob k at value v.
inline void KnobText(int k, double v, char* buf, int len) {
  const int r = (int)std::lround(v);
  switch (k) {
    case K_FREQUENCY: snprintf(buf, len, r ? "%+d st" : "%d st", r); break;
    case K_FINE: snprintf(buf, len, r ? "%+d ct" : "%d ct", r); break;
    case K_ATT_FREQUENCY: case K_ATT_STRUCTURE: case K_ATT_BRIGHTNESS: case K_ATT_DAMPING: case K_ATT_POSITION:
      snprintf(buf, len, r ? "%+d %%" : "%d %%", r); break;
    case K_VOLUME:
      if (v <= -59.95) snprintf(buf, len, "Off");
      else snprintf(buf, len, std::fabs(v) < 0.05 ? "0.0 dB" : "%+.1f dB", v);
      break;
    default: snprintf(buf, len, "%d %%", r);
  }
}

// LFO speed text for its mode (halo_engine.cc SpeedDisplay).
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

}  // namespace haloplug
