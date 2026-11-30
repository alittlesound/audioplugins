// FMDrum81 - colours and text styles (charcoal panel, red for anything switched on)
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "IControl.h"

namespace fmd { namespace ui {
using namespace iplug::igraphics;

inline const IColor kBg(255, 20, 21, 24);
inline const IColor kPanel(255, 31, 33, 38);
inline const IColor kCard(255, 42, 45, 51);
inline const IColor kRaised(255, 43, 46, 53);
inline const IColor kWell(255, 17, 18, 21);
inline const IColor kBorder(255, 53, 57, 67);
inline const IColor kBorderHi(255, 69, 74, 85);
inline const IColor kText(255, 235, 231, 223);
inline const IColor kTextDim(255, 201, 197, 189);
inline const IColor kMuted(255, 163, 166, 173);
inline const IColor kRed(255, 239, 79, 69);
inline const IColor kRedText(255, 255, 122, 112);
inline const IColor kBlue(255, 90, 169, 230);
inline const IColor kStepOff(255, 47, 50, 56);
inline const IColor kStepOffAlt(255, 38, 40, 45);
inline const IColor kStepOut(255, 28, 29, 33);   // beyond the track length
inline const IColor kCap(255, 217, 212, 202);

// every text size in the UI code is the original design size; kFontBump makes all of it larger
constexpr float kFontBump = 6.f;
inline IText Txt(float size, const IColor& c = kText, EAlign a = EAlign::Center, EVAlign v = EVAlign::Middle)
{ return IText(size + kFontBump, c, "Roboto-Regular", a, v); }

}} // namespace fmd::ui
