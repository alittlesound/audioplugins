// Halo - the panel
// SPDX-License-Identifier: MIT
#pragma once
#include "IGraphics.h"
class Halo;
namespace haloplug { namespace ui {
void BuildUI(iplug::igraphics::IGraphics* g, Halo& p);
void ShowDrawer(iplug::igraphics::IGraphics* g, bool open);   // the LFOs, under the drawer bar
}}
