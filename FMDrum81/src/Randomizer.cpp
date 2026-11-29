// FMDrum81 - sound and beat randomizers
// SPDX-License-Identifier: GPL-3.0-only
#include "Randomizer.h"
#include "generated/Layout.h"
#include <algorithm>
#include <cmath>

namespace fmd {

// parameters that change routing or MIDI mapping rather than the sound: never randomized
static bool Excluded(int lxr)
{
  for (int i = 0; i < 7; i++) if (lxr == kMidiChan[i] || lxr == kMidiNote[i]) return true;
  for (int i = 0; i < 6; i++) if (lxr == kAudioOut[i]) return true;
  if (lxr >= PAR_VOICE_LFO1 && lxr <= PAR_VOICE_LFO6) return true;
  for (int b = 0; b <= kMasterSlot; b++) if (lxr == kBusParams[b][0] || lxr == kBusParams[b][1] || (b < kNumBuses && lxr == kBusMode[b])) return true;
  if (lxr == kMasterVol) return true;
  for (int v = 0; v < 6; v++) if (lxr == kSendBus[v]) return true;
  return false;
}

void Randomizer::One(const FmdApi& api, int lxr, double amount, ParamChanges& out)
{
  if (Excluded(lxr)) return;
  int lo, hi; api.paramRange(lxr, &lo, &hi);
  if (hi <= lo) return;
  const int cur = api.getParam(lxr);
  const int rnd = lo + (int)(U() * (hi - lo + 1)) % (hi - lo + 1);
  const int dtype = api.paramDtype(lxr);
  const bool stepped = (hi - lo) < 16 || dtype == 3 /* menu */;
  int v;
  if (stepped) v = U() < amount ? rnd : cur;          // lists and switches: jump or stay
  else v = (int)std::lround(cur + (rnd - cur) * amount);
  v = std::clamp(v, lo, hi);
  if (v != cur) out.emplace_back(lxr, v);
}

ParamChanges Randomizer::Group(const FmdApi& api, int voice, int group, double amount)
{
  ParamChanges out;
  if (voice < 0 || voice >= 6 || group < 0 || group >= kVoices[voice].nGroups) return out;
  const GroupDef& g = kVoices[voice].groups[group];
  for (int i = 0; i < g.n; i++) One(api, g.ctrls[i].lxr, amount, out);
  return out;
}

ParamChanges Randomizer::Voice(const FmdApi& api, int voice, double amount)
{
  ParamChanges out;
  for (int g = 0; g < kVoices[voice].nGroups; g++) { auto c = Group(api, voice, g, amount); out.insert(out.end(), c.begin(), c.end()); }
  // keep the level in a usable range, but vary pan a little
  One(api, kPan[voice], amount * 0.5, out);
  return out;
}

ParamChanges Randomizer::AllVoices(const FmdApi& api, double amount)
{
  ParamChanges out;
  for (int v = 0; v < 6; v++) { auto c = Voice(api, v, amount); out.insert(out.end(), c.begin(), c.end()); }
  return out;
}

ParamChanges Randomizer::Fx(const FmdApi& api, int bus, double amount)
{
  ParamChanges out;
  if (bus < 0 || bus > kMasterSlot) return out;
  const int type = api.getParam(kBusParams[bus][0]);
  if (type >= 0 && type < (int)(sizeof kFx / sizeof kFx[0]))
    for (int i = 0; i < kFx[type].n; i++)
      for (int f = 0; f < 11; f++) if (kBusParams[0][f] == kFx[type].ctrls[i].lxr) One(api, kBusParams[bus][f], amount, out);
  return out;
}

// Weights per 16th within a bar for each track: drum 1 (kick), drum 2, drum 3, snare/clap,
// cymbal, closed hi-hat, open hi-hat.
static const float kWeights[7][16] = {
  { 1.f, .04f, .10f, .12f, .40f, .04f, .25f, .10f, .70f, .04f, .25f, .15f, .35f, .08f, .30f, .12f },
  { .05f, .03f, .05f, .03f, .05f, .03f, .08f, .03f, .05f, .03f, .10f, .05f, .10f, .10f, .25f, .20f },
  { .03f, .03f, .05f, .03f, .05f, .05f, .05f, .03f, .03f, .03f, .08f, .05f, .12f, .15f, .20f, .25f },
  { .00f, .04f, .04f, .08f, 1.f, .08f, .04f, .15f, .05f, .10f, .05f, .10f, 1.f, .12f, .10f, .25f },
  { .55f, .02f, .02f, .02f, .03f, .02f, .02f, .02f, .05f, .02f, .02f, .02f, .03f, .02f, .02f, .02f },
  { .90f, .35f, .80f, .35f, .90f, .35f, .80f, .40f, .90f, .35f, .80f, .35f, .90f, .40f, .80f, .45f },
  { .02f, .02f, .35f, .02f, .02f, .02f, .30f, .02f, .02f, .02f, .35f, .02f, .02f, .02f, .30f, .05f },
};

std::vector<FmdStep> Randomizer::Beat(const FmdApi& api, int pattern, int track, double amount)
{
  const int len = api.trackLength(pattern, track);
  std::vector<FmdStep> steps(64);
  for (int s = 0; s < 64; s++) {
    FmdStep st; api.stepGet(pattern, track, s, &st);
    st.on = 0; st.velocity = 100; st.prob = 100; st.ratchet = 0; st.ratchetChance = 100; st.shift = 0;
    st.lock1Target = st.lock2Target = 0;
    steps[s] = st;
  }
  const double density = 0.55 + 0.9 * amount;
  for (int s = 0; s < len; s++) {
    FmdStep& st = steps[s];
    const float w = kWeights[track][s % 16];
    if (U() > std::min(1.0, w * density)) continue;
    st.on = 1;
    const bool down = (s % 4) == 0;
    st.velocity = (uint8_t)std::clamp((int)std::lround((down ? 112 : 84) + (U() - 0.5) * 50 * (0.4 + amount)), 30, 127);
    if (w < 0.5f && U() < 0.25 * amount) st.prob = (uint8_t)(50 + (int)(U() * 40));       // ghost hits come and go
    const bool rollable = track == 5 || track == 3 || track == 1 || track == 2;
    if (rollable && U() < 0.12 * amount) {
      st.ratchet = (uint8_t)(1 + (int)(U() * (track == 5 ? 3 : 2)));                     // x2..x4
      st.ratchetChance = (uint8_t)(40 + (int)(U() * 61));
    }
  }
  return steps;
}

} // namespace fmd
