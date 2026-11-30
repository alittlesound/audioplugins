// Alloy - builds the panel (layout from the approved mockup, "Alloy panel mockups", in 1600-wide layout units)
// SPDX-License-Identifier: MIT
#include "BuildUI.h"
#include "Controls.h"
#include "../Alloy.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace alloyplug { namespace ui {

namespace {

// ---------------------------------------------------------------- LFO tags

// An LFO reaches one of the ten sound controls through that control's attenuverter, and pitch through the FM knob
// (as CV inputs did on the module); Strength and Play are always open.
struct Mods { std::vector<int> lfos; bool open; bool on; };
Mods ModsFor(Alloy& p, int dest) {
  Mods m;
  for (int l = 0; l < kNumLfos; l++) if (p.GetParam(LfoParam(l, kLfoDest))->Int() == dest) m.lfos.push_back(l + 1);
  const int k = DepthKnob(dest);
  m.open = k < 0 || std::fabs(p.GetParam(KnobParam(k))->Value()) > 0.0001;
  m.on = p.GetParam(DestOnParam(dest))->Bool();
  return m;
}
std::string ModsKey(Alloy& p, int dest) {
  const Mods m = ModsFor(p, dest);
  std::string k = std::string(m.open ? "o" : "c") + (m.on ? "+" : "-");
  for (int n : m.lfos) k += std::to_string(n) + ",";
  return k;
}

// One small square per LFO number. Filled: the LFO reaches the knob. Outlined: the depth knob is at 0. Grey: this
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

void AddModTags(IGraphics* g, Alloy& p, const IRECT& r, int dest) {
  auto* c = new DrawFn(r, [&p, dest](IGraphics& gr, const IRECT& rr) {
    const Mods m = ModsFor(p, dest);
    if (m.lfos.empty()) return;
    const float w = 36 + 21.f * m.lfos.size();
    const float x = rr.MW() - w / 2;
    gr.DrawText(Txt(gr, 13.f, m.on ? kLfoTeal : kInkDim, kBold, EAlign::Near), "LFO", IRECT(x, rr.T, x + 34, rr.B));
    DrawSquares(gr, m, x + 33, rr.MH());
  }, [&p, dest]() { return ModsKey(p, dest); });
  c->SetTooltip(DepthKnob(dest) >= 0 ? "LFOs aimed here. Outlined: the depth knob is at 0, so they have no effect yet. Grey: switched off in the LFO bar."
                                     : "LFOs aimed here. Grey: switched off in the LFO bar.");
  g->AttachControl(c);
}

// ---------------------------------------------------------------- small builders

void AddValue(IGraphics* g, Alloy& p, const IRECT& r, int param, float size) {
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

void AddHint(IGraphics* g, const IRECT& r, const char* s, float size = 14.f) { AddText(g, r, s, size, 0.f, kInkSoft, EAlign::Center, kSemi); }

void AddPill(IGraphics* g, float x, float y, float w, const char* name, const IColor& color, float size) {
  const std::string str(name);
  g->AttachControl(new DrawFn(IRECT(x, y, x + w, y + size + 10), [str, color, size](IGraphics& gr, const IRECT& r) {
    IText t = Txt(gr, size, kWhite, kBold, EAlign::Near);
    IRECT b; const float tw = gr.MeasureText(t, str.c_str(), b) + str.size() * 2.f;
    const float pw = std::min(r.W(), tw + 24);
    const IRECT pill(r.MW() - pw / 2, r.T, r.MW() + pw / 2, r.B);
    gr.FillRoundRect(color, pill, 8.f);
    DrawSpaced(gr, Txt(gr, size, kWhite, kBold), str.c_str(), pill.GetPadded(-8.f, 0, -8.f, 0), 2.f);
  }));
}

void AddLine(IGraphics* g, const IRECT& r, const IColor& c = kTrack) {
  g->AttachControl(new DrawFn(r, [c](IGraphics& gr, const IRECT& rr) { gr.FillRect(c, rr); }));
}

void AddAtten(IGraphics* g, float x, float y, float size, int param, const IColor& color) {
  g->AttachControl(new Knob(IRECT(x, y, x + size, y + size), param, Knob::Style::Atten, color));
  g->AttachControl(new DrawFn(IRECT(x - 30, y + size + 2, x + size + 30, y + size + 22), [](IGraphics& gr, const IRECT& r) {
    gr.DrawText(Txt(gr, 14.f, kInkSoft, kSemi), "\xE2\x88\x92 ATT +", r);
  }));
}

Button* AddDice(IGraphics* g, float x, float y, float s, std::function<void()> action, const char* tip) {
  auto* b = new Button(IRECT(x, y, x + s, y + s), "", std::move(action), nullptr, 17.f, true, kSoftLine);
  b->SetTooltip(tip);
  g->AttachControl(b);
  return b;
}

// ---------------------------------------------------------------- the lattice

void Hexagon(IGraphics& g, float x, float y, float r, const IColor& c, float rot = 0.f) {
  g.PathClear();
  for (int k = 0; k <= 6; k++) {
    const float a = (60.f * k + rot) * (float)M_PI / 180.f;
    if (k == 0) g.PathMoveTo(x + r * std::sin(a), y + r * std::cos(a)); else g.PathLineTo(x + r * std::sin(a), y + r * std::cos(a));
  }
  g.PathStroke(c, 1.6f);
}

// A row or column of small hexagons, big and small in turn (the MPC panel's divider).
void HexLine(IGraphics& g, float x0, float y0, float x1, float y1) {
  const int n = (int)(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)) / 23.f);
  for (int i = 0; i <= n; i++) Hexagon(g, x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, i % 2 ? 3.5f : 6.f, kHex);
}

