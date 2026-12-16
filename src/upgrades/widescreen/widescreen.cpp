#include "upgrades/widescreen/widescreen.h"

#include "upgrades/widescreen/battlefield.h"

#include <algorithm>
#include <cctype>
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
    out = Settings{0, 0, true};
    return true;
  }
  int w = 0, h = 0;
  char x = 0, extra = 0;
  if (std::sscanf(text.c_str(), "%d%c%d%c", &w, &x, &h, &extra) != 3 || (x != 'x' && x != 'X')) return false;
  if (w < 640 || h < 480 || w > 5120 || h > 2160) return false;
  out = Settings{w, h, false};
  return true;
}

bool fromDesktop(int32_t desktopW, int32_t desktopH, Settings& out) {
  if (!kDefaultOn || out.off || out.width > 0 || desktopW <= 0 || desktopH <= 0) return false;
  if (int64_t(desktopW) * 3 <= int64_t(desktopH) * 4) return false;
  int64_t w = desktopW, h = desktopH;
  if (w > 5120 || h > 2160) {
    if (w * 2160 > h * 5120)
      h = (h * 5120 + w / 2) / w, w = 5120;
    else
      w = (w * 2160 + h / 2) / h, h = 2160;
  }
  out = Settings{int32_t(std::max<int64_t>(w, 640)), int32_t(std::max<int64_t>(h, 480)), false};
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

bool save(const std::string& path) { return save(path, settings()); }

bool save(const std::string& path, const Settings& s) {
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
  if ((s.width > 0 && s.height > 0) || s.off) lines.push_back("resolution = " + text(s));
  std::ofstream out(path, std::ios::trunc);
  for (const std::string& line : lines) out << line << '\n';
  return bool(out);
}

void frameSize(const Settings& s, int32_t* w, int32_t* h) {
  *w = 640, *h = 480;
  if (s.width <= 0 || s.height <= 0) return;
  if (s.rows > 480 && int64_t(s.width) * 3 >= int64_t(s.height) * 4) {
    *h = std::min(s.rows, s.height) & ~1;
    *w = int32_t((int64_t(s.width) * *h + s.height) / (2 * s.height)) * 2;
  } else if (int64_t(s.width) * 3 >= int64_t(s.height) * 4)
    *w = int32_t((int64_t(s.width) * 480 + s.height) / (2 * s.height)) * 2;
  else
    *h = int32_t((int64_t(s.height) * 640 + s.width) / (2 * s.width)) * 2;
}

bool (*&wholeFrameView())() {
  static bool (*view)() = nullptr;
  return view;
}

bool wholeFrameShown() { return wholeFrameView() == nullptr || wholeFrameView()(); }

namespace {
int32_t panelExtraOverride = -1;

struct PanelBand {
  int32_t y0, y1, cut, b0, b1;
  int32_t cut2 = -1, c0 = 0, c1 = 0;  // a second cut takes the second half of the extra columns (the pane's picture stays centered)
};
struct PanelFile {
  const char* name;
  int32_t width, height;
  std::vector<PanelBand> bands;
};
// The cut and the band for each run of rows (tools/widescreen_screens.py VARIANT_B, which the mock-ups were made with).
const std::vector<PanelFile>& panelFiles() {
  static const std::vector<PanelFile> files = {
      {"lsbbk00.tga", 640, 480, {{0, 16, 420, 380, 410}, {16, 312, 506, 480, 500}, {312, 365, 506, 508, 524}, {365, 480, 450, 405, 420}}},
      {"lspbk00.tga", 640, 480, {{0, 16, 420, 380, 410}, {16, 480, 480, 466, 486}}},
      {"lsrbk00.tga", 640, 480, {{0, 16, 420, 380, 410}, {16, 480, 438, 398, 410}}},
      // the briefing's unit panel (and the vehicle's), cut at the same place as the screen's bottom rows (450 - 211)
      {"lsbbkm00.tga", 427, 111, {{0, 111, 239, 194, 209}}},
      {"lsbbkv00.tga", 427, 111, {{0, 111, 239, 194, 209}}},
      // the cards of the purchasing and mech bay screens (MC1-347): the head rows cut at 151, the stone below at 130 (148
      // for the pilot, whose RANK label sits past 140), so the right-hand column and the component list move right
      {"lspbim00.tga", 413, 112, {{0, 27, 151, 112, 147}, {27, 112, 130, 90, 130}}},
      {"lspbip00.tga", 413, 112, {{0, 27, 151, 112, 147}, {27, 112, 148, 141, 148}}},
      {"lspbic00.tga", 413, 112, {{0, 27, 151, 112, 147}, {27, 112, 130, 90, 130}}},
      {"lspbiv00.tga", 413, 112, {{0, 27, 151, 112, 147}, {27, 112, 130, 90, 130}}},
      {"lsrupm00.tga", 413, 112, {{0, 112, 292, 291, 292, 390, 389, 390}}},
      {"lsrupv00.tga", 413, 112, {{0, 112, 245, 236, 262}}},
      {"lsrbk01.tga", 412, 462, {{0, 462, 5, 0, 5, 405, 401, 405}}},
      {"ses_bk00.tga", 640, 480, {{0, 16, 440, 445, 475}, {16, 250, 500, 490, 510}, {250, 480, 424, 421, 428}}},
  };
  return files;
}
}  // namespace

int32_t panelExtra() {
  if (panelExtraOverride >= 0) return panelExtraOverride;
  if (!enabled()) return 0;
  int32_t w = 0, h = 0;
  frameSize(settings(), &w, &h);
  return std::max<int32_t>(0, std::min(w, kScreenColumns) - 640) & ~1;
}

void setPanelExtra(int32_t extra) { panelExtraOverride = extra; }

bool (*&panelScreenView())() {
  static bool (*view)() = nullptr;
  return view;
}

bool panelScreenUp() { return panelExtra() > 0 && panelScreenView() != nullptr && panelScreenView()(); }

bool (*&menuScreenView())() {
  static bool (*view)() = nullptr;
  return view;
}

bool menuScreenUp() { return enabled() && menuScreenView() != nullptr && menuScreenView()(); }

void (*&screenDrawnView())(bool loading) {
  static void (*view)(bool) = nullptr;
  return view;
}

void screenDrawn(bool loading) {
  if (screenDrawnView() != nullptr) screenDrawnView()(loading);
}

// tools/widescreen_screens.py recipe_mirror: the title rows (0 to 95, the logo runs edge to edge) take the edge column's color,
// the rows below are blurred (sigma 5), both darkened from 30% at the window's edge to 45% at the seam, the copyright rows (444 on) black.
void menuSide(const uint32_t* frame, int32_t stride, std::vector<uint32_t>& out) {
  constexpr int32_t kSide = kMenuSide, kHeight = 480, kTitle = 96, kCopyright = 444, kRadius = 15;
  std::vector<float> rgb(size_t(kSide) * kHeight * 3);
  auto at = [&](int32_t y, int32_t x, int32_t c) -> float& { return rgb[(size_t(y) * kSide + x) * 3 + c]; };
  for (int32_t y = 0; y < kHeight; ++y)
    for (int32_t x = 0; x < kSide; ++x) {
      const uint32_t p = frame[size_t(y) * stride + (y < kTitle ? 0 : kSide - 1 - x)];
      at(y, x, 0) = float((p >> 16) & 255), at(y, x, 1) = float((p >> 8) & 255), at(y, x, 2) = float(p & 255);
    }
  float kernel[2 * kRadius + 1], sum = 0;
  for (int32_t i = -kRadius; i <= kRadius; ++i) sum += kernel[i + kRadius] = std::exp(-float(i * i) / (2.0f * 25.0f));
  for (float& k : kernel) k /= sum;
  std::vector<float> pass(rgb.size());
  for (int32_t y = kTitle; y < kHeight; ++y)
    for (int32_t x = 0; x < kSide; ++x)
      for (int32_t c = 0; c < 3; ++c) {
        float v = 0;
        for (int32_t i = -kRadius; i <= kRadius; ++i) v += kernel[i + kRadius] * at(y, std::clamp(x + i, 0, kSide - 1), c);
        pass[(size_t(y) * kSide + x) * 3 + c] = v;
      }
  out.assign(size_t(kSide) * kHeight, 0);
  for (int32_t y = 0; y < kHeight; ++y)
    for (int32_t x = 0; x < kSide; ++x) {
      uint32_t px = 0;
      if (y < kCopyright) {
        float c3[3];
        for (int32_t c = 0; c < 3; ++c) {
          float v = 0;
          if (y < kTitle) {
            v = at(y, x, c);
          } else {
            for (int32_t i = -kRadius; i <= kRadius; ++i) v += kernel[i + kRadius] * pass[(size_t(std::clamp(y + i, kTitle, kHeight - 1)) * kSide + x) * 3 + c];
          }
          c3[c] = v;
        }
        const float ramp = 0.30f + 0.15f * float(x) / float(kSide - 1);
        px = uint32_t(c3[0] * ramp) << 16 | uint32_t(c3[1] * ramp) << 8 | uint32_t(c3[2] * ramp);
      }
      out[size_t(y) * kSide + x] = px;
    }
}

std::vector<uint32_t>& menuPainting() {
  static std::vector<uint32_t> side;
  return side;
}

uint32_t& menuPaintingGeneration() {
  static uint32_t generation = 0;
  return generation;
}

bool menuPaintingFrom(const std::string& file, const uint8_t* pixels, const uint8_t* colormap, int32_t w, int32_t h) {
  std::string name = file.substr(file.find_last_of("\\/") + 1);
  for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (name != "mm_bkgd.tga" || w != 640 || h != 480 || !enabled()) return false;
  uint32_t lut[256];
  for (int32_t i = 0; i < 256; ++i)
    lut[i] = uint32_t(colormap[3 * i + 2] & 0xfc) << 16 | uint32_t(colormap[3 * i + 1] & 0xfc) << 8 | uint32_t(colormap[3 * i] & 0xfc);
  std::vector<uint32_t> frame(size_t(w) * h);
  for (size_t i = 0; i < frame.size(); ++i) frame[i] = lut[pixels[i]];
  menuSide(frame.data(), w, menuPainting());
  ++menuPaintingGeneration();
  return true;
}

bool widenPanel(const std::string& file, const uint8_t* source, int32_t w, int32_t h, int32_t extra, std::vector<uint8_t>& out) {
  std::string name = file.substr(file.find_last_of("\\/") + 1);
  for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
  const PanelFile* found = nullptr;
  for (const PanelFile& f : panelFiles())
    if (name == f.name) found = &f;
  if (!found || extra <= 0 || w != found->width || h != found->height) return false;
  const int32_t wide = w + extra;
  out.assign(size_t(wide) * size_t(h), 0);
  for (const PanelBand& band : found->bands) {
    for (int32_t y = band.y0; y < band.y1 && y < h; ++y) {
      const uint8_t* row = source + size_t(y) * w;
      uint8_t* to = out.data() + size_t(y) * wide;
      const auto tile = [&](uint8_t* at, int32_t b0, int32_t b1, int32_t count) {
        const int32_t width = b1 - b0;
        for (int32_t i = 0; i < count; ++i) {  // the band, then the band reversed, again and again
          const int32_t k = i % (2 * width);
          at[i] = row[b0 + (k < width ? k : 2 * width - 1 - k)];
        }
      };
      const int32_t first = band.cut2 >= 0 ? extra / 2 : extra;
      std::copy(row, row + band.cut, to);
      tile(to + band.cut, band.b0, band.b1, first);
      if (band.cut2 < 0) {
        std::copy(row + band.cut, row + w, to + band.cut + extra);
      } else {
        std::copy(row + band.cut, row + band.cut2, to + band.cut + first);
        tile(to + band.cut2 + first, band.c0, band.c1, extra - first);
        std::copy(row + band.cut2, row + w, to + band.cut2 + extra);
      }
    }
  }
  return true;
}

bool stretchColumns(const uint8_t* source, int32_t w, int32_t h, int32_t cut, int32_t extra, std::vector<uint8_t>& out) {
  if (extra <= 0 || cut < 1 || cut > w || w <= 0 || h <= 0) return false;
  out.assign(size_t(w + extra) * size_t(h), 0);
  for (int32_t y = 0; y < h; ++y) {
    const uint8_t* row = source + size_t(y) * w;
    uint8_t* to = out.data() + size_t(y) * (w + extra);
    std::copy(row, row + cut, to);
    std::fill(to + cut, to + cut + extra, row[cut - 1]);
    std::copy(row + cut, row + w, to + cut + extra);
  }
  return true;
}

bool (*&movieView())(Shown*) {
  static bool (*view)(Shown*) = nullptr;
  return view;
}

bool movieShown(Shown* movie) { return movieView() != nullptr && movieView()(movie); }

bool beyondOriginal(int32_t x, int32_t y) { return enabled() && (x >= 640 || y >= 480); }

int ownRand() {
  static uint32_t seed = 0x2545f491u;
  seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
  return int(seed >> 17);
}

int32_t ownRollDice(int32_t percent) { return (ownRand() * 100 >> 15) < percent; }

int32_t ownRandomNumber(int32_t range) { return int32_t(ownRand() * range) >> 15; }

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
