// Droplets - granular processor and multi-tap delay effect plug-in (iPlug2)
// SPDX-License-Identifier: MIT
#include "Droplets.h"
#include "IPlug_include_in_plug_src.h"
#include "droplets_api.h"
#include <cmath>
#include <cstring>
#include <limits>
#if IPLUG_EDITOR
#include "ui/BuildUI.h"
#endif

using namespace dropletsplug;

Droplets::Droplets(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mRng(std::random_device{}())
{
  // Knobs and lists: ranges, defaults, names and value texts are the MPC version's.
  static const char* const kKnobNames[K_LAST] = {
    "Density", "Time", "Pitch", "Size", "Shape", "Feedback", "Dry Wet", "Reverb",
    "Density LFO Depth", "Time Atten", "Pitch Atten", "Size Atten", "Shape Atten", "Feedback LFO Depth",
    "Dry Wet LFO Depth", "Reverb LFO Depth", "Input Level", "Output Level", "Root Note" };
  for (int k = 0; k < K_LAST; k++) {
    const KnobSpec& s = kKnobs[k];
    IParam* p = GetParam(KnobParam(k));
    if (s.integer) p->InitInt(kKnobNames[k], (int)s.def, (int)s.min, (int)s.max);
    else p->InitDouble(kKnobNames[k], s.def, s.min, s.max, (k == K_INPUT || k == K_OUTPUT) ? 0.1 : 0.01);
    // The host shows the plain view (grains, nothing patched); the panel draws the labels as they are.
    p->SetDisplayFunc([k](double v, WDL_String& str) { char b[32]; KnobText(k, v, Views(), b, sizeof b); str.Set(b); });
  }
  GetParam(kSeedMode)->InitEnum("Seed Mode", SEED_LATCHED, 2);
  for (int i = 0; i < 2; i++) GetParam(kSeedMode)->SetDisplayText(i, kSeedModeNames[i]);
  GetParam(kQuality)->InitEnum("Quality", 0, kNumQualities);
  for (int i = 0; i < kNumQualities; i++) GetParam(kQuality)->SetDisplayText(i, kQualityNames[i]);
  GetParam(kChannels)->InitEnum("Buffer", 0, 2);
  for (int i = 0; i < 2; i++) GetParam(kChannels)->SetDisplayText(i, kChannelNames[i]);
  GetParam(kFreeze)->InitBool("Freeze", false, "", 0, "", "Off", "On");
  GetParam(kSeed)->InitBool("Seed", false, "", 0, "", "Off", "On");
  // MIDI: which channel sets the note Pitch Follow follows, and which plays the SEED input.
  GetParam(kMidiPitch)->InitEnum("Pitch Follow MIDI Channel", 0, 17);
  GetParam(kMidiSeed)->InitEnum("Seed MIDI Channel", 0, 18);
  GetParam(kMidiPitch)->SetDisplayText(0, "Any channel");
  GetParam(kMidiSeed)->SetDisplayText(0, "Off");
  GetParam(kMidiSeed)->SetDisplayText(1, "Any channel");
  for (int c = 1; c <= 16; c++) {
    char t[16]; snprintf(t, sizeof t, "Channel %d", c);
    GetParam(kMidiPitch)->SetDisplayText(c, t);
    GetParam(kMidiSeed)->SetDisplayText(c + 1, t);
  }

  for (int l = 0; l < kNumLfos; l++) {
    char name[48];
    auto nm = [&](const char* what) { snprintf(name, sizeof name, "LFO %d %s", l + 1, what); return name; };
    IParam* d = GetParam(LfoParam(l, kLfoDest));
    d->InitEnum(nm("Destination"), DEST_NONE, DEST_LAST);
    for (int i = 0; i < DEST_LAST; i++) d->SetDisplayText(i, kDestNames[i]);
    IParam* s = GetParam(LfoParam(l, kLfoShape));
    s->InitEnum(nm("Shape"), SHAPE_SINE, SHAPE_LAST);
    for (int i = 0; i < SHAPE_LAST; i++) s->SetDisplayText(i, kShapeNames[i]);
    IParam* m = GetParam(LfoParam(l, kLfoMode));
    m->InitEnum(nm("Mode"), MODE_FREE, MODE_LAST);
    for (int i = 0; i < MODE_LAST; i++) m->SetDisplayText(i, kLfoModeNames[i]);
    GetParam(LfoParam(l, kLfoFollow))->InitBool(nm("Pitch Follow"), false, "", 0, "", "Off", "On");
    IParam* sp = GetParam(LfoParam(l, kLfoSpeed));
    sp->InitDouble(nm("Speed"), kDefaultLfoSpeed, 0., 100., 0.01);
    sp->SetDisplayFunc([this, l](double v, WDL_String& str) {
      char b[32];
      SpeedText(v, GetParam(LfoParam(l, kLfoMode))->Int(), GetParam(LfoParam(l, kLfoFollow))->Bool(), b, sizeof b);
      str.Set(b);
    });
    IParam* a = GetParam(LfoParam(l, kLfoAmount));
    a->InitDouble(nm("Amount"), kDefaultLfoAmount, 0., 100., 0.01);
    a->SetDisplayFunc([](double v, WDL_String& str) { char b[16]; snprintf(b, sizeof b, "%d %%", (int)std::lround(v)); str.Set(b); });
  }
  // Each destination's LFOs can be switched off from the drawer bar (their settings stay).
  for (int d = 1; d < DEST_LAST; d++) {
    char name[48]; snprintf(name, sizeof name, "LFOs to %s", kDestNames[d]);
    GetParam(DestOnParam(d))->InitBool(name, true, "", 0, "", "Off", "On");
  }

  mSent.fill(std::numeric_limits<double>::quiet_NaN());
  mEngine = droplets_create(mRate);

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() { return MakeGraphics(*this, PLUG_WIDTH, Height(), PLUG_FPS, mScale); };
  mLayoutFunc = [&](IGraphics* g) {
    if (g->NControls()) return;   // already built; size changes are handled by IGraphics
    dropletsplug::ui::BuildUI(g, *this);
  };
#endif
}

Droplets::~Droplets() { if (mEngine) droplets_destroy(mEngine); }

#if IPLUG_DSP
void Droplets::OnReset()
{
  const double rate = GetSampleRate();
  if (rate > 0 && (rate != mRate || !mEngine)) {
    // A new engine at the new rate; the next block sends it every setting.
    if (mEngine) droplets_destroy(mEngine);
    mRate = rate;
    mEngine = droplets_create(mRate);
    mSent.fill(std::numeric_limits<double>::quiet_NaN());
  }
  // The effect's delay (its output buffer), so the DAW can line Droplets's track up with the others.
  SetLatency((int)std::lround(droplets_latency_seconds(GetParam(kQuality)->Int()) * mRate));
  mLatencyQuality = GetParam(kQuality)->Int();
  mNumMidi = 0;
}

void Droplets::ProcessMidiMsg(const IMidiMsg& msg)
{
  if (mNumMidi < (int)mMidi.size()) mMidi[mNumMidi++] = { msg.mOffset, { msg.mStatus, msg.mData1, msg.mData2 } };
}

void Droplets::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  if (!mEngine) {
    for (int c = 0; c < 2; c++) std::memset(outputs[c], 0, sizeof(sample) * (size_t)nFrames);
    return;
  }
  // Settings that changed since the last block.
  for (int i = 0; i < kDestOnFirst; i++) {
    double v = GetParam(i)->Value();
    if (IsLfoDest(i)) {   // an LFO whose destination is switched off goes to the engine as "None"
      const int d = (int)std::lround(v);
      if (d > 0 && d < DEST_LAST && !GetParam(DestOnParam(d))->Bool()) v = 0.;
    }
    if (v == mSent[i]) continue;
    const bool first = std::isnan(mSent[i]);
    mSent[i] = v;
    if (first && (i == kFreeze || i == kSeed) && v < 0.5) continue;   // nothing to let go yet
    char key[24], val[32];
    EngineKey(i, key, sizeof key);
    if (IsKnob(i)) snprintf(val, sizeof val, "%.6g", v);
    else snprintf(val, sizeof val, "%d", (int)std::lround(v));
    droplets_set(mEngine, key, val);
  }

  const bool playing = GetTransportIsRunning();
  droplets_song_pos(mEngine, playing ? GetPPQPos() : -1.0, GetTempo(), playing ? 1 : 0);

  // On a mono track the one input feeds both sides.
  const bool stereoIn = NInChansConnected() > 1 || IsChannelConnected(ERoute::kInput, 1);
  sample* inL = inputs[0];
  sample* inR = stereoIn ? inputs[1] : inputs[0];

  // Worn Cassette's tape delay adds to the effect's delay: tell the host when the quality changes.
  if (GetParam(kQuality)->Int() != mLatencyQuality) {
    mLatencyQuality = GetParam(kQuality)->Int();
    SetLatency((int)std::lround(droplets_latency_seconds(mLatencyQuality) * mRate));
  }

  // Process up to each MIDI message, so a note's SEED lands where it was played.
  float il[128], ir[128], ol[128], orr[128];
  int done = 0, m = 0;
  while (done < nFrames) {
    while (m < mNumMidi && mMidi[m].offset <= done) { droplets_midi(mEngine, mMidi[m].b, 3); m++; }
    int end = nFrames;
    if (m < mNumMidi && mMidi[m].offset < end) end = mMidi[m].offset;
    if (end - done > 128) end = done + 128;
    const int n = end - done;
    for (int i = 0; i < n; i++) { il[i] = (float)inL[done + i]; ir[i] = (float)inR[done + i]; }
    droplets_process(mEngine, il, ir, ol, orr, n);
    for (int i = 0; i < n; i++) { outputs[0][done + i] = ol[i]; outputs[1][done + i] = orr[i]; }
    done = end;
  }
  while (m < mNumMidi) { droplets_midi(mEngine, mMidi[m].b, 3); m++; }
  mNumMidi = 0;

  // What the panel shows of the engine: the MIDI note followed, where delay mode holds Density, and the settings the
  // engine changed itself (FREEZE let go when the buffer changed; SEED pressed while latched lets go of the latch).
  mNote = droplets_note(mEngine);
  mHeld = droplets_density_held(mEngine);
  char key[32];
  while (droplets_changed(mEngine, key, sizeof key)) {
    if (!strcmp(key, "freeze")) { mFreezeDropped = true; mSent[kFreeze] = 0.; }
    else if (!strcmp(key, "seed_mode")) { mSeedUnlatched = true; mSent[kSeedMode] = SEED_GATED; }
  }
}
#endif

