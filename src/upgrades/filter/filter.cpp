// UPGRADE (pixel filter): docs/pixel-filter.md
#include "upgrades/filter/filter.h"

#include <cstdio>
#include <fstream>

namespace upgrades::filter {

Kind& kind() {
  static Kind k = Kind::none;
  return k;
}

const char* name(Kind k) {
  switch (k) {
    case Kind::scale2x: return "scale2x";
    case Kind::scale3x: return "scale3x";
    case Kind::scale4x: return "scale4x";
    default: return "none";
  }
}

bool parse(const std::string& text, Kind* out) {
  for (Kind k : {Kind::none, Kind::scale2x, Kind::scale3x, Kind::scale4x})
    if (text == name(k)) {
      *out = k;
      return true;
    }
  return false;
}

int32_t factor(Kind k) {
  switch (k) {
    case Kind::scale2x: return 2;
    case Kind::scale3x: return 3;
    case Kind::scale4x: return 4;
    default: return 1;
  }
}

bool readLine(const std::string& lineName, const std::string& value) {
  if (lineName != "pixel_filter") return false;
  if (!parse(value, &kind())) std::fprintf(stderr, "mcg: pixel_filter %s not understood (none, scale2x, scale3x or scale4x)\n", value.c_str());
  return true;
}

bool save(const std::string& path, Kind k) {
  std::vector<std::string> lines;
  {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
      std::string bare = line.substr(0, line.find('#'));
      bare.erase(0, bare.find_first_not_of(" \t"));
      const bool ours = bare.compare(0, 12, "pixel_filter") == 0 &&
                        (bare.size() == 12 || bare[12] == ' ' || bare[12] == '\t' || bare[12] == '=');
      if (!ours) lines.push_back(line);
    }
  }
  if (k != Kind::none) lines.push_back(std::string("pixel_filter = ") + name(k));
  std::ofstream out(path, std::ios::trunc);
  for (const std::string& line : lines) out << line << '\n';
  return bool(out);
}

namespace {

// The Scale2x and Scale3x rules as their authors published them (Andrea Mazzoleni, https://www.scale2x.it/algorithm.html):
// a pixel E with the neighbors  A B C / D E F / G H I  becomes 2x2 or 3x3 pixels, each taking a neighbor's color only
// where two touching neighbors agree and the two across them do not. This is our own code from that description.
inline const uint32_t* row(const uint32_t* in, int32_t w, int32_t h, int32_t y) {
  if (y < 0) y = 0;
  if (y >= h) y = h - 1;
  return in + size_t(y) * size_t(w);
}

void scale2(const uint32_t* in, int32_t w, int32_t h, uint32_t* out) {
  const int32_t ow = w * 2;
  for (int32_t y = 0; y < h; ++y) {
    const uint32_t* up = row(in, w, h, y - 1);
    const uint32_t* mid = row(in, w, h, y);
    const uint32_t* down = row(in, w, h, y + 1);
    uint32_t* o0 = out + size_t(y) * 2 * size_t(ow);
    uint32_t* o1 = o0 + ow;
    for (int32_t x = 0; x < w; ++x) {
      const uint32_t e = mid[x], b = up[x], hh = down[x];
      const uint32_t d = mid[x > 0 ? x - 1 : 0], f = mid[x + 1 < w ? x + 1 : w - 1];
      if (b != hh && d != f) {
        o0[2 * x] = d == b ? d : e;
        o0[2 * x + 1] = b == f ? f : e;
        o1[2 * x] = d == hh ? d : e;
        o1[2 * x + 1] = hh == f ? f : e;
      } else {
        o0[2 * x] = o0[2 * x + 1] = o1[2 * x] = o1[2 * x + 1] = e;
      }
    }
  }
}

void scale3(const uint32_t* in, int32_t w, int32_t h, uint32_t* out) {
  const int32_t ow = w * 3;
  for (int32_t y = 0; y < h; ++y) {
    const uint32_t* up = row(in, w, h, y - 1);
    const uint32_t* mid = row(in, w, h, y);
    const uint32_t* down = row(in, w, h, y + 1);
    uint32_t* o0 = out + size_t(y) * 3 * size_t(ow);
    uint32_t* o1 = o0 + ow;
    uint32_t* o2 = o1 + ow;
    for (int32_t x = 0; x < w; ++x) {
      const int32_t l = x > 0 ? x - 1 : 0, r = x + 1 < w ? x + 1 : w - 1;
      const uint32_t a = up[l], b = up[x], c = up[r], d = mid[l], e = mid[x], f = mid[r], g = down[l], hh = down[x], i = down[r];
      uint32_t p[9] = {e, e, e, e, e, e, e, e, e};
      if (b != hh && d != f) {
        p[0] = d == b ? d : e;
        p[1] = (d == b && e != c) || (b == f && e != a) ? b : e;
        p[2] = b == f ? f : e;
        p[3] = (d == b && e != g) || (d == hh && e != a) ? d : e;
        p[4] = e;
        p[5] = (b == f && e != i) || (hh == f && e != c) ? f : e;
        p[6] = d == hh ? d : e;
        p[7] = (d == hh && e != i) || (hh == f && e != g) ? hh : e;
        p[8] = hh == f ? f : e;
      }
      for (int k = 0; k < 3; ++k) {
        o0[3 * x + k] = p[k];
        o1[3 * x + k] = p[3 + k];
        o2[3 * x + k] = p[6 + k];
      }
    }
  }
}

}  // namespace

void apply(Kind k, const uint32_t* in, int32_t width, int32_t height, std::vector<uint32_t>& out) {
  const int32_t n = factor(k);
  out.resize(size_t(width) * size_t(height) * size_t(n) * size_t(n));
  if (n == 1) {
    for (size_t i = 0; i < out.size(); ++i) out[i] = in[i];
  } else if (k == Kind::scale2x) {
    scale2(in, width, height, out.data());
  } else if (k == Kind::scale3x) {
    scale3(in, width, height, out.data());
  } else {
    std::vector<uint32_t> half(size_t(width) * size_t(height) * 4);
    scale2(in, width, height, half.data());
    scale2(half.data(), width * 2, height * 2, out.data());
  }
}

}  // namespace upgrades::filter
