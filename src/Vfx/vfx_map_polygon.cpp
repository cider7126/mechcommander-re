#include <utility>

#include "Vfx/canvas.h"
#include "Vfx/sprites.h"

using sprites::Canvas;
using sprites::off32;

// MCX.EXE 2.99.7.2601 @ 0x006b6ed0 ?AG_pixel_write@@YAXPAU_pane@@JJK@Z (AG_pixel_write)
// FIX (A): docs/fixes.md (AG_pixel_write).
void AG_pixel_write(PANE* pane, int32_t x, int32_t y, uint32_t color) {
  const int32_t px = int32_t(uint32_t(x) + uint32_t(pane->x0)), py = int32_t(uint32_t(y) + uint32_t(pane->y0));
  if (px <= pane->x0 || px >= pane->x1 || py <= pane->y0 || py >= pane->y1) return;
  const WINDOW* w = pane->window;
  Canvas(w).put(off32((uint32_t(w->x_max) + 1) * uint32_t(py) + uint32_t(px)), uint8_t(color));
}

namespace {
struct PaneClip {
  int32_t stride, x0, y0, x1, y1;
  explicit PaneClip(const PANE* pane) {
    const WINDOW* w = pane->window;
    stride = int32_t(uint32_t(w->x_max) + 1);
    x0 = pane->x0 < 0 ? 0 : pane->x0;
    y0 = pane->y0 < 0 ? 0 : pane->y0;
    x1 = pane->x1 < stride ? pane->x1 : w->x_max;
    y1 = pane->y1 < int32_t(uint32_t(w->y_max) + 1) ? pane->y1 : w->y_max;
  }
};
int32_t add(int32_t a, int32_t b) { return int32_t(uint32_t(a) + uint32_t(b)); }
int32_t sub(int32_t a, int32_t b) { return int32_t(uint32_t(a) - uint32_t(b)); }
}

// MCX.EXE 2.99.7.2601 @ 0x006b6d00 ?AG_StatusBar@@YAXPAU_pane@@HHHHHH@Z (AG_StatusBar)
void AG_StatusBar(PANE* pane, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t color, int32_t fill) {
  const PaneClip c(pane);
  if (x0 > x1) {
    std::swap(x0, x1);
    fill = sub(0, fill);
  }
  if (y0 > y1) std::swap(y0, y1);
  const int32_t top = y0, bottom = y1;
  if (x0 >= c.x1 || y0 >= c.y1 || x1 <= c.x0 || y1 <= c.y0) return;
  if (x0 < c.x0) {
    fill = add(fill, sub(x0, c.x0));
    x0 = c.x0;
  }
  if (y0 < c.y0) y0 = c.y0;
  if (x1 > c.x1) x1 = c.x1;
  if (y1 > c.y1) y1 = c.y1;
  if (add(x0, fill) >= x1) fill = sub(sub(x1, x0), 2);
  if (fill < 0) fill = 0;
  const int32_t width = sub(x1, x0);
  if (width < 3) return;
  const Canvas canvas(pane->window);
  // FIX (A): docs/fixes.md (AG_StatusBar).
  if (uint32_t(color) >= uint32_t(ALPHA_COLORS)) fill = 0;
  const uint32_t shade = uint32_t(color) % ALPHA_COLORS;
  int64_t row = off32(uint32_t(c.stride) * uint32_t(y0) + uint32_t(x0));
  for (int32_t y = y0; y <= y1; ++y, row += c.stride) {
    if (y == top || y == bottom) {
      for (int32_t k = 1; k < width; ++k) canvas.put(row + k, canvas.blend(row + k, 0x108));
      continue;
    }
    canvas.put(row, canvas.blend(row, 0x108));
    canvas.put(row + width, canvas.blend(row + width, 0x108));
    if (fill)
      for (int32_t k = 1; k <= fill + 1; ++k) canvas.put(row + k, canvas.blend(row + k, shade));
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006b6f20 ?DrawTransparent@@YAJPAU_pane@@PAU_window@@HHHH@Z (DrawTransparent)
int32_t DrawTransparent(PANE* pane, WINDOW* source, int32_t x, int32_t y, int32_t width, int32_t height) {
  const PaneClip c(pane);
  x = add(x, c.x0);
  y = add(y, c.y0);
  if (x >= c.x1 || y >= c.y1 || x <= sub(c.x0, width) || y <= sub(c.y0, height)) return 1;
  const int32_t sourceStride = int32_t(uint32_t(source->x_max) + 1);
  int64_t from = 0;
  if (x < c.x0) {
    width = add(width, sub(x, c.x0));
    from = off32(uint32_t(sub(c.x0, x)));
    x = c.x0;
  }
  if (y < c.y0) {
    height = add(height, sub(y, c.y0));
    from += off32(uint32_t(sub(c.y0, y)) * uint32_t(sourceStride));
    y = c.y0;
  }
  if (add(x, width) > add(c.x1, 1)) width = add(sub(c.x1, x), 1);
  if (add(y, height) > add(c.y1, 1)) height = add(sub(c.y1, y), 1);
  // FIX (A): docs/fixes.md (DrawTransparent).
  if (width <= 0 || height <= 0) return 0;
  const Canvas canvas(pane->window), src(source);
  int64_t to = off32(uint32_t(c.stride) * uint32_t(y) + uint32_t(x));
  for (int32_t row = 0; row < height; ++row, to += c.stride, from += sourceStride) {
    for (int32_t k = 0; k < width; ++k) {
      // FIX (A): docs/fixes.md (DrawTransparent).
      if (!src.inside(from + k)) continue;
      const uint8_t v = src.buffer[from + k];
      if (v != 0xff) canvas.put(to + k, v);
    }
  }
  return 0;
}