void Droplets::OnIdle()
{
  if (mFreezeDropped.exchange(false) && GetParam(kFreeze)->Bool()) SetParamFromUI(kFreeze, 0.);
  if (mSeedUnlatched.exchange(false) && GetParam(kSeedMode)->Int() != SEED_GATED) SetParamFromUI(kSeedMode, SEED_GATED);
}

// ---------------------------------------------------------------- state
// Saved with the project: every parameter, then the window settings. FREEZE and SEED are not restored (as on the
// MPC): the buffer starts empty, so a frozen one would hold silence.
bool Droplets::SerializeState(IByteChunk& chunk) const
{
  const int version = 1;
  chunk.Put(&version);
  if (!SerializeParams(chunk)) return false;
  const int drawer = mDrawerOpen ? 1 : 0;
  chunk.Put(&drawer);
  chunk.Put(&mScale);
  return true;
}

int Droplets::UnserializeState(const IByteChunk& chunk, int pos)
{
  int version = 0;
  pos = chunk.Get(&version, pos);
  if (pos < 0 || version != 1) return -1;
  pos = UnserializeParams(chunk, pos);
  if (pos < 0) return pos;
  GetParam(kFreeze)->Set(0.);
  GetParam(kSeed)->Set(0.);
  int drawer = 0;
  float scale = 0.75f;
  const int p2 = chunk.Get(&drawer, pos);
  if (p2 >= 0) { pos = p2; const int p3 = chunk.Get(&scale, pos); if (p3 >= 0) pos = p3; }
  mDrawerOpen = drawer != 0;
  static const float kOk[4] = { 0.5625f, 0.75f, 1.125f, 1.5f };
  mScale = 0.75f;
  for (float k : kOk) if (std::fabs(scale - k) < 0.01f) mScale = k;
  return pos;
}

