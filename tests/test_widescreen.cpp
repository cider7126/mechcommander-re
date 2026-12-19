// The widescreen upgrade's setting and its arithmetic (src/upgrades/widescreen, docs/widescreen.md): ours, not the
// original's.
#include <array>
#include <filesystem>
#include <new>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "check.h"
#include "fixes/fixes.h"
#include "upgrades/widescreen/battlefield.h"
#include "upgrades/widescreen/widescreen.h"
#include "crt/rand.h"

namespace ws = upgrades::widescreen;

TEST(widescreen_parse_and_text) {
  ws::Settings s;
  EXPECT(ws::parse("1920x1080", s) && s.width == 1920 && s.height == 1080);
  EXPECT(ws::text(s) == "1920x1080");
  EXPECT(ws::parse("640X480", s) && s.width == 640 && s.height == 480);
  EXPECT(ws::parse("5120x2160", s) && s.width == 5120);
  EXPECT(ws::parse("off", s) && s.width == 0 && s.height == 0 && ws::text(s) == "off");
  for (const char* bad : {"639x480", "640x479", "5121x2160", "5120x2161", "1920", "1920x1080x", "1920*1080", "", "on",
                          "-1920x1080", "1920x1080 "}) {
    ws::Settings t{7, 9};
    EXPECT(!ws::parse(bad, t) && t.width == 7 && t.height == 9);
  }
}

// The frame's place in each output: an exact whole scale drawn nearest, else the largest with the frame's shape,
// first drawn at the next whole scale.
TEST(widescreen_fit_each_output) {
  struct Case {
    int32_t outW, outH, x, y, w, h;
    bool integer;
    int32_t upscale;
  };
  const Case cases[] = {
      {640, 480, 0, 0, 640, 480, true, 1},          {1280, 960, 0, 0, 1280, 960, true, 2},
      {1280, 720, 160, 0, 960, 720, false, 2},      {1920, 1080, 240, 0, 1440, 1080, false, 3},
      {3840, 2160, 480, 0, 2880, 2160, false, 5},   {2560, 1440, 320, 0, 1920, 1440, true, 3},
      {1920, 1200, 160, 0, 1600, 1200, false, 3},   {5120, 2160, 1120, 0, 2880, 2160, false, 5},
      {1024, 768, 0, 0, 1024, 768, false, 2},       {640, 1000, 0, 260, 640, 480, true, 1},
      {800, 2000, 0, 700, 800, 600, false, 2},
  };
  for (const Case& c : cases) {
    const ws::Fit f = ws::fit(c.outW, c.outH, 640, 480);
    EXPECT(f.x == c.x && f.y == c.y && f.w == c.w && f.h == c.h && f.integer == c.integer && f.upscale == c.upscale);
    if (!(f.x == c.x && f.y == c.y && f.w == c.w && f.h == c.h && f.integer == c.integer && f.upscale == c.upscale))
      std::printf("  %dx%d: %d,%d %dx%d integer %d upscale %d\n", c.outW, c.outH, f.x, f.y, f.w, f.h, f.integer,
                  f.upscale);
  }
  const ws::Fit none = ws::fit(0, 720, 640, 480);
  EXPECT(none.w == 0 && none.h == 0);
}

// An output pixel to the frame's and back, at each output: the frame's corners, its middle, and the bars (clamped).
TEST(widescreen_mouse_maps_both_ways) {
  for (const auto& out : {std::pair{1280, 720}, std::pair{1920, 1080}, std::pair{3840, 2160}, std::pair{1280, 960}}) {
    const ws::Fit f = ws::fit(out.first, out.second, 640, 480);
    int32_t x = -1, y = -1;
    ws::toFrame(f, 640, 480, float(f.x), float(f.y), &x, &y);
    EXPECT(x == 0 && y == 0);
    ws::toFrame(f, 640, 480, float(f.x + f.w) - 0.01f, float(f.y + f.h) - 0.01f, &x, &y);
    EXPECT(x == 639 && y == 479);
    ws::toFrame(f, 640, 480, float(f.x) + f.w / 2.0f, float(f.y) + f.h / 2.0f, &x, &y);
    EXPECT(x == 320 && y == 240);
    ws::toFrame(f, 640, 480, 0.0f, 0.0f, &x, &y);
    EXPECT(x == 0 && y == 0);
    ws::toFrame(f, 640, 480, float(out.first - 1), float(out.second - 1), &x, &y);
    EXPECT(x == 639 && y == 479);
    int32_t wrong = 0;
    for (int32_t fy = 0; fy < 480; fy += 7)
      for (int32_t fx = 0; fx < 640; fx += 3) {
        float ox = 0, oy = 0;
        ws::toOutput(f, 640, 480, fx, fy, &ox, &oy);
        ws::toFrame(f, 640, 480, ox, oy, &x, &y);
        if (x != fx || y != fy) ++wrong;
      }
    EXPECT(wrong == 0);
  }
}

