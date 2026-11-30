// Knots: a MIDI-played digital oscillator voice, built on the macro-oscillator of an open-source Eurorack
// module by Emilie Gillet (MIT license, braids/ and stmlib/). The sound code runs as on the module, at
// 96 kHz in blocks of 24 samples, and is converted to the output rate.
//
// MODIFIED for the Mac plug-in (2026-11-30), from the MPC version in alittlesound/akaiplugins: the output rate is
// chosen at creation (the MPC's was fixed at 44.1 kHz), Render() has a float twin with no 16-bit rounding, and
// LFOs have one more destination, Decay. With no LFO on Decay the sound is unchanged: tests/compare_mpc.cc checks
// that the two versions give identical 16-bit output at 44.1 kHz. This file rebuilds the module's
// main loop around it (envelope, pitch, trigger, bit and rate reduction) once per voice, and adds what the
// hardware's panel, CV and trigger inputs and patch cables did: knobs, attenuverters, eight LFOs, MIDI notes
// and the Play button.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "braids/envelope.h"
#include "braids/macro_oscillator.h"
#include "braids/quantizer.h"
#include "braids/quantizer_scales.h"
#include "braids/resources.h"
#include "braids/signature_waveshaper.h"
#include "braids/vco_jitter_source.h"
#include "stmlib/utils/dsp.h"

extern "C" {
#include "engine.h"
}
#include "resample.h"

#include "knots_params.h"
#include "lfo.h"

namespace {

using namespace knots;

const int kBlock = 24;                                 // the module's block
const float kDspRate = 96000.0f;                       // ... and its sample rate
const float kHostRate = 44100.0f;
const float kBlockSeconds = kBlock / kDspRate;         // 0.25 ms
const int kBlocksPerSecond = 4000;

const float kBendRange = 2.0f;                         // semitones
const int kFmRange = 3840;                             // pitch units: the module's FM input, +/- 30 semitones
const int kMetaRange = 2048;                           // converter codes: the same input in META mode
const int kTapBlocks = 2400;                           // a tap on PLAY holds the gate for 600 ms
const int kMinGateBlocks = 20;                         // a very short note still gives 5 ms
const float kGateUp = 0.25f, kGateDown = 1.0f / 32;    // Key gate level: 1 ms to open, 8 ms to close
const float kSmoothing = 0.05f;                        // knobs, per block (about 5 ms)
const int kQuietSpan = 24;                             // a ringing voice is over when it swings less than this
const int kQuietBlocks = 200;                          // ... for 50 ms
const int kMaxRingBlocks = 30 * kBlocksPerSecond;
const int kShownBlocks = 400;                          // the screen follows a swept model at most 10 times a second
// Output level of each voice, by the number of voices: with more of them each is quieter, to leave room.
const float kVoiceGain[kMaxVoices] = { 0.5f, 0.4f, 0.33f, 0.28f };
const float kKnee = 0.8f;                              // untouched below this level, rounded off above
const float kDcPole = 1.0f - 6.2831853f * 5.0f / 96000.0f;
const uint32_t kSignature = 0x2b7e1516u;               // stands in for a module's serial number
const int kMaxHeld = 32;
const int kPlayVelocity = 100;

const uint16_t kBitMasks[] = { 0xc000, 0xe000, 0xf000, 0xf800, 0xff00, 0xfff0, 0xffff };
const int kDecimation[] = { 24, 12, 6, 4, 3, 2, 1 };

struct Voice {
  braids::MacroOscillator osc;
  braids::Envelope envelope;
  braids::Quantizer quantizer;
  braids::VcoJitterSource jitter;
  int scale;                // what the quantizer is set up for

  int note, velocity;
  bool key_down;            // a key holds it
  bool sustained;           // ... or did, and the pedal still does
  bool latched;             // HOLD keeps it open
  bool lfo_gate;            // an LFO on Trigger keeps it open
  long on_stamp, off_stamp; // order of note starts and releases, for choosing a voice
  int tap_blocks;           // blocks left of a tap on PLAY
  int min_gate;
  int strike_in;            // blocks until the trigger takes effect, -1: none
  bool sync_pending;        // the trigger input pulses (hard sync)
  bool ringing;             // struck, and not yet quiet
  int quiet_blocks, ring_blocks;
  int32_t previous_pitch;
  bool pitch_valid;
  float level;              // the Key gate ramp
  float enable;             // 0 when the voice count has shut this voice off
  float vel_gain;
  uint16_t gain_lp;
  float dc;                 // the constant part of the output, which the module's output capacitor takes away
  bool active;              // false: silent, not computed
};

struct Key {
  uint8_t note;
  bool released;            // let go while the pedal was down
};

struct Knots {
  Voice voice[kMaxVoices];
  braids::SignatureWaveshaper shaper;
  rs_t rs;

