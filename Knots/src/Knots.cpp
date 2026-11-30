// Knots - digital oscillator voice plug-in (iPlug2)
// SPDX-License-Identifier: MIT
#include "Knots.h"
#include "IPlug_include_in_plug_src.h"
#include "knots_api.h"
#include <cmath>
#include <cstring>
#include <limits>
#if IPLUG_EDITOR
#include "ui/BuildUI.h"
#endif

using namespace knotsplug;

Knots::Knots(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mRng(std::random_device{}())
{
  // Knobs and lists: ranges, defaults, names and value texts are the MPC version's.
  static const char* const kKnobNames[K_LAST] = {
    "Timbre", "Color", "Timbre Atten", "Color Atten", "Model Atten", "FM Atten", "Coarse", "Fine", "Velocity",
    "Volume", "Env to Pitch", "Env to Timbre", "Env to Color" };
  for (int k = 0; k < K_LAST; k++) {
    const KnobSpec& s = kKnobs[k];
    IParam* p = GetParam(KnobParam(k));
    if (s.integer) p->InitInt(kKnobNames[k], (int)s.def, (int)s.min, (int)s.max);
    else p->InitDouble(kKnobNames[k], s.def, s.min, s.max, k == K_VOLUME ? 0.1 : 0.01);
    p->SetDisplayFunc([k](double v, WDL_String& str) { char b[32]; KnobText(k, v, b, sizeof b); str.Set(b); });
  }
  static const char* const kChoiceNames[C_LAST] = {
    "Model", "Voices", "Attack", "Decay", "Trigger Delay", "Level", "Trigger", "New Note", "Bits", "Rate", "Drift",
    "Signature", "Octave", "Scale", "Root", "Range", "Flatten" };
  for (int c = 0; c < C_LAST; c++) {
    const ChoiceSpec& s = kChoices[c];
    // Range: Normal and 440 Hz. The module's LFO range (three octaves down, no DC filter) is left out on the Mac.
    const int count = c == C_RANGE ? 2 : s.count;
    IParam* p = GetParam(ChoiceParam(c));
    p->InitEnum(kChoiceNames[c], s.def, count);
    for (int i = 0; i < count; i++) p->SetDisplayText(i, s.names[i]);
  }
  GetParam(kPlay)->InitBool("Play", false, "", 0, "", "Off", "On");
  GetParam(kHold)->InitBool("Hold", false, "", 0, "", "Off", "On");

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
  mEngine = knots_create(mRate);

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() { return MakeGraphics(*this, PLUG_WIDTH, Height(), PLUG_FPS, mScale); };
  mLayoutFunc = [&](IGraphics* g) {
    if (g->NControls()) return;   // already built; size changes are handled by IGraphics
    knotsplug::ui::BuildUI(g, *this);
  };
#endif
}

Knots::~Knots() { if (mEngine) knots_destroy(mEngine); }

#if IPLUG_DSP
void Knots::OnReset()
{
  const double rate = GetSampleRate();
  if (rate > 0 && (rate != mRate || !mEngine)) {
    // A new engine at the new rate; the next block sends it every setting.
    if (mEngine) knots_destroy(mEngine);
    mRate = rate;
    mEngine = knots_create(mRate);
    mSent.fill(std::numeric_limits<double>::quiet_NaN());
  }
  mNumMidi = 0;
}

void Knots::ProcessMidiMsg(const IMidiMsg& msg)
{
  if (mNumMidi < (int)mMidi.size()) mMidi[mNumMidi++] = { msg.mOffset, { msg.mStatus, msg.mData1, msg.mData2 } };
}

void Knots::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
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
    if (first && (i == kPlay || i == kHold) && v < 0.5) continue;   // nothing to let go yet
    char key[24], val[32];
    EngineKey(i, key, sizeof key);
    if (IsKnob(i)) snprintf(val, sizeof val, "%.6g", v);
    else snprintf(val, sizeof val, "%d", (int)std::lround(v));
    knots_set(mEngine, key, val);
  }

  const bool playing = GetTransportIsRunning();
  knots_song_pos(mEngine, playing ? GetPPQPos() : -1.0, GetTempo(), playing ? 1 : 0);

  // Render up to each MIDI message, so every note starts on its own sample.
  float l[128], r[128];
  int done = 0, m = 0;
  while (done < nFrames) {
    while (m < mNumMidi && mMidi[m].offset <= done) { knots_midi(mEngine, mMidi[m].b, 3); m++; }
    int end = nFrames;
    if (m < mNumMidi && mMidi[m].offset < end) end = mMidi[m].offset;
    if (end - done > 128) end = done + 128;
    const int n = end - done;
    knots_render(mEngine, l, r, n);
    for (int i = 0; i < n; i++) { outputs[0][done + i] = l[i]; outputs[1][done + i] = r[i]; }
    done = end;
  }
  while (m < mNumMidi) { knots_midi(mEngine, mMidi[m].b, 3); m++; }
  mNumMidi = 0;

  // What the panel shows of the engine: the model sounding, and HOLD let go by All Sound Off.
  mShown = knots_shown(mEngine);
  if (mSent[kHold] > 0.5 && !knots_hold(mEngine)) mHoldDropped = true;
}
#endif

void Knots::OnIdle()
{
  if (mHoldDropped.exchange(false) && GetParam(kHold)->Bool()) SetParamFromUI(kHold, 0.);
}