// mcg.cfg: the resolution line is read, a bad one reported and not taken; saving keeps the other lines, replaces the
// line and drops it when off.
TEST(widescreen_setting_in_mcg_cfg) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MCG_TEST_TMP) + "/widescreen";
  fs::create_directories(dir);
  const std::string path = dir + "/mcg.cfg";
  const ws::Settings saved = ws::settings();
  const bool savedFixes = mcfix::options().bugFixes;
  {
    std::ofstream out(path, std::ios::trunc);
    out << "# mine\nbugfixes = 0\nresolution = 1920x1080\n";
  }
  ws::settings() = {};
  EXPECT(mcfix::readSettings(path));
  EXPECT(ws::settings().width == 1920 && ws::settings().height == 1080 && ws::enabled());
  EXPECT(!mcfix::options().bugFixes);
  EXPECT(ws::readLine("resolution", "12x12") && ws::settings().width == 1920);
  EXPECT(!ws::readLine("bugfixes", "1"));
  ws::settings() = {3840, 2160};
  EXPECT(ws::save(path));
  const auto read = [&] {
    std::ifstream in(path);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
  };
  EXPECT(read() == "# mine\nbugfixes = 0\nresolution = 3840x2160\n");
  ws::settings() = {};
  EXPECT(ws::save(path));
  EXPECT(read() == "# mine\nbugfixes = 0\n");
  EXPECT(mcfix::readSettings(path) && !ws::enabled());
  ws::settings() = saved;
  mcfix::options().bugFixes = savedFixes;
}

// MC1-312: the game's frame for each output: 480 high, as wide as the output's shape (even), or 640 wide for an output
// narrower than 4:3.
TEST(widescreen_frame_size) {
  const auto size = [](int32_t w, int32_t h) {
    int32_t fw = 0, fh = 0;
    ws::frameSize(ws::Settings{w, h}, &fw, &fh);
    return std::to_string(fw) + "x" + std::to_string(fh);
  };
  EXPECT(size(1920, 1080) == "854x480");
  EXPECT(size(1280, 720) == "854x480");
  EXPECT(size(3840, 2160) == "854x480");
  EXPECT(size(2560, 1080) == "1138x480");
  EXPECT(size(1920, 1200) == "768x480");
  EXPECT(size(1280, 960) == "640x480");
  EXPECT(size(1280, 1024) == "640x512");
  EXPECT(size(0, 0) == "640x480");
  // MC1-335: docs/widescreen-missions.md
  const auto rows = [](int32_t w, int32_t h, int32_t r) {
    int32_t fw = 0, fh = 0;
    ws::frameSize(ws::Settings{w, h, false, r}, &fw, &fh);
    return std::to_string(fw) + "x" + std::to_string(fh);
  };
  EXPECT(rows(3840, 2160, 1080) == "1920x1080");
  EXPECT(rows(3840, 2160, 2160) == "3840x2160");
  EXPECT(rows(3440, 1440, 1440) == "3440x1440");
  EXPECT(rows(1920, 1080, 2160) == "1920x1080");
  EXPECT(rows(1920, 1080, 480) == "854x480");
  EXPECT(rows(1280, 1024, 1024) == "640x512");
}

