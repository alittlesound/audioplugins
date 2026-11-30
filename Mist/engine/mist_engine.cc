// Mist: a granular texture effect, built on the audio processor of an open-source Eurorack module by Emilie
// Gillet (MIT license, clouds/ and stmlib/). The DSP runs at its native 32 kHz in blocks of 32 samples; the host's
// audio is converted on the way in and out.
//
// MODIFIED for the Mac plug-in (2026-11-30), from the MPC version in alittlesound/akaiplugins: the host rate is
// chosen at creation (the MPC's was fixed at 44.1 kHz), Process() has a float twin with no 16-bit rounding, and
// MIDI notes are heard (the MPC gives insert effects none): notes on the Pitch channel set the note Pitch Follow
// follows (the Root knob until the first note), notes on the Trig channel fire TRIG. With no MIDI the sound is
// unchanged: tests/compare_mpc.cc checks that the two versions give identical 16-bit output at 44.1 kHz. This file adds what the hardware's panel, CV and
// gate inputs and patch cables did: knobs, attenuverters, twelve LFOs, and Freeze and Trigger buttons.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clouds/dsp/granular_processor.h"
#include "clouds/resources.h"
#include "stmlib/dsp/dsp.h"

extern "C" {
#include "engine.h"
}
#include "resample.h"

#include "lfo.h"
#include "mist_params.h"

namespace {

using namespace mist;

const int kBlock = 32;
const size_t kLargeMemory = 118784, kSmallMemory = 65536 - 128;
const float kDspRate = 32000.0f;
const float kHostRate = 44100.0f;
const float kBlockSeconds = kBlock / kDspRate;          // 1 ms
// Silence queued ahead of the output, so a whole host block is always ready (tests/behaviour_test.py checks
// that it never runs short). Part of the effect's delay.
const int kPrefill = 80;                                // 2.5 ms at 32 kHz
// The module's digital output is deliberately quiet (its crossfade starts at 0.707 and its converter stage
// halves that again); this is the gain its analog output makes up, chosen so that fully dry = input level.
const float kOutputGain = 2.8284271f;
const float kKnee = 0.8f;                               // untouched below this level, rounded off above
// The hardware's main loop calls Prepare() over and over between audio blocks; this many calls per block
// lets the time stretcher finish its search as it does there.
const int kPreparesPerBlock = 5;

// A tap on TRIG opens the gate for this long. The screen button only reports being pressed, so the length is
// fixed (and the release, when it comes, is ignored).
const int kTapBlocks = 150;                             // 150 ms
// How fast each knob is followed, per block: the module's own smoothing of its potentiometers.
const float kSmoothing[K_LAST] = {
  0.05f, 0.01f, 0.01f, 0.01f, 0.01f, 0.05f, 0.05f, 0.05f, 0.05f,
  0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f,
  0.05f, 1.0f
};

struct Mist {
  clouds::GranularProcessor processor;
  uint8_t* block_mem;       // the hardware's two sample memories, allocated on their own so that the memory
  uint8_t* block_ccm;       // checker in the tests sees any step outside them
  rs_t rs_in, rs_out;

  float knob[K_LAST];       // as set
  float smooth[K_LAST];     // as used
  int mode, quality;        // option indices
  int freeze;               // the button
  bool freeze_released;     // ... let go by the engine, not yet reported to the screen
  int trig_blocks;          // blocks left of the gate that a tap on TRIG opens
  bool trig_pending;        // ... whose rising edge has not reached the DSP yet
  Lfo lfo[kNumLfos];

  bool gate_was_high;       // the LFOs' Trigger gate in the previous block
  bool frozen;              // what the DSP was last told
  float gain;               // input gain at the end of the last block
  long underruns;

  float bpm;
  bool playing;
  double song_beats;        // position of the next block to render, < 0 when unknown

