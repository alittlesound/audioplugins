// FMDrum81 - export a pattern as a Standard MIDI File
// SPDX-License-Identifier: GPL-3.0-only
#include "MidiExport.h"
#include "generated/Layout.h"
#include <algorithm>
#include <tuple>
#include <cmath>

namespace fmd {

static const int kPpq = 96, kTicksPerStep = 24;

static void VarLen(std::vector<uint8_t>& o, uint32_t v)
{
  uint8_t b[5]; int n = 0;
  b[n++] = v & 0x7F;
  while (v >>= 7) b[n++] = (uint8_t)(0x80 | (v & 0x7F));
  while (n) o.push_back(b[--n]);
}

// same order as the sequencer's direction modes (forward, reverse, ping-pong; random is written forward)
static int MapStep(int dir, int i, int len)
{
  switch (dir) {
  case 1: return len - 1 - (i % len);
  case 2: { if (len < 2) return 0; const int p = 2 * len - 2, c = i % p; return c < len ? c : p - c; }
  default: return i % len;
  }
}

std::vector<uint8_t> PatternToMidi(const FmdApi& api, int pattern, double tempo)
{
  int master = 1;
  for (int t = 0; t < FMD_NUM_TRACKS; t++) master = std::max(master, api.trackLength(pattern, t));
  static const int kDefaultNotes[7] = { 36, 45, 48, 38, 49, 42, 46 };
  std::vector<std::tuple<int, int, int>> ev; // tick, status-ish(1 on / 0 off), note | vel << 8
  for (int t = 0; t < FMD_NUM_TRACKS; t++) {
    if (api.seqIsMuted(t)) continue;
    int note = api.getParam(kMidiNote[t]);
    if (note <= 0) note = kDefaultNotes[t];
    const int len = api.trackLength(pattern, t), dir = api.trackDirection(pattern, t);
    for (int i = 0; i < master; i++) {
      FmdStep st; api.stepGet(pattern, t, MapStep(dir, i, len), &st);
      if (!st.on || st.velocity == 0) continue;
      static const int kHits[6] = { 1, 2, 3, 4, 6, 8 };
      const int hits = kHits[std::min<int>(st.ratchet, 5)];
      const int spacing = kTicksPerStep / hits;
      for (int h = 0; h < hits; h++) {
        const int on = std::max(0, i * kTicksPerStep + st.shift * 3 + h * spacing);
        const int off = on + std::max(2, std::min(spacing, kTicksPerStep / 2) - 1);
        ev.emplace_back(on, 1, note | (st.velocity << 8));
        ev.emplace_back(off, 0, note);
      }
    }
  }
  std::sort(ev.begin(), ev.end(), [](auto& a, auto& b) { return std::get<0>(a) != std::get<0>(b) ? std::get<0>(a) < std::get<0>(b) : std::get<1>(a) < std::get<1>(b); });
  std::vector<uint8_t> trk;
  // tempo and time signature
  const uint32_t usPerQ = (uint32_t)std::lround(60000000.0 / (tempo > 0 ? tempo : 120));
  trk.insert(trk.end(), { 0x00, 0xFF, 0x51, 0x03, (uint8_t)(usPerQ >> 16), (uint8_t)(usPerQ >> 8), (uint8_t)usPerQ });
  trk.insert(trk.end(), { 0x00, 0xFF, 0x58, 0x04, 4, 2, 24, 8 });
  const char* name = "FMDrum81";
  trk.insert(trk.end(), { 0x00, 0xFF, 0x03, 8 }); trk.insert(trk.end(), name, name + 8);
  int last = 0;
  for (auto& e : ev) {
    VarLen(trk, (uint32_t)(std::get<0>(e) - last)); last = std::get<0>(e);
    const int n = std::get<2>(e) & 0x7F, v = std::get<2>(e) >> 8;
    if (std::get<1>(e)) trk.insert(trk.end(), { 0x90, (uint8_t)n, (uint8_t)std::max(1, v) });
    else trk.insert(trk.end(), { 0x80, (uint8_t)n, 0 });
  }
  VarLen(trk, (uint32_t)std::max(0, master * kTicksPerStep - last));
  trk.insert(trk.end(), { 0xFF, 0x2F, 0x00 });
  std::vector<uint8_t> f = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, (uint8_t)(kPpq >> 8), (uint8_t)kPpq, 'M', 'T', 'r', 'k' };
  const uint32_t n = (uint32_t)trk.size();
  f.insert(f.end(), { (uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n });
  f.insert(f.end(), trk.begin(), trk.end());
  return f;
}

} // namespace fmd