// MC1-312: a test run in the original's view sees camera 1 as 640x480 around the same middle, and the camera is back
// after it; the upgrade's own numbers leave the game's random numbers alone.
TEST(widescreen_original_view_and_own_numbers) {
  alignas(CameraList) static unsigned char room[sizeof(CameraList)];  // never destroyed: its nodes are the heaps'
  static CameraList* const cameras = ::new (room) CameraList;
  static Camera camera;
  static bool added = false;
  camera.id = 1, camera.active = 1;
  camera.width = 854.0f, camera.height = 480.0f, camera.halfWidth = 427.0f, camera.halfHeight = 240.0f;
  if (!added) cameras->add(&camera), added = true;
  CameraList* const saved = cameraList;
  cameraList = cameras;
  const auto seen = [] {
    const double x = 330.0 + camera.halfWidth;  // a point 330 to the right of the middle
    return int32_t(x >= 0.0 && x <= camera.width);
  };
  EXPECT(seen() == 1);
  float during[4] = {};
  EXPECT(ws::originalView([&] {
           during[0] = camera.width, during[1] = camera.height, during[2] = camera.halfWidth, during[3] = camera.halfHeight;
           return seen();
         }) == 0);
  EXPECT(during[0] == 640.0f && during[1] == 480.0f && during[2] == 320.0f && during[3] == 240.0f);
  EXPECT(camera.width == 854.0f && camera.height == 480.0f && camera.halfWidth == 427.0f && camera.halfHeight == 240.0f);
  cameraList = nullptr;
  EXPECT(ws::originalView(seen) == 1);
  cameraList = saved;
  crt_srand(99);
  for (int i = 0; i < 100; i++) {
    const int32_t r = ws::ownRandomNumber(50), d = ws::ownRollDice(50);
    EXPECT(r >= 0 && r < 50 && (d == 0 || d == 1));
  }
  EXPECT(crt::randSeed() == 99);
}

// MC1-321: on by default at the desktop's shape; a 4:3 or taller desktop, an explicit off or an explicit size win;
// off is written to the file so it stays off.
TEST(widescreen_default_follows_the_desktop) {
  ws::Settings s;
  EXPECT(ws::fromDesktop(1920, 1080, s) && s.width == 1920 && s.height == 1080 && !s.off);
  int32_t w = 0, h = 0;
  ws::frameSize(s, &w, &h);
  EXPECT(w == 854 && h == 480);
  s = {};
  EXPECT(ws::fromDesktop(3440, 1440, s));
  ws::frameSize(s, &w, &h);
  EXPECT(w == 1146 && h == 480);
  struct Big {
    int32_t w, h, ww, wh;
  };
  for (const Big& b : {Big{7680, 4320, 3840, 2160}, Big{5120, 2880, 3840, 2160}, Big{7680, 2160, 5120, 1440},
                       Big{6016, 3384, 3840, 2160}, Big{5120, 2160, 5120, 2160}, Big{10240, 1440, 5120, 720}}) {
    s = {};
    EXPECT(ws::fromDesktop(b.w, b.h, s) && s.width == b.ww && s.height == b.wh);
    ws::Settings p;
    EXPECT(ws::parse(ws::text(s), p) && p.width == s.width && p.height == s.height);
  }
  for (const auto& d : {std::pair<int32_t, int32_t>{1024, 768}, {1600, 1200}, {1080, 1920}, {0, 0}}) {
    s = {};
    EXPECT(!ws::fromDesktop(d.first, d.second, s) && !s.off && s.width == 0);
  }
  EXPECT(ws::parse("off", s) && s.off && !ws::fromDesktop(1920, 1080, s) && s.width == 0);
  EXPECT(ws::parse("1280x1024", s) && !ws::fromDesktop(1920, 1080, s) && s.width == 1280);

  namespace fs = std::filesystem;
  const std::string dir = std::string(MCG_TEST_TMP) + "/widescreen_default";
  fs::create_directories(dir);
  const std::string path = dir + "/mcg.cfg";
  const ws::Settings saved = ws::settings();
  { std::ofstream out(path, std::ios::trunc); }
  ws::settings() = {};
  EXPECT(ws::parse("off", ws::settings()) && ws::save(path));
  ws::settings() = {};
  EXPECT(mcfix::readSettings(path) && ws::settings().off && !ws::enabled());
  ws::settings() = saved;
}