  // MIDI (Mac version)
  int midi_pitch;           // channel for the note Pitch Follow follows: 0 = any, 1..16
  int midi_trig;            // channel whose notes fire TRIG: 0 = off, 1 = any, 2..17 = channels 1..16
  int note;                 // the latest note on the Pitch channel, -1: none yet (the Root knob is used)
  long midi_trigs;          // notes that fired TRIG, for the tests
};

float Clamp(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

// Stands in for the headroom of the analog output: loud wet signals round off instead of clipping hard.
float OutputStage(int16_t sample) {
  const float y = sample / 32768.0f * kOutputGain;
  const float a = fabsf(y);
  if (a <= kKnee) return y;
  return copysignf(kKnee + (1.0f - kKnee) * tanhf((a - kKnee) / (1.0f - kKnee)), y);
}

float InputGain(float db) {
  return db <= -59.95f ? 0.0f : powf(10.0f, db / 20.0f);
}

// The Pitch knob has the module's own curve, with flat spots on the musical intervals.
float KnobSemitones(float knob01) {
  return stmlib::Interpolate(clouds::lut_quantized_pitch, Clamp(knob01, 0.0f, 0.9999f), 1024.0f);
}

void SnapKnobs(Mist* m) {
  for (int i = 0; i < K_LAST; ++i) m->smooth[i] = m->knob[i];
  m->gain = InputGain(m->knob[K_INPUT]);
}

// One block of the DSP: modulation, the processor, output.
void RunBlock(Mist* m, const float* in_l, const float* in_r) {
  for (int i = 0; i < K_LAST; ++i) {
    m->smooth[i] += kSmoothing[i] * (m->knob[i] - m->smooth[i]);
  }

  // Modulation. LFOs stack: every LFO aimed at a destination adds to it.
  const float root_hz = 440.0f * powf(2.0f, ((m->note >= 0 ? m->note : m->knob[K_ROOT]) - 69.0f) / 12.0f);
  float sum[DEST_LAST] = { 0.0f };
  for (int i = 0; i < kNumLfos; ++i) {
    Lfo& l = m->lfo[i];
    l.Step(kBlockSeconds, root_hz, m->bpm, m->playing ? m->song_beats : -1.0);
    sum[l.dest] += l.value * l.amount * 0.01f;
  }
  if (m->playing && m->song_beats >= 0.0) {
    m->song_beats += kBlockSeconds * m->bpm / 60.0f;
  }

  // Attenuverters, with the knob laws of the module family: fine control around the centre.
  float value[kNumSound];
  for (int k = 0; k < kNumSound; ++k) {
    const float a = m->smooth[K_ATT_POSITION + k] * 0.01f;
    const float mod = sum[DEST_POSITION + k];
    if (k == K_PITCH) {
      value[k] = Clamp(KnobSemitones(m->smooth[k] * 0.01f) + mod * a * fabsf(a * a * a) * 48.0f, -48.0f, 48.0f);
    } else {
      value[k] = Clamp(m->smooth[k] * 0.01f + mod * a * fabsf(a), 0.0f, 1.0f);
    }
  }

  // The two gate inputs: high while the LFOs aimed at them add up to more than zero.
  const bool freeze_gate = sum[DEST_FREEZE] > 0.0f;
  const bool trigger_gate = sum[DEST_TRIGGER] > 0.0f;

  clouds::Parameters* p = m->processor.mutable_parameters();
  // Table lookups in the DSP read one entry past an input of exactly 1.0, so stop just short of it.
  p->position = Clamp(value[K_POSITION], 0.0f, 0.9999f);
  p->size = Clamp(value[K_SIZE], 0.0f, 0.9999f);
  p->pitch = value[K_PITCH];
  p->density = Clamp(value[K_DENSITY], 0.0f, 0.9999f);
  p->texture = Clamp(value[K_TEXTURE], 0.0f, 0.9999f);
  p->dry_wet = Clamp(value[K_DRYWET] * 1.05f - 0.025f, 0.0f, 0.9999f);   // the module's dead zones at both ends
  p->stereo_spread = value[K_SPREAD];
  p->feedback = value[K_FEEDBACK];
  p->reverb = value[K_REVERB];
  m->frozen = m->freeze || freeze_gate;
  p->freeze = m->frozen;
  p->trigger = (trigger_gate && !m->gate_was_high) || m->trig_pending;
  p->gate = trigger_gate || m->trig_blocks > 0;
  m->gate_was_high = trigger_gate;
  m->trig_pending = false;
  if (m->trig_blocks > 0) --m->trig_blocks;

  clouds::ShortFrame input[kBlock], output[kBlock];
  const float target = InputGain(m->smooth[K_INPUT]);
  float g = m->gain;
  const float step = (target - g) / kBlock;
  for (int i = 0; i < kBlock; ++i) {
    g += step;
    input[i].l = static_cast<short>(lrintf(Clamp(in_l[i] * g * 32768.0f, -32768.0f, 32767.0f)));
    input[i].r = static_cast<short>(lrintf(Clamp(in_r[i] * g * 32768.0f, -32768.0f, 32767.0f)));
  }
  m->gain = target;

  m->processor.Prepare();
  m->processor.Process(input, output, kBlock);
  for (int i = 1; i < kPreparesPerBlock; ++i) m->processor.Prepare();

  float out_l[kBlock], out_r[kBlock];
  for (int i = 0; i < kBlock; ++i) {
    out_l[i] = OutputStage(output[i].l);
    out_r[i] = OutputStage(output[i].r);
  }
  rs_push(&m->rs_out, out_l, out_r, kBlock);
}

// The Mac plug-in's audio: float, any length, at the rate given to CreateAt(). Same blocks and converters as
// Process() below, without the 16-bit rounding of its input and output.
void ProcessFloat(void* instance, const float* in_l, const float* in_r, float* out_l, float* out_r, int frames) {
  Mist* m = static_cast<Mist*>(instance);
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    rs_push(&m->rs_in, in_l, in_r, n);
    while (rs_need(&m->rs_in, kBlock) == 0) {
      float bl[kBlock], br[kBlock];
      rs_pull(&m->rs_in, bl, br, kBlock);
      RunBlock(m, bl, br);
    }
    const int got = rs_pull(&m->rs_out, out_l, out_r, n);
    if (got < n) ++m->underruns;
    for (int i = got; i < n; ++i) out_l[i] = out_r[i] = 0.0f;
    in_l += n;
    in_r += n;
    out_l += n;
    out_r += n;
    frames -= n;
  }
}

void Process(void* instance, const int16_t* in_lr, int16_t* out_lr, int frames) {
  Mist* m = static_cast<Mist*>(instance);
  float l[128], r[128];
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    for (int i = 0; i < n; ++i) {
      l[i] = in_lr[2 * i] / 32768.0f;
      r[i] = in_lr[2 * i + 1] / 32768.0f;
    }
    rs_push(&m->rs_in, l, r, n);
    while (rs_need(&m->rs_in, kBlock) == 0) {
      float bl[kBlock], br[kBlock];
      rs_pull(&m->rs_in, bl, br, kBlock);
      RunBlock(m, bl, br);
    }
    const int got = rs_pull(&m->rs_out, l, r, n);
    if (got < n) ++m->underruns;
    for (int i = 0; i < n; ++i) {
      const float a = i < got ? Clamp(l[i] * 32768.0f, -32768.0f, 32767.0f) : 0.0f;
      const float b = i < got ? Clamp(r[i] * 32768.0f, -32768.0f, 32767.0f) : 0.0f;
      out_lr[2 * i] = static_cast<int16_t>(lrintf(a));
      out_lr[2 * i + 1] = static_cast<int16_t>(lrintf(b));
    }
    in_lr += 2 * n;
    out_lr += 2 * n;
    frames -= n;
  }
}

