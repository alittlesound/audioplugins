// Knots - builds the panel (layout from the approved mockup, "Knots panel mockups", in 1600-wide layout units)
// SPDX-License-Identifier: MIT
#include "BuildUI.h"
#include "Controls.h"
#include "Segments.h"
#include "../Knots.h"
#include "braids/resources.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace knotsplug { namespace ui {

namespace {

// ---------------------------------------------------------------- LFO tags

// The knob whose setting lets each destination's LFOs through (-1: always through).
int DepthKnob(int dest) {
  switch (dest) {
    case DEST_FM: return K_FM;
    case DEST_TIMBRE: return K_ATT_TIMBRE;
    case DEST_COLOR: return K_ATT_COLOR;
    case DEST_MODEL: return K_ATT_MODEL;
    default: return -1;
  }
}
struct Mods { std::vector<int> lfos; bool open; bool on; };
Mods ModsFor(Knots& p, int dest) {
  Mods m;
  for (int l = 0; l < kNumLfos; l++) if (p.GetParam(LfoParam(l, kLfoDest))->Int() == dest) m.lfos.push_back(l + 1);
  const int k = DepthKnob(dest);
  m.open = k < 0 || std::fabs(p.GetParam(KnobParam(k))->Value()) > 0.0001;
  m.on = p.GetParam(DestOnParam(dest))->Bool();
  return m;
}
std::string ModsKey(Knots& p, int dest) {
  const Mods m = ModsFor(p, dest);
  std::string k = std::string(m.open ? "o" : "c") + (m.on ? "+" : "-");
  for (int n : m.lfos) k += std::to_string(n) + ",";
  return k;
}

// One small square per LFO number. Filled: the LFO reaches the knob. Outlined: the depth knob is at 0. Grey: this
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

void AddModTags(IGraphics* g, Knots& p, const IRECT& r, int dest) {
  auto* c = new DrawFn(r, [&p, dest](IGraphics& gr, const IRECT& rr) {
    const Mods m = ModsFor(p, dest);
    if (m.lfos.empty()) return;
    const float w = 36 + 21.f * m.lfos.size();
    const float x = rr.MW() - w / 2;
    gr.DrawText(Txt(gr, 13.f, m.on ? kTeal : kInkDim, kBold, EAlign::Near), "LFO", IRECT(x, rr.T, x + 34, rr.B));
    DrawSquares(gr, m, x + 33, rr.MH());
  }, [&p, dest]() { return ModsKey(p, dest); });
  c->SetTooltip(DepthKnob(dest) >= 0 ? "LFOs aimed here. Outlined: the depth knob is at 0, so they have no effect yet. Grey: switched off in the LFO bar."
                                     : "LFOs aimed here. Grey: switched off in the LFO bar.");
  g->AttachControl(c);
}

// ---------------------------------------------------------------- small builders

void AddValue(IGraphics* g, Knots& p, const IRECT& r, int param, float size) {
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

// Heading, hint, knob and value, stacked in a column of width w at x, from y.
void AddCell(IGraphics* g, Knots& p, float x, float y, float w, const char* name, const char* hint, float size, int param,
             Knob::Style style = Knob::Style::Main, const IColor& arc = kDark, const IColor* pill = nullptr) {
  const bool narrow = w < 110;
  if (pill) AddPill(g, x, y + 2, w, name, *pill, narrow ? 12.f : 14.f);
  else AddText(g, IRECT(x, y, x + w, y + 26), name, narrow ? 17.f : 19.f, narrow ? 1.f : 2.f);
  float top = y + 32;
  if (hint) { AddHint(g, IRECT(x, y + 26, x + w, y + 46), hint); top = y + 52; }
  g->AttachControl(new Knob(IRECT(x + (w - size) / 2, top, x + (w + size) / 2, top + size), param, style, arc));
  AddValue(g, p, IRECT(x, top + size + 2, x + w, top + size + 24), param, 18.f);
}

// ---------------------------------------------------------------- the segment display

// Four characters of the 14-segment display, h high, top left at (x, y) (the MPC tools' geometry: cells 126 apart,
// skewed 6 degrees).
void DrawCode(IGraphics& g, const uint16_t* code, float x, float y, float h) {
  const float s = h / 180.f, skew = std::tan(6.f * (float)M_PI / 180.f);
  for (int lit = 0; lit < 2; lit++) {
    for (int c = 0; c < 4; c++)
      for (int seg = 0; seg < 14; seg++) {
        if (((code[c] >> seg) & 1) != lit) continue;
        const knotsui::SegPoly& p = knotsui::kSegments[seg];
        g.PathClear();
        for (int i = 0; i < p.n; i++) {
          const float px = x + (19 + p.x[i] + 126 * c - skew * p.y[i]) * s, py = y + p.y[i] * s;
          if (i == 0) g.PathMoveTo(px, py); else g.PathLineTo(px, py);
        }
        g.PathClose();
        g.PathFill(lit ? kLit : kUnlit);
      }
  }
}
float SegWidth(float h) { return 498.f * h / 180.f; }

// A small display showing a list parameter's code for its current value.
void AddMini(IGraphics* g, Knots& p, float cx, float y, int param, const uint16_t (*codes)[4]) {
  const float sw = SegWidth(30) + 20;
  g->AttachControl(new DrawFn(IRECT(cx - sw / 2, y, cx + sw / 2, y + 44), [&p, param, codes](IGraphics& gr, const IRECT& r) {
    gr.FillRoundRect(kGlass, r, 7.f);
    DrawCode(gr, codes[p.GetParam(param)->Int()], r.MW() - SegWidth(30) / 2, r.T + 7, 30);
  }, [&p, param]() { return std::to_string(p.GetParam(param)->Int()); }));
}

// ---------------------------------------------------------------- ornaments: knots and rope

void Strand(IGraphics& g, const std::vector<std::pair<float, float>>& pts, float w) {
  for (int pass = 0; pass < 2; pass++) {
    g.PathClear();
    for (size_t i = 0; i < pts.size(); i++) {
      if (i == 0) g.PathMoveTo(pts[i].first, pts[i].second); else g.PathLineTo(pts[i].first, pts[i].second);
    }
    IStrokeOptions o; o.mJoinOption = ELineJoin::Round;
    g.PathStroke(pass ? kBg : kOrnament, pass ? w - 3.6f : w, o);
  }
}

// A trefoil knot drawn as rope, with its crossings over and under.
void DrawKnot(IGraphics& g, float cx, float cy, float r, float w, float turn) {
  const int n = 360;
  std::vector<std::pair<float, float>> pts;
  std::vector<float> z;
  const float c = std::cos(turn * (float)M_PI / 180.f), s = std::sin(turn * (float)M_PI / 180.f);
  for (int i = 0; i <= n; i++) {
    const float t = 2.f * (float)M_PI * i / n;
    const float x = (std::sin(t) + 2 * std::sin(2 * t)) * r / 3, y = (std::cos(t) - 2 * std::cos(2 * t)) * r / 3;
    pts.push_back({ cx + c * x - s * y, cy + s * x + c * y });
    z.push_back(-std::sin(3 * t));
  }
  std::vector<std::pair<bool, std::vector<std::pair<float, float>>>> runs;
  int start = 0;
  for (int i = 1; i <= n; i++) {
    if (i == n || (z[i] > 0) != (z[start + 1] > 0)) {
      runs.push_back({ z[start + 1] > 0, std::vector<std::pair<float, float>>(pts.begin() + start, pts.begin() + i + 1) });
      start = i;
    }
  }
  for (int over = 0; over < 2; over++) for (auto& run : runs) if (run.first == (over == 1)) Strand(g, run.second, w);
}

// Two cords twisted together, along y from x0 to x1.
void DrawRope(IGraphics& g, float x0, float x1, float y, float amp = 7, float period = 72, float w = 7.5f) {
  const float half = period / 2;
  int k = 0;
  for (float a = x0; a < x1; a += half, k++) {
    const float b = std::min(a + half, x1);
    std::vector<std::pair<float, float>> st[2];
    for (int si = 0; si < 2; si++) {
      const float sign = si == 0 ? 1.f : -1.f;
      for (int i = 0; i < 13; i++) {
        const float x = a + (b - a) * i / 12;
        st[si].push_back({ x, y + sign * amp * std::cos((float)M_PI * (x - x0) / half) });
      }
    }
    Strand(g, st[k % 2], w);
    Strand(g, st[1 - k % 2], w);
  }
}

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
    g.FillRoundRect(on ? kRed : kWhite, mRECT, 8.f);
    g.DrawRoundRect(kRed, mRECT.GetPadded(-1.f), 8.f, nullptr, 2.f);
    DrawSpaced(g, Txt(g, 28.f, on ? kWhite : kRed), "HOLD", mRECT, 3.f);
  }
  void OnMouseDown(float, float, const IMouseMod&) override { SetValue(GetParam()->Bool() ? 0. : 1.); SetDirty(true); }
};

