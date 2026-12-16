// crtSin and crtCos (src/crt/x87trig.h) against the x87's fsin and fcos, measured on a real x87 under the game's
// control word (tests/x87trig_table.inc, from tools/x87trig/x87table.c; docs/fixes.md, crtSin).
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "check.h"
#include "crt/x87trig.h"

namespace {
struct Row {
  uint64_t x;
  uint32_t sinF, cosF;
  uint64_t sinD, cosD;
};
const Row kRows[] = {
#include "x87trig_table.inc"
};
double toDouble(uint64_t u) { double d; std::memcpy(&d, &u, 8); return d; }
uint32_t floatBits(double d) { const float f = float(d); uint32_t u; std::memcpy(&u, &f, 4); return u; }
uint64_t doubleBits(double d) { uint64_t u; std::memcpy(&u, &d, 8); return u; }
}  // namespace

TEST(x87trig_matches_the_x87_as_floats) {
  int32_t bad = 0, sameDouble = 0;
  for (const Row& r : kRows) {
    const double x = toDouble(r.x), s = crtSin(x), c = crtCos(x);
    if (floatBits(s) != r.sinF || floatBits(c) != r.cosF) {
      if (++bad <= 5)
        std::printf("  %.17g: sin %08x (x87 %08x), cos %08x (x87 %08x)\n", x, floatBits(s), r.sinF, floatBits(c), r.cosF);
    }
    sameDouble += (doubleBits(s) == r.sinD) + (doubleBits(c) == r.cosD);
  }
  std::printf("  %zu angles: %d differ as floats; %d of %zu results equal as doubles\n", sizeof kRows / sizeof *kRows, bad,
              sameDouble, 2 * sizeof kRows / sizeof *kRows);
  EXPECT(bad == 0);
  EXPECT(doubleBits(crtSin(3.141592653589793)) == 0x3ca1a60000000000ull);  // 1.2246063538223773e-16, the x87's sin(pi)
}