// The ring of hexagons behind a main knob: a crystal lattice, open at the top and bottom.
void Lattice(IGraphics& g, float cx, float cy, float r) {
  for (int i = 0; i < 18; i++) {
    const float a = i * 20.f * (float)M_PI / 180.f;
    if (std::fabs(std::sin(a)) > 0.6f) continue;
    Hexagon(g, cx + r * std::cos(a), cy + r * std::sin(a), i % 2 ? 4.6f : 7.f, kOrnament, 30.f);
  }
}

// ---------------------------------------------------------------- controls of their own

// ---------------------------------------------------------------- controls of their own

// PLAY: a tap plays the last note (the engine holds it 600 ms); HOLD keeps notes sounding.
struct PlayButton : public IControl {
  bool mDown = false;
  PlayButton(const IRECT& r) : IControl(r, kPlay) {}
  void Draw(IGraphics& g) override {
    const float rad = std::min(mRECT.W(), mRECT.H()) / 2;
    g.FillCircle(mDown ? IColor(255, 232, 230, 224) : kWhite, mRECT.MW(), mRECT.MH(), rad - 1);
    g.DrawCircle(kDark, mRECT.MW(), mRECT.MH(), rad - 1, nullptr, 2.f);
    DrawSpaced(g, Txt(g, 30.f, kInk), "PLAY", mRECT, 3.f);
  }
  void OnMouseDown(float, float, const IMouseMod&) override { mDown = true; SetValue(1.); SetDirty(true); }
  void OnMouseUp(float, float, const IMouseMod&) override { mDown = false; SetValue(0.); SetDirty(true); }
};

struct HoldButton : public IControl {
  HoldButton(const IRECT& r) : IControl(r, kHold) {}
  void Draw(IGraphics& g) override {
    const bool on = GetParam() && GetParam()->Bool();
    g.FillRoundRect(on ? kPink : kWhite, mRECT, 8.f);
    g.DrawRoundRect(kPink, mRECT.GetPadded(-1.f), 8.f, nullptr, 2.f);
    DrawSpaced(g, Txt(g, 28.f, on ? kWhite : kPink), "HOLD", mRECT, 3.f);
  }
  void OnMouseDown(float, float, const IMouseMod&) override { SetValue(GetParam()->Bool() ? 0. : 1.); SetDirty(true); }
};

