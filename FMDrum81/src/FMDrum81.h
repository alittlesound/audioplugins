// FMDrum81 - drum machine plugin built on the open-source LXR-02 firmware (Erica Synths)
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "EngineHost.h"
#include "Randomizer.h"
#include "generated/Layout.h"
#include <array>
#include <vector>
#include <functional>
#include <atomic>

const int kNumPresets = 1;

enum EParams
{
  kParamRunWithDaw = 0,
  kParamFirstLxr,
  kNumParams = kParamFirstLxr + fmd::kNumExposed
};

using namespace iplug;
#if IPLUG_EDITOR
using namespace iplug::igraphics;
#endif

class FMDrum81 final : public iplug::Plugin
{
public:
  FMDrum81(const InstanceInfo& info);
  ~FMDrum81();

#if IPLUG_DSP
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void ProcessMidiMsg(const IMidiMsg& msg) override;
  void OnReset() override;
  void OnParamChange(int paramIdx) override;
  void GetBusName(ERoute direction, int busIdx, int nBuses, WDL_String& str) const override;
#endif
  bool SerializeState(IByteChunk& chunk) const override;
  int UnserializeState(const IByteChunk& chunk, int startPos) override;
  void OnIdle() override;

  // ---- used by the user interface (main thread) ----
  fmd::EngineHost& Engine() { return mEngine; }
  const FmdApi* Api() const { return mEngine.Api(); }
  bool EngineReady() const { return mEngine.Attached(); }
  int ParamForLxr(int lxr) const { return (lxr >= 0 && lxr < fmd::kLxrNumParams) ? mParamForLxr[lxr] : -1; }

  // set LXR values as host parameters (host and UI are told); optionally recorded for Undo
  void ApplyLxr(const fmd::ParamChanges& changes, bool undoable);
  void SyncParamsFromEngine();          // after kit loads, randomize-free engine changes, state loads
  void PushUndo(std::function<void()> undo) { mUndo.push_back(std::move(undo)); if (mUndo.size() > 64) mUndo.erase(mUndo.begin()); }
  void Undo();
  bool CanUndo() const { return !mUndo.empty(); }

  void RandomizeGroup(int voice, int group);
  void RandomizeVoice(int voice);
  void RandomizeAllSounds();
  void RandomizeFx(int bus);
  void RandomizeBeat(int track);        // one track of the pattern being edited
  void RandomizeAllBeats();

  void LoadKit(int slot);
  void StoreKit(int slot);
  void SetStep(int track, int step, const FmdStep& s);
  bool WriteMidiFile(const char* path);
  std::string TempMidiPath();
  void SetScale(float scale);
  float Scale() const { return mScale; }

  // editor selection
  int mVoice = 0;        // voice shown in the editor (0-5)
  int mTrack = 0;        // selected sequencer track (0-6)
  int mStep = 0;         // selected step
  double mAmount = 0.5;  // randomize amount
  float mScale = 0.75f;   // ui::kDefaultScale, the "100%" button (1200 x 750 points)
  int mKitSlot = 0;
  int mFxBus = 0;        // FX slot shown in the FX panel (0-3 = FX1-FX4, 4 = master)

  int EditPattern() const { return mEngine.ActivePattern(); }
  static int VoiceOfTrack(int t) { return t < 6 ? t : 5; }

private:
  fmd::EngineHost mEngine;
  fmd::Randomizer mRand;
  std::array<int, fmd::kLxrNumParams> mParamForLxr;
  std::vector<std::function<void()>> mUndo;
  std::vector<fmd::HostMidi> mMidiIn;
  std::atomic<bool> mApplying{false};
  std::string mDataFolder;
};
