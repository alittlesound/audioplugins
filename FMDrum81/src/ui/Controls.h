// FMDrum81 - custom controls
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <functional>
#include <string>
#include <vector>
#include <cmath>
#include "IControl.h"
#include "IGraphicsPopupMenu.h"
#include "Theme.h"

namespace fmd { namespace ui {
using namespace iplug;
using namespace iplug::igraphics;

// Rounded panel or card drawn behind groups of controls. Ignores the mouse.
class Panel : public IControl {
public:
  Panel(const IRECT& r, const IColor& fill, const IColor& border, float radius = 10.f, const char* title = nullptr, const IColor& titleColor = kText, float titleSize = 13.f)
  : IControl(r), mFill(fill), mBorder(border), mRadius(radius), mTitle(title ? title : ""), mTitleColor(titleColor), mTitleSize(titleSize)
  { mIgnoreMouse = true; }
  void Draw(IGraphics& g) override {
    g.FillRoundRect(mFill, mRECT, mRadius);
    g.DrawRoundRect(mBorder, mRECT, mRadius);
    if (!mTitle.empty()) DrawFit(g, Txt(mTitleSize, mTitleColor, EAlign::Near), mTitle.c_str(), IRECT(mRECT.L + 10, mRECT.T + 4, mRECT.R - 40, mRECT.T + 26));
  }
  void SetTitle(const char* t) { mTitle = t; SetDirty(false); }
private:
  IColor mFill, mBorder; float mRadius; std::string mTitle; IColor mTitleColor; float mTitleSize;
};

// Text drawn from a function each frame (names, positions, status).
// Fixed text (instead of iPlug2's ITextControl, so it gets the small-size boost and fitting).
class Label : public IControl {
public:
  Label(const IRECT& r, const char* s, const IText& t) : IControl(r), mS(s) { mText = t; mIgnoreMouse = true; }
  void Draw(IGraphics& g) override { DrawFit(g, mText, mS.c_str(), mRECT); }
private:
  std::string mS;
};

class DynText : public IControl {
public:
  DynText(const IRECT& r, std::function<std::string()> f, const IText& t) : IControl(r), mF(std::move(f)) { mText = t; mIgnoreMouse = true; }
  void Draw(IGraphics& g) override { const std::string s = mF(); DrawFit(g, mText, s.c_str(), mRECT); }
  bool IsDirty() override { const std::string s = mF(); if (s != mLast) { mLast = s; return true; } return IControl::IsDirty(); }
private:
  std::function<std::string()> mF; std::string mLast;
};

// Dice icon (used on every randomize button).
inline void DrawDice(IGraphics& g, const IRECT& r, const IColor& c)
{
  const float s = std::min(r.W(), r.H()) * 0.62f;
  const IRECT d = r.GetCentredInside(s, s);
  g.DrawRoundRect(c, d, s * 0.2f, nullptr, 1.6f);
  const float dot = s * 0.09f;
  g.FillCircle(c, d.L + s * 0.3f, d.T + s * 0.3f, dot);
  g.FillCircle(c, d.MW(), d.MH(), dot);
  g.FillCircle(c, d.R - s * 0.3f, d.B - s * 0.3f, dot);
}

// Button with a callback; optional "is on" function to light it red, or an icon.
class Button : public IControl {
public:
  enum class Icon { None, Dice, Grip };
  Button(const IRECT& r, const char* label, std::function<void(IControl*)> action, std::function<bool()> isOn = nullptr,
         float textSize = 12.f, Icon icon = Icon::None, IColor iconColor = kRed)
  : IControl(r), mLabel(label ? label : ""), mAction(std::move(action)), mIsOn(std::move(isOn)), mSize(textSize), mIcon(icon), mIconColor(iconColor) {}
  void Draw(IGraphics& g) override {
    const bool on = mIsOn && mIsOn();
    const IColor fill = on ? kRed : (mMouseIsOver ? kBorder : kRaised);
    if (mIcon == Icon::Grip) {
      g.FillRoundRect(kWell, mRECT, 6.f);
      g.DrawDottedRect(kRed, mRECT.GetPadded(-0.5f), nullptr, 1.f, 3.f);
    } else {
      g.FillRoundRect(fill, mRECT, 6.f);
      g.DrawRoundRect(on ? kRed : kBorderHi, mRECT, 6.f);
    }
    IRECT tr = mRECT;
    if (mIcon == Icon::Dice) {
      const IRECT ir = mLabel.empty() ? mRECT : IRECT(mRECT.L + 4, mRECT.T, mRECT.L + 4 + mRECT.H(), mRECT.B);
      DrawDice(g, ir, on ? kBg : mIconColor);
      tr.L = ir.R;
    } else if (mIcon == Icon::Grip) {
      const IRECT ir(mRECT.L + 6, mRECT.T, mRECT.L + 6 + mRECT.H() * 0.6f, mRECT.B);
      for (int i = 0; i < 2; i++) for (int j = 0; j < 3; j++) g.FillCircle(kRed, ir.L + 3 + i * 5, ir.MH() - 5 + j * 5, 1.3f);
      tr.L = ir.R;
    }
    if (!mLabel.empty()) DrawFit(g, Txt(mSize, on ? kBg : (mIcon == Icon::Grip ? kRedText : kText)), mLabel.c_str(), tr);
  }
  bool IsDirty() override { const bool on = mIsOn && mIsOn(); if (on != mWasOn) { mWasOn = on; return true; } return IControl::IsDirty(); }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override { if (mAction) mAction(this); SetDirty(false); }
  void OnMouseOver(float x, float y, const IMouseMod& mod) override { IControl::OnMouseOver(x, y, mod); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
  void SetLabel(const char* l) { mLabel = l; SetDirty(false); }
protected:
  std::string mLabel; std::function<void(IControl*)> mAction; std::function<bool()> mIsOn; float mSize; Icon mIcon; IColor mIconColor; bool mWasOn = false;
};

// Button that opens a list built on demand; the chosen index goes to onPick. Can also prompt for text.
class MenuButton : public Button {
public:
  MenuButton(const IRECT& r, std::function<std::string()> label, std::function<void(IPopupMenu&)> build,
             std::function<void(int, MenuButton*)> onPick, float textSize = 12.f)
  : Button(r, "", nullptr, nullptr, textSize), mLabelF(std::move(label)), mBuild(std::move(build)), mOnPick(std::move(onPick)) {}
  void Draw(IGraphics& g) override {
    mLabel = mLabelF ? mLabelF() : "";
    g.FillRoundRect(kWell, mRECT, 6.f);
    g.DrawRoundRect(mMouseIsOver ? kBorderHi : kBorder, mRECT, 6.f);
    DrawFit(g, Txt(mSize, kText, EAlign::Near), mLabel.c_str(), mRECT.GetPadded(-9, 0, -16, 0));
    g.FillTriangle(kMuted, mRECT.R - 13, mRECT.MH() - 2, mRECT.R - 7, mRECT.MH() - 2, mRECT.R - 10, mRECT.MH() + 2);
  }
  bool IsDirty() override { const std::string l = mLabelF ? mLabelF() : ""; if (l != mLabel) return true; return Button::IsDirty(); }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    mMenu.Clear();
    if (mBuild) mBuild(mMenu);
    GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
  }
  void OnPopupMenuSelection(IPopupMenu* pMenu, int) override { if (pMenu && pMenu->GetChosenItemIdx() >= 0 && mOnPick) mOnPick(pMenu->GetChosenItemIdx(), this); SetDirty(false); }
  void AskText(const char* initial, std::function<void(const char*)> done) { mOnText = std::move(done); GetUI()->CreateTextEntry(*this, Txt(mSize, kText, EAlign::Near), mRECT, initial); }
  void OnTextEntryCompletion(const char* str, int) override { if (mOnText) mOnText(str); mOnText = nullptr; SetDirty(false); }
private:
  std::function<std::string()> mLabelF; std::function<void(IPopupMenu&)> mBuild; std::function<void(int, MenuButton*)> mOnPick;
  std::function<void(const char*)> mOnText; IPopupMenu mMenu;
};

// Knob bound to a plugin parameter: red value arc, white pointer, label and value underneath.
class ArcKnob : public IKnobControlBase {
public:
  ArcKnob(const IRECT& r, int paramIdx, const char* label, bool bipolar = false, const IColor& accent = kRed)
  : IKnobControlBase(r, paramIdx), mLabel(label), mAccent(accent), mBipolar(bipolar) { mDblAsSingleClick = false; }
  void Draw(IGraphics& g) override {
    const float d = std::min(mRECT.W() - 10.f, mRECT.H() - 32.f);
    const float cx = mRECT.MW(), cy = mRECT.T + d / 2 + 2, rad = d / 2 - 3;
    g.FillCircle(IColor(255, 27, 29, 33), cx, cy, rad);
    g.DrawArc(kBorder, cx, cy, rad, -135.f, 135.f, nullptr, 3.5f);
    const double v = GetValue();
    const float va = -135.f + 270.f * (float)v;
    if (mBipolar) { if (std::fabs(va) > 0.5f) g.DrawArc(mAccent, cx, cy, rad, std::min(0.f, va), std::max(0.f, va), nullptr, 3.5f); }
    else if (v > 0.001) g.DrawArc(mAccent, cx, cy, rad, -135.f, va, nullptr, 3.5f);
    const float a = (float)((-135.0 + 270.0 * v) * M_PI / 180.0);
    g.DrawLine(kText, cx, cy, cx + std::sin(a) * (rad - 4), cy - std::cos(a) * (rad - 4), nullptr, 2.4f);
    DrawFit(g, Txt(10.f, kTextDim), mLabel.c_str(), IRECT(mRECT.L, cy + rad + 4, mRECT.R, cy + rad + 19));
    WDL_String s; if (GetParam()) GetParam()->GetDisplay(s);
    DrawFit(g, Txt(9.f, kMuted), s.Get(), IRECT(mRECT.L, cy + rad + 18, mRECT.R, cy + rad + 33));
  }
  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override { SetValueToDefault(); }
private:
  std::string mLabel; IColor mAccent; bool mBipolar;
};

// "FMDrum81" wordmark: the number in red right after the name.
class Wordmark : public IControl {
public:
  Wordmark(const IRECT& r) : IControl(r) { mIgnoreMouse = true; }
  void Draw(IGraphics& g) override {
    const IText a = Txt(23.f, kText, EAlign::Near), b = Txt(23.f, kRed, EAlign::Near), c = Txt(10.f, kMuted, EAlign::Near);
    IRECT m; g.MeasureText(a, "FMDrum", m);
    g.DrawText(a, "FMDrum", mRECT);
    IRECT r2 = mRECT; r2.L += m.W() + 1; g.DrawText(b, "81", r2);
    IRECT m2; g.MeasureText(b, "81", m2);
    IRECT r3 = r2; r3.L += m2.W() + 8; r3.T += 5; g.DrawText(c, "v" PLUG_VERSION_STR, r3);
  }
};

// Box showing a parameter's value text; click opens a list of every value.
class MenuBox : public IControl {
public:
  MenuBox(const IRECT& r, int paramIdx, const char* label) : IControl(r, paramIdx), mLabel(label ? label : "") {}
  void Draw(IGraphics& g) override {
    const IRECT box = mLabel.empty() ? mRECT : IRECT(mRECT.L, mRECT.T + 6, mRECT.R, mRECT.T + 32);
    g.FillRoundRect(kWell, box, 5.f);
    g.DrawRoundRect(mMouseIsOver ? kBorderHi : kBorder, box, 5.f);
    WDL_String s; if (GetParam()) GetParam()->GetDisplay(s);
    DrawFit(g, Txt(10.f, kText), s.Get(), box.GetPadded(-3, 0, -3, 0));
    if (!mLabel.empty()) DrawFit(g, Txt(10.f, kTextDim), mLabel.c_str(), IRECT(mRECT.L - 2, box.B + 2, mRECT.R + 2, box.B + 18));
  }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    const IParam* p = GetParam(); if (!p) return;
    mMenu.Clear();
    const int lo = (int)p->GetMin(), hi = (int)p->GetMax();
    for (int v = lo; v <= hi; v++) {
      WDL_String s; p->GetDisplay((double)v, false, s);
      auto* item = mMenu.AddItem(s.Get());
      if (v == (int)p->Value()) item->SetChecked(true);
    }
    GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
  }
  void OnPopupMenuSelection(IPopupMenu* pMenu, int valIdx) override {
    if (!pMenu) return;
    const IParam* p = GetParam();
    const int idx = pMenu->GetChosenItemIdx();
    if (idx < 0 || !p) return;
    SetValue(p->ToNormalized(p->GetMin() + idx));
    SetDirty(true);
  }
  void OnMouseOver(float x, float y, const IMouseMod& mod) override { IControl::OnMouseOver(x, y, mod); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
private:
  std::string mLabel; IPopupMenu mMenu;
};

// Peak meter: -48 dB to 0 dB, falls back smoothly, red above -6 dB.
class LevelMeter : public IControl {
public:
  LevelMeter(const IRECT& r, std::function<float()> takePeak) : IControl(r), mTake(std::move(takePeak)) { mIgnoreMouse = true; }
  void Draw(IGraphics& g) override {
    g.FillRoundRect(kWell, mRECT, 2.f);
    const float h = mRECT.H() - 4, y0 = mRECT.B - 2;
    const float top = y0 - h * mLevel;
    const float hot = y0 - h * (42.f / 48.f);
    if (mLevel > 0.f) {
      g.FillRect(IColor(255, 190, 186, 178), IRECT(mRECT.L + 1, std::max(top, hot), mRECT.R - 1, y0));
      if (top < hot) g.FillRect(kRed, IRECT(mRECT.L + 1, top, mRECT.R - 1, hot));
    }
  }
  bool IsDirty() override {
    const float p = mTake ? mTake() : 0.f;
    const float db = p > 1e-6f ? 20.f * std::log10(p) : -100.f;
    const float target = std::max(0.f, std::min(1.f, (db + 48.f) / 48.f));
    const float next = std::max(target, mLevel - 0.04f);
    if (std::fabs(next - mLevel) < 0.002f) return false;
    mLevel = next; return true;
  }
private:
  std::function<float()> mTake; float mLevel = 0.f;
};

// Vertical fader bound to a parameter.
class Fader : public ISliderControlBase {
public:
  Fader(const IRECT& r, int paramIdx) : ISliderControlBase(r, paramIdx, EDirection::Vertical, DEFAULT_GEARING, 14.f) {}
  void Draw(IGraphics& g) override {
    g.FillRoundRect(kWell, mRECT, 6.f);
    g.DrawRoundRect(kBorder, mRECT, 6.f);
    g.FillRect(kBorder, IRECT(mRECT.MW() - 1, mRECT.T + 8, mRECT.MW() + 1, mRECT.B - 8));
    const float y = mRECT.B - 8 - (float)GetValue() * (mRECT.H() - 16);
    const IRECT cap(mRECT.L + 3, y - 7, mRECT.R - 3, y + 7);
    g.FillRoundRect(kCap, cap, 3.f);
    g.DrawLine(kBg, cap.L + 3, cap.MH(), cap.R - 3, cap.MH(), nullptr, 1.5f);
  }
  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override { SetValueToDefault(); }
};

// A labelled value that is not a host parameter (step and track settings). Drag up/down or use the
// wheel to change it; click opens a list when `listed` is true; double-click resets.
class ValueBox : public IControl {
public:
  struct Spec {
    std::string label; int lo = 0, hi = 127, dflt = 0; bool listed = false; bool labelLeft = true; float boxW = 46.f;
    std::function<int()> get; std::function<void(int)> set; std::function<std::string(int)> text;
  };
  ValueBox(const IRECT& r, Spec s) : IControl(r), mS(std::move(s)) {}
  void Draw(IGraphics& g) override {
    IRECT box = mRECT;
    if (!mS.label.empty() && mS.labelLeft) {
      box = IRECT(mRECT.R - mS.boxW, mRECT.T, mRECT.R, mRECT.B);
      DrawFit(g, Txt(10.f, kMuted, EAlign::Far), mS.label.c_str(), IRECT(mRECT.L, mRECT.T, box.L - 4, mRECT.B));
    }
    g.FillRoundRect(kWell, box, 5.f);
    g.DrawRoundRect(mMouseIsOver ? kBorderHi : kBorder, box, 5.f);
    const int v = mS.get ? mS.get() : 0;
    const std::string t = mS.text ? mS.text(v) : std::to_string(v);
    DrawFit(g, Txt(10.f), t.c_str(), box.GetPadded(-2, 0, -2, 0));
  }
  bool IsDirty() override { const int v = mS.get ? mS.get() : 0; if (v != mLast) { mLast = v; return true; } return IControl::IsDirty(); }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    mDragAcc = 0; mStart = mS.get ? mS.get() : 0; mDragged = false;
  }
  void OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod) override {
    mDragged = true;
    const float range = (float)(mS.hi - mS.lo);
    mDragAcc -= dY * (mod.S ? 0.1f : std::max(0.15f, range / 150.f));
    Set(mStart + (int)std::lround(mDragAcc));
  }
  void OnMouseUp(float x, float y, const IMouseMod& mod) override {
    if (mDragged || !mS.listed) return;
    mMenu.Clear();
    const int cur = mS.get ? mS.get() : 0;
    for (int v = mS.lo; v <= mS.hi; v++) { auto* it = mMenu.AddItem((mS.text ? mS.text(v) : std::to_string(v)).c_str()); if (v == cur) it->SetChecked(true); }
    GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
  }
  void OnPopupMenuSelection(IPopupMenu* pMenu, int) override { if (pMenu && pMenu->GetChosenItemIdx() >= 0) Set(mS.lo + pMenu->GetChosenItemIdx()); }
  void OnMouseWheel(float x, float y, const IMouseMod& mod, float d) override { Set((mS.get ? mS.get() : 0) + (d > 0 ? 1 : -1)); }
  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override { Set(mS.dflt); }
  void OnMouseOver(float x, float y, const IMouseMod& mod) override { IControl::OnMouseOver(x, y, mod); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
private:
  void Set(int v) { v = std::max(mS.lo, std::min(mS.hi, v)); if (mS.set) mS.set(v); SetDirty(false); }
  Spec mS; int mLast = -99999; float mDragAcc = 0; int mStart = 0; bool mDragged = false; IPopupMenu mMenu;
};

// Horizontal slider for a 0..1 value that is not a parameter (randomize amount).
class AmountSlider : public IControl {
public:
  AmountSlider(const IRECT& r, std::function<double()> get, std::function<void(double)> set) : IControl(r), mGet(std::move(get)), mSet(std::move(set)) {}
  void Draw(IGraphics& g) override {
    const IRECT tr(mRECT.L, mRECT.MH() - 3, mRECT.R - 34, mRECT.MH() + 3);
    g.FillRoundRect(kWell, tr, 3.f); g.DrawRoundRect(kBorder, tr, 3.f);
    const double v = mGet();
    g.FillRoundRect(kRed, IRECT(tr.L, tr.T, tr.L + (float)v * tr.W(), tr.B), 3.f);
    char b[16]; snprintf(b, sizeof b, "%d%%", (int)std::lround(v * 100));
    DrawFit(g, Txt(10.f), b, IRECT(tr.R + 2, mRECT.T, mRECT.R, mRECT.B));
  }
  void OnMouseDown(float x, float y, const IMouseMod& m) override { Upd(x); }
  void OnMouseDrag(float x, float y, float, float, const IMouseMod&) override { Upd(x); }
private:
  void Upd(float x) { const float w = mRECT.W() - 34; mSet(std::max(0.0, std::min(1.0, (double)(x - mRECT.L) / w))); SetDirty(false); }
  std::function<double()> mGet; std::function<void(double)> mSet;
};

}} // namespace fmd::ui
