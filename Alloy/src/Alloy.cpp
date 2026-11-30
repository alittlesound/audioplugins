// Alloy - modal synthesis voice plug-in (iPlug2)
// SPDX-License-Identifier: MIT
#include "Alloy.h"
#include "IPlug_include_in_plug_src.h"
#include "alloy_api.h"
#include <cmath>
#include <cstring>
#include <limits>
#if IPLUG_EDITOR
#include "ui/BuildUI.h"
#endif

using namespace alloyplug;

Alloy::Alloy(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mRng(std::random_device{}())
{
  // Knobs and lists: ranges, defaults, names and value texts are the MPC version's.
  static const char* const kKnobNames[K_LAST] = {
    "Bow Timbre", "Flow", "Blow Timbre", "Mallet", "Strike Timbre", "Geometry", "Brightness", "Damping", "Position",
    "Space", "Bow Timbre Atten", "Flow Atten", "Blow Timbre Atten", "Mallet Atten", "Strike Timbre Atten",
    "Geometry Atten", "Brightness Atten", "Damping Atten", "Position Atten", "Space Atten", "FM Atten", "Contour",
    "Bow", "Blow", "Strike", "Coarse", "Fine", "Strength", "Velocity", "Volume" };
  for (int k = 0; k < K_LAST; k++) {
    const KnobSpec& s = kKnobs[k];
    IParam* p = GetParam(KnobParam(k));
    if (s.integer) p->InitInt(kKnobNames[k], (int)s.def, (int)s.min, (int)s.max);
    else p->InitDouble(kKnobNames[k], s.def, s.min, s.max, k == K_VOLUME ? 0.1 : 0.01);
    p->SetDisplayFunc([k](double v, WDL_String& str) { char b[32]; KnobText(k, v, b, sizeof b); str.Set(b); });
  }
  GetParam(kModel)->InitEnum("Model", 0, kNumModels);
  for (int i = 0; i < kNumModels; i++) GetParam(kModel)->SetDisplayText(i, kModelNames[i]);
  GetParam(kNewNote)->InitEnum("New Note", 0, 2);
  for (int i = 0; i < 2; i++) GetParam(kNewNote)->SetDisplayText(i, kNewNoteNames[i]);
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
  mEngine = alloy_create(mRate);

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() { return MakeGraphics(*this, PLUG_WIDTH, Height(), PLUG_FPS, mScale); };
  mLayoutFunc = [&](IGraphics* g) {
    if (g->NControls()) return;   // already built; size changes are handled by IGraphics
    alloyplug::ui::BuildUI(g, *this);
  };
#endif
}

Alloy::~Alloy() { if (mEngine) alloy_destroy(mEngine); }

#if IPLUG_DSP
void Alloy::OnReset()
{
  const double rate = GetSampleRate();
  if (rate > 0 && (rate != mRate || !mEngine)) {
    // A new engine at the new rate; the next block sends it every setting.
    if (mEngine) alloy_destroy(mEngine);
    mRate = rate;
    mEngine = alloy_create(mRate);
    mSent.fill(std::numeric_limits<double>::quiet_NaN());
  }
  mNumMidi = 0;
}

void Alloy::ProcessMidiMsg(const IMidiMsg& msg)
{
  if (mNumMidi < (int)mMidi.size()) mMidi[mNumMidi++] = { msg.mOffset, { msg.mStatus, msg.mData1, msg.mData2 } };
}

void Alloy::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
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
    alloy_set(mEngine, key, val);
  }

  const bool playing = GetTransportIsRunning();
  alloy_song_pos(mEngine, playing ? GetPPQPos() : -1.0, GetTempo(), playing ? 1 : 0);

  // Render up to each MIDI message, so every note starts on its own sample.
  float l[128], r[128];
  int done = 0, m = 0;
  while (done < nFrames) {
    while (m < mNumMidi && mMidi[m].offset <= done) { alloy_midi(mEngine, mMidi[m].b, 3); m++; }
    int end = nFrames;
    if (m < mNumMidi && mMidi[m].offset < end) end = mMidi[m].offset;
    if (end - done > 128) end = done + 128;
    const int n = end - done;
    alloy_render(mEngine, l, r, n);
    for (int i = 0; i < n; i++) { outputs[0][done + i] = l[i]; outputs[1][done + i] = r[i]; }
    done = end;
  }
  while (m < mNumMidi) { alloy_midi(mEngine, mMidi[m].b, 3); m++; }
  mNumMidi = 0;

  // What the panel shows of the engine: HOLD let go by All Sound Off.
  if (mSent[kHold] > 0.5 && !alloy_hold(mEngine)) mHoldDropped = true;
}
#endif

