// Droplets - granular processor and multi-tap delay effect plug-in (iPlug2). The sound engine is engine/droplets_engine.cc.
// SPDX-License-Identifier: MIT
#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "DropletsParams.h"
#include <array>
#include <atomic>
#include <random>

const int kNumPresets = 1;

using namespace iplug;
#if IPLUG_EDITOR
using namespace iplug::igraphics;
#endif

class Droplets final : public iplug::Plugin
{
public:
  // Layout height, LFO drawer closed and open (the window is this times the scale; "100%" is 0.75).
  static constexpr int kHeightClosed = 880;
  static constexpr int kHeightOpen = 1504;

  Droplets(const InstanceInfo& info);
  ~Droplets();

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
  void RandomizeAll();        // the eight sound knobs, their attenuverters and all twelve LFOs
  // What the labels depend on (delay mode, what reaches each input ...), from the settings as they are now.
  dropletsplug::Views CurrentViews();
  int FollowedNote() const { return mNote.load(); }   // the MIDI note Pitch Follow follows, -1: the Root knob
  void SetScale(float scale);
  float Scale() const { return mScale; }
  void SetDrawerOpen(bool open);
  bool DrawerOpen() const { return mDrawerOpen; }
  int Height() const { return mDrawerOpen ? kHeightOpen : kHeightClosed; }

private:
  void ApplySize();
  double Uniform(double lo, double hi) { return std::uniform_real_distribution<double>(lo, hi)(mRng); }
  int Pick(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(mRng); }

  void* mEngine = nullptr;
  double mRate = 44100.0;
  int mLatencyQuality = 0;
  std::array<double, dropletsplug::kNumParams> mSent;   // values the engine has, NaN = not yet sent
  struct Midi { int offset; uint8_t b[3]; };
  std::array<Midi, 1024> mMidi;
  int mNumMidi = 0;

  float mScale = 0.75f;   // ui::kDefaultScale, "100%"
  bool mDrawerOpen = false;
  std::mt19937 mRng;
  std::atomic<int> mNote{-1};
  std::atomic<bool> mFreezeDropped{false};   // the engine let FREEZE go (the buffer's format changed): turn the button off
  std::atomic<bool> mSeedUnlatched{false};   // SEED pressed while latched: the module lets go of the latch
  std::atomic<float> mHeld{-1.f};            // where delay mode holds Density (the engine's)
  bool mDelayView = false;                   // delay mode as the labels last showed it (it has a hysteresis)
};
