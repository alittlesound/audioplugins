// FMDrum81 - sound and beat randomizers
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <vector>
#include <random>
#include <utility>
#include "fmd_api.h"

namespace fmd {

using ParamChanges = std::vector<std::pair<int, int>>; // (LXR parameter, value)

class Randomizer {
public:
  Randomizer() : mRng(std::random_device{}()) {}

  // amount 0..1: how far each value moves from where it is toward a random value
  ParamChanges Group(const FmdApi& api, int voice, int group, double amount);
  ParamChanges Voice(const FmdApi& api, int voice, double amount);
  ParamChanges AllVoices(const FmdApi& api, double amount);
  ParamChanges Fx(const FmdApi& api, int bus /* 0-3 = FX1-FX4, 4 = master */, double amount);

  // a new beat for one sequencer track (0-6) of `pattern`; amount scales density and variation
  std::vector<FmdStep> Beat(const FmdApi& api, int pattern, int track, double amount);

private:
  void One(const FmdApi& api, int lxr, double amount, ParamChanges& out);
  std::mt19937 mRng;
  double U() { return std::uniform_real_distribution<double>(0.0, 1.0)(mRng); }
};

} // namespace fmd
