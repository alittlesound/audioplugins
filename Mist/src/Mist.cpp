// Mist - granular texture effect plug-in (iPlug2)
// SPDX-License-Identifier: MIT
#include "Mist.h"
#include "IPlug_include_in_plug_src.h"
#include "mist_api.h"
#include <cmath>
#include <cstring>
#include <limits>
#if IPLUG_EDITOR
#include "ui/BuildUI.h"
#endif

using namespace mistplug;

Mist::Mist(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mRng(std::random_device{}())
{
  // Knobs and lists: ranges, defaults, names and value texts are the MPC version's.
  static const char* const kKnobNames[K_LAST] = {
    "Position", "Size", "Pitch", "Density", "Texture", "Dry Wet", "Spread", "Feedback", "Reverb",
    "Position Atten", "Size Atten", "Pitch Atten", "Density Atten", "Texture Atten", "Dry Wet Atten", "Spread Atten",
    "Feedback Atten", "Reverb Atten", "Input Level", "Root Note" };
  for (int k = 0; k < K_LAST; k++) {
    const KnobSpec& s = kKnobs[k];
    IParam* p = GetParam(KnobParam(k));
    if (s.integer) p->InitInt(kKnobNames[k], (int)s.def, (int)s.min, (int)s.max);
    else p->InitDouble(kKnobNames[k], s.def, s.min, s.max, k == K_INPUT ? 0.1 : 0.01);
    p->SetDisplayFunc([k](double v, WDL_String& str) { char b[32]; KnobText(k, v, b, sizeof b); str.Set(b); });
  }
  GetParam(kMode)->InitEnum("Mode", 0, kNumModes);
  for (int i = 0; i < kNumModes; i++) GetParam(kMode)->SetDisplayText(i, kModeNames[i]);
  GetParam(kQuality)->InitEnum("Quality", 0, kNumQualities);
  for (int i = 0; i < kNumQualities; i++) GetParam(kQuality)->SetDisplayText(i, kQualityNames[i]);
  GetParam(kFreeze)->InitBool("Freeze", false, "", 0, "", "Off", "On");
  GetParam(kTrig)->InitBool("Trigger", false, "", 0, "", "Off", "On");
  // MIDI: which channel sets the note Pitch Follow follows, and which fires TRIG.
  GetParam(kMidiPitch)->InitEnum("Pitch Follow MIDI Channel", 0, 17);
  GetParam(kMidiTrig)->InitEnum("Trigger MIDI Channel", 0, 18);
  GetParam(kMidiPitch)->SetDisplayText(0, "Any channel");
  GetParam(kMidiTrig)->SetDisplayText(0, "Off");
  GetParam(kMidiTrig)->SetDisplayText(1, "Any channel");
  for (int c = 1; c <= 16; c++) {
    char t[16]; snprintf(t, sizeof t, "Channel %d", c);
    GetParam(kMidiPitch)->SetDisplayText(c, t);
    GetParam(kMidiTrig)->SetDisplayText(c + 1, t);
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
  mEngine = mist_create(mRate);

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() { return MakeGraphics(*this, PLUG_WIDTH, Height(), PLUG_FPS, mScale); };
  mLayoutFunc = [&](IGraphics* g) {
    if (g->NControls()) return;   // already built; size changes are handled by IGraphics
    mistplug::ui::BuildUI(g, *this);
  };
#endif
}

Mist::~Mist() { if (mEngine) mist_destroy(mEngine); }

#if IPLUG_DSP
void Mist::OnReset()
{
  const double rate = GetSampleRate();
  if (rate > 0 && (rate != mRate || !mEngine)) {
    // A new engine at the new rate; the next block sends it every setting.
    if (mEngine) mist_destroy(mEngine);
    mRate = rate;
    mEngine = mist_create(mRate);
    mSent.fill(std::numeric_limits<double>::quiet_NaN());
  }
  // The effect's delay (its output buffer), so the DAW can line Mist's track up with the others.
  SetLatency((int)std::lround(mist_latency_seconds() * mRate));
  mNumMidi = 0;
}

void Mist::ProcessMidiMsg(const IMidiMsg& msg)
{
  if (mNumMidi < (int)mMidi.size()) mMidi[mNumMidi++] = { msg.mOffset, { msg.mStatus, msg.mData1, msg.mData2 } };
}

void Mist::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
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
    if (first && (i == kFreeze || i == kTrig) && v < 0.5) continue;   // nothing to let go yet
    char key[24], val[32];
    EngineKey(i, key, sizeof key);
    if (IsKnob(i)) snprintf(val, sizeof val, "%.6g", v);
    else snprintf(val, sizeof val, "%d", (int)std::lround(v));
    mist_set(mEngine, key, val);
  }

  const bool playing = GetTransportIsRunning();
  mist_song_pos(mEngine, playing ? GetPPQPos() : -1.0, GetTempo(), playing ? 1 : 0);

  // On a mono track the one input feeds both sides.
  const bool stereoIn = NInChansConnected() > 1 || IsChannelConnected(ERoute::kInput, 1);
  sample* inL = inputs[0];
  sample* inR = stereoIn ? inputs[1] : inputs[0];

  // Process up to each MIDI message, so a note's TRIG lands where it was played.
  float il[128], ir[128], ol[128], orr[128];
  int done = 0, m = 0;
  while (done < nFrames) {
    while (m < mNumMidi && mMidi[m].offset <= done) { mist_midi(mEngine, mMidi[m].b, 3); m++; }
    int end = nFrames;
    if (m < mNumMidi && mMidi[m].offset < end) end = mMidi[m].offset;
    if (end - done > 128) end = done + 128;
    const int n = end - done;
    for (int i = 0; i < n; i++) { il[i] = (float)inL[done + i]; ir[i] = (float)inR[done + i]; }
    mist_process(mEngine, il, ir, ol, orr, n);
    for (int i = 0; i < n; i++) { outputs[0][done + i] = ol[i]; outputs[1][done + i] = orr[i]; }
    done = end;
  }
  while (m < mNumMidi) { mist_midi(mEngine, mMidi[m].b, 3); m++; }
  mNumMidi = 0;

  // What the panel shows of the engine: the MIDI note followed, and FREEZE let go when the buffer changed.
  mNote = mist_note(mEngine);
  if (mSent[kFreeze] > 0.5 && !mist_freeze(mEngine)) mFreezeDropped = true;
}
#endif

