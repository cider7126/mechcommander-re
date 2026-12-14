#pragma once
// UPGRADE (widescreen): docs/widescreen.md
#include <cstdint>
#include <string>
#include <vector>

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

// MC1-345: the briefing, purchasing, mech bay and lobby screens widened (docs/widescreen-screens.md, variant B).
// The columns added to each of the four: the shown columns (at most kScreenColumns) less the screen's 640, 0 when off.
int32_t panelExtra();
void setPanelExtra(int32_t extra);  // -1 returns to the settings' value
// True while one of the four screens is on the screen: the window then shows its 640 + panelExtra() columns whole.
bool (*&panelScreenView())();
bool panelScreenUp();
// A screen's background widened: `source` is w x h 8-bit pixels; `out` becomes (w + extra) x h. False for a file that
// is none of the four.
bool widenPanel(const std::string& file, const uint8_t* source, int32_t w, int32_t h, int32_t extra, std::vector<uint8_t>& out);

// A picture made `extra` columns wider: column cut - 1 repeated at cut (a button or a bar made longer; MC1-347).
bool stretchColumns(const uint8_t* source, int32_t w, int32_t h, int32_t cut, int32_t extra, std::vector<uint8_t>& out);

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
