// The widescreen upgrade's setting and its arithmetic (src/upgrades/widescreen, docs/widescreen.md): ours, not the
// original's.
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "check.h"
#include "fixes/fixes.h"
#include "upgrades/widescreen/widescreen.h"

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