void Render(void*, int16_t* out_lr, int frames) {       // an effect is never asked to generate on its own
  memset(out_lr, 0, sizeof(int16_t) * 2 * frames);
}

void Destroy(void* instance) {
  Mist* m = static_cast<Mist*>(instance);
  free(m->block_mem);
  free(m->block_ccm);
  rs_free(&m->rs_in);
  rs_free(&m->rs_out);
  free(m);
}

void* CreateAt(double host_rate) {
  Mist* m = static_cast<Mist*>(calloc(1, sizeof(Mist)));   // the hardware starts with zeroed memory
  if (!m) return NULL;
  m->block_mem = static_cast<uint8_t*>(calloc(1, kLargeMemory));
  m->block_ccm = static_cast<uint8_t*>(calloc(1, kSmallMemory));
  if (!m->block_mem || !m->block_ccm
      || !rs_init(&m->rs_in, host_rate, kDspRate) || !rs_init(&m->rs_out, kDspRate, host_rate)) {
    Destroy(m);
    return NULL;
  }
  rs_push(&m->rs_out, NULL, NULL, kPrefill);
  m->processor.Init(m->block_mem, kLargeMemory, m->block_ccm, kSmallMemory);
  m->processor.set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);
  m->processor.set_quality(0);
  m->processor.Prepare();
  for (int i = 0; i < K_LAST; ++i) m->knob[i] = kKnobs[i].def;
  for (int i = 0; i < kNumLfos; ++i) m->lfo[i].Init(0x1234567u * (i + 1) + 99u);
  m->bpm = 120.0f;
  m->song_beats = -1.0;
  m->note = -1;
  SnapKnobs(m);
  return m;
}

