// Halo - the panel's controls
// SPDX-License-Identifier: MIT
#pragma once
#include <functional>
#include <string>
#include <cmath>
#include <algorithm>
#include "IControl.h"
#include "IGraphicsPopupMenu.h"
#include "Theme.h"

namespace haloplug { namespace ui {
using namespace iplug;
using namespace iplug::igraphics;

// The text made smaller, if need be, so that s fits in maxW (the 75% size draws text larger than the layout).
inline IText Fit(IGraphics& g, IText t, const char* s, float maxW)
{
  IRECT b;
  const float w = g.MeasureText(t, s, b);
  if (w > maxW && w > 0) t.mSize *= maxW / w;
  return t;
}

// Text with extra space between the letters (the panel's headings), aligned as t.mAlign says within r.
// Each letter goes where the whole string up to it ends (so kerning is kept), plus the extra space.
inline void DrawSpaced(IGraphics& g, const IText& t, const char* s, const IRECT& r, float spacing)
{
  IText one = t; one.mAlign = EAlign::Near;
  if (TextBoost(g) > 1.f) spacing *= 0.5f;   // larger letters at 75%: less space between them
  const std::string str(s);
  // Split into letters (UTF-8: a letter can be several bytes, such as the dot in "RESONATOR \u00B7 MODEL").
  std::vector<size_t> at;
  for (size_t i = 0; i < str.size(); ++i) if ((static_cast<unsigned char>(str[i]) & 0xC0) != 0x80) at.push_back(i);
  const size_t n = at.size();
  at.push_back(str.size());
  // NanoVG measures ink, not advance: a marker after each prefix turns ink width into advance (spaces count).
  std::vector<float> pre(n + 1, 0.f);
  IRECT b0; const float bar = g.MeasureText(one, "|", b0);
  for (size_t i = 1; i <= n; ++i) { IRECT b; pre[i] = g.MeasureText(one, (str.substr(0, at[i]) + "|").c_str(), b) - bar; }
  float total = pre[n] + spacing * (n ? n - 1 : 0);
  if (total > r.W() && n > 1) {          // too wide: less space between letters, then smaller letters
    spacing = std::max(0.f, (r.W() - pre[n]) / (n - 1));
    total = pre[n] + spacing * (n - 1);
    if (total > r.W()) {
      IText smaller = t; smaller.mSize *= r.W() / total;
      DrawSpaced(g, smaller, s, r, 0.f);
      return;
    }
  }
  const float x0 = t.mAlign == EAlign::Near ? r.L : (t.mAlign == EAlign::Far ? r.R - total : r.MW() - total / 2);
  for (size_t i = 0; i < n; ++i) {
    const std::string letter = str.substr(at[i], at[i + 1] - at[i]);
    if (letter == " ") continue;
    const float x = x0 + pre[i] + spacing * i;
    g.DrawText(one, letter.c_str(), IRECT(x, r.T, x + (pre[i + 1] - pre[i]) + 8, r.B));
  }
}

// Draws whatever the function draws; redrawn when the key function's answer changes.
class DrawFn : public IControl {
public:
  DrawFn(const IRECT& r, std::function<void(IGraphics&, const IRECT&)> draw, std::function<std::string()> key = nullptr)
  : IControl(r), mDraw(std::move(draw)), mKey(std::move(key)) { mIgnoreMouse = true; }
  void Draw(IGraphics& g) override { mDraw(g, mRECT); }
  bool IsDirty() override {
    if (mKey) { std::string k = mKey(); if (k != mLast) { mLast = std::move(k); return true; } }
    return IControl::IsDirty();
  }
private:
  std::function<void(IGraphics&, const IRECT&)> mDraw;
  std::function<std::string()> mKey;
  std::string mLast;
};

// The dice drawn on every randomize button.
inline void DrawDice(IGraphics& g, const IRECT& r, const IColor& c)
{
  const float s = std::min(r.W(), r.H());
  const IRECT d = r.GetCentredInside(s, s);
  g.DrawRoundRect(c, d.GetPadded(-s * 0.1f), s * 0.2f, nullptr, 2.f);
  const float dot = s * 0.085f;
  g.FillCircle(c, d.L + s * 0.325f, d.T + s * 0.325f, dot);
  g.FillCircle(c, d.MW(), d.MH(), dot);
  g.FillCircle(c, d.R - s * 0.325f, d.B - s * 0.325f, dot);
}

// A button with an action. Looks: outlined white, or dark when "on". Optional dice icon before the label.
class Button : public IControl {
public:
  Button(const IRECT& r, const char* label, std::function<void()> action, std::function<bool()> isOn = nullptr,
         float size = 17.f, bool dice = false, const IColor& border = kDark)
  : IControl(r), mLabel(label ? label : ""), mAction(std::move(action)), mIsOn(std::move(isOn)), mSize(size), mDice(dice), mBorder(border) {}
  void Draw(IGraphics& g) override {
    const bool on = mIsOn && mIsOn();
    g.FillRoundRect(on ? kDark : (mMouseIsOver ? IColor(255, 246, 244, 239) : kWhite), mRECT, 8.f);
    g.DrawRoundRect(on ? kDark : mBorder, mRECT.GetPadded(-1.f), 8.f, nullptr, 2.f);
    IRECT tr = mRECT;
    if (mDice) {
      const float s = std::min(22.f, mRECT.H() - 12.f);
      const IRECT ir = mLabel.empty() ? mRECT.GetCentredInside(s, s) : IRECT(mRECT.L + 12, mRECT.MH() - s / 2, mRECT.L + 12 + s, mRECT.MH() + s / 2);
      DrawDice(g, ir, on ? kWhite : kDark);
      tr.L = ir.R + 4;
    }
    if (!mLabel.empty()) g.DrawText(Fit(g, Txt(g, mSize, on ? kWhite : kDark, kSemi), mLabel.c_str(), tr.W() - 10), mLabel.c_str(), tr);
  }
  bool IsDirty() override { const bool on = mIsOn && mIsOn(); if (on != mWasOn) { mWasOn = on; return true; } return IControl::IsDirty(); }
  void OnMouseDown(float, float, const IMouseMod&) override { if (mAction) mAction(); SetDirty(false); }
  void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
private:
  std::string mLabel; std::function<void()> mAction; std::function<bool()> mIsOn; float mSize; bool mDice; IColor mBorder; bool mWasOn = false;
};

// Knob bound to a parameter. Styles follow the MPC panel: big dark knobs with a teal arc, small white
// attenuverters with a red pointer, LFO knobs (teal speed, red amount).
class Knob : public IKnobControlBase {
public:
  enum class Style { Big, Mid, Atten, Lfo };
  Knob(const IRECT& r, int paramIdx, Style style, bool bipolar = false, const IColor& arc = kArc)
  : IKnobControlBase(r, paramIdx, EDirection::Vertical, 2.0), mStyle(style), mBipolar(bipolar), mArcColor(arc) {}
  void Draw(IGraphics& g) override {
    // size, ring radius, ring width, body radius, pointer from, pointer to, pointer width
    float s, rr, sw, body, p0, p1, pw;
    switch (mStyle) {
      case Style::Big:   s = 112; rr = 50; sw = 6; body = 39; p0 = 11; p1 = 31; pw = 5; break;
      case Style::Mid:   s = 88;  rr = 39; sw = 6; body = 30; p0 = 8;  p1 = 24; pw = 5; break;
      case Style::Atten: s = 72;  rr = 31; sw = 5; body = 22; p0 = 6;  p1 = 19; pw = 4; break;
      default:           s = 80;  rr = 35; sw = 5; body = 26; p0 = 7;  p1 = 21; pw = 4; break;
    }
    (void)s;
    const float cx = mRECT.MW(), cy = mRECT.MH();
    g.DrawArc(kTrack, cx, cy, rr, -135.f, 135.f, nullptr, sw);
    const double v = GetValue();
    const float a = -135.f + 270.f * (float)v;
    if (mStyle != Style::Atten) {
      if (mBipolar) { if (std::fabs(a) > 0.5f) g.DrawArc(mArcColor, cx, cy, rr, std::min(0.f, a), std::max(0.f, a), nullptr, sw); }
      else if (a > -134.5f) g.DrawArc(mArcColor, cx, cy, rr, -135.f, a, nullptr, sw);
    }
    const bool atten = mStyle == Style::Atten;
    g.FillCircle(atten ? kWhite : kDark, cx, cy, body);
    if (atten) g.DrawCircle(kDark, cx, cy, body, nullptr, 2.f);
    const float ar = a * (float)M_PI / 180.f;
    g.DrawLine(atten ? kRed : kWhite, cx + std::sin(ar) * p0, cy - std::cos(ar) * p0, cx + std::sin(ar) * p1, cy - std::cos(ar) * p1, nullptr, pw);
  }
  void OnMouseDblClick(float, float, const IMouseMod&) override { SetValueToDefault(); }
private:
  Style mStyle; bool mBipolar; IColor mArcColor;
};

// One choice of an option parameter (model, voices, LFO shape, LFO mode): dark when chosen.
class OptionButton : public IControl {
public:
  using IconFn = std::function<void(IGraphics&, const IRECT&, const IColor&)>;
  OptionButton(const IRECT& r, int paramIdx, int option, const char* label, float size = 19.f, EAlign align = EAlign::Center, IconFn icon = nullptr)
  : IControl(r, paramIdx), mOption(option), mLabel(label ? label : ""), mSize(size), mAlign(align), mIcon(std::move(icon)) {}
  void Draw(IGraphics& g) override {
    const bool on = GetParam() && GetParam()->Int() == mOption;
    g.FillRoundRect(on ? kDark : (mMouseIsOver ? IColor(255, 246, 244, 239) : kWhite), mRECT, 7.f);
    g.DrawRoundRect(kDark, mRECT.GetPadded(-1.f), 7.f, nullptr, 2.f);
    const IColor fg = on ? kWhite : kDark;
    if (mIcon) mIcon(g, mRECT, fg);
    else g.DrawText(Fit(g, Txt(g, mSize, fg, kSemi, mAlign), mLabel.c_str(), mRECT.W() - (mAlign == EAlign::Near ? 24 : 6)), mLabel.c_str(), mAlign == EAlign::Near ? mRECT.GetPadded(-16.f, 0, 0, 0) : mRECT);
  }
  void OnMouseDown(float, float, const IMouseMod&) override {
    if (!GetParam()) return;
    SetValue(GetParam()->ToNormalized(mOption));
    SetDirty(true);
  }
  void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
private:
  int mOption; std::string mLabel; float mSize; EAlign mAlign; IconFn mIcon;
};

// LFO destination: shows the choice, opens a list.
class Dropdown : public IControl {
public:
  Dropdown(const IRECT& r, int paramIdx) : IControl(r, paramIdx) {}
  void Draw(IGraphics& g) override {
    g.FillRoundRect(kWhite, mRECT, 8.f);
    g.DrawRoundRect(kDark, mRECT.GetPadded(-1.f), 8.f, nullptr, 2.f);
    WDL_String s; if (GetParam()) GetParam()->GetDisplay(s);
    g.DrawText(Fit(g, Txt(g, 17.f, kInk, kBold, EAlign::Near), s.Get(), mRECT.W() - 36), s.Get(), mRECT.GetPadded(-10.f, 0, -24.f, 0));
    const float x = mRECT.R - 18, y = mRECT.MH();
    g.FillTriangle(kDark, x - 6, y - 3, x + 6, y - 3, x, y + 4);
  }
  void OnMouseDown(float, float, const IMouseMod&) override {
    if (!GetParam()) return;
    mMenu.Clear();
    for (int i = 0; i < GetParam()->NDisplayTexts(); i++) {
      auto* it = mMenu.AddItem(GetParam()->GetDisplayText(i));
      if (i == GetParam()->Int()) it->SetChecked(true);
    }
    GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
  }
  void OnPopupMenuSelection(IPopupMenu* menu, int) override {
    if (menu && menu->GetChosenItemIdx() >= 0 && GetParam()) {
      SetValue(GetParam()->ToNormalized(menu->GetChosenItemIdx()));
      SetDirty(true);
    }
  }
private:
  IPopupMenu mMenu;
};

// Pitch Follow switch: only there in Audio mode (drawn empty and ignoring clicks otherwise).
class FollowToggle : public IControl {
public:
  FollowToggle(const IRECT& r, int paramIdx, std::function<bool()> shown) : IControl(r, paramIdx), mShown(std::move(shown)) {}
  void Draw(IGraphics& g) override {
    if (!mShown()) return;
    const bool on = GetParam() && GetParam()->Bool();
    g.FillRoundRect(kWhite, mRECT, 7.f);
    g.DrawRoundRect(kRed, mRECT.GetPadded(-1.f), 7.f, nullptr, 2.f);
    g.DrawText(Fit(g, Txt(g, 15.f, kRed, kBold, EAlign::Near), "PITCH FOLLOW", mRECT.W() - 9 - 54), "PITCH FOLLOW", mRECT.GetPadded(-9.f, 0, 0, 0));
    const IRECT badge(mRECT.R - 46, mRECT.MH() - 11, mRECT.R - 8, mRECT.MH() + 11);
    if (on) g.FillRoundRect(kRed, badge, 5.f);
    else g.DrawRoundRect(kRed, badge, 5.f, nullptr, 1.5f);
    g.DrawText(Fit(g, Txt(g, 14.f, on ? kWhite : kRed, kBold), "OFF", badge.W() - 6), on ? "ON" : "OFF", badge);
  }
  bool IsDirty() override { const bool s = mShown(); if (s != mWasShown) { mWasShown = s; return true; } return IControl::IsDirty(); }
  void OnMouseDown(float, float, const IMouseMod&) override {
    if (!mShown() || !GetParam()) return;
    SetValue(GetParam()->Bool() ? 0. : 1.);
    SetDirty(true);
  }
private:
  std::function<bool()> mShown; bool mWasShown = false;
};

}} // namespace haloplug::ui
