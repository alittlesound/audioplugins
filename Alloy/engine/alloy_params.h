// Alloy: the parameter keys, option lists and speed tables shared by the engine and its tests.
// tools/gen_params.py writes params.json to match; tests/behaviour_test.py checks the two agree.
#ifndef ALLOY_PARAMS_H_
#define ALLOY_PARAMS_H_

namespace alloy {

// The first ten are the controls that have an attenuverter, in destination order; their attenuverters follow
// in the same order.
enum Knob {
  K_BOW_TIMBRE, K_FLOW, K_BLOW_TIMBRE, K_MALLET, K_STRIKE_TIMBRE, K_GEOMETRY, K_BRIGHTNESS, K_DAMPING,
  K_POSITION, K_SPACE,
  K_ATT_BOW_TIMBRE, K_ATT_FLOW, K_ATT_BLOW_TIMBRE, K_ATT_MALLET, K_ATT_STRIKE_TIMBRE, K_ATT_GEOMETRY,
  K_ATT_BRIGHTNESS, K_ATT_DAMPING, K_ATT_POSITION, K_ATT_SPACE,
  K_FM, K_CONTOUR, K_BOW, K_BLOW, K_STRIKE, K_COARSE, K_FINE, K_STRENGTH, K_VELOCITY, K_VOLUME,
  K_LAST
};
static const int kNumSound = 10;

struct KnobSpec {
  const char* key;
  float min, max, def;
  bool integer;
};

static const KnobSpec kKnobs[K_LAST] = {
  { "bow_timbre", 0, 100, 50, false },
  { "flow", 0, 100, 50, false },
  { "blow_timbre", 0, 100, 50, false },
  { "mallet", 0, 100, 50, false },
  { "strike_timbre", 0, 100, 50, false },
  { "geometry", 0, 100, 25, false },
  { "brightness", 0, 100, 55, false },
  { "damping", 0, 100, 60, false },
  { "position", 0, 100, 30, false },
  { "space", 0, 100, 55, false },
  { "att_bow_timbre", -100, 100, 0, false },
  { "att_flow", -100, 100, 0, false },
  { "att_blow_timbre", -100, 100, 0, false },
  { "att_mallet", -100, 100, 0, false },
  { "att_strike_timbre", -100, 100, 0, false },
  { "att_geometry", -100, 100, 0, false },
  { "att_brightness", -100, 100, 0, false },
  { "att_damping", -100, 100, 0, false },
  { "att_position", -100, 100, 0, false },
  { "att_space", -100, 100, 0, false },
  { "fm", -100, 100, 0, false },            // the attenuverter of the FM input
  { "contour", 0, 100, 50, false },
  { "bow", 0, 100, 0, false },
  { "blow", 0, 100, 0, false },
  { "strike", 0, 100, 80, false },
  { "coarse", -30, 30, 0, true },           // semitones: the original five-octave knob
  { "fine", -100, 100, 0, false },          // -2 .. +2 semitones, finer around the centre
  { "strength", 0, 100, 50, false },        // the module's Strength input: 50 = 0 dB, ends = -15 / +15 dB
  { "velocity", 0, 100, 50, false },        // how far key velocity moves Strength
  { "volume", -60, 6, 0, false },
};

static const char* const kModelNames[] = { "Modal", "String", "Sympathetic Strings", "Dark Voice" };
static const int kNumModels = 4;
static const int kDarkVoice = 3;

static const char* const kNewNoteNames[] = { "Strike again", "Slur" };

static const char* const kOffOn[] = { "Off", "On" };

// LFO destinations, in drop-down order. DEST_NONE = unassigned. DEST_BOW_TIMBRE..DEST_SPACE match the first
// ten knobs; FM is the module's second pitch input, Strength and Play its other two inputs.
enum Destination {
  DEST_NONE, DEST_FM, DEST_BOW_TIMBRE, DEST_FLOW, DEST_BLOW_TIMBRE, DEST_MALLET, DEST_STRIKE_TIMBRE,
  DEST_GEOMETRY, DEST_BRIGHTNESS, DEST_DAMPING, DEST_POSITION, DEST_SPACE, DEST_STRENGTH, DEST_PLAY,
  DEST_LAST
};
static const char* const kDestNames[DEST_LAST] = {
  "None", "FM (Pitch)", "Bow Timbre", "Flow", "Blow Timbre", "Mallet", "Strike Timbre", "Geometry",
  "Brightness", "Damping", "Position", "Space", "Strength", "Play"
};

enum Shape { SHAPE_SINE, SHAPE_TRIANGLE, SHAPE_SQUARE, SHAPE_SAW, SHAPE_SH, SHAPE_LAST };
static const char* const kShapeNames[SHAPE_LAST] = { "Sine", "Triangle", "Square", "Saw", "S&H" };

enum Mode { MODE_FREE, MODE_SYNC, MODE_AUDIO, MODE_LAST };
static const char* const kLfoModeNames[MODE_LAST] = { "Free", "Sync", "Audio" };

static const int kNumLfos = 16;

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

// Audio mode with Pitch Follow: LFO frequency as a multiple of the played note.
static const float kRatios[] = {
  0.125f, 0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f
};
static const int kNumRatios = sizeof(kRatios) / sizeof(kRatios[0]);

static const float kFreeMinHz = 0.02f, kFreeMaxHz = 30.0f;
static const float kAudioMinHz = 20.0f, kAudioMaxHz = 1000.0f;

static const float kDefaultLfoSpeed = 50.0f;    // 0.77 Hz, 1/4 when synced, x 2.00 when following
static const float kDefaultLfoAmount = 50.0f;

}  // namespace alloy

#endif  // ALLOY_PARAMS_H_
