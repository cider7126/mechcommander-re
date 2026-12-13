#include "upgrades/widescreen/widescreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

namespace upgrades::widescreen {

Settings& settings() {
  static Settings s;
  return s;
}

bool enabled() { return settings().width > 0 && settings().height > 0; }

bool parse(const std::string& text, Settings& out) {
  if (text == "off") {
    out = Settings{};
    return true;
  }
  int w = 0, h = 0;
  char x = 0, extra = 0;
  if (std::sscanf(text.c_str(), "%d%c%d%c", &w, &x, &h, &extra) != 3 || (x != 'x' && x != 'X')) return false;
  if (w < 640 || h < 480 || w > 5120 || h > 2160) return false;
  out.width = w;
  out.height = h;
  return true;
}

std::string text(const Settings& s) {
  if (s.width <= 0 || s.height <= 0) return "off";
  return std::to_string(s.width) + "x" + std::to_string(s.height);
}

bool readLine(const std::string& name, const std::string& value) {
  if (name != "resolution") return false;
  Settings s;
  if (parse(value, s))
    settings() = s;
  else
    std::fprintf(stderr, "mcg: resolution %s not understood (WxH from 640x480 to 5120x2160, or off)\n", value.c_str());
  return true;
}

bool save(const std::string& path) {
  std::vector<std::string> lines;
  {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
      std::string bare = line.substr(0, line.find('#'));
      bare.erase(0, bare.find_first_not_of(" \t"));
      const bool ours = bare.compare(0, 10, "resolution") == 0 &&
                        (bare.size() == 10 || bare[10] == ' ' || bare[10] == '\t' || bare[10] == '=');
      if (!ours) lines.push_back(line);
    }
  }
  if (enabled()) lines.push_back("resolution = " + text(settings()));
  std::ofstream out(path, std::ios::trunc);
  for (const std::string& line : lines) out << line << '\n';
  return bool(out);
}

Fit fit(int32_t outW, int32_t outH, int32_t frameW, int32_t frameH) {
  Fit f;
  if (outW <= 0 || outH <= 0 || frameW <= 0 || frameH <= 0) return f;
  const int32_t whole = std::min(outW / frameW, outH / frameH);
  if (whole >= 1 && (frameW * whole == outW || frameH * whole == outH)) {
    f.w = frameW * whole, f.h = frameH * whole, f.integer = true, f.upscale = whole;
  } else {
    if (int64_t(outW) * frameH <= int64_t(outH) * frameW) {
      f.w = outW;
      f.h = int32_t((int64_t(outW) * frameH + frameW / 2) / frameW);
    } else {
      f.h = outH;
      f.w = int32_t((int64_t(outH) * frameW + frameH / 2) / frameH);
    }
    f.integer = false;
    f.upscale = std::max(1, int32_t(std::ceil(double(f.w) / frameW)));
  }
  f.x = (outW - f.w) / 2;
  f.y = (outH - f.h) / 2;
  return f;
}

void toFrame(const Fit& f, int32_t frameW, int32_t frameH, float outX, float outY, int32_t* x, int32_t* y) {
  if (f.w <= 0 || f.h <= 0) {
    *x = int32_t(std::floor(outX)), *y = int32_t(std::floor(outY));
    return;
  }
  const int32_t fx = int32_t(std::floor((double(outX) - f.x) * frameW / f.w));
  const int32_t fy = int32_t(std::floor((double(outY) - f.y) * frameH / f.h));
  *x = std::clamp(fx, 0, frameW - 1);
  *y = std::clamp(fy, 0, frameH - 1);
}

void toOutput(const Fit& f, int32_t frameW, int32_t frameH, int32_t x, int32_t y, float* outX, float* outY) {
  if (f.w <= 0 || f.h <= 0) {
    *outX = float(x) + 0.5f, *outY = float(y) + 0.5f;
    return;
  }
  *outX = float(f.x + (double(x) + 0.5) * f.w / frameW);
  *outY = float(f.y + (double(y) + 0.5) * f.h / frameH);
}

}  // namespace upgrades::widescreen
