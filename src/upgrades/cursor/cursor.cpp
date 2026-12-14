// UPGRADE (hardware cursor): docs/hardware-cursor.md
#include "upgrades/cursor/cursor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Vfx/sprites.h"
#include "Vfx/vfx.h"

namespace upgrades::cursor {

bool& hardware() {
  static bool on = kDefaultHardware;
  return on;
}

bool readLine(const std::string& name, const std::string& value) {
  if (name != "hardware_cursor") return false;
  if (value == "0" || value == "1")
    hardware() = value == "1";
  else
    std::fprintf(stderr, "mcg: hardware_cursor %s not understood (0 or 1)\n", value.c_str());
  return true;
}

bool image(const uint8_t* shapes, int32_t frame, const uint8_t* colors, Image* out) {
  if (!shapes || !colors || frame < 0 || frame >= VFX_shape_count(shapes)) return false;
  const uint32_t size = VFX_shape_resolution(shapes, frame);
  const uint32_t min = VFX_shape_minxy(shapes, frame);
  const int32_t sw = int32_t(size) >> 16, sh = int32_t(size & 0xffff);
  const int32_t minX = int32_t(min) >> 16, minY = int32_t(int16_t(min));
  if (sw <= 0 || sh <= 0 || sw > 256 || sh > 256 || minX < -256 || minX > 256 || minY < -256 || minY > 256) return false;
  const int32_t left = std::min(minX, 0), top = std::min(minY, 0);
  const int32_t w = std::max(minX + sw, 1) - left, h = std::max(minY + sh, 1) - top;
  std::vector<uint8_t> a(size_t(w) * size_t(h), 0x00), b(size_t(w) * size_t(h), 0xff);
  for (std::vector<uint8_t>* buffer : {&a, &b}) {
    WINDOW window{buffer->data(), w - 1, h - 1, nullptr, nullptr};
    PANE pane{&window, 0, 0, w - 1, h - 1};
    AG_shape_draw(&pane, const_cast<uint8_t*>(shapes), frame, -left, -top);
  }
  out->w = w, out->h = h, out->hotX = -left, out->hotY = -top;
  out->argb.assign(a.size(), 0);
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i] != b[i]) continue;
    const uint8_t* c = colors + a[i] * 4;
    out->argb[i] = 0xff000000u | uint32_t(c[2]) << 16 | uint32_t(c[1]) << 8 | c[0];
  }
  return true;
}

Image scaled(const Image& in, float scale) {
  if (!(scale > 0.0f)) scale = 1.0f;
  Image out;
  out.w = std::max(1, int32_t(std::lround(float(in.w) * scale)));
  out.h = std::max(1, int32_t(std::lround(float(in.h) * scale)));
  out.hotX = std::min(out.w - 1, int32_t(std::floor((float(in.hotX) + 0.5f) * scale)));
  out.hotY = std::min(out.h - 1, int32_t(std::floor((float(in.hotY) + 0.5f) * scale)));
  out.argb.assign(size_t(out.w) * size_t(out.h), 0);
  for (int32_t y = 0; y < out.h; ++y)
    for (int32_t x = 0; x < out.w; ++x) {
      const int32_t sx = std::min(in.w - 1, int32_t(float(x) / scale)), sy = std::min(in.h - 1, int32_t(float(y) / scale));
      out.argb[size_t(y) * size_t(out.w) + size_t(x)] = in.argb[size_t(sy) * size_t(in.w) + size_t(sx)];
    }
  return out;
}

}  // namespace upgrades::cursor
