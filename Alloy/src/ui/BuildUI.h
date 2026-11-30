// Alloy - the panel
// SPDX-License-Identifier: MIT
#pragma once
#include "IGraphics.h"
class Alloy;
namespace alloyplug { namespace ui {
void BuildUI(iplug::igraphics::IGraphics* g, Alloy& p);
void ShowDrawer(iplug::igraphics::IGraphics* g, bool open);   // the LFOs, under the drawer bar
}}
