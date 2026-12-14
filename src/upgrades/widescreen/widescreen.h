#pragma once
// UPGRADE (widescreen): docs/widescreen.md
#include <cstdint>
#include <string>

namespace upgrades::widescreen {

constexpr bool kDefaultOn = true;
constexpr int32_t kScreenColumns = 854;  // the most columns the menu, briefing and logistics screens show (16:9 at 480 rows)

struct Settings {
  int32_t width = 0;
  int32_t height = 0;
  bool off = false;
};
Settings& settings();
bool enabled();
bool fromDesktop(int32_t desktopW, int32_t desktopH, Settings& out);

bool parse(const std::string& text, Settings& out);
std::string text(const Settings& s);

bool readLine(const std::string& name, const std::string& value);
bool save(const std::string& path);
bool save(const std::string& path, const Settings& s);

void frameSize(const Settings& s, int32_t* w, int32_t* h);
bool (*&wholeFrameView())();
bool wholeFrameShown();

bool beyondOriginal(int32_t x, int32_t y);
int ownRand();

struct Fit {
  int32_t x = 0, y = 0, w = 0, h = 0;
  bool integer = true;
  int32_t upscale = 1;
};
Fit fit(int32_t outW, int32_t outH, int32_t frameW, int32_t frameH);

void toFrame(const Fit& f, int32_t frameW, int32_t frameH, float outX, float outY, int32_t* x, int32_t* y);
void toOutput(const Fit& f, int32_t frameW, int32_t frameH, int32_t x, int32_t y, float* outX, float* outY);

}  // namespace upgrades::widescreen
