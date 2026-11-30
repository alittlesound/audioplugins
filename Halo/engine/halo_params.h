// Halo: the parameter keys, option lists and speed tables shared by the engine and its tests.
// tools/gen_params.py writes params.json in the same order; tests/behaviour_test.py checks the two agree.
#ifndef HALO_PARAMS_H_
#define HALO_PARAMS_H_

namespace halo {

enum Knob {
  K_FREQUENCY, K_STRUCTURE, K_BRIGHTNESS, K_DAMPING, K_POSITION,
  K_ATT_FREQUENCY, K_ATT_STRUCTURE, K_ATT_BRIGHTNESS, K_ATT_DAMPING, K_ATT_POSITION,
  K_FINE, K_VELOCITY, K_STRIKE, K_VOLUME,
  K_LAST
};

struct KnobSpec {
  const char* key;
  float min, max, def;
  bool integer;
};

static const KnobSpec kKnobs[K_LAST] = {
  { "frequency", -30, 30, 0, true },
  { "structure", 0, 100, 25, false },
  { "brightness", 0, 100, 60, false },
  { "damping", 0, 100, 60, false },
  { "position", 0, 100, 25, false },
  { "att_frequency", -100, 100, 0, false },
  { "att_structure", -100, 100, 0, false },
  { "att_brightness", -100, 100, 0, false },
  { "att_damping", -100, 100, 0, false },
  { "att_position", -100, 100, 0, false },
  { "fine", -100, 100, 0, false },
  { "velocity", 0, 100, 50, false },
  { "strike", 0, 200, 100, false },
  { "volume", -60, 6, 0, false },
};

static const char* const kModelNames[] = {
  "Modal", "Sympathetic Strings", "Inharmonic String", "FM Voice",
  "Quantized Chords", "String + Reverb"
};
static const int kNumModels = 6;

static const char* const kVoiceNames[] = { "1", "2", "4" };
static const int kVoiceCounts[] = { 1, 2, 4 };
static const int kNumVoiceOptions = 3;

// LFO destinations, in drop-down order. DEST_NONE = unassigned.
enum Destination {
  DEST_NONE, DEST_FREQUENCY, DEST_STRUCTURE, DEST_BRIGHTNESS, DEST_DAMPING, DEST_POSITION,
  DEST_LAST
};
static const char* const kDestNames[DEST_LAST] = {
  "None", "Frequency", "Structure", "Brightness", "Damping", "Position"
};

enum Shape { SHAPE_SINE, SHAPE_TRIANGLE, SHAPE_SQUARE, SHAPE_SAW, SHAPE_SH, SHAPE_LAST };
static const char* const kShapeNames[SHAPE_LAST] = { "Sine", "Triangle", "Square", "Saw", "S&H" };

enum Mode { MODE_FREE, MODE_SYNC, MODE_AUDIO, MODE_LAST };
static const char* const kModeNames[MODE_LAST] = { "Free", "Sync", "Audio" };

static const char* const kFollowNames[] = { "Off", "On" };

static const int kNumLfos = 8;

// Tempo-synced cycle lengths in quarter notes, slowest first.
struct Division { const char* name; float beats; };
static const Division kDivisions[] = {
  { "8 bars", 32.0f }, { "4 bars", 16.0f }, { "2 bars", 8.0f }, { "1 bar", 4.0f },
  { "1/2.", 3.0f }, { "1/2", 2.0f }, { "1/4.", 1.5f }, { "1/2T", 4.0f / 3.0f },
  { "1/4", 1.0f }, { "1/8.", 0.75f }, { "1/4T", 2.0f / 3.0f }, { "1/8", 0.5f },
  { "1/16.", 0.375f }, { "1/8T", 1.0f / 3.0f }, { "1/16", 0.25f }, { "1/16T", 1.0f / 6.0f },
  { "1/32", 0.125f },
};
static const int kNumDivisions = sizeof(kDivisions) / sizeof(kDivisions[0]);

// Audio mode with Pitch Follow: LFO frequency as a multiple of the latest note.
static const float kRatios[] = {
  0.125f, 0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f
};
static const int kNumRatios = sizeof(kRatios) / sizeof(kRatios[0]);

static const float kFreeMinHz = 0.02f, kFreeMaxHz = 30.0f;
static const float kAudioMinHz = 20.0f, kAudioMaxHz = 1000.0f;

static const float kDefaultLfoSpeed = 50.0f;    // 0.77 Hz, 1/4 when synced, x 2.00 when following
static const float kDefaultLfoAmount = 50.0f;

}  // namespace halo

#endif  // HALO_PARAMS_H_