TEST(widescreen_vehicle_briefing_preserves_payload_heading) {
  // The vehicle panel has lettering to the left of the cut and a damage diagram to the right.
  std::vector<uint8_t> panel(427 * 111, 0x10);
  for (int y = 8; y < 14; ++y)
    for (int x = 142; x < 216; ++x) panel[y * 427 + x] = 0xe3;
  panel[8 * 427 + 292] = 0xe8;
  for (int extra : {214, 224}) {
    std::vector<uint8_t> out;
    EXPECT(ws::widenPanel("lsbbkv00.tga", panel.data(), 427, 111, extra, out));
    std::vector<uint8_t> expected((427 + extra) * 111, 0x10);
    for (int y = 0; y < 111; ++y)
      for (int x = 0; x < 427; ++x)
        expected[y * (427 + extra) + x + (x < 239 ? 0 : extra)] = panel[y * 427 + x];
    EXPECT(out == expected);
  }
}

// MC1-345: the four screens' backgrounds widened. A picture whose pixel is its own column (low byte) and row (high
// byte, folded) shows where every pixel went: left of the cut unchanged, the new columns the band forward then reversed
// (the mock-ups' recipe, tools/widescreen_screens.py), the rest moved right by the extra. Other names, sizes and an
// extra of 0 are left alone.
TEST(widescreen_panel_background_is_widened_by_its_bands) {
  namespace ws = upgrades::widescreen;
  std::vector<uint8_t> source(640 * 480);
  for (int32_t y = 0; y < 480; ++y)
    for (int32_t x = 0; x < 640; ++x) source[size_t(y) * 640 + x] = uint8_t(x * 7 + y * 13);
  struct Case {
    const char* file;
    std::vector<std::array<int32_t, 5>> bands;  // y0, y1, cut, b0, b1
  };
  const std::vector<Case> cases = {
      {"logart\\lsbbk00.tga", {{0, 16, 420, 380, 410}, {16, 312, 506, 480, 500}, {312, 365, 506, 508, 524}, {365, 480, 450, 405, 420}}},
      {"LSPBK00.TGA", {{0, 16, 420, 380, 410}, {16, 480, 480, 466, 486}}},
      {"lsrbk00.tga", {{0, 16, 420, 380, 410}, {16, 480, 438, 398, 410}}},
      {"Ses_bk00.tga", {{0, 16, 440, 445, 475}, {16, 250, 500, 490, 510}, {250, 480, 424, 421, 428}}},
  };
  for (const int32_t extra : {214, 128}) {
    for (const Case& c : cases) {
      std::vector<uint8_t> out;
      EXPECT(ws::widenPanel(c.file, source.data(), 640, 480, extra, out));
      EXPECT(out.size() == size_t(640 + extra) * 480);
      if (out.size() != size_t(640 + extra) * 480) continue;
      int32_t wrong = 0;
      for (const auto& b : c.bands)
        for (int32_t y = b[0]; y < b[1]; ++y) {
          const uint8_t* from = &source[size_t(y) * 640];
          const uint8_t* to = &out[size_t(y) * (640 + extra)];
          for (int32_t x = 0; x < b[2]; ++x) wrong += to[x] != from[x];
          const int32_t width = b[4] - b[3];
          for (int32_t i = 0; i < extra; ++i) {
            const int32_t k = i % (2 * width);
            wrong += to[b[2] + i] != from[b[3] + (k < width ? k : 2 * width - 1 - k)];
          }
          for (int32_t x = b[2]; x < 640; ++x) wrong += to[x + extra] != from[x];
        }
      EXPECT(wrong == 0);
    }
  }
  // The briefing's unit panels share the cut at 239 but use different 15-column bands.
  std::vector<uint8_t> small(427 * 111);
  for (size_t i = 0; i < small.size(); ++i) small[i] = uint8_t(i * 31 + i / 427);
  struct Panel {
    const char* file;
    int32_t band;
  };
  for (const auto& [file, band] : {Panel{"logart\\lsbbkm00.tga", 194}, Panel{"lsbbkv00.tga", 230}}) {
    std::vector<uint8_t> out;
    EXPECT(ws::widenPanel(file, small.data(), 427, 111, 214, out) && out.size() == size_t(427 + 214) * 111);
    int32_t wrong = 0;
    for (int32_t y = 0; y < 111 && out.size() == size_t(427 + 214) * 111; ++y)
      for (int32_t x = 0; x < 427 + 214; ++x) {
        const int32_t k = (x - 239) % 30;
        const int32_t from = x < 239 ? x : x < 239 + 214 ? band + (k < 15 ? k : 29 - k) : x - 214;
        wrong += out[size_t(y) * 641 + x] != small[size_t(y) * 427 + from];
      }
    EXPECT(wrong == 0);
  }
  // The cards (413x112) and the list pane's picture (412x462, split in two: half the extra at each end).
  struct Run {
    int32_t y0, y1, cut, b0, b1;
  };
  struct Card {
    const char* file;
    int32_t w, h;
    std::vector<Run> runs;
    int32_t cut2, c0, c1;
  };
  const std::vector<Card> cards = {
      {"lspbim00.tga", 413, 112, {{0, 27, 151, 112, 147}, {27, 112, 130, 90, 130}}, -1, 0, 0},
      {"LSPBIP00.tga", 413, 112, {{0, 27, 151, 112, 147}, {27, 112, 148, 141, 148}}, -1, 0, 0},
      {"lspbic00.tga", 413, 112, {{0, 27, 151, 112, 147}, {27, 112, 130, 90, 130}}, -1, 0, 0},
      {"lspbiv00.tga", 413, 112, {{0, 27, 151, 112, 147}, {27, 112, 130, 90, 130}}, -1, 0, 0},
      {"lsrupm00.tga", 413, 112, {{0, 112, 292, 291, 292}}, 390, 389, 390},
      {"lsrupv00.tga", 413, 112, {{0, 112, 245, 236, 262}}, -1, 0, 0},
      {"lsrbk01.tga", 412, 462, {{0, 462, 5, 0, 5}}, 405, 401, 405},
  };
  for (const Card& card : cards) {
    std::vector<uint8_t> picture(size_t(card.w) * card.h);
    for (size_t i = 0; i < picture.size(); ++i) picture[i] = uint8_t(i * 29 + i / card.w * 3);
    for (const int32_t extra : {214, 128}) {
      std::vector<uint8_t> got;
      EXPECT(ws::widenPanel(std::string("logart\\") + card.file, picture.data(), card.w, card.h, extra, got) &&
             got.size() == size_t(card.w + extra) * card.h);
      int32_t wrong = 0;
      for (int32_t y = 0; y < card.h && got.size() == size_t(card.w + extra) * card.h; ++y)
        for (const Run& r : card.runs) {
          if (y < r.y0 || y >= r.y1) continue;
          for (int32_t x = 0; x < card.w + extra; ++x) {
            const auto mirror = [](int32_t i, int32_t b0, int32_t b1) { const int32_t n = b1 - b0, k = i % (2 * n); return b0 + (k < n ? k : 2 * n - 1 - k); };
            int32_t from;
            if (card.cut2 < 0) {
              from = x < r.cut ? x : x < r.cut + extra ? mirror(x - r.cut, r.b0, r.b1) : x - extra;
            } else {
              const int32_t first = extra / 2;
              from = x < r.cut ? x : x < r.cut + first ? mirror(x - r.cut, r.b0, r.b1)
                     : x < card.cut2 + first ? x - first
                     : x < card.cut2 + extra ? mirror(x - card.cut2 - first, card.c0, card.c1) : x - extra;
            }
            wrong += got[size_t(y) * (card.w + extra) + x] != picture[size_t(y) * card.w + from];
          }
        }
      EXPECT(wrong == 0);
    }
  }
  std::vector<uint8_t> out;
  EXPECT(!ws::widenPanel("lsbbkm00.tga", small.data(), 640, 480, 214, out));
  EXPECT(!ws::widenPanel("mm_bkgd.tga", source.data(), 640, 480, 214, out));
  EXPECT(!ws::widenPanel("lsbbk00.tga", source.data(), 640, 480, 0, out));
  EXPECT(!ws::widenPanel("lsbbk00.tga", source.data(), 412, 462, 214, out));
}

