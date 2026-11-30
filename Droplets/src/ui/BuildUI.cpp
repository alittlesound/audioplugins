// Droplets - builds the panel (layout from the approved mockup, "Droplets panel mockups", in 1600-wide layout units)
// SPDX-License-Identifier: MIT
#include "BuildUI.h"
#include "Controls.h"
#include "../Droplets.h"
#include <cstdio>
#include <string>
#include <vector>

namespace dropletsplug { namespace ui {

namespace {

// ---------------------------------------------------------------- LFO tags

// An LFO reaches one of the eight sound controls through that control's attenuverter (as a CV input did on the
// module); Seed and Freeze are gate inputs, always open.
struct Mods { std::vector<int> lfos; bool open; bool on; };
Mods ModsFor(Droplets& p, int dest) {
  Mods m;
  for (int l = 0; l < kNumLfos; l++) if (p.GetParam(LfoParam(l, kLfoDest))->Int() == dest) m.lfos.push_back(l + 1);
  m.open = dest > DEST_REVERB || std::fabs(p.GetParam(KnobParam(K_ATT_DENSITY + dest - DEST_DENSITY))->Value()) > 0.0001;
  m.on = p.GetParam(DestOnParam(dest))->Bool();
  return m;
}
std::string ModsKey(Droplets& p, int dest) {
  const Mods m = ModsFor(p, dest);
  std::string k = std::string(m.open ? "o" : "c") + (m.on ? "+" : "-");
  for (int n : m.lfos) k += std::to_string(n) + ",";
  return k;
}

// One small square per LFO number. Filled: the LFO reaches the knob. Outlined: the attenuverter is at 0. Grey: this
// destination's LFOs are switched off (drawer bar).
float DrawSquares(IGraphics& g, const Mods& m, float x, float midY) {
  const bool filled = m.open && m.on;
  const IColor c = m.on ? kLfoTeal : kInkDim;
  for (int n : m.lfos) {
    const IRECT sq(x, midY - 10, x + 18, midY + 10);
    if (filled) g.FillRoundRect(c, sq, 4.f);
    else g.DrawRoundRect(c, sq.GetPadded(-0.75f), 4.f, nullptr, 1.5f);
    g.DrawText(Txt(g, 13.f, filled ? kWhite : c), std::to_string(n).c_str(), sq);
    x += 21;
  }
  return x;
}

void AddModTags(IGraphics* g, Droplets& p, const IRECT& r, int dest, bool centred = false) {
  auto* c = new DrawFn(r, [&p, dest, centred](IGraphics& gr, const IRECT& rr) {
    const Mods m = ModsFor(p, dest);
    if (m.lfos.empty()) return;
    const float w = 36 + 21.f * m.lfos.size();
    const float x = centred ? rr.MW() - w / 2 : rr.L;
    gr.DrawText(Txt(gr, 13.f, m.on ? kLfoTeal : kInkDim, kBold, EAlign::Near), "LFO", IRECT(x, rr.T, x + 34, rr.B));
    DrawSquares(gr, m, x + 33, rr.MH());
  }, [&p, dest]() { return ModsKey(p, dest); });
  c->SetTooltip(dest <= DEST_REVERB ? "LFOs aimed here. Outlined: the attenuverter is at 0, so they have no effect yet. Grey: switched off in the LFO bar."
                                    : "LFOs aimed here. Grey: switched off in the LFO bar.");
  g->AttachControl(c);
}

// The drawer bar's chips: one per destination with LFOs aimed at it. A click switches that destination's LFOs off or
// on (their settings stay); switched off, the chip and its squares are grey.
struct ChipBar : public IControl {
  Droplets& mP; std::vector<std::pair<int, IRECT>> mChips; std::string mLast;
  ChipBar(const IRECT& r, Droplets& p) : IControl(r), mP(p) {}
  void Draw(IGraphics& g) override {
    mChips.clear();
    float x = mRECT.L;
    int used = 0;
    for (int d = DEST_DENSITY; d < DEST_LAST; d++) {
      const Mods m = ModsFor(mP, d);
      if (m.lfos.empty()) continue;
      used += (int)m.lfos.size();
      const IColor c = m.on ? kLfoTeal : kInkDim;
      IRECT b; const float tw = g.MeasureText(Txt(g, 16.f, c, kSemi, EAlign::Near), kDestNames[d], b);
      const float w = 12 + tw + 8 + 21.f * m.lfos.size() + 3;
      if (x + w > mRECT.R) break;
      const IRECT chip(x, mRECT.MH() - 16, x + w, mRECT.MH() + 16);
      g.FillRoundRect(m.on ? kWhite : IColor(255, 226, 223, 216), chip, 6.f);
      g.DrawRoundRect(c, chip.GetPadded(-0.75f), 6.f, nullptr, 1.5f);
      g.DrawText(Txt(g, 16.f, c, kSemi, EAlign::Near), kDestNames[d], IRECT(x + 12, chip.T, x + 12 + tw + 4, chip.B));
      if (!m.on) g.DrawLine(c, x + 10, mRECT.MH() + 1, x + 14 + tw, mRECT.MH() + 1, nullptr, 1.5f);
      DrawSquares(g, m, x + 12 + tw + 8, mRECT.MH());
      mChips.push_back({ d, chip });
      x += w + 8;
    }
    char t[64]; snprintf(t, sizeof t, used ? "%d of %d LFOs in use \xC2\xB7 click a name to switch it off" : "%d of %d LFOs in use", used, kNumLfos);
    g.DrawText(Fit(g, Txt(g, 16.f, kInkDim, kRegular, EAlign::Near), t, std::max(40.f, mRECT.R - x - 6)), t, IRECT(x + 6, mRECT.T, mRECT.R, mRECT.B));
  }
  bool IsDirty() override {
    std::string k; for (int d = DEST_DENSITY; d < DEST_LAST; d++) k += ModsKey(mP, d) + "|";
    if (k != mLast) { mLast = k; return true; }
    return IControl::IsDirty();
  }
  void OnMouseDown(float x, float y, const IMouseMod&) override {
    for (auto& c : mChips) if (c.second.Contains(x, y)) {
      const int idx = DestOnParam(c.first);
      mP.SetParamFromUI(idx, mP.GetParam(idx)->Bool() ? 0. : 1.);
      SetDirty(false);
      return;
    }
  }
};

// ---------------------------------------------------------------- small builders

void AddValue(IGraphics* g, Droplets& p, const IRECT& r, int param, float size) {
  if (IsKnob(param)) {          // a sound knob: its text depends on the views (delay mode, Seed patched ...)
    auto text = [&p, param]() {
      char b[40]; KnobText(param - kFirstKnob, p.GetParam(param)->Value(), p.CurrentViews(), b, sizeof b);
      return std::string(b);
    };
    g->AttachControl(new DrawFn(r, [text, size](IGraphics& gr, const IRECT& rr) {
      const std::string t = text();
      gr.DrawText(Fit(gr, Txt(gr, size, kTeal, kSemi), t.c_str(), rr.W() - 2), t.c_str(), rr);
    }, text));
    return;
  }
  auto text = [&p, param]() { WDL_String s; p.GetParam(param)->GetDisplay(s); return std::string(s.Get()); };
  g->AttachControl(new DrawFn(r, [text, size](IGraphics& gr, const IRECT& rr) {
    const std::string t = text();
    gr.DrawText(Fit(gr, Txt(gr, size, kTeal, kSemi), t.c_str(), rr.W() - 2), t.c_str(), rr);
  }, text));
}

void AddText(IGraphics* g, const IRECT& r, const char* s, float size, float spacing, const IColor& c = kInk,
             EAlign align = EAlign::Center, const char* font = kBold) {
  const std::string str(s);
  g->AttachControl(new DrawFn(r, [str, size, spacing, c, align, font](IGraphics& gr, const IRECT& rr) {
    if (spacing > 0) DrawSpaced(gr, Txt(gr, size, c, font, align), str.c_str(), rr, spacing);
    else gr.DrawText(Fit(gr, Txt(gr, size, c, font, align), str.c_str(), rr.W()), str.c_str(), rr);
  }));
}

void AddHint(IGraphics* g, const IRECT& r, const char* s, float size = 15.f) { AddText(g, r, s, size, 0.f, kInkSoft, EAlign::Center, kSemi); }

void AddPill(IGraphics* g, float x, float y, float w, const char* name, const IColor& color, float size) {
  const std::string str(name);
  g->AttachControl(new DrawFn(IRECT(x, y, x + w, y + size + 8), [str, color, size](IGraphics& gr, const IRECT& r) {
    IText t = Txt(gr, size, kWhite, kBold, EAlign::Near);
    IRECT b; const float tw = gr.MeasureText(t, str.c_str(), b) + str.size() * 2.f;
    const float pw = std::min(r.W(), tw + 24);
    const IRECT pill(r.MW() - pw / 2, r.T, r.MW() + pw / 2, r.B);
    gr.FillRoundRect(color, pill, 7.f);
    DrawSpaced(gr, Txt(gr, size, kWhite, kBold), str.c_str(), pill.GetPadded(-8.f, 0, -8.f, 0), 2.f);
  }));
}

void AddCard(IGraphics* g, const IRECT& r) {
  g->AttachControl(new DrawFn(r, [](IGraphics& gr, const IRECT& rr) {
    gr.FillRoundRect(kCardBg, rr, 14.f);
    gr.DrawRoundRect(kCardEdge, rr.GetPadded(-0.5f), 14.f);
  }));
}

Button* AddDice(IGraphics* g, float x, float y, float s, std::function<void()> action, const char* tip) {
  auto* b = new Button(IRECT(x, y, x + s, y + s), "", std::move(action), nullptr, 17.f, true, kSoftLine);
  b->SetTooltip(tip);
  g->AttachControl(b);
  return b;
}

// LFO shape icons, in a 30 x 18 box.
void DrawShape(IGraphics& g, int shape, const IRECT& r, const IColor& c) {
  const float sx = 24.f / 30.f, sy = 16.f / 18.f, x0 = r.MW() - 12, y0 = r.MH() - 8;
  auto X = [&](float x) { return x0 + x * sx; };
  auto Y = [&](float y) { return y0 + y * sy; };
  g.PathClear();
  switch (shape) {
    case SHAPE_SINE:
      g.PathMoveTo(X(2), Y(9)); g.PathCubicBezierTo(X(6), Y(0), X(10), Y(0), X(15), Y(9));
      g.PathCubicBezierTo(X(20), Y(18), X(24), Y(18), X(28), Y(9)); break;
    case SHAPE_TRIANGLE:
      g.PathMoveTo(X(2), Y(13)); g.PathLineTo(X(9), Y(4)); g.PathLineTo(X(20), Y(15)); g.PathLineTo(X(28), Y(6)); break;
    case SHAPE_SQUARE:
      g.PathMoveTo(X(2), Y(14)); g.PathLineTo(X(2), Y(4)); g.PathLineTo(X(15), Y(4)); g.PathLineTo(X(15), Y(14));
      g.PathLineTo(X(28), Y(14)); g.PathLineTo(X(28), Y(4)); break;
    case SHAPE_SAW:
      g.PathMoveTo(X(2), Y(15)); g.PathLineTo(X(14), Y(3)); g.PathLineTo(X(14), Y(15)); g.PathLineTo(X(26), Y(3)); g.PathLineTo(X(26), Y(15)); break;
    default:
      g.PathMoveTo(X(2), Y(12)); g.PathLineTo(X(8), Y(12)); g.PathLineTo(X(8), Y(5)); g.PathLineTo(X(14), Y(5));
      g.PathLineTo(X(14), Y(14)); g.PathLineTo(X(20), Y(14)); g.PathLineTo(X(20), Y(8)); g.PathLineTo(X(28), Y(8));
  }
  IStrokeOptions o; o.mJoinOption = ELineJoin::Round;
  g.PathStroke(c, 2.2f, o);
}

// FREEZE: stays on until pressed again (filled when on). SEED: a tap, round as on the MPC panel.
struct FreezeButton : public IControl {
  FreezeButton(const IRECT& r) : IControl(r, kFreeze) {}
  void Draw(IGraphics& g) override {
    const bool on = GetParam() && GetParam()->Bool();
    g.FillRoundRect(on ? kCyan : kWhite, mRECT, 8.f);
    g.DrawRoundRect(kCyan, mRECT.GetPadded(-1.f), 8.f, nullptr, 2.f);
    DrawSpaced(g, Txt(g, 28.f, on ? kWhite : kCyan), "FREEZE", mRECT.GetPadded(0, 0, 0, -26.f), 3.f);
  }
  void OnMouseDown(float, float, const IMouseMod&) override { SetValue(GetParam()->Bool() ? 0. : 1.); SetDirty(true); }
};
struct SeedButton : public IControl {
  bool mDown = false;
  SeedButton(const IRECT& r) : IControl(r, kSeed) {}
  void Draw(IGraphics& g) override {
    g.FillRoundRect(mDown ? IColor(255, 232, 230, 224) : kWhite, mRECT, mRECT.H() / 2);
    g.DrawRoundRect(kDark, mRECT.GetPadded(-1.f), mRECT.H() / 2 - 1, nullptr, 2.f);
    DrawSpaced(g, Txt(g, 32.f, kInk), "SEED", IRECT(mRECT.L, mRECT.MH() - 34, mRECT.R, mRECT.MH() + 6), 3.f);
    DrawSpaced(g, Txt(g, 15.f, kInk), "tap", IRECT(mRECT.L, mRECT.MH() + 8, mRECT.R, mRECT.MH() + 30), 1.f);
  }
  void OnMouseDown(float, float, const IMouseMod&) override { mDown = true; SetValue(1.); SetDirty(true); }
  void OnMouseUp(float, float, const IMouseMod&) override { mDown = false; SetValue(0.); SetDirty(true); }
};

// A quality choice: its name, the buffer length (doubled in mono), the format, and a bar as long as the buffer.
struct QualityButton : public IControl {
  Droplets& mP; int mQ;
  QualityButton(const IRECT& r, Droplets& p, int q) : IControl(r, kQuality), mP(p), mQ(q) {}
  void Draw(IGraphics& g) override {
    static const char* const kSpec[kNumQualities] = { "48 kHz \xC2\xB7 16 bit", "32 kHz \xC2\xB7 12 bit", "24 kHz \xC2\xB7 12 bit", "24 kHz \xC2\xB7 8 bit \xC2\xB7 wobble" };
    static const IColor* const kBar[kNumQualities] = { &kSlate, &kCyan, &kAmber, &kCrimson };
    const bool on = GetParam() && GetParam()->Int() == mQ;
    g.FillRoundRect(on ? kDark : (mMouseIsOver ? IColor(255, 246, 244, 239) : kWhite), mRECT, 7.f);
    g.DrawRoundRect(kDark, mRECT.GetPadded(-1.f), 7.f, nullptr, 2.f);
    const IColor fg = on ? kWhite : kDark;
    const IRECT in = mRECT.GetPadded(-10.f, -4.f, -10.f, -5.f);
    const bool mono = mP.GetParam(kChannels)->Int() != 0;
    char secs[16]; snprintf(secs, sizeof secs, "%.0f s", std::floor(BufferSeconds(mQ, mono) + 0.5f));
    g.DrawText(Txt(g, 17.f, fg, kSemi, EAlign::Near), kQualityNames[mQ], IRECT(in.L, in.T, in.R - 40, in.T + 22));
    g.DrawText(Txt(g, 17.f, fg, kSemi, EAlign::Far), secs, IRECT(in.R - 60, in.T, in.R, in.T + 22));
    g.DrawText(Txt(g, 12.f, on ? IColor(200, 255, 255, 255) : kInkSoft, kSemi, EAlign::Near), kSpec[mQ], IRECT(in.L, in.T + 21, in.R, in.T + 37));
    const float len = (in.W()) * std::min(1.f, BufferSeconds(mQ, false) / 16.f);
    g.FillRoundRect(*kBar[mQ], IRECT(in.L, in.B - 4, in.L + len, in.B), 2.f);
  }
  bool IsDirty() override { const int c = mP.GetParam(kChannels)->Int(); if (c != mWas) { mWas = c; return true; } return IControl::IsDirty(); }
  void OnMouseDown(float, float, const IMouseMod&) override { SetValue(GetParam()->ToNormalized(mQ)); SetDirty(true); }
  void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
  int mWas = -1;
};

// ---------------------------------------------------------------- water ornaments

// A drop: round below, pointed above, r its radius.
void Drop(IGraphics& g, float cx, float cy, float r, const IColor& c) {
  g.FillCircle(c, cx, cy, r);
  g.FillTriangle(c, cx - r * 0.93f, cy - r * 0.35f, cx + r * 0.93f, cy - r * 0.35f, cx, cy - r * 1.9f);
}

// A band of falling drops between two water lines.
void Rain(IGraphics& g, float x0, float x1, float y) {
  for (float line : { y - 9.f, y + 11.f }) {
    g.PathClear();
    g.PathMoveTo(x0, line + 2.2f * std::sin(x0 / 11.f));
    for (float x = x0 + 4; x <= x1; x += 4) g.PathLineTo(x, line + 2.2f * std::sin(x / 11.f));
    g.PathStroke(kRipple, 1.6f);
  }
  int i = 0;
  for (float x = x0 + 12; x < x1 - 6; x += 26, i++) Drop(g, x, y + (i % 2 ? 3.f : 0.f), i % 2 ? 3.6f : 2.6f, kRipple);
}

// Rings around a knob, like rain on water; wobble > 0 makes them wavy.
void Ripples(IGraphics& g, float cx, float cy, std::initializer_list<float> radii, float wobble, int lobes) {
  int k = 0;
  for (float r : radii) {
    g.PathClear();
    for (int i = 0; i <= 180; i++) {
      const float a = 2.f * (float)M_PI * i / 180.f;
      const float q = lobes ? r + wobble * std::sin(lobes * a + 1.3f * k) : r;
      if (i == 0) g.PathMoveTo(cx + q * std::cos(a), cy + q * std::sin(a)); else g.PathLineTo(cx + q * std::cos(a), cy + q * std::sin(a));
    }
    IColor c = kRipple; c.A = (int)(255 * (1.f - 0.18f * k));
    g.PathStroke(c, 1.8f - 0.3f * k);
    k++;
  }
}

// The envelope shapes the Shape knob goes through, set around it (a 28 x 18 mark at 0.75).
void ShapeMark(IGraphics& g, float x, float y, int which) {
  const float s = 0.75f;
  auto P = [&](float px, float py) { return std::make_pair(x + px * s, y + py * s); };
  g.PathClear();
  switch (which) {
    case 0: { auto a = P(0, 18), b = P(0, 2), c = P(26, 2), d = P(26, 18); g.PathMoveTo(a.first, a.second); g.PathLineTo(b.first, b.second); g.PathLineTo(c.first, c.second); g.PathLineTo(d.first, d.second); break; }
    case 1: { auto a = P(0, 18), b = P(0, 0), c = P(28, 18); g.PathMoveTo(a.first, a.second); g.PathLineTo(b.first, b.second); g.PathLineTo(c.first, c.second); break; }
    case 2: { auto a = P(0, 18), b = P(9, 18), c = P(8, 0), d = P(14, 0), e = P(19, 18), f = P(28, 18);
              g.PathMoveTo(a.first, a.second); g.PathCubicBezierTo(b.first, b.second, c.first, c.second, d.first, d.second);
              g.PathCubicBezierTo(P(20, 0).first, P(20, 0).second, e.first, e.second, f.first, f.second); break; }
    default: { auto a = P(0, 18), b = P(28, 0), c = P(28, 18); g.PathMoveTo(a.first, a.second); g.PathLineTo(b.first, b.second); g.PathLineTo(c.first, c.second); }
  }
  IStrokeOptions o; o.mJoinOption = ELineJoin::Round;
  g.PathStroke(kSlate, 3.f * s * 1.2f, o);
}

const char* const kDrawerGroup = "drawer";

}  // namespace

void ShowDrawer(IGraphics* g, bool open)
{
  g->ForControlInGroup(kDrawerGroup, [open](IControl* c) { c->Hide(!open); });
  g->SetAllControlsDirty();
}

void BuildUI(IGraphics* g, Droplets& p)
{
  g->LoadFont(kRegular, FONT_REGULAR_FN);
  g->LoadFont(kSemi, FONT_SEMIBOLD_FN);
  g->LoadFont(kBold, FONT_BOLD_FN);
  g->EnableMouseOver(true);
  g->EnableTooltips(true);
  // The background covers the open drawer too (AttachPanelBackground would only cover the window as first opened).
  g->AttachControl(new DrawFn(IRECT(0, 0, PLUG_WIDTH, Droplets::kHeightOpen), [](IGraphics& gr, const IRECT& r) { gr.FillRect(kBg, r); }));

  // ---- top bar
  AddText(g, IRECT(20, 16, 400, 64), "ALITTLESOUND", 16.f, 2.f, kInkDim, EAlign::Near, kSemi);
  AddText(g, IRECT(1000, 16, 1118, 64), "WINDOW", 15.f, 2.f, kInkDim, EAlign::Far);
  for (int i = 0; i < 4; i++) {
    const float s = kScales[i];
    g->AttachControl(new Button(IRECT(1134 + i * 70, 21, 1198 + i * 70, 59), kScaleNames[i], [&p, s]() { p.SetScale(s); },
                                [&p, s]() { return std::fabs(p.Scale() - s) < 0.01f; }));
  }
  auto* all = new Button(IRECT(1424, 21, 1584, 59), "Randomize all", [&p]() { p.RandomizeAll(); }, nullptr, 17.f, true);
  all->SetTooltip("New random settings: the eight sound knobs, their attenuverters and all twelve LFOs");
  g->AttachControl(all);

  // ---- water band
  g->AttachControl(new DrawFn(IRECT(232, 64, 1584, 100), [](IGraphics& gr, const IRECT&) { Rain(gr, 232, 1584, 82); }));

  // ---- the rail: FREEZE, SEED, seed mode, delay mode, name
  g->AttachControl(new DrawFn(IRECT(222, 96, 225, 788), [](IGraphics& gr, const IRECT& r) { gr.FillRect(kDivider, r); }));
  g->AttachControl(new FreezeButton(IRECT(16, 100, 208, 204)))->SetTooltip("Freeze: hold what is in the buffer");
  AddModTags(g, p, IRECT(16, 166, 208, 194), DEST_FREEZE, true);
  g->AttachControl(new SeedButton(IRECT(16, 216, 208, 360)))->SetTooltip("Seed: a tap starts a grain; in delay mode, taps set the tempo. "
                                                                         "Pressed while latched, it lets go of the latch, as on the module");
  AddModTags(g, p, IRECT(16, 366, 208, 390), DEST_SEED, true);
  AddText(g, IRECT(16, 398, 208, 422), "SEED MODE", 17.f, 2.f);
  g->AttachControl(new OptionButton(IRECT(16, 426, 208, 476), kSeedMode, SEED_LATCHED, "LATCHED", 20.f))
    ->SetTooltip("Latched: grains keep coming at the Density rate");
  g->AttachControl(new OptionButton(IRECT(16, 484, 208, 534), kSeedMode, SEED_GATED, "GATED", 20.f))
    ->SetTooltip("Gated: grains only while SEED is held (or its input is high)");
  g->AttachControl(new DrawFn(IRECT(16, 550, 208, 600), [&p](IGraphics& gr, const IRECT& r) {
    if (p.CurrentViews().delay) {
      const IRECT b(r.L, r.T + 2, r.R, r.T + 46);
      gr.FillRoundRect(kCrimson, b, 8.f);
      DrawSpaced(gr, Txt(gr, 19.f, kWhite), "DELAY MODE", b, 2.f);
    } else {
      gr.DrawText(Txt(gr, 14.f, kInkSoft, kSemi), "Size fully right:", IRECT(r.L, r.T + 4, r.R, r.T + 22));
      gr.DrawText(Txt(gr, 14.f, kInkSoft, kSemi), "delay mode", IRECT(r.L, r.T + 22, r.R, r.T + 40));
    }
  }, [&p]() { return std::string(p.CurrentViews().delay ? "d" : "g"); }));
  AddText(g, IRECT(16, 684, 208, 730), "DROPLETS", 34.f, 3.f);
  AddText(g, IRECT(16, 736, 208, 756), "GRAIN ECHOES", 14.f, 3.f, kTeal, EAlign::Center, kSemi);

  // ---- the eight sound controls, each with its attenuverter; their labels follow the module's modes
  struct Cell { int knob; const char* name; const IColor* pill; const IColor* arc; bool centre; };
  const Cell cells[8] = {
    { K_TIME, "TIME", &kDark, &kDark, false }, { K_DENSITY, "DENSITY", &kDark, &kDark, false },
    { K_PITCH, "PITCH", &kDark, &kDark, true }, { K_SIZE, "SIZE", &kDark, &kDark, false },
    { K_SHAPE, "SHAPE", &kDark, &kDark, false }, { K_DRYWET, "DRY / WET", &kAmber, &kAmber, false },
    { K_FEEDBACK, "FEEDBACK", &kCyan, &kCyan, false }, { K_REVERB, "REVERB", &kCrimson, &kCrimson, false } };
  for (int i = 0; i < 8; i++) {
    const Cell& c = cells[i];
    const int k = c.knob;
    const float x = 240 + 336.f * (i % 4), y = 96 + 264.f * (i / 4);
    AddCard(g, IRECT(x, y, x + 328, y + 256));
    AddPill(g, x, y + 8, 328, c.name, *c.pill, 21.f);
    g->AttachControl(new DrawFn(IRECT(x, y + 42, x + 328, y + 64), [&p, k](IGraphics& gr, const IRECT& r) {
      const char* h = Hint(k, p.CurrentViews());
      gr.DrawText(Fit(gr, Txt(gr, 15.f, kInkSoft, kSemi), h, r.W() - 8), h, r);
    }, [&p, k]() { return std::string(Hint(k, p.CurrentViews())); }));
    const float kx = x + 28, ky = y + 74;
    if (k == K_TIME) g->AttachControl(new DrawFn(IRECT(kx - 30, ky - 30, kx + 142, ky + 142), [kx, ky](IGraphics& gr, const IRECT&) {
      Ripples(gr, kx + 56, ky + 56, { 64.f, 69.f, 74.f }, 2.2f, 11); }));
    if (k == K_PITCH) g->AttachControl(new DrawFn(IRECT(kx - 30, ky - 30, kx + 142, ky + 142), [kx, ky](IGraphics& gr, const IRECT&) {
      Ripples(gr, kx + 56, ky + 56, { 63.f, 67.f, 71.f, 75.f }, 0.f, 0); }));
    if (k == K_SHAPE) g->AttachControl(new DrawFn(IRECT(x, y + 80, x + 170, y + 210), [x, y](IGraphics& gr, const IRECT&) {
      ShapeMark(gr, x + 8, y + 186, 0); ShapeMark(gr, x + 8, y + 84, 1); ShapeMark(gr, x + 136, y + 84, 2); ShapeMark(gr, x + 136, y + 186, 3); }));
    g->AttachControl(new Knob(IRECT(kx, ky, kx + 112, ky + 112), KnobParam(k), c.centre ? Knob::Style::Centre : Knob::Style::Main, *c.arc));
    AddValue(g, p, IRECT(x + 4, y + 192, x + 164, y + 220), KnobParam(k), 20.f);
    g->AttachControl(new Knob(IRECT(x + 210, y + 82, x + 286, y + 158), KnobParam(K_ATT_DENSITY + k), Knob::Style::Atten, *c.arc));
    g->AttachControl(new DrawFn(IRECT(x + 164, y + 164, x + 328, y + 214), [&p, k](IGraphics& gr, const IRECT& r) {
      const char *a, *b; AttenLabel(k, p.CurrentViews(), &a, &b);
      gr.DrawText(Fit(gr, Txt(gr, 16.f, IColor(255, 48, 54, 58), kBold), a, r.W() - 4), a, IRECT(r.L, r.T, r.R, r.T + 24));
      gr.DrawText(Fit(gr, Txt(gr, 14.f, kInkSoft, kSemi), b, r.W() - 4), b, IRECT(r.L, r.T + 24, r.R, r.B));
    }, [&p, k]() { const char *a, *b; AttenLabel(k, p.CurrentViews(), &a, &b); return std::string(a) + b; }));
    AddModTags(g, p, IRECT(x + 14, y + 224, x + 314, y + 248), DEST_DENSITY + k);
  }

  // ---- quality, buffer, levels, root, MIDI
  AddCard(g, IRECT(240, 628, 1584, 788));
  AddText(g, IRECT(256, 634, 700, 658), "QUALITY \xC2\xB7 BUFFER LENGTH", 15.f, 3.f, kInk, EAlign::Near);
  for (int q = 0; q < kNumQualities; q++) {
    const float bx = 256 + 220.f * (q % 2), byq = 664 + 60.f * (q / 2);
    g->AttachControl(new QualityButton(IRECT(bx, byq, bx + 212, byq + 54), p, q))
      ->SetTooltip("The recording format: sample rate, bits, and how long the buffer is. Changing it empties the buffer");
  }
  AddText(g, IRECT(708, 634, 828, 658), "BUFFER", 15.f, 3.f);
  g->AttachControl(new OptionButton(IRECT(708, 664, 828, 718), kChannels, 0, "Stereo", 18.f));
  g->AttachControl(new OptionButton(IRECT(708, 724, 828, 778), kChannels, 1, "", 18.f, EAlign::Center,
    [](IGraphics& gr, const IRECT& r, const IColor& c) {
      gr.DrawText(Txt(gr, 18.f, c, kSemi, EAlign::Far), "Mono", IRECT(r.L, r.T, r.MW() + 6, r.B));
      gr.DrawText(Txt(gr, 13.f, c, kSemi, EAlign::Near), "2\xC3\x97 time", IRECT(r.MW() + 12, r.T + 2, r.R, r.B));
    }))->SetTooltip("Mono: one channel, twice the time");
  struct Level { int k; const char* name; float cx; Knob::Style style; };
  const Level levels[3] = { { K_INPUT, "INPUT", 930, Knob::Style::Main }, { K_OUTPUT, "OUTPUT", 1054, Knob::Style::Main },
                            { K_ROOT, "ROOT", 1178, Knob::Style::Centre } };
  for (const Level& l : levels) {
    AddText(g, IRECT(l.cx - 60, 634, l.cx + 60, 660), l.name, 17.f, 2.f);
    auto* kn = new Knob(IRECT(l.cx - 37, 664, l.cx + 37, 738), KnobParam(l.k), l.style, kDark);
    if (l.k == K_ROOT) kn->SetTooltip("Root: the note LFOs with Pitch Follow follow until a MIDI note arrives");
    g->AttachControl(kn);
    if (l.k != K_ROOT) AddValue(g, p, IRECT(l.cx - 60, 740, l.cx + 60, 766), KnobParam(l.k), 18.f);
  }
  {
    // the note followed: a MIDI note (green tag) once one has arrived, else the Root knob's
    auto rootText = [&p]() {
      const int n = p.FollowedNote();
      char t[16];
      if (n >= 0) { NoteName(n, t, sizeof t); return std::string(t) + "|m"; }
      NoteName(p.GetParam(KnobParam(K_ROOT))->Int(), t, sizeof t);
      return std::string(t);
    };
    g->AttachControl(new DrawFn(IRECT(1178 - 64, 740, 1178 + 64, 766), [rootText](IGraphics& gr, const IRECT& r) {
      std::string t = rootText();
      const bool midi = t.size() > 2 && t.substr(t.size() - 2) == "|m";
      if (!midi) { gr.DrawText(Txt(gr, 18.f, kTeal, kSemi), t.c_str(), r); return; }
      t = t.substr(0, t.size() - 2);
      IRECT b; const float tw = gr.MeasureText(Txt(gr, 18.f, kTeal, kSemi), t.c_str(), b);
      const float tag = 44, x0 = r.MW() - (tw + 6 + tag) / 2;
      gr.DrawText(Txt(gr, 18.f, kTeal, kSemi, EAlign::Near), t.c_str(), IRECT(x0, r.T, x0 + tw + 4, r.B));
      const IRECT tr(x0 + tw + 6, r.MH() - 9, x0 + tw + 6 + tag, r.MH() + 9);
      gr.FillRoundRect(kMidiOn, tr, 4.f);
      gr.DrawText(Txt(gr, 12.f, kWhite), "MIDI", tr);
    }, rootText));
  }
  g->AttachControl(new DrawFn(IRECT(1252, 644, 1253, 772), [](IGraphics& gr, const IRECT& r) { gr.FillRect(kTrack, r); }));
  AddText(g, IRECT(1268, 640, 1416, 662), "PITCH FROM", 13.f, 1.5f, kInkSoft);
  AddText(g, IRECT(1424, 640, 1572, 662), "SEED FROM", 13.f, 1.5f, kInkSoft);
  auto* pd = new Dropdown(IRECT(1268, 670, 1416, 710), kMidiPitch);
  pd->SetTooltip("MIDI notes on this channel set the note that Pitch Follow follows");
  g->AttachControl(pd);
  auto* sd = new Dropdown(IRECT(1424, 670, 1572, 710), kMidiSeed);
  sd->SetTooltip("MIDI notes on this channel play the SEED input: each note starts a grain; in delay mode, notes set the clock");
  g->AttachControl(sd);
  AddHint(g, IRECT(1268, 716, 1416, 736), "notes set Root", 13.f);
  AddHint(g, IRECT(1424, 716, 1572, 736), "notes play SEED", 13.f);

  // ---- LFO drawer: a bar that is always there, and the twelve LFOs below it when open
  const float by = 800;
  g->AttachControl(new DrawFn(IRECT(16, by, 1584, Droplets::kHeightOpen - 16), [&p](IGraphics& gr, const IRECT& r) {
    const IRECT box(r.L, r.T, r.R, p.DrawerOpen() ? r.B : r.T + 58);
    gr.FillRoundRect(kPanel, box, 14.f);
    gr.DrawRoundRect(kPanelLine, box.GetPadded(-0.5f), 14.f);
  }, [&p]() { return std::string(p.DrawerOpen() ? "open" : "closed"); }));

  struct DrawerButton : public IControl {
    Droplets& mP; bool mWas = false;
    DrawerButton(const IRECT& r, Droplets& p) : IControl(r), mP(p) {}
    void Draw(IGraphics& g) override {
      g.FillRoundRect(kDark, mRECT, 8.f);
      const float x = mRECT.L + 22, y = mRECT.MH(), d = mP.DrawerOpen() ? 1.f : -1.f;
      g.DrawLine(kWhite, x - 5, y - 3 * d, x, y + 3 * d, nullptr, 2.5f);
      g.DrawLine(kWhite, x, y + 3 * d, x + 5, y - 3 * d, nullptr, 2.5f);
      DrawSpaced(g, Txt(g, 18.f, kWhite, kBold, EAlign::Near), "LFOs", IRECT(mRECT.L + 38, mRECT.T, mRECT.R, mRECT.B), 2.f);
    }
    bool IsDirty() override { if (mP.DrawerOpen() != mWas) { mWas = mP.DrawerOpen(); return true; } return IControl::IsDirty(); }
    void OnMouseDown(float, float, const IMouseMod&) override { mP.SetDrawerOpen(!mP.DrawerOpen()); }
  };
  auto* db = new DrawerButton(IRECT(30, by + 9, 140, by + 49), p);
  db->SetTooltip("Show or hide the twelve LFOs");
  g->AttachControl(db);
  g->AttachControl(new ChipBar(IRECT(154, by + 4, 1366, by + 54), p))->SetTooltip("Click a name to switch its LFOs off or on");
  auto* rl = new Button(IRECT(1380, by + 9, 1570, by + 49), "Randomize LFOs", [&p]() { p.RandomizeLfos(); }, nullptr, 17.f, true, kSoftLine);
  rl->SetTooltip("New random settings for all twelve LFOs");
  g->AttachControl(rl);

  for (int l = 0; l < kNumLfos; l++) {
    const float cw = 250, x0 = 28 + (cw + 8) * (l % 6), y0 = by + 66 + 314.f * (l / 6), L = x0 + 10, R = x0 + cw - 10;
    const int first = g->NControls();
    g->AttachControl(new DrawFn(IRECT(x0, y0, x0 + cw, y0 + 306), [](IGraphics& gr, const IRECT& r) {
      gr.FillRoundRect(kCard, r, 10.f);
      gr.DrawRoundRect(kCardLine, r.GetPadded(-0.5f), 10.f);
    }));
    char nm[8]; snprintf(nm, sizeof nm, "LFO %d", l + 1);
    AddText(g, IRECT(L, y0 + 6, R - 40, y0 + 38), nm, 22.f, 3.f, kInk, EAlign::Near);
    AddDice(g, R - 32, y0 + 8, 32, [&p, l]() { p.RandomizeLfo(l); }, "Randomize this LFO");
    g->AttachControl(new Dropdown(IRECT(L, y0 + 44, R, y0 + 82), LfoParam(l, kLfoDest)));
    const float sw = (R - L - 16) / 5.f;
    for (int s = 0; s < SHAPE_LAST; s++) {
      auto* b = new OptionButton(IRECT(L + s * (sw + 4), y0 + 90, L + s * (sw + 4) + sw, y0 + 122), LfoParam(l, kLfoShape), s, "", 15.f,
                                 EAlign::Center, [s](IGraphics& gr, const IRECT& r, const IColor& c) { DrawShape(gr, s, r, c); });
      b->SetTooltip(kShapeNames[s]);
      g->AttachControl(b);
    }
    const float mw = (R - L - 8) / 3.f;
    const char* modes[3] = { "FREE", "SYNC", "AUDIO" };
    for (int m = 0; m < MODE_LAST; m++)
      g->AttachControl(new OptionButton(IRECT(L + m * (mw + 4), y0 + 128, L + m * (mw + 4) + mw, y0 + 160), LfoParam(l, kLfoMode), m, modes[m], 14.f));
    auto* ft = new FollowToggle(IRECT(L, y0 + 166, R, y0 + 198), LfoParam(l, kLfoFollow),
                                [&p, l]() { return p.GetParam(LfoParam(l, kLfoMode))->Int() == MODE_AUDIO; });
    ft->SetTooltip("Pitch Follow: the LFO runs at a multiple of the MIDI note (or the Root knob)");
    g->AttachControl(ft);
    g->AttachControl(new DrawFn(IRECT(L, y0 + 168, R, y0 + 196), [&p, l](IGraphics& gr, const IRECT& r) {
      if (p.GetParam(LfoParam(l, kLfoMode))->Int() == MODE_AUDIO) return;
      const int d = p.GetParam(LfoParam(l, kLfoDest))->Int();
      const char* t = d == DEST_FREEZE ? "on while the wave is high" : (d == DEST_SEED ? "works like the SEED input" : "");
      gr.DrawText(Txt(gr, 14.f, kInkSoft, kSemi), t, r);
    }, [&p, l]() { return std::to_string(p.GetParam(LfoParam(l, kLfoDest))->Int()) + "/" + std::to_string(p.GetParam(LfoParam(l, kLfoMode))->Int()); }));
    const float k1 = L + 50, k2 = R - 50;
    g->AttachControl(new Knob(IRECT(k1 - 32, y0 + 200, k1 + 32, y0 + 264), LfoParam(l, kLfoSpeed), Knob::Style::Main, kArc));
    g->AttachControl(new Knob(IRECT(k2 - 32, y0 + 200, k2 + 32, y0 + 264), LfoParam(l, kLfoAmount), Knob::Style::Main, kRed));
    g->AttachControl(new DrawFn(IRECT(k1 - 52, y0 + 264, k1 + 52, y0 + 282), [&p, l](IGraphics& gr, const IRECT& r) {
      DrawSpaced(gr, Txt(gr, 14.f, kInk), SpeedCaption(p.GetParam(LfoParam(l, kLfoMode))->Int(), p.GetParam(LfoParam(l, kLfoFollow))->Bool()), r, 1.f);
    }, [&p, l]() { return std::string(SpeedCaption(p.GetParam(LfoParam(l, kLfoMode))->Int(), p.GetParam(LfoParam(l, kLfoFollow))->Bool())); }));
    AddText(g, IRECT(k2 - 52, y0 + 264, k2 + 52, y0 + 282), "AMOUNT", 14.f, 1.f);
    AddValue(g, p, IRECT(k1 - 52, y0 + 282, k1 + 52, y0 + 302), LfoParam(l, kLfoSpeed), 15.f);
    AddValue(g, p, IRECT(k2 - 52, y0 + 282, k2 + 52, y0 + 302), LfoParam(l, kLfoAmount), 15.f);
    for (int i = first; i < g->NControls(); i++) g->GetControl(i)->SetGroup(kDrawerGroup);
  }
  ShowDrawer(g, p.DrawerOpen());
}

}} // namespace dropletsplug::ui