// The drawer bar's chips: one per destination with LFOs aimed at it. A click switches that destination's LFOs off or
// on (their settings stay); switched off, the chip and its squares are grey.
struct ChipBar : public IControl {
  Alloy& mP; std::vector<std::pair<int, IRECT>> mChips;
  ChipBar(const IRECT& r, Alloy& p) : IControl(r), mP(p) {}
  void Draw(IGraphics& g) override {
    mChips.clear();
    float x = mRECT.L;
    int used = 0;
    for (int d = DEST_FM; d < DEST_LAST; d++) {
      const Mods m = ModsFor(mP, d);
      if (m.lfos.empty()) continue;
      used += (int)m.lfos.size();
      const IColor c = m.on ? kLfoTeal : kInkDim;
      IRECT b; const float tw = g.MeasureText(Txt(g, mFont, c, kSemi, EAlign::Near), kDestNames[d], b);
      const float w = 12 + tw + 8 + 21.f * m.lfos.size() + 3;
      if (x + w > mRECT.R - 90) { mFont = std::max(11.f, mFont - 1.f); SetDirty(false); }
      const IRECT chip(x, mRECT.MH() - 16, x + w, mRECT.MH() + 16);
      g.FillRoundRect(m.on ? kWhite : IColor(255, 226, 223, 216), chip, 6.f);
      g.DrawRoundRect(c, chip.GetPadded(-0.75f), 6.f, nullptr, 1.5f);
      g.DrawText(Txt(g, mFont, c, kSemi, EAlign::Near), kDestNames[d], IRECT(x + 12, chip.T, x + 12 + tw + 4, chip.B));
      if (!m.on) g.DrawLine(c, x + 10, mRECT.MH() + 1, x + 14 + tw, mRECT.MH() + 1, nullptr, 1.5f);
      DrawSquares(g, m, x + 12 + tw + 8, mRECT.MH());
      mChips.push_back({ d, chip });
      x += w + 8;
    }
    char t[64]; snprintf(t, sizeof t, "%d of %d in use", used, kNumLfos);
    g.DrawText(Fit(g, Txt(g, 16.f, kInkDim, kRegular, EAlign::Near), t, std::max(30.f, mRECT.R - x - 8)), t, IRECT(x + 6, mRECT.T, mRECT.R, mRECT.B));
  }
  bool IsDirty() override {
    std::string k; for (int d = DEST_FM; d < DEST_LAST; d++) k += ModsKey(mP, d) + "|";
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
  std::string mLast; float mFont = 16.f;
}; 

const char* const kDrawerGroup = "drawer";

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


const char* LfoNote(int dest) {
  switch (dest) {
    case DEST_FM: return "depth set by the FM knob";
    case DEST_STRENGTH: return "adds to the Strength knob";
    case DEST_PLAY: return "plays while the wave is high";
    default: return dest >= DEST_BOW_TIMBRE && dest <= DEST_SPACE ? "depth set by its ATT knob" : "";
  }
}

void AddCard(IGraphics* g, float x, float y, float w, float h) {
  g->AttachControl(new DrawFn(IRECT(x, y, x + w, y + h), [](IGraphics& gr, const IRECT& r) {
    gr.FillRoundRect(kCardBg, r, 12.f);
    gr.DrawRoundRect(kCardEdge, r.GetPadded(-0.5f), 12.f);
  }));
}

// One control in its card (w x 200): name (in a pill for the blow and strike columns), the hint for the chosen model,
// the knob with its value, the attenuverter beside it when the module has one, and the LFOs aimed at it.
void AddControl(IGraphics* g, Alloy& p, float x, float y, float w, int k, const char* name, const IColor* pill,
                bool atten, Knob::Style style = Knob::Style::Main, bool ring = false) {
  AddCard(g, x, y, w, 200);
  if (pill) AddPill(g, x, y + 6, w, name, *pill, 16.f);
  else AddText(g, IRECT(x, y + 6, x + w, y + 32), name, 18.f, 2.f);
  g->AttachControl(new DrawFn(IRECT(x + 2, y + 34, x + w - 2, y + 54), [&p, k](IGraphics& gr, const IRECT& r) {
    const char* h = Hint(k, p.GetParam(kModel)->Int());
    gr.DrawText(Fit(gr, Txt(gr, 14.f, kInkSoft, kSemi), h, r.W()), h, r);
  }, [&p, k]() { return std::string(Hint(k, p.GetParam(kModel)->Int())); }));
  const IColor arc = pill ? *pill : kDark;
  if (!atten) {
    const float kx = x + (w - 92) / 2;
    g->AttachControl(new Knob(IRECT(kx, y + 62, kx + 92, y + 154), KnobParam(k), style, arc));
    AddValue(g, p, IRECT(x + 4, y + 152, x + w - 4, y + 174), KnobParam(k), 18.f);
  } else {
    const float kx = x + 12;
    if (ring) g->AttachControl(new DrawFn(IRECT(kx - 20, y + 62, kx + 106, y + 148), [kx, y](IGraphics& gr, const IRECT&) { Lattice(gr, kx + 43, y + 105, 54); }));
    g->AttachControl(new Knob(IRECT(kx, y + 62, kx + 86, y + 148), KnobParam(k), style, arc));
    AddValue(g, p, IRECT(kx - 18, y + 150, kx + 104, y + 172), KnobParam(k), 18.f);
    const float ax = x + w - 70;
    g->AttachControl(new Knob(IRECT(ax, y + 74, ax + 56, y + 130), KnobParam(K_ATT_BOW_TIMBRE + k), Knob::Style::Atten, kAttRed));
    AddText(g, IRECT(ax - 16, y + 130, ax + 72, y + 148), "\xE2\x88\x92 ATT +", 13.f, 0.f, kInkSoft, EAlign::Center, kSemi);
  }
  const int dest = DestOfKnob(k);
  if (dest >= 0) AddModTags(g, p, IRECT(x, y + 174, x + w, y + 196), dest);
}

}  // namespace