  float knob[K_LAST];       // as set
  float smooth[K_LAST];     // as used
  int choice[C_LAST];
  int hold;                 // the HOLD button
  bool hold_released;       // ... let go by the engine, not yet reported to the screen
  Lfo lfo[kNumLfos];

  Key held[kMaxHeld];       // one voice: keys down, oldest first
  int num_held;
  bool pedal;
  float bend;               // semitones
  long stamp;
  int last;                 // the voice most recently played
  bool lfo_was_high;

  int shown;                // the model that is sounding (selected, or swept by LFOs)
  int reported;             // ... as the screen last heard
  int report_wait;
  int meta_code;            // the swept model's input, with the module's two-code hysteresis

  int decay_mod;            // this block's envelope decay from LFOs (table entry 0..127), -1: none on Decay
  float gain;               // output gain at the end of the last block
  float mod_timbre, mod_color;   // the last block's modulation, for the tests
  int out_pitch, out_timbre, out_color;
  long strikes;

  float bpm;
  bool playing;
  double song_beats;        // position of the next block to render, < 0 when unknown
};

float Clamp(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}
int ClampInt(int x, int lo, int hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

float VolumeGain(float db) {
  return db <= -59.95f ? 0.0f : powf(10.0f, db / 20.0f);
}

// ---- voices ---------------------------------------------------------------

void InitVoice(Voice* v, int index) {
  memset(static_cast<void*>(v), 0, sizeof *v);        // the module starts with zeroed memory
  v->osc.Init();
  v->envelope.Init();
  v->envelope.Trigger(braids::ENV_SEGMENT_DEAD);
  v->quantizer.Init();
  v->jitter.Init();
  v->scale = -1;
  v->note = 60;
  v->velocity = kPlayVelocity;
  v->strike_in = -1;
  v->enable = index == 0 ? 1.0f : 0.0f;
  v->vel_gain = 1.0f;
}

int NumVoices(const Knots* m) {
  return m->choice[C_VOICES] + 1;
}

bool KeyGated(const Voice& v) {
  return v.key_down || v.sustained || v.latched || v.tap_blocks > 0;
}

// Pulses the voice's trigger input; the strike follows after the Delay setting, as on the module.
void Trigger(Knots* m, Voice* v) {
  const int setting = m->choice[C_TRIG_DELAY];
  // The module counts 2^setting rounds of its input converter, 12 samples each (0.25 ms to 8 ms, whatever its
  // menu calls them).
  v->strike_in = ((setting ? (1 << setting) : 0) * 12 + kBlock / 2) / kBlock;
  v->sync_pending = true;
  v->active = true;
}

void StartNote(Knots* m, Voice* v, int note, int velocity) {
  v->note = note;
  v->velocity = velocity;
  if (!v->active) v->vel_gain = 1.0f - m->knob[K_VELOCITY] * 0.01f * (1.0f - velocity / 127.0f);
  v->on_stamp = ++m->stamp;
  v->pitch_valid = false;                              // the note change itself is not an Auto trigger
  Trigger(m, v);
}

// ---- one block ------------------------------------------------------------

// The model every voice plays this block: the chosen one, moved by the LFOs on "Model" as the module's META
// mode moves it with the FM input.
int SweptModel(Knots* m, float sum) {
  const int chosen = m->choice[C_MODEL];
  if (chosen == kSecretModel) return chosen;
  const float amount = Clamp(sum * m->smooth[K_ATT_MODEL] * 0.01f, -1.0f, 1.0f);
  int code = static_cast<int>(lrintf(amount * kMetaRange));
  if (code > m->meta_code + 2 || code < m->meta_code - 2 || code == 0) m->meta_code = code;
  const int offset = (kLastSwept + 1) * m->meta_code / kMetaRange;
  return ClampInt(chosen + offset, 0, kLastSwept);
}

// One voice for one block: out gets what the module would send to its converter (this much is the module's
// RenderBlock()), which is then added to the mix.
void RunVoice(Knots* m, Voice* v, int index, int shape, int fm, float timbre, float color, int16_t* out,
              float* mix) {
  const bool enabled = index < NumVoices(m);
  const bool envelope_level = m->choice[C_LEVEL] == LEVEL_ENVELOPE;
  const int attack = m->choice[C_ATTACK], decay = m->choice[C_DECAY];

  v->envelope.Update(attack * 8, m->decay_mod >= 0 ? m->decay_mod : decay * 8);
  const uint32_t ad = v->envelope.Render();

  v->osc.set_shape(static_cast<braids::MacroOscillatorShape>(shape));

  const int env_timbre = static_cast<int>(m->knob[K_ENV_TIMBRE]);
  const int env_color = static_cast<int>(m->knob[K_ENV_COLOR]);
  const int env_fm = static_cast<int>(m->knob[K_ENV_FM]);
  const int p1 = ClampInt(static_cast<int>(timbre) + static_cast<int>(ad * env_timbre >> 5), 0, 32767);
  const int p2 = ClampInt(static_cast<int>(color) + static_cast<int>(ad * env_color >> 5), 0, 32767);
  v->osc.set_parameters(p1, p2);

  // Pitch: note and knobs, the quantizer, then FM.
  const int range = m->choice[C_RANGE];
  int32_t base = (v->note + static_cast<int>(m->knob[K_COARSE])) * 128;
  if (range == RANGE_440) base = 69 * 128;
  base = ClampInt(base, -48 * 128, 176 * 128);
  if (v->scale != m->choice[C_SCALE]) {
    v->scale = m->choice[C_SCALE];
    v->quantizer.Configure(braids::scales[v->scale]);
  }
  int32_t pitch = v->quantizer.Process(base, (60 + m->choice[C_ROOT]) << 7);
  if (range != RANGE_440) pitch += fm;

  // "Auto" also triggers when the pitch moves by half a semitone or more within a block.
  if (m->choice[C_TRIG] && v->pitch_valid && (KeyGated(*v) || v->lfo_gate)) {
    const int32_t delta = pitch - v->previous_pitch;
    if ((delta >= 0x40 || delta <= -0x40) && v->strike_in < 0) {
      const bool sync = v->sync_pending;
      Trigger(m, v);
      v->sync_pending = sync;                          // only the trigger input itself hard-syncs
    }
  }
  v->previous_pitch = pitch;
  v->pitch_valid = true;

  pitch += v->jitter.Render(m->choice[C_DRIFT]);
  // Fine (like the module's own fine knob) and the pitch wheel act after the quantizer.
  pitch += static_cast<int32_t>(lrintf(m->smooth[K_FINE] * 1.28f + m->bend * 128.0f));
  pitch += static_cast<int32_t>(ad * env_fm >> 7);
  pitch = ClampInt(pitch, 0, 16383);
  if (m->choice[C_FLATTEN]) pitch = stmlib::Interpolate88(braids::lut_vco_detune, pitch << 2);
  const int32_t transposition = (range == RANGE_LFO ? -36 * 128 : 0) + (m->choice[C_OCTAVE] - 2) * 12 * 128;
  v->osc.set_pitch(pitch + transposition);
  if (index == m->last) {
    m->out_pitch = pitch + transposition;
    m->out_timbre = p1;
    m->out_color = p2;
  }

  if (v->strike_in == 0) {
    v->osc.Strike();
    v->envelope.Trigger(braids::ENV_SEGMENT_ATTACK);
    v->ringing = true;
    v->quiet_blocks = v->ring_blocks = 0;
    ++m->strikes;
  }
  if (v->strike_in >= 0) --v->strike_in;

  uint8_t sync[kBlock];
  memset(sync, 0, sizeof sync);
  if (v->sync_pending && !envelope_level && !env_timbre && !env_color && !env_fm) sync[0] = 1;
  v->sync_pending = false;

  int16_t buffer[kBlock];
  v->osc.Render(sync, buffer, kBlock);

  // Has a struck sound died away?
  if (v->ringing) {
    int lo = buffer[0], hi = buffer[0];
    for (int i = 1; i < kBlock; ++i) {
      if (buffer[i] < lo) lo = buffer[i];
      if (buffer[i] > hi) hi = buffer[i];
    }
    v->quiet_blocks = hi - lo < kQuietSpan ? v->quiet_blocks + 1 : 0;
    if (v->quiet_blocks >= kQuietBlocks || ++v->ring_blocks >= kMaxRingBlocks) v->ringing = false;
  }

  // Level: the envelope, or a gate that follows the key (standing in for an external amplifier).
  const bool gated = KeyGated(*v) || v->lfo_gate || v->min_gate > 0;
  bool open = envelope_level ? v->latched : (gated || (v->ringing && RingsOut(shape)));
  if (!enabled) open = false;
  const float level_before = v->level;
  v->level = open ? Clamp(v->level + kGateUp, 0.0f, 1.0f) : Clamp(v->level - kGateDown, 0.0f, 1.0f);
  v->enable = enabled ? Clamp(v->enable + kGateUp, 0.0f, 1.0f) : Clamp(v->enable - kGateDown, 0.0f, 1.0f);
  int32_t gain = 65535;                                // Key gate: the module with its envelope not on the level
  if (envelope_level) {
    gain = static_cast<int32_t>(v->level * 65535.0f);
    if (static_cast<int32_t>(ad) > gain) gain = ad;    // HOLD keeps the voice open: the module's drone
    gain = static_cast<int32_t>(gain * v->enable);
  }

  // The converter: sample-and-hold, bit mask, level, and the unit's "signature" distortion.
  const int decimation = kDecimation[m->choice[C_RATE]];
  const uint16_t mask = kBitMasks[m->choice[C_BITS]];
  const uint16_t signature = m->choice[C_SIGNATURE] * m->choice[C_SIGNATURE] * 4095;
  const float vel_target = 1.0f - m->smooth[K_VELOCITY] * 0.01f * (1.0f - v->velocity / 127.0f);
  int16_t held = 0;
  for (int i = 0; i < kBlock; ++i) {
    if ((i % decimation) == 0) held = buffer[i] & mask;
    const int16_t sample = held * v->gain_lp >> 16;
    v->gain_lp += (gain - v->gain_lp) >> 4;
    const int16_t warped = m->shaper.Transform(sample);
    out[i] = stmlib::Mix(sample, warped, signature);
  }

  // After the module's output socket: its AC coupling, then (Key gate) the amplifier the key opens, and velocity.
  const bool block_dc = range != RANGE_LFO;
  const float level_step = (v->level - level_before) / kBlock;
  for (int i = 0; i < kBlock; ++i) {
    float x = out[i] * (1.0f / 32768.0f);
    if (block_dc) {
      x -= v->dc;
      v->dc += (1.0f - kDcPole) * x;
    }
    if (!envelope_level) x *= level_before + level_step * (i + 1);
    v->vel_gain += 0.02f * (vel_target - v->vel_gain);
    mix[i] += x * v->vel_gain;
  }

  if (fabsf(v->dc) < 1.0e-9f) v->dc = 0.0f;            // a fading tail would otherwise turn into very slow arithmetic
  if (v->min_gate > 0) --v->min_gate;
  if (v->tap_blocks > 0) --v->tap_blocks;

  // Nothing more to hear: stop computing the voice until it is next triggered.
  if (v->strike_in < 0 && v->level <= 0.0f) {
    bool silent;
    if (envelope_level) {
      const bool faded = v->gain_lp == 0 && (!block_dc || fabsf(v->dc) < 1.0e-4f);
      silent = faded && (enabled ? v->envelope.segment() == braids::ENV_SEGMENT_DEAD && ad == 0
          && !(m->choice[C_TRIG] && KeyGated(*v)) : v->enable <= 0.0f);
    } else {
      silent = !enabled || (!gated && !(v->ringing && RingsOut(shape)));
    }
    if (silent) {
      v->active = false;
      v->pitch_valid = false;
    }
  }
}

float PlayedPitch(const Knots* m, int note) {
  if (m->choice[C_RANGE] == RANGE_440) note = 69;
  else note += static_cast<int>(m->knob[K_COARSE]);
  float p = note + m->smooth[K_FINE] * 0.01f + m->bend + (m->choice[C_OCTAVE] - 2) * 12;
  if (m->choice[C_RANGE] == RANGE_LFO) p -= 36.0f;
  return p;
}

void RunBlock(Knots* m) {
  for (int i = 0; i < K_LAST; ++i) {
    m->smooth[i] += kSmoothing * (m->knob[i] - m->smooth[i]);
    if (fabsf(m->knob[i] - m->smooth[i]) < 1.0e-5f) m->smooth[i] = m->knob[i];
  }

  // Modulation. LFOs stack: every LFO aimed at a destination adds to it.
  const float note_hz = 440.0f * powf(2.0f, (PlayedPitch(m, m->voice[m->last].note) - 69.0f) / 12.0f);
  float sum[DEST_LAST] = { 0.0f };
  float decay_sweep = 0.0f;
  bool decay_lfo = false;
  for (int i = 0; i < kNumLfos; ++i) {
    Lfo& l = m->lfo[i];
    l.Step(kBlockSeconds, note_hz, m->bpm, m->playing ? m->song_beats : -1.0);
    sum[l.dest] += l.value * l.amount * 0.01f;
    if (l.dest == DEST_DECAY) {             // Mac version: from the bottom of the wave up
      decay_lfo = true;
      decay_sweep += (l.value + 1.0f) * 0.5f * l.amount * 0.01f;
    }
  }
  if (m->playing && m->song_beats >= 0.0) m->song_beats += kBlockSeconds * m->bpm / 60.0f;

  // An LFO on "Trigger" is a clock patched into the trigger input: it strikes the held voices, or with no
  // key held the last one played, each time the sum rises above zero.
  const bool high = sum[DEST_TRIGGER] > 0.0f;
  const bool rising = high && !m->lfo_was_high;
  m->lfo_was_high = high;
  bool any = false;
  for (int i = 0; i < NumVoices(m); ++i) any = any || KeyGated(m->voice[i]);
  for (int i = 0; i < kMaxVoices; ++i) {
    Voice& v = m->voice[i];
    const bool target = i < NumVoices(m) && (any ? KeyGated(v) : i == m->last);
    v.lfo_gate = high && target;
    if (rising && target) {
      if (!v.active) v.pitch_valid = false;
      Trigger(m, &v);
    }
  }

  m->decay_mod = decay_lfo ? ClampInt(static_cast<int>(m->knob[K_DECAY_START]) * 8 +
                                      static_cast<int>(lrintf(Clamp(decay_sweep, 0.0f, 1.0f) * kDecayModSteps * 8.0f)),
                                      0, 127)
                           : -1;

  const int shape = SweptModel(m, sum[DEST_MODEL]);
  m->shown = shape;
  if (m->report_wait > 0) --m->report_wait;

  const float a_fm = m->smooth[K_FM] * 0.01f;
  const int fm = static_cast<int>(Clamp(sum[DEST_FM] * a_fm * fabsf(a_fm), -1.0f, 1.0f) * kFmRange);
  m->mod_timbre = Clamp(sum[DEST_TIMBRE] * m->smooth[K_ATT_TIMBRE] * 0.01f, -1.0f, 1.0f);
  m->mod_color = Clamp(sum[DEST_COLOR] * m->smooth[K_ATT_COLOR] * 0.01f, -1.0f, 1.0f);
  const float timbre = Clamp((m->smooth[K_TIMBRE] * 0.01f + m->mod_timbre) * 32767.0f, 0.0f, 32767.0f);
  const float color = Clamp((m->smooth[K_COLOR] * 0.01f + m->mod_color) * 32767.0f, 0.0f, 32767.0f);

  float mix[kBlock] = { 0.0f };
  for (int i = 0; i < kMaxVoices; ++i) {
    Voice& v = m->voice[i];
    int16_t out[kBlock];
    if (v.active) RunVoice(m, &v, i, shape, fm, timbre, color, out, mix);
    else v.enable = i < NumVoices(m) ? 1.0f : 0.0f;
  }

  const float gain_target = VolumeGain(m->knob[K_VOLUME]) * kVoiceGain[NumVoices(m) - 1];
  float g = m->gain;
  const float step = (gain_target - g) * 0.05f / kBlock;
  float out[kBlock];
  for (int i = 0; i < kBlock; ++i) {
    g += step;
    float y = mix[i] * g;
    const float a = fabsf(y);
    if (a > kKnee) y = copysignf(kKnee + (1.0f - kKnee) * tanhf((a - kKnee) / (1.0f - kKnee)), y);
    out[i] = y;
  }
  m->gain = fabsf(g - gain_target) < 1.0e-6f ? gain_target : g;
  rs_push(&m->rs, out, out, kBlock);
}

// The Mac plug-in's output: float, any length, at the rate given to CreateAt(). Same blocks and converter as
// Render() below, without the 16-bit rounding.
void RenderFloat(void* instance, float* out_l, float* out_r, int frames) {
  Knots* m = static_cast<Knots*>(instance);
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    while (rs_need(&m->rs, n) > 0) RunBlock(m);
    const int got = rs_pull(&m->rs, out_l, out_r, n);
    for (int i = got; i < n; ++i) out_l[i] = out_r[i] = 0.0f;
    out_l += n;
    out_r += n;
    frames -= n;
  }
}

void Render(void* instance, int16_t* out_lr, int frames) {
  Knots* m = static_cast<Knots*>(instance);
  float l[128], r[128];
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    while (rs_need(&m->rs, n) > 0) RunBlock(m);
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

void SnapKnobs(Knots* m) {
  for (int i = 0; i < K_LAST; ++i) m->smooth[i] = m->knob[i];
  m->gain = VolumeGain(m->knob[K_VOLUME]) * kVoiceGain[NumVoices(m) - 1];
  m->shown = m->choice[C_MODEL];
  m->meta_code = 0;
}

void* CreateAt(double out_rate) {
  Knots* m = static_cast<Knots*>(calloc(1, sizeof(Knots)));
  if (!m) return NULL;
  if (!rs_init(&m->rs, kDspRate, out_rate)) {
    free(m);
    return NULL;
  }
  for (int i = 0; i < K_LAST; ++i) m->knob[i] = kKnobs[i].def;
  for (int i = 0; i < C_LAST; ++i) m->choice[i] = kChoices[i].def;
  for (int i = 0; i < kNumLfos; ++i) m->lfo[i].Init(0x1234567u * (i + 1) + 99u);
  for (int i = 0; i < kMaxVoices; ++i) InitVoice(&m->voice[i], i);
  m->shaper.Init(kSignature);
  m->bpm = 120.0f;
  m->song_beats = -1.0;
  SnapKnobs(m);
  m->reported = m->shown;
  return m;
}

void* Create(const char*) {
  return CreateAt(kHostRate);
}

void Destroy(void* instance) {
  Knots* m = static_cast<Knots*>(instance);
  rs_free(&m->rs);
  free(m);
}

// ---- notes ----------------------------------------------------------------

void RemoveKey(Knots* m, int index) {
  memmove(&m->held[index], &m->held[index + 1], (m->num_held - index - 1) * sizeof m->held[0]);
  --m->num_held;
}

void LetGo(Knots* m, Voice* v) {
  if (v->key_down || v->sustained) v->off_stamp = ++m->stamp;
  v->key_down = v->sustained = false;
}

// One voice: it follows the most recent key still held; with none held it stays where it was.
void FollowKeys(Knots* m) {
  if (m->num_held) m->voice[0].note = m->held[m->num_held - 1].note;
  else LetGo(m, &m->voice[0]);
}

int ChooseVoice(const Knots* m, int note) {
  const int n = NumVoices(m);
  for (int i = 0; i < n; ++i) {
    if (m->voice[i].note == note && KeyGated(m->voice[i])) return i;
  }
  int best = -1;
  // A silent voice first, then the one released longest ago, then the oldest note.
  for (int i = 0; i < n; ++i) {
    const Voice& v = m->voice[i];
    if (!v.active && !KeyGated(v) && (best < 0 || v.off_stamp < m->voice[best].off_stamp)) best = i;
  }
  if (best >= 0) return best;
  for (int i = 0; i < n; ++i) {
    const Voice& v = m->voice[i];
    if (!KeyGated(v) && (best < 0 || v.off_stamp < m->voice[best].off_stamp)) best = i;
  }
  if (best >= 0) return best;
  best = 0;
  for (int i = 1; i < n; ++i) {
    if (m->voice[i].on_stamp < m->voice[best].on_stamp) best = i;
  }
  return best;
}

void NoteOn(Knots* m, int note, int velocity) {
  if (NumVoices(m) == 1) {
    Voice* v = &m->voice[0];
    const bool already = m->num_held > 0 || m->hold;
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
    m->last = 0;
    v->key_down = true;
    v->sustained = false;
    if (m->hold) v->latched = true;
    // A slurred note only moves the pitch.
    if (already && m->choice[C_NEWNOTE] == 1 && v->active) {
      v->note = note;
    } else {
      StartNote(m, v, note, velocity);
      v->min_gate = kMinGateBlocks;
    }
    return;
  }
  const int i = ChooseVoice(m, note);
  Voice* v = &m->voice[i];
  m->last = i;
  v->key_down = true;
  v->sustained = false;
  if (m->hold) v->latched = true;
  StartNote(m, v, note, velocity);
  v->min_gate = kMinGateBlocks;
}

void NoteOff(Knots* m, int note) {
  if (NumVoices(m) == 1) {
    for (int i = 0; i < m->num_held; ++i) {
      if (m->held[i].note == note) {
        if (m->pedal) m->held[i].released = true;
        else RemoveKey(m, i);
        break;
      }
    }
    FollowKeys(m);
    return;
  }
  for (int i = 0; i < NumVoices(m); ++i) {
    Voice& v = m->voice[i];
    if (v.note == note && v.key_down) {
      if (m->pedal) {
        v.key_down = false;
        v.sustained = true;
      } else {
        LetGo(m, &v);
      }
    }
  }
}

void ReleasePedal(Knots* m) {
  m->pedal = false;
  if (NumVoices(m) == 1) {
    for (int i = m->num_held - 1; i >= 0; --i) {
      if (m->held[i].released) RemoveKey(m, i);
    }
    FollowKeys(m);
    return;
  }
  for (int i = 0; i < kMaxVoices; ++i) {
    if (m->voice[i].sustained) LetGo(m, &m->voice[i]);
  }
}

void AllKeysUp(Knots* m) {
  m->num_held = 0;
  m->pedal = false;
  for (int i = 0; i < kMaxVoices; ++i) LetGo(m, &m->voice[i]);
}

void SetHold(Knots* m, int hold) {
  if (hold == m->hold) return;
  m->hold = hold;
  if (!hold) {
    for (int i = 0; i < kMaxVoices; ++i) {
      m->voice[i].latched = false;
      m->voice[i].tap_blocks = 0;
    }
    return;
  }
  bool any = false;
  for (int i = 0; i < NumVoices(m); ++i) {
    if (KeyGated(m->voice[i])) {
      m->voice[i].latched = true;
      any = true;
    }
  }
  if (!any) {                                          // nothing is playing: sound the last note
    Voice* v = &m->voice[m->last];
    v->latched = true;
    StartNote(m, v, v->note, kPlayVelocity);
  }
}

void Midi(void* instance, const uint8_t* msg, int len) {
  Knots* m = static_cast<Knots*>(instance);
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
      AllKeysUp(m);
    } else if (a == 120) {                             // All Sound Off
      AllKeysUp(m);
      if (m->hold) {
        SetHold(m, 0);
        m->hold_released = true;
      }
      for (int i = 0; i < kMaxVoices; ++i) {
        const int note = m->voice[i].note;
        InitVoice(&m->voice[i], i);
        m->voice[i].note = note;
      }
    }
  }
}

