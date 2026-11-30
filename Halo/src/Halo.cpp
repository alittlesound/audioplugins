// Halo - resonator instrument plug-in (iPlug2)
// SPDX-License-Identifier: MIT
#include "Halo.h"
#include "IPlug_include_in_plug_src.h"
#include "halo_api.h"
#include <cmath>
#include <cstring>
#include <limits>
#if IPLUG_EDITOR
#include "ui/BuildUI.h"
#endif

using namespace haloplug;

Halo::Halo(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mRng(std::random_device{}())
{
  // Knobs: ranges and defaults are the MPC version's; value text is what its screen showed.
  static const char* const kNames[K_LAST] = {
    "Frequency", "Structure", "Brightness", "Damping", "Position",
    "Frequency Atten", "Structure Atten", "Brightness Atten", "Damping Atten", "Position Atten",
    "Fine Tune", "Velocity", "Strike Level", "Volume" };
  for (int k = 0; k < K_LAST; k++) {
    const KnobSpec& s = kKnobs[k];
    IParam* p = GetParam(k);
    if (s.integer) p->InitInt(kNames[k], (int)s.def, (int)s.min, (int)s.max);
    else p->InitDouble(kNames[k], s.def, s.min, s.max, k == K_VOLUME ? 0.1 : 0.01);
    p->SetDisplayFunc([k](double v, WDL_String& str) { char b[32]; KnobText(k, v, b, sizeof b); str.Set(b); });
  }
  GetParam(kModel)->InitEnum("Model", 0, kNumModels);
  for (int i = 0; i < kNumModels; i++) GetParam(kModel)->SetDisplayText(i, kModelNames[i]);
  GetParam(kVoices)->InitEnum("Voices", 0, kNumVoiceOptions);
  for (int i = 0; i < kNumVoiceOptions; i++) GetParam(kVoices)->SetDisplayText(i, kVoiceNames[i]);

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
    for (int i = 0; i < MODE_LAST; i++) m->SetDisplayText(i, kModeNames[i]);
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
  mEngine = halo_create(mRate);

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() { return MakeGraphics(*this, PLUG_WIDTH, Height(), PLUG_FPS, mScale); };
  mLayoutFunc = [&](IGraphics* g) {
    if (g->NControls()) return;   // already built; size changes are handled by IGraphics
    haloplug::ui::BuildUI(g, *this);
  };
#endif
}

Halo::~Halo() { if (mEngine) halo_destroy(mEngine); }

#if IPLUG_DSP
void Halo::OnReset()
{
  const double rate = GetSampleRate();
  if (rate > 0 && (rate != mRate || !mEngine)) {
    // A new engine at the new rate; the next block sends it every setting.
    if (mEngine) halo_destroy(mEngine);
    mRate = rate;
    mEngine = halo_create(mRate);
    mSent.fill(std::numeric_limits<double>::quiet_NaN());
  }
  mNumMidi = 0;
}

void Halo::ProcessMidiMsg(const IMidiMsg& msg)
{
  if (mNumMidi < (int)mMidi.size()) mMidi[mNumMidi++] = { msg.mOffset, { msg.mStatus, msg.mData1, msg.mData2 } };
}

void Halo::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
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
    mSent[i] = v;
    char key[24], val[32];
    EngineKey(i, key, sizeof key);
    if (i < K_LAST) snprintf(val, sizeof val, "%.6g", v);
    else snprintf(val, sizeof val, "%d", (int)std::lround(v));
    halo_set(mEngine, key, val);
  }

  const bool playing = GetTransportIsRunning();
  halo_song_pos(mEngine, playing ? GetPPQPos() : -1.0, GetTempo(), playing ? 1 : 0);

  // Render up to each MIDI message, so every note starts on its own sample.
  float l[128], r[128];
  int done = 0, m = 0;
  while (done < nFrames) {
    while (m < mNumMidi && mMidi[m].offset <= done) { halo_midi(mEngine, mMidi[m].b, 3); m++; }
    int end = nFrames;
    if (m < mNumMidi && mMidi[m].offset < end) end = mMidi[m].offset;
    if (end - done > 128) end = done + 128;
    const int n = end - done;
    halo_render(mEngine, l, r, n);
    for (int i = 0; i < n; i++) { outputs[0][done + i] = l[i]; outputs[1][done + i] = r[i]; }
    done = end;
  }
  while (m < mNumMidi) { halo_midi(mEngine, mMidi[m].b, 3); m++; }
  mNumMidi = 0;
}
#endif

