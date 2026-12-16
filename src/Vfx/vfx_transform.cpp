#include "Lib/Routines.h"
#include "Vfx/canvas.h"
#include "Vfx/sprites.h"

using sprites::Canvas;
using sprites::off32;
using sprites::TPtr;
using sprites::u32at;

namespace {

TPtr skipRow(TPtr p) {
  for (;;) {
    const uint8_t t = *p;
    if (t == 0) return p + 1;
    p += ((t & 1) && (t >> 1)) ? 1 + (t >> 1) : 2;
  }
}

void fill(bool recolor, PANE* pane, void* shapeTable, int32_t shapeNumber, int32_t x, int32_t y) {
  // FIX (A): docs/fixes.md (fill).
  TPtr p = sprites::shapeData(shapeTable, shapeNumber) + 0x18;
  const WINDOW* w = pane->window;
  const uint32_t cx0 = uint32_t(pane->x0 & ~(pane->x0 >> 31));
  const uint32_t cy0 = uint32_t(pane->y0 & ~(pane->y0 >> 31));
  const uint32_t width = uint32_t(w->x_max) + 1, height = uint32_t(w->y_max) + 1;
  const uint32_t cx1 = pane->x1 >= int32_t(width) ? width : uint32_t(pane->x1);
  const uint32_t cy1 = pane->y1 >= int32_t(height) ? height : uint32_t(pane->y1);
  const uint32_t xmin = u32at(p - 0x10), ymin = u32at(p - 0xc), xmax = u32at(p - 8), ymax = u32at(p - 4);
  uint32_t top = ymin + uint32_t(y);
  uint32_t rows = ymax - ymin + 1;
  if (int32_t(top) < int32_t(cy0)) {
    uint32_t k = cy0 - top;
    if (rows <= k) return;
    rows -= k;
    for (; k && !p.past(); --k) p = skipRow(p);
    top = cy0;
  }
  const uint32_t last = top + rows - 1;
  if (last > cy1) {
    const uint32_t d = last - cy1;
    if (rows <= d) return;
    rows -= d;
  }
  const uint32_t span = xmax - xmin;
  const uint32_t left = xmin + uint32_t(x);
  bool clipped;
  if (int32_t(left) < int32_t(cx0)) {
    if (span <= cx0 - left) return;
    clipped = true;
  } else {
    const uint32_t right = span + left - 1;
    clipped = recolor ? right >= cx1 : right > cx1;
    if (clipped && left <= right - cx1) return;
  }
  if (rows == 0) return;  // FIX (A): docs/fixes.md (fill).
  const Canvas canvas(w);
  auto of = [&](uint8_t c) { return recolor ? lookaside[c] : c; };
  int64_t rowStart = off32(top * width + left);
  if (!clipped) {
    for (; rows; --rows, rowStart += width) {
      if (p.past()) return;
      int64_t pos = rowStart;
      for (;;) {
        const uint8_t t = *p++;
        if (t == 0) break;
        uint32_t n = t >> 1;
        if (t == 1) {
          n = uint8_t(*p++ - 1) + 1u;
          for (; n; --n) canvas.put(pos++, 0);
        } else if (t & 1) {
          for (; n; --n) canvas.put(pos++, of(*p++));
        } else {
          const uint8_t c = of(*p++);
          for (; n; --n) canvas.put(pos++, c);
        }
      }
    }
    return;
  }
  const int64_t stop = recolor ? 0 : 1;
  int64_t lo = off32(top * width + cx0), hi = off32(top * width + cx1);
  int64_t pos = rowStart;
  for (;;) {
    const uint8_t t = *p++;
    uint32_t n = t >> 1;
    if (t == 0) {
      lo += width;
      hi += width;
      rowStart += width;
      pos = rowStart;
      if (--rows == 0 || p.past()) return;
    } else if (t == 1) {
      n = uint8_t(*p++ - 1) + 1u;
      for (; n; --n, ++pos) {
        if (pos < lo) continue;
        if (pos >= hi + stop) break;
        canvas.put(pos, 0);
      }
    } else if (t & 1) {
      for (; n; --n, ++pos, ++p) {
        if (pos < lo) continue;
        if (pos >= hi + stop) {
          p += n;
          break;
        }
        canvas.put(pos, of(*p));
      }
    } else {
      uint8_t c = *p++;
      for (; n; --n, ++pos) {
        if (pos < lo) continue;
        if (pos >= hi + stop) break;
        c = of(c);
        canvas.put(pos, c);
      }
    }
  }
}

// AG_shape_transform's box 0x00802428
struct Box {
  int32_t xmin, ymin, xmax, width, height;
};

void transform(bool recolor, PANE* pane, void* shapeTable, int32_t shapeNumber, int32_t x, int32_t y,
               uint8_t* tempBuffer, int32_t flip, int32_t fullSize) {
  const TPtr d = sprites::shapeData(shapeTable, shapeNumber);
  Box b;
  b.xmin = int32_t(u32at(d + 8));
  b.ymin = int32_t(u32at(d + 0xc));
  b.xmax = int32_t(u32at(d + 0x10));
  b.width = int32_t(uint32_t(b.xmax) - uint32_t(b.xmin) + 1);
  b.height = int32_t(u32at(d + 0x14) - uint32_t(b.ymin) + 1);
  // shape buffer 0x00802450, its window 0x00802470
  WINDOW tempWindow{tempBuffer, b.width - 1, b.height - 1, nullptr, nullptr};
  PANE tempPane{&tempWindow, 0, 0, b.width - 1, b.height - 1};
  const uint32_t area = uint32_t(b.height) * uint32_t(b.width);
  if (area >= 0x1fa40) return;
  // FIX (A): docs/fixes.md (transform).
  if (int64_t(b.width) * int64_t(b.height) != int64_t(area)) return;
  memclear(tempBuffer, int32_t(area));
  fill(recolor, &tempPane, shapeTable, shapeNumber, -b.xmin, -b.ymin);
  auto add = [](int32_t a, int32_t c) { return int32_t(uint32_t(a) + uint32_t(c)); };
  if (fullSize) {
    if (flip)
      CopySprite(pane, tempBuffer, add(x, -b.xmax), add(y, b.ymin), b.width, b.height, flip, fullSize);
    else
      CopySprite(pane, tempBuffer, add(x, b.xmin), add(y, b.ymin), b.width, b.height, 0, fullSize);
  } else {
    if (flip)
      CopySprite(pane, tempBuffer, add(x, -(b.xmax >> 1)), add(y, b.ymin >> 1), b.width, b.height, flip, 0);
    else
      CopySprite(pane, tempBuffer, add(x, b.xmin >> 1), add(y, b.ymin >> 1), b.width, b.height, 0, 0);
  }
}

}

