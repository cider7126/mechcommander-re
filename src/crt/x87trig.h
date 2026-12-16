#pragma once
// fsin, fcos (FIX (A)): docs/fixes.md (crtSin).
#include <cmath>
#include <cstdint>

namespace crt_x87trig {
constexpr double kHalfPiHi = 0x1.921fb54442d18p+0;  // 0xC90FDAA22168C234C * 2^-67
constexpr double kHalfPiLo = 0x1.1a6p-54;
constexpr double kTwoOverPi = 0x1.45f306dc9c883p-1;

inline void twoSum(double a, double b, double& s, double& t) {
  s = a + b;
  const double bb = s - a;
  t = (a - (s - bb)) + (b - bb);
}

// x - n * (pi66 / 2) as rh + rl, and n's quadrant.
inline int reduce(double x, double& rh, double& rl) {
  const double n = std::nearbyint(x * kTwoOverPi);
  const double p = n * kHalfPiHi;
  const double e = std::fma(n, kHalfPiHi, -p);
  double s, t;
  twoSum(x, -p, s, t);
  twoSum(s, (t - e) - n * kHalfPiLo, rh, rl);
  return int(int64_t(std::fmod(n, 4.0)) & 3);
}
}  // namespace crt_x87trig

inline double crtSin(double x) {
  using namespace crt_x87trig;
  if (!std::isfinite(x)) return std::sin(x);
  if (x == 0.0 || std::fabs(x) >= 0x1p63) return x;
  double rh, rl;
  const int q = reduce(x, rh, rl);
  const double s = std::sin(rh) + rl * std::cos(rh), c = std::cos(rh) - rl * std::sin(rh);
  return q == 0 ? s : q == 1 ? c : q == 2 ? -s : -c;
}

inline double crtCos(double x) {
  using namespace crt_x87trig;
  if (!std::isfinite(x)) return std::cos(x);
  if (std::fabs(x) >= 0x1p63) return x;
  double rh, rl;
  const int q = reduce(x, rh, rl);
  const double s = std::sin(rh) + rl * std::cos(rh), c = std::cos(rh) - rl * std::sin(rh);
  return q == 0 ? c : q == 1 ? -s : q == 2 ? -c : s;
}
