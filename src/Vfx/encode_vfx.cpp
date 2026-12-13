#include "Vfx/sprites.h"
#include "Vfx/vfx.h"

namespace {

// globals 0x008022e8
struct Encoder {
  uint8_t* out;  // 0x00802310
  int64_t size;  // 0x00802324
  const uint8_t* rowStart;  // 0x008022fc
  const uint8_t* start;  // 0x0080233c
  int32_t pendingSkip;  // 0x00802328
  int32_t base;  // 0x00802318
  int32_t minX, maxX;  // 0x0080234c, 0x00802338
  bool keepPlace;

  void put(uint8_t v) {
    if (out) out[size] = v;
    ++size;
  }

  void skips() {
    while (pendingSkip) {
      const int32_t c = pendingSkip < 0xff ? pendingSkip : 0xff;
      pendingSkip -= c;
      put(1);
      put(uint8_t(c));
      start += c;
    }
  }

  // MCX.EXE 2.99.7.2601 @ 0x006b5bdb (VFX_shape_scan's writer): what ended at `cur`, less `adjust` pixels

  // already read past it. vfx.lib's (MCX.EXE 2.99.7.2601 @ 0x0076f5ef _FlushPacket) is the same, with its globals
  // vfx.lib _FlushPacket globals 0x007a810d
  void emit(int32_t kind, const uint8_t* cur, int32_t adjust) {
    switch (kind) {
      case 0:
        pendingSkip = 0;
        start = cur;
        return;
      case 1:
      case 2: {
        skips();
        int32_t n = int32_t(cur - start) - adjust;
        int32_t x = base + int32_t(start - rowStart);
        if (x < minX) minX = x;
        x += n - 1;
        if (x > maxX) {
          maxX = x;
          if (n == 0) return;
        }
        do {
          const int32_t c = n < 0x7f ? n : 0x7f;
          if (kind == 2) {
            put(uint8_t(c * 2));
            put(*start);
          } else if (out && c < 0) {
            // FIX (A): docs/fixes.md (VFX_shape_scan).
            put(uint8_t(c * 2 + 1));
          } else {
            put(uint8_t(c * 2 + 1));
            for (int32_t k = 0; k < c; ++k) put(start[k]);
            if (c < 0) size += c;
          }
          start += c;
          n -= c;
        } while (n != 0);
        return;
      }
      case 3:
        pendingSkip = int32_t(cur - start) - adjust;
        return;
      case 4:
        put(0);
        return;
      default:
        return;
    }
  }

  // MCX.EXE 2.99.7.2601 @ 0x006b5973 (VFX_shape_scan's row encoder)
  // MCX.EXE 2.99.7.2601 @ 0x0076f466 _ScanLine (vfx.lib's row encoder, the same routine: VFX_shape_scan_lib)
  void row(const uint8_t* p, uint32_t length, uint8_t background) {
    const uint8_t* s = p;
    auto write = [&](int32_t kind, int32_t adjust) {
      emit(kind, s, adjust);
      if (!keepPlace) s = start;
    };
    uint32_t n = length;
    uint8_t prev = 0, b;
    bool same;
    int32_t state = 5;
    write(0, 0);
    if (n == 0) goto finish;
    prev = *s++;
    --n;
    if (prev == background) goto bg;
  lit:
    state = 1;
    if (n == 0) goto finish;
    b = *s++;
    --n;
    same = b == prev;
    prev = b;
    if (same) goto run;
    if (b == background) {
      write(1, 1);
      goto bg;
    }
  literal:
    if (n == 0) goto finish;
    b = *s++;
    --n;
    same = b == prev;
    prev = b;
    if (b == background) {
      write(1, 1);
      goto bg;
    }
    if (!same) goto literal;
    if (n == 0) goto finish;
    b = *s++;
    --n;
    same = b == prev;
    prev = b;
    if (b == background) {
      write(1, 1);
      goto bg;
    }
    if (!same) goto literal;
    write(1, 3);
  run:
    state = 2;
    if (n == 0) goto finish;
    b = *s++;
    --n;
    if (b == prev) goto run;
    prev = b;
    write(2, 1);
    if (prev != background) goto lit;
  bg:
    state = 3;
    if (n == 0) goto finish;
    b = *s++;
    --n;
    if (b == prev) goto bg;
    prev = b;
    write(3, 1);
    goto lit;
  finish:
    write(state, 0);
    write(4, 0);
  }
};

}

