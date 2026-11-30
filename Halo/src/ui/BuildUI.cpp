// Halo - builds the panel (layout from the approved mockup, "Halo panel mockups", at 100%)
// SPDX-License-Identifier: MIT
#include "BuildUI.h"
#include "Controls.h"
#include "../Halo.h"
#include <cstdio>
#include <string>
#include <vector>

namespace haloplug { namespace ui {

namespace {

// The LFOs aimed at a destination, and whether that destination's attenuverter is open (an LFO only
// reaches a knob through its attenuverter, as a CV input did on the module).
struct Mods { std::vector<int> lfos; bool open; bool on; };
Mods ModsFor(Halo& p, int dest) {
  Mods m;
  for (int l = 0; l < kNumLfos; l++) if (p.GetParam(LfoParam(l, kLfoDest))->Int() == dest) m.lfos.push_back(l + 1);
  m.open = std::fabs(p.GetParam(kAttFrequency + (dest - DEST_FREQUENCY))->Value()) > 0.0001;
  m.on = p.GetParam(DestOnParam(dest))->Bool();
  return m;
}
std::string ModsKey(Halo& p, int dest) {
  const Mods m = ModsFor(p, dest);
  std::string k = std::string(m.open ? "o" : "c") + (m.on ? "+" : "-");
  for (int n : m.lfos) k += std::to_string(n) + ",";
  return k;
}

// One small square per LFO number. Filled: the LFO reaches the knob. Outlined: the knob's attenuverter is at 0, so
// the LFO is set up but has no effect yet. Grey: this destination's LFOs are switched off (drawer bar).
float DrawSquares(IGraphics& g, const Mods& m, float x, float midY) {
  const bool filled = m.open && m.on;
  const IColor c = m.on ? kTeal : kInkDim;
  for (int n : m.lfos) {
    const IRECT sq(x, midY - 10, x + 18, midY + 10);
    if (filled) g.FillRoundRect(c, sq, 4.f);
    else g.DrawRoundRect(c, sq.GetPadded(-0.75f), 4.f, nullptr, 1.5f);
    g.DrawText(Txt(g, 13.f, filled ? kWhite : c), std::to_string(n).c_str(), sq);
    x += 21;
  }
  return x;
}

void AddModTags(IGraphics* g, Halo& p, const IRECT& r, int dest, EAlign align) {
  auto* c = new DrawFn(r, [&p, dest, align](IGraphics& gr, const IRECT& rr) {
    const Mods m = ModsFor(p, dest);
    if (m.lfos.empty()) return;
    const float w = 36 + 21.f * m.lfos.size();
    float x = align == EAlign::Near ? rr.L : rr.MW() - w / 2;
    gr.DrawText(Txt(gr, 13.f, m.on ? kTeal : kInkDim, kBold, EAlign::Near), "LFO", IRECT(x, rr.T, x + 34, rr.B));
    DrawSquares(gr, m, x + 33, rr.MH());
  }, [&p, dest]() { return ModsKey(p, dest); });
  c->SetTooltip("LFOs aimed at this knob. Outlined: its attenuverter is at 0, so they have no effect yet. Grey: switched off in the LFO bar.");
  g->AttachControl(c);
}

// The parameter's value text, in teal.
void AddValue(IGraphics* g, Halo& p, const IRECT& r, int param, float size, EAlign align = EAlign::Center) {
  auto text = [&p, param]() { WDL_String s; p.GetParam(param)->GetDisplay(s); return std::string(s.Get()); };
  g->AttachControl(new DrawFn(r, [text, size, align](IGraphics& gr, const IRECT& rr) {
    const std::string t = text();
    gr.DrawText(Fit(gr, Txt(gr, size, kTeal, kSemi, align), t.c_str(), rr.W() - 2), t.c_str(), rr);
  }, text));
}

void AddHeading(IGraphics* g, const IRECT& r, const char* s, float size, float spacing, const IColor& c = kInk, EAlign align = EAlign::Center) {
  const std::string str(s);
  g->AttachControl(new DrawFn(r, [str, size, spacing, c, align](IGraphics& gr, const IRECT& rr) {
    DrawSpaced(gr, Txt(gr, size, c, kBold, align), str.c_str(), rr, spacing);
  }));
}

void AddPanel(IGraphics* g, const IRECT& r, const IColor& fill = kPanel, const IColor& line = kPanelLine, float radius = 14.f) {
  g->AttachControl(new DrawFn(r, [fill, line, radius](IGraphics& gr, const IRECT& rr) {
    gr.FillRoundRect(fill, rr, radius);
    gr.DrawRoundRect(line, rr.GetPadded(-0.5f), radius);
  }));
}

void AddAtten(IGraphics* g, float cx, float top, int param) {
  g->AttachControl(new Knob(IRECT(cx - 36, top, cx + 36, top + 72), param, Knob::Style::Atten));
  g->AttachControl(new DrawFn(IRECT(cx - 60, top + 72, cx + 60, top + 92), [](IGraphics& gr, const IRECT& rr) {
    gr.DrawText(Txt(gr, 16.f, kInkSoft), "\xE2\x80\x93 ATTEN +", rr);
  }));
}

// LFO shape icons, drawn in a 30 x 18 box.
void DrawShape(IGraphics& g, int shape, const IRECT& r, const IColor& c) {
  const float sx = 24.f / 30.f, sy = 16.f / 18.f;
  const float x0 = r.MW() - 12, y0 = r.MH() - 8;
  auto X = [&](float x) { return x0 + x * sx; };
  auto Y = [&](float y) { return y0 + y * sy; };
  g.PathClear();
  switch (shape) {
    case SHAPE_SINE:
      g.PathMoveTo(X(2), Y(9));
      g.PathCubicBezierTo(X(6), Y(0), X(10), Y(0), X(15), Y(9));
      g.PathCubicBezierTo(X(20), Y(18), X(24), Y(18), X(28), Y(9));
      break;
    case SHAPE_TRIANGLE:
      g.PathMoveTo(X(2), Y(13)); g.PathLineTo(X(9), Y(4)); g.PathLineTo(X(20), Y(15)); g.PathLineTo(X(28), Y(6));
      break;
    case SHAPE_SQUARE:
      g.PathMoveTo(X(2), Y(14)); g.PathLineTo(X(2), Y(4)); g.PathLineTo(X(15), Y(4)); g.PathLineTo(X(15), Y(14));
      g.PathLineTo(X(28), Y(14)); g.PathLineTo(X(28), Y(4));
      break;
    case SHAPE_SAW:
      g.PathMoveTo(X(2), Y(15)); g.PathLineTo(X(14), Y(3)); g.PathLineTo(X(14), Y(15)); g.PathLineTo(X(26), Y(3)); g.PathLineTo(X(26), Y(15));
      break;
    default:
      g.PathMoveTo(X(2), Y(12)); g.PathLineTo(X(8), Y(12)); g.PathLineTo(X(8), Y(5)); g.PathLineTo(X(14), Y(5));
      g.PathLineTo(X(14), Y(14)); g.PathLineTo(X(20), Y(14)); g.PathLineTo(X(20), Y(8)); g.PathLineTo(X(28), Y(8));
  }
  IStrokeOptions o; o.mJoinOption = ELineJoin::Round;
  g.PathStroke(c, 2.2f, o);
}


// The drawer bar's chips: one per destination with LFOs aimed at it. A click switches that destination's LFOs off or
// on (their settings stay); switched off, the chip and its squares are grey.
struct ChipBar : public IControl {
  Halo& mP; std::vector<std::pair<int, IRECT>> mChips;
  ChipBar(const IRECT& r, Halo& p) : IControl(r), mP(p) {}
  void Draw(IGraphics& g) override {
    mChips.clear();
    float x = mRECT.L;
    int used = 0;
    for (int d = DEST_FREQUENCY; d < DEST_LAST; d++) {
      const Mods m = ModsFor(mP, d);
      if (m.lfos.empty()) continue;
      used += (int)m.lfos.size();
      const IColor c = m.on ? kTeal : kInkDim;
      IRECT b; const float tw = g.MeasureText(Txt(g, 16.f, c, kSemi, EAlign::Near), kDestNames[d], b);
      const float w = 12 + tw + 8 + 21.f * m.lfos.size() + 3;
      const IRECT chip(x, mRECT.MH() - 16, x + w, mRECT.MH() + 16);
      if (!m.on) g.FillRoundRect(IColor(255, 226, 223, 216), chip, 6.f);
      g.DrawRoundRect(c, chip.GetPadded(-0.75f), 6.f, nullptr, 1.5f);
      g.DrawText(Txt(g, 16.f, c, kSemi, EAlign::Near), kDestNames[d], IRECT(x + 12, chip.T, x + 12 + tw + 4, chip.B));
      if (!m.on) g.DrawLine(c, x + 10, mRECT.MH() + 1, x + 14 + tw, mRECT.MH() + 1, nullptr, 1.5f);
      DrawSquares(g, m, x + 12 + tw + 8, mRECT.MH());
      mChips.push_back({ d, chip });
      x += w + 8;
    }
    char t[64]; snprintf(t, sizeof t, used ? "%d of %d LFOs in use \xC2\xB7 click a name to switch it off" : "%d of %d LFOs in use", used, kNumLfos);
    g.DrawText(Txt(g, 16.f, kInkDim, kRegular, EAlign::Near), t, IRECT(x + 6, mRECT.T, mRECT.R, mRECT.B));
  }
  bool IsDirty() override {
    std::string k; for (int d = DEST_FREQUENCY; d < DEST_LAST; d++) k += ModsKey(mP, d) + "|";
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
  std::string mLast;
};

const char* const kDrawerGroup = "drawer";

}  // namespace

void ShowDrawer(IGraphics* g, bool open)
{
  g->ForControlInGroup(kDrawerGroup, [open](IControl* c) { c->Hide(!open); });
  g->SetAllControlsDirty();
}

void BuildUI(IGraphics* g, Halo& p)
{
  // The background covers the open drawer too (AttachPanelBackground would only cover the window as first opened).
  g->AttachControl(new DrawFn(IRECT(0, 0, PLUG_WIDTH, Halo::kHeightOpen), [](IGraphics& gr, const IRECT& r) { gr.FillRect(kBg, r); }));
  g->LoadFont(kRegular, FONT_REGULAR_FN);
  g->LoadFont(kSemi, FONT_SEMIBOLD_FN);
  g->LoadFont(kBold, FONT_BOLD_FN);
  g->EnableMouseOver(true);
  g->EnableTooltips(true);

  // ---- top bar: maker, window size, randomize everything
  AddHeading(g, IRECT(20, 16, 400, 64), "ALITTLESOUND", 16.f, 2.f, kInkDim, EAlign::Near);
  AddHeading(g, IRECT(1000, 16, 1118, 64), "WINDOW", 15.f, 2.f, kInkDim, EAlign::Far);
  for (int i = 0; i < 4; i++) {
    const float s = kScales[i];
    g->AttachControl(new Button(IRECT(1134 + i * 70, 21, 1198 + i * 70, 59), kScaleNames[i], [&p, s]() { p.SetScale(s); },
                                [&p, s]() { return std::fabs(p.Scale() - s) < 0.01f; }));
  }
  auto* all = new Button(IRECT(1424, 21, 1584, 59), "Randomize all", [&p]() { p.RandomizeAll(); }, nullptr, 17.f, true);
  all->SetTooltip("New random settings: tone, exciter, model, attenuverters and all eight LFOs");
  g->AttachControl(all);

  // ---- left section: Frequency, Structure, Brightness, Damping, each with its attenuverter
  AddPanel(g, IRECT(16, 76, 676, 696));
  auto* tone = new Button(IRECT(622, 90, 662, 130), "", [&p]() { p.RandomizeTone(); }, nullptr, 17.f, true, kSoftLine);
  tone->SetTooltip("Randomize Structure, Brightness and Damping");
  g->AttachControl(tone);
  const char* rowNames[4] = { "FREQUENCY", "STRUCTURE", "BRIGHTNESS", "DAMPING" };
  for (int i = 0; i < 4; i++) {
    const float top = 94.f + i * 148.f, mid = top + 70.f;
    const int knob = kFrequency + i, att = kAttFrequency + i;
    AddHeading(g, IRECT(44, mid - 48, 274, mid - 12), rowNames[i], 24.f, 2.5f, kInk, EAlign::Near);
    AddValue(g, p, IRECT(44, mid - 14, 274, mid + 18), knob, 22.f, EAlign::Near);
    AddModTags(g, p, IRECT(44, mid + 22, 274, mid + 46), DEST_FREQUENCY + i, EAlign::Near);
    g->AttachControl(new Knob(IRECT(288, mid - 56, 400, mid + 56), knob, Knob::Style::Big));
    AddAtten(g, 474, mid - 46, att);
  }

  // ---- middle section: Position (+ attenuverter), Fine Tune, Velocity | Strike Level, Volume
  AddPanel(g, IRECT(688, 76, 1158, 696));
  auto* exc = new Button(IRECT(1104, 90, 1144, 130), "", [&p]() { p.RandomizeExciter(); }, nullptr, 17.f, true, kSoftLine);
  exc->SetTooltip("Randomize Position, Strike Level and Velocity");
  g->AttachControl(exc);
  auto midKnob = [&](float cx, float top, int param, const char* name, int dest, bool bipolar) {
    g->AttachControl(new Knob(IRECT(cx - 44, top, cx + 44, top + 88), param, Knob::Style::Mid, bipolar));
    AddHeading(g, IRECT(cx - 105, top + 88, cx + 105, top + 112), name, 20.f, 2.f);
    AddValue(g, p, IRECT(cx - 105, top + 112, cx + 105, top + 136), param, 20.f);
    if (dest != DEST_NONE) AddModTags(g, p, IRECT(cx - 105, top + 136, cx + 105, top + 160), dest, EAlign::Center);
  };
  const float c1 = 815.5f, c2 = 1030.5f;
  midKnob(c1, 90, kPosition, "POSITION", DEST_POSITION, false);
  AddAtten(g, c1, 250, kAttPosition);
  midKnob(c1, 345, kFine, "FINE TUNE", DEST_NONE, true);
  midKnob(c1, 505, kVelocity, "VELOCITY", DEST_NONE, false);
  midKnob(c2, 90, kStrike, "STRIKE LEVEL", DEST_NONE, false);
  midKnob(c2, 250, kVolume, "VOLUME", DEST_NONE, false);

  // ---- right section: name, resonator model, voices
  AddPanel(g, IRECT(1170, 76, 1584, 696));
  AddHeading(g, IRECT(1194, 94, 1560, 152), "HALO", 52.f, 9.f, kInk, EAlign::Near);
  AddHeading(g, IRECT(1194, 156, 1560, 184), "RESONATOR \xC2\xB7 MODEL", 17.f, 3.f, kTeal, EAlign::Near);
  for (int i = 0; i < kNumModels; i++)
    g->AttachControl(new OptionButton(IRECT(1194, 198 + i * 56, 1560, 246 + i * 56), kModel, i, kModelNames[i], 19.f, EAlign::Near));
  AddHeading(g, IRECT(1194, 548, 1560, 576), "VOICES", 17.f, 3.f, kInk, EAlign::Near);
  for (int i = 0; i < kNumVoiceOptions; i++) {
    const float w = (366.f - 20.f) / 3.f, x = 1194 + i * (w + 10);
    g->AttachControl(new OptionButton(IRECT(x, 584, x + w, 632), kVoices, i, kVoiceNames[i], 19.f));
  }

  // ---- LFO drawer: a bar that is always there, and the eight LFOs below it when open
  g->AttachControl(new DrawFn(IRECT(16, 708, 1584, 1216), [&p](IGraphics& gr, const IRECT& r) {
    const IRECT box(r.L, r.T, r.R, p.DrawerOpen() ? r.B : r.T + 58);
    gr.FillRoundRect(kPanel, box, 14.f);
    gr.DrawRoundRect(kPanelLine, box.GetPadded(-0.5f), 14.f);
  }, [&p]() { return std::string(p.DrawerOpen() ? "open" : "closed"); }));

  // the open/close button, with a chevron
  struct DrawerButton : public IControl {
    Halo& mP; bool mWas = false;
    DrawerButton(const IRECT& r, Halo& p) : IControl(r), mP(p) {}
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
  auto* db = new DrawerButton(IRECT(30, 717, 140, 757), p);
  db->SetTooltip("Show or hide the eight LFOs");
  g->AttachControl(db);

  // which knobs the LFOs are moving, grouped by knob (a click switches them off or on), then how many are in use
  g->AttachControl(new ChipBar(IRECT(154, 712, 1366, 762), p))->SetTooltip("Click a knob's name to switch its LFOs off or on");

  auto* rl = new Button(IRECT(1380, 717, 1570, 757), "Randomize LFOs", [&p]() { p.RandomizeLfos(); }, nullptr, 17.f, true, kSoftLine);
  rl->SetTooltip("New random settings for all eight LFOs (knobs only move once their attenuverter is turned up)");
  g->AttachControl(rl);

  // the eight LFOs
  for (int l = 0; l < kNumLfos; l++) {
    const float x0 = 28 + l * 194.f, y0 = 768, L = x0 + 10, R = x0 + 176;
    const int first = g->NControls();
    AddPanel(g, IRECT(x0, y0, x0 + 186, y0 + 392), kCard, kCardLine, 10.f);
    char nm[8]; snprintf(nm, sizeof nm, "LFO %d", l + 1);
    AddHeading(g, IRECT(L, y0 + 12, R - 40, y0 + 44), nm, 22.f, 3.f, kInk, EAlign::Near);
    auto* dice = new Button(IRECT(R - 32, y0 + 12, R, y0 + 44), "", [&p, l]() { p.RandomizeLfo(l); }, nullptr, 17.f, true, kSoftLine);
    dice->SetTooltip("Randomize this LFO");
    g->AttachControl(dice);
    AddHeading(g, IRECT(L, y0 + 52, R, y0 + 70), "DESTINATION", 14.f, 2.f, kInkSoft, EAlign::Near);
    g->AttachControl(new Dropdown(IRECT(L, y0 + 74, R, y0 + 116), LfoParam(l, kLfoDest)));
    const float sw = (166.f - 16.f) / 5.f;
    for (int s = 0; s < SHAPE_LAST; s++) {
      auto* b = new OptionButton(IRECT(L + s * (sw + 4), y0 + 124, L + s * (sw + 4) + sw, y0 + 158), LfoParam(l, kLfoShape), s, "", 15.f,
                                 EAlign::Center, [s](IGraphics& gr, const IRECT& r, const IColor& c) { DrawShape(gr, s, r, c); });
      b->SetTooltip(kShapeNames[s]);
      g->AttachControl(b);
    }
    const float mw = (166.f - 8.f) / 3.f;
    const char* modes[3] = { "FREE", "SYNC", "AUDIO" };
    for (int m = 0; m < MODE_LAST; m++)
      g->AttachControl(new OptionButton(IRECT(L + m * (mw + 4), y0 + 166, L + m * (mw + 4) + mw, y0 + 202), LfoParam(l, kLfoMode), m, modes[m], 14.f));
    auto* ft = new FollowToggle(IRECT(L, y0 + 210, R, y0 + 246), LfoParam(l, kLfoFollow),
                                [&p, l]() { return p.GetParam(LfoParam(l, kLfoMode))->Int() == MODE_AUDIO; });
    ft->SetTooltip("Pitch Follow: the LFO runs at a multiple of the note you play");
    g->AttachControl(ft);
    const float k1 = L + 41.5f, k2 = R - 41.5f;
    g->AttachControl(new Knob(IRECT(k1 - 40, y0 + 254, k1 + 40, y0 + 334), LfoParam(l, kLfoSpeed), Knob::Style::Lfo));
    g->AttachControl(new Knob(IRECT(k2 - 40, y0 + 254, k2 + 40, y0 + 334), LfoParam(l, kLfoAmount), Knob::Style::Lfo, false, kRed));
    g->AttachControl(new DrawFn(IRECT(k1 - 38, y0 + 336, k1 + 38, y0 + 358), [&p, l](IGraphics& gr, const IRECT& r) {
      DrawSpaced(gr, Txt(gr, 15.f, kInk), SpeedCaption(p.GetParam(LfoParam(l, kLfoMode))->Int(), p.GetParam(LfoParam(l, kLfoFollow))->Bool()), r, 1.5f);
    }, [&p, l]() { return std::string(SpeedCaption(p.GetParam(LfoParam(l, kLfoMode))->Int(), p.GetParam(LfoParam(l, kLfoFollow))->Bool())); }));
    AddHeading(g, IRECT(k2 - 38, y0 + 336, k2 + 38, y0 + 358), "AMOUNT", 15.f, 1.5f);
    AddValue(g, p, IRECT(k1 - 41, y0 + 358, k1 + 41, y0 + 380), LfoParam(l, kLfoSpeed), 16.f);
    AddValue(g, p, IRECT(k2 - 41, y0 + 358, k2 + 41, y0 + 380), LfoParam(l, kLfoAmount), 16.f);
    for (int i = first; i < g->NControls(); i++) g->GetControl(i)->SetGroup(kDrawerGroup);
  }
  ShowDrawer(g, p.DrawerOpen());
}

}} // namespace haloplug::ui
