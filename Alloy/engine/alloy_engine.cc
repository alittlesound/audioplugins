// Alloy: a MIDI-played modal synthesis voice for MPC, built on the voice of an open-source Eurorack module by
// Emilie Gillet (MIT license, third_party/). The DSP runs at its native 32 kHz in blocks of 16 samples and is
// converted to the MPC's 44.1 kHz. This file adds what the hardware's panel, CV and gate inputs and patch
// cables did: knobs, attenuverters, sixteen LFOs, MIDI notes, and the Play button.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "elements/dsp/part.h"
#include "stmlib/dsp/dsp.h"

extern "C" {
#include "engine.h"
}
#include "resample.h"

#include "alloy_params.h"
#include "lfo.h"

namespace {

using namespace alloy;

const int kBlock = elements::kMaxBlockSize;            // 16
const float kDspRate = elements::kSampleRate;          // 32000
const float kHostRate = 44100.0f;
const float kBlockSeconds = kBlock / kDspRate;         // 0.5 ms
// The module low-passes every panel knob by this much per block before using it.
const float kPotSmoothing = 0.01f;
// ... and then, knob plus modulation, by this much (the module's own figures, in the order of the knobs).
const float kBindSmoothing[kNumSound] = { 1.0f, 0.05f, 1.0f, 0.05f, 1.0f, 0.05f, 1.0f, 1.0f, 0.01f, 0.01f };
// Highest value the module lets each of them reach.
const float kBindMax[kNumSound] = { 0.9995f, 0.9995f, 0.9995f, 0.9995f, 0.995f, 0.9995f, 0.9995f, 0.9995f,
                                    0.9995f, 2.0f };
const float kFmRange = 60.0f;                          // semitones, the module's limit
const float kBendRange = 2.0f;                         // semitones
// A tap on PLAY holds the gate this long (the screen button only reports being pressed).
const int kTapBlocks = 1200;                           // 600 ms
// A key released almost at once still gives a gate this long, so the exciters get going.
const int kMinGateBlocks = 10;                         // 5 ms
const int kMaxHeld = 32;
const int kPlayVelocity = 100;                         // the velocity that leaves Strength where its knob is
// The module's digital output is quiet and its analog output stage makes it up; this is that gain.
const float kOutputGain = 2.0f;
const float kKnee = 0.8f;                              // untouched below this level, rounded off above

struct Key {
  uint8_t note;
  bool released;      // let go while the sustain pedal was down
};

struct Alloy {
  elements::Part part;
  uint16_t reverb_buffer[32768];
  rs_t rs;

  float knob[K_LAST];       // as set
  float pot[K_LAST];        // as the module would read them
  float bound[kNumSound];   // knob plus modulation, smoothed
  int model, newnote;       // option indices
  int hold;                 // the HOLD button
  bool hold_released;       // ... let go by the engine, not yet reported to the screen
  Lfo lfo[kNumLfos];

  Key held[kMaxHeld];       // keys down (or held by the pedal), oldest first
  int num_held;
  bool pedal;
  int note;                 // the note the voice is tuned to
  int velocity;             // ... and how hard it was played
  float bend;               // semitones
  bool strike_pending;      // the gate has to rise
  int min_gate;             // blocks the gate must still stay high
  int tap_blocks;           // blocks left of a tap on PLAY
  bool lfo_gate_was_high;
  bool gate;                // what the voice was last told
  long strikes;             // rising edges so far (for the tests)
  long resets;              // recoveries from a broken voice (for the tests)

  float pitch;              // slewed note, as the module does it
  float modulation;         // smoothed FM
  float strength;
  float gain;               // output gain at the end of the last block
  bool active;              // false until the first gate: silent