void Mist::OnIdle()
{
  if (mFreezeDropped.exchange(false) && GetParam(kFreeze)->Bool()) SetParamFromUI(kFreeze, 0.);
}

// ---------------------------------------------------------------- state
// Saved with the project: every parameter, then the window settings. FREEZE and TRIG are not restored (as on the
// MPC): the buffer starts empty, so a frozen one would hold silence.
bool Mist::SerializeState(IByteChunk& chunk) const
{
  const int version = 1;
  chunk.Put(&version);
  if (!SerializeParams(chunk)) return false;
  const int drawer = mDrawerOpen ? 1 : 0;
  chunk.Put(&drawer);
  chunk.Put(&mScale);
  return true;
}

int Mist::UnserializeState(const IByteChunk& chunk, int pos)
{
  int version = 0;
  pos = chunk.Get(&version, pos);
  if (pos < 0 || version != 1) return -1;
  pos = UnserializeParams(chunk, pos);
  if (pos < 0) return pos;
  GetParam(kFreeze)->Set(0.);
  GetParam(kTrig)->Set(0.);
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

void Mist::OnRestoreState()
{
  IEditorDelegate::OnRestoreState();
  ApplySize();
}

// ---------------------------------------------------------------- editor actions
void Mist::SetParamFromUI(int idx, double value)
{
  const double n = GetParam(idx)->ToNormalized(value);
  BeginInformHostOfParamChangeFromUI(idx);
  SetParameterValue(idx, n);
  EndInformHostOfParamChangeFromUI(idx);
  SendParameterValueFromDelegate(idx, n, true);
}

void Mist::RandomizeKnobs()
{
  SetParamFromUI(KnobParam(K_POSITION), Uniform(0, 100));
  SetParamFromUI(KnobParam(K_SIZE), Uniform(10, 100));
  SetParamFromUI(KnobParam(K_PITCH), Uniform(0, 1) < 0.5 ? 50. : Uniform(20, 80));
  SetParamFromUI(KnobParam(K_DENSITY), Uniform(0, 100));
  SetParamFromUI(KnobParam(K_TEXTURE), Uniform(0, 100));
  SetParamFromUI(KnobParam(K_DRYWET), Uniform(40, 100));
  SetParamFromUI(KnobParam(K_SPREAD), Uniform(0, 100));
  SetParamFromUI(KnobParam(K_FEEDBACK), Uniform(0, 70));    // more runs away
  SetParamFromUI(KnobParam(K_REVERB), Uniform(0, 70));
  SetParamFromUI(kMode, (double)Pick(0, kNumModes - 1));
}

void Mist::RandomizeLfo(int l)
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

void Mist::RandomizeLfos()
{
  for (int l = 0; l < kNumLfos; l++) RandomizeLfo(l);
}

void Mist::RandomizeAll()
{
  RandomizeKnobs();
  RandomizeLfos();
  // The attenuverters let the LFOs through (an LFO on a knob does nothing while its attenuverter is at 0).
  for (int k = K_ATT_POSITION; k <= K_ATT_REVERB; k++)
    SetParamFromUI(KnobParam(k), k == K_ATT_PITCH ? Uniform(-30, 30) : Uniform(-70, 70));
}

void Mist::SetScale(float scale)
{
  mScale = scale;
  ApplySize();
}

void Mist::SetDrawerOpen(bool open)
{
  mDrawerOpen = open;
  ApplySize();
}

void Mist::ApplySize()
{
#if IPLUG_EDITOR
  if (IGraphics* g = GetUI()) {
    mistplug::ui::ShowDrawer(g, mDrawerOpen);
    g->Resize(PLUG_WIDTH, Height(), mScale);
  }
#endif
}