void* Create(const char*) {
  return CreateAt(kHostRate);
}

// Mac version: notes on the Pitch channel set the note Pitch Follow follows; notes on the Trig channel fire TRIG
// (as a tap on the button). Note-offs change nothing: the latest note stays.
void Midi(void* instance, const uint8_t* msg, int len) {
  Mist* m = static_cast<Mist*>(instance);
  if (len < 3 || (msg[0] & 0xF0) != 0x90 || (msg[2] & 127) == 0) return;
  const int channel = (msg[0] & 0x0F) + 1;
  if (m->midi_pitch == 0 || m->midi_pitch == channel) m->note = msg[1] & 127;
  if (m->midi_trig == 1 || m->midi_trig == channel + 1) {
    m->trig_pending = true;
    m->trig_blocks = kTapBlocks;
    ++m->midi_trigs;
  }
}

// ---- parameters -----------------------------------------------------------

int OptionIndex(const char* value, int count) {
  const double v = atof(value);
  if (!(v > 0.0)) return 0;
  return v >= count - 1 ? count - 1 : static_cast<int>(lrint(v));
}

// "lfo12_speed" -> LFO 11 (0-based) and "speed"; false for other keys.
bool LfoKey(const char* key, int* index, const char** field) {
  if (strncmp(key, "lfo", 3)) return false;
  const char* p = key + 3;
  int n = 0, digits = 0;
  while (*p >= '0' && *p <= '9' && digits < 3) {
    n = n * 10 + (*p++ - '0');
    ++digits;
  }
  if (!digits || key[3] == '0' || n < 1 || n > kNumLfos || *p != '_') return false;
  *index = n - 1;
  *field = p + 1;
  return true;
}

// Changing the buffer's format empties it, and (as on the hardware) lets go of Freeze: otherwise the effect
// would sit there holding silence.
void ReleaseFreeze(Mist* m) {
  if (m->freeze) {
    m->freeze = 0;
    m->freeze_released = true;
  }
}

int FindKnob(const char* key) {
  for (int i = 0; i < K_LAST; ++i) {
    if (!strcmp(key, kKnobs[i].key)) return i;
  }
  return -1;
}

