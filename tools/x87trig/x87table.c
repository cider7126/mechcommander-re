// The x87's fsin and fcos under the game's control word (0x27f), for tests/x87trig_table.inc: angles near multiples
// of pi (a float angle times degrees-to-radians, pi, a half, ...), random angles of each binade, and edges. Runs only
// on an x86-64 machine with an x87 (gcc or clang):
//     cc -O2 -o x87table tools/x87trig/x87table.c -lm && ./x87table > tests/x87trig_table.inc
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint64_t s = 0x2545f4914f6cdd1dull;
static uint64_t rng(void) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
static uint64_t dbits(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }
static uint32_t fbits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

static void row(double x) {
  float sf, cf;
  double sd, cd;
  __asm__ volatile("fldl %1\n\tfsin\n\tfstps %0" : "=m"(sf) : "m"(x));
  __asm__ volatile("fldl %1\n\tfcos\n\tfstps %0" : "=m"(cf) : "m"(x));
  __asm__ volatile("fldl %1\n\tfsin\n\tfstpl %0" : "=m"(sd) : "m"(x));
  __asm__ volatile("fldl %1\n\tfcos\n\tfstpl %0" : "=m"(cd) : "m"(x));
  printf("{0x%016llxull, 0x%08xu, 0x%08xu, 0x%016llxull, 0x%016llxull},\n", (unsigned long long)dbits(x), fbits(sf),
         fbits(cf), (unsigned long long)dbits(sd), (unsigned long long)dbits(cd));
}

int main(void) {
  uint16_t cw = 0x27f;
  __asm__ volatile("fldcw %0" ::"m"(cw));
  printf("// x, then the x87's sin and cos stored as floats and as doubles (tools/x87trig/x87table.c)\n");
  const double edges[] = {0.0, -0.0, 3.141592653589793, -3.141592653589793, 1.5707963267948966, 6.283185307179586,
                          180.0 * 0.017453292519943295, 90.0 * (double)0.0174532924f, 0.7853981633955001, 1.047197551194,
                          1e6, -1e6, 123456789.0, 0x1p62, 0x1p63, -0x1p63, 1e300};
  for (size_t i = 0; i < sizeof edges / sizeof *edges; ++i) row(edges[i]);
  const double factors[] = {0.017453292519943295, (double)0.0174532924f, 3.141592653589793, (double)3.14159274f,
                            1.5707963267948966, 0.5, 2.0, 1.0 / 3.0};
  for (int k = 0; k < 3000; ++k) {
    const float a = (float)(ldexp((double)(int64_t)(rng() % 4096) - 2048.0, (int)(rng() % 8)) +
                            ((rng() & 3) == 0 ? (double)(int)(rng() % 1000) / 1000.0 : 0.0));
    row((double)a * factors[rng() % 8]);
  }
  for (int k = 0; k < 1000; ++k) {
    const double m = 1.0 + (double)(rng() >> 11) * 0x1p-53;
    row(ldexp(m, (int)(rng() % 39) - 8) * ((rng() & 1) ? -1 : 1));
  }
  return 0;
}
