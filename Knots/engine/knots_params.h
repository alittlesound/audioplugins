// Knots: the parameter keys, option lists and speed tables shared by the engine and its tests.
// tools/gen_params.py writes params.json to match; tests/behaviour_test.py checks the two agree.
#ifndef KNOTS_PARAMS_H_
#define KNOTS_PARAMS_H_

namespace knots {

// Parameters that are numbers (turned by knobs).
enum Knob {
  K_TIMBRE, K_COLOR, K_ATT_TIMBRE, K_ATT_COLOR, K_ATT_MODEL, K_FM, K_COARSE, K_FINE, K_VELOCITY, K_VOLUME,
  K_ENV_FM, K_ENV_TIMBRE, K_ENV_COLOR,
  K_DECAY_START,            // Mac version: where LFOs on Decay start their sweep
  K_LAST
};

struct KnobSpec {
  const char* key;
  float min, max, def;
  bool integer;
};

static const KnobSpec kKnobs[K_LAST] = {
  { "timbre", 0, 100, 50, false },
  { "color", 0, 100, 50, false },
  { "att_timbre", -100, 100, 0, false },    // the module's Modulation attenuverter
  { "att_color", -100, 100, 0, false },
  { "att_model", -100, 100, 0, false },
  { "fm", -100, 100, 0, false },            // the module's FM attenuverter
  { "coarse", -48, 48, 0, true },           // semitones: four octaves each way
  { "fine", -100, 100, 0, false },          // one semitone each way
  { "velocity", 0, 100, 0, false },         // 0 = every note at the same level, like the module
  { "volume", -60, 6, 0, false },
  { "env_fm", 0, 15, 0, true },             // the module's envelope-to-FM, -Timbre and -Color settings
  { "env_timbre", 0, 15, 0, true },
  { "env_color", 0, 15, 0, true },
  { "decay_start", 0, 15, 0, true },        // a Decay step
};

// Parameters that choose from a list.
enum Choice {
  C_MODEL, C_VOICES, C_ATTACK, C_DECAY, C_TRIG_DELAY, C_LEVEL, C_TRIG, C_NEWNOTE, C_BITS, C_RATE, C_DRIFT,
  C_SIGNATURE, C_OCTAVE, C_SCALE, C_ROOT, C_RANGE, C_FLATTEN,
  C_LAST
};

static const int kNumModels = 48;
static const int kSecretModel = 47;          // the module's hidden one
static const int kLastSwept = 46;            // the last model an LFO on "Model" reaches, as META mode did

static const char* const kModelNames[kNumModels] = {
  "Classic synth saw", "Morphing waveform", "Saw and square", "Wavefolder", "Buzz", "Square with sub",
  "Saw with sub", "Square hard sync", "Saw hard sync", "Triple saw", "Triple square", "Triple triangle",
  "Triple sine", "Triple ring mod", "Saw swarm", "Saw comb", "Circuit-bent toy", "Filter wave: low-pass",
  "Filter wave: peak", "Filter wave: band-pass", "Filter wave: high-pass", "VOSIM formant", "Vowel", "Vowel FOF",
  "Harmonics", "FM", "Feedback FM", "Chaotic FM", "Plucked string", "Bowed string", "Reed", "Flute",
  "Struck bell", "Struck drum", "Kick drum", "Cymbal", "Snare drum", "Wavetables", "Wave map", "Wave line",
  "Four-note waves", "Filtered noise", "Twin-peak noise", "Clocked noise", "Granular cloud", "Particle noise",
  "Digital modem", "Secret: Morse code"
};

// Struck and plucked sounds die away by themselves. In "Key gate" level they are left to ring after the key is
// let go, as they do on the module.
static inline bool RingsOut(int model) {
  return model == 28 || model == 32 || model == 33 || model == 34 || model == 36;
}

// What the Timbre and Color knobs do, per model.
static const char* const kTimbreHints[kNumModels] = {
  "notch width", "triangle to saw to pulse", "phase / pulse width", "fold amount", "sine to comb",
  "pulse width", "wave shape", "sync interval", "sync interval", "osc 2 interval", "osc 2 interval",
  "osc 2 interval", "osc 2 interval", "osc 2 interval", "detune", "comb pitch", "clock rate", "cutoff",
  "cutoff", "cutoff", "cutoff", "formant 1", "vowel a to u", "vowel a to u", "spectrum centre", "FM amount",
  "FM amount", "FM amount", "damping", "bow friction", "air pressure", "air pressure", "damping", "damping",
  "decay", "filter cutoff", "tone", "position", "map left to right", "position", "wave", "resonance",
  "resonance", "loop length", "density", "density", "bit rate", "Morse speed"
};
static const char* const kColorHints[kNumModels] = {
  "notch depth / polarity", "tone / grit", "saw to square", "sine to triangle", "detune",
  "sub level / octave", "sub level / octave", "oscillator mix", "oscillator mix", "osc 3 interval",
  "osc 3 interval", "osc 3 interval", "osc 3 interval", "osc 3 interval", "high-pass", "feedback",
  "bit glitches", "saw to square to tri", "saw to square to tri", "saw to square to tri",
  "saw to square to tri", "formant 2", "formant shift", "formant shift", "spectrum shape", "FM ratio",
  "FM ratio", "FM ratio", "pluck position", "bow position", "geometry", "geometry", "inharmonicity",
  "brightness", "brightness", "tone to noise", "snappiness", "which table", "map down to up", "smoothing",
  "chord", "low to high-pass", "peak spacing", "levels", "pitch scatter", "pitch scatter", "data byte", "static"
};

static const char* const kVoiceNames[] = { "1", "2", "3", "4" };
static const int kMaxVoices = 4;

// Envelope settings 0..15 with the time each one takes (one envelope step every 0.25 ms).
static const char* const kTimeNames[] = {
  "0 \xC2\xB7 0.8 ms", "1 \xC2\xB7 2.6 ms", "2 \xC2\xB7 7.1 ms", "3 \xC2\xB7 17 ms", "4 \xC2\xB7 35 ms",
  "5 \xC2\xB7 68 ms", "6 \xC2\xB7 124 ms", "7 \xC2\xB7 212 ms", "8 \xC2\xB7 346 ms", "9 \xC2\xB7 543 ms",
  "10 \xC2\xB7 0.8 s", "11 \xC2\xB7 1.2 s", "12 \xC2\xB7 1.8 s", "13 \xC2\xB7 2.5 s", "14 \xC2\xB7 3.4 s",
  "15 \xC2\xB7 4.6 s"
};
static const char* const kDelayNames[] = { "None", "125 \xC2\xB5s", "250 \xC2\xB5s", "500 \xC2\xB5s", "1 ms",
                                           "2 ms", "4 ms" };
static const char* const kLevelNames[] = { "Key gate", "Envelope" };
static const char* const kTrigNames[] = { "Notes", "Auto" };
static const char* const kNewNoteNames[] = { "Strike again", "Slur" };
static const char* const kBitsNames[] = { "2 bit", "3 bit", "4 bit", "6 bit", "8 bit", "12 bit", "16 bit" };
static const char* const kRateNames[] = { "4 kHz", "8 kHz", "16 kHz", "24 kHz", "32 kHz", "48 kHz", "96 kHz" };
static const char* const kAmountNames[] = { "Off", "1", "2", "3", "Full" };
// (not bare numbers: the screen tools would take "0" as an option's name where its position is meant)
static const char* const kOctaveNames[] = { "-2 oct", "-1 oct", "0 oct", "+1 oct", "+2 oct" };
static const char* const kScaleNames[] = {
  "Off", "Semitones", "Ionian (major)", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Aeolian (minor)",
  "Locrian", "Blues major", "Blues minor", "Pentatonic major", "Pentatonic minor", "Folk", "Japanese",
  "Gamelan", "Gypsy", "Arabian", "Flamenco", "Whole tone", "Pythagorean", "Quarter tone Eb", "Quarter tone E",
  "Quarter tone Ea", "Bhairav", "Gunakri", "Marwa", "Shree", "Purvi", "Bilawal", "Yaman", "Kafi",
  "Bhimpalasree", "Darbari", "Rageshree", "Khamaj", "Mimal", "Parameshwari", "Rangeshwari", "Gangeshwari",
  "Kameshwari", "Pa Kafi", "Natbhairav", "Malkauns", "Bairagi", "B Todi", "Chandradeep", "Kaushik Todi",
  "Jogeshwari"
};
static const int kNumScales = 49;
static const char* const kRootNames[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
static const char* const kRangeNames[] = { "Normal", "440 Hz", "LFO" };
static const char* const kOffOn[] = { "Off", "On" };

struct ChoiceSpec {
  const char* key;
  const char* const* names;
  int count, def;
};

static const ChoiceSpec kChoices[C_LAST] = {
  { "model", kModelNames, kNumModels, 0 },
  { "voices", kVoiceNames, kMaxVoices, 0 },
  { "attack", kTimeNames, 16, 0 },
  { "decay", kTimeNames, 16, 5 },
  { "trig_delay", kDelayNames, 7, 1 },
  { "level", kLevelNames, 2, 0 },
  { "trig", kTrigNames, 2, 0 },
  { "newnote", kNewNoteNames, 2, 0 },
  { "bits", kBitsNames, 7, 6 },
  { "rate", kRateNames, 7, 6 },
  { "drift", kAmountNames, 5, 0 },
  { "signature", kAmountNames, 5, 0 },
  { "octave", kOctaveNames, 5, 2 },
  { "scale", kScaleNames, kNumScales, 0 },
  { "root", kRootNames, 12, 0 },
  { "range", kRangeNames, 3, 0 },
  { "flatten", kOffOn, 2, 0 },
};

enum { LEVEL_GATE, LEVEL_ENVELOPE };
enum { RANGE_NORMAL, RANGE_440, RANGE_LFO };

// LFO destinations, in drop-down order. DEST_NONE = unassigned. Decay is new in the Mac version (added last, so
// the MPC version's choices keep their numbers).
enum Destination { DEST_NONE, DEST_FM, DEST_TIMBRE, DEST_COLOR, DEST_MODEL, DEST_TRIGGER, DEST_DECAY, DEST_LAST };
static const char* const kDestNames[DEST_LAST] = { "None", "FM (Pitch)", "Timbre", "Color", "Model", "Trigger",
                                                   "Decay" };
// LFOs on Decay: while any LFO is aimed at it, the envelope's decay sweeps upward from the "decay_start" step, and
// each LFO adds up to Amount x 15 steps as its wave goes from bottom to top (the Decay knob is not used meanwhile).
// Each step is 8 entries of the module's 128-entry envelope table, so the sweep also reaches the entries between.
static const float kDecayModSteps = 15.0f;

enum Shape { SHAPE_SINE, SHAPE_TRIANGLE, SHAPE_SQUARE, SHAPE_SAW, SHAPE_SH, SHAPE_LAST };
static const char* const kShapeNames[SHAPE_LAST] = { "Sine", "Triangle", "Square", "Saw", "S&H" };

enum Mode { MODE_FREE, MODE_SYNC, MODE_AUDIO, MODE_LAST };
static const char* const kLfoModeNames[MODE_LAST] = { "Free", "Sync", "Audio" };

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

// Audio mode with Pitch Follow: LFO frequency as a multiple of the played note.
static const float kRatios[] = {
  0.125f, 0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f
};
static const int kNumRatios = sizeof(kRatios) / sizeof(kRatios[0]);

static const float kFreeMinHz = 0.02f, kFreeMaxHz = 30.0f;
static const float kAudioMinHz = 20.0f, kAudioMaxHz = 1000.0f;

static const float kDefaultLfoSpeed = 50.0f;    // 0.77 Hz, 1/4 when synced, x 2.00 when following
static const float kDefaultLfoAmount = 50.0f;

}  // namespace knots

#endif  // KNOTS_PARAMS_H_
