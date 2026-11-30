// Mist - the panel
// SPDX-License-Identifier: MIT
#pragma once
#include "IGraphics.h"
class Mist;
namespace mistplug { namespace ui {
void BuildUI(iplug::igraphics::IGraphics* g, Mist& p);
void ShowDrawer(iplug::igraphics::IGraphics* g, bool open);   // the LFOs, under the drawer bar
}}