void SetOne(Mist* m, const char* key, const char* val) {
  const int k = FindKnob(key);
  if (k >= 0) {
    float v = static_cast<float>(atof(val));
    if (!(v == v)) return;
    v = Clamp(v, kKnobs[k].min, kKnobs[k].max);
    m->knob[k] = kKnobs[k].integer ? static_cast<float>(lrintf(v)) : v;
    return;
  }
  if (!strcmp(key, "mode")) {
    const int mode = OptionIndex(val, kNumModes);
    const int spectral = clouds::PLAYBACK_MODE_SPECTRAL;
    if ((mode == spectral) != (m->mode == spectral)) ReleaseFreeze(m);
    m->mode = mode;
    m->processor.set_playback_mode(static_cast<clouds::PlaybackMode>(m->mode));
    return;
  }
  if (!strcmp(key, "quality")) {
    const int quality = OptionIndex(val, kNumQualities);
    if (quality != m->quality) ReleaseFreeze(m);
    m->quality = quality;
    m->processor.set_quality(m->quality);
    return;
  }
  if (!strcmp(key, "freeze")) {
    m->freeze = OptionIndex(val, 2);
    return;
  }
  if (!strcmp(key, "midi_pitch")) {
    m->midi_pitch = OptionIndex(val, 17);
    return;
  }
  if (!strcmp(key, "midi_trig")) {
    m->midi_trig = OptionIndex(val, 18);
    return;
  }
  if (!strcmp(key, "trig")) {
    if (OptionIndex(val, 2)) {
      m->trig_pending = true;
      m->trig_blocks = kTapBlocks;
    }
    return;
  }
  int i;
  const char* f;
  if (!LfoKey(key, &i, &f)) return;
  Lfo& l = m->lfo[i];
  if (!strcmp(f, "dest")) l.dest = OptionIndex(val, DEST_LAST);
  else if (!strcmp(f, "shape")) l.shape = OptionIndex(val, SHAPE_LAST);
  else if (!strcmp(f, "mode")) l.mode = OptionIndex(val, MODE_LAST);
  else if (!strcmp(f, "follow")) l.follow = OptionIndex(val, 2);
  else if (!strcmp(f, "speed") || !strcmp(f, "amount")) {
    const float v = static_cast<float>(atof(val));
    if (!(v == v)) return;
    (f[0] == 's' ? l.speed : l.amount) = Clamp(v, 0.0f, 100.0f);
  }
}

void SaveState(const Mist* m, char* buf, int len) {
  // Freeze is not saved: the recording it holds is not part of a project.
  int n = snprintf(buf, len, "mist1;mode=%d;quality=%d;", m->mode, m->quality);
  for (int i = 0; i < K_LAST && n < len; ++i) {
    n += snprintf(buf + n, len - n, "%s=%.6g;", kKnobs[i].key, m->knob[i]);
  }
  for (int i = 0; i < kNumLfos && n < len; ++i) {
    const Lfo& l = m->lfo[i];
    n += snprintf(buf + n, len - n,
                  "lfo%d_dest=%d;lfo%d_shape=%d;lfo%d_mode=%d;lfo%d_follow=%d;lfo%d_speed=%.6g;lfo%d_amount=%.6g;",
                  i + 1, l.dest, i + 1, l.shape, i + 1, l.mode, i + 1, l.follow, i + 1, l.speed, i + 1, l.amount);
  }
}

void LoadState(Mist* m, const char* s) {
  if (strncmp(s, "mist1;", 6)) return;
  // Start from the defaults, so a chunk that lacks a key does not keep the previous value.
  float knob[K_LAST];
  for (int i = 0; i < K_LAST; ++i) knob[i] = kKnobs[i].def;
  memcpy(m->knob, knob, sizeof knob);
  for (int i = 0; i < kNumLfos; ++i) m->lfo[i].Init(m->lfo[i].random);
  int mode = 0, quality = 0;
  m->freeze = 0;
  s += 6;
  while (*s) {
    const char* end = strchr(s, ';');
    const size_t n = end ? static_cast<size_t>(end - s) : strlen(s);
    char item[64];
    if (n < sizeof item) {
      memcpy(item, s, n);
      item[n] = 0;
      char* eq = strchr(item, '=');
      if (eq) {
        *eq = 0;
        // Mode and quality are applied once, at the end: changing either empties the recording buffer.
        if (!strcmp(item, "mode")) mode = OptionIndex(eq + 1, kNumModes);
        else if (!strcmp(item, "quality")) quality = OptionIndex(eq + 1, kNumQualities);
        else if (strcmp(item, "trig") && strcmp(item, "freeze")) SetOne(m, item, eq + 1);
      }
    }
    if (!end) break;
    s = end + 1;
  }
  char v[8];
  snprintf(v, sizeof v, "%d", mode);
  SetOne(m, "mode", v);
  snprintf(v, sizeof v, "%d", quality);
  SetOne(m, "quality", v);
  m->freeze_released = false;   // the host re-reads everything after loading a state
  SnapKnobs(m);
}

