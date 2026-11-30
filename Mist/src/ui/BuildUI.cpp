// Mist - builds the panel (layout from the approved mockup, "Mist panel mockups", in 1600-wide layout units)
// SPDX-License-Identifier: MIT
#include "BuildUI.h"
#include "Controls.h"
#include "../Mist.h"
#include <cstdio>
#include <string>
#include <vector>

namespace mistplug { namespace ui {

namespace {

// ---------------------------------------------------------------- LFO tags

// An LFO reaches one of the nine knobs through that knob's attenuverter (as a CV input did on the module); Freeze
// and Trigger are gate inputs, always open.
struct Mods { std::vector<int> lfos; bool open; bool on; };
Mods ModsFor(Mist& p, int dest) {
  Mods m;
  for (int l = 0; l < kNumLfos; l++) if (p.GetParam(LfoParam(l, kLfoDest))->Int() == dest) m.lfos.push_back(l + 1);
  m.open = dest > DEST_REVERB || std::fabs(p.GetParam(KnobParam(K_ATT_POSITION + dest - DEST_POSITION))->Value()) > 0.0001;
  m.on = p.GetParam(DestOnParam(dest))->Bool();
  return m;
}
std::string ModsKey(Mist& p, int dest) {
  const Mods m = ModsFor(p, dest);
  std::string k = std::string(m.open ? "o" : "c") + (m.on ? "+" : "-");
  for (int n : m.lfos) k += std::to_string(n) + ",";
  return k;
}

// One small square per LFO number. Filled: the LFO reaches the knob. Outlined: the attenuverter is at 0. Grey: this
// destination's LFOs are switched off (drawer bar).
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

void AddModTags(IGraphics* g, Mist& p, const IRECT& r, int dest) {
  auto* c = new DrawFn(r, [&p, dest](IGraphics& gr, const IRECT& rr) {
    const Mods m = ModsFor(p, dest);
    if (m.lfos.empty()) return;
    const float w = 36 + 21.f * m.lfos.size();
    const float x = rr.MW() - w / 2;
    gr.DrawText(Txt(gr, 13.f, m.on ? kTeal : kInkDim, kBold, EAlign::Near), "LFO", IRECT(x, rr.T, x + 34, rr.B));
    DrawSquares(gr, m, x + 33, rr.MH());
  }, [&p, dest]() { return ModsKey(p, dest); });
  c->SetTooltip(dest <= DEST_REVERB ? "LFOs aimed here. Outlined: the attenuverter is at 0, so they have no effect yet. Grey: switched off in the LFO bar."
                                    : "LFOs aimed here. Grey: switched off in the LFO bar.");
  g->AttachControl(c);
}

// The drawer bar's chips: one per destination with LFOs aimed at it. A click switches that destination's LFOs off or
// on (their settings stay); switched off, the chip and its squares are grey.
struct ChipBar : public IControl {
  Mist& mP; std::vector<std::pair<int, IRECT>> mChips; std::string mLast;
  ChipBar(const IRECT& r, Mist& p) : IControl(r), mP(p) {}
  void Draw(IGraphics& g) override {
    mChips.clear();
    float x = mRECT.L;
    int used = 0;
    for (int d = DEST_POSITION; d < DEST_LAST; d++) {
      const Mods m = ModsFor(mP, d);
      if (m.lfos.empty()) continue;
      used += (int)m.lfos.size();
      const IColor c = m.on ? kTeal : kInkDim;
      IRECT b; const float tw = g.MeasureText(Txt(g, 16.f, c, kSemi, EAlign::Near), kDestNames[d], b);
      const float w = 12 + tw + 8 + 21.f * m.lfos.size() + 3;
      if (x + w > mRECT.R) break;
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
    g.DrawText(Fit(g, Txt(g, 16.f, kInkDim, kRegular, EAlign::Near), t, std::max(40.f, mRECT.R - x - 6)), t, IRECT(x + 6, mRECT.T, mRECT.R, mRECT.B));
  }
  bool IsDirty() override {
    std::string k; for (int d = DEST_POSITION; d < DEST_LAST; d++) k += ModsKey(mP, d) + "|";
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

void AddValue(IGraphics* g, Mist& p, const IRECT& r, int param, float size) {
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

// FREEZE: stays on until pressed again (red when on); TRIG: a tap.
struct FreezeButton : public IControl {
  FreezeButton(const IRECT& r) : IControl(r, kFreeze) {}
  void Draw(IGraphics& g) override {
    const bool on = GetParam() && GetParam()->Bool();
    g.FillRoundRect(on ? kRed : kWhite, mRECT, 8.f);
    g.DrawRoundRect(kRed, mRECT.GetPadded(-1.f), 8.f, nullptr, 2.f);
    DrawSpaced(g, Txt(g, 24.f, on ? kWhite : kRed), "FREEZE", mRECT.GetPadded(0, 0, 0, -20.f), 2.f);
  }
  void OnMouseDown(float, float, const IMouseMod&) override { SetValue(GetParam()->Bool() ? 0. : 1.); SetDirty(true); }
};
struct TrigButton : public IControl {
  bool mDown = false;
  TrigButton(const IRECT& r) : IControl(r, kTrig) {}
  void Draw(IGraphics& g) override {
    g.FillRoundRect(mDown ? IColor(255, 232, 230, 224) : kWhite, mRECT, 8.f);
    g.DrawRoundRect(kDark, mRECT.GetPadded(-1.f), 8.f, nullptr, 2.f);
    DrawSpaced(g, Txt(g, 24.f, kInk), "TRIG", mRECT.GetPadded(0, 0, 0, -20.f), 2.f);
  }
  void OnMouseDown(float, float, const IMouseMod&) override { mDown = true; SetValue(1.); SetDirty(true); }
  void OnMouseUp(float, float, const IMouseMod&) override { mDown = false; SetValue(0.); SetDirty(true); }
};

const char* const kDrawerGroup = "drawer";

}  // namespace

void ShowDrawer(IGraphics* g, bool open)
{
  g->ForControlInGroup(kDrawerGroup, [open](IControl* c) { c->Hide(!open); });
  g->SetAllControlsDirty();
}

void BuildUI(IGraphics* g, Mist& p)
{
  g->LoadFont(kRegular, FONT_REGULAR_FN);
  g->LoadFont(kSemi, FONT_SEMIBOLD_FN);
  g->LoadFont(kBold, FONT_BOLD_FN);
  g->EnableMouseOver(true);
  g->EnableTooltips(true);
  // The background covers the open drawer too (AttachPanelBackground would only cover the window as first opened).
  g->AttachControl(new DrawFn(IRECT(0, 0, PLUG_WIDTH, Mist::kHeightOpen), [](IGraphics& gr, const IRECT& r) { gr.FillRect(kBg, r); }));

  // ---- top bar
  AddText(g, IRECT(20, 16, 400, 64), "ALITTLESOUND", 16.f, 2.f, kInkDim, EAlign::Near, kSemi);
  AddText(g, IRECT(1000, 16, 1118, 64), "WINDOW", 15.f, 2.f, kInkDim, EAlign::Far);
  for (int i = 0; i < 4; i++) {
    const float s = kScales[i];
    g->AttachControl(new Button(IRECT(1134 + i * 70, 21, 1198 + i * 70, 59), kScaleNames[i], [&p, s]() { p.SetScale(s); },
                                [&p, s]() { return std::fabs(p.Scale() - s) < 0.01f; }));
  }
  auto* all = new Button(IRECT(1424, 21, 1584, 59), "Randomize all", [&p]() { p.RandomizeAll(); }, nullptr, 17.f, true);
  all->SetTooltip("New random settings: the nine knobs, the mode, the attenuverters and all twelve LFOs");
  g->AttachControl(all);

  // ---- the nine sound knobs, each with its attenuverter
  struct Cell { int knob; const char* name; const char* hint; const IColor* pill; };
  const Cell cells[9] = {
    { K_POSITION, "POSITION", "grain start", &kMagenta }, { K_SIZE, "SIZE", "grain length", &kAqua },
    { K_PITCH, "PITCH", "transpose", nullptr }, { K_DENSITY, "DENSITY", "steady \xE2\x80\xB9 off \xE2\x80\xBA random", &kMagenta },
    { K_REVERB, "REVERB", "space", nullptr },
    { K_TEXTURE, "TEXTURE", "shape, then smear", &kAqua }, { K_DRYWET, "DRY / WET", "mix", &kAqua },
    { K_SPREAD, "SPREAD", "stereo width", nullptr }, { K_FEEDBACK, "FEEDBACK", "repeats", nullptr } };
  for (int i = 0; i < 9; i++) {
    const Cell& c = cells[i];
    const float x = 16 + 316.f * (i % 5), y = i < 5 ? 76.f : 308.f;
    AddCard(g, IRECT(x, y, x + 304, y + 220));
    if (c.pill) AddPill(g, x, y + 8, 304, c.name, *c.pill, 20.f);
    else AddText(g, IRECT(x, y + 7, x + 304, y + 35), c.name, 21.f, 2.f);
    AddHint(g, IRECT(x, y + 37, x + 304, y + 57), c.hint);
    g->AttachControl(new Knob(IRECT(x + 34, y + 64, x + 138, y + 168), KnobParam(c.knob), Knob::Style::Main, kArc));
    AddValue(g, p, IRECT(x + 26, y + 168, x + 146, y + 194), KnobParam(c.knob), 19.f);
    const int att = K_ATT_POSITION + (c.knob - K_POSITION);
    g->AttachControl(new Knob(IRECT(x + 192, y + 78, x + 262, y + 148), KnobParam(att), Knob::Style::Atten, kRed));
    AddText(g, IRECT(x + 172, y + 150, x + 282, y + 172), "\xE2\x88\x92 ATTEN +", 15.f, 0.f, kInkSoft, EAlign::Center, kSemi);
    AddModTags(g, p, IRECT(x + 6, y + 194, x + 166, y + 216), DEST_POSITION + (c.knob - K_POSITION));
  }

  // ---- input, root, and the MIDI channels
  {
    const float x = 1280, y = 308;
    AddCard(g, IRECT(x, y, x + 304, y + 220));
    AddText(g, IRECT(x + 8, y + 6, x + 148, y + 32), "INPUT", 18.f, 2.f);
    g->AttachControl(new Knob(IRECT(x + 41, y + 34, x + 113, y + 106), KnobParam(K_INPUT), Knob::Style::Main, kArc));
    AddValue(g, p, IRECT(x + 8, y + 106, x + 148, y + 130), KnobParam(K_INPUT), 18.f);
    AddText(g, IRECT(x + 156, y + 6, x + 296, y + 32), "ROOT", 18.f, 2.f);
    auto* rk = new Knob(IRECT(x + 190, y + 34, x + 262, y + 106), KnobParam(K_ROOT), Knob::Style::Centre, kArc);
    rk->SetTooltip("Root: the note LFOs with Pitch Follow follow until a MIDI note arrives");
    g->AttachControl(rk);
    // the note followed: a MIDI note (green tag) once one has arrived, else the Root knob's
    auto rootText = [&p]() {
      const int n = p.FollowedNote();
      char t[16];
      if (n >= 0) { NoteName(n, t, sizeof t); return std::string(t) + "|m"; }
      WDL_String s; p.GetParam(KnobParam(K_ROOT))->GetDisplay(s);
      return std::string(s.Get());
    };
    g->AttachControl(new DrawFn(IRECT(x + 156, y + 106, x + 296, y + 130), [rootText](IGraphics& gr, const IRECT& r) {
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
    g->AttachControl(new DrawFn(IRECT(x + 12, y + 140, x + 292, y + 141), [](IGraphics& gr, const IRECT& r) { gr.FillRect(kTrack, r); }));
    AddText(g, IRECT(x + 12, y + 146, x + 148, y + 166), "PITCH FROM", 13.f, 1.5f, kInkSoft);
    AddText(g, IRECT(x + 156, y + 146, x + 292, y + 166), "TRIG FROM", 13.f, 1.5f, kInkSoft);
    auto* pd = new Dropdown(IRECT(x + 12, y + 170, x + 148, y + 208), kMidiPitch);
    pd->SetTooltip("MIDI notes on this channel set the note that Pitch Follow follows");
    g->AttachControl(pd);
    auto* td = new Dropdown(IRECT(x + 156, y + 170, x + 292, y + 208), kMidiTrig);
    td->SetTooltip("MIDI notes on this channel fire TRIG");
    g->AttachControl(td);
  }

  // ---- mode, quality, freeze, trigger, name
  AddCard(g, IRECT(16, 540, 1584, 720));
  AddText(g, IRECT(32, 546, 400, 570), "MODE", 15.f, 3.f, kInk, EAlign::Near);
  AddDice(g, 860, 548, 30, [&p]() { p.RandomizeKnobs(); }, "Randomize the nine knobs and the mode");
  for (int i = 0; i < kNumModes; i++)
    g->AttachControl(new OptionButton(IRECT(32 + 210.f * i, 574, 234 + 210.f * i, 628), kMode, i, kModeNames[i], 19.f));
  AddText(g, IRECT(32, 632, 600, 656), "QUALITY \xC2\xB7 BUFFER LENGTH", 15.f, 3.f, kInk, EAlign::Near);
  for (int i = 0; i < kNumQualities; i++)
    g->AttachControl(new OptionButton(IRECT(32 + 210.f * i, 660, 234 + 210.f * i, 714), kQuality, i, kQualityNames[i], 19.f));
  g->AttachControl(new FreezeButton(IRECT(900, 574, 1070, 714)))->SetTooltip("Freeze: hold what is in the buffer");
  AddModTags(g, p, IRECT(900, 684, 1070, 706), DEST_FREEZE);
  g->AttachControl(new TrigButton(IRECT(1086, 574, 1216, 714)))->SetTooltip("Trigger: a grain (Granular) or a jump back (Looping Delay)");
  AddModTags(g, p, IRECT(1086, 684, 1216, 706), DEST_TRIGGER);
  AddText(g, IRECT(1240, 590, 1570, 660), "MIST", 56.f, 10.f);
  AddText(g, IRECT(1240, 662, 1570, 686), "TEXTURE CLOUD", 16.f, 3.f, kTeal, EAlign::Center, kSemi);

  // ---- LFO drawer: a bar that is always there, and the twelve LFOs below it when open
  const float by = 732;
  g->AttachControl(new DrawFn(IRECT(16, by, 1584, Mist::kHeightOpen - 16), [&p](IGraphics& gr, const IRECT& r) {
    const IRECT box(r.L, r.T, r.R, p.DrawerOpen() ? r.B : r.T + 58);
    gr.FillRoundRect(kPanel, box, 14.f);
    gr.DrawRoundRect(kPanelLine, box.GetPadded(-0.5f), 14.f);
  }, [&p]() { return std::string(p.DrawerOpen() ? "open" : "closed"); }));

  struct DrawerButton : public IControl {
    Mist& mP; bool mWas = false;
    DrawerButton(const IRECT& r, Mist& p) : IControl(r), mP(p) {}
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
      const char* t = d == DEST_FREEZE ? "on while the wave is high" : (d == DEST_TRIGGER ? "fires each time it rises" : "");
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

}} // namespace mistplug::ui
