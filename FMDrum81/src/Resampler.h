// FMDrum81 - windowed-sinc fractional resampler (engine rate -> host rate)
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cmath>
#include <vector>
#include <cstring>

namespace fmd {

// Reads band-limited values at arbitrary fractional positions of a stream that is written in order.
// Positions are absolute sample indices of the input stream.
class SincReader {
public:
  static constexpr int kHalf = 24;          // taps on each side
  static constexpr int kPhases = 512;
  static constexpr int kRing = 2048;        // power of two, > latency + block + 2*kHalf

  void Setup(double cutoff /* fraction of input Nyquist, <= 1 */) {
    mTable.assign((kPhases + 1) * 2 * kHalf, 0.f);
    const double beta = 8.6;
    auto bessel0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
    const double i0b = bessel0(beta);
    for (int p = 0; p <= kPhases; p++) {
      const double frac = (double)p / kPhases;
      double sum = 0;
      for (int k = 0; k < 2 * kHalf; k++) {
        const double x = (k - (kHalf - 1)) - frac; // offset from the read position
        const double sinc = x == 0 ? cutoff : std::sin(M_PI * cutoff * x) / (M_PI * x);
        const double w = x / kHalf;
        const double win = std::fabs(w) >= 1 ? 0 : bessel0(beta * std::sqrt(1 - w * w)) / i0b;
        mTable[p * 2 * kHalf + k] = (float)(sinc * win);
        sum += sinc * win;
      }
      for (int k = 0; k < 2 * kHalf; k++) mTable[p * 2 * kHalf + k] /= (float)sum; // unity gain at DC
    }
  }
  void Clear() { std::memset(mRing, 0, sizeof mRing); mWritten = 0; }
  long long Written() const { return mWritten; }
  // append one frame of nCh channels
  void Write(const float* frame, int nCh) {
    const int i = (int)(mWritten & (kRing - 1));
    for (int c = 0; c < nCh; c++) mRing[c][i] = frame[c];
    mWritten++;
  }
  // value of channel c at absolute position pos (needs pos + kHalf < Written())
  float Read(int c, double pos) const {
    const double fl = std::floor(pos);
    const long long base = (long long)fl - (kHalf - 1);
    const double ph = (pos - fl) * kPhases;
    const int pi = (int)ph; const float pf = (float)(ph - pi);
    const float* t0 = &mTable[pi * 2 * kHalf];
    const float* t1 = t0 + 2 * kHalf;
    float acc = 0;
    for (int k = 0; k < 2 * kHalf; k++) {
      const long long idx = base + k;
      if (idx < 0) continue;
      const float s = mRing[c][idx & (kRing - 1)];
      acc += s * (t0[k] + pf * (t1[k] - t0[k]));
    }
    return acc;
  }
private:
  std::vector<float> mTable;
  float mRing[16][kRing] = {};
  long long mWritten = 0;
};

} // namespace fmd