void Alloy::OnIdle()
{
  if (mHoldDropped.exchange(false) && GetParam(kHold)->Bool()) SetParamFromUI(kHold, 0.);
}

// ---------------------------------------------------------------- state
// Saved with the project: every parameter, then the window settings. PLAY and HOLD are not restored (as on the MPC):
// a project opens silent.
bool Alloy::SerializeState(IByteChunk& chunk) const
{
  const int version = 1;
  chunk.Put(&version);
  if (!SerializeParams(chunk)) return false;
  const int drawer = mDrawerOpen ? 1 : 0;
  chunk.Put(&drawer);
  chunk.Put(&mScale);
  return true;
}

int Alloy::UnserializeState(const IByteChunk& chunk, int pos)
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

void Alloy::OnRestoreState()
{
  IEditorDelegate::OnRestoreState();
  ApplySize();
}

// ---------------------------------------------------------------- editor actions
void Alloy::SetParamFromUI(int idx, double value)
{
  const double n = GetParam(idx)->ToNormalized(value);
  BeginInformHostOfParamChangeFromUI(idx);
  SetParameterValue(idx, n);
  EndInformHostOfParamChangeFromUI(idx);
  SendParameterValueFromDelegate(idx, n, true);
}

void Alloy::RandomizeLfo(int l)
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

void Alloy::RandomizeLfos()
{
  for (int l = 0; l < kNumLfos; l++) RandomizeLfo(l);
}

void Alloy::RandomizeAll()
{
  std::uniform_int_distribution<int> model(0, kNumModels - 1);
  SetParamFromUI(kModel, (double)model(mRng));
  // The exciter: always something to set it ringing (a strike most of the time), bow and blow now and then.
  const double strike = Uniform(0, 1) < 0.8 ? Uniform(40, 100) : 0.;
  SetParamFromUI(KnobParam(K_STRIKE), strike);
  SetParamFromUI(KnobParam(K_BOW), Uniform(0, 1) < 0.35 || strike == 0. ? Uniform(30, 90) : 0.);
  SetParamFromUI(KnobParam(K_BLOW), Uniform(0, 1) < 0.35 ? Uniform(20, 80) : 0.);
  SetParamFromUI(KnobParam(K_CONTOUR), Uniform(0, 100));
  for (int k = K_BOW_TIMBRE; k <= K_STRIKE_TIMBRE; k++) SetParamFromUI(KnobParam(k), Uniform(10, 90));
  // The resonator: Damping short of endless ringing, Space short of a wash.
  SetParamFromUI(KnobParam(K_GEOMETRY), Uniform(0, 100));
  SetParamFromUI(KnobParam(K_BRIGHTNESS), Uniform(20, 90));
  SetParamFromUI(KnobParam(K_DAMPING), Uniform(20, 85));
  SetParamFromUI(KnobParam(K_POSITION), Uniform(0, 100));
  SetParamFromUI(KnobParam(K_SPACE), Uniform(10, 80));
  RandomizeLfos();
  // The attenuverters let the LFOs through: modest, so the sound keeps its shape; FM (pitch) the least.
  for (int k = K_ATT_BOW_TIMBRE; k <= K_ATT_SPACE; k++) SetParamFromUI(KnobParam(k), Uniform(-60, 60));
  SetParamFromUI(KnobParam(K_FM), Uniform(-40, 40));
}

void Alloy::InitAll()
{
  for (int i = 0; i < kNumParams; i++) SetParamFromUI(i, GetParam(i)->GetDefault());
}

void Alloy::SetScale(float scale)
{
  mScale = scale;
  ApplySize();
}

void Alloy::SetDrawerOpen(bool open)
{
  mDrawerOpen = open;
  ApplySize();
}

void Alloy::ApplySize()
{
#if IPLUG_EDITOR
  if (IGraphics* g = GetUI()) {
    alloyplug::ui::ShowDrawer(g, mDrawerOpen);
    g->Resize(PLUG_WIDTH, Height(), mScale);
  }
#endif
}
