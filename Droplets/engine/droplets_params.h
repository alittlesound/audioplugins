// Droplets: the parameter keys, option lists and speed tables shared by the engine and its tests.
// tools/gen_params.py writes params.json in the same order; tests/behaviour_test.py checks the two agree.
#ifndef DROPLETS_PARAMS_H_
#define DROPLETS_PARAMS_H_

namespace droplets {

// The first eight are the modulatable sound controls, in destination order; their attenuverters follow in
// the same order.
enum Knob {
  K_DENSITY, K_TIME, K_PITCH, K_SIZE, K_SHAPE, K_FEEDBACK, K_DRYWET, K_REVERB,
  K_ATT_DENSITY, K_ATT_TIME, K_ATT_PITCH, K_ATT_SIZE, K_ATT_SHAPE, K_ATT_FEEDBACK, K_ATT_DRYWET, K_ATT_REVERB,
  K_INPUT, K_OUTPUT, K_ROOT,
  K_LAST
};
static const int kNumSound = 8;

struct KnobSpec {
  const char* key;
  float min, max, def;
  bool integer;
};

static const KnobSpec kKnobs[K_LAST] = {
  { "density", 0, 100, 30, false },     // 50 = off, either side = faster
  { "time", 0, 100, 12, false },
  { "pitch", 0, 100, 50, false },       // the original knob: 50 = no transposition, ends = -24 / +24 st
  { "size", 0, 100, 65, false },
  { "shape", 0, 100, 70, false },
  { "feedback", 0, 100, 20, false },
  { "drywet", 0, 100, 50, false },
  { "reverb", 0, 100, 30, false },
  { "att_density", -100, 100, 0, false },
  { "att_time", -100, 100, 0, false },
  { "att_pitch", -100, 100, 0, false },
  { "att_size", -100, 100, 0, false },
  { "att_shape", -100, 100, 0, false },
  { "att_feedback", -100, 100, 0, false },
  { "att_drywet", -100, 100, 0, false },
  { "att_reverb", -100, 100, 0, false },
  { "input", -60, 18, 0, false },
  { "output", -60, 12, 0, false },
  { "root", 24, 84, 60, true },         // MIDI note; the MPC calls 60 "C3"
};

static const char* const kSeedModeNames[] = { "Latched", "Gated" };
enum SeedMode { SEED_LATCHED, SEED_GATED };

// In screen order. The module's own numbering runs the other way (see kMedia in the engine).
static const char* const kQualityNames[] = { "Hi-Fi", "Cool Digital", "Warm Tape", "Worn Cassette" };
static const int kNumQualities = 4;

static const char* const kChannelNames[] = { "Stereo", "Mono" };

static const char* const kOffOn[] = { "Off", "On" };

// What the screen's labels depend on (parameters the engine sets itself).
enum View { VIEW_MODE, VIEW_DENSITY, VIEW_ATT_TIME, VIEW_ATT_PITCH, VIEW_ATT_SIZE, VIEW_ATT_SHAPE, VIEW_LAST };
static const char* const kViewKeys[VIEW_LAST] = {
  "view", "view_density", "view_att_time", "view_att_pitch", "view_att_size", "view_att_shape"
};
static const int kViewOptions[VIEW_LAST] = { 2, 4, 4, 4, 4, 4 };
static const char* const kViewNames[] = { "A", "B", "C", "D" };

// LFO destinations, in drop-down order. DEST_NONE = unassigned. DEST_DENSITY..DEST_REVERB match the first
// eight knobs; Seed and Freeze are the module's two gate inputs.
enum Destination {
  DEST_NONE, DEST_DENSITY, DEST_TIME, DEST_PITCH, DEST_SIZE, DEST_SHAPE, DEST_FEEDBACK, DEST_DRYWET,
  DEST_REVERB, DEST_SEED, DEST_FREEZE,
  DEST_LAST
};
static const char* const kDestNames[DEST_LAST] = {
  "None", "Density", "Time", "Pitch", "Size", "Shape", "Feedback", "Dry / Wet", "Reverb", "Seed", "Freeze"
};

enum Shape { SHAPE_SINE, SHAPE_TRIANGLE, SHAPE_SQUARE, SHAPE_SAW, SHAPE_SH, SHAPE_LAST };
static const char* const kShapeNames[] = { "Sine", "Triangle", "Square", "Saw", "S&H" };

enum LfoMode { MODE_FREE, MODE_SYNC, MODE_AUDIO, MODE_LAST };
static const char* const kLfoModeNames[] = { "Free", "Sync", "Audio" };

static const int kNumLfos = 12;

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

// Audio mode with Pitch Follow: LFO frequency as a multiple of the Root note.
static const float kRatios[] = {
  0.125f, 0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f
};
static const int kNumRatios = sizeof(kRatios) / sizeof(kRatios[0]);

static const float kFreeMinHz = 0.02f, kFreeMaxHz = 30.0f;
static const float kAudioMinHz = 20.0f, kAudioMaxHz = 1000.0f;

static const float kDefaultLfoSpeed = 50.0f;    // 0.77 Hz, 1/4 when synced, x 2.00 when following
static const float kDefaultLfoAmount = 50.0f;

}  // namespace droplets

#endif  // DROPLETS_PARAMS_H_
