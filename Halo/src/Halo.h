// Halo - resonator instrument plug-in (iPlug2). The sound engine is engine/halo_engine.cc.
// SPDX-License-Identifier: MIT
#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "HaloParams.h"
#include <array>
#include <random>

const int kNumPresets = 1;

using namespace iplug;
#if IPLUG_EDITOR
using namespace iplug::igraphics;
#endif

class Halo final : public iplug::Plugin
{
public:
  // Layout height, LFO drawer closed and open (the window is this times the scale; "100%" is 0.75).
  static constexpr int kHeightClosed = 800;
  static constexpr int kHeightOpen = 1232;

  Halo(const InstanceInfo& info);
  ~Halo();

#if IPLUG_DSP
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void ProcessMidiMsg(const IMidiMsg& msg) override;
  void OnReset() override;
#endif
  bool SerializeState(IByteChunk& chunk) const override;
  int UnserializeState(const IByteChunk& chunk, int startPos) override;
  void OnRestoreState() override;

  // ---- used by the user interface (main thread) ----
  void SetParamFromUI(int idx, double value);   // tells the host and every control
  void RandomizeTone();       // Structure, Brightness, Damping
  void RandomizeExciter();    // Position, Strike Level, Velocity
  void RandomizeLfo(int lfo);
  void RandomizeLfos();
  void RandomizeAll();        // all of the above, the model and the attenuverters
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
  std::array<double, haloplug::kNumParams> mSent;   // values the engine has, NaN = not yet sent
  struct Midi { int offset; uint8_t b[3]; };
  std::array<Midi, 1024> mMidi;
  int mNumMidi = 0;

  float mScale = 0.75f;   // ui::kDefaultScale, "100%"
  bool mDrawerOpen = false;
  std::mt19937 mRng;
};
