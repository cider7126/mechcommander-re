#include "Vfx/canvas.h"
#include "Vfx/sprites.h"

using sprites::Canvas;
using sprites::off32;
using sprites::TPtr;
using sprites::u16at;
using sprites::u32at;

// MCX.EXE 2.99.7.2601 @ 0x006b5dd0 ?fastShapeDraw@@YAJPAU_pane@@PAXJJJPAEH@Z (fastShapeDraw)
int32_t fastShapeDraw(PANE* pane, void* shapeTable, int32_t shapeNumber, int32_t x, int32_t y, uint8_t* table,
                      int32_t) {
  // FIX (A): docs/fixes.md (fastShapeDraw).
  const TPtr t = sprites::tableAt(shapeTable);
  const TPtr shape = t + off32(u32at(t + off32(uint32_t(shapeNumber) * 4 + 8)));
  const uint32_t size = u32at(shape + 8);
  const int32_t rows = int32_t(size & 0xffff), width = int32_t(size >> 16);
  const WINDOW* w = pane->window;
  const int32_t stride = int32_t(uint32_t(w->x_max) + 1);
  const int32_t cx1 = pane->x1 < w->x_max ? pane->x1 : w->x_max;
  const int32_t cy1 = pane->y1 < w->y_max ? pane->y1 : w->y_max;
  const int32_t cx0 = pane->x0 < 0 ? 0 : pane->x0, cy0 = pane->y0 < 0 ? 0 : pane->y0;
  auto add = [](int32_t a, int32_t b) { return int32_t(uint32_t(a) + uint32_t(b)); };
  auto sub = [](int32_t a, int32_t b) { return int32_t(uint32_t(a) - uint32_t(b)); };
  const int32_t X = sub(add(cx0, x), int16_t(u16at(shape + 4)));
  const int32_t Y = sub(add(cy0, y), int16_t(u16at(shape + 6)));
  if (X >= cx1 || Y >= cy1 || X <= sub(cx0, width) || Y <= sub(cy0, rows)) return 0;
  int32_t skip = 0, end;
  if (X < cx0) {
    skip = sub(cx0, X);
    end = sub(width, skip) + 1;
  } else if (add(X, width) > cx1) {
    end = sub(width, sub(add(X, width), cx1)) + 1;
  } else {
    end = width + 1;
  }
  const int32_t top = cy0 > Y ? cy0 : Y;
  const int32_t firstRow = cy0 > Y ? sub(cy0, Y) : 0;
  const int32_t lastRow = add(rows, Y) > cy1 ? sub(cy1, Y) + 1 : rows;
  const bool alpha = u16at(shape + u16at(shape + 0xc)) == 1;
  const Canvas canvas(w);
  auto literal = [&](int64_t at, uint8_t src) {
    if (!table) {
      canvas.put(at, alpha ? canvas.blend(at, src) : src);
      return;
    }
    const uint8_t v = table[src];
    if (v != 0xff) canvas.put(at, alpha ? canvas.blend(at, v) : v);
  };
  auto run = [&](int64_t at, int32_t n, uint8_t color) {
    const uint8_t v = table ? table[color] : color;
    if (v == 0xff) return;
    for (int32_t k = 0; k < n; ++k) canvas.put(at + k, alpha ? canvas.blend(at + k, v) : v);
  };
  int64_t rowStart = off32(uint32_t(top) * uint32_t(stride));
  TPtr entry = shape + 0xc + 2 * int64_t(firstRow);
  uint32_t offset = u16at(entry);
  for (int32_t row = firstRow; row < lastRow; ++row, rowStart += stride) {
    TPtr p = shape + offset;
    if (p.past()) break;  // FIX (A): docs/fixes.md (fastShapeDraw).
    int32_t count = 0;
    int64_t pos;
    if (skip > 0) {
      for (;;) {
        if (p.past()) break;  // FIX (A): docs/fixes.md (fastShapeDraw).
        const uint8_t tok = *p;
        if (tok >= 0x80) {
          const int32_t n = tok - 0x80;
          ++p;
          count += n;
          if (count > skip) {
            const int32_t vis = count - skip;
            const TPtr src = p + (n - vis);
            p += n;
            if (table) {
              for (int32_t k = 0; k < (vis & 0xff); ++k) {
                const uint8_t v = table[src[k]];
                const int64_t at = rowStart + cx0 + 1 + k;
                canvas.put(at, alpha ? canvas.blend(at, v) : v);
              }
            } else {
              for (int32_t k = 0; k < vis; ++k) literal(rowStart + cx0 + k, src[k]);
            }
            count = vis;
            break;
          }
          p += n;
        } else {
          count += tok;
          ++p;
          if (count > skip) {
            count -= skip;
            run(rowStart + cx0, count, *p++);
            break;
          }
          ++p;
        }
      }
      pos = rowStart + cx0 + count;
    } else {
      pos = rowStart + X;
    }
    // FIX (A): docs/fixes.md (fastShapeDraw).
    do {
      if (p.past()) break;  // FIX (A): docs/fixes.md (fastShapeDraw).
      const uint8_t tok = *p++;
      int32_t n = tok >= 0x80 ? tok - 0x80 : tok;
      count += n;
      if (count > end) {
        n -= count - end;
        count = end;
      }
      if (n < 0) break;
      if (tok >= 0x80) {
        // FIX (A): docs/fixes.md (fastShapeDraw).
        for (int32_t k = 0; k < n; ++k) literal(pos + k, p[k]);
        p += tok - 0x80;
      } else {
        run(pos, n, *p++);
      }
      pos += n;
    } while (count < end);
    offset = u16at(entry);
    entry += 2;
  }
  return 0;
}