void SetParam(void* instance, const char* key, const char* val) {
  Mist* m = static_cast<Mist*>(instance);
  if (!strcmp(key, "state")) LoadState(m, val);
  else SetOne(m, key, val);
}

int Text(char* buf, int len, const char* s) {
  return snprintf(buf, len, "%s", s);
}

int KnobDisplay(const Mist* m, int k, char* buf, int len) {
  const float v = m->knob[k];
  const int r = static_cast<int>(lrintf(v));
  if (k >= K_ATT_POSITION && k <= K_ATT_REVERB) return snprintf(buf, len, r ? "%+d %%" : "%d %%", r);
  switch (k) {
    case K_PITCH: {
      const float st = KnobSemitones(v * 0.01f);
      if (fabsf(st) < 0.005f) return Text(buf, len, "0 st");
      return snprintf(buf, len, "%+.2f st", st);
    }
    case K_INPUT:
      if (v <= -59.95f) return Text(buf, len, "Off");
      return snprintf(buf, len, fabsf(v) < 0.05f ? "0.0 dB" : "%+.1f dB", v);
    case K_ROOT: {
      static const char* const kNotes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
      return snprintf(buf, len, "%s%d", kNotes[r % 12], r / 12 - 2);
    }
    default:
      return snprintf(buf, len, "%d %%", r);
  }
}

int SpeedDisplay(const Lfo& l, char* buf, int len) {
  const float x = l.speed * 0.01f;
  if (l.mode == MODE_SYNC) return Text(buf, len, kDivisions[DivisionIndex(x)].name);
  if (l.mode == MODE_AUDIO) {
    const float ratio = kRatios[RatioIndex(x)];
    if (l.follow) return snprintf(buf, len, ratio < 0.2f ? "x %.3f" : "x %.2f", ratio);
    return snprintf(buf, len, "%.0f Hz", AudioHz(x));
  }
  return snprintf(buf, len, "%.2f Hz", FreeHz(x));
}

