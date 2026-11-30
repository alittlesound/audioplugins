// Halo: a MIDI-played resonator instrument, built on the resonator of an open-source Eurorack module by
// Emilie Gillet (MIT license, rings/ and stmlib/). The DSP runs at its native 48 kHz in blocks of 24
// samples and is converted to the output rate. This file adds what the hardware's panel, CV inputs and
// patch cables did: knobs, attenuverters, eight LFOs, and MIDI notes as strikes.
//
// MODIFIED for the Mac plug-in (2026-11-30), from the MPC version in alittlesound/akaiplugins: the output
// rate is chosen at creation (the MPC's was fixed at 44.1 kHz) and Render() has a float twin with no 16-bit
// rounding. The sound-making code is unchanged; tests/compare_mpc.cc checks that the two versions give
// identical 16-bit output at 44.1 kHz.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rings/dsp/part.h"

extern "C" {
#include "engine.h"
}
#include "resample.h"

#include "halo_params.h"
#include "lfo.h"

namespace {

using namespace halo;

const int kBlock = rings::kMaxBlockSize;           // 24
const float kDspRate = rings::kSampleRate;         // 48000
const float kBlockSeconds = kBlock / kDspRate;     // 0.5 ms
// Notes that arrive together are struck this many blocks apart, so each lands on its own voice with its
// own pitch (the module ignores strikes closer than 10 ms; 5 ms keeps chords tight).
const int kStrikeGap = 10;
const int kQueueSize = 16;
const float kBendRange = 2.0f;                     // semitones
const float kSmoothing = 0.02f;                    // knob smoothing per block, about 25 ms
const int kRootOffset = 42;                        // the module's Frequency knob at noon, as a MIDI note

struct NoteEvent { uint8_t note, velocity; };

struct Halo {
  rings::Part part;
  uint16_t reverb_buffer[32768];
  rs_t rs;

  float knob[K_LAST];       // as set
  float smooth[K_LAST];     // as used
  int model, voices;        // option indices
  Lfo lfo[kNumLfos];

  NoteEvent queue[kQueueSize];
  int queue_head, queue_count;
  int blocks_since_strike;
  int note;                 // latest struck note
  float bend;               // semitones
  float gain;               // output gain at the end of the last block
  float chord_value;
  int chord;
  bool active;              // false until the first note: silent