void Droplets::OnRestoreState()
{
  IEditorDelegate::OnRestoreState();
  ApplySize();
}

// ---------------------------------------------------------------- editor actions
void Droplets::SetParamFromUI(int idx, double value)
{
  const double n = GetParam(idx)->ToNormalized(value);
  BeginInformHostOfParamChangeFromUI(idx);
  SetParameterValue(idx, n);
  EndInformHostOfParamChangeFromUI(idx);
  SendParameterValueFromDelegate(idx, n, true);
}

void Droplets::RandomizeLfo(int l)
{
  SetParamFromUI(LfoParam(l, kLfoDest), (double)Pick(1, DEST_LAST - 1));
  SetParamFromUI(LfoParam(l, kLfoShape), (double)Pick(0, SHAPE_LAST - 1));
  // Mostly slow LFOs: audio rate one time in six.
  const int r = Pick(0, 5);
  const int mode = r == 0 ? MODE_AUDIO : (r < 3 ? MODE_SYNC : MODE_FREE);
  SetParamFromUI(LfoParam(l, kLfoMode), mode);
  SetParamFromUI(LfoParam(l, kLfoFollow), mode == MODE_AUDIO && Uniform(0, 1) < 0.5 ? 1 : 0);
  SetParamFromUI(LfoParam(l, kLfoSpeed), Uniform(0, 100));
  SetParamFromUI(LfoParam(l, kLfoAmount), Uniform(10, 100));
}

