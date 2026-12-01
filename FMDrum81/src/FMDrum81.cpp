// FMDrum81 - drum machine plugin built on the open-source LXR-02 firmware (Erica Synths)
// SPDX-License-Identifier: GPL-3.0-only
#include "FMDrum81.h"
#include "IPlug_include_in_plug_src.h"
#include "MidiExport.h"
#include <cstring>
#include <cstdio>
#include <string>
#include <filesystem>
#include <cmath>
#if IPLUG_EDITOR
#include "ui/BuildUI.h"
#include "ui/Theme.h"
#endif

using namespace fmd;

static std::string DataFolder()
{
  namespace fs = std::filesystem;
  const char* home = getenv("HOME");
  fs::path dir;
#if defined(__APPLE__)
  dir = fs::path(home ? home : "/tmp") / "Library" / "Application Support" / "FMDrum81";
#elif defined(_WIN32)
  const char* app = getenv("APPDATA");
  dir = fs::path(app ? app : ".") / "FMDrum81";
#else
  dir = fs::path(home ? home : "/tmp") / ".local" / "share" / "FMDrum81";
#endif
  std::error_code ec;
  fs::create_directories(dir, ec);
  return dir.string();
}

FMDrum81::FMDrum81(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
{
  mParamForLxr.fill(-1);
  mDataFolder = DataFolder();
  mEngine.Attach(mDataFolder.c_str());
  mMidiIn.reserve(2048);

  GetParam(kParamRunWithDaw)->InitBool("Run with DAW", true, "", 0, "", "Off", "On");
  const FmdApi* a = mEngine.Api();
  for (int i = 0; i < kNumExposed; i++) {
    const int lxr = kExposed[i].lxr, idx = kParamFirstLxr + i;
    mParamForLxr[lxr] = idx;
    int lo = 0, hi = 127, cur = 0;
    if (a) { a->paramRange(lxr, &lo, &hi); cur = a->getParam(lxr); }
    if (hi <= lo) hi = lo + 1; // a parameter needs two values (the reverb-type list has only one entry)
    GetParam(idx)->InitInt(kExposed[i].name, cur, lo, hi);
    if (a) {
      // label values only when some value has a name; then label every value (Audio Units
      // require a string for each value of an indexed parameter)
      std::vector<std::string> texts;
      bool named = false;
      for (int v = lo; v <= hi; v++) {
        char t[48]; a->paramTextFor(lxr, v, t, sizeof t);
        texts.emplace_back(t[0] ? t : std::to_string(v)); // a few firmware lists are shorter than the range
        if (std::to_string(v) != t) named = true;
      }
      if (named) for (int v = lo; v <= hi; v++) GetParam(idx)->SetDisplayText(v, texts[(size_t)(v - lo)].c_str());
    }
  }

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() { return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, mScale); };
  mLayoutFunc = [&](IGraphics* g) {
    if (g->NControls()) return; // already built; scaling is handled by IGraphics
    ui::BuildUI(g, *this);
  };
#endif
}

FMDrum81::~FMDrum81() {}

#if IPLUG_DSP
void FMDrum81::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  HostTime t;
  t.valid = true;
  t.running = GetTransportIsRunning();
  t.ppq = GetPPQPos();
  t.tempo = GetTempo();
  t.looping = mTimeInfo.mTransportLoopEnabled;
  t.loopStart = mTimeInfo.mCycleStart;
  t.loopEnd = mTimeInfo.mCycleEnd;
  // main + six voice pairs; a voice whose pair the host does not connect plays on main
  const int nCh = std::min(MaxNChannels(ERoute::kOutput), (int)EngineHost::kOutChans);
  sample* outs[EngineHost::kOutChans] = {};
  for (int c = 0; c < nCh; c++) outs[c] = (c < 2 || IsChannelConnected(ERoute::kOutput, c)) ? outputs[c] : nullptr;
  mEngine.Process(outs, nCh, nFrames, t, mMidiIn.data(), (int)mMidiIn.size(),
    [this](int offset, uint8_t s, uint8_t d1, uint8_t d2) { IMidiMsg m(offset, s, d1, d2); SendMidiMsg(m); });
  mMidiIn.clear();
  for (int c = 2; c < MaxNChannels(ERoute::kOutput); c++) if (outputs[c] && (c >= nCh || !outs[c])) std::memset(outputs[c], 0, sizeof(sample) * (size_t)nFrames);
}

void FMDrum81::ProcessMidiMsg(const IMidiMsg& msg)
{
  if (mMidiIn.size() < 2000) mMidiIn.push_back({ msg.mOffset, msg.mStatus, msg.mData1, msg.mData2 });
}