  float bpm;
  bool playing;
  double song_beats;        // position of the next block to render, < 0 when unknown
};

float Clamp(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

void ResetResonator(Halo* h) {
  memset(static_cast<void*>(&h->part), 0, sizeof h->part);   // the hardware starts with zeroed memory
  memset(h->reverb_buffer, 0, sizeof h->reverb_buffer);
  h->part.Init(h->reverb_buffer);
  if (kVoiceCounts[h->voices] != 1) h->part.set_polyphony(kVoiceCounts[h->voices]);
  h->part.set_model(static_cast<rings::ResonatorModel>(h->model));
  h->queue_head = h->queue_count = 0;
  h->blocks_since_strike = kStrikeGap;
  h->active = false;
}

void SnapKnobs(Halo* h) {
  for (int i = 0; i < K_LAST; ++i) h->smooth[i] = h->knob[i];
  h->gain = h->knob[K_VOLUME] <= -59.95f ? 0.0f : powf(10.0f, h->knob[K_VOLUME] / 20.0f);
}

// One block of the DSP: modulation, a possible strike, the resonator, output gain.
void RenderBlock(Halo* h) {
  for (int i = 0; i < K_LAST; ++i) {
    h->smooth[i] += kSmoothing * (h->knob[i] - h->smooth[i]);
  }

  // A queued note is struck once the previous strike is far enough behind.
  bool strike = false;
  float velocity = 1.0f;
  if (h->blocks_since_strike < kStrikeGap) ++h->blocks_since_strike;
  if (h->queue_count && h->blocks_since_strike >= kStrikeGap) {
    const NoteEvent e = h->queue[h->queue_head];
    h->queue_head = (h->queue_head + 1) % kQueueSize;
    --h->queue_count;
    h->note = e.note;
    velocity = e.velocity / 127.0f;
    strike = true;
    h->blocks_since_strike = 0;
    h->active = true;
  }

  // Modulation. LFOs stack: every LFO aimed at a destination adds to it.
  const float transpose = h->knob[K_FREQUENCY] + h->smooth[K_FINE] * 0.01f + h->bend;
  const float note_hz = 440.0f * powf(2.0f, (h->note + transpose - 69.0f) / 12.0f);
  float sum[DEST_LAST] = { 0.0f };
  for (int i = 0; i < kNumLfos; ++i) {
    Lfo& l = h->lfo[i];
    l.Step(kBlockSeconds, note_hz, h->bpm, h->playing ? h->song_beats : -1.0);
    sum[l.dest] += l.value * l.amount * 0.01f;
  }
  if (h->playing && h->song_beats >= 0.0) {
    h->song_beats += kBlockSeconds * h->bpm / 60.0f;
  }

  // Attenuverters, with the original knob laws (fine control around the centre).
  const float a_f = h->smooth[K_ATT_FREQUENCY] * 0.01f;
  const float depth_f = a_f * fabsf(a_f * a_f * a_f) * 48.0f;       // semitones
  float value[DEST_LAST];
  for (int d = DEST_STRUCTURE; d <= DEST_POSITION; ++d) {
    const int k = K_STRUCTURE + (d - DEST_STRUCTURE);
    const float a = h->smooth[K_ATT_STRUCTURE + (d - DEST_STRUCTURE)] * 0.01f;
    value[d] = Clamp(h->smooth[k] * 0.01f + sum[d] * a * fabsf(a), 0.0f, 1.0f);
  }
  if (!h->active) {
    return;
  }

  rings::Patch patch;
  patch.structure = Clamp(value[DEST_STRUCTURE], 0.0f, 0.9995f);
  patch.brightness = value[DEST_BRIGHTNESS];
  // Damping indexes a table whose last entry is at 1.0, and the interpolation also reads the entry after it.
  patch.damping = Clamp(value[DEST_DAMPING], 0.0f, 0.9995f);
  patch.position = value[DEST_POSITION];

  // Chord selection follows Structure, with the original hysteresis.
  const float chord = value[DEST_STRUCTURE] * (rings::kNumChords - 1);
  const float hysteresis = chord - h->chord_value > 0.0f ? -0.1f : 0.1f;
  h->chord_value = static_cast<float>(static_cast<int>(chord + hysteresis + 0.5f));
  h->chord = static_cast<int>(Clamp(h->chord_value, 0.0f, rings::kNumChords - 1.0f));

  rings::PerformanceState ps;
  ps.strum = strike;
  ps.internal_exciter = true;
  ps.internal_strum = false;
  ps.internal_note = false;
  ps.tonic = kRootOffset + h->knob[K_FREQUENCY] + h->smooth[K_FINE] * 0.01f;
  ps.note = static_cast<float>(h->note - kRootOffset);
  ps.fm = Clamp(sum[DEST_FREQUENCY] * depth_f, -48.0f, 48.0f) + h->bend;
  ps.chord = h->chord;

  if (strike) {
    const float sens = h->knob[K_VELOCITY] * 0.01f;
    h->part.set_strike_gain(h->knob[K_STRIKE] * 0.01f * (1.0f - sens + sens * velocity));
  }

  float in[kBlock], out[kBlock], aux[kBlock];
  memset(in, 0, sizeof in);
  h->part.Process(ps, patch, in, out, aux, kBlock);

  const float target = h->smooth[K_VOLUME] <= -59.95f ? 0.0f : powf(10.0f, h->smooth[K_VOLUME] / 20.0f);
  float g = h->gain;
  const float step = (target - g) / kBlock;
  bool finite = true;
  for (int i = 0; i < kBlock; ++i) {
    g += step;
    out[i] *= g;
    aux[i] *= g;
    if (!(fabsf(out[i]) < 1000.0f) || !(fabsf(aux[i]) < 1000.0f)) finite = false;
  }
  h->gain = target;
  if (!finite) {        // never seen in testing; recover rather than stay broken
    ResetResonator(h);
    return;
  }
  rs_push(&h->rs, out, aux, kBlock);
}

// The Mac plug-in's output: float, any length, at the rate given to CreateAt(). Same blocks and converter as
// Render() below, without the 16-bit rounding.
void RenderFloat(void* instance, float* out_l, float* out_r, int frames) {
  Halo* h = static_cast<Halo*>(instance);
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    while (rs_need(&h->rs, n) > 0) {
      const int before = h->rs.len;
      RenderBlock(h);
      if (h->rs.len == before) rs_push(&h->rs, NULL, NULL, kBlock);   // silent block
    }
    const int got = rs_pull(&h->rs, out_l, out_r, n);
    for (int i = got; i < n; ++i) out_l[i] = out_r[i] = 0.0f;
    out_l += n;
    out_r += n;
    frames -= n;
  }
}

void Render(void* instance, int16_t* out_lr, int frames) {
  Halo* h = static_cast<Halo*>(instance);
  float l[128], r[128];
  while (frames > 0) {
    const int n = frames > 128 ? 128 : frames;
    while (rs_need(&h->rs, n) > 0) {
      const int before = h->rs.len;
      RenderBlock(h);
      if (h->rs.len == before) rs_push(&h->rs, NULL, NULL, kBlock);   // silent block
    }
    const int got = rs_pull(&h->rs, l, r, n);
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

void* CreateAt(double out_rate) {
  Halo* h = static_cast<Halo*>(calloc(1, sizeof(Halo)));
  if (!h) return NULL;
  if (!rs_init(&h->rs, kDspRate, out_rate)) {
    free(h);
    return NULL;
  }
  for (int i = 0; i < K_LAST; ++i) h->knob[i] = kKnobs[i].def;
  for (int i = 0; i < kNumLfos; ++i) h->lfo[i].Init(0x1234567u * (i + 1) + 99u);
  h->note = 60;
  h->bpm = 120.0f;
  h->song_beats = -1.0;
  SnapKnobs(h);
  ResetResonator(h);
  return h;
}

void* Create(const char*) {
  return CreateAt(44100.0);
}

void Destroy(void* instance) {
  Halo* h = static_cast<Halo*>(instance);
  rs_free(&h->rs);
  free(h);
}

void Midi(void* instance, const uint8_t* msg, int len) {
  Halo* h = static_cast<Halo*>(instance);
  if (len < 3) return;
  const int status = msg[0] & 0xF0;
  const int a = msg[1] & 127, b = msg[2] & 127;
  if (status == 0x90 && b > 0) {
    if (h->queue_count == kQueueSize) {      // drop the oldest
      h->queue_head = (h->queue_head + 1) % kQueueSize;
      --h->queue_count;
    }
    NoteEvent& e = h->queue[(h->queue_head + h->queue_count) % kQueueSize];
    e.note = static_cast<uint8_t>(a);
    e.velocity = static_cast<uint8_t>(b);
    ++h->queue_count;
  } else if (status == 0xE0) {
    h->bend = (((b << 7) | a) - 8192) / 8192.0f * kBendRange;
  } else if (status == 0xB0 && a == 120) {   // All Sound Off
    ResetResonator(h);
  }
  // Note-off does nothing: a struck note rings for as long as Damping lets it.
}

// ---- parameters -----------------------------------------------------------

int OptionIndex(const char* value, int count) {
  const int i = static_cast<int>(lrint(atof(value)));
  return i < 0 ? 0 : (i >= count ? count - 1 : i);
}

// "lfo3_speed" -> LFO 2 (0-based) and "speed"; false for other keys.
bool LfoKey(const char* key, int* index, const char** field) {
  if (strncmp(key, "lfo", 3) || key[3] < '1' || key[3] > '0' + kNumLfos || key[4] != '_') return false;
  *index = key[3] - '1';
  *field = key + 5;
  return true;
}

int FindKnob(const char* key) {
  for (int i = 0; i < K_LAST; ++i) {
    if (!strcmp(key, kKnobs[i].key)) return i;
  }
  return -1;
}

void SetOne(Halo* h, const char* key, const char* val) {
  const int k = FindKnob(key);
  if (k >= 0) {
    float v = static_cast<float>(atof(val));
    if (!(v == v)) return;
    v = Clamp(v, kKnobs[k].min, kKnobs[k].max);
    h->knob[k] = kKnobs[k].integer ? static_cast<float>(lrintf(v)) : v;
    return;
  }
  if (!strcmp(key, "model")) {
    h->model = OptionIndex(val, kNumModels);
    h->part.set_model(static_cast<rings::ResonatorModel>(h->model));
    return;
  }
  if (!strcmp(key, "voices")) {
    const int v = OptionIndex(val, kNumVoiceOptions);
    if (v != h->voices) {                  // set_polyphony() restarts the resonators every time
      h->voices = v;
      h->part.set_polyphony(kVoiceCounts[v]);
    }
    return;
  }
  int i;
  const char* f;
  if (!LfoKey(key, &i, &f)) return;
  Lfo& l = h->lfo[i];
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

const char* const kLfoFields[] = { "dest", "shape", "mode", "follow", "speed", "amount" };

void SaveState(const Halo* h, char* buf, int len) {
  int n = snprintf(buf, len, "halo1;model=%d;voices=%d;", h->model, h->voices);
  for (int i = 0; i < K_LAST && n < len; ++i) {
    n += snprintf(buf + n, len - n, "%s=%.6g;", kKnobs[i].key, h->knob[i]);
  }
  for (int i = 0; i < kNumLfos && n < len; ++i) {
    const Lfo& l = h->lfo[i];
    n += snprintf(buf + n, len - n,
                  "lfo%d_dest=%d;lfo%d_shape=%d;lfo%d_mode=%d;lfo%d_follow=%d;lfo%d_speed=%.6g;lfo%d_amount=%.6g;",
                  i + 1, l.dest, i + 1, l.shape, i + 1, l.mode, i + 1, l.follow, i + 1, l.speed, i + 1, l.amount);
  }
}

void LoadState(Halo* h, const char* s) {
  if (strncmp(s, "halo1;", 6)) return;
  // Start from the defaults, so a chunk that lacks a key does not keep the previous value.
  for (int i = 0; i < K_LAST; ++i) h->knob[i] = kKnobs[i].def;
  for (int i = 0; i < kNumLfos; ++i) h->lfo[i].Init(h->lfo[i].random);
  SetOne(h, "model", "0");
  SetOne(h, "voices", "0");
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
        SetOne(h, item, eq + 1);
      }
    }
    if (!end) break;
    s = end + 1;
  }
  SnapKnobs(h);
}

void SetParam(void* instance, const char* key, const char* val) {
  Halo* h = static_cast<Halo*>(instance);
  if (!strcmp(key, "state")) LoadState(h, val);
  else SetOne(h, key, val);
}

int Text(char* buf, int len, const char* s) {
  return snprintf(buf, len, "%s", s);
}

int KnobDisplay(const Halo* h, int k, char* buf, int len) {
  const float v = h->knob[k];
  const int r = static_cast<int>(lrintf(v));
  switch (k) {
    case K_FREQUENCY:
      return snprintf(buf, len, r ? "%+d st" : "%d st", r);
    case K_FINE:
      return snprintf(buf, len, r ? "%+d ct" : "%d ct", r);
    case K_ATT_FREQUENCY: case K_ATT_STRUCTURE: case K_ATT_BRIGHTNESS:
    case K_ATT_DAMPING: case K_ATT_POSITION:
      return snprintf(buf, len, r ? "%+d %%" : "%d %%", r);
    case K_VOLUME:
      if (v <= -59.95f) return Text(buf, len, "Off");
      return snprintf(buf, len, fabsf(v) < 0.05f ? "0.0 dB" : "%+.1f dB", v);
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
  const Halo* h = static_cast<const Halo*>(instance);
  if (len < 2) return 0;
  if (!strcmp(key, "state")) {
    SaveState(h, buf, len);
    return static_cast<int>(strlen(buf));
  }
  int k = FindKnob(key);
  if (k >= 0) return snprintf(buf, len, "%.6g", h->knob[k]);
  if (!strcmp(key, "model")) return Text(buf, len, kModelNames[h->model]);
  if (!strcmp(key, "voices")) return Text(buf, len, kVoiceNames[h->voices]);

  const char* suffix = strstr(key, "_display");
  if (suffix && !suffix[8]) {
    char base[48];
    const size_t n = static_cast<size_t>(suffix - key);
    if (n >= sizeof base) return 0;
    memcpy(base, key, n);
    base[n] = 0;
    k = FindKnob(base);
    if (k >= 0) return KnobDisplay(h, k, buf, len);
    int i;
    const char* f;
    if (!LfoKey(base, &i, &f)) return 0;
    if (!strcmp(f, "speed")) return SpeedDisplay(h->lfo[i], buf, len);
    if (!strcmp(f, "amount")) return snprintf(buf, len, "%d %%", static_cast<int>(lrintf(h->lfo[i].amount)));
    return 0;
  }

  int i;
  const char* f;
  if (!LfoKey(key, &i, &f)) return 0;
  const Lfo& l = h->lfo[i];
  if (!strcmp(f, "dest")) return Text(buf, len, kDestNames[l.dest]);
  if (!strcmp(f, "shape")) return Text(buf, len, kShapeNames[l.shape]);
  if (!strcmp(f, "mode")) return Text(buf, len, kModeNames[l.mode]);
  if (!strcmp(f, "follow")) return Text(buf, len, kFollowNames[l.follow]);
  if (!strcmp(f, "speed")) return snprintf(buf, len, "%.6g", l.speed);
  if (!strcmp(f, "amount")) return snprintf(buf, len, "%.6g", l.amount);
  if (!strcmp(f, "caption")) {
    return Text(buf, len, l.mode == MODE_SYNC ? "DIVISION"
                : (l.mode == MODE_AUDIO && l.follow ? "RATIO" : "SPEED"));
  }
  return 0;
}

void SongPos(void* instance, double ppq, double bpm, int playing, int) {
  Halo* h = static_cast<Halo*>(instance);
  if (bpm > 1.0 && bpm < 1000.0) h->bpm = static_cast<float>(bpm);
  h->playing = playing != 0;
  if (playing && ppq >= 0.0) {
    // The blocks already rendered but not yet heard put the next block this far past ppq.
    const double ahead = (h->rs.len - h->rs.pos) / kDspRate;
    h->song_beats = ppq + ahead * h->bpm / 60.0;
  } else {
    h->song_beats = -1.0;
  }
}

const mpc_engine_t kEngine = { Create, Destroy, Midi, SetParam, GetParam, Render, NULL, SongPos };

}  // namespace

extern "C" const mpc_engine_t* mpc_engine(void) {
  return &kEngine;
}

// ---- the Mac plug-in's entry points (halo_api.h) ---------------------------

#include "halo_api.h"

extern "C" {
void* halo_create(double out_rate) { return CreateAt(out_rate); }
void halo_destroy(void* h) { Destroy(h); }
void halo_midi(void* h, const uint8_t* msg, int len) { Midi(h, msg, len); }
void halo_set(void* h, const char* key, const char* val) { SetParam(h, key, val); }
int halo_get(void* h, const char* key, char* buf, int len) { return GetParam(h, key, buf, len); }
void halo_render(void* h, float* l, float* r, int frames) { RenderFloat(h, l, r, frames); }
void halo_render_i16(void* h, int16_t* lr, int frames) { Render(h, lr, frames); }
void halo_song_pos(void* h, double ppq, double bpm, int playing) { SongPos(h, ppq, bpm, playing, 0); }
}
