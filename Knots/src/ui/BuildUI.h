// Knots - the panel
// SPDX-License-Identifier: MIT
#pragma once
#include "IGraphics.h"
class Knots;
namespace knotsplug { namespace ui {
void BuildUI(iplug::igraphics::IGraphics* g, Knots& p);
void ShowDrawer(iplug::igraphics::IGraphics* g, bool open);   // the LFOs, under the drawer bar
}}