  float bpm;
  bool playing;
  double song_beats;        // position of the next block to render, < 0 when unknown
};

float Clamp(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

float VolumeGain(float db) {
  return db <= -59.95f ? 0.0f : powf(10.0f, db / 20.0f);
}

// The Fine knob: two semitones each way, with the module's gentle curve around the centre.
float FineSemitones(float knob) {
  const float x = knob * 0.01f;
  return 2.0f * x * fabsf(x);
}

void ResetVoice(Alloy* m) {
  memset(static_cast<void*>(&m->part), 0, sizeof m->part);   // the hardware starts with zeroed memory
  memset(m->reverb_buffer, 0, sizeof m->reverb_buffer);
  m->part.Init(m->reverb_buffer);
  // Each module derives small differences from its serial number; these are the middle of their ranges.
  elements::Patch* p = m->part.mutable_patch();
  p->resonator_modulation_frequency = 0.8f / kDspRate;
  p->resonator_modulation_offset = 0.1f;
  p->reverb_diffusion = 0.625f;
  p->reverb_lp = 0.8f;
  p->exciter_signature = 0.5f;
  m->gate = false;
  m->active = false;
}

void ApplyModel(Alloy* m) {
  m->part.set_easter_egg(m->model == kDarkVoice);
  m->part.set_resonator_model(static_cast<elements::ResonatorModel>(m->model == kDarkVoice ? 0 : m->model));
}

void SnapKnobs(Alloy* m) {
  for (int i = 0; i < K_LAST; ++i) m->pot[i] = m->knob[i];
  for (int k = 0; k < kNumSound; ++k) m->bound[k] = m->knob[k] * 0.01f;
  m->gain = VolumeGain(m->knob[K_VOLUME]);
}

float PlayedPitch(const Alloy* m) {
  return m->note + m->knob[K_COARSE] + FineSemitones(m->pot[K_FINE]) + m->bend;
}

// The module's output converter and the analog stage after it.
float OutputStage(float x) {
  const float digital = Clamp(stmlib::SoftLimit(x * 0.5f), -1.0f, 1.0f);
  const float y = digital * kOutputGain;
  const float a = fabsf(y);
  if (a <= kKnee) return y;
  return copysignf(kKnee + (1.0f - kKnee) * tanhf((a - kKnee) / (1.0f - kKnee)), y);
}

// One block of the DSP: modulation, the gate, the voice, output. Returns false when there is nothing to hear.
bool RunBlock(Alloy* m) {
  for (int i = 0; i < K_LAST; ++i) {
    m->pot[i] += kPotSmoothing * (m->knob[i] - m->pot[i]);
  }

  // Modulation. LFOs stack: every LFO aimed at a destination adds to it.
  const float note_hz = 440.0f * powf(2.0f, (PlayedPitch(m) - 69.0f) / 12.0f);
  float sum[DEST_LAST] = { 0.0f };
  for (int i = 0; i < kNumLfos; ++i) {
    Lfo& l = m->lfo[i];
    l.Step(kBlockSeconds, note_hz, m->bpm, m->playing ? m->song_beats : -1.0);
    sum[l.dest] += l.value * l.amount * 0.01f;
  }
  if (m->playing && m->song_beats >= 0.0) {
    m->song_beats += kBlockSeconds * m->bpm / 60.0f;
  }

  // The gate: keys, PLAY, HOLD, or the LFOs aimed at Play adding up to more than zero.
  const bool lfo_gate = sum[DEST_PLAY] > 0.0f;
  if (lfo_gate && !m->lfo_gate_was_high) m->strike_pending = true;
  m->lfo_gate_was_high = lfo_gate;
  bool gate = m->num_held > 0 || m->tap_blocks > 0 || m->hold || lfo_gate || m->min_gate > 0;
  if (m->strike_pending) {
    if (m->gate) {
      gate = false;                 // drop it for one block, so that it can rise again
    } else {
      gate = true;
      m->strike_pending = false;
      m->min_gate = kMinGateBlocks;
    }
  }
  if (gate && !m->gate) ++m->strikes;
  m->gate = gate;
  if (gate && m->min_gate > 0) --m->min_gate;
  if (m->tap_blocks > 0) --m->tap_blocks;
  if (gate) m->active = true;

  // Knob plus attenuverter times modulation, with the knob laws of the module family.
  for (int k = 0; k < kNumSound; ++k) {
    const float a = m->pot[K_ATT_BOW_TIMBRE + k] * 0.01f;
    const float value = Clamp(m->pot[k] * 0.01f + sum[DEST_BOW_TIMBRE + k] * a * fabsf(a), 0.0f, kBindMax[k]);
    m->bound[k] += kBindSmoothing[k] * (value - m->bound[k]);
  }

  // Pitch: jumps for anything over a quarter tone, glides below that (the module's own rule).
  const float target = PlayedPitch(m);
  const float interval = target - m->pitch;
  if (interval < -0.4f || interval > 0.4f) m->pitch = target;
  else m->pitch += 0.1f * interval;
  const float a_fm = m->pot[K_FM] * 0.01f;
  const float fm = Clamp(sum[DEST_FM] * a_fm * fabsf(a_fm * a_fm * a_fm) * kFmRange, -kFmRange, kFmRange);
  m->modulation += 0.5f * (fm - m->modulation);

  const float velocity = (m->velocity - kPlayVelocity) / 127.0f * m->knob[K_VELOCITY] * 0.01f;
  m->strength = Clamp(m->pot[K_STRENGTH] * 0.01f + velocity + sum[DEST_STRENGTH] * 0.5f, 0.0f, 0.9999f);

  if (!m->active) return false;

  // Table lookups in the DSP read one entry past an input of exactly 1.0, so stop just short of it.
  elements::Patch* p = m->part.mutable_patch();
  p->exciter_envelope_shape = Clamp(m->pot[K_CONTOUR] * 0.01f, 0.0f, 0.9995f);
  p->exciter_bow_level = Clamp(m->pot[K_BOW] * 0.01f, 0.0f, 0.9995f);
  p->exciter_blow_level = Clamp(m->pot[K_BLOW] * 0.01f, 0.0f, 0.9995f);
  p->exciter_strike_level = Clamp(m->pot[K_STRIKE] * 0.01f, 0.0f, 0.9995f);
  p->exciter_bow_timbre = m->bound[K_BOW_TIMBRE];
  p->exciter_blow_meta = m->bound[K_FLOW];
  p->exciter_blow_timbre = m->bound[K_BLOW_TIMBRE];
  p->exciter_strike_meta = m->bound[K_MALLET];
  p->exciter_strike_timbre = m->bound[K_STRIKE_TIMBRE];
  p->resonator_geometry = m->bound[K_GEOMETRY];
  p->resonator_brightness = m->bound[K_BRIGHTNESS];
  p->resonator_damping = m->bound[K_DAMPING];
  p->resonator_position = m->bound[K_POSITION];
  p->space = m->bound[K_SPACE];

  elements::PerformanceState s;
  s.gate = gate;
  s.note = m->pitch;
  s.modulation = m->modulation;
  s.strength = m->strength;

  static const float silence[kBlock] = { 0.0f };       // nothing is patched into the two audio inputs
  float main[kBlock], aux[kBlock];
  m->part.Process(s, silence, silence, main, aux, kBlock);

  const float gain_target = VolumeGain(m->knob[K_VOLUME]);
  float g = m->gain;
  const float step = (gain_target - g) * 0.1f / kBlock;
  float left[kBlock], right[kBlock];
  bool finite = true;
  for (int i = 0; i < kBlock; ++i) {
    g += step;
    if (!(fabsf(main[i]) < 1.0e6f) || !(fabsf(aux[i]) < 1.0e6f)) finite = false;
    left[i] = OutputStage(aux[i]) * g;                 // as the module's two output jacks
    right[i] = OutputStage(main[i]) * g;
  }
  m->gain = g;
  if (!finite) {                                       // never seen in testing; recover rather than stay broken
    ResetVoice(m);
    ApplyModel(m);
    ++m->resets;
    return false;
  }
  rs_push(&m->rs, left, right, kBlock);
  return true;
}

// Mac: Render() for float output, without the 16-bit rounding.
void RenderFloat(void* instance, float* out_l, float* out_r, int frames) {
  Alloy* m = static_cast<Alloy*>(instance);
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    while (rs_need(&m->rs, n) > 0) {
      if (!RunBlock(m)) rs_push(&m->rs, NULL, NULL, kBlock);   // silent block
    }
    const int got = rs_pull(&m->rs, out_l, out_r, n);
    for (int i = got; i < n; ++i) out_l[i] = out_r[i] = 0.0f;
    out_l += n;
    out_r += n;
    frames -= n;
  }
}

void Render(void* instance, int16_t* out_lr, int frames) {
  Alloy* m = static_cast<Alloy*>(instance);
  float l[128], r[128];
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    while (rs_need(&m->rs, n) > 0) {
      if (!RunBlock(m)) rs_push(&m->rs, NULL, NULL, kBlock);   // silent block
    }
    const int got = rs_pull(&m->rs, l, r, n);
    for (int i = 0; i < n; ++i) {
      const float a = i < got ? Clamp(l[i] * 32768.0f, -32768.0f, 32767.0f) : 0.0f;
      const float b = i < got ? Clamp(r[i] * 32768.0f, -32768.0f, 32767.0f) : 0.0f;
      out_lr[2 * i] = static_cast<int16_t>(lrintf(a));
      out_lr[2 * i + 1] = static_cast<int16_t>(lrintf(b));
    }
    out_lr += 2 * n;
    frames -= n;
  }
}