// The drawer bar's chips: one per destination with LFOs aimed at it. A click switches that destination's LFOs off or
// on (their settings stay); switched off, the chip and its squares are grey.
struct ChipBar : public IControl {
  Knots& mP; std::vector<std::pair<int, IRECT>> mChips;
  ChipBar(const IRECT& r, Knots& p) : IControl(r), mP(p) {}
  void Draw(IGraphics& g) override {
    mChips.clear();
    float x = mRECT.L;
    int used = 0;
    for (int d = DEST_FM; d < DEST_LAST; d++) {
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
  std::string mLast;
};


const char* const kDrawerGroup = "drawer";
const char* const kChooserGroup = "chooser";

void ShowChooser(IGraphics* g, bool show) {
  g->ForControlInGroup(kChooserGroup, [show](IControl* c) { c->Hide(!show); });
  g->SetAllControlsDirty();
}

// The model display: the model sounding now; a click opens the list of 48.
struct ModelDisplay : public IControl {
  Knots& mP; int mLast = -1;
  ModelDisplay(const IRECT& r, Knots& p) : IControl(r), mP(p) {}
  void Draw(IGraphics& g) override {
    g.FillRoundRect(kGlass, mRECT, 12.f);
    DrawCode(g, knotsui::kModelCodes[mP.Shown()], mRECT.MW() - SegWidth(112) / 2, mRECT.T + 19, 112);
  }
  bool IsDirty() override { if (mP.Shown() != mLast) { mLast = mP.Shown(); return true; } return IControl::IsDirty(); }
  void OnMouseDown(float, float, const IMouseMod&) override { ShowChooser(GetUI(), true); }
};

// The list of models: tiles that choose one and close the list.
struct ChooserBack : public IControl {   // takes the clicks between the tiles
  ChooserBack(const IRECT& r) : IControl(r) {}
  void Draw(IGraphics& g) override {
    g.FillRoundRect(IColor(248, 244, 243, 239), mRECT, 14.f);
    g.DrawRoundRect(kDark, mRECT.GetPadded(-1.f), 14.f, nullptr, 2.f);
    DrawSpaced(g, Txt(g, 22.f, kInk), "CHOOSE A MODEL", IRECT(mRECT.L, mRECT.T + 10, mRECT.R, mRECT.T + 44), 4.f);
  }
  void OnMouseDown(float, float, const IMouseMod&) override {}
};
struct ModelTile : public IControl {
  int mModel;
  ModelTile(const IRECT& r, int model) : IControl(r, ChoiceParam(C_MODEL)), mModel(model) {}
  void Draw(IGraphics& g) override {
    g.FillRoundRect(kGlass, mRECT, 10.f);
    if (GetParam() && GetParam()->Int() == mModel) g.DrawRoundRect(kOrange, mRECT.GetPadded(-2.f), 10.f, nullptr, 4.f);
    else if (mMouseIsOver) g.DrawRoundRect(kCurveDim, mRECT.GetPadded(-1.f), 10.f, nullptr, 2.f);
    DrawCode(g, knotsui::kModelCodes[mModel], mRECT.MW() - SegWidth(54) / 2, mRECT.T + 16, 54);
    g.DrawText(Fit(g, Txt(g, 15.f, kTileText, kSemi), kModelNames[mModel], mRECT.W() - 8), kModelNames[mModel],
               IRECT(mRECT.L, mRECT.T + 86, mRECT.R, mRECT.T + 112));
  }
  void OnMouseDown(float, float, const IMouseMod&) override {
    SetValue(GetParam()->ToNormalized(mModel));
    SetDirty(true);
    ShowChooser(GetUI(), false);
  }
  void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
};

// The envelope's shape for the attack and decay settings, on its green display.
void DrawEnvelope(IGraphics& g, const IRECT& r, int attack, int decay) {
  g.FillRoundRect(kGlass, r, 10.f);
  const float base = r.B - 12, top = r.T + 14, peak = r.L + 272;
  const float wa = 10 + 250.f * attack / 15.f, wd = 10 + 350.f * decay / 15.f;
  g.DrawDottedLine(kCurveDim, peak, r.T + 8, peak, r.B - 6, nullptr, 2.f, 6.f);
  g.PathClear();
  g.PathMoveTo(r.L + 12, base);
  for (int rising = 1; rising >= 0; rising--)
    for (int i = 0; i <= 64; i++) {
      const float v = braids::lut_env_expo[i * 4] / 65535.f, level = rising ? v : 1 - v;
      const float x = rising ? peak - wa + wa * i / 64 : peak + wd * i / 64;
      g.PathLineTo(x, base - (base - top) * level);
    }
  g.PathLineTo(r.R - 12, base);
  IStrokeOptions o; o.mJoinOption = ELineJoin::Round;
  g.PathStroke(kLit, 3.5f, o);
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

const char* LfoNote(int dest) {
  switch (dest) {
    case DEST_FM: return "depth set by the FM knob";
    case DEST_MODEL: return "depth set by Model Mod";
    case DEST_TIMBRE: return "depth \xC3\x97 Modulation knob";
    case DEST_COLOR: return "depth \xC3\x97 Color Mod knob";
    case DEST_TRIGGER: return "fires each time it rises";
    case DEST_DECAY: return "sweeps up from the Decay knob";
    default: return "";
  }
}

}  // namespace

void ShowDrawer(IGraphics* g, bool open)
{
  g->ForControlInGroup(kDrawerGroup, [open](IControl* c) { c->Hide(!open); });
  g->SetAllControlsDirty();
}

void BuildUI(IGraphics* g, Knots& p)
{
  g->LoadFont(kRegular, FONT_REGULAR_FN);
  g->LoadFont(kSemi, FONT_SEMIBOLD_FN);
  g->LoadFont(kBold, FONT_BOLD_FN);
  g->EnableMouseOver(true);
  g->EnableTooltips(true);
  // The background covers the open drawer too (AttachPanelBackground would only cover the window as first opened).
  g->AttachControl(new DrawFn(IRECT(0, 0, PLUG_WIDTH, Knots::kHeightOpen), [](IGraphics& gr, const IRECT& r) {
    gr.FillRect(kBg, r);
    DrawRope(gr, 236, 1584, 80);
    DrawKnot(gr, 560, 420, 74, 12, 90);
    DrawKnot(gr, 1250, 420, 74, 12, -90);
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
    Knots& mP; double mArmed = -1;
    InitButton(const IRECT& r, Knots& p) : IControl(r), mP(p) {}
    static double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    bool Armed() const { return mArmed > 0 && Now() - mArmed < 3.0; }
    void Draw(IGraphics& g) override {
      const bool armed = Armed();
      g.FillRoundRect(armed ? kRed : (mMouseIsOver ? IColor(255, 246, 244, 239) : kWhite), mRECT, 8.f);
      g.DrawRoundRect(armed ? kRed : kDark, mRECT.GetPadded(-1.f), 8.f, nullptr, 2.f);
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
  all->SetTooltip("New random settings: oscillator, envelope, setup, depth knobs and all eight LFOs");
  g->AttachControl(all);

  // ---- rail: play, hold, voices, name
  AddLine(g, IRECT(224, 92, 227, 992), kRail);
  g->AttachControl(new PlayButton(IRECT(28, 100, 204, 270)));
  AddModTags(g, p, IRECT(28, 276, 204, 298), DEST_TRIGGER);
  g->AttachControl(new HoldButton(IRECT(28, 306, 204, 402)));
  AddText(g, IRECT(28, 424, 204, 452), "VOICES", 21.f, 2.f);
  AddHint(g, IRECT(28, 454, 204, 476), "notes at once", 16.f);
  for (int i = 0; i < 4; i++) {
    const float x = 28 + 92 * (i % 2), y = 486 + 74 * (i / 2);
    g->AttachControl(new OptionButton(IRECT(x, y, x + 84, y + 64), ChoiceParam(C_VOICES), i, kVoiceNames[i], 26.f));
  }
  AddText(g, IRECT(28, 900, 204, 950), "KNOTS", 40.f, 6.f);
  AddText(g, IRECT(28, 950, 204, 970), "DIGITAL VOICE", 13.f, 3.f, kModTeal, EAlign::Center, kSemi);

  // ---- oscillator: display, model, model mod, velocity, volume, fine, coarse
  g->AttachControl(new ModelDisplay(IRECT(244, 100, 712, 250), p))->SetTooltip("Click to choose a model");
  g->AttachControl(new DrawFn(IRECT(246, 254, 480, 284), [&p](IGraphics& gr, const IRECT& r) {
    gr.DrawText(Fit(gr, Txt(gr, 22.f, kInk, kBold, EAlign::Near), kModelNames[p.Shown()], r.W()), kModelNames[p.Shown()], r);
  }, [&p]() { return std::to_string(p.Shown()); }));
  AddHint(g, IRECT(482, 258, 712, 280), "click the display to choose", 15.f);
  g->AttachControl(new DrawFn(IRECT(718, 172, 740, 176), [](IGraphics& gr, const IRECT& r) {
    for (float x = r.L + 2; x < r.R; x += 7) gr.FillCircle(kDark, x, r.MH(), 2.f);
  }));
  AddText(g, IRECT(744, 100, 874, 126), "MODEL", 19.f, 2.f);
  AddHint(g, IRECT(744, 126, 874, 146), "turn to browse");
  g->AttachControl(new Knob(IRECT(766, 154, 852, 240), ChoiceParam(C_MODEL), Knob::Style::Main));
  g->AttachControl(new DrawFn(IRECT(744, 242, 874, 264), [&p](IGraphics& gr, const IRECT& r) {
    char t[16]; snprintf(t, sizeof t, "%d / %d", p.GetParam(ChoiceParam(C_MODEL))->Int() + 1, kNumModels);
    gr.DrawText(Txt(gr, 18.f, kTeal, kSemi), t, r);
  }, [&p]() { return std::to_string(p.GetParam(ChoiceParam(C_MODEL))->Int()); }));
  AddText(g, IRECT(880, 100, 1004, 126), "MODEL MOD", 17.f, 1.f);
  AddHint(g, IRECT(880, 126, 1004, 146), "LFO depth");
  AddAtten(g, 905, 160, 74, KnobParam(K_ATT_MODEL), kRed);
  AddModTags(g, p, IRECT(880, 262, 1004, 284), DEST_MODEL);
  AddCell(g, p, 1014, 100, 136, "VELOCITY", "touch \xE2\x80\xBA level", 86, KnobParam(K_VELOCITY));
  AddCell(g, p, 1152, 100, 136, "VOLUME", "output", 86, KnobParam(K_VOLUME));
  AddCell(g, p, 1302, 100, 136, "FINE", "\xC2\xB1 1 semitone", 86, KnobParam(K_FINE), Knob::Style::Centre);
  AddCell(g, p, 1442, 100, 136, "COARSE", "\xC2\xB1 4 octaves", 86, KnobParam(K_COARSE), Knob::Style::Centre);
  AddDice(g, 1544, 296, 36, [&p]() { p.RandomizeOscillator(); }, "Randomize the model, Timbre and Color");

  // ---- timbre, FM, colour
  struct Big { float x; const char* name; IColor color; int knob, att, dest; float kx, ax; const char* mod; bool timbre; };
  const Big bigs[2] = { { 244, "TIMBRE", kModTeal, K_TIMBRE, K_ATT_TIMBRE, DEST_TIMBRE, 500, 690, "MODULATION", true },
                        { 934, "COLOR", kRed, K_COLOR, K_ATT_COLOR, DEST_COLOR, 1190, 1380, "COLOR MOD", false } };
  for (const Big& b : bigs) {
    AddPill(g, b.x, 384, 220, b.name, b.color, 24.f);
    const bool timbre = b.timbre;
    g->AttachControl(new DrawFn(IRECT(b.x, 426, b.x + 220, 450), [&p, timbre](IGraphics& gr, const IRECT& r) {
      const char* h = timbre ? kTimbreHints[p.Shown()] : kColorHints[p.Shown()];
      gr.DrawText(Fit(gr, Txt(gr, 16.f, kInkSoft, kSemi), h, r.W()), h, r);
    }, [&p]() { return std::to_string(p.Shown()); }));
    AddModTags(g, p, IRECT(b.x, 462, b.x + 220, 484), b.dest);
    g->AttachControl(new Knob(IRECT(b.kx, 360, b.kx + 120, 480), KnobParam(b.knob), Knob::Style::Main, b.color));
    AddValue(g, p, IRECT(b.kx - 20, 484, b.kx + 140, 510), KnobParam(b.knob), 20.f);
    AddAtten(g, b.ax, 380, 80, KnobParam(b.att), b.color);
    AddPill(g, b.ax - 46, 482, 172, b.mod, b.color, 15.f);
  }
  AddText(g, IRECT(796, 352, 916, 378), "FM", 19.f, 2.f);
  AddHint(g, IRECT(776, 378, 936, 398), "pitch mod depth");
  AddAtten(g, 816, 410, 80, KnobParam(K_FM), kRed);
  AddModTags(g, p, IRECT(776, 512, 936, 534), DEST_FM);

  // ---- envelope (left) and setup (right)
  AddLine(g, IRECT(244, 548, 1584, 550));
  AddLine(g, IRECT(913, 566, 915, 986));
  AddText(g, IRECT(244, 556, 600, 584), "ENVELOPE", 15.f, 3.f, kInkSoft, EAlign::Near);
  AddText(g, IRECT(932, 556, 1300, 584), "SETUP", 15.f, 3.f, kInkSoft, EAlign::Near);
  AddDice(g, 860, 556, 34, [&p]() { p.RandomizeEnvelope(); }, "Randomize attack, decay and the envelope amounts");
  AddDice(g, 1550, 556, 34, [&p]() { p.RandomizeSetup(); }, "Randomize bits, rate, drift and signature");
  g->AttachControl(new DrawFn(IRECT(244, 592, 896, 698), [&p](IGraphics& gr, const IRECT& r) {
    DrawEnvelope(gr, r, p.GetParam(ChoiceParam(C_ATTACK))->Int(), p.GetParam(ChoiceParam(C_DECAY))->Int());
  }, [&p]() { return std::to_string(p.GetParam(ChoiceParam(C_ATTACK))->Int()) + "/" + std::to_string(p.GetParam(ChoiceParam(C_DECAY))->Int()); }));
  // Six envelope knobs. While LFOs are aimed at Decay, its readout shows the steps they sweep (up from the knob).
  AddCell(g, p, 244, 712, 102, "ATTACK", "0 \xE2\x80\x93 15", 72, ChoiceParam(C_ATTACK));
  {
    const float x = 354, w = 102;
    AddText(g, IRECT(x, 712, x + w, 738), "DECAY", 17.f, 1.f);
    AddHint(g, IRECT(x, 738, x + w, 758), "0 \xE2\x80\x93 15");
    auto* dk = new Knob(IRECT(x + 15, 764, x + 87, 836), ChoiceParam(C_DECAY), Knob::Style::Main);
    dk->SetTooltip("Decay. LFOs aimed at Decay sweep it up from here (Amount 100 % = 15 steps)");
    g->AttachControl(dk);
    auto text = [&p]() {
      double amount = 0;
      bool any = false;
      for (int l = 0; l < kNumLfos; l++)
        if (p.GetParam(LfoParam(l, kLfoDest))->Int() == DEST_DECAY) { any = true; amount += p.GetParam(LfoParam(l, kLfoAmount))->Value() * 0.01; }
      if (!any) { WDL_String s; p.GetParam(ChoiceParam(C_DECAY))->GetDisplay(s); return std::string(s.Get()); }
      const int d = p.GetParam(ChoiceParam(C_DECAY))->Int();
      char t[24];
      snprintf(t, sizeof t, "%d \xE2\x80\x93 %d", d, (int)std::min(15.0, std::floor(d + 15.0 * std::min(1.0, amount))));
      return std::string(t);
    };
    g->AttachControl(new DrawFn(IRECT(x, 838, x + w, 860), [text](IGraphics& gr, const IRECT& r) {
      const std::string t = text();
      gr.DrawText(Fit(gr, Txt(gr, 18.f, kTeal, kSemi), t.c_str(), r.W() - 2), t.c_str(), r);
    }, text));
    AddModTags(g, p, IRECT(x - 20, 864, x + w + 20, 886), DEST_DECAY);
  }
  AddCell(g, p, 464, 712, 102, "DELAY", "before strike", 72, ChoiceParam(C_TRIG_DELAY));
  AddCell(g, p, 574, 712, 102, "\xE2\x80\xBA PITCH", "env amount", 72, KnobParam(K_ENV_FM));
  AddCell(g, p, 684, 712, 102, "\xE2\x80\xBA TIMBRE", "env amount", 72, KnobParam(K_ENV_TIMBRE), Knob::Style::Main, kModTeal, &kModTeal);
  AddCell(g, p, 794, 712, 102, "\xE2\x80\xBA COLOR", "env amount", 72, KnobParam(K_ENV_COLOR), Knob::Style::Main, kRed, &kRed);
  struct Pair { const char* name; int choice; const char* a; const char* b; };
  const Pair pairs[3] = { { "LEVEL", C_LEVEL, "Key gate", "Envelope" }, { "TRIGGER", C_TRIG, "Notes", "Auto" },
                          { "NEW NOTE", C_NEWNOTE, "Strike again", "Slur" } };
  for (int i = 0; i < 3; i++) {
    const float x = 244 + 220.f * i;
    AddText(g, IRECT(x, 886, x + 212, 914), pairs[i].name, 17.f, 2.f);
    g->AttachControl(new OptionButton(IRECT(x + 2, 920, x + 103, 972), ChoiceParam(pairs[i].choice), 0, pairs[i].a, 16.f));
    g->AttachControl(new OptionButton(IRECT(x + 109, 920, x + 210, 972), ChoiceParam(pairs[i].choice), 1, pairs[i].b, 16.f));
  }

  struct Setting { int c, r; const char* name; const char* hint; int choice; const uint16_t (*codes)[4]; bool readout; };
  const Setting settings[7] = {
    { 0, 0, "BITS", "bit depth", C_BITS, knotsui::kBitsCodes, false },
    { 1, 0, "RATE", "sample rate", C_RATE, knotsui::kRateCodes, false },
    { 2, 0, "DRIFT", "wandering pitch", C_DRIFT, knotsui::kAmountCodes, false },
    { 3, 0, "SIGNATURE", "own distortion", C_SIGNATURE, knotsui::kAmountCodes, false },
    { 0, 1, "OCTAVE", "transpose", C_OCTAVE, knotsui::kOctaveCodes, false },
    { 1, 1, "SCALE", "notes snap to it", C_SCALE, knotsui::kScaleCodes, true },
    { 2, 1, "ROOT", "of the scale", C_ROOT, knotsui::kRootCodes, false } };
  for (const Setting& s : settings) {
    const float x = 932 + 163.f * s.c, y = 600 + 196.f * s.r;
    AddText(g, IRECT(x, y, x + 159, y + 26), s.name, 18.f, 2.f);
    AddHint(g, IRECT(x, y + 26, x + 159, y + 44), s.hint, 13.f);
    AddMini(g, p, x + 79.5f, y + 50, ChoiceParam(s.choice), s.codes);
    g->AttachControl(new Knob(IRECT(x + 44, y + 102, x + 116, y + 174), ChoiceParam(s.choice), Knob::Style::Main));
    if (s.readout) AddValue(g, p, IRECT(x, y + 172, x + 159, y + 194), ChoiceParam(s.choice), 16.f);
  }
  AddText(g, IRECT(1421, 796, 1580, 822), "RANGE", 18.f, 2.f);
  g->AttachControl(new OptionButton(IRECT(1423, 826, 1497, 872), ChoiceParam(C_RANGE), 0, "Normal", 15.f));
  g->AttachControl(new OptionButton(IRECT(1504, 826, 1578, 872), ChoiceParam(C_RANGE), 1, "440 Hz", 15.f))->SetTooltip("Every note plays A 440 Hz");
  AddText(g, IRECT(1421, 886, 1580, 912), "FLATTEN", 18.f, 2.f);
  g->AttachControl(new OptionButton(IRECT(1423, 916, 1497, 962), ChoiceParam(C_FLATTEN), 0, "Off", 16.f));
  g->AttachControl(new OptionButton(IRECT(1504, 916, 1578, 962), ChoiceParam(C_FLATTEN), 1, "On", 16.f));

  // ---- LFO drawer: a bar that is always there, and the eight LFOs below it when open
  const float by = 1012;
  g->AttachControl(new DrawFn(IRECT(16, by, 1584, Knots::kHeightOpen - 16), [&p](IGraphics& gr, const IRECT& r) {
    const IRECT box(r.L, r.T, r.R, p.DrawerOpen() ? r.B : r.T + 58);
    gr.FillRoundRect(kPanel, box, 14.f);
    gr.DrawRoundRect(kPanelLine, box.GetPadded(-0.5f), 14.f);
  }, [&p]() { return std::string(p.DrawerOpen() ? "open" : "closed"); }));

  struct DrawerButton : public IControl {
    Knots& mP; bool mWas = false;
    DrawerButton(const IRECT& r, Knots& p) : IControl(r), mP(p) {}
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
  db->SetTooltip("Show or hide the eight LFOs");
  g->AttachControl(db);

  // which knobs the LFOs are moving, grouped by knob (a click switches them off or on), then how many are in use
  g->AttachControl(new ChipBar(IRECT(154, by + 4, 1366, by + 54), p))->SetTooltip("Click a name to switch its LFOs off or on");

  auto* rl = new Button(IRECT(1380, by + 9, 1570, by + 49), "Randomize LFOs", [&p]() { p.RandomizeLfos(); }, nullptr, 17.f, true, kSoftLine);
  rl->SetTooltip("New random settings for all eight LFOs");
  g->AttachControl(rl);

  for (int l = 0; l < kNumLfos; l++) {
    const float x0 = 28 + l * 194.f, y0 = by + 66, L = x0 + 10, R = x0 + 176;
    const int first = g->NControls();
    g->AttachControl(new DrawFn(IRECT(x0, y0, x0 + 186, y0 + 408), [](IGraphics& gr, const IRECT& r) {
      gr.FillRoundRect(kCard, r, 10.f);
      gr.DrawRoundRect(kCardLine, r.GetPadded(-0.5f), 10.f);
    }));
    char nm[8]; snprintf(nm, sizeof nm, "LFO %d", l + 1);
    AddText(g, IRECT(L, y0 + 10, R - 40, y0 + 44), nm, 22.f, 3.f, kInk, EAlign::Near);
    AddDice(g, R - 32, y0 + 12, 32, [&p, l]() { p.RandomizeLfo(l); }, "Randomize this LFO");
    AddText(g, IRECT(L, y0 + 50, R, y0 + 68), "DESTINATION", 14.f, 2.f, kInkSoft, EAlign::Near);
    g->AttachControl(new Dropdown(IRECT(L, y0 + 72, R, y0 + 114), LfoParam(l, kLfoDest)));
    const float sw = (166.f - 16.f) / 5.f;
    for (int s = 0; s < SHAPE_LAST; s++) {
      auto* b = new OptionButton(IRECT(L + s * (sw + 4), y0 + 122, L + s * (sw + 4) + sw, y0 + 156), LfoParam(l, kLfoShape), s, "", 15.f,
                                 EAlign::Center, [s](IGraphics& gr, const IRECT& r, const IColor& c) { DrawShape(gr, s, r, c); });
      b->SetTooltip(kShapeNames[s]);
      g->AttachControl(b);
    }
    const float mw = (166.f - 8.f) / 3.f;
    const char* modes[3] = { "FREE", "SYNC", "AUDIO" };
    for (int m = 0; m < MODE_LAST; m++)
      g->AttachControl(new OptionButton(IRECT(L + m * (mw + 4), y0 + 164, L + m * (mw + 4) + mw, y0 + 200), LfoParam(l, kLfoMode), m, modes[m], 14.f));
    auto* ft = new FollowToggle(IRECT(L, y0 + 208, R, y0 + 244), LfoParam(l, kLfoFollow),
                                [&p, l]() { return p.GetParam(LfoParam(l, kLfoMode))->Int() == MODE_AUDIO; });
    ft->SetTooltip("Pitch Follow: the LFO runs at a multiple of the note you play");
    g->AttachControl(ft);
    g->AttachControl(new DrawFn(IRECT(L, y0 + 248, R, y0 + 268), [&p, l](IGraphics& gr, const IRECT& r) {
      const char* t = LfoNote(p.GetParam(LfoParam(l, kLfoDest))->Int());
      gr.DrawText(Fit(gr, Txt(gr, 13.f, kInkSoft, kSemi), t, r.W()), t, r);
    }, [&p, l]() { return std::to_string(p.GetParam(LfoParam(l, kLfoDest))->Int()); }));
    const float k1 = L + 41.5f, k2 = R - 41.5f;
    g->AttachControl(new Knob(IRECT(k1 - 38, y0 + 274, k1 + 38, y0 + 350), LfoParam(l, kLfoSpeed), Knob::Style::Main));
    g->AttachControl(new Knob(IRECT(k2 - 38, y0 + 274, k2 + 38, y0 + 350), LfoParam(l, kLfoAmount), Knob::Style::Main, kRed));
    g->AttachControl(new DrawFn(IRECT(k1 - 38, y0 + 352, k1 + 38, y0 + 372), [&p, l](IGraphics& gr, const IRECT& r) {
      DrawSpaced(gr, Txt(gr, 15.f, kInk), SpeedCaption(p.GetParam(LfoParam(l, kLfoMode))->Int(), p.GetParam(LfoParam(l, kLfoFollow))->Bool()), r, 1.5f);
    }, [&p, l]() { return std::string(SpeedCaption(p.GetParam(LfoParam(l, kLfoMode))->Int(), p.GetParam(LfoParam(l, kLfoFollow))->Bool())); }));
    AddText(g, IRECT(k2 - 38, y0 + 352, k2 + 38, y0 + 372), "AMOUNT", 15.f, 1.5f);
    AddValue(g, p, IRECT(k1 - 41, y0 + 374, k1 + 41, y0 + 396), LfoParam(l, kLfoSpeed), 16.f);
    AddValue(g, p, IRECT(k2 - 41, y0 + 374, k2 + 41, y0 + 396), LfoParam(l, kLfoAmount), 16.f);
    for (int i = first; i < g->NControls(); i++) g->GetControl(i)->SetGroup(kDrawerGroup);
  }

  // ---- the list of 48 models, over the panel (opened from the display); attached last, so it is on top
  {
    const int first = g->NControls();
    g->AttachControl(new ChooserBack(IRECT(236, 92, 1584, 992)));
    g->AttachControl(new Button(IRECT(1530, 104, 1570, 140), "\xC3\x97", [g]() { ShowChooser(g, false); }, nullptr, 22.f));
    for (int i = 0; i < kNumModels; i++) {
      const float x = 252 + 166.f * (i % 8), y = 152 + 138.f * (i / 8);
      g->AttachControl(new ModelTile(IRECT(x, y, x + 160, y + 128), i));
    }
    for (int i = first; i < g->NControls(); i++) g->GetControl(i)->SetGroup(kChooserGroup);
    ShowChooser(g, false);
  }
  ShowDrawer(g, p.DrawerOpen());
}

}} // namespace knotsplug::ui