int GetParam(void* instance, const char* key, char* buf, int len) {
  const Mist* m = static_cast<const Mist*>(instance);
  if (len < 2) return 0;
  if (!strcmp(key, "state")) {
    SaveState(m, buf, len);
    return static_cast<int>(strlen(buf));
  }
  int k = FindKnob(key);
  if (k >= 0) return snprintf(buf, len, "%.6g", m->knob[k]);
  if (!strcmp(key, "mode")) return Text(buf, len, kModeNames[m->mode]);
  if (!strcmp(key, "quality")) return Text(buf, len, kQualityNames[m->quality]);
  if (!strcmp(key, "freeze")) return Text(buf, len, kOffOn[m->freeze]);
  if (!strcmp(key, "trig")) return Text(buf, len, kOffOn[m->trig_blocks > 0]);
  if (!strcmp(key, "underruns")) return snprintf(buf, len, "%ld", m->underruns);   // for the tests
  if (!strcmp(key, "frozen")) return Text(buf, len, kOffOn[m->frozen]);

  const char* suffix = strstr(key, "_display");
  if (suffix && !suffix[8]) {
    char base[48];
    const size_t n = static_cast<size_t>(suffix - key);
    if (n >= sizeof base) return 0;
    memcpy(base, key, n);
    base[n] = 0;
    k = FindKnob(base);
    if (k >= 0) return KnobDisplay(m, k, buf, len);
    int i;
    const char* f;
    if (!LfoKey(base, &i, &f)) return 0;
    if (!strcmp(f, "speed")) return SpeedDisplay(m->lfo[i], buf, len);
    if (!strcmp(f, "amount")) return snprintf(buf, len, "%d %%", static_cast<int>(lrintf(m->lfo[i].amount)));
    return 0;
  }

  int i;
  const char* f;
  if (!LfoKey(key, &i, &f)) return 0;
  const Lfo& l = m->lfo[i];
  if (!strcmp(f, "dest")) return Text(buf, len, kDestNames[l.dest]);
  if (!strcmp(f, "shape")) return Text(buf, len, kShapeNames[l.shape]);
  if (!strcmp(f, "mode")) return Text(buf, len, kLfoModeNames[l.mode]);
  if (!strcmp(f, "follow")) return Text(buf, len, kOffOn[l.follow]);
  if (!strcmp(f, "speed")) return snprintf(buf, len, "%.6g", l.speed);
  if (!strcmp(f, "amount")) return snprintf(buf, len, "%.6g", l.amount);
  if (!strcmp(f, "caption")) {
    return Text(buf, len, l.mode == MODE_SYNC ? "DIVISION"
                : (l.mode == MODE_AUDIO && l.follow ? "RATIO" : "SPEED"));
  }
  return 0;
}

void SongPos(void* instance, double ppq, double bpm, int playing, int) {
  Mist* m = static_cast<Mist*>(instance);
  if (bpm > 1.0 && bpm < 1000.0) m->bpm = static_cast<float>(bpm);
  m->playing = playing != 0;
  if (playing && ppq >= 0.0 && ppq < 1e12) {
    // The output already queued is heard first, so the next block is heard this far past ppq.
    const double ahead = (m->rs_out.len - m->rs_out.pos) / kDspRate;
    m->song_beats = ppq + ahead * m->bpm / 60.0;
  } else {
    m->song_beats = -1.0;
  }
}

const mpc_engine_t kEngine = { Create, Destroy, Midi, SetParam, GetParam, Render, Process, SongPos };

}  // namespace

extern "C" const mpc_engine_t* mpc_engine(void) {
  return &kEngine;
}

// The wrapper asks once per block which parameters the engine changed on its own.
extern "C" int mpc_engine_changed(void* instance, char* key, int len) {
  Mist* m = static_cast<Mist*>(instance);
  if (!m->freeze_released) return 0;
  m->freeze_released = false;
  snprintf(key, len, "freeze");
  return 1;
}

// ---- the Mac plug-in's entry points (mist_api.h) ---------------------------

#include "mist_api.h"

extern "C" {
void* mist_create(double host_rate) { return CreateAt(host_rate); }
void mist_destroy(void* h) { Destroy(h); }
void mist_midi(void* h, const uint8_t* msg, int len) { Midi(h, msg, len); }
void mist_set(void* h, const char* key, const char* val) { SetParam(h, key, val); }
int mist_get(void* h, const char* key, char* buf, int len) { return GetParam(h, key, buf, len); }
void mist_process(void* h, const float* il, const float* ir, float* ol, float* orr, int frames) { ProcessFloat(h, il, ir, ol, orr, frames); }
void mist_process_i16(void* h, const int16_t* in, int16_t* out, int frames) { Process(h, in, out, frames); }
void mist_song_pos(void* h, double ppq, double bpm, int playing) { SongPos(h, ppq, bpm, playing, 0); }
int mist_note(void* h) { return static_cast<Mist*>(h)->note; }
int mist_freeze(void* h) { return static_cast<Mist*>(h)->freeze; }
long mist_underruns(void* h) { return static_cast<Mist*>(h)->underruns; }
long mist_midi_trigs(void* h) { return static_cast<Mist*>(h)->midi_trigs; }
double mist_latency_seconds(void) { return kPrefill / kDspRate; }
}
