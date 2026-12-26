#pragma once
// Aquanode Modular - Reflex
#include <cmath>
#include <cstdint>

namespace rfx { namespace wtab {

struct Tables {
  float cmb2[1024], cmb3[1024], cmb4[1024];
  float fmsq2[21][256], fm2[21][256], am2[21][256], digi2[21][256], syns2[21][256];

  static void removeMean(float* t, int n) {
    double m = 0.0; for (int i = 0; i < n; ++i) m += t[i];
    m /= n; for (int i = 0; i < n; ++i) t[i] = (float)(t[i] - m);
  }

  static void comb(float* t, int n) {
    for (int i = 0; i < 1024; ++i) {
      const double u = i / 1024.0, x = u * n, f = x - std::floor(x);
      const int k = (int)x;
      t[i] = f < 0.12 ? (float)(1.0 + 0.25 * k) : 0.f;
    }
    removeMean(t, 1024);
  }
  Tables() {
    const double twoPi = 6.283185307179586;
    comb(cmb2, 2); comb(cmb3, 3); comb(cmb4, 4);
    for (int r = 0; r < 21; ++r) {
      const double p = r / 20.0;
      uint32_t seed = 0x2545f491u + (uint32_t)r * 977u;
      const int steps = 2 + (int)std::lround(p * 14.0);
      const int segs = 4 + (int)std::lround(p * 28.0);
      float levels[32];
      for (int s = 0; s < 32; ++s) { seed = seed * 1664525u + 1013904223u; levels[s] = (float)((seed >> 8) / 8388608.0 - 1.0) * 0.5f; }
      for (int i = 0; i < 256; ++i) {
        const double u = i / 256.0;

        const double w = u + p * 0.18 * std::sin(twoPi * 2.0 * u);
        fmsq2[r][i] = (w - std::floor(w)) < 0.5 ? 0.6f : -0.6f;

        fm2[r][i] = (float)(0.7 * std::sin(twoPi * u + 6.0 * p * std::sin(twoPi * u)));

        am2[r][i] = (float)(1.1 * std::sin(twoPi * (1.0 + 7.0 * p) * u) * (0.5 - 0.5 * std::cos(twoPi * u)));

        const double sw = 2.0 * u - 1.0;
        digi2[r][i] = (float)(std::floor((sw * 0.5 + 0.5) * steps) / (steps - 1) * 2.0 - 1.0) * 1.2f;

        syns2[r][i] = levels[(int)(u * segs) % 32];
      }
      removeMean(fmsq2[r], 256); removeMean(fm2[r], 256); removeMean(am2[r], 256);
      removeMean(digi2[r], 256); removeMean(syns2[r], 256);
    }
  }
};

inline const Tables& tables() { static const Tables t; return t; }

} }
