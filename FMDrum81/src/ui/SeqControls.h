// FMDrum81 - sequencer grid and pattern bank
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Controls.h"
#include "../FMDrum81.h"

namespace fmd { namespace ui {

inline std::string PatternName(int p) { char b[8]; snprintf(b, sizeof b, "%c%02d", 'A' + p / 8, p % 8 + 1); return b; }

// All 64 steps of all 7 tracks. Click toggles a step and selects it; drag paints along the row;
// Alt/Option-click only selects.
class StepGrid : public IControl {
public:
  static constexpr float kW = 15.f, kGap = 2.f, kBarGap = 4.f, kRowH = 24.f, kRowGap = 3.f;
  StepGrid(const IRECT& r, FMDrum81& p) : IControl(r), mP(p) {}
  static float Width() { return 64 * kW + 63 * kGap + 3 * kBarGap; }
  IRECT Cell(int t, int s) const {
    const float x = mRECT.L + s * (kW + kGap) + (s / 16) * kBarGap;
    const float y = mRECT.T + t * (kRowH + kRowGap);
    return IRECT(x, y, x + kW, y + kRowH - 2);
  }
  bool Hit(float x, float y, int& t, int& s) const {
    t = (int)((y - mRECT.T) / (kRowH + kRowGap));
    if (t < 0 || t >= FMD_NUM_TRACKS) return false;
    for (int k = 0; k < 64; k++) { const IRECT c = Cell(t, k); if (x >= c.L - 1 && x <= c.R + 1) { s = k; return true; } }
    return false;
  }
  void Draw(IGraphics& g) override {
    const FmdApi* a = mP.Api(); if (!a) return;
    const int pat = mP.EditPattern();
    for (int t = 0; t < FMD_NUM_TRACKS; t++) {
      const int len = a->trackLength(pat, t);
      const int play = mP.Engine().PlayStep(t);
      const bool muted = a->seqIsMuted(t);
      for (int s = 0; s < 64; s++) {
        const IRECT c = Cell(t, s);
        FmdStep st; a->stepGet(pat, t, s, &st);
        IColor col = s >= len ? kStepOut : ((s / 4) % 2 == 0 ? kStepOff : kStepOffAlt);
        if (st.on && s < len) {
          col = kRed;
          col.A = (int)(110 + 145 * (st.velocity / 127.0));
          if (muted) col = IColor(255, 120, 60, 56);
        } else if (st.on) col = IColor(255, 90, 50, 48);
        g.FillRoundRect(col, c, 4.f);
        if (st.on) {
          if (st.lock1Target || st.lock2Target) g.FillCircle(kBlue, c.MW(), c.B - 4, 2.4f);
          if (st.ratchet) for (int k = 0; k < std::min<int>(st.ratchet + 1, 4); k++) g.FillRect(kBg, IRECT(c.L + 3 + k * 3, c.T + 3, c.L + 4.5f + k * 3, c.T + 7));
          if (st.prob < 100) g.FillTriangle(kBg, c.R - 6, c.T + 1, c.R - 1, c.T + 1, c.R - 1, c.T + 6);
        }
        if (s == play) g.DrawRoundRect(kText, c.GetPadded(-0.5f), 4.f, nullptr, 2.f);
        if (t == mP.mTrack && s == mP.mStep) g.DrawRoundRect(kBlue, c.GetPadded(1.5f), 5.f, nullptr, 2.f);
      }
    }
  }
  bool IsDirty() override { return true; } // follows the play position
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    int t, s; if (!Hit(x, y, t, s)) return;
    mP.mTrack = t; mP.mStep = s; mP.mVoice = FMDrum81::VoiceOfTrack(t);
    mPaintTrack = -1;
    if (mod.A) return;
    const FmdApi* a = mP.Api(); if (!a) return;
    FmdStep st; a->stepGet(mP.EditPattern(), t, s, &st);
    mPaintOn = !st.on;
    if (mPaintOn && st.velocity == 0) st.velocity = 100;
    st.on = mPaintOn; mP.SetStep(t, s, st);
    mPaintTrack = t; mLastPaint = s;
  }
  void OnMouseDrag(float x, float y, float, float, const IMouseMod&) override {
    if (mPaintTrack < 0) return;
    int t, s; if (!Hit(x, mRECT.T + mPaintTrack * (kRowH + kRowGap) + 4, t, s) || s == mLastPaint) return;
    const FmdApi* a = mP.Api(); if (!a) return;
    FmdStep st; a->stepGet(mP.EditPattern(), mPaintTrack, s, &st);
    if (st.on != mPaintOn) { st.on = mPaintOn; if (st.velocity == 0) st.velocity = 100; mP.SetStep(mPaintTrack, s, st); }
    mLastPaint = s; mP.mStep = s;
  }
private:
  FMDrum81& mP; int mPaintTrack = -1, mLastPaint = -1; bool mPaintOn = true;
};

// 64 patterns: click queues the next pattern (or switches at once when stopped).
class PatternBank : public IControl {
public:
  PatternBank(const IRECT& r, FMDrum81& p) : IControl(r), mP(p) {}
  IRECT Cell(int i) const { return mRECT.GetGridCell(i / 8, i % 8, 8, 8).GetPadded(-1.5f); }
  void Draw(IGraphics& g) override {
    const FmdApi* a = mP.Api(); if (!a) return;
    if (++mFrame % 15 == 1) Scan(*a);
    const int act = mP.Engine().ActivePattern(), pend = mP.Engine().PendingPattern();
    for (int i = 0; i < 64; i++) {
      const IRECT c = Cell(i);
      IColor fill = mUsed[i] ? IColor(255, 58, 62, 71) : IColor(255, 26, 27, 31);
      IColor txt = mUsed[i] ? kText : kMuted;
      if (i == act) { fill = kRed; txt = kBg; }
      g.FillRoundRect(fill, c, 3.f);
      if (i == pend && pend != act) g.DrawDottedRect(kRed, c, nullptr, 1.5f, 3.f);
      else g.DrawRoundRect(i == act ? kRed : IColor(255, 47, 50, 58), c, 3.f);
      g.DrawText(Txt(9.f, txt), PatternName(i).c_str(), c);
    }
  }
  bool IsDirty() override { return true; }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    for (int i = 0; i < 64; i++) if (Cell(i).Contains(x, y)) { mP.Engine().PostCmd(EngineHost::kCmdNextPattern, i); return; }
  }
private:
  void Scan(const FmdApi& a) {
    for (int p = 0; p < 64; p++) {
      bool used = false;
      for (int t = 0; t < FMD_NUM_TRACKS && !used; t++) for (int s = 0; s < 64 && !used; s++) { FmdStep st; a.stepGet(p, t, s, &st); used = st.on; }
      mUsed[p] = used;
    }
  }
  FMDrum81& mP; bool mUsed[64] = {}; int mFrame = 0;
};

}} // namespace fmd::ui