void* CreateAt(double out_rate) {      // Mac: the host's rate is chosen here (the MPC's is always 44.1 kHz)
  Alloy* m = static_cast<Alloy*>(calloc(1, sizeof(Alloy)));
  if (!m) return NULL;
  if (!rs_init(&m->rs, kDspRate, out_rate)) {
    free(m);
    return NULL;
  }
  for (int i = 0; i < K_LAST; ++i) m->knob[i] = kKnobs[i].def;
  for (int i = 0; i < kNumLfos; ++i) m->lfo[i].Init(0x1234567u * (i + 1) + 99u);
  m->note = 60;
  m->velocity = kPlayVelocity;
  m->bpm = 120.0f;
  m->song_beats = -1.0;
  ResetVoice(m);
  ApplyModel(m);
  SnapKnobs(m);
  m->pitch = PlayedPitch(m);
  return m;
}

void* Create(const char*) {
  return CreateAt(kHostRate);
}

void Destroy(void* instance) {
  Alloy* m = static_cast<Alloy*>(instance);
  rs_free(&m->rs);
  free(m);
}

// ---- notes ----------------------------------------------------------------

void RemoveKey(Alloy* m, int index) {
  memmove(&m->held[index], &m->held[index + 1], (m->num_held - index - 1) * sizeof m->held[0]);
  --m->num_held;
}

