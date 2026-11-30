// Droplets: a granular processor and multi-tap delay for MPC, built on the audio processor of an open-source
// Eurorack module by Emilie Gillet (MIT license, third_party/). The DSP runs at the module's own sample rate for
// the chosen recording quality (48, 32 or 24 kHz) in blocks of a quarter of a millisecond; the MPC's 44.1 kHz
// audio is converted on the way in and out. This file adds what the hardware's panel, control inputs, gate
// inputs and patch cables did: knobs with the module's own response curves and smoothing, attenuverters, twelve
// LFOs, and the Seed and Freeze buttons.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beads/dsp/processor.h"
#include "stmlib/dsp/units.h"

extern "C" {
#include "engine.h"
}
#include "resample.h"

#include "droplets_params.h"
#include "lfo.h"

namespace {

using namespace droplets;

const int kControlRate = 4000;                          // blocks per second, as on the module
const float kBlockSeconds = 1.0f / kControlRate;
const int kMaxBlock = 12;                               // samples per block at 48 kHz
const float kHostRate = 44100.0f;

// The module's recording memory (three banks) and reverb memory.
const size_t kBankBytes = 256 * 1024;
const size_t kReverbWords = 32768;

// Screen quality order -> the module's recording media, and the sample rate each runs at.
const beads::Processor::Media kMedia[kNumQualities] = {
  beads::Processor::MEDIA_DIGITAL, beads::Processor::MEDIA_VINTAGE_DIGITAL,
  beads::Processor::MEDIA_CLEAN_TAPE, beads::Processor::MEDIA_DIRTY_TAPE
};
const float kRate[kNumQualities] = { 48000.0f, 32000.0f, 48000.0f, 24000.0f };
// Longest delay in samples at that rate, stereo (mono is twice this).
const int kMaxDelaySamples[kNumQualities] = { 192000, 256000, 512000, 384000 };

const float kPrefillSeconds = 0.0025f;  // silence queued ahead of the output, so a host block is always ready
const float kFadeSeconds = 0.02f;       // fade-in after the buffer is rebuilt

const int kSeedDelayBlocks = 10;        // the module delays its SEED input by 2.5 ms
// A tap on SEED holds the gate this long. The screen button only reports being pressed, so the length is fixed.
const int kTapBlocks = 600;             // 150 ms

// The module reads a knob as a number from 0 to just short of 1.
const float kPotMax = 65535.0f / 65536.0f;
const float kPotSmoothing = 0.05f;      // per block
const float kTimeHysteresis = 0.001f;
const float kDelayDensityHysteresis = 0.0025f;   // delay mode holds Density this far behind the way it was turned
// How the module smooths its control inputs, per block, and what a full-scale signal means to each. A full-swing
// LFO is a full-scale (+/- 5 V) signal.
const float kCvSmoothing[kNumSound] = { 1.0f, 0.5f, 1.0f, 0.5f, 0.5f, 0.1f, 0.1f, 0.1f };
const float kCvRange[kNumSound] = { 1.0f, 1.6f, 60.0f, 1.6f, 1.6f, 1.0f, 1.0f, 1.0f };
// (dry / wet, feedback and reverb are reached through the module's assignable input.)

const float kDryMakeUp = 1.0f / 0.75f;  // the module's fully dry signal sits at 0.75; this brings it to unity
const float kKnee = 0.8f;               // untouched below this level, rounded off above

float Clamp(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

// ---- the module's knob laws (its control reader) ---------------------------

float AttenuverterLaw(float pot) {
  float v = pot - 0.5f;
  v = (2.0f / 0.47f) * v * (fabsf(v) - 0.03f > 0.0f ? fabsf(v) - 0.03f : 0.0f);
  return v;
}

// The Pitch knob: semitones, with flat spots on the musical intervals.
float PitchLaw(float pot) {
  float detune = 2.0f * pot - 1.0f;
  const float sign = detune < 0.0f ? -1.0f : 1.0f;
  detune = detune * sign * 6.0f;
  MAKE_INTEGRAL_FRACTIONAL(detune);
  static const float intervals[8] = { 0.0f, 1.0f, 3.0f, 4.0f, 7.0f, 12.0f, 24.0f, 24.0f };
  if (detune_integral > 6) detune_integral = 6;
  detune_fractional = (detune_fractional - 0.33333333f) * 1.5f;
  if (detune_fractional < 0.0f) detune_fractional = 0.0f;
  const float a = intervals[detune_integral];
  const float b = intervals[detune_integral + 1];
  return stmlib::Crossfade(a, b, stmlib::SmoothStep(detune_fractional)) * sign;
}

float Pot(float knob) { return knob * 0.01f * kPotMax; }

// Knob setting (screen units) -> the value the control reader works on.
float Law(int k, float knob) {
  if (k == K_PITCH) return PitchLaw(Pot(knob));
  if (k >= K_ATT_DENSITY && k <= K_ATT_REVERB) {
    return AttenuverterLaw(Clamp(0.5f + knob * 0.005f, 0.0f, kPotMax));
  }
  return Pot(knob);
}

// Where the delay mode's hysteresis leaves Density, coming from `held`.
float Held(float held, float x) {
  if (x - held > kDelayDensityHysteresis) return x - kDelayDensityHysteresis;
  if (x - held < -kDelayDensityHysteresis) return x + kDelayDensityHysteresis;
  return held;
}

float DbGain(float db) {
  return db <= -59.95f ? 0.0f : powf(10.0f, db / 20.0f);
}

struct Droplets {
  beads::Processor processor;
  uint8_t* bank[3];         // the module's sample memory, each bank allocated on its own so that the memory
  uint16_t* reverb;         // checker in the tests sees any step outside it
  rs_t rs_in[kNumQualities], rs_out[kNumQualities];

  float knob[K_LAST];       // as set, in screen units
  float lp[K_LAST];         // knobs after the module's smoothing, through its knob laws
  float time_pot;           // Time after the hysteresis the module puts on it
  float cv_lp[kNumSound];
  int seed_mode, quality, mono;           // as set
  int active_quality, active_mono;        // what the processor is configured for
  int freeze;               // the button
  int tap_blocks;           // blocks left of the gate that a tap on SEED opens
  bool tap_gap;             // a second tap while the gate is open: close it for one block first
  Lfo lfo[kNumLfos];

  uint8_t seed_delay[kSeedDelayBlocks][kMaxBlock];
  int seed_delay_pos;
  stmlib::GateFlags previous_seed;

  bool frozen;              // what the processor was last told
  float in_gain, out_gain;  // at the end of the last block
  int fade_total, fade_left;
  long underruns;
  long grain_gates;         // for the tests: blocks with the seed gate high

  float bpm;
  bool playing;
  double song_beats;        // position of the next block to render, < 0 when unknown

  bool delay_view;          // Size is fully clockwise: delay mode
  int view[VIEW_LAST], reported[VIEW_LAST];
  bool freeze_released;     // the engine changed these itself; not yet reported to the screen
  bool seed_mode_changed;

  // Mac: MIDI. Notes on one channel set the note Pitch Follow follows; notes on another play the SEED input.
  int midi_pitch;           // 0 = any channel, 1..16
  int midi_seed;            // 0 = off, 1 = any channel, 2..17 = channels 1..16
  int note;                 // the latest note on the Pitch channel, -1: none yet (the Root knob is used)
  int midi_held;            // notes held on the Seed channel: the gate is high while there are any
  bool midi_pulse;          // a note came since the last block: high for at least that block, however short
  bool midi_gap;            // a note came while the gate was high: low for one sample first, so it starts again
  long midi_seeds;          // notes that played SEED, for the tests
};

// ---- labels that depend on other settings ----------------------------------

bool Patched(const Droplets* d, int dest) {
  if (dest == DEST_SEED && d->midi_seed) return true;   // Mac: notes play the SEED input
  for (int i = 0; i < kNumLfos; ++i) {
    if (d->lfo[i].dest == dest) return true;
  }
  return false;
}

void UpdateViews(Droplets* d) {
  // The module enters delay mode above 0.99 on the Size knob and leaves it below 0.98.
  d->delay_view = Pot(d->knob[K_SIZE]) > (d->delay_view ? 0.98f : 0.99f);
  const bool latched = d->seed_mode == SEED_LATCHED;
  const bool seed = Patched(d, DEST_SEED);
  const int delay = d->delay_view ? 1 : 0;
  d->view[VIEW_MODE] = delay;
  // In delay mode Density sets the delay time by itself only while latched with nothing on the Seed input;
  // otherwise it picks a ratio of the tapped or received clock. In grain mode, latched with a signal on the Seed
  // input, it divides that signal or passes it by chance.
  d->view[VIEW_DENSITY] = delay ? (latched && !seed ? 2 : 3) : (latched && seed ? 1 : 0);
  d->view[VIEW_ATT_TIME] = 2 * delay + Patched(d, DEST_TIME);
  d->view[VIEW_ATT_PITCH] = 2 * delay + Patched(d, DEST_PITCH);
  d->view[VIEW_ATT_SIZE] = 2 * delay + Patched(d, DEST_SIZE);
  d->view[VIEW_ATT_SHAPE] = 2 * delay + Patched(d, DEST_SHAPE);
}

// ---- audio ----------------------------------------------------------------

void ResetResampler(rs_t* r) {
  if (!r->half) {
    r->len = 0;
    return;
  }
  memset(r->buf, 0, sizeof r->buf);
  r->pos = r->half;
  r->len = r->half;
}

// (Re)build the processor for the chosen quality: it starts with an empty buffer, as the module does.
void Configure(Droplets* d) {
  d->active_quality = d->quality;
  d->active_mono = d->mono;
  d->processor.Configure(kMedia[d->quality], d->mono != 0);
  const float rate = kRate[d->quality];
  rs_t* in = &d->rs_in[d->quality];
  rs_t* out = &d->rs_out[d->quality];
  ResetResampler(in);
  ResetResampler(out);
  rs_push(out, NULL, NULL, static_cast<int>(kPrefillSeconds * rate));
  d->fade_total = d->fade_left = static_cast<int>(kFadeSeconds * rate);
  memset(d->seed_delay, 0, sizeof d->seed_delay);
  d->previous_seed = stmlib::GATE_FLAG_LOW;
}

void SnapKnobs(Droplets* d) {
  for (int i = 0; i < K_LAST; ++i) d->lp[i] = Law(i, d->knob[i]);
  d->time_pot = d->lp[K_TIME];
  d->in_gain = DbGain(d->knob[K_INPUT]);
  d->out_gain = DbGain(d->knob[K_OUTPUT]);
}

float OutputStage(float x) {
  const float y = Clamp(x, -1.0f, 0.999999f) * kDryMakeUp;      // the module's own output clip, then make-up
  const float a = fabsf(y);
  if (a <= kKnee) return y;
  return copysignf(kKnee + (1.0f - kKnee) * tanhf((a - kKnee) / (1.0f - kKnee)), y);
}

// One block of the module: controls, modulation, the processor, output.
void RunBlock(Droplets* d, const float* in_l, const float* in_r, int n) {
  for (int i = 0; i < K_LAST; ++i) {
    d->lp[i] += kPotSmoothing * (Law(i, d->knob[i]) - d->lp[i]);
  }
  const float time_error = d->lp[K_TIME] - d->time_pot;
  if (time_error > kTimeHysteresis) d->time_pot = d->lp[K_TIME] - kTimeHysteresis;
  else if (time_error < -kTimeHysteresis) d->time_pot = d->lp[K_TIME] + kTimeHysteresis;

  // Modulation. LFOs stack: every LFO aimed at a destination adds to it.
  const float root_hz = 440.0f * powf(2.0f, ((d->note >= 0 ? d->note : d->knob[K_ROOT]) - 69.0f) / 12.0f);
  const bool synced = d->playing && d->song_beats >= 0.0;
  const float rate = kRate[d->active_quality];
  const double sample_beats = d->bpm / 60.0 / rate;
  float sum[DEST_LAST] = { 0.0f };
  float seed_sum[kMaxBlock] = { 0.0f };
  bool patched[DEST_LAST] = { false };
  for (int i = 0; i < kNumLfos; ++i) {
    Lfo& l = d->lfo[i];
    patched[l.dest] = true;
    if (l.dest == DEST_SEED) {
      // The gate input is read at the audio rate.
      for (int j = 0; j < n; ++j) {
        l.Step(1.0f / rate, root_hz, d->bpm, synced ? d->song_beats + j * sample_beats : -1.0);
        seed_sum[j] += l.value * l.amount * 0.01f;
      }
    } else {
      l.Step(kBlockSeconds, root_hz, d->bpm, synced ? d->song_beats : -1.0);
      sum[l.dest] += l.value * l.amount * 0.01f;
    }
  }
  if (synced) d->song_beats += n * sample_beats;

  // The control inputs. An input with no LFO on it is unpatched, which the module notices.
  float cv[kNumSound];
  for (int k = 0; k < kNumSound; ++k) {
    const float in = Clamp(sum[DEST_DENSITY + k], -1.0f, 1.0f) * kCvRange[k];
    d->cv_lp[k] += kCvSmoothing[k] * (in - d->cv_lp[k]);
    cv[k] = patched[DEST_DENSITY + k] ? d->cv_lp[k] : 0.0f;
  }

  beads::Parameters p;
  beads::RandomizedParameter* target[4] = { &p.time, &p.pitch, &p.size, &p.shape };
  static const int kKnobOf[4] = { K_TIME, K_PITCH, K_SIZE, K_SHAPE };
  for (int i = 0; i < 4; ++i) {
    const int k = kKnobOf[i];
    target[i]->base = k == K_TIME ? d->time_pot : d->lp[k];
    target[i]->attenuverter = Clamp(d->lp[K_ATT_DENSITY + k], -1.0f, 1.0f);
    target[i]->cv = cv[k];
    target[i]->has_cv = patched[DEST_DENSITY + k];
  }
  p.monophonic_mode = false;

  // Density, Feedback, Dry / Wet and Reverb have no attenuverter on the module; here each has one.
  beads::ModulatedParameter density;
  density.base = d->lp[K_DENSITY];
  density.cv = cv[K_DENSITY] * Clamp(d->lp[K_ATT_DENSITY], -1.0f, 1.0f);

  float mix[3];
  for (int i = 0; i < 3; ++i) {
    const int k = K_FEEDBACK + i;
    mix[i] = Clamp(d->lp[k] * 1.005f + cv[k] * Clamp(d->lp[K_ATT_DENSITY + k], -1.0f, 1.0f), 0.0f, 1.0f);
  }
  beads::Processor::MixParameters m;
  m.feedback = mix[0];
  m.dry_wet = mix[1];
  m.reverb_amount = mix[2];
  m.output_gate = false;

  // The two gate inputs: high while the LFOs aimed at them add up to more than zero.
  d->frozen = d->freeze || sum[DEST_FREEZE] > 0.0f;
  bool freeze[kMaxBlock];
  for (int i = 0; i < n; ++i) freeze[i] = d->frozen;

  stmlib::GateFlags seed[kMaxBlock];
  const stmlib::GateFlags* seed_input = NULL;
  if (d->midi_seed) patched[DEST_SEED] = true;
  if (patched[DEST_SEED]) {
    uint8_t* slot = d->seed_delay[d->seed_delay_pos];
    bool any = false;
    const bool midi_high = d->midi_seed && (d->midi_held > 0 || d->midi_pulse);
    const bool midi_gap = d->midi_gap;
    d->midi_pulse = d->midi_gap = false;
    for (int i = 0; i < n; ++i) {
      const bool high = slot[i] != 0;                     // written ten blocks ago
      slot[i] = seed_sum[i] > 0.0f || (midi_high && !(i == 0 && midi_gap));
      d->previous_seed = seed[i] = stmlib::ExtractGateFlags(d->previous_seed, high);
      any |= high;
    }
    d->seed_delay_pos = (d->seed_delay_pos + 1) % kSeedDelayBlocks;
    d->grain_gates += any;
    seed_input = seed;
  } else {
    memset(d->seed_delay, 0, sizeof d->seed_delay);
    d->previous_seed = stmlib::GATE_FLAG_LOW;
  }

  beads::SeedButtonState button = d->seed_mode == SEED_LATCHED
      ? beads::SEED_BUTTON_STATE_LOCKED : beads::SEED_BUTTON_STATE_OFF;
  if (d->tap_gap) {
    d->tap_gap = false;
  } else if (d->tap_blocks > 0) {
    button = beads::SEED_BUTTON_STATE_ON;
    --d->tap_blocks;
  }

  beads::FloatFrame input[kMaxBlock], output[kMaxBlock];
  const float in_target = DbGain(d->knob[K_INPUT]);
  const float out_target = DbGain(d->knob[K_OUTPUT]);
  const float in_step = (in_target - d->in_gain) / n;
  const float out_step = (out_target - d->out_gain) / n;
  float g = d->in_gain;
  for (int i = 0; i < n; ++i) {
    g += in_step;
    input[i].l = Clamp(in_l[i] * g, -1.0f, 0.999969f);
    input[i].r = Clamp(in_r[i] * g, -1.0f, 0.999969f);
  }
  d->in_gain = in_target;

  d->processor.Process(button, seed_input, freeze, density, p, m, input, output, n);

  float out_l[kMaxBlock], out_r[kMaxBlock];
  g = d->out_gain;
  for (int i = 0; i < n; ++i) {
    g += out_step;
    float fade = 1.0f;
    if (d->fade_left > 0) fade = 1.0f - static_cast<float>(d->fade_left--) / d->fade_total;
    out_l[i] = OutputStage(output[i].l) * g * fade;
    out_r[i] = OutputStage(output[i].r) * g * fade;
  }
  d->out_gain = out_target;
  rs_push(&d->rs_out[d->active_quality], out_l, out_r, n);
}

void Process(void* instance, const int16_t* in_lr, int16_t* out_lr, int frames) {
  Droplets* d = static_cast<Droplets*>(instance);
  if (d->quality != d->active_quality || d->mono != d->active_mono) Configure(d);
  const int q = d->active_quality;
  const int block = static_cast<int>(kRate[q]) / kControlRate;
  float l[128], r[128];
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    for (int i = 0; i < n; ++i) {
      l[i] = in_lr[2 * i] / 32768.0f;
      r[i] = in_lr[2 * i + 1] / 32768.0f;
    }
    rs_push(&d->rs_in[q], l, r, n);
    while (rs_need(&d->rs_in[q], block) == 0) {
      float bl[kMaxBlock], br[kMaxBlock];
      rs_pull(&d->rs_in[q], bl, br, block);
      RunBlock(d, bl, br, block);
    }
    const int got = rs_pull(&d->rs_out[q], l, r, n);
    if (got < n) ++d->underruns;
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

// Mac: Process() for float audio, without the 16-bit rounding.
void ProcessFloat(void* instance, const float* in_l, const float* in_r, float* out_l, float* out_r, int frames) {
  Droplets* d = static_cast<Droplets*>(instance);
  if (d->quality != d->active_quality || d->mono != d->active_mono) Configure(d);
  const int q = d->active_quality;
  const int block = static_cast<int>(kRate[q]) / kControlRate;
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    rs_push(&d->rs_in[q], in_l, in_r, n);
    while (rs_need(&d->rs_in[q], block) == 0) {
      float bl[kMaxBlock], br[kMaxBlock];
      rs_pull(&d->rs_in[q], bl, br, block);
      RunBlock(d, bl, br, block);
    }
    const int got = rs_pull(&d->rs_out[q], out_l, out_r, n);
    if (got < n) ++d->underruns;
    for (int i = got; i < n; ++i) out_l[i] = out_r[i] = 0.0f;
    in_l += n;
    in_r += n;
    out_l += n;
    out_r += n;
    frames -= n;
  }
}

void Render(void*, int16_t* out_lr, int frames) {       // an effect is never asked to generate on its own
  memset(out_lr, 0, sizeof(int16_t) * 2 * frames);
}

void Destroy(void* instance) {
  Droplets* d = static_cast<Droplets*>(instance);
  for (int i = 0; i < 3; ++i) free(d->bank[i]);
  free(d->reverb);
  for (int i = 0; i < kNumQualities; ++i) {
    rs_free(&d->rs_in[i]);
    rs_free(&d->rs_out[i]);
  }
  free(d);
}

void* CreateAt(double host_rate) {     // Mac: the host's rate is chosen here (the MPC's is always 44.1 kHz)
  Droplets* d = static_cast<Droplets*>(calloc(1, sizeof(Droplets)));    // the hardware starts with zeroed memory
  if (!d) return NULL;
  bool ok = true;
  for (int i = 0; i < 3; ++i) ok &= (d->bank[i] = static_cast<uint8_t*>(calloc(1, kBankBytes))) != NULL;
  ok &= (d->reverb = static_cast<uint16_t*>(calloc(kReverbWords, sizeof(uint16_t)))) != NULL;
  for (int i = 0; i < kNumQualities; ++i) {
    ok = ok && rs_init(&d->rs_in[i], host_rate, kRate[i]) && rs_init(&d->rs_out[i], kRate[i], host_rate);
  }
  if (!ok) {
    Destroy(d);
    return NULL;
  }
  d->processor.Init(d->bank, d->reverb);
  for (int i = 0; i < K_LAST; ++i) d->knob[i] = kKnobs[i].def;
  for (int i = 0; i < kNumLfos; ++i) d->lfo[i].Init(0x2345671u * (i + 1) + 77u);
  d->seed_mode = SEED_LATCHED;
  d->bpm = 120.0f;
  d->song_beats = -1.0;
  d->note = -1;
  SnapKnobs(d);
  Configure(d);
  UpdateViews(d);
  memcpy(d->reported, d->view, sizeof d->view);
  return d;
}

void* Create(const char*) {
  return CreateAt(kHostRate);
}

// Mac: MIDI notes (the MPC gives insert effects none).
void Midi(void* instance, const uint8_t* msg, int len) {
  Droplets* d = static_cast<Droplets*>(instance);
  if (len < 3) return;
  const int status = msg[0] & 0xF0;
  const int channel = (msg[0] & 0x0F) + 1;
  const bool seed_channel = d->midi_seed == 1 || d->midi_seed == channel + 1;
  if (status == 0xB0 && (msg[1] == 120 || msg[1] == 123)) {     // All Sound Off, All Notes Off
    if (seed_channel) d->midi_held = 0;
    return;
  }
  const bool on = status == 0x90 && (msg[2] & 127) > 0;
  const bool off = status == 0x80 || (status == 0x90 && (msg[2] & 127) == 0);
  if (on && (d->midi_pitch == 0 || d->midi_pitch == channel)) d->note = msg[1] & 127;
  if (!d->midi_seed || !seed_channel) return;
  if (on) {
    if (d->midi_held > 0 || d->midi_pulse) d->midi_gap = true;
    ++d->midi_held;
    d->midi_pulse = true;
    ++d->midi_seeds;
  } else if (off && d->midi_held > 0) {
    --d->midi_held;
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

int FindView(const char* key) {
  for (int i = 0; i < VIEW_LAST; ++i) {
    if (!strcmp(key, kViewKeys[i])) return i;
  }
  return -1;
}

// Changing the recording format empties the buffer, so Freeze is let go: otherwise the effect would sit there
// holding silence.
void ReleaseFreeze(Droplets* d) {
  if (d->freeze) {
    d->freeze = 0;
    d->freeze_released = true;
  }
}

void SetOne(Droplets* d, const char* key, const char* val) {
  const int k = FindKnob(key);
  if (k >= 0) {
    float v = static_cast<float>(atof(val));
    if (!(v == v)) return;
    v = Clamp(v, kKnobs[k].min, kKnobs[k].max);
    d->knob[k] = kKnobs[k].integer ? static_cast<float>(lrintf(v)) : v;
    return;
  }
  const int view = FindView(key);
  if (view >= 0) {          // the screen cannot set these; if it holds something else, tell it again
    if (OptionIndex(val, kViewOptions[view]) != d->view[view]) d->reported[view] = -1;
    return;
  }
  if (!strcmp(key, "seed_mode")) {
    d->seed_mode = OptionIndex(val, 2);
    return;
  }
  if (!strcmp(key, "midi_pitch")) {     // Mac
    d->midi_pitch = OptionIndex(val, 17);
    return;
  }
  if (!strcmp(key, "midi_seed")) {      // Mac
    const int seed = OptionIndex(val, 18);
    if (seed != d->midi_seed) d->midi_held = 0;
    d->midi_seed = seed;
    return;
  }
  if (!strcmp(key, "quality")) {
    const int quality = OptionIndex(val, kNumQualities);
    if (quality != d->quality) ReleaseFreeze(d);
    d->quality = quality;       // the processor is rebuilt before the next block of audio
    return;
  }
  if (!strcmp(key, "channels")) {
    const int mono = OptionIndex(val, 2);
    if (mono != d->mono) ReleaseFreeze(d);
    d->mono = mono;
    return;
  }
  if (!strcmp(key, "freeze")) {
    d->freeze = OptionIndex(val, 2);
    return;
  }
  if (!strcmp(key, "seed")) {
    if (OptionIndex(val, 2)) {
      // As on the module, pressing SEED while it is latched lets go of the latch.
      if (d->seed_mode == SEED_LATCHED) {
        d->seed_mode = SEED_GATED;
        d->seed_mode_changed = true;
      }
      d->tap_gap = d->tap_blocks > 0;
      d->tap_blocks = kTapBlocks;
    }
    return;
  }
  int i;
  const char* f;
  if (!LfoKey(key, &i, &f)) return;
  Lfo& l = d->lfo[i];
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

void SaveState(const Droplets* d, char* buf, int len) {
  // Freeze is not saved: the recording it holds is not part of a project.
  int n = snprintf(buf, len, "drop1;seed_mode=%d;quality=%d;channels=%d;", d->seed_mode, d->quality, d->mono);
  for (int i = 0; i < K_LAST && n < len; ++i) {
    n += snprintf(buf + n, len - n, "%s=%.6g;", kKnobs[i].key, d->knob[i]);
  }
  for (int i = 0; i < kNumLfos && n < len; ++i) {
    const Lfo& l = d->lfo[i];
    n += snprintf(buf + n, len - n,
                  "lfo%d_dest=%d;lfo%d_shape=%d;lfo%d_mode=%d;lfo%d_follow=%d;lfo%d_speed=%.6g;lfo%d_amount=%.6g;",
                  i + 1, l.dest, i + 1, l.shape, i + 1, l.mode, i + 1, l.follow, i + 1, l.speed, i + 1, l.amount);
  }
}

void LoadState(Droplets* d, const char* s) {
  if (strncmp(s, "drop1;", 6)) return;
  // Start from the defaults, so a chunk that lacks a key does not keep the previous value.
  for (int i = 0; i < K_LAST; ++i) d->knob[i] = kKnobs[i].def;
  for (int i = 0; i < kNumLfos; ++i) d->lfo[i].Init(d->lfo[i].random);
  d->seed_mode = SEED_LATCHED;
  d->quality = 0;
  d->mono = 0;
  d->freeze = 0;
  d->tap_blocks = 0;
  d->tap_gap = false;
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
        if (strcmp(item, "seed") && strcmp(item, "freeze") && FindView(item) < 0) SetOne(d, item, eq + 1);
      }
    }
    if (!end) break;
    s = end + 1;
  }
  d->freeze_released = false;   // the host re-reads everything after loading a state
  d->seed_mode_changed = false;
  d->delay_view = false;
  SnapKnobs(d);
  UpdateViews(d);
  for (int i = 0; i < VIEW_LAST; ++i) d->reported[i] = -1;
}

void SetParam(void* instance, const char* key, const char* val) {
  Droplets* d = static_cast<Droplets*>(instance);
  if (!strcmp(key, "state")) {
    LoadState(d, val);
    return;
  }
  SetOne(d, key, val);
  UpdateViews(d);
}

// ---- readouts (plain ASCII: the MPC's own fonts draw them) -----------------

int Text(char* buf, int len, const char* s) {
  return snprintf(buf, len, "%s", s);
}

int Time(char* buf, int len, const char* before, double seconds) {
  if (seconds < 0.01) return snprintf(buf, len, "%s%.1f ms", before, seconds * 1000.0);
  if (seconds < 0.9995) return snprintf(buf, len, "%s%.0f ms", before, seconds * 1000.0);
  return snprintf(buf, len, "%s%.2f s", before, seconds);
}

int DensityDisplay(const Droplets* d, char* buf, int len) {
  const float x = Pot(d->knob[K_DENSITY]);
  const int view = d->view[VIEW_DENSITY];
  // In delay mode the module reads Density through a hysteresis; show the time it will actually use.
  const bool rebuilding = d->quality != d->active_quality || d->mono != d->active_mono;
  const float held = Held(rebuilding ? 0.0f : d->processor.delay_density_held(), x);
  if (view == 2) {          // delay mode: the base delay time
    const float rate = kRate[d->quality];
    const float longest = static_cast<float>(kMaxDelaySamples[d->quality] * (d->mono ? 2 : 1));
    float samples = longest * stmlib::SemitonesToRatio(-fabsf(held - 0.5f) * 216.0f);
    if (samples < 68.0f) samples = 68.0f;
    return Time(buf, len, "", samples / rate);
  }
  if (view == 3) {          // delay mode: a ratio of the clock
    static const char* const kRatioNames[22] = {
      "1/16", "1/16", "1/8", "1/8", "1/4", "1/4", "1/2", "1/2", "1", "1",
      "1", "1", "1/2", "1/3", "1/4", "1/6", "1/8", "1/10", "1/12", "1/16", "1/16", "1/16"
    };
    float r = held * 20.0f;
    int i = static_cast<int>(r);
    float f = r - i;
    f = Clamp((f - 0.5f) * (held < 0.5f ? 4.0f : 1.5f) + 0.5f, 0.0f, 1.0f);
    if (f >= 0.5f) ++i;
    return snprintf(buf, len, "clock x %s", kRatioNames[i > 21 ? 21 : i]);
  }
  if (view == 1) {          // grains, latched, with a signal on Seed
    if (x < 0.48f) {
      static const int kDivisionRatios[8] = { 1, 2, 3, 4, 6, 8, 12, 16 };
      int i = static_cast<int>(x * 2.15f * 8.0f);
      return snprintf(buf, len, "div %d", kDivisionRatios[i > 7 ? 7 : i]);
    }
    float c = (x - 0.52f) * 2.15f;
    if (c <= 0.0f) return Text(buf, len, "off");
    c = Clamp(c * c, 0.0f, 1.0f);
    return snprintf(buf, len, "chance %.0f %%", c * 100.0f);
  }
  if (x >= 0.48f && x <= 0.52f) return Text(buf, len, d->seed_mode == SEED_LATCHED ? "off" : "taps");
  const bool random = x > 0.5f;
  const float hz = (random ? 0.5f : 1.0f) * 130.81278f
      * stmlib::SemitonesToRatio(-(random ? 1.0f - x : x) * 192.0f);
  return snprintf(buf, len, hz < 1.0f ? "%s %.2f/s" : (hz < 10.0f ? "%s %.1f/s" : "%s %.0f/s"),
                  random ? "random" : "steady", hz);
}

int KnobDisplay(const Droplets* d, int k, char* buf, int len) {
  const float v = d->knob[k];
  const int r = static_cast<int>(lrintf(v));
  if (k >= K_ATT_DENSITY && k <= K_ATT_REVERB) return snprintf(buf, len, r ? "%+d %%" : "%d %%", r);
  switch (k) {
    case K_DENSITY:
      return DensityDisplay(d, buf, len);
    case K_TIME: {
      if (!d->delay_view) return snprintf(buf, len, "%d %% back", r);
      if (d->freeze) return snprintf(buf, len, "slice %d %%", r);
      float m = Clamp(Pot(v) * 1.005f * 15.0f + 1.0f, 1.0f, 16.0f);
      int i = static_cast<int>(m);
      if (Clamp(0.5f + 8.0f * (m - i - 0.5f), 0.0f, 1.0f) >= 0.5f) ++i;
      return snprintf(buf, len, "x %d", i > 16 ? 16 : i);
    }
    case K_PITCH: {
      const float st = PitchLaw(Pot(v));
      if (fabsf(st) < 0.005f) return Text(buf, len, "0 st");
      return snprintf(buf, len, "%+.2f st", st);
    }
    case K_SIZE: {
      if (d->delay_view) return Text(buf, len, "delay");
      const float x = Pot(v);
      const bool reverse = x < 0.3333333f;
      float shortness = reverse ? x * 3.0f * (2.0f - x * 3.0f) : 1.0f - 1.5f * (x - 0.3333333f);
      shortness = 1.025f * shortness;
      if (shortness > 1.0f) shortness = 1.0f;
      return Time(buf, len, reverse ? "rev " : "", 4.0f * stmlib::SemitonesToRatio(shortness * -108.0f));
    }
    case K_INPUT:
    case K_OUTPUT:
      if (v <= -59.95f) return Text(buf, len, "Off");
      return snprintf(buf, len, fabsf(v) < 0.05f ? "0.0 dB" : "%+.1f dB", fabsf(v) < 0.05f ? 0.0f : v);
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
  const Droplets* d = static_cast<const Droplets*>(instance);
  if (len < 2) return 0;
  if (!strcmp(key, "state")) {
    SaveState(d, buf, len);
    return static_cast<int>(strlen(buf));
  }
  int k = FindKnob(key);
  if (k >= 0) return snprintf(buf, len, "%.6g", d->knob[k]);
  const int view = FindView(key);
  if (view >= 0) return Text(buf, len, kViewNames[d->view[view]]);
  if (!strcmp(key, "seed_mode")) return Text(buf, len, kSeedModeNames[d->seed_mode]);
  if (!strcmp(key, "quality")) return Text(buf, len, kQualityNames[d->quality]);
  if (!strcmp(key, "channels")) return Text(buf, len, kChannelNames[d->mono]);
  if (!strcmp(key, "freeze")) return Text(buf, len, kOffOn[d->freeze]);
  if (!strcmp(key, "seed")) return Text(buf, len, kOffOn[d->tap_blocks > 0]);
  // for the tests
  if (!strcmp(key, "underruns")) return snprintf(buf, len, "%ld", d->underruns);
  if (!strcmp(key, "frozen")) return Text(buf, len, kOffOn[d->frozen]);
  if (!strcmp(key, "seed_gates")) return snprintf(buf, len, "%ld", d->grain_gates);

  const char* suffix = strstr(key, "_display");
  if (suffix && !suffix[8]) {
    char base[48];
    const size_t n = static_cast<size_t>(suffix - key);
    if (n >= sizeof base) return 0;
    memcpy(base, key, n);
    base[n] = 0;
    k = FindKnob(base);
    if (k >= 0) return KnobDisplay(d, k, buf, len);
    int i;
    const char* f;
    if (!LfoKey(base, &i, &f)) return 0;
    if (!strcmp(f, "speed")) return SpeedDisplay(d->lfo[i], buf, len);
    if (!strcmp(f, "amount")) return snprintf(buf, len, "%d %%", static_cast<int>(lrintf(d->lfo[i].amount)));
    return 0;
  }

  int i;
  const char* f;
  if (!LfoKey(key, &i, &f)) return 0;
  const Lfo& l = d->lfo[i];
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
  Droplets* d = static_cast<Droplets*>(instance);
  if (bpm > 1.0 && bpm < 1000.0) d->bpm = static_cast<float>(bpm);
  d->playing = playing != 0;
  if (playing && ppq >= 0.0 && ppq < 1e12) {
    // The output already queued is heard first, so the next block is heard this far past ppq.
    const rs_t& out = d->rs_out[d->active_quality];
    const double ahead = (out.len - out.pos) / kRate[d->active_quality];
    d->song_beats = ppq + ahead * d->bpm / 60.0;
  } else {
    d->song_beats = -1.0;
  }
}

const mpc_engine_t kEngine = { Create, Destroy, Midi, SetParam, GetParam, Render, Process, SongPos };

}  // namespace

extern "C" const mpc_engine_t* mpc_engine(void) {
  return &kEngine;
}

// The wrapper asks once per block which parameters the engine changed on its own.
extern "C" int mpc_engine_changed(void* instance, char* key, int len) {
  Droplets* d = static_cast<Droplets*>(instance);
  if (d->freeze_released) {
    d->freeze_released = false;
    snprintf(key, len, "freeze");
    return 1;
  }
  if (d->seed_mode_changed) {
    d->seed_mode_changed = false;
    snprintf(key, len, "seed_mode");
    return 1;
  }
  for (int i = 0; i < VIEW_LAST; ++i) {
    if (d->view[i] != d->reported[i]) {
      d->reported[i] = d->view[i];
      snprintf(key, len, "%s", kViewKeys[i]);
      return 1;
    }
  }
  return 0;
}


// ---- Mac: the plug-in's entry points -------------------------------------------

#include "droplets_api.h"

extern "C" {
void* droplets_create(double host_rate) { return CreateAt(host_rate); }
void droplets_destroy(void* h) { Destroy(h); }
void droplets_midi(void* h, const uint8_t* msg, int len) { Midi(h, msg, len); }
void droplets_set(void* h, const char* key, const char* val) { SetParam(h, key, val); }
int droplets_get(void* h, const char* key, char* buf, int len) { return GetParam(h, key, buf, len); }
void droplets_process(void* h, const float* il, const float* ir, float* ol, float* orr, int frames) { ProcessFloat(h, il, ir, ol, orr, frames); }
void droplets_process_i16(void* h, const int16_t* in, int16_t* out, int frames) { Process(h, in, out, frames); }
void droplets_song_pos(void* h, double ppq, double bpm, int playing) { SongPos(h, ppq, bpm, playing, 0); }
int droplets_changed(void* h, char* key, int len) { return mpc_engine_changed(h, key, len); }
int droplets_note(void* h) { return static_cast<Droplets*>(h)->note; }
float droplets_density_held(void* h) {
  const Droplets* d = static_cast<const Droplets*>(h);
  return d->quality != d->active_quality || d->mono != d->active_mono ? -1.0f : d->processor.delay_density_held();
}
long droplets_underruns(void* h) { return static_cast<Droplets*>(h)->underruns; }
long droplets_midi_seeds(void* h) { return static_cast<Droplets*>(h)->midi_seeds; }
long droplets_seed_gates(void* h) { return static_cast<Droplets*>(h)->grain_gates; }
// Worn Cassette's wow and flutter is a delay that wanders between about 0 and 5 ms; its middle is added.
double droplets_latency_seconds(int quality) { return kPrefillSeconds + (quality == 3 ? 0.0025 : 0.0); }
}