// MC1-347: a button or bar made longer: column cut - 1 repeated `extra` times, the columns from cut on moved right.
TEST(widescreen_stretch_columns_repeats_the_column_before_the_cut) {
  namespace ws = upgrades::widescreen;
  const std::vector<uint8_t> in = {1, 2, 3, 4, 5, 6, 7, 8};  // 4 columns, 2 rows
  std::vector<uint8_t> out;
  EXPECT(ws::stretchColumns(in.data(), 4, 2, 3, 2, out));
  EXPECT((out == std::vector<uint8_t>{1, 2, 3, 3, 3, 4, 5, 6, 7, 7, 7, 8}));
  EXPECT(!ws::stretchColumns(in.data(), 4, 2, 3, 0, out));
  EXPECT(!ws::stretchColumns(in.data(), 4, 2, 0, 2, out));
}

// MC1-339: the menu painting's side (tools/widescreen_screens.py recipe_mirror): the last column sits beside the frame's
// first column at 45% brightness, the first at 30%; the title rows (0 to 95) are the frame's first column; below it the
// picture is mirrored (a plain column pair, a flat field stays flat); the copyright rows (444 on) are black.
TEST(widescreen_menu_side_is_the_mirrored_painting_darkened) {
  namespace ws = upgrades::widescreen;
  const int32_t stride = 640;
  std::vector<uint32_t> frame(size_t(stride) * 480, 0x00c8c8c8);  // a flat field
  for (int32_t y = 0; y < 96; ++y) frame[size_t(y) * stride] = 0x00644632;  // the title rows' edge column
  std::vector<uint32_t> out;
  ws::menuSide(frame.data(), stride, out);
  EXPECT(out.size() == size_t(ws::kMenuSide) * 480);
  if (out.size() != size_t(ws::kMenuSide) * 480) return;
  const auto at = [&](int32_t x, int32_t y) { return out[size_t(y) * ws::kMenuSide + x]; };
  const int32_t last = ws::kMenuSide - 1;
  EXPECT(at(last, 200) == (uint32_t(200 * 0.45f) << 16 | uint32_t(200 * 0.45f) << 8 | uint32_t(200 * 0.45f)));  // 90 each
  EXPECT(at(0, 200) == (uint32_t(200 * 0.30f) << 16 | uint32_t(200 * 0.30f) << 8 | uint32_t(200 * 0.30f)));    // 60 each
  EXPECT(at(last, 10) == (uint32_t(100 * 0.45f) << 16 | uint32_t(70 * 0.45f) << 8 | uint32_t(50 * 0.45f)));    // the edge column
  EXPECT(at(0, 95) == (uint32_t(100 * 0.30f) << 16 | uint32_t(70 * 0.30f) << 8 | uint32_t(50 * 0.30f)));
  EXPECT(at(50, 443) != 0 && at(50, 444) == 0 && at(0, 479) == 0);
  // mirrored: a picture that varies along x ends, at the seam, with the frame's first column
  for (int32_t y = 96; y < 480; ++y)
    for (int32_t x = 0; x < ws::kMenuSide; ++x) frame[size_t(y) * stride + x] = x < 40 ? 0x00ffffff : 0;
  ws::menuSide(frame.data(), stride, out);
  EXPECT(at(last, 200) > at(0, 200) && (at(last, 200) & 255) > 60);  // the lit columns are beside the seam, blurred
  EXPECT((at(0, 200) & 255) < (at(last, 200) & 255) / 2);
}