// ---- parameters -----------------------------------------------------------

int OptionIndex(const char* value, int count) {
  const double v = atof(value);
  if (!(v > 0.0)) return 0;
  return v >= count - 1 ? count - 1 : static_cast<int>(lrint(v));
}

// "lfo3_speed" -> LFO 2 (0-based) and "speed"; false for other keys.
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
int FindChoice(const char* key) {
  for (int i = 0; i < C_LAST; ++i) {
    if (!strcmp(key, kChoices[i].key)) return i;
  }
  return -1;
}

void SetChoice(Knots* m, int c, int index) {
  if (index == m->choice[c]) return;
  if (c == C_VOICES) AllKeysUp(m);
  m->choice[c] = index;
  if (c == C_VOICES) {
    if (m->last >= NumVoices(m)) m->last = 0;
    for (int i = NumVoices(m); i < kMaxVoices; ++i) {
      m->voice[i].latched = false;
      m->voice[i].tap_blocks = m->voice[i].min_gate = 0;
      m->voice[i].strike_in = -1;
    }
  }
}

// Sets one parameter; "shown" and the text readouts are the engine's to write, so they are ignored.
void SetOne(Knots* m, const char* key, const char* val) {
  const int k = FindKnob(key);
  if (k >= 0) {
    float v = static_cast<float>(atof(val));
    if (!(v == v)) return;
    v = Clamp(v, kKnobs[k].min, kKnobs[k].max);
    m->knob[k] = kKnobs[k].integer ? static_cast<float>(lrintf(v)) : v;
    return;
  }
  const int c = FindChoice(key);
  if (c >= 0) {                                        // the host gives an option's number
    SetChoice(m, c, OptionIndex(val, kChoices[c].count));
    return;
  }
  if (!strcmp(key, "play")) {
    if (OptionIndex(val, 2)) {                         // the release, when it comes, is ignored
      Voice* v = &m->voice[m->last];
      v->tap_blocks = kTapBlocks;
      StartNote(m, v, v->note, kPlayVelocity);
    }
    return;
  }
  if (!strcmp(key, "hold")) {
    SetHold(m, OptionIndex(val, 2));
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

void SaveState(const Knots* m, char* buf, int len) {
  // PLAY and HOLD are not saved: a project should open silent.
  int n = snprintf(buf, len, "knots1;");
  for (int i = 0; i < C_LAST && n < len; ++i) {
    n += snprintf(buf + n, len - n, "%s=%d;", kChoices[i].key, m->choice[i]);
  }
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

void LoadState(Knots* m, const char* s) {
  if (strncmp(s, "knots1;", 7)) return;
  // Start from the defaults, so a chunk that lacks a key does not keep the previous value.
  SetHold(m, 0);
  AllKeysUp(m);
  for (int i = 0; i < K_LAST; ++i) m->knob[i] = kKnobs[i].def;
  for (int i = 0; i < C_LAST; ++i) SetChoice(m, i, kChoices[i].def);
  for (int i = 0; i < kNumLfos; ++i) m->lfo[i].Init(m->lfo[i].random);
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
  m->reported = -1;             // tell the screen what is sounding now
}

void SetParam(void* instance, const char* key, const char* val) {
  Knots* m = static_cast<Knots*>(instance);
  if (!strcmp(key, "state")) LoadState(m, val);
  else SetOne(m, key, val);
}

int Text(char* buf, int len, const char* s) {
  return snprintf(buf, len, "%s", s);
}

int KnobDisplay(const Knots* m, int k, char* buf, int len) {
  const float v = m->knob[k];
  const int r = static_cast<int>(lrintf(v));
  switch (k) {
    case K_ATT_TIMBRE: case K_ATT_COLOR: case K_ATT_MODEL: case K_FM:
      return snprintf(buf, len, r ? "%+d %%" : "%d %%", r);
    case K_COARSE:
      return snprintf(buf, len, r ? "%+d st" : "%d st", r);
    case K_FINE:
      if (fabsf(v) < 0.5f) return Text(buf, len, "0.00 st");
      return snprintf(buf, len, "%+.2f st", v * 0.01f);
    case K_VOLUME:
      if (v <= -59.95f) return Text(buf, len, "Off");
      if (fabsf(v) < 0.05f) return Text(buf, len, "0.0 dB");
      return snprintf(buf, len, "%+.1f dB", v);
    case K_ENV_FM: case K_ENV_TIMBRE: case K_ENV_COLOR:
      return snprintf(buf, len, "%d", r);
    case K_DECAY_START:
      return snprintf(buf, len, "%d", r);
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
  const Knots* m = static_cast<const Knots*>(instance);
  if (len < 2) return 0;
  if (!strcmp(key, "state")) {
    SaveState(m, buf, len);
    return static_cast<int>(strlen(buf));
  }
  int k = FindKnob(key);
  if (k >= 0) return snprintf(buf, len, "%.6g", m->knob[k]);
  const int c = FindChoice(key);
  if (c >= 0) return Text(buf, len, kChoices[c].names[m->choice[c]]);
  if (!strcmp(key, "play")) return Text(buf, len, kOffOn[m->voice[m->last].tap_blocks > 0]);
  if (!strcmp(key, "hold")) return Text(buf, len, kOffOn[m->hold]);
  if (!strcmp(key, "shown")) return Text(buf, len, kModelNames[m->shown]);
  if (!strcmp(key, "model_name")) return Text(buf, len, kModelNames[m->shown]);
  if (!strcmp(key, "timbre_hint")) return Text(buf, len, kTimbreHints[m->shown]);
  if (!strcmp(key, "color_hint")) return Text(buf, len, kColorHints[m->shown]);
  if (!strcmp(key, "model_pos")) return snprintf(buf, len, "%d / %d", m->choice[C_MODEL] + 1, kNumModels);

  // What the voices are being told, for the tests.
  if (!strncmp(key, "now_", 4)) {
    const char* what = key + 4;
    if (!strcmp(what, "active") || !strcmp(what, "gated") || !strcmp(what, "latched")) {
      int bits = 0;
      for (int i = 0; i < kMaxVoices; ++i) {
        const Voice& v = m->voice[i];
        const bool on = what[0] == 'a' ? v.active : (what[0] == 'g' ? KeyGated(v) : v.latched);
        if (on) bits |= 1 << i;
      }
      return snprintf(buf, len, "%d", bits);
    }
    if (!strcmp(what, "notes")) {
      return snprintf(buf, len, "%d,%d,%d,%d", m->voice[0].note, m->voice[1].note, m->voice[2].note,
                      m->voice[3].note);
    }
    if (!strcmp(what, "strikes")) return snprintf(buf, len, "%ld", m->strikes);
    if (!strcmp(what, "pitch")) return snprintf(buf, len, "%d", m->out_pitch);
    if (!strcmp(what, "timbre")) return snprintf(buf, len, "%d", m->out_timbre);
    if (!strcmp(what, "color")) return snprintf(buf, len, "%d", m->out_color);
    if (!strcmp(what, "env")) return snprintf(buf, len, "%d", m->voice[m->last].envelope.value());
    if (!strcmp(what, "level")) return snprintf(buf, len, "%d", m->voice[m->last].gain_lp);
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
  Knots* m = static_cast<Knots*>(instance);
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
  Knots* m = static_cast<Knots*>(instance);
  if (m->hold_released) {
    m->hold_released = false;
    snprintf(key, len, "hold");
    return 1;
  }
  if (m->shown != m->reported && m->report_wait <= 0) {
    m->reported = m->shown;
    m->report_wait = kShownBlocks;
    snprintf(key, len, "shown");
    return 1;
  }
  return 0;
}

// ---- the Mac plug-in's entry points (knots_api.h) --------------------------

#include "knots_api.h"

extern "C" {
void* knots_create(double out_rate) { return CreateAt(out_rate); }
void knots_destroy(void* h) { Destroy(h); }
void knots_midi(void* h, const uint8_t* msg, int len) { Midi(h, msg, len); }
void knots_set(void* h, const char* key, const char* val) { SetParam(h, key, val); }
int knots_get(void* h, const char* key, char* buf, int len) { return GetParam(h, key, buf, len); }
void knots_render(void* h, float* l, float* r, int frames) { RenderFloat(h, l, r, frames); }
void knots_render_i16(void* h, int16_t* lr, int frames) { Render(h, lr, frames); }
void knots_song_pos(void* h, double ppq, double bpm, int playing) { SongPos(h, ppq, bpm, playing, 0); }
int knots_shown(void* h) { return static_cast<Knots*>(h)->shown; }
int knots_hold(void* h) { return static_cast<Knots*>(h)->hold; }
int knots_decay_index(void* h) {
  const Knots* m = static_cast<Knots*>(h);
  return m->decay_mod >= 0 ? m->decay_mod : m->choice[C_DECAY] * 8;
}
}