void FMDrum81::OnReset()
{
  mEngine.Reset(GetSampleRate());
  SetLatency(mEngine.LatencyHostSamples());
}

void FMDrum81::OnParamChange(int paramIdx)
{
  if (paramIdx == kParamRunWithDaw) { mEngine.SetRunWithDaw(GetParam(paramIdx)->Value() > 0.5); return; }
  if (mApplying.load()) return;
  const int i = paramIdx - kParamFirstLxr;
  if (i >= 0 && i < kNumExposed) mEngine.PostParam(kExposed[i].lxr, GetParam(paramIdx)->Int());
}

void FMDrum81::GetBusName(ERoute direction, int busIdx, int nBuses, WDL_String& str) const
{
  static const char* names[7] = { "Main", "Drum 1", "Drum 2", "Drum 3", "Snare-Clap", "Cymbal", "Hi-hat" };
  if (direction == ERoute::kOutput) str.Set(busIdx >= 0 && busIdx < 7 ? names[busIdx] : "");
  else str.Set("");
}
#endif

// ---------------------------------------------------------------- state
bool FMDrum81::SerializeState(IByteChunk& chunk) const
{
  auto* self = const_cast<FMDrum81*>(this);
  const int version = 1;
  chunk.Put(&version);
  const double run = GetParam(kParamRunWithDaw)->Value();
  chunk.Put(&run);
  chunk.Put(&mScale);
  chunk.Put(&mKitSlot);
  chunk.Put(&mAmount);
  const std::vector<uint8_t> blob = self->mEngine.SnapshotState();
  const int n = (int)blob.size();
  chunk.Put(&n);
  if (n) chunk.PutBytes(blob.data(), n);
  return true;
}

int FMDrum81::UnserializeState(const IByteChunk& chunk, int pos)
{
  int version = 0;
  pos = chunk.Get(&version, pos);
  if (pos < 0 || version != 1) return pos;
  double run = 1; pos = chunk.Get(&run, pos);
  pos = chunk.Get(&mScale, pos);
  pos = chunk.Get(&mKitSlot, pos);
  pos = chunk.Get(&mAmount, pos);
  int n = 0; pos = chunk.Get(&n, pos);
  if (pos < 0 || n < 0 || n > (1 << 24)) return -1;
  if (n) {
    std::vector<uint8_t> blob((size_t)n);
    pos = chunk.GetBytes(blob.data(), n, pos);
    if (pos < 0) return -1;
    mEngine.WithEngine([&](const FmdApi& a) { a.stateLoad(blob.data(), n); });
  }
  GetParam(kParamRunWithDaw)->Set(run);
  mEngine.SetRunWithDaw(run > 0.5);
  {
    // 1.3.0 saved the drawing scale of the old sizes (0.5, 1, 1.5, 2). Same button label, new size.
    static const float kOld[4] = { 0.5f, 1.f, 1.5f, 2.f };
    float s = ui::kDefaultScale;
    for (int i = 0; i < ui::kNumScales; i++) {
      if (std::fabs(mScale - ui::kScales[i]) < 0.01f) s = ui::kScales[i];
      if (std::fabs(mScale - kOld[i]) < 0.01f) s = ui::kScales[i];
    }
    mScale = s;
  }
  mKitSlot = std::max(0, std::min(63, mKitSlot));
  SyncParamsFromEngine();
  return pos;
}

// ---------------------------------------------------------------- parameters
void FMDrum81::SyncParamsFromEngine()
{
  const FmdApi* a = Api(); if (!a) return;
  mApplying = true;
  for (int i = 0; i < kNumExposed; i++) {
    const int idx = kParamFirstLxr + i;
    const int v = a->getParam(kExposed[i].lxr);
    if (GetParam(idx)->Int() == v) continue;
    GetParam(idx)->Set(v);
    const double n = GetParam(idx)->GetNormalized();
    InformHostOfParamChange(idx, n);
    SendParameterValueFromDelegate(idx, n, true);
  }
  mApplying = false;
}

void FMDrum81::ApplyLxr(const ParamChanges& changes, bool undoable)
{
  const FmdApi* a = Api(); if (!a || changes.empty()) return;
  if (undoable) {
    ParamChanges old;
    for (auto& c : changes) old.emplace_back(c.first, a->getParam(c.first));
    PushUndo([this, old]() { ApplyLxr(old, false); });
  }
  for (auto& c : changes) {
    const int idx = ParamForLxr(c.first);
    if (idx < 0) { mEngine.PostParam(c.first, c.second); continue; }
    const double n = GetParam(idx)->ToNormalized(c.second);
    BeginInformHostOfParamChangeFromUI(idx);
    SetParameterValue(idx, n);
    EndInformHostOfParamChangeFromUI(idx);
    SendParameterValueFromDelegate(idx, n, true);
  }
}