// The voice follows the most recent key still held; with none held it stays where it was.
void FollowKeys(Alloy* m) {
  if (m->num_held) m->note = m->held[m->num_held - 1].note;
}

void NoteOn(Alloy* m, int note, int velocity) {
  const bool already_held = m->num_held > 0 || m->hold;
  for (int i = 0; i < m->num_held; ++i) {
    if (m->held[i].note == note) {
      RemoveKey(m, i);
      break;
    }
  }
  if (m->num_held == kMaxHeld) RemoveKey(m, 0);
  m->held[m->num_held].note = static_cast<uint8_t>(note);
  m->held[m->num_held].released = false;
  ++m->num_held;
  m->note = note;
  // A slurred note only moves the pitch; the excitation carries on.
  if (!(already_held && m->newnote == 1)) {
    m->velocity = velocity;
    m->strike_pending = true;
  }
}

void NoteOff(Alloy* m, int note) {
  for (int i = 0; i < m->num_held; ++i) {
    if (m->held[i].note == note) {
      if (m->pedal) m->held[i].released = true;
      else RemoveKey(m, i);
      break;
    }
  }
  FollowKeys(m);
}

void ReleasePedal(Alloy* m) {
  m->pedal = false;
  for (int i = m->num_held - 1; i >= 0; --i) {
    if (m->held[i].released) RemoveKey(m, i);
  }
  FollowKeys(m);
}