void Droplets::RandomizeLfos()
{
  for (int l = 0; l < kNumLfos; l++) RandomizeLfo(l);
}

void Droplets::RandomizeAll()
{
  // The sound: kept musical (delay mode one time in six, Pitch on its notches, Feedback and Reverb short of running away).
  SetParamFromUI(KnobParam(K_DENSITY), Uniform(0, 100));
  SetParamFromUI(KnobParam(K_TIME), Uniform(0, 100));
  static const double kNotches[] = { 50, 50, 50, 84.7, 15.3, 93.1, 6.9, 76.4, 68.1 };   // 0, +/-7, +/-12, +4, +3 st
  SetParamFromUI(KnobParam(K_PITCH), kNotches[Pick(0, 8)]);
  SetParamFromUI(KnobParam(K_SIZE), Pick(0, 5) == 0 ? 100. : Uniform(5, 95));
  SetParamFromUI(KnobParam(K_SHAPE), Uniform(0, 100));
  SetParamFromUI(KnobParam(K_FEEDBACK), Uniform(0, 60));
  SetParamFromUI(KnobParam(K_DRYWET), Uniform(40, 100));
  SetParamFromUI(KnobParam(K_REVERB), Uniform(0, 60));
  RandomizeLfos();
  // The attenuverters: modest, so that randomness (no LFO) and LFO depth stay musical; Pitch's least.
  for (int k = K_ATT_DENSITY; k <= K_ATT_REVERB; k++)
    SetParamFromUI(KnobParam(k), k == K_ATT_PITCH ? Uniform(-25, 25) : Uniform(-60, 60));
}

Views Droplets::CurrentViews()
{
  Views v;
  // The module enters delay mode above 0.99 on the Size knob and leaves it below 0.98.
  mDelayView = Pot((float)GetParam(KnobParam(K_SIZE))->Value()) > (mDelayView ? 0.98f : 0.99f);
  v.delay = mDelayView;
  for (int l = 0; l < kNumLfos; l++) {
    const int d = GetParam(LfoParam(l, kLfoDest))->Int();
    if (d > 0 && d < DEST_LAST && GetParam(DestOnParam(d))->Bool()) v.patched[d] = true;
  }
  if (GetParam(kMidiSeed)->Int() != 0) v.patched[DEST_SEED] = true;
  v.latched = GetParam(kSeedMode)->Int() == SEED_LATCHED;
  v.density = v.delay ? (v.latched && !v.patched[DEST_SEED] ? 2 : 3) : (v.latched && v.patched[DEST_SEED] ? 1 : 0);
  v.frozen = GetParam(kFreeze)->Bool();
  v.quality = GetParam(kQuality)->Int();
  v.mono = GetParam(kChannels)->Int() != 0;
  v.held = mHeld.load();
  return v;
}

void Droplets::SetScale(float scale)
{
  mScale = scale;
  ApplySize();
}

void Droplets::SetDrawerOpen(bool open)
{
  mDrawerOpen = open;
  ApplySize();
}

void Droplets::ApplySize()
{
#if IPLUG_EDITOR
  if (IGraphics* g = GetUI()) {
    dropletsplug::ui::ShowDrawer(g, mDrawerOpen);
    g->Resize(PLUG_WIDTH, Height(), mScale);
  }
#endif
}