// MC1-339: the menu's side is made from the background art when it is loaded, not from the frame (which holds the pointer):
// only mm_bkgd.tga at 640x480 with the upgrade on; its colors are the colormap's (blue, green, red order, 6 bits a channel).
TEST(widescreen_menu_painting_is_made_from_the_background_art) {
  namespace ws = upgrades::widescreen;
  const ws::Settings saved = ws::settings();
  ws::settings() = {1920, 1080};
  std::vector<uint8_t> pixels(640 * 480, 1), colormap(768, 0);
  colormap[3] = 0x40, colormap[4] = 0x20, colormap[5] = 0x80;  // index 1: blue 0x40, green 0x20, red 0x80
  const uint32_t before = ws::menuPaintingGeneration();
  EXPECT(!ws::menuPaintingFrom("art\\other.tga", pixels.data(), colormap.data(), 640, 480));
  EXPECT(!ws::menuPaintingFrom("mm_bkgd.tga", pixels.data(), colormap.data(), 640, 400));
  EXPECT(ws::menuPaintingGeneration() == before);
  EXPECT(ws::menuPaintingFrom("art\\MM_BKGD.TGA", pixels.data(), colormap.data(), 640, 480));
  EXPECT(ws::menuPaintingGeneration() == before + 1 && ws::menuPainting().size() == size_t(ws::kMenuSide) * 480);
  if (ws::menuPainting().size() == size_t(ws::kMenuSide) * 480) {
    // title row 10 at the seam: the picture's color (red 0x80, green 0x20, blue 0x40) at 45%
    const uint32_t px = ws::menuPainting()[size_t(10) * ws::kMenuSide + ws::kMenuSide - 1];
    EXPECT(px == (uint32_t(0x80 * 0.45f) << 16 | uint32_t(0x20 * 0.45f) << 8 | uint32_t(0x40 * 0.45f)));
  }
  ws::settings() = {};
  ws::settings().off = true;
  EXPECT(!ws::menuPaintingFrom("mm_bkgd.tga", pixels.data(), colormap.data(), 640, 480));
  ws::settings() = saved;
}