// MCX.EXE 2.99.7.2601 @ 0x006b7220 ?AG_shape_transform@@YAXPAU_pane@@PAXJJJ1JJ@Z (AG_shape_transform)
void AG_shape_transform(PANE* pane, void* shapeTable, int32_t shapeNumber, int32_t x, int32_t y, void* tempBuffer,
                        int32_t flip, int32_t fullSize) {
  transform(false, pane, shapeTable, shapeNumber, x, y, static_cast<uint8_t*>(tempBuffer), flip, fullSize);
}

// MCX.EXE 2.99.7.2601 @ 0x006b73f0 ?AG_shape_translate_transform@@YAXPAU_pane@@PAXJJJ1JJ@Z
void AG_shape_translate_transform(PANE* pane, void* shapeTable, int32_t shapeNumber, int32_t x, int32_t y,
                                  void* tempBuffer, int32_t flip, int32_t fullSize) {
  transform(true, pane, shapeTable, shapeNumber, x, y, static_cast<uint8_t*>(tempBuffer), flip, fullSize);
}

// MCX.EXE 2.99.7.2601 @ 0x006b7930 ?AG_shape_fill@@YAXPAU_pane@@PAXJJJ@Z (AG_shape_fill)
void AG_shape_fill(PANE* pane, void* shapeTable, int32_t shapeNumber, int32_t x, int32_t y) {
  fill(false, pane, shapeTable, shapeNumber, x, y);
}

