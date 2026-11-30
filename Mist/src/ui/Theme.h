// Mist - colours and text (the MPC version's panel colours, Titillium Web)
// SPDX-License-Identifier: MIT
#pragma once
#include "IControl.h"

namespace mistplug { namespace ui {
using namespace iplug::igraphics;

inline const IColor kBg(255, 230, 227, 220);        // window
inline const IColor kCardBg(255, 245, 243, 238);    // the knob cards
inline const IColor kCardEdge(255, 207, 203, 193);
inline const IColor kPanel(255, 243, 241, 236);     // the LFO drawer
inline const IColor kPanelLine(255, 214, 210, 200);
inline const IColor kCard(255, 251, 250, 247);      // one LFO in the drawer
inline const IColor kCardLine(255, 221, 217, 207);
inline const IColor kInk(255, 32, 36, 39);          // labels
inline const IColor kInkSoft(255, 74, 80, 85);      // hints and small captions
inline const IColor kInkDim(255, 94, 98, 95);
inline const IColor kDark(255, 35, 40, 43);         // knob bodies, selected buttons
inline const IColor kWhite(255, 255, 255, 255);
inline const IColor kTeal(255, 15, 106, 95);        // values, LFO tags
inline const IColor kArc(255, 18, 128, 111);        // knob arcs
inline const IColor kRed(255, 168, 50, 31);         // attenuverter pointers, LFO amount, FREEZE, Pitch Follow
inline const IColor kAqua(255, 0, 127, 140);        // the module's highlighted names
inline const IColor kMagenta(255, 196, 36, 90);
inline const IColor kTrack(255, 207, 203, 193);     // knob tracks and dividers
inline const IColor kSoftLine(255, 201, 196, 185);  // dice button borders
inline const IColor kMidiOn(255, 47, 180, 90);      // the MIDI tag

// Font names, loaded in BuildUI.
inline const char* const kRegular = "Regular";
inline const char* const kSemi = "SemiBold";
inline const char* const kBold = "Bold";

// Sizes are CSS pixels (the em size), as in the mockup. NanoVG sizes text by its full line height
// (ascender + descender), which for Titillium Web is 1.521 em.
constexpr float kEmToNvg = 1.521f;

// Window sizes, as drawing scales of the 1600-wide layout: 75%, 100%, 150%, 200%. "100%" is 1200 points wide.
constexpr float kScales[4] = { 0.5625f, 0.75f, 1.125f, 1.5f };
inline const char* const kScaleNames[4] = { "75%", "100%", "150%", "200%" };
constexpr float kDefaultScale = 0.75f;
// At 75% the text is drawn this much larger than the layout, so it stays readable on laptop screens.
constexpr float kSmallTextBoost = 1.25f;
inline float TextBoost(const IGraphics& g) { return g.GetDrawScale() < 0.6f ? kSmallTextBoost : 1.f; }

inline IText Txt(const IGraphics& g, float size, const IColor& c, const char* font = kBold, EAlign a = EAlign::Center, EVAlign v = EVAlign::Middle)
{ return IText(size * kEmToNvg * TextBoost(g), c, font, a, v); }

}} // namespace mistplug::ui
