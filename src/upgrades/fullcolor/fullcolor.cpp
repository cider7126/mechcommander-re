// UPGRADE (full color): docs/full-color.md
#include "upgrades/fullcolor/fullcolor.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

namespace upgrades::fullcolor {

bool on = true;
bool& enabled() { return on; }

namespace {

struct Row {
  bool listed = false;
  float color[3] = {};
  float source = 0, destination = 0;
};
constexpr int32_t ROWS = 0x118;
Row rows[ROWS];
struct Plane {
  const uint8_t* buffer;
  int64_t count;
  std::vector<uint32_t> cells;  // per pixel: the index the blend wrote, then the exact color as 3 signed offsets
  bool dirty;
};
std::vector<Plane> planes;
Plane* find(const uint8_t* buffer) {
  for (Plane& p : planes)
    if (p.buffer == buffer) return &p;
  return nullptr;
}
uint8_t palette[256 * 4] = {};
bool havePalette = false;

}  // namespace

bool readLine(const std::string& name, const std::string& value) {
  if (name != "full_color") return false;
  if (value == "on") on = true;
  else if (value == "off") on = false;
  else std::fprintf(stderr, "mcg: full_color %s not understood (on or off)\n", value.c_str());
  return true;
}

bool save(const std::string& path, bool value) {
  std::vector<std::string> lines;
  {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
      std::string bare = line.substr(0, line.find('#'));
      bare.erase(0, bare.find_first_not_of(" \t"));
      const bool ours = bare.compare(0, 10, "full_color") == 0 &&
                        (bare.size() == 10 || bare[10] == ' ' || bare[10] == '\t' || bare[10] == '=');
      if (!ours) lines.push_back(line);
    }
  }
  if (!value) lines.push_back("full_color = off");
  std::ofstream out(path, std::ios::trunc);
  for (const std::string& l : lines) out << l << '\n';
  return bool(out);
}

void clearRows() {
  for (Row& r : rows) r = Row();
}

void setRow(int32_t row, float r, float g, float b, float source, float destination) {
  if (row < 0 || row >= ROWS) return;
  rows[row] = {true, {r, g, b}, source, destination};
}

void bind(const uint8_t* pixels, int64_t count) {
  if (Plane* p = find(pixels)) {
    if (p->count == count) return;
    p->count = count;
    p->cells.assign(size_t(count), 0);
    p->dirty = false;
    return;
  }
  planes.push_back({pixels, count, std::vector<uint32_t>(size_t(count), 0), false});
}

void unbind(const uint8_t* pixels) {
  for (size_t i = 0; i < planes.size(); ++i)
    if (planes[i].buffer == pixels) {
      planes.erase(planes.begin() + long(i));
      return;
    }
}

void setPalette(const uint8_t* colors) {
  std::memcpy(palette, colors, sizeof palette);
  havePalette = true;
}

void record(const uint8_t* buffer, int64_t at, uint32_t row, uint8_t dest, uint8_t out) {
  Plane* plane = find(buffer);
  if (!plane || !havePalette || at < 0 || at >= plane->count || row >= uint32_t(ROWS) || row == 0 || row == 0xff) return;
  const Row& e = rows[row];
  if (!e.listed || dest < 10 || dest > 0xf5 || out < 10 || out > 0xf5) return;
  const uint32_t before = plane->cells[size_t(at)];
  const bool exact = (before & 0xff) == dest && (before >> 8) != 0;
  const uint8_t* pd = palette + dest * 4;
  const uint8_t* po = palette + out * 4;
  int32_t channel[3];  // red, green, blue
  const int order[3] = {2, 1, 0};
  uint32_t cell = out;
  for (int k = 0; k < 3; ++k) {
    double s = double(pd[order[k]]);
    if (exact) s = std::clamp(s + double(int8_t(before >> (8 + 8 * k))), 0.0, 255.0);
    const double v = (e.source == 0.0f && e.destination == 0.0f)
                         ? s * 255.0 / (255.0 - double(e.color[k]))
                         : s * double(e.destination) + double(e.color[k]) * double(e.source);
    channel[k] = std::clamp(int32_t(v), 0, 255);
    const int32_t off = std::clamp(channel[k] - int32_t(po[order[k]]), -127, 127);
    cell |= uint32_t(uint8_t(int8_t(off))) << (8 + 8 * k);
  }
  plane->cells[size_t(at)] = cell;
  plane->dirty = true;
}

void apply(const uint8_t* pixels, int64_t count, const uint8_t* colors, uint32_t* argb) {
  Plane* plane = find(pixels);
  if (plane && plane->dirty && count <= plane->count) {
    for (int64_t i = 0; i < count; ++i) {
      const uint32_t cell = plane->cells[size_t(i)];
      if (!(cell >> 8) || (cell & 0xff) != pixels[i]) continue;
      const uint8_t* now = colors + (cell & 0xff) * 4;
      const uint8_t* was = palette + (cell & 0xff) * 4;
      uint32_t px = 0;
      for (int k = 0; k < 3; ++k) {
        const int c = 2 - k;  // red first
        const double base = double(was[c]), cur = double(now[c]);
        double off = double(int8_t(cell >> (8 + 8 * k)));
        if (base > 0.0) off *= cur / base;
        else if (cur == 0.0) off = 0.0;
        px |= uint32_t(std::clamp(int32_t(cur + off + 0.5), 0, 255)) << (16 - 8 * k);
      }
      argb[i] = px;
    }
    std::fill(plane->cells.begin(), plane->cells.end(), 0u);
    plane->dirty = false;
  }
}

}  // namespace upgrades::fullcolor