void Midi(void* instance, const uint8_t* msg, int len) {
  Alloy* m = static_cast<Alloy*>(instance);
  if (len < 3) return;
  const int status = msg[0] & 0xF0;
  const int a = msg[1] & 127, b = msg[2] & 127;
  if (status == 0x90 && b > 0) {
    NoteOn(m, a, b);
  } else if (status == 0x80 || status == 0x90) {
    NoteOff(m, a);
  } else if (status == 0xE0) {
    m->bend = (((b << 7) | a) - 8192) / 8192.0f * kBendRange;
  } else if (status == 0xB0) {
    if (a == 64) {                                     // sustain pedal
      if (b >= 64) m->pedal = true;
      else ReleasePedal(m);
    } else if (a == 123) {                             // All Notes Off
      m->num_held = 0;
      m->pedal = false;
    } else if (a == 120) {                             // All Sound Off
      m->num_held = 0;
      m->pedal = false;
      m->tap_blocks = m->min_gate = 0;
      m->strike_pending = false;
      if (m->hold) {
        m->hold = 0;
        m->hold_released = true;
      }
      ResetVoice(m);
      ApplyModel(m);
    }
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

int FindKnob(const char* key) {
  for (int i = 0; i < K_LAST; ++i) {
    if (!strcmp(key, kKnobs[i].key)) return i;
  }
  return -1;
}

void SetOne(Alloy* m, const char* key, const char* val) {
  const int k = FindKnob(key);
  if (k >= 0) {
    float v = static_cast<float>(atof(val));
    if (!(v == v)) return;
    v = Clamp(v, kKnobs[k].min, kKnobs[k].max);
    m->knob[k] = kKnobs[k].integer ? static_cast<float>(lrintf(v)) : v;
    return;
  }
  if (!strcmp(key, "model")) {
    m->model = OptionIndex(val, kNumModels);
    ApplyModel(m);
    return;
  }
  if (!strcmp(key, "newnote")) {
    m->newnote = OptionIndex(val, 2);
    return;
  }
  if (!strcmp(key, "play")) {
    if (OptionIndex(val, 2)) {                         // the release, when it comes, is ignored
      m->tap_blocks = kTapBlocks;
      m->velocity = kPlayVelocity;
      m->strike_pending = true;
    }
    return;
  }
  if (!strcmp(key, "hold")) {
    const int hold = OptionIndex(val, 2);
    if (hold && !m->hold && !m->num_held) {
      m->velocity = kPlayVelocity;
      m->strike_pending = true;
    }
    if (!hold && m->hold) m->tap_blocks = 0;
    m->hold = hold;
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

void SaveState(const Alloy* m, char* buf, int len) {
  // PLAY and HOLD are not saved: a project should open silent.
  int n = snprintf(buf, len, "alloy1;model=%d;newnote=%d;", m->model, m->newnote);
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

void LoadState(Alloy* m, const char* s) {
  if (strncmp(s, "alloy1;", 7)) return;
  // Start from the defaults, so a chunk that lacks a key does not keep the previous value.
  for (int i = 0; i < K_LAST; ++i) m->knob[i] = kKnobs[i].def;
  for (int i = 0; i < kNumLfos; ++i) m->lfo[i].Init(m->lfo[i].random);
  m->newnote = 0;
  m->hold = 0;
  m->tap_blocks = 0;
  SetOne(m, "model", "0");
  s += 7;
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
        if (strcmp(item, "play") && strcmp(item, "hold")) SetOne(m, item, eq + 1);
      }
    }
    if (!end) break;
    s = end + 1;
  }
  m->hold_released = false;     // the host re-reads everything after loading a state
  SnapKnobs(m);
}

void SetParam(void* instance, const char* key, const char* val) {
  Alloy* m = static_cast<Alloy*>(instance);
  if (!strcmp(key, "state")) LoadState(m, val);
  else SetOne(m, key, val);
}

int Text(char* buf, int len, const char* s) {
  return snprintf(buf, len, "%s", s);
}

int Decibels(float db, char* buf, int len) {
  if (fabsf(db) < 0.05f) return Text(buf, len, "0.0 dB");
  return snprintf(buf, len, "%+.1f dB", db);
}

int KnobDisplay(const Alloy* m, int k, char* buf, int len) {
  const float v = m->knob[k];
  const int r = static_cast<int>(lrintf(v));
  if ((k >= K_ATT_BOW_TIMBRE && k <= K_ATT_SPACE) || k == K_FM) {
    return snprintf(buf, len, r ? "%+d %%" : "%d %%", r);
  }
  switch (k) {
    case K_COARSE:
      return snprintf(buf, len, r ? "%+d st" : "%d st", r);
    case K_FINE: {
      const float st = FineSemitones(v);
      if (fabsf(st) < 0.005f) return Text(buf, len, "0.00 st");
      return snprintf(buf, len, "%+.2f st", st);
    }
    case K_STRENGTH:
      return Decibels((v - 50.0f) * 0.3f, buf, len);
    case K_VOLUME:
      if (v <= -59.95f) return Text(buf, len, "Off");
      return Decibels(v, buf, len);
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
  const Alloy* m = static_cast<const Alloy*>(instance);
  if (len < 2) return 0;
  if (!strcmp(key, "state")) {
    SaveState(m, buf, len);
    return static_cast<int>(strlen(buf));
  }
  int k = FindKnob(key);
  if (k >= 0) return snprintf(buf, len, "%.6g", m->knob[k]);
  if (!strcmp(key, "model")) return Text(buf, len, kModelNames[m->model]);
  if (!strcmp(key, "newnote")) return Text(buf, len, kNewNoteNames[m->newnote]);
  if (!strcmp(key, "play")) return Text(buf, len, kOffOn[m->tap_blocks > 0]);
  if (!strcmp(key, "hold")) return Text(buf, len, kOffOn[m->hold]);
  // What the voice is being told, for the tests.
  if (!strcmp(key, "now_gate")) return snprintf(buf, len, "%d", m->gate ? 1 : 0);
  if (!strcmp(key, "now_strikes")) return snprintf(buf, len, "%ld", m->strikes);
  if (!strcmp(key, "now_pitch")) return snprintf(buf, len, "%.6g", m->pitch + m->modulation);
  if (!strcmp(key, "now_resets")) return snprintf(buf, len, "%ld", m->resets);
  if (!strcmp(key, "now_strength")) return snprintf(buf, len, "%.6g", m->strength);
  if (!strncmp(key, "now_", 4)) {
    k = FindKnob(key + 4);
    if (k >= 0 && k < kNumSound) return snprintf(buf, len, "%.6g", m->bound[k]);
    return 0;
  }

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
  Alloy* m = static_cast<Alloy*>(instance);
  if (bpm > 1.0 && bpm < 1000.0) m->bpm = static_cast<float>(bpm);
  m->playing = playing != 0;
  if (playing && ppq >= 0.0 && ppq < 1e12) {
    // The blocks already rendered but not yet heard put the next block this far past ppq.
    const double ahead = (m->rs.len - m->rs.pos) / kDspRate;
    m->song_beats = ppq + ahead * m->bpm / 60.0;
  } else {
    m->song_beats = -1.0;
  }
}

const mpc_engine_t kEngine = { Create, Destroy, Midi, SetParam, GetParam, Render, NULL, SongPos };

}  // namespace

extern "C" const mpc_engine_t* mpc_engine(void) {
  return &kEngine;
}

// The wrapper asks once per block which parameters the engine changed on its own.
extern "C" int mpc_engine_changed(void* instance, char* key, int len) {
  Alloy* m = static_cast<Alloy*>(instance);
  if (!m->hold_released) return 0;
  m->hold_released = false;
  snprintf(key, len, "hold");
  return 1;
}


// ---- Mac: the plug-in's entry points -------------------------------------------

#include "alloy_api.h"

extern "C" {
void* alloy_create(double out_rate) { return CreateAt(out_rate); }
void alloy_destroy(void* h) { Destroy(h); }
void alloy_midi(void* h, const uint8_t* msg, int len) { Midi(h, msg, len); }
void alloy_set(void* h, const char* key, const char* val) { SetParam(h, key, val); }
int alloy_get(void* h, const char* key, char* buf, int len) { return GetParam(h, key, buf, len); }
void alloy_render(void* h, float* l, float* r, int frames) { RenderFloat(h, l, r, frames); }
void alloy_render_i16(void* h, int16_t* lr, int frames) { Render(h, lr, frames); }
void alloy_song_pos(void* h, double ppq, double bpm, int playing) { SongPos(h, ppq, bpm, playing, 0); }
int alloy_hold(void* h) { return static_cast<Alloy*>(h)->hold; }
long alloy_strikes(void* h) { return static_cast<Alloy*>(h)->strikes; }
long alloy_resets(void* h) { return static_cast<Alloy*>(h)->resets; }
}