// ---------------------------------------------------------------- state
// Saved with the project: every parameter, then the window settings.
bool Halo::SerializeState(IByteChunk& chunk) const
{
  const int version = 2;   // 2: mScale is the drawing scale (0.5625 ... 1.5); 1 had 0.5 ... 2 for the old sizes
  chunk.Put(&version);
  if (!SerializeParams(chunk)) return false;
  const int drawer = mDrawerOpen ? 1 : 0;
  chunk.Put(&drawer);
  chunk.Put(&mScale);
  return true;
}

int Halo::UnserializeState(const IByteChunk& chunk, int pos)
{
  int version = 0;
  pos = chunk.Get(&version, pos);
  if (pos < 0 || version < 1 || version > 2) return -1;
  pos = UnserializeParams(chunk, pos);
  if (pos < 0) return pos;
  int drawer = 0;
  float scale = 1.f;
  const int p2 = chunk.Get(&drawer, pos);
  if (p2 >= 0) { pos = p2; const int p3 = chunk.Get(&scale, pos); if (p3 >= 0) pos = p3; }
  mDrawerOpen = drawer != 0;
  if (version == 1) scale *= 0.75f;                      // 1.0.0's 50/100/150/200% -> the same choice now
  if (scale < 0.5f) scale = 0.5625f;                    // 1.0.0's 50% -> 75%
  static const float kOk[4] = { 0.5625f, 0.75f, 1.125f, 1.5f };
  mScale = 0.75f;
  for (float k : kOk) if (std::fabs(scale - k) < 0.01f) mScale = k;
  return pos;
}

void Halo::OnRestoreState()
{
  IEditorDelegate::OnRestoreState();
  ApplySize();
}

// ---------------------------------------------------------------- editor actions
void Halo::SetParamFromUI(int idx, double value)
{
  const double n = GetParam(idx)->ToNormalized(value);
  BeginInformHostOfParamChangeFromUI(idx);
  SetParameterValue(idx, n);
  EndInformHostOfParamChangeFromUI(idx);
  SendParameterValueFromDelegate(idx, n, true);
}

void Halo::RandomizeTone()
{
  SetParamFromUI(kStructure, Uniform(0, 100));
  SetParamFromUI(kBrightness, Uniform(0, 100));
  SetParamFromUI(kDamping, Uniform(0, 100));
}

void Halo::RandomizeExciter()
{
  SetParamFromUI(kPosition, Uniform(0, 100));
  SetParamFromUI(kStrike, Uniform(40, 160));
  SetParamFromUI(kVelocity, Uniform(0, 100));
}

void Halo::RandomizeLfo(int l)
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

void Halo::RandomizeLfos()
{
  for (int l = 0; l < kNumLfos; l++) RandomizeLfo(l);
}

void Halo::RandomizeAll()
{
  RandomizeTone();
  RandomizeExciter();
  SetParamFromUI(kModel, (double)(std::uniform_int_distribution<int>(0, kNumModels - 1)(mRng)));
  RandomizeLfos();
  // The attenuverters let the LFOs through (an LFO does nothing while its destination's is at 0).
  SetParamFromUI(kAttFrequency, Uniform(-30, 30));   // pitch: gentler
  for (int k = kAttStructure; k <= kAttPosition; k++) SetParamFromUI(k, Uniform(-70, 70));
}

void Halo::SetScale(float scale)
{
  mScale = scale;
  ApplySize();
}

void Halo::SetDrawerOpen(bool open)
{
  mDrawerOpen = open;
  ApplySize();
}

void Halo::ApplySize()
{
#if IPLUG_EDITOR
  if (IGraphics* g = GetUI()) {
    haloplug::ui::ShowDrawer(g, mDrawerOpen);
    g->Resize(PLUG_WIDTH, Height(), mScale);
  }
#endif
}