// ---------------------------------------------------------------- state
// Saved with the project: every parameter, then the window settings. PLAY and HOLD are not restored (as on the MPC):
// a project opens silent.
bool Knots::SerializeState(IByteChunk& chunk) const
{
  const int version = 1;
  chunk.Put(&version);
  if (!SerializeParams(chunk)) return false;
  const int drawer = mDrawerOpen ? 1 : 0;
  chunk.Put(&drawer);
  chunk.Put(&mScale);
  return true;
}

int Knots::UnserializeState(const IByteChunk& chunk, int pos)
{
  int version = 0;
  pos = chunk.Get(&version, pos);
  if (pos < 0 || version != 1) return -1;
  pos = UnserializeParams(chunk, pos);
  if (pos < 0) return pos;
  GetParam(kPlay)->Set(0.);
  GetParam(kHold)->Set(0.);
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

void Knots::OnRestoreState()
{
  IEditorDelegate::OnRestoreState();
  ApplySize();
}

// ---------------------------------------------------------------- editor actions
void Knots::SetParamFromUI(int idx, double value)
{
  const double n = GetParam(idx)->ToNormalized(value);
  BeginInformHostOfParamChangeFromUI(idx);
  SetParameterValue(idx, n);
  EndInformHostOfParamChangeFromUI(idx);
  SendParameterValueFromDelegate(idx, n, true);
}

void Knots::RandomizeOscillator()
{
  // Any model but the hidden Morse code one.
  SetParamFromUI(ChoiceParam(C_MODEL), (double)std::uniform_int_distribution<int>(0, kSecretModel - 1)(mRng));
  SetParamFromUI(KnobParam(K_TIMBRE), Uniform(0, 100));
  SetParamFromUI(KnobParam(K_COLOR), Uniform(0, 100));
}

void Knots::RandomizeEnvelope()
{
  SetParamFromUI(ChoiceParam(C_ATTACK), (double)std::uniform_int_distribution<int>(0, 9)(mRng));
  SetParamFromUI(ChoiceParam(C_DECAY), (double)std::uniform_int_distribution<int>(3, 15)(mRng));
  // Envelope to pitch is strong (15 is five octaves): seldom, and small.
  SetParamFromUI(KnobParam(K_ENV_FM), Uniform(0, 1) < 0.75 ? 0. : (double)std::uniform_int_distribution<int>(1, 3)(mRng));
  for (int k : { K_ENV_TIMBRE, K_ENV_COLOR })
    SetParamFromUI(KnobParam(k), Uniform(0, 1) < 0.4 ? 0. : (double)std::uniform_int_distribution<int>(1, 15)(mRng));
}

void Knots::RandomizeSetup()
{
  SetParamFromUI(ChoiceParam(C_BITS), (double)std::uniform_int_distribution<int>(2, 6)(mRng));
  SetParamFromUI(ChoiceParam(C_RATE), (double)std::uniform_int_distribution<int>(1, 6)(mRng));
  SetParamFromUI(ChoiceParam(C_DRIFT), (double)std::uniform_int_distribution<int>(0, 4)(mRng));
  SetParamFromUI(ChoiceParam(C_SIGNATURE), (double)std::uniform_int_distribution<int>(0, 4)(mRng));
}

void Knots::RandomizeLfo(int l)
{
  SetParamFromUI(LfoParam(l, kLfoDest), (double)(std::uniform_int_distribution<int>(1, DEST_LAST - 1)(mRng)));
  SetParamFromUI(LfoParam(l, kLfoShape), (double)(std::uniform_int_distribution<int>(0, SHAPE_LAST - 1)(mRng)));
  // Mostly slow LFOs: audio rate one time in six.
  const int r = std::uniform_int_distribution<int>(0, 5)(mRng);
  const int mode = r == 0 ? MODE_AUDIO : (r < 3 ? MODE_SYNC : MODE_FREE);
  SetParamFromUI(LfoParam(l, kLfoMode), mode);
  SetParamFromUI(LfoParam(l, kLfoFollow), mode == MODE_AUDIO && Uniform(0, 1) < 0.5 ? 1 : 0);
  SetParamFromUI(LfoParam(l, kLfoSpeed), Uniform(0, 100));
  SetParamFromUI(LfoParam(l, kLfoAmount), Uniform(10, 100));
}

void Knots::RandomizeLfos()
{
  for (int l = 0; l < kNumLfos; l++) RandomizeLfo(l);
}

void Knots::RandomizeAll()
{
  RandomizeOscillator();
  RandomizeEnvelope();
  RandomizeSetup();
  RandomizeLfos();
  // The depth knobs let the LFOs through (an LFO on FM, Timbre, Color or Model does nothing while its knob is at 0).
  SetParamFromUI(KnobParam(K_FM), Uniform(-30, 30));   // pitch: gentler
  for (int k : { K_ATT_TIMBRE, K_ATT_COLOR, K_ATT_MODEL }) SetParamFromUI(KnobParam(k), Uniform(-70, 70));
}

void Knots::InitAll()
{
  for (int i = 0; i < kNumParams; i++) SetParamFromUI(i, GetParam(i)->GetDefault());
}

void Knots::SetScale(float scale)
{
  mScale = scale;
  ApplySize();
}

void Knots::SetDrawerOpen(bool open)
{
  mDrawerOpen = open;
  ApplySize();
}

void Knots::ApplySize()
{
#if IPLUG_EDITOR
  if (IGraphics* g = GetUI()) {
    knotsplug::ui::ShowDrawer(g, mDrawerOpen);
    g->Resize(PLUG_WIDTH, Height(), mScale);
  }
#endif
}