// MCX.EXE 2.99.7.2601 @ 0x006b7be0 ?AG_shape_translate_fill@@YAXPAU_pane@@PAXJJJ@Z (AG_shape_translate_fill)
void AG_shape_translate_fill(PANE* pane, void* shapeTable, int32_t shapeNumber, int32_t x, int32_t y) {
  fill(true, pane, shapeTable, shapeNumber, x, y);
}

// MCX.EXE 2.99.7.2601 @ 0x006b75c0 ?CopySprite@@YAXPAU_pane@@PAXHHHHHH@Z (CopySprite)
void CopySprite(PANE* pane, void* source, int32_t x, int32_t y, int32_t width, int32_t height, int32_t flip,
                int32_t fullSize) {
  const WINDOW* w = pane->window;
  const int32_t stride = int32_t(uint32_t(w->x_max) + 1);
  const int32_t cx0 = pane->x0 < 0 ? 0 : pane->x0;
  const int32_t cy0 = pane->y0 < 0 ? 0 : pane->y0;
  const int32_t cx1 = pane->x1 < stride ? pane->x1 : w->x_max;
  const int32_t cy1 = pane->y1 < int32_t(uint32_t(w->y_max) + 1) ? pane->y1 : w->y_max;
  auto add = [](int32_t a, int32_t b) { return int32_t(uint32_t(a) + uint32_t(b)); };
  auto sub = [](int32_t a, int32_t b) { return int32_t(uint32_t(a) - uint32_t(b)); };
  const int32_t sourceWidth = width;
  int64_t from = 0;
  x = add(x, cx0);
  y = add(y, cy0);
  if (x < cx0) {
    const int32_t cut = sub(x, cx0);
    if (fullSize) {
      width = add(width, cut);
      from = flip ? off32(uint32_t(cut)) : off32(uint32_t(-cut));
    } else {
      width = add(width, int32_t(uint32_t(cut) * 2));
      from = flip ? off32(uint32_t(cut) * 2) : off32(uint32_t(-cut) * 2);
    }
    x = cx0;
  }
  if (y < cy0) {
    const int32_t cut = sub(y, cy0);
    if (fullSize) {
      height = add(height, cut);
      from += off32(uint32_t(-cut) * uint32_t(width));
    } else {
      height = add(height, int32_t(uint32_t(cut) * 2));
      from += off32(uint32_t(-cut) * uint32_t(width) * 2);
    }
    y = cy0;
  }
  if (fullSize) {
    if (add(x, width) > add(cx1, 1)) width = add(sub(cx1, x), 1);
    if (add(y, height) > add(cy1, 1)) height = add(sub(cy1, y), 1);
  } else {
    if (add(width >> 1, x) > add(cx1, 1)) width = int32_t(uint32_t(sub(cx1, x)) * 2 + 2);
    if (add(height >> 1, y) > add(cy1, 1)) height = int32_t(uint32_t(sub(cy1, y)) * 2 + 2);
  }
  if (x >= cx1 || y >= cy1 || x <= sub(cx0, width) || y <= sub(cy0, height) || width <= 0 || height <= 0) return;
  const auto* src = static_cast<const uint8_t*>(source);
  const Canvas canvas(w);
  int64_t to = off32(uint32_t(stride) * uint32_t(y) + uint32_t(x));
  auto blend = [&](int64_t at, int64_t s) {
    canvas.put(at, canvas.blend(at, src[s]));
  };
  if (fullSize) {
    int64_t s = flip ? from + sourceWidth - 1 : from;
    for (int32_t row = height; row; --row) {
      for (int32_t k = 0; k < width; ++k) blend(to + k, flip ? s - k : s + k);
      to += stride;
      s += sourceWidth;
    }
    return;
  }
  const int32_t rows = int32_t(uint32_t(height) >> 1), cols = int32_t(uint32_t(width) >> 1);
  if (rows == 0 || cols == 0) return;
  int64_t s = flip ? from + 2 * int64_t(sourceWidth) - 1 : from;
  for (int32_t row = rows; row; --row) {
    for (int32_t k = 0; k < cols; ++k) blend(to + k, flip ? s - 2 * k : s + 2 * k);
    to += stride;
    s += 2 * int64_t(sourceWidth);
  }
}