namespace {

int32_t scan(PANE* pane, uint8_t background, int32_t x, int32_t y, void* out, bool keepPlace) {
  const WINDOW* w = pane->window;
  const int32_t width = int32_t(uint32_t(w->x_max) + 1), height = int32_t(uint32_t(w->y_max) + 1);
  if (width <= 0 || height <= 0) return -1;
  const int32_t cx0 = pane->x0 > 0 ? pane->x0 : 0, cy0 = pane->y0 > 0 ? pane->y0 : 0;
  const int32_t cx1 = pane->x1 < width - 1 ? pane->x1 : width - 1;
  const int32_t cy1 = pane->y1 < height - 1 ? pane->y1 : height - 1;
  if (cx1 < cx0 || cy1 < cy0) return -2;
  auto* o = static_cast<uint8_t*>(out);
  auto put32 = [&](int at, uint32_t v) {
    for (int k = 0; k < 4; ++k) o[at + k] = uint8_t(v >> (8 * k));
  };
  if (o) {
    put32(0, uint32_t(pane->x1 - pane->x0) << 16 | uint16_t(pane->y1 - pane->y0));
    put32(4, uint32_t(x) << 16 | uint16_t(y));
    put32(8, 0);
    put32(0xc, 0);
    put32(0x10, 0xffffffff);
    put32(0x14, 0xffffffff);
  }
  x = int32_t(uint32_t(x) + uint32_t(pane->x0));
  y = int32_t(uint32_t(y) + uint32_t(pane->y0));
  const uint8_t* buffer = w->buffer;
  const int32_t span = cx1 + 1 - cx0;
  int32_t minX = 0x7fffffff, minY = 0x7fffffff, maxX = -0x7fffffff, maxY = -0x7fffffff;
  for (int32_t row = cy0; row <= cy1; ++row) {
    const uint8_t* p = buffer + int64_t(row) * width + cx0;
    int32_t first = 0;
    while (first < span && p[first] == background) ++first;
    if (first == span) continue;
    if (minY >= row) minY = row;
    if (maxY <= row) maxY = row;
    if (cx0 + first < minX) minX = cx0 + first;
    int32_t last = span - 1;
    while (p[last] == background) --last;
    if (cx0 + last > maxX) maxX = cx0 + last;
  }
  if (o) {
    put32(8, uint32_t(minX) - uint32_t(x));
    put32(0xc, uint32_t(minY) - uint32_t(y));
    put32(0x10, uint32_t(maxX) - uint32_t(x));
    put32(0x14, uint32_t(maxY) - uint32_t(y));
  }
  Encoder e{o, 0x18, nullptr, nullptr, 0, cx0, minX, maxX, keepPlace};
  const uint32_t length = uint32_t(maxX) + 1 - uint32_t(minX);
  for (int32_t row = minY; row <= maxY; ++row) {
    e.rowStart = buffer + int64_t(row) * width + minX;
    e.row(e.rowStart, length, background);
  }
  return int32_t(e.size);
}

}

// MCX.EXE 2.99.7.2601 @ 0x006b5670 ?VFX_shape_scan@@YAHPAU_pane@@EHHPAX@Z (VFX_shape_scan)
int32_t VFX_shape_scan(PANE* pane, uint8_t background, int32_t x, int32_t y, void* out) {
  return scan(pane, background, x, y, out, false);
}

// MCX.EXE 2.99.7.2601 @ 0x0076f151 _VFX_shape_scan (VFX_shape_scan, vfx.lib's)
int32_t VFX_shape_scan_lib(PANE* pane, uint8_t background, int32_t x, int32_t y, void* out) {
  return scan(pane, background, x, y, out, true);
}
