// FMDrum81 - runs one copy of the ported LXR firmware inside a plugin instance.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <mutex>
#include <vector>
#include <functional>
#include <cstdint>
#include "fmd_api.h"
#include "Resampler.h"

namespace fmd {

struct HostTime {
  bool valid = false;      // host provided transport info
  bool running = false;
  double ppq = 0;          // quarter notes at block start
  double tempo = 120;
  bool looping = false;    // host cycle/loop active (start/end in quarter notes)
  double loopStart = 0, loopEnd = 0;
};

struct HostMidi { int offset; uint8_t status, d1, d2; };

class EngineHost {
public:
  static constexpr double kEngineRate = 44140.0;
  static constexpr int kBlock = 64;
  static constexpr int kOutChans = 16;

  EngineHost();
  ~EngineHost();

  // Claims a free engine copy and boots it. Returns false when all copies are in use.
  bool Attach(const char* dataFolder);
  bool Attached() const { return mApi != nullptr; }
  int Slot() const { return mSlot; }
  const FmdApi* Api() const { return mApi; }

  void Reset(double hostRate);
  int LatencyHostSamples() const;

  // Audio thread. outs: up to 16 channels in output order - main L/R, voice 1-6 direct (L/R each),
  // aux L/R (the hardware's second stereo out). A null pointer means that channel is not connected;
  // voices whose direct pair is not connected, and the aux pair, then play on the main outputs.
  // T is float or double (instantiated for both).
  template <typename T>
  void Process(T** outs, int nOutChans, int nFrames, const HostTime& t, const HostMidi* midi, int nMidi,
               const std::function<void(int offset, uint8_t, uint8_t, uint8_t)>& midiOut);

  // Any thread: queue a parameter change (LXR parameter number).
  void PostParam(int lxrParam, int value);
  // Any thread: queue a voice trigger (e.g. clicking a pad / previewing).
  void PostTrigger(int voice, int velocity);
  // Any thread: sequencer and kit edits, applied on the audio thread between engine blocks.
  enum Cmd { kCmdStep, kCmdTrackLength, kCmdTrackDir, kCmdEuclid, kCmdTrackClear, kCmdTrackCopy, kCmdPatternClear,
             kCmdPatternCopy, kCmdNextPattern, kCmdMute, kCmdKitLoad, kCmdKitStore, kCmdRoll };
  void PostCmd(Cmd cmd, int a = 0, int b = 0, int c = 0, int d = 0, const FmdStep* step = nullptr);
  // Non-audio thread: run f with exclusive access to the engine (the audio thread outputs silence meanwhile).
  void WithEngine(const std::function<void(const FmdApi&)>& f);
  // Non-audio thread: a consistent copy of the whole engine state, taken by the audio thread between
  // blocks so saving never interrupts the sound (falls back to WithEngine when audio is not running).
  std::vector<uint8_t> SnapshotState();

  void SetRunWithDaw(bool on) { mRunWithDaw = on; }
  bool RunWithDaw() const { return mRunWithDaw; }

  // Read by the UI.
  int PlayStep(int track) const { return mPlayStep[track].load(std::memory_order_relaxed); }
  int ActivePattern() const { return mActivePattern.load(std::memory_order_relaxed); }
  int PendingPattern() const { return mPendingPattern.load(std::memory_order_relaxed); }
  bool SeqRunning() const { return mSeqRunning.load(std::memory_order_relaxed); }
  uint32_t VoiceHits() const { return mVoiceHits.load(std::memory_order_relaxed); }
  // peak level of a voice since the UI last asked (0-1)
  float TakeVoicePeak(int v) { return mVoicePeak[v].exchange(0.f, std::memory_order_relaxed); }
  // peak of the main outputs (after the master fader), channel 0/1
  float TakeMasterPeak(int ch) { return mMasterPeak[ch].exchange(0.f, std::memory_order_relaxed); }

private:
  enum EvType : uint8_t { kEvMidi, kEvClock, kEvClockLate, kEvLocate, kEvRun, kEvStop, kEvExtSync, kEvTempo, kEvParam, kEvTrigger, kEvCmd };
  struct Ev { double t; EvType type; int a, b, c; int d = 0, e = 0; FmdStep step = {}; };

  void Push(double t, EvType type, int a = 0, int b = 0, int c = 0);
  void RenderBlock();
  void Apply(const Ev& e);
  void Transport(const HostTime& t, int nFrames);
  void DrainPosted();
  void FlushIfIdle();   // apply posted edits directly when the host is not calling Process
  std::atomic<long long> mLastProcessMs{0};

  const FmdApi* mApi = nullptr;
  int mSlot = -1;

  double mHostRate = 44100, mRatio = kEngineRate / 44100; // engine samples per host sample
  double mLatency = 0;          // engine samples between event time and output
  long long mHostPos = 0;       // host samples processed
  SincReader mReader;

  std::vector<Ev> mEvents;      // audio-thread queue, sorted by time
  size_t mEvHead = 0;

  std::mutex mPostLock;
  std::vector<Ev> mPosted;      // from other threads
  std::atomic<bool> mLocked{false}, mInProcess{false};
  std::atomic<int> mSnapReq{0};
  std::vector<uint8_t> mSnapBuf;
  int mSnapLen = 0;

  std::atomic<bool> mRunWithDaw{true};
  bool mSeqActive = false;      // following the DAW transport
  double mExpectedPpq = 0;
  long long mNextClock = 0;
  bool mPendingLocate = false;
  int mLastTempo = 0;
  bool mAuxAvail = true;
  int mDirectMask = -1;

  std::atomic<int> mPlayStep[FMD_NUM_TRACKS];
  std::atomic<int> mActivePattern{0}, mPendingPattern{0};
  std::atomic<bool> mSeqRunning{false};
  std::atomic<uint32_t> mVoiceHits{0};
  std::atomic<float> mVoicePeak[FMD_NUM_VOICES] = {};
  std::atomic<float> mMasterPeak[2] = {};
  std::vector<std::tuple<double, uint8_t, uint8_t, uint8_t>> mMidiOut; // engine time, bytes
};

} // namespace fmd
