// Mist: the parameter keys, option lists and speed tables shared by the engine and its tests.
// tools/gen_params.py writes params.json in the same order; tests/behaviour_test.py checks the two agree.
#ifndef MIST_PARAMS_H_
#define MIST_PARAMS_H_

namespace mist {

// The first nine are the modulatable sound controls, in destination order; their attenuverters follow in
// the same order.
enum Knob {
  K_POSITION, K_SIZE, K_PITCH, K_DENSITY, K_TEXTURE, K_DRYWET, K_SPREAD, K_FEEDBACK, K_REVERB,
  K_ATT_POSITION, K_ATT_SIZE, K_ATT_PITCH, K_ATT_DENSITY, K_ATT_TEXTURE, K_ATT_DRYWET, K_ATT_SPREAD,
  K_ATT_FEEDBACK, K_ATT_REVERB,
  K_INPUT, K_ROOT,
  K_LAST
};
static const int kNumSound = 9;

struct KnobSpec {
  const char* key;
  float min, max, def;
  bool integer;
};

static const KnobSpec kKnobs[K_LAST] = {
  { "position", 0, 100, 30, false },
  { "size", 0, 100, 60, false },
  { "pitch", 0, 100, 50, false },       // the original knob: 50 = no transposition, ends = -24 / +24 st
  { "density", 0, 100, 75, false },
  { "texture", 0, 100, 55, false },
  { "drywet", 0, 100, 50, false },
  { "spread", 0, 100, 40, false },
  { "feedback", 0, 100, 25, false },
  { "reverb", 0, 100, 30, false },
  { "att_position", -100, 100, 0, false },
  { "att_size", -100, 100, 0, false },
  { "att_pitch", -100, 100, 0, false },
  { "att_density", -100, 100, 0, false },
  { "att_texture", -100, 100, 0, false },
  { "att_drywet", -100, 100, 0, false },
  { "att_spread", -100, 100, 0, false },
  { "att_feedback", -100, 100, 0, false },
  { "att_reverb", -100, 100, 0, false },
  { "input", -60, 18, 0, false },
  { "root", 24, 84, 60, true },         // MIDI note; the MPC calls 60 "C3"
};

static const char* const kModeNames[] = { "Granular", "Stretch", "Looping Delay", "Spectral" };
static const int kNumModes = 4;

static const char* const kQualityNames[] = { "Stereo 1 s", "Mono 2 s", "Stereo lo-fi 4 s", "Mono lo-fi 8 s" };
static const int kNumQualities = 4;

static const char* const kOffOn[] = { "Off", "On" };

// LFO destinations, in drop-down order. DEST_NONE = unassigned. DEST_POSITION..DEST_REVERB match the
// first nine knobs; Freeze and Trigger are the module's two gate inputs.
enum Destination {
  DEST_NONE, DEST_POSITION, DEST_SIZE, DEST_PITCH, DEST_DENSITY, DEST_TEXTURE, DEST_DRYWET, DEST_SPREAD,
  DEST_FEEDBACK, DEST_REVERB, DEST_FREEZE, DEST_TRIGGER,
  DEST_LAST
};
static const char* const kDestNames[DEST_LAST] = {
  "None", "Position", "Size", "Pitch", "Density", "Texture", "Dry / Wet", "Spread", "Feedback", "Reverb",
  "Freeze", "Trigger"
};

enum Shape { SHAPE_SINE, SHAPE_TRIANGLE, SHAPE_SQUARE, SHAPE_SAW, SHAPE_SH, SHAPE_LAST };
static const char* const kShapeNames[SHAPE_LAST] = { "Sine", "Triangle", "Square", "Saw", "S&H" };

enum Mode { MODE_FREE, MODE_SYNC, MODE_AUDIO, MODE_LAST };
static const char* const kLfoModeNames[MODE_LAST] = { "Free", "Sync", "Audio" };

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

}  // namespace mist

#endif  // MIST_PARAMS_H_