// MC1-356: the pane's round crest (lsrbk01.tga, 390 columns by 390 rows at 11,34 in the original, on the background color 16)
// stays round and centered in the wider pane: the new columns go in left and right of it (half each), never through it. The
// picture is made here with the crest as a disc; its box in the widened picture is the original's, shifted half the extra.
TEST(widescreen_crest_stays_round_in_the_widened_pane) {
  namespace ws = upgrades::widescreen;
  const int32_t w = 412, h = 462;
  std::vector<uint8_t> picture(size_t(w) * h, 16);
  for (int32_t y = 0; y < h; ++y)
    for (int32_t x = 0; x < w; ++x) {
      const double dx = x - 205.5, dy = y - 228.5;
      if (dx * dx + dy * dy <= 195.0 * 195.0) picture[size_t(y) * w + x] = uint8_t(100 + (x + y) % 50);
    }
  const auto box = [&](const std::vector<uint8_t>& pixels, int32_t width, int32_t* x0, int32_t* y0, int32_t* x1, int32_t* y1) {
    *x0 = width, *y0 = h, *x1 = *y1 = -1;
    for (int32_t y = 0; y < h; ++y)
      for (int32_t x = 0; x < width; ++x)
        if (pixels[size_t(y) * width + x] != 16) *x0 = std::min(*x0, x), *x1 = std::max(*x1, x), *y0 = std::min(*y0, y), *y1 = std::max(*y1, y);
  };
  int32_t ox0, oy0, ox1, oy1;
  box(picture, w, &ox0, &oy0, &ox1, &oy1);
  EXPECT(ox1 - ox0 + 1 == oy1 - oy0 + 1 && ox1 - ox0 + 1 >= 389);
  for (const int32_t extra : {214, 128, 64}) {
    std::vector<uint8_t> wide;
    EXPECT(ws::widenPanel("logart\\lsrbk01.tga", picture.data(), w, h, extra, wide) && wide.size() == size_t(w + extra) * h);
    if (wide.size() != size_t(w + extra) * h) continue;
    int32_t x0, y0, x1, y1;
    box(wide, w + extra, &x0, &y0, &x1, &y1);
    EXPECT(x1 - x0 == ox1 - ox0 && y1 - y0 == oy1 - oy0);          // as wide and as tall as the original: still round
    EXPECT(x0 == ox0 + extra / 2 && y0 == oy0);                     // centered in the wider pane
    int32_t wrong = 0;                                              // and the same picture, every row
    for (int32_t y = 0; y < h; ++y)
      for (int32_t x = ox0; x <= ox1; ++x) wrong += wide[size_t(y) * (w + extra) + x + extra / 2] != picture[size_t(y) * w + x];
    EXPECT(wrong == 0);
  }
}
