// Alloy - the plug-in's parameters: their order (saved in projects: only ever add at the end), the engine key each
// drives, and how each is shown. Ranges, defaults, names and value texts are the MPC version's (engine/alloy_params.h,
// alloy_engine.cc); the LFO switches are the Mac version's.
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdio>
#include <cmath>
#include "alloy_params.h"
#include "lfo.h"

namespace alloyplug {

using namespace alloy;

enum EParams {
  kFirstKnob = 0,                       // K_BOW_TIMBRE ... K_VOLUME
  kModel = kFirstKnob + K_LAST,
  kNewNote,
  kPlay,
  kHold,
  kLfoFirst,
  kDestOnFirst = kLfoFirst + kNumLfos * 6,    // LFOs to each destination switched on (1) or off (0)
  kNumParams = kDestOnFirst + DEST_LAST - 1
};
inline int KnobParam(int k) { return kFirstKnob + k; }

enum ELfoField { kLfoDest = 0, kLfoShape, kLfoMode, kLfoFollow, kLfoSpeed, kLfoAmount, kLfoFields };
inline int LfoParam(int lfo, int field) { return kLfoFirst + lfo * kLfoFields + field; }
inline int DestOnParam(int dest) { return kDestOnFirst + dest - 1; }      // dest 1 .. DEST_LAST - 1
inline bool IsLfoDest(int idx) { return idx >= kLfoFirst && idx < kDestOnFirst && (idx - kLfoFirst) % kLfoFields == kLfoDest; }
inline bool IsKnob(int idx) { return idx >= kFirstKnob && idx < kModel; }

// Engine key for a parameter: "flow", "model", "play", "lfo13_speed" ...
inline void EngineKey(int idx, char* buf, int len) {
  static const char* const kFieldKeys[kLfoFields] = { "dest", "shape", "mode", "follow", "speed", "amount" };
  static const char* const kOther[] = { "model", "newnote", "play", "hold" };
  if (IsKnob(idx)) snprintf(buf, len, "%s", kKnobs[idx - kFirstKnob].key);
  else if (idx < kLfoFirst) snprintf(buf, len, "%s", kOther[idx - kModel]);
  else snprintf(buf, len, "lfo%d_%s", (idx - kLfoFirst) / kLfoFields + 1, kFieldKeys[(idx - kLfoFirst) % kLfoFields]);
}

// The knob a destination's LFOs go through (its attenuverter; FM's own knob), -1 for Strength and Play.
inline int DepthKnob(int dest) {
  if (dest == DEST_FM) return K_FM;
  if (dest >= DEST_BOW_TIMBRE && dest <= DEST_SPACE) return K_ATT_BOW_TIMBRE + (dest - DEST_BOW_TIMBRE);
  return -1;
}
inline int DestOfKnob(int k) {     // the destination a sound knob is, or -1
  if (k >= K_BOW_TIMBRE && k <= K_SPACE) return DEST_BOW_TIMBRE + (k - K_BOW_TIMBRE);
  if (k == K_STRENGTH) return DEST_STRENGTH;
  return -1;
}

// The value text the MPC version shows (alloy_engine.cc KnobDisplay), for knob k at value v.
inline void KnobText(int k, double v, char* buf, int len) {
  const int r = (int)std::lround(v);
  if ((k >= K_ATT_BOW_TIMBRE && k <= K_ATT_SPACE) || k == K_FM) { snprintf(buf, len, r ? "%+d %%" : "%d %%", r); return; }
  switch (k) {
    case K_COARSE: snprintf(buf, len, r ? "%+d st" : "%d st", r); break;
    case K_FINE: {
      const double x = v * 0.01, st = 2.0 * x * std::fabs(x);
      if (std::fabs(st) < 0.005) snprintf(buf, len, "0.00 st"); else snprintf(buf, len, "%+.2f st", st);
      break;
    }
    case K_STRENGTH: {
      const double db = (v - 50.0) * 0.3;
      if (std::fabs(db) < 0.05) snprintf(buf, len, "0.0 dB"); else snprintf(buf, len, "%+.1f dB", db);
      break;
    }
    case K_VOLUME:
      if (v <= -59.95) snprintf(buf, len, "Off");
      else if (std::fabs(v) < 0.05) snprintf(buf, len, "0.0 dB");
      else snprintf(buf, len, "%+.1f dB", v);
      break;
    default: snprintf(buf, len, "%d %%", r);
  }
}

// What each control does, for the chosen model (Dark Voice gives most of them other jobs, as on the module).
inline const char* Hint(int k, int model) {
  const bool dark = model == kDarkVoice;
  switch (k) {
    case K_CONTOUR: return "pluck \xE2\x80\xBA sustain";
    case K_VELOCITY: return "key response";
    case K_STRENGTH: return "accent";
    case K_BOW: return dark ? "osc 2 detune" : "bowing";
    case K_BLOW: return dark ? "osc 1 level" : "breath noise";
    case K_STRIKE: return dark ? "osc 2 level" : "hit level";
    case K_FLOW: return dark ? "osc 1 ratio" : "air colour";
    case K_MALLET: return dark ? "osc 2 ratio" : "kind of hit";
    case K_BOW_TIMBRE: return dark ? "feedback" : "bow grain";
    case K_BLOW_TIMBRE: return dark ? "osc 1 FM" : "air pitch";
    case K_STRIKE_TIMBRE: return dark ? "osc 2 FM" : "hard \xC2\xB7 bright";
    case K_GEOMETRY: {
      static const char* const g[4] = { "plate \xE2\x80\xBA bell", "stiffness", "chord", "filter shape" };
      return g[model < 0 || model > 3 ? 0 : model];
    }
    case K_BRIGHTNESS: return dark ? "filter cutoff" : "wood \xE2\x80\xBA glass";
    case K_DAMPING: return dark ? "filter envelope" : "short \xE2\x80\xBA long ring";
    case K_POSITION: return dark ? "stereo motion" : "where it\xE2\x80\x99s hit";
    case K_SPACE: return "width \xE2\x80\xBA reverb";
    case K_COARSE: return "semitones";
    case K_FINE: return "\xC2\xB1 2 semitones";
    case K_FM: return "LFO pitch depth";
    case K_VOLUME: return "output";
    default: return "";
  }
}

// LFO speed text for its mode (alloy_engine.cc SpeedDisplay, with \xC3\x97 for its "x").
inline void SpeedText(double speed, int mode, bool follow, char* buf, int len) {
  const float x = (float)speed * 0.01f;
  if (mode == MODE_SYNC) snprintf(buf, len, "%s", kDivisions[DivisionIndex(x)].name);
  else if (mode == MODE_AUDIO && follow) {
    const float ratio = kRatios[RatioIndex(x)];
    snprintf(buf, len, ratio < 0.2f ? "\xC3\x97 %.3f" : "\xC3\x97 %.2f", ratio);
  } else if (mode == MODE_AUDIO) snprintf(buf, len, "%.0f Hz", AudioHz(x));
  else snprintf(buf, len, "%.2f Hz", FreeHz(x));
}

inline const char* SpeedCaption(int mode, bool follow) {
  return mode == MODE_SYNC ? "DIVISION" : (mode == MODE_AUDIO && follow ? "RATIO" : "SPEED");
}

}  // namespace alloyplug
