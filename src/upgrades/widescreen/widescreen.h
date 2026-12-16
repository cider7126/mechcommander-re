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
  int32_t rows = 0;  // UPGRADE (widescreen): docs/widescreen-missions.md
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

// MC1-339: the menu painting (docs/widescreen-screens.md). The nine menu screens are one painting at 640x480 with a panel on it:
// the columns beside it are made from its own left kMenuSide columns, mirrored, blurred and darkened.
constexpr int32_t kMenuSide = 107;
bool (*&menuScreenView())();
bool menuScreenUp();
// MC1-425: the screen the GUI last drew into the frame (UpdateDisplay), which the views ask about: between a screen
// change and the new screen's first draw (a load, the palette fade) the frame still holds the old one.
// `loading`: the draw was a scenario's load (UpdateDisplay's noise or connecting bar, scninit), across the whole frame.
void (*&screenDrawnView())(bool loading);
void screenDrawn(bool loading);
// `frame` is the 640x480 screen as 0x00RRGGBB pixels `stride` apart; `out` becomes kMenuSide x 480: its last column sits beside the
// frame's first column (the left side; the right side is it flipped).
void menuSide(const uint32_t* frame, int32_t stride, std::vector<uint32_t>& out);
// The side made from the menu's background art when it is loaded (lPort::init), not from the frame, which holds the pointer and
// whatever else is drawn: empty until then; the generation counts the changes.
std::vector<uint32_t>& menuPainting();
uint32_t& menuPaintingGeneration();
// `name` is a background's file; true for the one the menu screens share (mm_bkgd.tga). It makes the side from its 8-bit pixels and
// its palette (the TGA's 0x12 colormap, 6 bits a channel as the game's palette is).
bool menuPaintingFrom(const std::string& name, const uint8_t* pixels, const uint8_t* colormap, int32_t w, int32_t h);

// A picture made `extra` columns wider: column cut - 1 repeated at cut (a button or a bar made longer; MC1-347).
bool stretchColumns(const uint8_t* source, int32_t w, int32_t h, int32_t cut, int32_t extra, std::vector<uint8_t>& out);

// MC1-331: docs/widescreen.md
struct Shown {
  int32_t x = 0, y = 0, w = 0, h = 0;
};
bool (*&movieView())(Shown* movie);
bool movieShown(Shown* movie);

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
