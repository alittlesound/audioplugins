// Droplets - the panel
// SPDX-License-Identifier: MIT
#pragma once
#include "IGraphics.h"
class Droplets;
namespace dropletsplug { namespace ui {
void BuildUI(iplug::igraphics::IGraphics* g, Droplets& p);
void ShowDrawer(iplug::igraphics::IGraphics* g, bool open);   // the LFOs, under the drawer bar
}}
