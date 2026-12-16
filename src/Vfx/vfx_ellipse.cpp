#include "Vfx/canvas.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"

using sprites::Canvas;
using sprites::off32;

namespace {

template <class Plot>
uint32_t walk(int32_t a, int32_t b, Plot plot) {
  const uint32_t b2 = uint32_t(b) * uint32_t(b), twoB2 = b2 << 1;  // 0x008023c4, 0x008023c8
  const uint32_t a2 = uint32_t(a) * uint32_t(a), twoA2 = a2 << 1;  // 0x008023f4, 0x008023ec
  uint32_t x = 0, y = uint32_t(b);                                 // 0x008023d0, 0x008023f0
  uint32_t dx = 0, dy = twoA2 * uint32_t(b);                       // 0x008023e0, 0x008023dc
  uint32_t d = (a2 >> 2) + b2 - a2 * uint32_t(b);                  // 0x008023d8
  while (int32_t(dx - dy) < 0) {
    plot(int32_t(x), int32_t(y));
    if (int32_t(d) >= 0) {
      --y;
      dy -= twoA2;
      d -= dy;
    }
    ++x;
    dx += twoB2;
    d += dx + b2;
  }
  const uint32_t diff = a2 - b2;
  d += uint32_t(int32_t(uint32_t(int32_t(diff) >> 1) + diff - dx - dy) >> 1);
  uint32_t last;
  for (;;) {
    plot(int32_t(x), int32_t(y));
    if (int32_t(d) < 0) {
      ++x;
      dx += twoB2;
      d += dx;
    }
    --y;
    dy -= twoA2;
    last = dy - a2;
    d -= last;
    if (int32_t(y) < 0) return last;
  }
}

struct Box {
  int32_t x0, y0, x1, y1;
  bool has(int32_t x, int32_t y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};

template <class Put>
void four(int32_t cx, int32_t cy, int32_t x, int32_t y, Put put) {
  put(int32_t(uint32_t(cx) + uint32_t(x)), int32_t(uint32_t(cy) + uint32_t(y)));
  put(int32_t(uint32_t(cx) + uint32_t(x)), int32_t(uint32_t(cy) - uint32_t(y)));
  put(int32_t(uint32_t(cx) - uint32_t(x)), int32_t(uint32_t(cy) + uint32_t(y)));
  put(int32_t(uint32_t(cx) - uint32_t(x)), int32_t(uint32_t(cy) - uint32_t(y)));
}

template <class Fill>
void rows(const Box& box, int32_t cx, int32_t cy, int32_t x, int32_t y, Fill fill) {
  int32_t right = int32_t(uint32_t(cx) + uint32_t(x));
  if (right < box.x0) return;
  if (!(right < box.x1)) right = box.x1;
  int32_t left = int32_t(uint32_t(cx) - uint32_t(x));
  if (left > box.x1) return;
  if (!(left > box.x0)) left = box.x0;
  const int32_t n = int32_t(uint32_t(right) - uint32_t(left)) + 1;
  // FIX (A): docs/fixes.md (VFX_ellipse_fill).
  const int32_t lower = int32_t(uint32_t(cy) + uint32_t(y));
  if (lower < box.y0) return;
  if (!(lower > box.y1) && n > 0) fill(lower, left, n);
  const int32_t upper = int32_t(uint32_t(cy) - uint32_t(y));
  if (upper < box.y0 || upper > box.y1) return;
  if (n > 0) fill(upper, left, n);
}

int64_t at(const WINDOW* w, int32_t x, int32_t y) {
  return off32(uint32_t(y) * (uint32_t(w->x_max) + 1) + uint32_t(x));
}

bool vfxBox(const PANE* pane, Box& box, int32_t& result) {
  const WINDOW* w = pane->window;
  const int32_t width = int32_t(uint32_t(w->x_max) + 1), height = int32_t(uint32_t(w->y_max) + 1);
  if (width <= 0 || height <= 0) {
    result = VFX_BAD_WINDOW;
    return false;
  }
  box.x0 = pane->x0 > 0 ? pane->x0 : 0;
  box.y0 = pane->y0 > 0 ? pane->y0 : 0;
  box.x1 = pane->x1 < width - 1 ? pane->x1 : width - 1;
  box.y1 = pane->y1 < height - 1 ? pane->y1 : height - 1;
  if (box.x1 < box.x0 || box.y1 < box.y0) {
    result = VFX_BAD_PANE;
    return false;
  }
  return true;
}

Box agBox(const PANE* pane) {
  const WINDOW* w = pane->window;
  Box box;
  box.x0 = pane->x0 < 0 ? 0 : pane->x0;
  box.y0 = pane->y0 < 0 ? 0 : pane->y0;
  box.x1 = pane->x1 >= int32_t(uint32_t(w->x_max) + 1) ? w->x_max : pane->x1;
  box.y1 = pane->y1 >= int32_t(uint32_t(w->y_max) + 1) ? w->y_max : pane->y1;
  return box;
}

bool special(int32_t color) {
  // FIX (A): docs/fixes.md (VFX_ellipse_fill).
  return color >= 0 && color < ALPHA_COLORS && SpecialColor[color] == 1;
}

}

// MCX.EXE 2.99.7.2601 @ 0x0076fe90 _VFX_ellipse_draw (VFX_ellipse_draw)
int32_t VFX_ellipse_draw(PANE* pane, int32_t cx, int32_t cy, int32_t a, int32_t b, int32_t color) {
  if (a == 0 || b == 0)
    return VFX_line_draw(pane, int32_t(uint32_t(cx) - uint32_t(a)), int32_t(uint32_t(cy) - uint32_t(b)),
                         int32_t(uint32_t(cx) + uint32_t(a)), int32_t(uint32_t(cy) + uint32_t(b)), 0, color);
  Box box;
  int32_t result;
  if (!vfxBox(pane, box, result)) return result;
  cx = int32_t(uint32_t(cx) + uint32_t(pane->x0));
  cy = int32_t(uint32_t(cy) + uint32_t(pane->y0));
  const Canvas c(pane->window);
  return int32_t(walk(a, b, [&](int32_t x, int32_t y) {
    four(cx, cy, x, y, [&](int32_t px, int32_t py) {
      if (box.has(px, py)) c.put(at(pane->window, px, py), uint8_t(color));
    });
  }));
}

// MCX.EXE 2.99.7.2601 @ 0x007701d1 _VFX_ellipse_fill (VFX_ellipse_fill)
int32_t VFX_ellipse_fill(PANE* pane, int32_t cx, int32_t cy, int32_t a, int32_t b, int32_t color) {
  if (a == 0 || b == 0)
    return VFX_line_draw(pane, int32_t(uint32_t(cx) - uint32_t(a)), int32_t(uint32_t(cy) - uint32_t(b)),
                         int32_t(uint32_t(cx) + uint32_t(a)), int32_t(uint32_t(cy) + uint32_t(b)), 0, color);
  Box box;
  int32_t result;
  if (!vfxBox(pane, box, result)) return result;
  cx = int32_t(uint32_t(cx) + uint32_t(pane->x0));
  cy = int32_t(uint32_t(cy) + uint32_t(pane->y0));
  const Canvas c(pane->window);
  return int32_t(walk(a, b, [&](int32_t x, int32_t y) {
    rows(box, cx, cy, x, y, [&](int32_t row, int32_t left, int32_t n) {
      const int64_t p = at(pane->window, left, row);
      for (int32_t i = 0; i < n; ++i) c.put(p + i, uint8_t(color));
    });
  }));
}

// MCX.EXE 2.99.7.2601 @ 0x006b6580 ?AG_ellipse_draw@@YAXPAU_pane@@JJJJJ@Z (AG_ellipse_draw)
void AG_ellipse_draw(PANE* pane, int32_t cx, int32_t cy, int32_t a, int32_t b, int32_t color) {
  if (a == 0 || b == 0) {
    VFX_line_draw(pane, int32_t(uint32_t(cx) - uint32_t(a)), int32_t(uint32_t(cy) - uint32_t(b)),
                  int32_t(uint32_t(cx) + uint32_t(a)), int32_t(uint32_t(cy) + uint32_t(b)), 0, color);
    return;
  }
  const Box box = agBox(pane);
  cx = int32_t(uint32_t(cx) + uint32_t(box.x0));
  cy = int32_t(uint32_t(cy) + uint32_t(box.y0));
  const Canvas c(pane->window);
  const bool translate = special(color);
  walk(a, b, [&](int32_t x, int32_t y) {
    four(cx, cy, x, y, [&](int32_t px, int32_t py) {
      if (!box.has(px, py)) return;
      const int64_t p = at(pane->window, px, py);
      c.put(p, translate ? c.blend(p, uint8_t(color)) : uint8_t(color));
    });
  });
}

// MCX.EXE 2.99.7.2601 @ 0x006b6970 ?AG_ellipse_fill@@YAXPAU_pane@@JJJJJ@Z (AG_ellipse_fill)
void AG_ellipse_fill(PANE* pane, int32_t cx, int32_t cy, int32_t a, int32_t b, int32_t color) {
  if (a == 0 || b == 0) {
    VFX_line_draw(pane, int32_t(uint32_t(cx) - uint32_t(a)), int32_t(uint32_t(cy) - uint32_t(b)),
                  int32_t(uint32_t(cx) + uint32_t(a)), int32_t(uint32_t(cy) + uint32_t(b)), 0, color);
    return;
  }
  const Box box = agBox(pane);
  cx = int32_t(uint32_t(cx) + uint32_t(box.x0));
  cy = int32_t(uint32_t(cy) + uint32_t(box.y0));
  const Canvas c(pane->window);
  const bool translate = special(color);
  walk(a, b, [&](int32_t x, int32_t y) {
    rows(box, cx, cy, x, y, [&](int32_t row, int32_t left, int32_t n) {
      const int64_t p = at(pane->window, left, row);
      for (int32_t i = 0; i < n; ++i) c.put(p + i, translate ? c.blend(p + i, uint8_t(color)) : uint8_t(color));
    });
  });
}
