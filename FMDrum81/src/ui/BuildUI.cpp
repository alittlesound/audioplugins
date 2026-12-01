// FMDrum81 - builds the plugin window (1600 x 1000 at 100 %), following the approved mockup.
// SPDX-License-Identifier: GPL-3.0-only
#include "../FMDrum81.h"
#include "IControls.h"
#include "Controls.h"
#include "SeqControls.h"
#include "BuildUI.h"
#include <cstdio>

namespace fmd { namespace ui {

static const char* kVoiceNames[6] = { "Drum 1", "Drum 2", "Drum 3", "Snare / Clap", "Cymbal", "Hi-hat" };
static const char* kStripNames[6] = { "Drum 1", "Drum 2", "Drum 3", "Snr/Clap", "Cymbal", "Hi-hat" };
static const char* kTrackNames[7] = { "Drum 1", "Drum 2", "Drum 3", "Snare", "Cymbal", "Hat closed", "Hat open" };
static const char* kDirNames[4] = { "fwd", "rev", "p-p", "rnd" };
static const char* kRatchetNames[6] = { "off", "x2", "x3", "x4", "x6", "x8" };

// Runs every frame (IGraphics asks each control whether it is dirty): keeps the editor showing the
// selected voice and the FX section showing the controls of the chosen bus and effect. f returns
// true when it changed what is shown; the Watcher then reports itself dirty over the whole window so
// the controls that just appeared are drawn in this frame (marking them dirty from inside this check
// is too late for some hosts' redraw, which left them invisible until touched).
class Watcher : public IControl {
public:
  Watcher(const IRECT& r, std::function<bool()> f) : IControl(r), mF(std::move(f)) { mIgnoreMouse = true; }
  void Draw(IGraphics&) override {}
  bool IsDirty() override { return mF(); }
private:
  std::function<bool()> mF;
};

static bool IsListed(const FmdApi& a, int lxr)
{
  const int dt = a.paramDtype(lxr);
  int lo, hi; a.paramRange(lxr, &lo, &hi);
  return dt == 3 || dt == 6 || dt == 7 || dt == 8 || dt == 9 || dt == 10 || dt == 11 || dt == 12 || (hi - lo) <= 16;
}

// one control for an LXR parameter, knob or list depending on its kind
static void AddLxrControl(IGraphics* g, FMDrum81& p, const IRECT& cell, int lxr, const char* label, const char* group)
{
  const FmdApi* a = p.Api();
  const int idx = p.ParamForLxr(lxr);
  if (idx < 0) return;
  if (IsListed(*a, lxr)) g->AttachControl(new MenuBox(IRECT(cell.MW() - 26, cell.T + 2, cell.MW() + 26, cell.T + 52), idx, label), kNoTag, group);
  else g->AttachControl(new ArcKnob(IRECT(cell.L, cell.T, cell.R, cell.B), idx, label, a->paramDtype(lxr) == 4 /* +-63 */), kNoTag, group);
}

void BuildUI(IGraphics* g, FMDrum81& p)
{
  g->AttachPanelBackground(kBg);
  g->LoadFont("Roboto-Regular", ROBOTO_FN);
#if !defined(OS_MAC) && !defined(OS_WIN)
  // macOS and Windows use their native (scrolling) menus and text fields
  g->AttachPopupMenuControl(Txt(12.f), IRECT());
  g->AttachTextEntryControl();
#endif
  g->EnableMouseOver(true);
  g->EnableTooltips(true);

  if (!p.EngineReady()) {
    g->AttachControl(new Label(g->GetBounds(), "All 16 FMDrum81 engines in this session are in use. Remove an instance and reopen this one.", Txt(18.f)));
    return;
  }
  const FmdApi* a = p.Api();
  auto toggleParam = [&p](int idx) {
    const double v = p.GetParam(idx)->Value() > 0.5 ? 0.0 : 1.0;
    p.BeginInformHostOfParamChangeFromUI(idx); p.SetParameterValue(idx, v); p.EndInformHostOfParamChangeFromUI(idx);
    p.SendParameterValueFromDelegate(idx, v, true);
  };

  // ---------------------------------------------------------------- top bar
  g->AttachControl(new Panel(IRECT(16, 14, 1584, 62), kPanel, kBorder, 10.f));
  g->AttachControl(new Wordmark(IRECT(28, 14, 214, 62)));

  // kit selector
  g->AttachControl(new Label(IRECT(210, 14, 240, 62), "KIT", Txt(10.f, kMuted, EAlign::Far)));
  g->AttachControl(new Button(IRECT(246, 24, 272, 52), "<", [&p](IControl*) { p.LoadKit((p.mKitSlot + 63) % 64); }));
  auto kitLabel = [&p]() { char n[16]; p.Api()->kitName(p.mKitSlot, n, 16); char b[32]; snprintf(b, sizeof b, "%02d %s", p.mKitSlot + 1, n); return std::string(b); };
  auto kitBuild = [&p](IPopupMenu& m) {
    for (int k = 0; k < 64; k++) { char n[16]; p.Api()->kitName(k, n, 16); char b[32]; snprintf(b, sizeof b, "%02d  %s", k + 1, n); auto* it = m.AddItem(b); if (k == p.mKitSlot) it->SetChecked(true); }
    m.AddSeparator();                                   // 64
    m.AddItem("Store current sound in this slot");      // 65
    m.AddItem("Rename this slot...");                   // 66
    m.AddItem("Import LXR-02 kit file (.SND)...");      // 67
    m.AddItem("Export kit file (.SND)...");             // 68
  };
  auto kitPick = [&p](int i, MenuButton* km) {
    if (i < 64) { p.LoadKit(i); return; }
    if (i == 65) p.StoreKit(p.mKitSlot);
    else if (i == 66) { char n[16]; p.Api()->kitName(p.mKitSlot, n, 16);
      km->AskText(n, [&p](const char* s) { const int k = p.mKitSlot; p.Engine().WithEngine([&](const FmdApi& a) { a.kitSetName(k, s); }); }); }
    else if (i == 67) { WDL_String file, dir; km->GetUI()->PromptForFile(file, dir, EFileAction::Open, "SND snd",
        [&p](const WDL_String& f, const WDL_String&) { if (f.GetLength()) { bool ok = false; const int k = p.mKitSlot; p.Engine().WithEngine([&](const FmdApi& a) { ok = a.fileImportKit(f.Get(), k); }); if (ok) p.LoadKit(k); } }); }
    else if (i == 68) { WDL_String file("FMDKIT.SND"), dir; km->GetUI()->PromptForFile(file, dir, EFileAction::Save, "SND",
        [&p](const WDL_String& f, const WDL_String&) { if (f.GetLength()) { const int k = p.mKitSlot; p.StoreKit(k); p.Engine().WithEngine([&](const FmdApi& a) { a.fileExportKit(f.Get(), k); }); } }); }
  };
  auto* kitMenu = new MenuButton(IRECT(274, 24, 420, 52), kitLabel, kitBuild, kitPick);
  kitMenu->SetTooltip("Kits: load, store, rename, or import and export LXR-02 kit files");
  g->AttachControl(kitMenu);
  g->AttachControl(new Button(IRECT(422, 24, 448, 52), ">", [&p](IControl*) { p.LoadKit((p.mKitSlot + 1) % 64); }));

  // pattern selector
  g->AttachControl(new Label(IRECT(456, 14, 520, 62), "PATTERN", Txt(10.f, kMuted, EAlign::Far)));
  g->AttachControl(new Button(IRECT(526, 24, 552, 52), "<", [&p](IControl*) { p.Engine().PostCmd(EngineHost::kCmdNextPattern, (p.EditPattern() + kNumPatterns - 1) % kNumPatterns); }));
  g->AttachControl(new MenuButton(IRECT(554, 24, 628, 52), [&p]() { return PatternName(p.EditPattern()); },
    [&p](IPopupMenu& m) { for (int i = 0; i < kNumPatterns; i++) { auto* it = m.AddItem(PatternName(i).c_str()); if (i == p.EditPattern()) it->SetChecked(true); } },
    [&p](int i, MenuButton*) { p.Engine().PostCmd(EngineHost::kCmdNextPattern, i); }));
  g->AttachControl(new Button(IRECT(630, 24, 656, 52), ">", [&p](IControl*) { p.Engine().PostCmd(EngineHost::kCmdNextPattern, (p.EditPattern() + 1) % kNumPatterns); }));

  // run with DAW
  g->AttachControl(new Label(IRECT(690, 14, 808, 62), "RUN WITH DAW", Txt(10.f, kMuted, EAlign::Far)));
  g->AttachControl(new Button(IRECT(814, 24, 854, 52), "On", [&p, toggleParam](IControl*) { if (p.GetParam(kParamRunWithDaw)->Value() < 0.5) toggleParam(kParamRunWithDaw); },
    [&p]() { return p.GetParam(kParamRunWithDaw)->Value() > 0.5; }));
  g->AttachControl(new Button(IRECT(856, 24, 896, 52), "Off", [&p, toggleParam](IControl*) { if (p.GetParam(kParamRunWithDaw)->Value() > 0.5) toggleParam(kParamRunWithDaw); },
    [&p]() { return p.GetParam(kParamRunWithDaw)->Value() < 0.5; }));

  // randomize everything, MIDI export
  auto* rs = new Button(IRECT(918, 24, 1026, 52), "All sounds", [&p](IControl*) { p.RandomizeAllSounds(); }, nullptr, 12.f, Button::Icon::Dice, kRed);
  rs->SetTooltip("Randomize every voice by the amount set in the voice editor"); g->AttachControl(rs);
  auto* rb = new Button(IRECT(1032, 24, 1134, 52), "All beats", [&p](IControl*) { p.RandomizeAllBeats(); }, nullptr, 12.f, Button::Icon::Dice, kBlue);
  rb->SetTooltip("New beat on every track of this pattern"); g->AttachControl(rb);
  g->AttachControl(new Button(IRECT(1154, 24, 1256, 52), "Export MIDI...", [&p](IControl* c) {
    WDL_String file("FMDrum81 pattern.mid"), dir;
    c->GetUI()->PromptForFile(file, dir, EFileAction::Save, "mid", [&p](const WDL_String& f, const WDL_String&) { if (f.GetLength()) p.WriteMidiFile(f.Get()); });
  }));
  auto* drag = new Button(IRECT(1262, 24, 1362, 52), "Drag MIDI", [&p](IControl* c) {
    const std::string path = p.TempMidiPath();
    if (p.WriteMidiFile(path.c_str())) c->GetUI()->InitiateExternalFileDragDrop(path.c_str(), c->GetRECT());
  }, nullptr, 12.f, Button::Icon::Grip);
  drag->SetTooltip("Drag the current pattern into your DAW as a MIDI clip"); g->AttachControl(drag);

  // window size
  // window size: "100%" is a drawing scale of 0.75 (1200 x 750 points), see kScales in Theme.h
  for (int i = 0; i < kNumScales; i++) {
    const float s = kScales[i];
    g->AttachControl(new Button(IRECT(1394 + i * 46, 24, 1438 + i * 46, 52), kScaleNames[i], [&p, s](IControl*) { p.SetScale(s); },
      [&p, s]() { return std::fabs(p.Scale() - s) < 0.01f; }, 11.f));
  }

  // ---------------------------------------------------------------- voices (mixer)
  g->AttachControl(new Panel(IRECT(16, 74, 508, 622), kPanel, kBorder, 10.f, "VOICES"));
  g->AttachControl(new Label(IRECT(260, 74, 498, 102), "click a voice to edit it", Txt(10.f, kMuted, EAlign::Far)));
  // six voice strips, then the master strip after a small gap
  constexpr float kStripGap = 4.f, kMasterW = 74.f;
  const float sw = (472.f - kMasterW - 6.f - 5 * kStripGap) / 6.f;
  for (int v = 0; v < 6; v++) {
    const float x0 = 26 + v * (sw + kStripGap), x1 = x0 + sw, xm = (x0 + x1) / 2;
    g->AttachControl(new Button(IRECT(x0, 104, x1, 590), "", [&p, v](IControl*) { p.mVoice = v; p.mTrack = v; }, nullptr));
    // selection outline drawn by a panel that follows mVoice
    g->AttachControl(new DynText(IRECT(x0, 108, x1, 128), [v]() { return std::to_string(v + 1); }, Txt(16.f, kRedText)));
    g->AttachControl(new Label(IRECT(x0 - 2, 128, x1 + 2, 152), kStripNames[v], Txt(9.f)));
    g->AttachControl(new ArcKnob(IRECT(xm - 24, 152, xm + 24, 222), p.ParamForLxr(kPan[v]), "Pan", true));
    g->AttachControl(new Fader(IRECT(xm - 17, 226, xm + 13, 398), p.ParamForLxr(kVolume[v])));
    g->AttachControl(new LevelMeter(IRECT(xm + 17, 228, xm + 23, 396), [&p, v]() { return p.Engine().TakeVoicePeak(v); }));
    const int volIdx = p.ParamForLxr(kVolume[v]);
    g->AttachControl(new DynText(IRECT(x0, 400, x1, 418), [&p, volIdx]() { WDL_String s; p.GetParam(volIdx)->GetDisplay(s); return std::string(s.Get()); }, Txt(10.f, kTextDim)));
    // mute: the voice's sequencer track(s); solo: mute every other track
    auto tracksOf = [](int v) { return v == 5 ? std::vector<int>{ 5, 6 } : std::vector<int>{ v }; };
    g->AttachControl(new Button(IRECT(xm - 28, 420, xm - 1, 442), "M", [&p, v, tracksOf](IControl*) {
      const bool m = !p.Api()->seqIsMuted(tracksOf(v)[0]);
      for (int t : tracksOf(v)) p.Engine().PostCmd(EngineHost::kCmdMute, t, m);
    }, [&p, v]() { return p.Api()->seqIsMuted(v) != 0; }, 11.f));
    g->AttachControl(new Button(IRECT(xm + 1, 420, xm + 28, 442), "S", [&p, v, tracksOf](IControl*) {
      bool soloed = !p.Api()->seqIsMuted(v); for (int t = 0; t < 7; t++) if (FMDrum81::VoiceOfTrack(t) != v && !p.Api()->seqIsMuted(t)) soloed = false;
      for (int t = 0; t < 7; t++) p.Engine().PostCmd(EngineHost::kCmdMute, t, soloed ? 0 : (FMDrum81::VoiceOfTrack(t) != v));
    }, [&p, v]() { if (p.Api()->seqIsMuted(v)) return false; for (int t = 0; t < 7; t++) if (FMDrum81::VoiceOfTrack(t) != v && !p.Api()->seqIsMuted(t)) return false; return true; }, 11.f));
    auto* outBox = new MenuBox(IRECT(x0 + 6, 448, x1 - 6, 472), p.ParamForLxr(kAudioOut[v]), nullptr);
    outBox->SetTooltip("Out: St1 = main mix; FX1-FX4 = insert into that FX bus; Dir = this voice's own output (load FMDrum81 as a "
                       "multi-output instrument; the voice then skips the FX buses, its send and the master). St2, L1-R2 play on the main output.");
    g->AttachControl(outBox);
    // send: level knob and which bus (FX1-FX4)
    g->AttachControl(new Label(IRECT(x0, 510, x1, 526), "Send", Txt(9.f, kMuted)));
    g->AttachControl(new ArcKnob(IRECT(xm - 31, 524, xm + 1, 590), p.ParamForLxr(kSendLevel[v]), ""));
    g->AttachControl(new MenuBox(IRECT(xm + 1, 530, xm + 30, 556), p.ParamForLxr(kSendBus[v]), nullptr));
    auto* ds = new Button(IRECT(xm - 28, 480, xm - 1, 504), "", [&p, v](IControl*) { p.RandomizeVoice(v); }, nullptr, 12.f, Button::Icon::Dice, kRed);
    ds->SetTooltip("Randomize this voice's sound"); g->AttachControl(ds);
    auto* db = new Button(IRECT(xm + 1, 480, xm + 28, 504), "", [&p, v](IControl*) { p.RandomizeBeat(v); if (v == 5) p.RandomizeBeat(6); }, nullptr, 12.f, Button::Icon::Dice, kBlue);
    db->SetTooltip("New beat for this voice"); g->AttachControl(db);
  }
  // red outline around the selected strip
  class SelOutline : public IControl {
  public:
    SelOutline(FMDrum81& p, float sw) : IControl(IRECT(16, 74, 508, 622)), mP(p), mSw(sw) { mIgnoreMouse = true; }
    void Draw(IGraphics& g) override { const float x0 = 26 + mP.mVoice * (mSw + 4.f); g.DrawRoundRect(kRed, IRECT(x0, 104, x0 + mSw, 590), 8.f, nullptr, 1.5f); }
    bool IsDirty() override { if (mP.mVoice != mLast) { mLast = mP.mVoice; return true; } return false; }
  private: FMDrum81& mP; float mSw; int mLast = -1;
  };
  g->AttachControl(new SelOutline(p, sw));
  {
    // master strip: insert effect (opens the MST tab), fader and stereo meter for the main outputs
    const float x0 = 498 - kMasterW, x1 = 498, xm = (x0 + x1) / 2;
    g->AttachControl(new Panel(IRECT(x0, 104, x1, 590), IColor(255, 42, 35, 38), IColor(255, 107, 58, 55), 8.f));
    g->AttachControl(new Label(IRECT(x0, 108, x1, 128), "MST", Txt(14.f, kRedText)));
    g->AttachControl(new Label(IRECT(x0, 128, x1, 152), "Master", Txt(9.f)));
    g->AttachControl(new Label(IRECT(x0, 158, x1, 176), "Insert", Txt(9.f, kMuted)));
    // a button whose label is the master effect's name (lit when an effect is on)
    class InsertButton : public Button {
    public:
      InsertButton(const IRECT& r, FMDrum81& p) : Button(r, "", [&p](IControl*) { p.mFxBus = kMasterSlot; }, [&p]() { return p.Api()->getParam(kBusParams[kMasterSlot][0]) != 0; }, 10.f), mP(p) {}
      std::string Name() const { char t[16]; mP.Api()->paramTextFor(PAR_FX_TYPE, mP.Api()->getParam(kBusParams[kMasterSlot][0]), t, sizeof t); return t; }
      void Draw(IGraphics& g) override { mLabel = Name(); Button::Draw(g); }
      bool IsDirty() override { return Name() != mLabel || Button::IsDirty(); }
    private: FMDrum81& mP;
    };
    auto* ins = new InsertButton(IRECT(x0 + 6, 178, x1 - 6, 206), p);
    ins->SetTooltip("The master effect: everything on the main outputs goes through it, then the master fader. Click to edit it in the FX panel (MST tab).");
    g->AttachControl(ins);
    g->AttachControl(new Fader(IRECT(xm - 22, 226, xm + 8, 398), p.ParamForLxr(kMasterVol)));
    g->AttachControl(new LevelMeter(IRECT(xm + 12, 228, xm + 18, 396), [&p]() { return p.Engine().TakeMasterPeak(0); }));
    g->AttachControl(new LevelMeter(IRECT(xm + 20, 228, xm + 26, 396), [&p]() { return p.Engine().TakeMasterPeak(1); }));
    const int mv = p.ParamForLxr(kMasterVol);
    g->AttachControl(new DynText(IRECT(x0 - 4, 400, x1 + 4, 418), [&p, mv]() { WDL_String s; p.GetParam(mv)->GetDisplay(s); return std::string(s.Get()); }, Txt(8.f, kTextDim)));
    g->AttachControl(new Label(IRECT(x0, 430, x1, 450), "main out", Txt(7.f, kMuted)));
    g->AttachControl(new Label(IRECT(x0, 448, x1, 468), "1-2 only", Txt(7.f, kMuted)));
  }
  g->AttachControl(new Label(IRECT(26, 594, 498, 614), "red dice = new sound   blue dice = new beat   M/S = mute / solo", Txt(10.f, kMuted, EAlign::Near)));

  // ---------------------------------------------------------------- voice editor
  g->AttachControl(new Panel(IRECT(520, 74, 1284, 622), kPanel, kBorder, 10.f));
  g->AttachControl(new DynText(IRECT(532, 80, 900, 108), [&p]() { return std::string("Voice ") + std::to_string(p.mVoice + 1) + "  " + kVoiceNames[p.mVoice]; }, Txt(16.f, kText, EAlign::Near)));
  g->AttachControl(new Label(IRECT(880, 80, 950, 108), "Amount", Txt(10.f, kMuted, EAlign::Far)));
  g->AttachControl(new AmountSlider(IRECT(956, 80, 1072, 108), [&p]() { return p.mAmount; }, [&p](double v) { p.mAmount = v; }));
  g->AttachControl(new Button(IRECT(1078, 82, 1214, 106), "Randomize voice", [&p](IControl*) { p.RandomizeVoice(p.mVoice); }, nullptr, 11.f));
  g->AttachControl(new Button(IRECT(1218, 82, 1274, 106), "Undo", [&p](IControl*) { p.Undo(); }, nullptr, 11.f));
  const float gw = (744.f - 16.f) / 3.f, gh = (496.f - 16.f) / 3.f;
  for (int v = 0; v < 6; v++) {
    char group[16]; snprintf(group, sizeof group, "voice%d", v);
    const VoiceDef& vd = kVoices[v];
    for (int gi = 0; gi < vd.nGroups; gi++) {
      const GroupDef& gd = vd.groups[gi];
      const float gx = 530 + (gi % 3) * (gw + 8), gy = 116 + (gi / 3) * (gh + 8);
      g->AttachControl(new Panel(IRECT(gx, gy, gx + gw, gy + gh), kCard, IColor(255, 58, 62, 71), 8.f, gd.title, kRedText, 10.f), kNoTag, group);
      auto* dice = new Button(IRECT(gx + gw - 30, gy + 5, gx + gw - 8, gy + 25), "", [&p, v, gi](IControl*) { p.RandomizeGroup(v, gi); }, nullptr, 12.f, Button::Icon::Dice, kRed);
      dice->SetTooltip("Randomize this group"); g->AttachControl(dice, kNoTag, group);
      for (int c = 0; c < gd.n; c++) {
        const float cx = gx + 8 + (c % 4) * 57.f, cy = gy + 27 + (c / 4) * 66.f;
        AddLxrControl(g, p, IRECT(cx, cy, cx + 54, cy + 66), gd.ctrls[c].lxr, gd.ctrls[c].label, group);
      }
    }
  }

  // ---------------------------------------------------------------- FX buses
  // One bus at a time: tabs FX1-FX4, Send/Insert mode, effect type, then that effect's controls.
  // FX1 is the LXR-02's own bus; in Send mode the Dry/wet control sets the Return level.
  auto setParamFromUI = [&p](int idx, int value) {
    if (idx < 0) return;
    const double n = p.GetParam(idx)->ToNormalized(value);
    p.BeginInformHostOfParamChangeFromUI(idx); p.SetParameterValue(idx, n); p.EndInformHostOfParamChangeFromUI(idx); p.SendParameterValueFromDelegate(idx, n, true);
  };
  auto busVal = [&p](int bus, int field) { return p.Api()->getParam(kBusParams[bus][field]); };
  g->AttachControl(new Panel(IRECT(1296, 74, 1584, 404), kPanel, kBorder, 10.f, "FX BUSES"));
  auto* fxd = new Button(IRECT(1550, 79, 1574, 99), "", [&p](IControl*) { p.RandomizeFx(p.mFxBus); }, nullptr, 12.f, Button::Icon::Dice, kRed);
  fxd->SetTooltip("Randomize this bus's effect settings"); g->AttachControl(fxd);
  {
    // bus tabs: number on top, the bus's effect below
    class BusTab : public IControl {
    public:
      BusTab(const IRECT& r, FMDrum81& p, int bus) : IControl(r), mP(p), mBus(bus) {}
      void Draw(IGraphics& g) override {
        const bool sel = mP.mFxBus == mBus;
        g.FillRoundRect(sel ? kRed : (mMouseIsOver ? kBorder : kRaised), mRECT, 6.f);
        g.DrawRoundRect(sel ? kRed : kBorderHi, mRECT, 6.f);
        char n[8]; if (mBus == kMasterSlot) snprintf(n, sizeof n, "MST"); else snprintf(n, sizeof n, "FX%d", mBus + 1);
        DrawFit(g, Txt(11.f, sel ? kBg : kText), n, IRECT(mRECT.L, mRECT.T + 2, mRECT.R, mRECT.MH() + 1));
        DrawFit(g, Txt(8.f, sel ? kBg : kMuted), Type().c_str(), IRECT(mRECT.L, mRECT.MH() - 1, mRECT.R, mRECT.B - 2));
      }
      std::string Type() const {
        char t[16]; const FmdApi* a = mP.Api(); if (!a) return "";
        const int v = a->getParam(kBusParams[mBus][0]);
        a->paramTextFor(kBusParams[0][0], v, t, sizeof t);
        if (mBus < kNumBuses && a->getParam(kBusMode[mBus])) { std::string s(t); return s + " (s)"; }
        return t;
      }
      bool IsDirty() override { const std::string k = Type() + (mP.mFxBus == mBus ? "*" : ""); if (k != mLast) { mLast = k; return true; } return IControl::IsDirty(); }
      void OnMouseDown(float, float, const IMouseMod&) override { mP.mFxBus = mBus; SetDirty(false); }
      void OnMouseOver(float x, float y, const IMouseMod& mod) override { IControl::OnMouseOver(x, y, mod); SetDirty(false); }
      void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
    private: FMDrum81& mP; int mBus; std::string mLast;
    };
    for (int b = 0; b <= kMasterSlot; b++) g->AttachControl(new BusTab(IRECT(1306 + b * 54.f, 104, 1306 + b * 54.f + 52, 144), p, b));
    // mode
    g->AttachControl(new Label(IRECT(1306, 150, 1354, 176), "Mode", Txt(10.f, kMuted, EAlign::Near)), kNoTag, "busmode");
    g->AttachControl(new Label(IRECT(1306, 150, 1574, 176), "Master insert, on the whole main mix", Txt(9.f, kMuted, EAlign::Near)), kNoTag, "mstnote");
    for (int m = 0; m < 2; m++) {
      auto* mb = new Button(IRECT(1356 + m * 110.f, 150, 1356 + m * 110.f + 108, 176), m ? "Insert" : "Send", [&p, m, setParamFromUI](IControl*) {
        if (p.mFxBus < kNumBuses) setParamFromUI(p.ParamForLxr(kBusMode[p.mFxBus]), m ? 0 : 1);
      }, [&p, m]() { return p.mFxBus < kNumBuses && (p.Api()->getParam(kBusMode[p.mFxBus]) != 0) == (m == 0); }, 11.f);
      mb->SetTooltip(m ? "Insert: voices whose Out is set to this bus go through it completely"
                       : "Send: voices feed this bus with their Send knob and stay dry on their own output; only the effect comes back");
      g->AttachControl(mb, kNoTag, "busmode");
    }
    // effect type
    int lo, hi; a->paramRange(PAR_FX_TYPE, &lo, &hi);
    const int nTypes = hi - lo + 1;
    const float bw = 268.f / nTypes;
    for (int t = 0; t < nTypes; t++) {
      char txt[16]; a->paramTextFor(PAR_FX_TYPE, lo + t, txt, 16);
      const int val = lo + t;
      g->AttachControl(new Button(IRECT(1306 + t * bw, 182, 1306 + (t + 1) * bw - 2, 208), txt, [&p, val, setParamFromUI](IControl*) {
        setParamFromUI(p.ParamForLxr(kBusParams[p.mFxBus][0]), val);
      }, [&p, val, busVal]() { return busVal(p.mFxBus, 0) == val; }, 11.f));
    }
    // each bus's controls for each effect type; the Watcher shows one set
    for (int b = 0; b <= kMasterSlot; b++) {
      for (int t = 0; t < (int)(sizeof kFx / sizeof kFx[0]); t++) {
        char group[16]; snprintf(group, sizeof group, "fx%d_%d", b, t);
        int n = 0;
        for (int c = 0; c < kFx[t].n; c++) {
          const int lxr1 = kFx[t].ctrls[c].lxr;
          if (lxr1 == PAR_FX_TYPE) continue;
          int f = 0; while (f < 11 && kBusParams[0][f] != lxr1) f++;
          if (f == 11 || (b == kMasterSlot && f == 1)) continue; // the master effect always feeds the main outputs
          const float cx = 1306 + (n % 4) * 67.f, cy = 214 + (n / 4) * 92.f;
          const IRECT cell(cx, cy, cx + 64, cy + 74);
          const char* label = f == 1 ? "Out" : kFx[t].ctrls[c].label;
          if (f == 2) { // dry/wet, or Return in send mode
            char gi[16], gs[16]; snprintf(gi, sizeof gi, "fxdw%d_%d_0", b, t); snprintf(gs, sizeof gs, "fxdw%d_%d_1", b, t);
            AddLxrControl(g, p, cell, kBusParams[b][f], "Dry/wet", gi);
            AddLxrControl(g, p, cell, kBusParams[b][f], "Return", gs);
          } else AddLxrControl(g, p, cell, kBusParams[b][f], label, group);
          n++;
        }
      }
    }
  }

  // ---------------------------------------------------------------- global & morph
  g->AttachControl(new Panel(IRECT(1296, 416, 1584, 622), kPanel, kBorder, 10.f, "GLOBAL & MORPH"));
  {
    struct G { int lxr; const char* label; } gl[] = { { PAR_SHUFFLE, "Shuffle" }, { PAR_ROLL, "Roll rate" }, { PAR_VOICE_DECIMATION_ALL, "Bit rate" },
                                                       { PAR_MORPH, "Morph" }, { PAR_MORPH_KIT_DEST, "Morph kit" } };
    for (int i = 0; i < 5; i++) {
      const float cx = 1302 + i * 56.f, cy = 444;
      AddLxrControl(g, p, IRECT(cx, cy, cx + 56, cy + 70), gl[i].lxr, gl[i].label, "");
    }
    g->AttachControl(new Label(IRECT(1306, 518, 1574, 538), "Tempo follows your DAW.", Txt(10.f, kMuted, EAlign::Near)));
    g->AttachControl(new Label(IRECT(1306, 538, 1574, 558), "Morph blends toward the target kit.", Txt(10.f, kMuted, EAlign::Near)));
    g->AttachControl(new Button(IRECT(1306, 576, 1438, 604), "Import kit file...", [&p](IControl* c) {
      WDL_String file, dir; c->GetUI()->PromptForFile(file, dir, EFileAction::Open, "SND snd", [&p](const WDL_String& f, const WDL_String&) {
        if (f.GetLength()) { bool ok = false; p.Engine().WithEngine([&](const FmdApi& a) { ok = a.fileImportKit(f.Get(), p.mKitSlot); }); if (ok) p.LoadKit(p.mKitSlot); } });
    }, nullptr, 11.f));
    g->AttachControl(new Button(IRECT(1442, 576, 1574, 604), "Export kit file...", [&p](IControl* c) {
      WDL_String file("FMDKIT.SND"), dir; c->GetUI()->PromptForFile(file, dir, EFileAction::Save, "SND", [&p](const WDL_String& f, const WDL_String&) {
        if (f.GetLength()) { p.StoreKit(p.mKitSlot); p.Engine().WithEngine([&](const FmdApi& a) { a.fileExportKit(f.Get(), p.mKitSlot); }); } });
    }, nullptr, 11.f));
  }

  // ---------------------------------------------------------------- sequencer
  g->AttachControl(new Panel(IRECT(16, 634, 1336, 986), kPanel, kBorder, 10.f));
  g->AttachControl(new DynText(IRECT(28, 640, 300, 668), [&p]() { return "SEQUENCER  -  PATTERN " + PatternName(p.EditPattern()); }, Txt(13.f, kText, EAlign::Near)));
  g->AttachControl(new DynText(IRECT(300, 640, 470, 668), [&p]() { return std::string("Track: ") + kTrackNames[p.mTrack]; }, Txt(10.f, kMuted, EAlign::Near)));
  {
    auto pat = [&p]() { return p.EditPattern(); };
    ValueBox::Spec len; len.label = "Length"; len.lo = 1; len.hi = 64; len.dflt = 16;
    len.get = [&p, pat]() { return p.Api()->trackLength(pat(), p.mTrack); };
    // with "All lanes" lit, Length sets every track of the pattern
    static bool sAllLanes = false;
    len.set = [&p, pat](int v) {
      if (sAllLanes) for (int t = 0; t < FMD_NUM_TRACKS; t++) p.Engine().PostCmd(EngineHost::kCmdTrackLength, pat(), t, v);
      else p.Engine().PostCmd(EngineHost::kCmdTrackLength, pat(), p.mTrack, v);
    };
    g->AttachControl(new ValueBox(IRECT(470, 644, 574, 668), len));
    auto* all = new Button(IRECT(578, 644, 664, 668), "All lanes", [](IControl*) { sAllLanes = !sAllLanes; }, []() { return sAllLanes; }, 11.f);
    all->SetTooltip("When lit, changing Length changes every lane of this pattern"); g->AttachControl(all);
    ValueBox::Spec dir; dir.label = "Direction"; dir.lo = 0; dir.hi = 3; dir.listed = true;
    dir.get = [&p, pat]() { return p.Api()->trackDirection(pat(), p.mTrack); };
    dir.set = [&p, pat](int v) { p.Engine().PostCmd(EngineHost::kCmdTrackDir, pat(), p.mTrack, v); };
    dir.text = [](int v) { return std::string(kDirNames[v & 3]); };
    g->AttachControl(new ValueBox(IRECT(672, 644, 804, 668), dir));
    static int sHits = 4, sRot = 0;
    ValueBox::Spec hits; hits.label = "Euclid hits"; hits.lo = 1; hits.hi = 64; hits.dflt = 4;
    hits.get = []() { return sHits; };
    hits.set = [&p, pat](int v) { sHits = v; p.Engine().PostCmd(EngineHost::kCmdEuclid, pat(), p.mTrack, sHits, sRot); };
    g->AttachControl(new ValueBox(IRECT(810, 644, 936, 668), hits));
    ValueBox::Spec rot; rot.label = "Rotate"; rot.lo = 0; rot.hi = 63;
    rot.get = []() { return sRot; };
    rot.set = [&p, pat](int v) { sRot = v; p.Engine().PostCmd(EngineHost::kCmdEuclid, pat(), p.mTrack, sHits, sRot); };
    g->AttachControl(new ValueBox(IRECT(942, 644, 1048, 668), rot));
    g->AttachControl(new MenuButton(IRECT(1058, 644, 1170, 668), []() { return std::string("Copy to..."); },
      [](IPopupMenu& m) { for (int t = 0; t < 7; t++) m.AddItem(kTrackNames[t]); },
      [&p, pat](int t, MenuButton*) { p.Engine().PostCmd(EngineHost::kCmdTrackCopy, pat(), p.mTrack, t); }, 11.f));
    g->AttachControl(new Button(IRECT(1176, 644, 1246, 668), "Clear", [&p, pat](IControl*) { p.Engine().PostCmd(EngineHost::kCmdTrackClear, pat(), p.mTrack); }, nullptr, 11.f));
  }
  // track rows
  for (int t = 0; t < 7; t++) {
    const float y = 676 + t * (StepGrid::kRowH + StepGrid::kRowGap);
    class TrackLabel : public IControl {
    public:
      TrackLabel(const IRECT& r, FMDrum81& p, int t) : IControl(r), mP(p), mT(t) {}
      void Draw(IGraphics& g) override {
        const bool sel = mP.mTrack == mT, muted = mP.Api()->seqIsMuted(mT);
        g.FillRect(muted ? kBorder : kRed, IRECT(mRECT.L, mRECT.T + 3, mRECT.L + 4, mRECT.B - 5));
        DrawFit(g, Txt(11.f, sel ? kText : (muted ? kMuted : kTextDim), EAlign::Near), kTrackNames[mT], IRECT(mRECT.L + 9, mRECT.T, mRECT.R, mRECT.B - 2));
        if (sel) g.DrawLine(kBlue, mRECT.L + 9, mRECT.B - 3, mRECT.R - 6, mRECT.B - 3, nullptr, 1.5f);
      }
      bool IsDirty() override { const int s = (mP.mTrack == mT) * 2 + mP.Api()->seqIsMuted(mT); if (s != mLast) { mLast = s; return true; } return false; }
      void OnMouseDown(float, float, const IMouseMod& mod) override {
        if (mod.R || mod.C) mP.Engine().PostCmd(EngineHost::kCmdMute, mT, !mP.Api()->seqIsMuted(mT));
        else { mP.mTrack = mT; mP.mVoice = FMDrum81::VoiceOfTrack(mT); }
      }
    private: FMDrum81& mP; int mT; int mLast = -1;
    };
    auto* tl = new TrackLabel(IRECT(26, y, 112, y + StepGrid::kRowH), p, t);
    tl->SetTooltip("Click to select; right-click to mute"); g->AttachControl(tl);
    ValueBox::Spec dir; dir.lo = 0; dir.hi = 3; dir.listed = true; dir.labelLeft = false;
    dir.get = [&p, t]() { return p.Api()->trackDirection(p.EditPattern(), t); };
    dir.set = [&p, t](int v) { p.Engine().PostCmd(EngineHost::kCmdTrackDir, p.EditPattern(), t, v); };
    dir.text = [](int v) { return std::string(kDirNames[v & 3]); };
    g->AttachControl(new ValueBox(IRECT(114, y + 1, 146, y + StepGrid::kRowH - 3), dir));
    auto* d = new Button(IRECT(150, y + 1, 172, y + StepGrid::kRowH - 3), "", [&p, t](IControl*) { p.RandomizeBeat(t); }, nullptr, 12.f, Button::Icon::Dice, kBlue);
    d->SetTooltip("New beat for this track"); g->AttachControl(d);
  }
  g->AttachControl(new StepGrid(IRECT(178, 676, 178 + StepGrid::Width(), 676 + 7 * (StepGrid::kRowH + StepGrid::kRowGap)), p));

  // step inspector
  g->AttachControl(new Panel(IRECT(26, 872, 1326, 908), kCard, IColor(255, 58, 62, 71), 8.f));
  g->AttachControl(new DynText(IRECT(36, 872, 200, 908), [&p]() { return "STEP " + std::to_string(p.mStep + 1) + "  " + kTrackNames[p.mTrack]; }, Txt(10.f, kBlue, EAlign::Near)));
  {
    auto getStep = [&p]() { FmdStep s; p.Api()->stepGet(p.EditPattern(), p.mTrack, p.mStep, &s); return s; };
    auto field = [&p, getStep](std::function<int(const FmdStep&)> get, std::function<void(FmdStep&, int)> set) {
      return std::make_pair([getStep, get]() { return get(getStep()); }, [&p, getStep, set](int v) { FmdStep s = getStep(); set(s, v); p.SetStep(p.mTrack, p.mStep, s); });
    };
    // each field is as wide as its label (measured in the UI font) plus its box
    float xCur = 196;
    auto add = [&](float, float, const char* label, int lo, int hi, int dflt, bool listed, std::function<int(const FmdStep&)> get,
                   std::function<void(FmdStep&, int)> set, std::function<std::string(int)> text = nullptr, float boxW = 46.f) {
      ValueBox::Spec s; s.label = label; s.lo = lo; s.hi = hi; s.dflt = dflt; s.listed = listed; s.boxW = boxW;
      auto f = field(get, set); s.get = f.first; s.set = f.second; s.text = text;
      IRECT m; g->MeasureText(Txt(10.f, kMuted, EAlign::Far), label, m);
      const float w = m.W() + 6 + boxW;
      g->AttachControl(new ValueBox(IRECT(xCur, 878, xCur + w, 902), s));
      xCur += w + 9;
    };
    add(212, 290, "Vel", 1, 127, 100, false, [](const FmdStep& s) { return (int)s.velocity; }, [](FmdStep& s, int v) { s.velocity = (uint8_t)v; });
    add(296, 380, "Note", 0, 127, 60, false, [](const FmdStep& s) { return (int)s.note; }, [](FmdStep& s, int v) { s.note = (uint8_t)v; },
        [](int v) { static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return std::string(n[v % 12]) + std::to_string(v / 12 - 1); });
    add(386, 470, "Prob", 0, 100, 100, false, [](const FmdStep& s) { return (int)s.prob; }, [](FmdStep& s, int v) { s.prob = (uint8_t)v; }, [](int v) { return std::to_string(v) + "%"; });
    add(476, 572, "Ratchet", 0, 5, 0, true, [](const FmdStep& s) { return (int)s.ratchet; }, [](FmdStep& s, int v) { s.ratchet = (uint8_t)v; }, [](int v) { return std::string(kRatchetNames[v]); });
    add(578, 706, "Ratchet chance", 0, 100, 100, false, [](const FmdStep& s) { return (int)s.ratchetChance; }, [](FmdStep& s, int v) { s.ratchetChance = (uint8_t)v; }, [](int v) { return std::to_string(v) + "%"; });
    add(712, 790, "Shift", -7, 7, 0, false, [](const FmdStep& s) { return (int)s.shift; }, [](FmdStep& s, int v) { s.shift = (int8_t)v; }, [](int v) { return (v > 0 ? "+" : "") + std::to_string(v); });
    const int nTargets = p.Api()->modTargetCount();
    auto targetName = [&p](int v) { char b[40]; p.Api()->modTargetName(v, b, 40); return std::string(b); };
    // per-step decay: a parameter lock on the track's amp-envelope decay (closed / open decay for the hats)
    static int sDecayTarget[FMD_NUM_TRACKS];
    for (int t = 0; t < FMD_NUM_TRACKS; t++) {
      const int voice = t < 5 ? t + 1 : 6;
      const char* want = t < 5 ? "Veloc EG Decay" : (t == 5 ? "Veloc EG Dcy Clsd" : "Veloc EG Dcy Open");
      sDecayTarget[t] = 0;
      for (int i = 1; i < nTargets; i++) if (p.Api()->modTargetVoice(i) == voice && targetName(i) == want) { sDecayTarget[t] = i; break; }
    }
    add(0, 0, "Decay", -1, 127, -1, false, [&p](const FmdStep& s) {
        const int tg = sDecayTarget[p.mTrack];
        if (tg && s.lock1Target == tg) return (int)s.lock1Value;
        if (tg && s.lock2Target == tg) return (int)s.lock2Value;
        return -1;
      }, [&p](FmdStep& s, int v) {
        const int tg = sDecayTarget[p.mTrack]; if (!tg) return;
        uint8_t* slotT = s.lock1Target == tg ? &s.lock1Target : (s.lock2Target == tg ? &s.lock2Target : nullptr);
        uint8_t* slotV = slotT == &s.lock1Target ? &s.lock1Value : &s.lock2Value;
        if (v < 0) { if (slotT) { *slotT = 0; *slotV = 0; } return; }   // off: the kit's decay
        if (!slotT) {                                                  // first use: start from the kit's decay
          if (!s.lock1Target) { slotT = &s.lock1Target; slotV = &s.lock1Value; }
          else { slotT = &s.lock2Target; slotV = &s.lock2Value; }      // both locks busy: Lock 2 becomes the decay
          *slotT = (uint8_t)tg;
          v = p.Api()->getParam(p.Api()->modTargetParam(tg));
        }
        *slotV = (uint8_t)std::max(0, std::min(127, v));
      }, [](int v) { return v < 0 ? std::string("off") : std::to_string(v); });
    add(796, 974, "Lock 1", 0, nTargets - 1, 0, true, [](const FmdStep& s) { return (int)s.lock1Target; }, [](FmdStep& s, int v) { s.lock1Target = (uint8_t)v; }, targetName, 104.f);
    add(978, 1030, "=", 0, 127, 64, false, [](const FmdStep& s) { return (int)s.lock1Value; }, [](FmdStep& s, int v) { s.lock1Value = (uint8_t)v; });
    add(1036, 1214, "Lock 2", 0, nTargets - 1, 0, true, [](const FmdStep& s) { return (int)s.lock2Target; }, [](FmdStep& s, int v) { s.lock2Target = (uint8_t)v; }, targetName, 104.f);
    add(1218, 1270, "=", 0, 127, 64, false, [](const FmdStep& s) { return (int)s.lock2Value; }, [](FmdStep& s, int v) { s.lock2Value = (uint8_t)v; });
  }
  // song row
  g->AttachControl(new Button(IRECT(26, 918, 140, 944), "Song mode", [&p](IControl*) {
    const int on = !p.Api()->songIsEnabled(); p.Engine().WithEngine([on](const FmdApi& a) { a.songSetEnabled(on); });
  }, [&p]() { return p.Api()->songIsEnabled() != 0; }, 11.f));
  g->AttachControl(new Button(IRECT(146, 918, 312, 944), "Add pattern to song", [&p](IControl*) {
    const int pat = p.EditPattern();
    p.Engine().WithEngine([pat](const FmdApi& a) { for (int i = 0; i < FMD_SONG_LENGTH; i++) if (a.songGet(i) >= FMD_SONG_END) { a.songSet(i, pat); if (i + 1 < FMD_SONG_LENGTH) a.songSet(i + 1, FMD_SONG_END); break; } });
  }, nullptr, 11.f));
  g->AttachControl(new Button(IRECT(318, 918, 420, 944), "Clear song", [&p](IControl*) {
    p.Engine().WithEngine([](const FmdApi& a) { a.songSet(0, FMD_SONG_END); });
  }, nullptr, 11.f));
  g->AttachControl(new DynText(IRECT(432, 918, 1326, 944), [&p]() {
    std::string s = "Song: ";
    int n = 0;
    for (int i = 0; i < FMD_SONG_LENGTH; i++) { const int v = p.Api()->songGet(i); if (v >= FMD_SONG_END) break; s += PatternName(v) + " "; n++; }
    if (!n) s += "empty - add patterns, then turn on Song mode to play them in order";
    return s;
  }, Txt(10.f, kTextDim, EAlign::Near)));
  g->AttachControl(new Label(IRECT(26, 950, 1326, 976), "Click a step to turn it on/off and select it (drag to paint, Alt-click to only select). Brightness = velocity; marks show ratchet, probability, blue dot = lock.", Txt(10.f, kMuted, EAlign::Near)));

  // ---------------------------------------------------------------- patterns
  g->AttachControl(new Panel(IRECT(1348, 634, 1584, 986), kPanel, kBorder, 10.f, "PATTERNS"));
  g->AttachControl(new PatternBank(IRECT(1358, 664, 1574, 900), p));
  g->AttachControl(new Label(IRECT(1358, 900, 1574, 920), "Click to queue; red = playing", Txt(10.f, kMuted, EAlign::Near)));
  g->AttachControl(new MenuButton(IRECT(1358, 924, 1464, 950), []() { return std::string("Copy to..."); },
    [](IPopupMenu& m) { for (int i = 0; i < kNumPatterns; i++) m.AddItem(PatternName(i).c_str()); },
    [&p](int dst, MenuButton*) { p.Engine().PostCmd(EngineHost::kCmdPatternCopy, p.EditPattern(), dst); }, 11.f));
  g->AttachControl(new Button(IRECT(1470, 924, 1574, 950), "Clear pattern", [&p](IControl*) { p.Engine().PostCmd(EngineHost::kCmdPatternClear, p.EditPattern()); }, nullptr, 11.f));

  // show only the selected voice's editor and the selected bus's controls for its effect and mode
  g->AttachControl(new Watcher(g->GetBounds(), [g, &p, lastVoice = -1, lastKey = -1]() mutable {
    const int bus = p.mFxBus, fxType = p.Api()->getParam(kBusParams[bus][0]), mode = (bus < kNumBuses && p.Api()->getParam(kBusMode[bus])) ? 1 : 0;
    const int key = bus * 100 + fxType * 10 + mode;
    if (p.mVoice == lastVoice && key == lastKey) return false;
    lastVoice = p.mVoice; lastKey = key;
    for (int v = 0; v < 6; v++) { char grp[16]; snprintf(grp, sizeof grp, "voice%d", v); g->ForControlInGroup(grp, [v, &p](IControl* c) { c->Hide(v != p.mVoice); }); }
    g->ForControlInGroup("busmode", [=](IControl* c) { c->Hide(bus == kMasterSlot); });
    g->ForControlInGroup("mstnote", [=](IControl* c) { c->Hide(bus != kMasterSlot); });
    for (int b = 0; b <= kMasterSlot; b++)
      for (int t = 0; t < (int)(sizeof kFx / sizeof kFx[0]); t++) {
        char grp[24]; snprintf(grp, sizeof grp, "fx%d_%d", b, t);
        g->ForControlInGroup(grp, [=](IControl* c) { c->Hide(b != bus || t != fxType); });
        for (int m = 0; m < 2; m++) {
          snprintf(grp, sizeof grp, "fxdw%d_%d_%d", b, t, m);
          g->ForControlInGroup(grp, [=](IControl* c) { c->Hide(b != bus || t != fxType || m != mode); });
        }
      }
    g->SetAllControlsDirty();
    return true;
  }));
}

}} // namespace fmd::ui
