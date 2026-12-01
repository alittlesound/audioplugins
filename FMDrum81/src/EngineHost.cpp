// FMDrum81 - runs one copy of the ported LXR firmware inside a plugin instance.
// SPDX-License-Identifier: GPL-3.0-only
#include "EngineHost.h"
#include <algorithm>
#include <cmath>
#include <thread>
#include <chrono>

extern "C" const int fmd_engine_count;
extern "C" const FmdApi* const fmd_engines[];

namespace fmd {

static std::atomic<uint64_t> sSlotsInUse{0};

EngineHost::EngineHost()
{
  mEvents.reserve(8192);
  mPosted.reserve(1024);
  mMidiOut.reserve(256);
  for (auto& s : mPlayStep) s = -1;
}

EngineHost::~EngineHost()
{
  if (mSlot >= 0) sSlotsInUse.fetch_and(~(1ull << mSlot));
}

bool EngineHost::Attach(const char* dataFolder)
{
  if (mApi) return true;
  for (int k = 0; k < fmd_engine_count && k < 64; k++) {
    uint64_t cur = sSlotsInUse.load();
    while (!(cur & (1ull << k))) {
      if (sSlotsInUse.compare_exchange_weak(cur, cur | (1ull << k))) {
        mSlot = k;
        mApi = fmd_engines[k];
        mApi->init(dataFolder);
        mSnapBuf.resize((size_t)mApi->stateSize() + 64);
        Reset(mHostRate);
        return true;
      }
    }
  }
  return false;
}

void EngineHost::Reset(double hostRate)
{
  mHostRate = hostRate > 0 ? hostRate : 44100;
  mRatio = kEngineRate / mHostRate;
  // band-limit to the lower of the two Nyquist frequencies, with a little room for the transition band
  mReader.Setup(std::min(1.0, 1.0 / mRatio) * 0.94);
  mReader.Clear();
  mLatency = kBlock + SincReader::kHalf + 2;
  mHostPos = 0;
  mEvents.clear(); mEvHead = 0;
  mSeqActive = false;
}

int EngineHost::LatencyHostSamples() const { return (int)std::lround(mLatency / mRatio); }

void EngineHost::Push(double t, EvType type, int a, int b, int c)
{
  if (mEvents.size() >= 8000) return; // drop rather than allocate on the audio thread
  Ev e{ t, type, a, b, c };
  mEvents.push_back(e);
}

static long long NowMs()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void EngineHost::FlushIfIdle()
{
  if (NowMs() - mLastProcessMs.load() < 150) return; // the audio thread will pick the edits up
  WithEngine([this](const FmdApi&) {
    std::lock_guard<std::mutex> g(mPostLock);
    for (auto& e : mPosted) Apply(e);
    mPosted.clear();
  });
}

void EngineHost::PostParam(int lxr, int value)
{
  {
    std::lock_guard<std::mutex> g(mPostLock);
    // coalesce repeated changes of the same parameter
    bool merged = false;
    for (auto& e : mPosted) if (e.type == kEvParam && e.a == lxr) { e.b = value; merged = true; break; }
    if (!merged) mPosted.push_back({ 0, kEvParam, lxr, value, 0 });
  }
  FlushIfIdle();
}

void EngineHost::PostTrigger(int voice, int velocity)
{
  { std::lock_guard<std::mutex> g(mPostLock); mPosted.push_back({ 0, kEvTrigger, voice, velocity, 0 }); }
  FlushIfIdle();
}

void EngineHost::PostCmd(Cmd cmd, int a, int b, int c, int d, const FmdStep* step)
{
  {
    std::lock_guard<std::mutex> g(mPostLock);
    Ev e{ 0, kEvCmd, (int)cmd, a, b, c, d }; // fields: a = command, then b, c, d, e = arguments
    if (step) e.step = *step;
    mPosted.push_back(e);
  }
  FlushIfIdle();
}

std::vector<uint8_t> EngineHost::SnapshotState()
{
  std::vector<uint8_t> out;
  if (!mApi) return out;
  mSnapReq = 1;
  for (int i = 0; i < 400 && mSnapReq.load() != 2; i++) std::this_thread::sleep_for(std::chrono::microseconds(500));
  int expected = 2;
  if (mSnapReq.compare_exchange_strong(expected, 0)) {
    out.assign(mSnapBuf.begin(), mSnapBuf.begin() + mSnapLen);
  } else {
    mSnapReq = 0; // audio thread is not running: take it directly
    WithEngine([&](const FmdApi& a) { out.resize((size_t)a.stateSize()); out.resize((size_t)a.stateSave(out.data(), (int)out.size())); });
  }
  return out;
}

void EngineHost::WithEngine(const std::function<void(const FmdApi&)>& f)
{
  if (!mApi) return;
  mLocked = true;
  for (int i = 0; i < 2000 && mInProcess.load(); i++) std::this_thread::sleep_for(std::chrono::microseconds(250));
  f(*mApi);
  mLocked = false;
}

void EngineHost::DrainPosted()
{
  std::unique_lock<std::mutex> g(mPostLock, std::try_to_lock);
  if (!g.owns_lock() || mPosted.empty()) return;
  const double now = (double)mReader.Written(); // apply at the next rendered block
  for (auto& e : mPosted) { Ev x = e; x.t = now; if (mEvents.size() < 8000) mEvents.push_back(x); }
  mPosted.clear();
}

void EngineHost::Apply(const Ev& e)
{
  switch (e.type) {
  case kEvMidi: mApi->midiIn((uint8_t)e.a, (uint8_t)e.b, (uint8_t)e.c); break;
  case kEvClock: mApi->seqClock(); break;
  case kEvClockLate: mApi->seqClockLate(); break;
  case kEvLocate: mApi->seqLocate((uint32_t)e.a); break;
  case kEvRun: mApi->seqSetRunning(e.a); break;
  case kEvStop: mApi->seqStopAndReset(); break;
  case kEvExtSync: mApi->seqSetExtSync(e.a); break;
  case kEvTempo: mApi->seqSetTempo(e.a); break;
  case kEvParam: mApi->setParam(e.a, e.b); break;
  case kEvTrigger: mApi->seqTriggerVoice(e.a, e.b, 60); break;
  case kEvCmd:
    // a = command, b.. = arguments
    switch ((Cmd)e.a) {
    case kCmdStep: mApi->stepSet(e.b, e.c, e.d, &e.step); break;
    case kCmdTrackLength: mApi->trackSetLength(e.b, e.c, e.d); break;
    case kCmdTrackDir: mApi->trackSetDirection(e.b, e.c, e.d); break;
    case kCmdEuclid: mApi->trackEuclid(e.b, e.c, mApi->trackLength(e.b, e.c), e.d, e.e); break;
    case kCmdTrackClear: mApi->trackClear(e.b, e.c); break;
    case kCmdTrackCopy: mApi->trackCopy(e.b, e.c, e.d); break;
    case kCmdPatternClear: mApi->patternClear(e.b); break;
    case kCmdPatternCopy: mApi->patternCopy(e.b, e.c); break;
    case kCmdNextPattern: mApi->seqSetNextPattern(e.b); break;
    case kCmdMute: mApi->seqSetMute(e.b, e.c); break;
    case kCmdKitLoad: mApi->kitLoad(e.b); break;
    case kCmdKitStore: mApi->kitStore(e.b); break;
    case kCmdRoll: mApi->seqSetRoll(e.b, e.c); break;
    }
    break;
  }
}

void EngineHost::RenderBlock()
{
  const double blockStart = (double)mReader.Written();
  while (mEvHead < mEvents.size() && mEvents[mEvHead].t <= blockStart) Apply(mEvents[mEvHead++]);
  float buf[kOutChans][kBlock];
  float* o[kOutChans];
  for (int c = 0; c < kOutChans; c++) o[c] = buf[c];
  mApi->renderOuts(o);
  for (int i = 0; i < kBlock; i++) { float f[kOutChans]; for (int c = 0; c < kOutChans; c++) f[c] = buf[c][i]; mReader.Write(f, kOutChans); }
  uint8_t s, d1, d2;
  while (mApi->midiOut(&s, &d1, &d2)) {
    if ((s & 0xF0) == 0x90 && d2 > 0) mVoiceHits.fetch_add(1, std::memory_order_relaxed);
    if (mMidiOut.size() < 250) mMidiOut.emplace_back(blockStart, s, d1, d2);
  }
}

// Follow the host transport by feeding the firmware MIDI clock (24 ppq) at exact positions,
// and place the sequencer at the host's song position on start, after jumps, and at loop points.
void EngineHost::Transport(const HostTime& t, int nFrames)
{
  const double e0 = (double)mHostPos * mRatio;
  const bool follow = mRunWithDaw.load() && t.valid && t.running && t.tempo > 0;
  if (!follow) {
    if (mSeqActive) { Push(e0, kEvStop); Push(e0, kEvExtSync, 0); mSeqActive = false; }
    return;
  }
  const double spb = mHostRate * 60.0 / t.tempo; // host samples per beat
  const int bpm = (int)std::lround(t.tempo);
  const bool loop = t.looping && t.loopEnd > t.loopStart + 1e-6;
  auto relocate = [&](double ppq, double atOff) {
    // the next sixteenth; if the position is only just past one (a jump or loop that landed
    // inside a block), play that step late rather than skip it
    const double six = ppq * 4.0;
    double first = std::ceil(six - 1e-6);
    if (six - std::floor(six) < 0.25 && std::floor(six) >= 0) first = std::floor(six);
    mNextClock = (long long)std::max(0.0, first) * 6;
    mPendingLocate = true;
    (void)atOff;
  };
  if (!mSeqActive || std::fabs(t.ppq - mExpectedPpq) > 1.0 / 96.0) {
    relocate(t.ppq, 0);
    Push(e0, kEvExtSync, 1);
    Push(e0, kEvTempo, bpm);
    if (!mSeqActive) Push(e0, kEvRun, 1);
    mSeqActive = true;
    mLastTempo = bpm;
  } else if (bpm != mLastTempo) {
    Push(e0, kEvTempo, bpm); mLastTempo = bpm;
  }
  // The firmware plays a step one 96-ppq tick after the clock pulse that starts it (its flam/shift
  // clock runs at 96 ppq). Sending each pulse one tick early puts the hits on the DAW's grid.
  const double early = spb / 96.0;
  double segPpq = t.ppq, segOff = 0; // the block may wrap at the loop end: a second segment starts at loopStart
  for (int guard = 0; guard < 4096; guard++) {
    const double cp = mNextClock / 24.0;
    if (loop && cp >= t.loopEnd - 1e-9 && segPpq < t.loopEnd) {
      const double wrapOff = segOff + (t.loopEnd - segPpq) * spb;
      if (wrapOff >= nFrames) break;
      segPpq = t.loopStart; segOff = wrapOff;
      relocate(t.loopStart, wrapOff);
      continue;
    }
    double off = segOff + (cp - segPpq) * spb - early;
    if (off >= nFrames) break;
    const bool late = off < 0;
    if (late) off = 0;
    const double et = ((double)mHostPos + off) * mRatio;
    // seq_setRunning() rewinds every track, so the run event (queued above) must precede the locate
    if (mPendingLocate && mNextClock % 6 == 0) { Push(et, kEvLocate, (int)(mNextClock / 6)); mPendingLocate = false; }
    if (!mPendingLocate) Push(et, late ? kEvClockLate : kEvClock);
    mNextClock++;
  }
  double endPpq = t.ppq + nFrames / spb;
  if (loop && t.ppq < t.loopEnd && endPpq >= t.loopEnd) endPpq = t.loopStart + (endPpq - t.loopEnd);
  mExpectedPpq = endPpq;
}

template <typename T>
void EngineHost::Process(T** outs, int nOutChans, int nFrames, const HostTime& t, const HostMidi* midi, int nMidi,
                         const std::function<void(int, uint8_t, uint8_t, uint8_t)>& midiOut)
{
  mInProcess = true;
  mLastProcessMs = NowMs();
  if (mLocked.load() || !mApi) {
    mInProcess = false;
    for (int c = 0; c < nOutChans; c++) if (outs[c]) std::fill(outs[c], outs[c] + nFrames, (T)0);
    return;
  }
  if (mSnapReq.load() == 1) { mSnapLen = mApi->stateSave(mSnapBuf.data(), (int)mSnapBuf.size()); mSnapReq = 2; }
  auto has = [&](int c) { return c < nOutChans && outs[c] != nullptr; };
  const bool aux = has(14) && has(15);
  if (aux != mAuxAvail) { mApi->setAuxAvailable(aux); mAuxAvail = aux; }
  int direct = 0;
  for (int v = 0; v < FMD_NUM_VOICES; v++) if (has(2 + 2 * v) && has(3 + 2 * v)) direct |= 1 << v;
  if (direct != mDirectMask) { mApi->setDirectAvailable(direct); mDirectMask = direct; }
  const int nOut = std::min(nOutChans, kOutChans);

  // queue this block's events in time order
  if (mEvHead > 0) { mEvents.erase(mEvents.begin(), mEvents.begin() + (long)mEvHead); mEvHead = 0; }
  DrainPosted();
  Transport(t, nFrames);
  for (int i = 0; i < nMidi; i++)
    Push(((double)mHostPos + midi[i].offset) * mRatio, kEvMidi, midi[i].status, midi[i].d1, midi[i].d2);
  std::stable_sort(mEvents.begin(), mEvents.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });

  for (int i = 0; i < nFrames; i++) {
    const double pos = ((double)mHostPos + i) * mRatio - mLatency;
    while ((double)mReader.Written() <= pos + SincReader::kHalf + 1) RenderBlock();
    for (int c = 0; c < nOut; c++) if (outs[c]) outs[c][i] = (T)mReader.Read(c, pos);
  }
  // MIDI produced by the sequencer, delayed like the audio
  for (auto& m : mMidiOut) {
    const double hostT = (std::get<0>(m) + mLatency) / mRatio - (double)mHostPos;
    midiOut(std::clamp((int)hostT, 0, nFrames - 1), std::get<1>(m), std::get<2>(m), std::get<3>(m));
  }
  mMidiOut.clear();
  mHostPos += nFrames;
  for (int v = 0; v < FMD_NUM_VOICES; v++) {
    const float p = mApi->voicePeak(v);
    if (p > mVoicePeak[v].load(std::memory_order_relaxed)) mVoicePeak[v].store(p, std::memory_order_relaxed);
  }
  for (int c = 0; c < 2; c++) {
    const float p = mApi->masterPeak(c);
    if (p > mMasterPeak[c].load(std::memory_order_relaxed)) mMasterPeak[c].store(p, std::memory_order_relaxed);
  }

  for (int k = 0; k < FMD_NUM_TRACKS; k++) mPlayStep[k].store(mApi->seqPlayStep(k), std::memory_order_relaxed);
  mActivePattern = mApi->seqActivePattern();
  mPendingPattern = mApi->seqPendingPattern();
  mSeqRunning = mApi->seqIsRunning() != 0;
  mInProcess = false;
}

template void EngineHost::Process<float>(float**, int, int, const HostTime&, const HostMidi*, int, const std::function<void(int, uint8_t, uint8_t, uint8_t)>&);
template void EngineHost::Process<double>(double**, int, int, const HostTime&, const HostMidi*, int, const std::function<void(int, uint8_t, uint8_t, uint8_t)>&);

} // namespace fmd