void ShowDrawer(IGraphics* g, bool open)
{
  g->ForControlInGroup(kDrawerGroup, [open](IControl* c) { c->Hide(!open); });
  g->SetAllControlsDirty();
}

void BuildUI(IGraphics* g, Alloy& p)
{
  g->LoadFont(kRegular, FONT_REGULAR_FN);
  g->LoadFont(kSemi, FONT_SEMIBOLD_FN);
  g->LoadFont(kBold, FONT_BOLD_FN);
  g->EnableMouseOver(true);
  g->EnableTooltips(true);
  // The background covers the open drawer too (AttachPanelBackground would only cover the window as first opened).
  g->AttachControl(new DrawFn(IRECT(0, 0, PLUG_WIDTH, Alloy::kHeightOpen), [](IGraphics& gr, const IRECT& r) {
    gr.FillRect(kBg, r);
    HexLine(gr, 236, 78, 1584, 78);
    HexLine(gr, 222, 100, 222, 772);
  }));

  // ---- top bar
  AddText(g, IRECT(20, 16, 400, 64), "ALITTLESOUND", 16.f, 2.f, kInkDim, EAlign::Near, kSemi);
  AddText(g, IRECT(1000, 16, 1118, 64), "WINDOW", 15.f, 2.f, kInkDim, EAlign::Far);
  for (int i = 0; i < 4; i++) {
    const float s = kScales[i];
    g->AttachControl(new Button(IRECT(1134 + i * 70, 21, 1198 + i * 70, 59), kScaleNames[i], [&p, s]() { p.SetScale(s); },
                                [&p, s]() { return std::fabs(p.Scale() - s) < 0.01f; }));
  }
  // Init all: every setting back to its default (a second click within 3 seconds confirms).
  struct InitButton : public IControl {
    Alloy& mP; double mArmed = -1;
    InitButton(const IRECT& r, Alloy& p) : IControl(r), mP(p) {}
    static double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    bool Armed() const { return mArmed > 0 && Now() - mArmed < 3.0; }
    void Draw(IGraphics& g) override {
      const bool armed = Armed();
      g.FillRoundRect(armed ? kPink : (mMouseIsOver ? IColor(255, 246, 244, 239) : kWhite), mRECT, 8.f);
      g.DrawRoundRect(armed ? kPink : kDark, mRECT.GetPadded(-1.f), 8.f, nullptr, 2.f);
      const char* t = armed ? "Click to confirm" : "Init all";
      g.DrawText(Fit(g, Txt(g, 17.f, armed ? kWhite : kDark, kSemi), t, mRECT.W() - 10), t, mRECT);
    }
    bool IsDirty() override { const bool a = Armed(); if (a != mWas) { mWas = a; return true; } return IControl::IsDirty(); }
    void OnMouseDown(float, float, const IMouseMod&) override {
      if (Armed()) { mArmed = -1; mP.InitAll(); } else mArmed = Now();
      SetDirty(false);
    }
    void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
    void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
    bool mWas = false;
  };
  g->AttachControl(new InitButton(IRECT(876, 21, 996, 59), p))->SetTooltip("Every setting back to its default, LFOs included (click twice)");
  auto* all = new Button(IRECT(1424, 21, 1584, 59), "Randomize all", [&p]() { p.RandomizeAll(); }, nullptr, 17.f, true);
  all->SetTooltip("New random settings: the model, the sound knobs, the attenuverters and all sixteen LFOs");
  g->AttachControl(all);

  // ---- rail: PLAY, HOLD, new note
  g->AttachControl(new PlayButton(IRECT(28, 100, 204, 276)))->SetTooltip("Play: strikes the last note played (or middle C)");
  AddModTags(g, p, IRECT(28, 280, 204, 302), DEST_PLAY);
  g->AttachControl(new HoldButton(IRECT(28, 312, 204, 412)))->SetTooltip("Hold: keeps the voice sounding");
  AddText(g, IRECT(28, 430, 204, 458), "NEW NOTE", 20.f, 2.f);
  AddHint(g, IRECT(28, 458, 204, 478), "while one is held", 15.f);
  g->AttachControl(new OptionButton(IRECT(28, 494, 204, 554), kNewNote, 0, "Strike again", 20.f))->SetTooltip("Each new note strikes again");
  g->AttachControl(new OptionButton(IRECT(28, 564, 204, 624), kNewNote, 1, "Slur", 20.f))->SetTooltip("A note played while another is held only changes the pitch");

  // ---- exciter: four columns as on the module (levels on top; Flow and Mallet; the three timbres)
  const float ex[4] = { 240, 434, 628, 822 }, rows[3] = { 156, 364, 572 };
  AddText(g, IRECT(240, 92, 700, 116), "EXCITER", 15.f, 3.f, kInk, EAlign::Near);
  AddText(g, IRECT(240, 116, 700, 136), "what sets the resonator ringing", 14.f, 0.f, kInkSoft, EAlign::Near, kSemi);
  AddControl(g, p, ex[0], rows[0], 186, K_CONTOUR, "CONTOUR", nullptr, false);
  AddControl(g, p, ex[0], rows[1], 186, K_VELOCITY, "VELOCITY", nullptr, false);
  AddControl(g, p, ex[0], rows[2], 186, K_STRENGTH, "STRENGTH", nullptr, false, Knob::Style::Centre);
  AddControl(g, p, ex[1], rows[0], 186, K_BOW, "BOW", nullptr, false);
  AddControl(g, p, ex[2], rows[0], 186, K_BLOW, "BLOW", &kPink, false);
  AddControl(g, p, ex[3], rows[0], 186, K_STRIKE, "STRIKE", &kModTeal, false);
  AddControl(g, p, ex[2], rows[1], 186, K_FLOW, "FLOW", &kPink, true, Knob::Style::Main, true);
  AddControl(g, p, ex[3], rows[1], 186, K_MALLET, "MALLET", &kModTeal, true, Knob::Style::Main, true);
  AddControl(g, p, ex[1], rows[2], 186, K_BOW_TIMBRE, "BOW TIMBRE", nullptr, true);
  AddControl(g, p, ex[2], rows[2], 186, K_BLOW_TIMBRE, "BLOW TIMBRE", &kPink, true);
  AddControl(g, p, ex[3], rows[2], 186, K_STRIKE_TIMBRE, "STRIKE TIMBRE", &kModTeal, true);
  AddText(g, IRECT(ex[1], rows[1] + 44, ex[1] + 186, rows[1] + 112), "ALLOY", 46.f, 7.f);
  AddText(g, IRECT(ex[1], rows[1] + 114, ex[1] + 186, rows[1] + 136), "MODAL VOICE", 15.f, 3.f, kModTeal, EAlign::Center, kSemi);

  // ---- resonator: model, the body, then tuning and level
  const float rx[3] = { 1024, 1214, 1404 };
  AddText(g, IRECT(1024, 92, 1400, 116), "RESONATOR", 15.f, 3.f, kInk, EAlign::Near);
  {
    const float w[4] = { 96, 96, 196, 158 };
    float bx = 1024;
    const char* tips[4] = { "Modal: plates, bars and bells", "String: a plucked or bowed string",
                            "Sympathetic Strings: a string with others ringing along", "Dark Voice: the module's hidden two-oscillator voice" };
    for (int i = 0; i < kNumModels; i++) {
      g->AttachControl(new OptionButton(IRECT(bx, 118, bx + w[i], 150), kModel, i, kModelNames[i], 15.f))->SetTooltip(tips[i]);
      bx += w[i] + 6;
    }
  }
  AddControl(g, p, rx[0], rows[0], 182, K_GEOMETRY, "GEOMETRY", nullptr, true, Knob::Style::Main, true);
  AddControl(g, p, rx[1], rows[0], 182, K_BRIGHTNESS, "BRIGHTNESS", nullptr, true, Knob::Style::Main, true);
  AddControl(g, p, rx[2], rows[0], 182, K_DAMPING, "DAMPING", nullptr, true);
  AddControl(g, p, rx[0], rows[1], 182, K_POSITION, "POSITION", nullptr, true);
  AddControl(g, p, rx[1], rows[1], 182, K_SPACE, "SPACE", nullptr, true);
  {
    // FM: the depth of the module's second pitch input, where the LFOs aimed at pitch come in
    const float x = rx[2], y = rows[1];
    AddCard(g, x, y, 182, 200);
    AddText(g, IRECT(x, y + 6, x + 182, y + 32), "FM", 18.f, 2.f);
    AddHint(g, IRECT(x, y + 34, x + 182, y + 54), "LFO pitch depth", 14.f);
    g->AttachControl(new Knob(IRECT(x + 52, y + 66, x + 130, y + 144), KnobParam(K_FM), Knob::Style::Atten, kAttRed))
      ->SetTooltip("FM: how far LFOs aimed at FM (Pitch) move the pitch (up to 5 octaves)");
    AddValue(g, p, IRECT(x + 4, y + 150, x + 178, y + 172), KnobParam(K_FM), 18.f);
    AddModTags(g, p, IRECT(x, y + 174, x + 182, y + 196), DEST_FM);
  }
  AddControl(g, p, rx[0], rows[2], 182, K_COARSE, "COARSE", nullptr, false, Knob::Style::Centre);
  AddControl(g, p, rx[1], rows[2], 182, K_FINE, "FINE", nullptr, false, Knob::Style::Centre);
  AddControl(g, p, rx[2], rows[2], 182, K_VOLUME, "VOLUME", nullptr, false);

  // ---- LFO drawer: a bar that is always there, and the sixteen LFOs below it when open
  const float by = 784;
  g->AttachControl(new DrawFn(IRECT(16, by, 1584, Alloy::kHeightOpen - 16), [&p](IGraphics& gr, const IRECT& r) {
    const IRECT box(r.L, r.T, r.R, p.DrawerOpen() ? r.B : r.T + 58);
    gr.FillRoundRect(kPanel, box, 14.f);
    gr.DrawRoundRect(kPanelLine, box.GetPadded(-0.5f), 14.f);
  }, [&p]() { return std::string(p.DrawerOpen() ? "open" : "closed"); }));

  struct DrawerButton : public IControl {
    Alloy& mP; bool mWas = false;
    DrawerButton(const IRECT& r, Alloy& p) : IControl(r), mP(p) {}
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
  db->SetTooltip("Show or hide the sixteen LFOs");
  g->AttachControl(db);

  // which knobs the LFOs are moving, grouped by knob (a click switches them off or on), then how many are in use
  g->AttachControl(new ChipBar(IRECT(154, by + 4, 1366, by + 54), p))->SetTooltip("Click a name to switch its LFOs off or on");

  auto* rl = new Button(IRECT(1380, by + 9, 1570, by + 49), "Randomize LFOs", [&p]() { p.RandomizeLfos(); }, nullptr, 17.f, true, kSoftLine);
  rl->SetTooltip("New random settings for all sixteen LFOs");
  g->AttachControl(rl);

  for (int l = 0; l < kNumLfos; l++) {
    const float x0 = 28 + (l % 8) * 194.f, y0 = by + 66 + 304.f * (l / 8), L = x0 + 10, R = x0 + 176;
    const int first = g->NControls();
    g->AttachControl(new DrawFn(IRECT(x0, y0, x0 + 186, y0 + 296), [](IGraphics& gr, const IRECT& r) {
      gr.FillRoundRect(kCard, r, 10.f);
      gr.DrawRoundRect(kCardLine, r.GetPadded(-0.5f), 10.f);
    }));
    char nm[8]; snprintf(nm, sizeof nm, "LFO %d", l + 1);
    AddText(g, IRECT(L, y0 + 6, R - 36, y0 + 38), nm, 21.f, 3.f, kInk, EAlign::Near);
    AddDice(g, R - 30, y0 + 8, 30, [&p, l]() { p.RandomizeLfo(l); }, "Randomize this LFO");
    g->AttachControl(new Dropdown(IRECT(L, y0 + 44, R, y0 + 80), LfoParam(l, kLfoDest)));
    const float sw = (166.f - 16.f) / 5.f;
    for (int s = 0; s < SHAPE_LAST; s++) {
      auto* b = new OptionButton(IRECT(L + s * (sw + 4), y0 + 86, L + s * (sw + 4) + sw, y0 + 116), LfoParam(l, kLfoShape), s, "", 15.f,
                                 EAlign::Center, [s](IGraphics& gr, const IRECT& r, const IColor& c) { DrawShape(gr, s, r, c); });
      b->SetTooltip(kShapeNames[s]);
      g->AttachControl(b);
    }
    const float mw = (166.f - 8.f) / 3.f;
    const char* modes[3] = { "FREE", "SYNC", "AUDIO" };
    for (int m = 0; m < MODE_LAST; m++)
      g->AttachControl(new OptionButton(IRECT(L + m * (mw + 4), y0 + 122, L + m * (mw + 4) + mw, y0 + 152), LfoParam(l, kLfoMode), m, modes[m], 13.f));
    auto* ft = new FollowToggle(IRECT(L, y0 + 158, R, y0 + 186), LfoParam(l, kLfoFollow),
                                [&p, l]() { return p.GetParam(LfoParam(l, kLfoMode))->Int() == MODE_AUDIO; });
    ft->SetTooltip("Pitch Follow: the LFO runs at a multiple of the note you play");
    g->AttachControl(ft);
    g->AttachControl(new DrawFn(IRECT(L, y0 + 160, R, y0 + 184), [&p, l](IGraphics& gr, const IRECT& r) {
      if (p.GetParam(LfoParam(l, kLfoMode))->Int() == MODE_AUDIO) return;
      const char* t = LfoNote(p.GetParam(LfoParam(l, kLfoDest))->Int());
      gr.DrawText(Fit(gr, Txt(gr, 13.f, kInkSoft, kSemi), t, r.W()), t, r);
    }, [&p, l]() { return std::to_string(p.GetParam(LfoParam(l, kLfoDest))->Int()) + "/" + std::to_string(p.GetParam(LfoParam(l, kLfoMode))->Int()); }));
    const float k1 = L + 42, k2 = R - 42;
    g->AttachControl(new Knob(IRECT(k1 - 30, y0 + 194, k1 + 30, y0 + 254), LfoParam(l, kLfoSpeed), Knob::Style::Main, kLfoTeal));
    g->AttachControl(new Knob(IRECT(k2 - 30, y0 + 194, k2 + 30, y0 + 254), LfoParam(l, kLfoAmount), Knob::Style::Main, kAmountRed));
    g->AttachControl(new DrawFn(IRECT(k1 - 44, y0 + 256, k1 + 44, y0 + 274), [&p, l](IGraphics& gr, const IRECT& r) {
      DrawSpaced(gr, Txt(gr, 13.f, kInk), SpeedCaption(p.GetParam(LfoParam(l, kLfoMode))->Int(), p.GetParam(LfoParam(l, kLfoFollow))->Bool()), r, 1.f);
    }, [&p, l]() { return std::string(SpeedCaption(p.GetParam(LfoParam(l, kLfoMode))->Int(), p.GetParam(LfoParam(l, kLfoFollow))->Bool())); }));
    AddText(g, IRECT(k2 - 44, y0 + 256, k2 + 44, y0 + 274), "AMOUNT", 13.f, 1.f);
    AddValue(g, p, IRECT(k1 - 44, y0 + 274, k1 + 44, y0 + 294), LfoParam(l, kLfoSpeed), 15.f);
    AddValue(g, p, IRECT(k2 - 44, y0 + 274, k2 + 44, y0 + 294), LfoParam(l, kLfoAmount), 15.f);
    for (int i = first; i < g->NControls(); i++) g->GetControl(i)->SetGroup(kDrawerGroup);
  }

  ShowDrawer(g, p.DrawerOpen());
}

}} // namespace alloyplug::ui
