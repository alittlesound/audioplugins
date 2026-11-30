// Droplets - the plug-in's parameters: their order (saved in projects: only ever add at the end), the engine key each
// drives, and how each is shown. Ranges, defaults, names and value texts are the MPC version's (engine/droplets_params.h,
// droplets_engine.cc); the two MIDI channels and the LFO switches are the Mac version's.
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdio>
#include <cmath>
#include "droplets_params.h"
#include "lfo.h"
#include "stmlib/dsp/dsp.h"
#include "stmlib/dsp/units.h"

namespace dropletsplug {

using namespace droplets;

enum EParams {
  kFirstKnob = 0,                     // K_DENSITY ... K_ROOT
  kSeedMode = kFirstKnob + K_LAST,
  kQuality,
  kChannels,
  kFreeze,
  kSeed,
  kMidiPitch,                         // 0 = any channel, 1..16
  kMidiSeed,                          // 0 = off, 1 = any channel, 2..17 = channels 1..16
  kLfoFirst,
  kDestOnFirst = kLfoFirst + kNumLfos * 6,
  kNumParams = kDestOnFirst + DEST_LAST - 1
};
inline int KnobParam(int k) { return kFirstKnob + k; }

enum ELfoField { kLfoDest = 0, kLfoShape, kLfoMode, kLfoFollow, kLfoSpeed, kLfoAmount, kLfoFields };
inline int LfoParam(int lfo, int field) { return kLfoFirst + lfo * kLfoFields + field; }
inline int DestOnParam(int dest) { return kDestOnFirst + dest - 1; }      // dest 1 .. DEST_LAST - 1
inline bool IsLfoDest(int idx) { return idx >= kLfoFirst && idx < kDestOnFirst && (idx - kLfoFirst) % kLfoFields == kLfoDest; }
inline bool IsKnob(int idx) { return idx >= kFirstKnob && idx < kSeedMode; }

// Engine key for a parameter: "density", "seed_mode", "midi_seed", "lfo12_speed" ...
inline void EngineKey(int idx, char* buf, int len) {
  static const char* const kFieldKeys[kLfoFields] = { "dest", "shape", "mode", "follow", "speed", "amount" };
  static const char* const kOther[] = { "seed_mode", "quality", "channels", "freeze", "seed", "midi_pitch", "midi_seed" };
  if (IsKnob(idx)) snprintf(buf, len, "%s", kKnobs[idx - kFirstKnob].key);
  else if (idx < kLfoFirst) snprintf(buf, len, "%s", kOther[idx - kSeedMode]);
  else snprintf(buf, len, "lfo%d_%s", (idx - kLfoFirst) / kLfoFields + 1, kFieldKeys[(idx - kLfoFirst) % kLfoFields]);
}

// A note name the MPC's way: 60 = "C3".
inline void NoteName(int note, char* buf, int len) {
  static const char* const kNotes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
  snprintf(buf, len, "%s%d", kNotes[note % 12], note / 12 - 2);
}

// ---- what the labels show, as the MPC version works it out (droplets_engine.cc UpdateViews, KnobDisplay) ----

// The longest delay at each quality, in samples at its rate, stereo (mono is twice this); and the rates.
constexpr int kMaxDelaySamples[kNumQualities] = { 192000, 256000, 512000, 384000 };
constexpr float kQualityRate[kNumQualities] = { 48000.0f, 32000.0f, 48000.0f, 24000.0f };
inline float BufferSeconds(int quality, bool mono) { return kMaxDelaySamples[quality] * (mono ? 2.f : 1.f) / kQualityRate[quality]; }

struct Views {
  bool delay = false;          // Size fully clockwise: delay mode
  int density = 0;             // 0 grain rate, 1 divider / chance, 2 base delay time, 3 clock ratio
  bool patched[DEST_LAST] = {};  // an LFO (or, for Seed, MIDI) reaches this input
  bool latched = true;
  bool frozen = false;         // the FREEZE button
  int quality = 0;
  bool mono = false;
  float held = -1.f;           // where delay mode's hysteresis holds Density (the engine's), -1: unknown
};

constexpr float kPotMax = 65535.0f / 65536.0f;
inline float Pot(float knob) { return knob * 0.01f * kPotMax; }

// The Pitch knob: semitones, with flat spots on the musical intervals.
inline float PitchLaw(float pot) {
  float detune = 2.0f * pot - 1.0f;
  const float sign = detune < 0.0f ? -1.0f : 1.0f;
  detune = detune * sign * 6.0f;
  MAKE_INTEGRAL_FRACTIONAL(detune);
  static const float intervals[8] = { 0.0f, 1.0f, 3.0f, 4.0f, 7.0f, 12.0f, 24.0f, 24.0f };
  if (detune_integral > 6) detune_integral = 6;
  detune_fractional = (detune_fractional - 0.33333333f) * 1.5f;
  if (detune_fractional < 0.0f) detune_fractional = 0.0f;
  return stmlib::Crossfade(intervals[detune_integral], intervals[detune_integral + 1], stmlib::SmoothStep(detune_fractional)) * sign;
}

inline void TimeText(char* buf, int len, const char* before, double seconds) {
  if (seconds < 0.01) snprintf(buf, len, "%s%.1f ms", before, seconds * 1000.0);
  else if (seconds < 0.9995) snprintf(buf, len, "%s%.0f ms", before, seconds * 1000.0);
  else snprintf(buf, len, "%s%.2f s", before, seconds);
}

inline void DensityText(const Views& v, float knob, char* buf, int len) {
  const float x = Pot(knob);
  float held = v.held < 0.f ? 0.f : v.held;
  if (x - held > 0.0025f) held = x - 0.0025f;            // the delay mode's hysteresis
  else if (x - held < -0.0025f) held = x + 0.0025f;
  if (v.density == 2) {
    float samples = kMaxDelaySamples[v.quality] * (v.mono ? 2.f : 1.f) * stmlib::SemitonesToRatio(-std::fabs(held - 0.5f) * 216.0f);
    if (samples < 68.0f) samples = 68.0f;
    TimeText(buf, len, "", samples / kQualityRate[v.quality]);
    return;
  }
  if (v.density == 3) {
    static const char* const kRatioNames[22] = {
      "1/16", "1/16", "1/8", "1/8", "1/4", "1/4", "1/2", "1/2", "1", "1",
      "1", "1", "1/2", "1/3", "1/4", "1/6", "1/8", "1/10", "1/12", "1/16", "1/16", "1/16" };
    const float r = held * 20.0f;
    int i = (int)r;
    float f = r - i;
    f = std::fmin(std::fmax((f - 0.5f) * (held < 0.5f ? 4.0f : 1.5f) + 0.5f, 0.0f), 1.0f);
    if (f >= 0.5f) ++i;
    snprintf(buf, len, "clock \xC3\x97 %s", kRatioNames[i > 21 ? 21 : i]);
    return;
  }
  if (v.density == 1) {
    if (x < 0.48f) {
      static const int kDivisionRatios[8] = { 1, 2, 3, 4, 6, 8, 12, 16 };
      const int i = (int)(x * 2.15f * 8.0f);
      snprintf(buf, len, "div %d", kDivisionRatios[i > 7 ? 7 : i]);
      return;
    }
    float c = (x - 0.52f) * 2.15f;
    if (c <= 0.0f) { snprintf(buf, len, "off"); return; }
    c = std::fmin(c * c, 1.0f);
    snprintf(buf, len, "chance %.0f %%", c * 100.0f);
    return;
  }
  if (x >= 0.48f && x <= 0.52f) { snprintf(buf, len, v.latched ? "off" : "taps"); return; }
  const bool random = x > 0.5f;
  const float hz = (random ? 0.5f : 1.0f) * 130.81278f * stmlib::SemitonesToRatio(-(random ? 1.0f - x : x) * 192.0f);
  snprintf(buf, len, hz < 1.0f ? "%s %.2f/s" : (hz < 10.0f ? "%s %.1f/s" : "%s %.0f/s"), random ? "random" : "steady", hz);
}

// The value text of a knob (the MPC version's, with \xC3\x97 for its "x").
inline void KnobText(int k, double value, const Views& v, char* buf, int len) {
  const float x = (float)value;
  const int r = (int)std::lround(value);
  if (k >= K_ATT_DENSITY && k <= K_ATT_REVERB) { snprintf(buf, len, r ? "%+d %%" : "%d %%", r); return; }
  switch (k) {
    case K_DENSITY: DensityText(v, x, buf, len); return;
    case K_TIME: {
      if (!v.delay) { snprintf(buf, len, "%d %% back", r); return; }
      if (v.frozen) { snprintf(buf, len, "slice %d %%", r); return; }
      const float m = std::fmin(std::fmax(Pot(x) * 1.005f * 15.0f + 1.0f, 1.0f), 16.0f);
      int i = (int)m;
      if (std::fmin(std::fmax(0.5f + 8.0f * (m - i - 0.5f), 0.0f), 1.0f) >= 0.5f) ++i;
      snprintf(buf, len, "\xC3\x97 %d", i > 16 ? 16 : i);
      return;
    }
    case K_PITCH: {
      const float st = PitchLaw(Pot(x));
      if (std::fabs(st) < 0.005f) snprintf(buf, len, "0 st"); else snprintf(buf, len, "%+.2f st", st);
      return;
    }
    case K_SIZE: {
      if (v.delay) { snprintf(buf, len, "delay"); return; }
      const float p = Pot(x);
      const bool reverse = p < 0.3333333f;
      float shortness = reverse ? p * 3.0f * (2.0f - p * 3.0f) : 1.0f - 1.5f * (p - 0.3333333f);
      shortness = std::fmin(1.025f * shortness, 1.0f);
      TimeText(buf, len, reverse ? "rev " : "", 4.0f * stmlib::SemitonesToRatio(shortness * -108.0f));
      return;
    }
    case K_INPUT:
    case K_OUTPUT:
      if (x <= -59.95f) snprintf(buf, len, "Off");
      else snprintf(buf, len, std::fabs(x) < 0.05f ? "0.0 dB" : "%+.1f dB", std::fabs(x) < 0.05f ? 0.0f : x);
      return;
    case K_ROOT: NoteName(r, buf, len); return;
    default: snprintf(buf, len, "%d %%", r);
  }
}

// The hint under each sound control's name, and the two lines under its attenuverter, as the views change.
inline const char* Hint(int k, const Views& v) {
  switch (k) {
    case K_TIME: return v.delay ? "multiple of the base time" : "newest \xE2\x80\xB9 \xE2\x80\xBA oldest audio";
    case K_DENSITY: {
      static const char* const h[4] = { "grain rate \xC2\xB7 off at noon", "divider \xE2\x80\xB9 \xE2\x80\xBA chance", "base delay time", "clock ratio" };
      return h[v.density];
    }
    case K_PITCH: return v.delay ? "pitch shifter" : "\xC2\xB1 2 octaves, notched";
    case K_SIZE: return v.delay ? "fully right: delay mode" : "reverse \xE2\x80\xB9 \xE2\x80\xBA forward \xC2\xB7 \xE2\x88\x9E";
    case K_SHAPE: return v.delay ? "echo volume shape" : "grain envelope";
    case K_DRYWET: return "input \xE2\x80\xB9 \xE2\x80\xBA effect";
    case K_FEEDBACK: return "output back into the buffer";
    default: return "amount and length";
  }
}

// The module's attenuverters (Time, Pitch, Size, Shape) change job: with nothing patched they add randomness (in delay
// mode, drift; Size's sets a filter there); with an LFO patched they set its depth. The others only set LFO depth.
inline void AttenLabel(int k, const Views& v, const char** first, const char** second) {
  const bool lfo = v.patched[DEST_DENSITY + k];
  if (k == K_TIME || k == K_PITCH || k == K_SIZE || k == K_SHAPE) {
    if (k == K_SIZE && v.delay) { *first = "FILTER"; *second = "\xE2\x88\x92 low-pass \xC2\xB7 high-pass +"; return; }
    if (lfo) { *first = "LFO"; *second = v.delay ? "\xE2\x88\x92 drift \xC2\xB7 depth +" : "\xE2\x88\x92 random \xC2\xB7 depth +"; return; }
    if (v.delay) { *first = "DRIFT"; *second = "\xE2\x88\x92 slow \xC2\xB7 fast +"; return; }
    *first = "RANDOM"; *second = "\xE2\x88\x92 mostly subtle \xC2\xB7 even +";
    return;
  }
  *first = "LFO DEPTH"; *second = "\xE2\x88\x92 inverted \xC2\xB7 normal +";
}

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

}  // namespace dropletsplug