void FMDrum81::Undo()
{
  if (mUndo.empty()) return;
  auto f = std::move(mUndo.back());
  mUndo.pop_back();
  f();
}

void FMDrum81::RandomizeGroup(int voice, int group) { if (Api()) ApplyLxr(mRand.Group(*Api(), voice, group, mAmount), true); }
void FMDrum81::RandomizeVoice(int voice) { if (Api()) ApplyLxr(mRand.Voice(*Api(), voice, mAmount), true); }
void FMDrum81::RandomizeAllSounds() { if (Api()) ApplyLxr(mRand.AllVoices(*Api(), mAmount), true); }
void FMDrum81::RandomizeFx(int bus) { if (Api()) ApplyLxr(mRand.Fx(*Api(), bus, mAmount), true); }

void FMDrum81::RandomizeBeat(int track)
{
  const FmdApi* a = Api(); if (!a) return;
  const int pat = EditPattern();
  std::vector<FmdStep> old(64);
  for (int s = 0; s < 64; s++) a->stepGet(pat, track, s, &old[s]);
  PushUndo([this, pat, track, old]() { for (int s = 0; s < 64; s++) mEngine.PostCmd(EngineHost::kCmdStep, pat, track, s, 0, &old[s]); });
  const std::vector<FmdStep> beat = mRand.Beat(*a, pat, track, mAmount);
  for (int s = 0; s < 64; s++) mEngine.PostCmd(EngineHost::kCmdStep, pat, track, s, 0, &beat[s]);
}

void FMDrum81::RandomizeAllBeats()
{
  const FmdApi* a = Api(); if (!a) return;
  const int pat = EditPattern();
  std::vector<std::vector<FmdStep>> old(FMD_NUM_TRACKS, std::vector<FmdStep>(64));
  for (int t = 0; t < FMD_NUM_TRACKS; t++) for (int s = 0; s < 64; s++) a->stepGet(pat, t, s, &old[t][s]);
  PushUndo([this, pat, old]() { for (int t = 0; t < FMD_NUM_TRACKS; t++) for (int s = 0; s < 64; s++) mEngine.PostCmd(EngineHost::kCmdStep, pat, t, s, 0, &old[t][s]); });
  std::vector<std::vector<FmdStep>> beats(FMD_NUM_TRACKS);
  for (int t = 0; t < FMD_NUM_TRACKS; t++) beats[t] = mRand.Beat(*a, pat, t, mAmount);
  for (int s = 0; s < 64; s++) if (beats[6][s].on) beats[5][s].on = 0; // open and closed hat never on the same step
  for (int t = 0; t < FMD_NUM_TRACKS; t++)
    for (int s = 0; s < 64; s++) mEngine.PostCmd(EngineHost::kCmdStep, pat, t, s, 0, &beats[t][s]);
}

// ---------------------------------------------------------------- kits, steps, MIDI files
void FMDrum81::LoadKit(int slot)
{
  if (!Api()) return;
  mKitSlot = slot;
  mEngine.WithEngine([slot](const FmdApi& a) { a.kitLoad(slot); });
  SyncParamsFromEngine();
}

void FMDrum81::StoreKit(int slot)
{
  if (!Api()) return;
  mEngine.WithEngine([slot](const FmdApi& a) { a.kitStore(slot); });
}

void FMDrum81::SetStep(int track, int step, const FmdStep& s)
{
  mEngine.PostCmd(EngineHost::kCmdStep, EditPattern(), track, step, 0, &s);
}

bool FMDrum81::WriteMidiFile(const char* path)
{
  const FmdApi* a = Api(); if (!a) return false;
  const double tempo = GetTempo() > 0 ? GetTempo() : 120.0;
  const std::vector<uint8_t> bytes = PatternToMidi(*a, EditPattern(), tempo);
  FILE* f = fopen(path, "wb"); if (!f) return false;
  const size_t w = fwrite(bytes.data(), 1, bytes.size(), f);
  fclose(f);
  return w == bytes.size();
}

std::string FMDrum81::TempMidiPath()
{
  std::error_code ec;
  auto dir = std::filesystem::temp_directory_path(ec);
  if (ec) dir = mDataFolder;
  char name[64]; snprintf(name, sizeof name, "FMDrum81 %c%02d.mid", 'A' + EditPattern() / 8, EditPattern() % 8 + 1);
  return (dir / name).string();
}

void FMDrum81::SetScale(float scale)
{
  mScale = scale;
#if IPLUG_EDITOR
  if (GetUI()) GetUI()->Resize(PLUG_WIDTH, PLUG_HEIGHT, scale);
#endif
}

void FMDrum81::OnIdle() {}
