// Alloy - modal synthesis voice plug-in (iPlug2). The sound engine is engine/alloy_engine.cc.
// SPDX-License-Identifier: MIT
#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "AlloyParams.h"
#include <array>
#include <random>
#include <atomic>

const int kNumPresets = 1;

using namespace iplug;
#if IPLUG_EDITOR
using namespace iplug::igraphics;
#endif

class Alloy final : public iplug::Plugin
{
public:
  // Layout height, LFO drawer closed and open (the window is this times the scale; "100%" is 0.75).
  static constexpr int kHeightClosed = 864;
  static constexpr int kHeightOpen = 1488;

  Alloy(const InstanceInfo& info);
  ~Alloy();

#if IPLUG_DSP
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void ProcessMidiMsg(const IMidiMsg& msg) override;
  void OnReset() override;
#endif
  bool SerializeState(IByteChunk& chunk) const override;
  int UnserializeState(const IByteChunk& chunk, int startPos) override;
  void OnRestoreState() override;
  void OnIdle() override;

  // ---- used by the user interface (main thread) ----
  void SetParamFromUI(int idx, double value);   // tells the host and every control
  void RandomizeLfo(int lfo);
  void RandomizeLfos();
  void RandomizeAll();        // the sound knobs, the model, the attenuverters and all sixteen LFOs
  void InitAll();             // every setting back to its default (window size and drawer stay)
  void SetScale(float scale);
  float Scale() const { return mScale; }
  void SetDrawerOpen(bool open);
  bool DrawerOpen() const { return mDrawerOpen; }
  int Height() const { return mDrawerOpen ? kHeightOpen : kHeightClosed; }

private:
  void ApplySize();
  double Uniform(double lo, double hi) { return std::uniform_real_distribution<double>(lo, hi)(mRng); }

  void* mEngine = nullptr;
  double mRate = 44100.0;
  std::array<double, alloyplug::kNumParams> mSent;   // values the engine has, NaN = not yet sent
  struct Midi { int offset; uint8_t b[3]; };
  std::array<Midi, 1024> mMidi;
  int mNumMidi = 0;

  float mScale = 0.75f;   // ui::kDefaultScale, "100%"
  bool mDrawerOpen = false;
  std::mt19937 mRng;
  std::atomic<bool> mHoldDropped{false};   // the engine let HOLD go (All Sound Off): turn the button off
};
