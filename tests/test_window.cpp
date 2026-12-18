// The program as a player starts it, on SDL's dummy video and audio (CTest sets them; set here too for a run outside
// CTest, so no window shows and nothing plays): docs/shell.md.
#include <SDL3/SDL.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <iterator>
#include <map>
#include <cmath>
#include <utility>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <vector>

#include "Camera/camera.h"
#include "Color/Color.h"
#include "GameOS/soundrenderer.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Object/objblck.h"
#include "Object/elemntl.h"
#include "Object/turret.h"
#include "Object/warrior.h"
#include "Lib/ffile.h"
#include "Lib/writefolder.h"
#include "LinkUp/sessionmanager.h"
#include "Smacker/smacker.h"
#include "Vfx/canvas.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "check.h"
#include "crt/clock.h"
#include "frontend/sdl/app.h"
#include "frontend/sdl/audio_sdl.h"
#include "frontend/sdl/display_sdl.h"
#include "frontend/sdl/kit_menu.h"
#include "network/multplyr.h"
#include "upgrades/cursor/cursor.h"
#include "upgrades/filter/filter.h"
#include "upgrades/screen/screen.h"
#include "upgrades/widescreen/widescreen.h"
#include "gui/aanim.h"
#include "gui/abutton.h"
#include "gui/afont.h"
#include "gui/alistbox.h"
#include "gui/aport.h"
#include "gui/ascroll.h"
#include "gui/asystem.h"
#include "gui/atextbox.h"
#include "gui/awindow.h"
#include "gui/events.h"
#include "gui/debugstart.h"
#include "gui/mouse.h"
#include "gui/winput.h"
#include "gui/scrlpane.h"
#include "logistics/lport.h"
#include "HonorB.h"
#include "abl/abldbug.h"
#include "main.h"
#include "mission/mission.h"
#include "logistics/logistics.h"
#include "mission/scenario.h"
#include "Object/gameobj.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "crt/rand.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "Vfx/canvas.h"
#include "upgrades/fullcolor/fullcolor.h"

namespace {

namespace fs = std::filesystem;
const char* const kGif = "data\\palette\\palettex.gif";  // the game's one full-screen GIF (MISC.FST)

void headless() {
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
  SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
  upgrades::filter::kind() = upgrades::filter::Kind::none;  // the tests that read the shown picture compare it with the game's frame
}

std::string install() { return std::string(MCG_GAME_DIR) + "/install"; }

std::vector<uint8_t> readAll(const std::string& name) {
  std::ifstream in(name, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// What the screen should hold: the GIF drawn at the top left of a 640x480 screen wiped to 0, its colors (6-bit),
// and the game palette (6-bit) the screenshot's colors come from. Read here, apart from the program.
struct Expected {
  std::vector<uint8_t> pixels = std::vector<uint8_t>(640 * 480, 0);
  uint8_t gifColors[0x300] = {};
  std::vector<uint8_t> gamePalette;
};

Expected expected() {
  Expected e;
  const fs::path before = fs::current_path();
  fs::current_path(install());
  openFastFiles();
  systemHeap = new UserHeap;
  systemHeap->init(0x100000, "SystemHeap");
  {
    File f;
    EXPECT(f.open(kGif, READ, 50) == 0);
    std::vector<uint8_t> gif(f.fileSize());
    f.read(gif.data(), uint32_t(gif.size()));
    f.close();
    std::vector<uint8_t> work(0x502e);
    WINDOW w{e.pixels.data(), 639, 479, nullptr, nullptr};
    PANE p{&w, 0, 0, 639, 479};
    VFX_GIF_draw(&p, gif.data(), work.data(), uint32_t(gif.size()));
    VFX_GIF_palette(gif.data(), e.gifColors, uint32_t(gif.size()));
    Palette palette;
    palette.init();
    std::strcpy(palettePath, "data\\palette\\");
    EXPECT(palette.init("palette") == 0);
    e.gamePalette.assign(palette.rgb, palette.rgb + palette.numColors * 3);
    palette.destroy();
  }
  systemHeap->destroy();
  delete systemHeap;
  systemHeap = nullptr;
  FastFileFini();
  numFastFiles = maxFastFiles = 0;
  fs::current_path(before);
  return e;
}

// The picture with the game's arrow (cursors.pak's first packet, shape 0) drawn at x, y, as the frame shows it.
std::vector<uint8_t> withCursor(std::vector<uint8_t> pixels, int32_t x, int32_t y) {
  const std::vector<uint8_t> pak = readAll(install() + "/data/sprites/CURSORS.PAK");
  EXPECT(pak.size() > 16);
  if (pak.size() <= 16) return pixels;
  const auto u32 = [&](size_t at) { return uint32_t(pak[at] | pak[at + 1] << 8 | pak[at + 2] << 16 | uint32_t(pak[at + 3]) << 24); };
  const uint32_t start = u32(8) & 0x1fffffff, end = u32(12) & 0x1fffffff;  // stored raw (docs/packetfile.md)
  std::vector<uint8_t> arrow(pak.begin() + start, pak.begin() + end);
  sprites::registerTable(arrow.data(), arrow.size());
  WINDOW w{pixels.data(), 639, 479, nullptr, nullptr};
  PANE p{&w, 0, 0, 639, 479};
  AG_shape_draw(&p, arrow.data(), 0, x, y);
  sprites::forgetTable(arrow.data());
  return pixels;
}

}  // namespace

// mcg's debug start: the program starts in the game's folder, opens its 640x480 window, shows the GIF with its colors,
// takes a screenshot through writeTGA8Bit at frame 2 into the write folder, and quits by itself after 4 frames. The
// screenshot is the expected picture with the game palette's colors (the original's screenshots always take those).
TEST(mcg_shows_a_picture_and_screenshots) {
  headless();
  const Expected want = expected();
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_shows";
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = dir;
  o.showGif = kGif;
  o.frames = 4;
  o.screenshotFrame = 2;
  EXPECT(sdlfe::run_app(o) == 0);
  EXPECT(SDL_WasInit(0) == 0);  // everything shut down again
  EXPECT(fs::exists(dir + "/scrn0001.tga"));
  EXPECT(!fs::exists(dir + "/scrn0002.tga"));
  const std::vector<uint8_t> tga = readAll(dir + "/scrn0001.tga");
  EXPECT(tga.size() == 18 + 768 + 640 * 480);
  if (tga.size() != 18 + 768 + 640 * 480) return;
  EXPECT(tga[1] == 1 && tga[2] == 1 && tga[16] == 8);  // color-mapped, 8 bits
  EXPECT((tga[12] | tga[13] << 8) == 640 && (tga[14] | tga[15] << 8) == 480);
  int colorsWrong = 0, pixelsWrong = 0;
  for (int i = 0; i < 256; ++i) {
    const auto c = [&](int k) { return size_t(i * 3 + k) < want.gamePalette.size() ? want.gamePalette[i * 3 + k] : 0; };
    if (tga[18 + i * 3] != uint8_t(c(2) << 2) || tga[19 + i * 3] != uint8_t(c(1) << 2) ||
        tga[20 + i * 3] != uint8_t(c(0) << 2))
      ++colorsWrong;
  }
  for (size_t i = 0; i < want.pixels.size(); ++i) pixelsWrong += tga[18 + 768 + i] != want.pixels[i];
  EXPECT(colorsWrong == 0);
  EXPECT(pixelsWrong == 0);
}

// The screen as the window shows it, frame by frame: the picture from the first frame, and its colors once the
// palette activatePalette held goes up after that frame (colors 10..245; 0..9 and 246..255 stay Windows' own).
TEST(mcg_screen_and_its_colors) {
  headless();
  const Expected want = expected();
  static std::vector<std::vector<uint8_t>> frames, colors;
  frames.clear();
  colors.clear();
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_screen";
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  static void (*sdlPresent)(const uint8_t*, int32_t, int32_t, const uint8_t*) = nullptr;
  sdlPresent = display.present;
  display.present = [](const uint8_t* pixels, int32_t w, int32_t h, const uint8_t* c) {
    frames.emplace_back(pixels, pixels + size_t(w) * size_t(h));
    colors.emplace_back(c, c + 1024);
    sdlPresent(pixels, w, h, c);
  };
  DebugStart d;
  d.gif = kGif;
  d.frames = 3;
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  // Start's own frame, the fade's steps, then the run's: the last is the picture with the GIF's colors, and the
  // game's arrow where the mouse is (the top left: it never moved).
  EXPECT(frames.size() >= 4);
  if (frames.empty()) return;
  EXPECT(frames.back() == withCursor(want.pixels, 0, 0));
  EXPECT(frames.back() != want.pixels);
  const std::vector<uint8_t>& last = colors.back();
  static const uint8_t windows[20][3] = {
      {0, 0, 0},       {128, 0, 0},     {0, 128, 0},     {128, 128, 0},   {0, 0, 128},
      {128, 0, 128},   {0, 128, 128},   {192, 192, 192}, {192, 220, 192}, {166, 202, 240},
      {255, 251, 240}, {160, 160, 164}, {128, 128, 128}, {255, 0, 0},     {0, 255, 0},
      {255, 255, 0},   {0, 0, 255},     {255, 0, 255},   {0, 255, 255},   {255, 255, 255},
  };
  int wrong = 0;
  for (int i = 0; i < 256; ++i) {
    uint8_t r, g, b;
    if (i >= 10 && i < 246) {
      r = uint8_t(want.gifColors[i * 3] << 2), g = uint8_t(want.gifColors[i * 3 + 1] << 2),
      b = uint8_t(want.gifColors[i * 3 + 2] << 2);
    } else {
      const uint8_t* s = windows[i < 10 ? i : i - 236];
      r = s[0], g = s[1], b = s[2];
    }
    wrong += last[i * 4] != b || last[i * 4 + 1] != g || last[i * 4 + 2] != r;
  }
  EXPECT(wrong == 0);
}

// The game's own command line reaches ParseCommandLine: "-mission 12" sets the mission number.
TEST(mcg_passes_the_game_its_command_line) {
  headless();
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = std::string(MCG_TEST_TMP) + "/mcg_line";
  o.frames = 1;
  o.showWindow = true;  // the debug start: the command line is the point here, not the mission
  o.commandLine = "-mission 12";
  shell.globalGameSegment = 0;
  EXPECT(sdlfe::run_app(o) == 0);
  EXPECT(shell.globalGameSegment == 12);
  shell.globalGameSegment = 0;
}

// The keys as Windows names them, from SDL's: virtual-key code, scan code (set 1), extended.
TEST(sdl_windows_keys) {
  struct Want {
    SDL_Scancode sdl;
    uint8_t vk, scan;
    bool extended;
  };
  const Want want[] = {
      {SDL_SCANCODE_A, 'A', 0x1e, false},       {SDL_SCANCODE_Z, 'Z', 0x2c, false},
      {SDL_SCANCODE_Q, 'Q', 0x10, false},       {SDL_SCANCODE_M, 'M', 0x32, false},
      {SDL_SCANCODE_1, '1', 0x02, false},       {SDL_SCANCODE_9, '9', 0x0a, false},
      {SDL_SCANCODE_0, '0', 0x0b, false},       {SDL_SCANCODE_F1, 0x70, 0x3b, false},
      {SDL_SCANCODE_F10, 0x79, 0x44, false},    {SDL_SCANCODE_F11, 0x7a, 0x57, false},
      {SDL_SCANCODE_F12, 0x7b, 0x58, false},    {SDL_SCANCODE_RETURN, 0x0d, 0x1c, false},
      {SDL_SCANCODE_KP_ENTER, 0x0d, 0x1c, true}, {SDL_SCANCODE_ESCAPE, 0x1b, 0x01, false},
      {SDL_SCANCODE_PAUSE, 0x13, 0x45, false},  {SDL_SCANCODE_LEFT, 0x25, 0x4b, true},
      {SDL_SCANCODE_UP, 0x26, 0x48, true},      {SDL_SCANCODE_DELETE, 0x2e, 0x53, true},
      {SDL_SCANCODE_KP_7, 0x67, 0x47, false},   {SDL_SCANCODE_KP_0, 0x60, 0x52, false},
      {SDL_SCANCODE_LCTRL, 0x11, 0x1d, false},  {SDL_SCANCODE_RCTRL, 0x11, 0x1d, true},
      {SDL_SCANCODE_LALT, 0x12, 0x38, false},   {SDL_SCANCODE_RALT, 0x12, 0x38, true},
      {SDL_SCANCODE_RSHIFT, 0x10, 0x36, false}, {SDL_SCANCODE_GRAVE, 0xc0, 0x29, false},
  };
  for (const Want& w : want) {
    uint8_t vk = 0, scan = 0;
    bool extended = !w.extended;
    EXPECT(sdlfe::windowsKey(int32_t(w.sdl), &vk, &scan, &extended));
    EXPECT(vk == w.vk && scan == w.scan && extended == w.extended);
  }
  // Every letter its own scan code; keys the game never saw: none.
  bool seen[256] = {};
  for (int sc = SDL_SCANCODE_A; sc <= SDL_SCANCODE_Z; ++sc) {
    uint8_t vk, scan;
    bool extended;
    EXPECT(sdlfe::windowsKey(sc, &vk, &scan, &extended));
    EXPECT(!seen[scan]);
    seen[scan] = true;
  }
  uint8_t vk, scan;
  bool extended;
  EXPECT(!sdlfe::windowsKey(SDL_SCANCODE_APPLICATION, &vk, &scan, &extended));
  EXPECT(!sdlfe::windowsKey(SDL_SCANCODE_LGUI, &vk, &scan, &extended));
}

// SDL's input in, the game's events out: the mouse moved, its buttons (one pressed and let go between two frames),
// a key with its character; each event the game's objects would get, as the debug start logs them (events.log), and
// the game's arrow drawn where the mouse went in the frame shown.
TEST(sdl_input_becomes_the_games_events) {
  headless();
  const Expected want = expected();
  static std::vector<uint8_t> last;
  last.clear();
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/sdl_input";
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  static void (*sdlPresent)(const uint8_t*, int32_t, int32_t, const uint8_t*) = nullptr;
  sdlPresent = display.present;
  display.present = [](const uint8_t* pixels, int32_t w, int32_t h, const uint8_t* c) {
    last.assign(pixels, pixels + size_t(w) * size_t(h));
    sdlPresent(pixels, w, h, c);
  };
  DebugStart d;
  d.gif = kGif;
  d.frames = 12;
  d.logEvents = true;
  d.eachFrame = [](int32_t frame) {
    SDL_Event e{};
    SDL_Window* window = SDL_GetKeyboardFocus();
    if (!window) {
      int n = 0;
      SDL_Window** all = SDL_GetWindows(&n);
      if (all && n > 0) window = all[0];
      SDL_free(all);
    }
    const SDL_WindowID id = window ? SDL_GetWindowID(window) : 0;
    const auto button = [&](uint8_t which, bool down) {
      SDL_Event b{};
      b.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
      b.button.windowID = id;
      b.button.button = which;
      b.button.down = down;
      b.button.clicks = 1;
      b.button.x = 200;
      b.button.y = 150;
      SDL_PushEvent(&b);
    };
    const auto key = [&](SDL_Scancode sc, bool down) {
      SDL_Event k{};
      k.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
      k.key.windowID = id;
      k.key.scancode = sc;
      k.key.down = down;
      SDL_PushEvent(&k);
    };
    if (frame == 2) {
      e.type = SDL_EVENT_MOUSE_MOTION;
      e.motion.windowID = id;
      e.motion.x = 200;
      e.motion.y = 150;
      SDL_PushEvent(&e);
    } else if (frame == 4) {
      button(SDL_BUTTON_LEFT, true);
    } else if (frame == 6) {
      button(SDL_BUTTON_LEFT, false);
    } else if (frame == 7) {
      key(SDL_SCANCODE_A, true);
      e.type = SDL_EVENT_TEXT_INPUT;
      e.text.windowID = id;
      e.text.text = "a";
      SDL_PushEvent(&e);
      key(SDL_SCANCODE_A, false);
    } else if (frame == 8) {
      button(SDL_BUTTON_RIGHT, true);  // down and up between two of the game's polls
      button(SDL_BUTTON_RIGHT, false);
    }
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  // The events, in order: type, key, x, y, left, right, scan.
  struct Got {
    int type, key, x, y, left, right, scan;
  };
  std::vector<Got> got;
  std::ifstream in(dir + "/events.log");
  std::string text;
  while (std::getline(in, text)) {
    Got g{};
    int frame, alt, ctrl, shift;
    unsigned wParam;
    if (std::sscanf(text.c_str(), "%d type %d key %d x %d y %d left %d right %d alt %d ctrl %d shift %d scan %d wParam %u",
                    &frame, &g.type, &g.key, &g.x, &g.y, &g.left, &g.right, &alt, &ctrl, &shift, &g.scan,
                    &wParam) == 12)
      got.push_back(g);
  }
  const auto find = [&](size_t from, int type) {
    for (size_t i = from; i < got.size(); ++i)
      if (got[i].type == type) return i;
    return got.size();
  };
  const size_t move = find(0, 7);
  EXPECT(move < got.size() && got[move].x == 0 && got[move].y == 0);  // where the cursor starts
  const size_t moved = find(move + 1, 7);
  EXPECT(moved < got.size() && got[moved].x == 200 && got[moved].y == 150);
  const size_t left = find(0, 1), leftUp = find(0, 4);
  EXPECT(left < got.size() && got[left].left == 255 && got[left].x == 200 && got[left].y == 150);
  EXPECT(leftUp < got.size() && left < leftUp && got[leftUp].left == 0);
  const size_t keyDown = find(0, 9), character = find(0, 10), keyUp = find(0, 8);
  EXPECT(keyDown < got.size() && got[keyDown].key == 'A' && got[keyDown].scan == 0x1e);
  EXPECT(character < got.size() && got[character].key == 'a' && keyDown < character);
  EXPECT(keyUp < got.size() && got[keyUp].key == 'A' && character < keyUp);
  const size_t right = find(0, 3), rightUp = find(0, 6);
  EXPECT(right < got.size() && got[right].right == 255 && leftUp < right);
  EXPECT(rightUp < got.size() && right < rightUp);
  EXPECT(find(0, 2) == got.size() && find(0, 5) == got.size());  // no other types
  // The frame shown last: the picture with the arrow at 200, 150, nothing left where it was.
  EXPECT(last == withCursor(want.pixels, 200, 150));
}

// The interface's fonts (MC1-40): start loads the 26 (each the file's bytes, in its place in the table by color and
// size; the drop fonts small and medium only; systemFont the grey); the debug start's window shows over the picture,
// framed (its outline 0x10, the light and dark lines in from it), filled with 0x16 and a line of text in each of its
// 13 rows; stop frees the fonts and clears their globals, the table keeping its old pointers (as the original's).
TEST(mcg_loads_the_interface_fonts_and_shows_a_window) {
  headless();
  const Expected want = expected();
  static bool fontsChecked = false;
  static int fontsWrong = 0;
  fontsChecked = false;
  fontsWrong = 0;
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_window";
  fs::remove_all(dir);
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  DebugStart d;
  d.gif = kGif;
  d.frames = 4;
  d.screenshotFrame = 2;
  d.window = true;
  shell.shotNum = 0;  // the screenshots are counted for the process (the original's): this one is scrn0001
  d.eachFrame = [](int32_t frame) {
    if (frame != 1) return;
    fontsChecked = true;
    static const char* const kNames[10] = {"blkfnt", "red", "yellow", "green", "blue",
                                           "gryfnt", "white", "dim", "yelldrp", "bluedrp"};
    aFont* const named[3][10] = {
        {guiFonts.blackFont, guiFonts.redFont, guiFonts.yellowFont, guiFonts.greenFont, guiFonts.blueFont,
         guiFonts.greyFont, guiFonts.whiteFont, guiFonts.dimFont, guiFonts.yellowDropFont, guiFonts.blueDropFont},
        {guiFonts.medBlackFont, guiFonts.medRedFont, guiFonts.medYellowFont, guiFonts.medGreenFont,
         guiFonts.medBlueFont, guiFonts.medGreyFont, guiFonts.medWhiteFont, guiFonts.medDimFont,
         guiFonts.yellowDropFont, guiFonts.blueDropFont},
        {guiFonts.lgBlackFont, guiFonts.lgRedFont, guiFonts.lgYellowFont, guiFonts.lgGreenFont, guiFonts.lgBlueFont,
         guiFonts.lgGreyFont, guiFonts.lgWhiteFont, guiFonts.lgDimFont, nullptr, nullptr}};
    for (int size = 0; size < 3; ++size)
      for (int c = 0; c < 10; ++c) {
        aFont* f = guiFonts.fonts[c][size];
        if (f != named[size][c]) ++fontsWrong;
        if (!f) continue;
        const std::string file = std::string("data\\fonts\\") + kNames[c] +
                                 (c >= 8 ? "" : size == 1 ? "10" : size == 2 ? "12" : "") + ".fnt";
        File in;
        if (in.open(file.c_str(), READ, 50) != 0) {
          ++fontsWrong;
          continue;
        }
        std::vector<uint8_t> bytes(in.fileSize());
        in.read(bytes.data(), uint32_t(bytes.size()));
        in.close();
        if (!f->data || std::memcmp(f->data, bytes.data(), bytes.size()) != 0) ++fontsWrong;
        for (int k = 0; k < 256; ++k) fontsWrong += f->colors[k] != k;
      }
    if (guiFonts.systemFont != guiFonts.greyFont || !guiFonts.greyFont) ++fontsWrong;
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  EXPECT(fontsChecked);
  EXPECT(fontsWrong == 0);
  // Freed: the globals cleared, the table as it was.
  EXPECT(!guiFonts.blackFont && !guiFonts.systemFont && !guiFonts.lgDimFont && !guiFonts.blueDropFont);
  EXPECT(guiFonts.fonts[0][0] != nullptr && guiFonts.fonts[7][2] != nullptr && guiFonts.fonts[8][2] == nullptr);
  const std::vector<uint8_t> tga = readAll(dir + "/scrn0001.tga");
  EXPECT(tga.size() == 18 + 768 + 640 * 480);
  if (tga.size() != 18 + 768 + 640 * 480) return;
  const uint8_t* px = tga.data() + 18 + 768;
  const auto at = [&](int x, int y) { return px[y * 640 + x]; };
  const int x0 = 120, y0 = 90, x1 = 519, y1 = 389;  // the window: 400 by 300 at 120, 90
  int outside = 0;
  for (int y = 0; y < 480; ++y)
    for (int x = 0; x < 640; ++x)
      if ((x < x0 || x > x1 || y < y0 || y > y1) && at(x, y) != want.pixels[size_t(y) * 640 + size_t(x)]) ++outside;
  EXPECT(outside == 0);
  EXPECT(at(x0, y0) == 0x10 && at(x1, y0) == 0x10 && at(x0, y1) == 0x10 && at(x1, y1) == 0x10);
  EXPECT(at(x0 + 1, y0 + 1) == 0xc && at(x0 + 2, y0 + 2) == 0xa);      // light, top left
  EXPECT(at(x1 - 1, y1 - 1) == 4 && at(x1 - 2, y1 - 2) == 6);          // dark, bottom right
  EXPECT(at(x0 + 300, y1 - 10) == 0x16 && at(x1 - 10, y0 + 200) == 0x16);  // filled
  // Each line of text: some pixel in its rows that isn't the fill.
  int rowsTop = y0 + 8, linesSeen = 0;
  const int heights[13] = {8, 8, 8, 8, 8, 8, 8, 7, 8, 8, 8, 10, 12};  // the fonts' rows (docs/fonts.md)
  for (int k = 0; k < 13; ++k) {
    bool seen = false;
    for (int y = rowsTop; y < rowsTop + heights[k] && !seen; ++y)
      for (int x = x0 + 10; x < x0 + 300 && !seen; ++x) seen = at(x, y) != 0x16;
    linesSeen += seen;
    rowsTop += heights[k] + 2;
  }
  EXPECT(linesSeen == 13);
}

// The interface's widgets on the screen (MC1-64), over the debug start's picture: a scroll bar (100 high, its
// maximum 100), a title window with its title, and a button showing art.pak's close picture. The scroll tab
// dragged with SDL's mouse: pressed off its middle, the system's cursor goes to the middle (SetCursorPos, through
// the display) and the tab takes the mouse; moved to 216, the bar's position follows (63: 100 times the cursor's 116
// into the bar over 182); let go, the mouse freed. The screenshot shows each widget where it is.
TEST(mcg_shows_the_interface_widgets) {
  headless();
  static aScrollBar* bar = nullptr;
  static aTitleWindow* window = nullptr;
  static aButton* button = nullptr;
  static std::vector<uint8_t> picture;
  static int32_t pictureW = 0, pictureH = 0;
  static float warpedX = -1, warpedY = -1;
  static bool tabGrabbed = false, freed = false;
  static int32_t position = -1;
  picture.clear();
  warpedX = warpedY = -1;
  tabGrabbed = freed = false;
  position = -1;
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_widgets";
  fs::remove_all(dir);
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  DebugStart d;
  d.gif = kGif;
  d.frames = 16;
  d.screenshotFrame = 14;
  shell.shotNum = 0;  // counted for the process: this one is scrn0001
  d.eachFrame = [](int32_t frame) {
    SDL_Window* sdlWindow = SDL_GetKeyboardFocus();
    if (!sdlWindow) {
      int n = 0;
      SDL_Window** all = SDL_GetWindows(&n);
      if (all && n > 0) sdlWindow = all[0];
      SDL_free(all);
    }
    const SDL_WindowID id = sdlWindow ? SDL_GetWindowID(sdlWindow) : 0;
    const auto mouse = [&](SDL_EventType type, float x, float y) {
      SDL_Event e{};
      e.type = type;
      if (type == SDL_EVENT_MOUSE_MOTION) {
        e.motion.windowID = id;
        e.motion.x = x;
        e.motion.y = y;
      } else {
        e.button.windowID = id;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks = 1;
        e.button.x = x;
        e.button.y = y;
      }
      SDL_PushEvent(&e);
    };
    aObject* screen = debugScreenWindow();
    if (frame == 1) {
      bar = new aScrollBar;
      bar->init(600, 100, 18, 200, nullptr);
      screen->addChild(bar);
      bar->SetScrollMax(100);
      window = new aTitleWindow;
      window->init(100, 100, 300, 200, "Widgets");
      screen->addChild(window);
      window->draw();
      button = new aButton;
      button->init(450, 300, 10, 10, nullptr);
      screen->addChild(button);
      button->setUpPicture(0x12);
      button->draw();
      if (aPort* up = button->getUpPicture()) {
        pictureW = up->width();
        pictureH = up->height();
        picture.assign(up->bitmap()->buffer, up->bitmap()->buffer + size_t(pictureW) * size_t(pictureH));
      }
    } else if (frame == 2) {  // each step two frames after the last: SDL's events reach the game a frame later
      mouse(SDL_EVENT_MOUSE_MOTION, 604, 112);
    } else if (frame == 4) {
      mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 604, 112);  // the tab: 16 by 16 at 601, 109
    } else if (frame == 6) {
      SDL_GetMouseState(&warpedX, &warpedY);
      tabGrabbed = application->grabbedObject() == bar->tab;
      mouse(SDL_EVENT_MOUSE_MOTION, 609, 216);
    } else if (frame == 10) {
      position = bar->scrollPos;
      mouse(SDL_EVENT_MOUSE_BUTTON_UP, 609, 216);
    } else if (frame == 12) {
      freed = application->grabbedObject() == nullptr;
      mouse(SDL_EVENT_MOUSE_MOTION, 20, 460);  // the arrow away from the widgets for the screenshot
    } else if (frame == 16) {
      for (aObject* o : {static_cast<aObject*>(bar), static_cast<aObject*>(window), static_cast<aObject*>(button)}) {
        o->destroy();
        delete o;
      }
      bar = nullptr;
      window = nullptr;
      button = nullptr;
    }
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  EXPECT(int(warpedX) == 609 && int(warpedY) == 117);  // the tab's middle (16 by 16 at 601, 109)
  EXPECT(tabGrabbed);
  EXPECT(position == 63);
  EXPECT(freed);
  const std::vector<uint8_t> tga = readAll(dir + "/scrn0001.tga");
  EXPECT(tga.size() == 18 + 768 + 640 * 480);
  if (tga.size() != 18 + 768 + 640 * 480) return;
  const uint8_t* px = tga.data() + 18 + 768;
  const auto at = [&](int x, int y) { return px[y * 640 + x]; };
  // The bar: its outline (0xf), its back (0xb) where the areas are (they draw nothing), the tab at 63 (its top at
  // 109 + 63 * 166 / 100) filled with 0x39.
  EXPECT(at(600, 100) == 0xf && at(617, 100) == 0xf && at(600, 299) == 0xf && at(617, 299) == 0xf);
  EXPECT(at(608, 150) == 0xb);
  EXPECT(at(609, 213 + 8) == 0x39 && at(609, 150) != 0x39);
  // The title window (init puts it 13 lower, under its bar): the bar (98..409 by 100..112) gray (8) with its title
  // in black somewhere at its left, the right edge's bar gray.
  EXPECT(at(360, 106) == 8);
  int title = 0;
  for (int y = 101; y < 112; ++y)
    for (int x = 100; x < 330; ++x) title += at(x, y) != 8;
  EXPECT(title > 10);
  EXPECT(at(405, 150) == 8);
  // The button: the picture's pixels where it is.
  EXPECT(pictureW > 0 && pictureH > 0);
  int wrong = 0;
  for (int y = 0; y < pictureH; ++y)
    for (int x = 0; x < pictureW; ++x) wrong += at(450 + x, 300 + y) != picture[size_t(y) * size_t(pictureW) + size_t(x)];
  EXPECT(wrong == 0);
}

// The interface's boxes on the screen (MC1-65), over the debug start's picture: a text box, a list of three lines and
// a scroll text box with two lines printed. With SDL's mouse and keys: the text box clicked takes the keys, and "Hi"
// typed goes into it; the list's second line clicked is selected. The screenshot shows the text box framed with its
// text, the list's second row filled (0xb) and the scroll text box's lines in its own back color (0x10).
TEST(mcg_shows_the_interface_boxes) {
  headless();
  static aTextObject* text = nullptr;
  static aListBox* list = nullptr;
  static aScrollTextObject* scroll = nullptr;
  static bool tookKeys = false;
  static std::string typed;
  static int32_t selected = -2, itemHeight = 0;
  tookKeys = false;
  typed.clear();
  selected = -2;
  itemHeight = 0;
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_boxes";
  fs::remove_all(dir);
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  DebugStart d;
  d.gif = kGif;
  d.frames = 20;
  d.screenshotFrame = 18;
  shell.shotNum = 0;  // counted for the process: this one is scrn0001
  d.eachFrame = [](int32_t frame) {
    SDL_Window* sdlWindow = SDL_GetKeyboardFocus();
    if (!sdlWindow) {
      int n = 0;
      SDL_Window** all = SDL_GetWindows(&n);
      if (all && n > 0) sdlWindow = all[0];
      SDL_free(all);
    }
    const SDL_WindowID id = sdlWindow ? SDL_GetWindowID(sdlWindow) : 0;
    const auto mouse = [&](SDL_EventType type, float x, float y) {
      SDL_Event e{};
      e.type = type;
      if (type == SDL_EVENT_MOUSE_MOTION) {
        e.motion.windowID = id;
        e.motion.x = x;
        e.motion.y = y;
      } else {
        e.button.windowID = id;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks = 1;
        e.button.x = x;
        e.button.y = y;
      }
      SDL_PushEvent(&e);
    };
    const auto type = [&](SDL_Scancode sc, const char* character) {
      SDL_Event k{};
      k.type = SDL_EVENT_KEY_DOWN;
      k.key.windowID = id;
      k.key.scancode = sc;
      k.key.down = true;
      SDL_PushEvent(&k);
      SDL_Event t{};
      t.type = SDL_EVENT_TEXT_INPUT;
      t.text.windowID = id;
      t.text.text = character;
      SDL_PushEvent(&t);
      k.type = SDL_EVENT_KEY_UP;
      k.key.down = false;
      SDL_PushEvent(&k);
    };
    aObject* screen = debugScreenWindow();
    if (frame == 1) {
      text = new aTextObject;
      text->init(100, 100, 120, 20, nullptr);
      screen->addChild(text);
      text->draw();
      list = new aListBox;
      list->init(300, 100, 120, 60, nullptr);
      screen->addChild(list);
      char lines[3][8] = {"Alpha", "Bravo", "Charlie"};
      for (char* line : lines) list->AddItem(line);
      itemHeight = list->itemHeight;
      list->draw();
      scroll = new aScrollTextObject;
      scroll->init(100, 200, 200, 100, nullptr);
      screen->addChild(scroll);
      scroll->Print("Hello there", 0x1f);
      scroll->Print("A second line", 0x0b);
      scroll->draw();
    } else if (frame == 2) {  // each step two frames after the last: SDL's events reach the game a frame later
      mouse(SDL_EVENT_MOUSE_MOTION, 110, 108);
    } else if (frame == 4) {
      mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 110, 108);
    } else if (frame == 6) {
      mouse(SDL_EVENT_MOUSE_BUTTON_UP, 110, 108);
      tookKeys = application->textObject() == text;
      type(SDL_SCANCODE_H, "H");
    } else if (frame == 7) {
      type(SDL_SCANCODE_I, "i");
    } else if (frame == 9) {
      typed = text->text;
      mouse(SDL_EVENT_MOUSE_MOTION, 310, float(100 + itemHeight + 2));
    } else if (frame == 11) {
      mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 310, float(100 + itemHeight + 2));
    } else if (frame == 13) {
      mouse(SDL_EVENT_MOUSE_BUTTON_UP, 310, float(100 + itemHeight + 2));
    } else if (frame == 15) {
      selected = list->selected;
      mouse(SDL_EVENT_MOUSE_MOTION, 20, 460);  // the arrow away from the boxes for the screenshot
    } else if (frame == 20) {
      for (aObject* o : {static_cast<aObject*>(text), static_cast<aObject*>(list), static_cast<aObject*>(scroll)}) {
        o->destroy();
        delete o;
      }
      text = nullptr;
      list = nullptr;
      scroll = nullptr;
    }
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  EXPECT(tookKeys);
  EXPECT(typed == "Hi");
  EXPECT(selected == 1);
  const std::vector<uint8_t> tga = readAll(dir + "/scrn0001.tga");
  EXPECT(tga.size() == 18 + 768 + 640 * 480);
  if (tga.size() != 18 + 768 + 640 * 480) return;
  const uint8_t* px = tga.data() + 18 + 768;
  const auto at = [&](int x, int y) { return px[y * 640 + x]; };
  const auto differ = [&](int x0, int y0, int x1, int y1, uint8_t back) {
    int n = 0;
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x) n += at(x, y) != back;
    return n;
  };
  // The text box: "Hi" and its cursor in the grey font at 3, 3 on its back (0).
  EXPECT(at(160, 110) == 0 && differ(103, 103, 130, 117, 0) > 10);
  // The list: the second row (from its line down, the line itself 0xf) filled 0xb, the first not.
  EXPECT(at(300 + 110, 100 + itemHeight + 2) == 0xb);
  EXPECT(at(300 + 110, 100 + 2) != 0xb);
  // The scroll text box: its back 0x10 with the two lines in it.
  EXPECT(at(250, 280) == 0x10 && differ(101, 202, 200, 230, 0x10) > 20);
}

// The debug start with sound, on SDL's dummy audio driver: a sound effect and a tune at the first frame, mixed by the
// DirectSound stand-in on SDL's audio thread, and what it hands SDL is captured (no device plays it). Something is
// heard (the effect, and the tune at the -20 dB floor until a mission's update fades it in), and the sound is
// let go with the program.
// A logistics scroll pane on the screen (MC1-74), over the debug start's picture: 200x100 at 100, 100, its content
// 400 high in bands of 40 rows (colors 0x40 to 0x49), its bar from ART.FST's logart pictures. With SDL's mouse: the
// thumb dragged down 34 rows (the scroll to 50%), then the bar clicked under it (a page: the scroll at its largest,
// 75%). The screenshot shows the content's last 100 rows in the pane and the bar with its thumb at the bottom, as the
// pane's own ports hold them.
TEST(mcg_shows_a_scroll_pane) {
  headless();
  static UserHeap* heap = nullptr;
  static ScrollPane* pane = nullptr;
  static float dragged = -1.0f, paged = -1.0f;
  static int32_t thumbTop = -1;
  static std::vector<uint8_t> content, bar;
  dragged = paged = -1.0f;
  thumbTop = -1;
  content.clear();
  bar.clear();
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_pane";
  fs::remove_all(dir);
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  DebugStart d;
  d.gif = kGif;
  d.frames = 20;
  d.screenshotFrame = 18;
  shell.shotNum = 0;  // counted for the process: this one is scrn0001
  d.eachFrame = [](int32_t frame) {
    SDL_Window* sdlWindow = SDL_GetKeyboardFocus();
    if (!sdlWindow) {
      int n = 0;
      SDL_Window** all = SDL_GetWindows(&n);
      if (all && n > 0) sdlWindow = all[0];
      SDL_free(all);
    }
    const SDL_WindowID id = sdlWindow ? SDL_GetWindowID(sdlWindow) : 0;
    const auto mouse = [&](SDL_EventType type, float x, float y) {
      SDL_Event e{};
      e.type = type;
      if (type == SDL_EVENT_MOUSE_MOTION) {
        e.motion.windowID = id;
        e.motion.x = x;
        e.motion.y = y;
      } else {
        e.button.windowID = id;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks = 1;
        e.button.x = x;
        e.button.y = y;
      }
      SDL_PushEvent(&e);
    };
    if (frame == 1) {
      heap = new UserHeap;
      heap->init(0x400000, "LogisticsHeap");
      logisticsHeap = heap;
      pane = new ScrollPane;
      pane->init(200, 100, 100, 100, static_cast<lPort*>(nullptr));
      debugScreenWindow()->addChild(pane);
      lPort* tall = new lPort;
      tall->init(187, 400, -1);
      for (int32_t y = 0; y < 400; ++y) std::memset(tall->bitmap()->buffer + y * 187, 0x40 + y / 40, 187);
      pane->setDisplayPort(tall, 1, 1);
      pane->ShowGUIWindow(-1);  // init leaves it hidden; its screen shows it
    } else if (frame == 2) {  // each step two frames after the last: SDL's events reach the game a frame later
      mouse(SDL_EVENT_MOUSE_MOTION, 293, 124);  // on the thumb (rows 16 to 32 of the bar)
    } else if (frame == 4) {
      mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 293, 124);
    } else if (frame == 6) {
      mouse(SDL_EVENT_MOUSE_MOTION, 293, 158);
    } else if (frame == 8) {
      mouse(SDL_EVENT_MOUSE_BUTTON_UP, 293, 158);
    } else if (frame == 10) {
      dragged = pane->scrollPos;
      mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 293, 175);  // the bar under the thumb (now rows 50 to 66)
    } else if (frame == 12) {
      mouse(SDL_EVENT_MOUSE_BUTTON_UP, 293, 175);
    } else if (frame == 14) {
      paged = pane->scrollPos;
      thumbTop = pane->sliderTop;
      mouse(SDL_EVENT_MOUSE_MOTION, 20, 460);  // the arrow away from the pane for the screenshot
    } else if (frame == 18) {
      lPort* full = pane->lport();
      content.assign(full->bitmap()->buffer + 300 * 187, full->bitmap()->buffer + 400 * 187);
      bar.assign(pane->barPort->bitmap()->buffer, pane->barPort->bitmap()->buffer + 13 * 100);
    } else if (frame == 20) {
      pane->destroy();
      delete pane;
      pane = nullptr;
      logisticsHeap = nullptr;
      delete heap;
      heap = nullptr;
    }
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  EXPECT(dragged == 50.0f);
  EXPECT(paged == 75.0f);
  EXPECT(thumbTop == 67);
  const std::vector<uint8_t> tga = readAll(dir + "/scrn0001.tga");
  EXPECT(tga.size() == 18 + 768 + 640 * 480);
  if (tga.size() != 18 + 768 + 640 * 480 || content.size() != 100 * 187 || bar.size() != 13 * 100) return;
  const uint8_t* px = tga.data() + 18 + 768;
  int contentOff = 0, barOff = 0;
  for (int y = 0; y < 100; ++y) {
    for (int x = 0; x < 187; ++x) contentOff += px[(100 + y) * 640 + 100 + x] != content[y * 187 + x];
    for (int x = 0; x < 13; ++x) barOff += px[(100 + y) * 640 + 287 + x] != bar[y * 13 + x];
  }
  EXPECT(contentOff == 0);
  EXPECT(barOff == 0);
  // The content's last bands (0x47 from row 300, 0x48 from 320, 0x49 from 360) and the thumb's middle rows (0x1c at
  // its third column) at the bar's bottom.
  EXPECT(px[105 * 640 + 150] == 0x47 && px[150 * 640 + 150] == 0x48 && px[190 * 640 + 150] == 0x49);
  EXPECT(px[(100 + 67 + 8) * 640 + 289] == 0x1c);
}

TEST(mcg_sound_reaches_sdl) {
  headless();
  std::vector<int16_t> heard;
  sdlfe::captureAudio(&heard);
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = std::string(MCG_TEST_TMP) + "/mcg_sound";
  o.sound = true;
  o.sample = 3;
  o.music = 21;
  o.frames = 400;
  EXPECT(sdlfe::run_app(o) == 0);
  sdlfe::captureAudio(nullptr);
  EXPECT(SDL_WasInit(0) == 0);
  size_t loud = 0;
  for (int16_t v : heard) loud += v != 0;
  EXPECT(heard.size() >= 2 * 512);
  EXPECT(loud > 100);
  EXPECT(g_SRData.directSound == nullptr || globalSoundUninstalled != 0);
}

namespace {
// One frame as the screen showed it: its movie part's pixels and the screen's colors (hashed), or as the decoder
// gives it.
struct Shown {
  size_t pixels = 0;
  size_t colors = 0;
  bool operator==(const Shown&) const = default;
};
size_t hashOf(const uint8_t* p, size_t n) { return std::hash<std::string_view>{}({reinterpret_cast<const char*>(p), n}); }
// 256 colors as the screen gets them: blue, green, red and a spare byte, from red, green and blue.
size_t screenColorsHash(const uint8_t* rgb) {
  uint8_t c[1024] = {};
  for (int i = 0; i < 256; ++i) {
    c[i * 4] = rgb[i * 3 + 2];
    c[i * 4 + 1] = rgb[i * 3 + 1];
    c[i * 4 + 2] = rgb[i * 3];
  }
  return hashOf(c, sizeof c);
}

// A movie's frames as the port's decoder gives them (checked against RAD's library: test_smacker.py), each into a
// buffer of the movie's size wiped first, with its colors (its own, or the screen's when remapped to `remapTo`).
std::vector<Shown> moviePictures(const char* name, const uint8_t* remapTo) {
  std::vector<Shown> out;
  Smack* s = SmackOpen(name, 0, SMACKAUTOEXTRA);
  if (!s) return out;
  std::vector<uint8_t> buf(size_t(s->Width) * s->Height);
  SmackToBuffer(s, 0, 0, s->Width, s->Height, buf.data(), 0);
  if (remapTo) SmackColorRemap(s, remapTo, 0x100, 0);
  for (uint32_t i = 0; i < s->Frames; ++i) {
    const size_t colors = screenColorsHash(remapTo ? remapTo : s->Palette);
    SmackDoFrame(s);
    out.push_back({hashOf(buf.data(), buf.size()), colors});
    SmackNextFrame(s);
  }
  SmackClose(s);
  return out;
}

struct MovieRun {
  int32_t x = 0, y = 0, w = 0, h = 0;      // where the movie is on the screen
  bool inWindow = false;
  std::vector<Shown> shown;                // each frame shown while it played, when it changed
  bool restBlack = true;                   // the screen outside the movie black in every frame (the screen's movie)
  uint8_t startPalette[768] = {};          // application->palette when the movie started
  int32_t framesAfter = -1;                // the debug start's frame when the movie was over and let go
  int32_t childrenAfter = -1;              // screenWindow's children then
  int32_t childrenBefore = -1;             // and at the first frame (the interface's bar and tags are among them)
  size_t escapeAt = 0;                     // Escape pressed when this many frames have shown (0 never)
  bool escaped = false;
};
MovieRun movieRun;
struct MovieShot {  // the window's output asked for when this many frames have shown, with the game's frame then
  size_t at = 0;
  std::string path;
  std::vector<uint8_t> pixels, colors;
};
MovieShot movieShot;
aSmackerWindow* movieWindow() {
  return movieRun.inWindow ? static_cast<aSmackerWindow*>(smackWindowPointer) : application->smackerWindow;
}
uint32_t fastClock = 0;
double movieClockSkew = 1.0;  // the movies' clock runs at this many times the real one (1: not set)
size_t movieWindowFrames = 12;  // a movie in a window is let go at this frame
std::chrono::steady_clock::time_point movieClockStart;

// The debug start playing `name` (the screen's movie, or in a window over the picture), the screen and the sound
// captured. `fast`: the movies' clock moves a frame on at each look, so every frame shows at once.
void playMovie(const char* name, bool inWindow, bool fast, std::vector<int16_t>* heard, size_t escapeAt = 0) {
  const fs::path before = fs::current_path();
  fs::current_path(install());
  Smack* probe = SmackOpen(name, 0, SMACKAUTOEXTRA);
  EXPECT(probe != nullptr);
  movieRun = MovieRun{};
  movieRun.inWindow = inWindow;
  movieRun.escapeAt = escapeAt;
  if (probe) {
    movieRun.w = int32_t(probe->Width);
    movieRun.h = int32_t(probe->Height);
    movieRun.x = (640 - movieRun.w) >> 1;
    movieRun.y = (480 - movieRun.h) >> 1;
  }
  SmackClose(probe);
  const std::string dir = std::string(MCG_TEST_TMP) + (inWindow ? "/mcg_movie_window" : "/mcg_movie");
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  sdlfe::useSdlAudio();
  sdlfe::captureAudio(heard);
  fastClock = 0;
  if (fast) smk::clock = [] { return fastClock += 70; };
  if (!fast && movieClockSkew != 1.0) {
    movieClockStart = std::chrono::steady_clock::now();
    smk::clock = [] {
      return uint32_t(double(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - movieClockStart).count()) *
                      movieClockSkew);
    };
  }
  static void (*sdlPresent)(const uint8_t*, int32_t, int32_t, const uint8_t*) = nullptr;
  sdlPresent = display.present;
  display.present = [](const uint8_t* pixels, int32_t w, int32_t h, const uint8_t* c) {
    const aSmackerWindow* movie = movieWindow();
    const bool playing = movie && movie->smack;
    if (playing && w == 640 && h == 480) {
      const MovieRun& m = movieRun;
      std::vector<uint8_t> part(size_t(m.w) * size_t(m.h));
      for (int32_t row = 0; row < m.h; ++row)
        std::memcpy(&part[size_t(row) * m.w], pixels + size_t(m.y + row) * 640 + m.x, size_t(m.w));
      const Shown now{hashOf(part.data(), part.size()), hashOf(c, 1024)};
      if (movieRun.shown.empty() || !(movieRun.shown.back() == now)) movieRun.shown.push_back(now);
      if (movieRun.escapeAt != 0 && !movieRun.escaped && movieRun.shown.size() == movieRun.escapeAt) {
        // The player presses Escape (the game's callbacks don't run while the movie has the screen: from here).
        movieRun.escaped = true;
        SDL_Window* window = SDL_GetKeyboardFocus();
        if (!window) {
          int n = 0;
          SDL_Window** all = SDL_GetWindows(&n);
          if (all && n > 0) window = all[0];
          SDL_free(all);
        }
        for (const bool down : {true, false}) {
          SDL_Event k{};
          k.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
          k.key.windowID = window ? SDL_GetWindowID(window) : 0;
          k.key.scancode = SDL_SCANCODE_ESCAPE;
          k.key.key = SDLK_ESCAPE;
          k.key.down = down;
          SDL_PushEvent(&k);
        }
      }
      if (movieShot.at != 0 && movieRun.shown.size() == movieShot.at && movieShot.pixels.empty()) {
        movieShot.pixels.assign(pixels, pixels + 640 * 480);
        movieShot.colors.assign(c, c + 1024);
        sdlfe::requestOutputShot(movieShot.path);
      }
      if (application->smackerWindow) {
        std::vector<uint8_t> whole(pixels, pixels + 640 * 480);
        for (int32_t row = m.y; row < m.y + m.h; ++row) std::memset(&whole[size_t(row) * 640 + m.x], 0, size_t(m.w));
        for (uint8_t v : whole) movieRun.restBlack = movieRun.restBlack && v == 0;
      }
    }
    sdlPresent(pixels, w, h, c);
  };
  DebugStart d;
  d.gif = kGif;
  d.sound = heard != nullptr;
  d.movie = name;
  d.movieInWindow = inWindow;
  d.eachFrame = [](int32_t frame) {
    if (frame == 1) std::memcpy(movieRun.startPalette, application->palette, 768);
    if (frame == 1) movieRun.childrenBefore = events.screenWindow->numberOfChildren();
    aSmackerWindow* w = movieWindow();
    if (!movieRun.inWindow && frame == 2 && !application->smackerWindow) {  // the first frame after it
      movieRun.framesAfter = frame;
      movieRun.childrenAfter = events.screenWindow->numberOfChildren();
      display.postQuit();
    }
    if (w && w->smack && w->smack->FrameNum >= movieWindowFrames) display.postQuit();  // in a window: a dozen frames
    if (frame > 200000) display.postQuit();
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  smk::clock = nullptr;
  sdlfe::captureAudio(nullptr);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
}

// What the screen's movie shows: its first look black (the movie waits a frame), then frames 0 to the last but one
// in order, each in its own colors (frames the same as the one before show as one).
std::vector<Shown> screenMovieWants(const char* name) {
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::vector<Shown> frames = moviePictures(name, nullptr);
  fs::current_path(before);
  std::vector<uint8_t> black(size_t(movieRun.w) * size_t(movieRun.h), 0);
  std::vector<Shown> want{{hashOf(black.data(), black.size()), 0}};
  for (size_t i = 0; i + 1 < frames.size(); ++i)
    if (!(want.back() == frames[i])) want.push_back(frames[i]);
  return want;
}

// The shown frames against the wanted, the first by its pixels only (its colors are the screen's before).
bool sameFrames(const std::vector<Shown>& shown, const std::vector<Shown>& want, size_t upTo) {
  if (shown.empty() || want.empty() || shown[0].pixels != want[0].pixels) return false;
  for (size_t i = 1; i < upTo; ++i)
    if (i >= shown.size() || i >= want.size() || !(shown[i] == want[i])) return false;
  return true;
}

const char* const kMovie = "data\\movies\\opvid1.smk";  // 176 by 64 interlaced (128 on screen), 8-bit sound
}  // namespace

// The opening's way: a movie the screen shows alone, in the middle, in its own colors, every frame of it but the
// last (the shell lets it go at once), its sound out through SDL; then the game's frames go on.
// MC1-325: the setup kit's corner hint draws over a movie's frame (showFrame draws the kit's layer last, then the output
// is read): in the window's output, the hint's corner differs from the movie's frame there, and the top right matches.
TEST(mcg_kit_hint_draws_over_a_movie) {
  headless();
  const char* kitTest = SDL_getenv("RE_KIT_TEST");
  const std::string savedKitTest = kitTest ? kitTest : "";
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "RE_KIT_TEST");
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "REKIT_SPLASH_SECONDS", "0", true);
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_kit_hint_movie";
  fs::remove_all(dir);
  fs::create_directories(dir);
  sdlfe::kitmenu::prepare({dir, install()});
  movieShot = MovieShot{};
  movieShot.at = 20;
  movieShot.path = dir + "/out.bmp";
  playMovie(kMovie, false, false, nullptr);
  sdlfe::kitmenu::clear();
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "REKIT_SPLASH_SECONDS");
  if (kitTest) SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "RE_KIT_TEST", savedKitTest.c_str(), true);
  SDL_Surface* shot = SDL_LoadBMP(movieShot.path.c_str());
  EXPECT(shot != nullptr && !movieShot.pixels.empty());
  if (shot && !movieShot.pixels.empty()) {
    int corner = 0, cornerAll = 0, elsewhere = 0, elsewhereAll = 0;
    for (int y = 0; y < shot->h; ++y)
      for (int x = 0; x < shot->w; ++x) {
        const bool inCorner = x < shot->w / 2 && y > shot->h * 4 / 5, inTopRight = x > shot->w / 2 && y < shot->h / 5;
        if (!inCorner && !inTopRight) continue;
        Uint8 r = 0, g = 0, b = 0, a = 0;
        SDL_ReadSurfacePixel(shot, x, y, &r, &g, &b, &a);
        const uint8_t* c = &movieShot.colors[size_t(movieShot.pixels[size_t(y * 480 / shot->h) * 640 + size_t(x * 640 / shot->w)]) * 4];
        const bool differs = std::abs(int(r) - int(c[2])) + std::abs(int(g) - int(c[1])) + std::abs(int(b) - int(c[0])) > 60;
        (inCorner ? corner : elsewhere) += differs;
        ++(inCorner ? cornerAll : elsewhereAll);
      }
    std::printf("  output %dx%d: the corner %d of %d pixels not the movie's, the top right %d of %d\n", shot->w, shot->h, corner,
                cornerAll, elsewhere, elsewhereAll);
    EXPECT(corner > 300 && elsewhere * 100 < elsewhereAll);
    SDL_DestroySurface(shot);
  }
  movieShot = MovieShot{};
  fs::remove_all(dir);
}

TEST(mcg_plays_a_movie_on_the_whole_screen) {
  headless();
  std::vector<int16_t> heard;
  playMovie(kMovie, false, false, &heard);
  const std::vector<Shown> want = screenMovieWants(kMovie);
  EXPECT(want.size() > 20);
  EXPECT(movieRun.shown.size() == want.size());
  EXPECT(sameFrames(movieRun.shown, want, want.size()));
  EXPECT(movieRun.restBlack);
  EXPECT(movieRun.framesAfter == 2);
  EXPECT(movieRun.childrenAfter == movieRun.childrenBefore);  // the movie's window gone again
  size_t loud = 0;
  for (int16_t v : heard) loud += v != 0;
  EXPECT(loud > 22050);  // a second of it and more
}

// A movie whose colors change (the closing, left on the CD: 906 frames, 17 palettes, its rows doubled): each frame
// in its own.
TEST(mcg_movie_frames_in_their_own_colors) {
  headless();
  const std::string closing = std::string(MCG_GAME_DIR) + "/disc/DATA/MOVIES/CLOSING.SMK";
  playMovie(closing.c_str(), false, true, nullptr);
  const std::vector<Shown> want = screenMovieWants(closing.c_str());
  size_t changes = 0;
  for (size_t i = 2; i < want.size(); ++i) changes += want[i].colors != want[i - 1].colors;
  EXPECT(changes >= 10);
  EXPECT(movieRun.shown.size() == want.size());
  EXPECT(sameFrames(movieRun.shown, want, want.size()));
  EXPECT(movieRun.restBlack);
  EXPECT(movieRun.framesAfter == 2);
}

// Escape during the screen's movie: WndProc ends it, the next frame's UpdateDisplay finds it over and lets it go (its
// end and destroy a second time, then delete), and the game's frames go on. The frames before it shown, none after.
TEST(mcg_escape_ends_a_movie) {
  headless();
  shell.escapedSmackerMovie = 0;
  playMovie(kMovie, false, true, nullptr, 10);
  const std::vector<Shown> want = screenMovieWants(kMovie);
  EXPECT(movieRun.escaped);
  EXPECT(want.size() > 20);
  // The frames up to the Escape, then at most one more look (the frame the Escape came in).
  EXPECT(movieRun.shown.size() >= 10 && movieRun.shown.size() <= 11);
  EXPECT(sameFrames(movieRun.shown, want, 10));
  EXPECT(shell.escapedSmackerMovie == -1);
  EXPECT(movieRun.framesAfter == 2);
  EXPECT(movieRun.childrenAfter == movieRun.childrenBefore);
  shell.escapedSmackerMovie = 0;
}

// A briefing's way: a movie in a window over the screen, its colors remapped to the screen's (the picture's).
TEST(mcg_plays_a_movie_in_a_window) {
  headless();
  playMovie(kMovie, true, false, nullptr);
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::vector<Shown> frames = moviePictures(kMovie, movieRun.startPalette);
  fs::current_path(before);
  // The window's first look (wiped, the movie not yet begun), then the movie's frames in order, in the screen's
  // colors throughout.
  std::vector<uint8_t> black(176 * 128, 0);
  std::vector<Shown> want{{hashOf(black.data(), black.size()), 0}};
  for (const Shown& f : frames)
    if (want.back().pixels != f.pixels) want.push_back({f.pixels, 0});
  EXPECT(movieRun.shown.size() >= 10);
  EXPECT(movieRun.shown.size() <= want.size());
  bool inOrder = !movieRun.shown.empty();
  for (size_t i = 0; i < movieRun.shown.size() && i < want.size(); ++i)
    inOrder = inOrder && movieRun.shown[i].pixels == want[i].pixels && movieRun.shown[i].colors == movieRun.shown[0].colors;
  EXPECT(inOrder);
}

// MC1-330: what a movie's sound does on its way out. The movie plays through the shell with its sound captured after the
// game's mixing (what SDL is handed), and the track as the decoder gives it, frame by frame, is looked for in it: heard
// whole, in order and centered, with nothing dropped, repeated or cut up, whatever the movies' clock does against the
// sound's (`skew`: the clock at that many times the real one).
struct Heard {
  bool found = false;      // the track's first stretch is in what was captured
  bool centered = true;    // both channels equal, throughout
  size_t compared = 0;     // samples of the track checked against what was heard
  size_t wrong = 0;        // of those, the ones that differ
};

Heard heardAgainstDecoded(const char* name, bool inWindow, size_t frames, double skew) {
  std::vector<int16_t> heard;
  movieClockSkew = skew;
  movieWindowFrames = frames;
  playMovie(name, inWindow, false, &heard, inWindow ? 0 : frames);
  movieClockSkew = 1.0;
  movieWindowFrames = 12;
  Heard out;
  std::vector<int16_t> want;
  const fs::path before = fs::current_path();
  fs::current_path(install());
  Smack* s = SmackOpen(name, SMACKTRACK1, SMACKAUTOEXTRA);
  EXPECT(s != nullptr);
  size_t samplesPerFrame = 0;
  if (s) {
    const bool wide = (s->TrackType[0] & 0x20000000) != 0;
    samplesPerFrame = size_t(s->TrackType[0] & 0xffffff) * size_t(-s->MSPerFrame) / 100000;
    for (size_t i = 0; i < frames + 8; ++i) {
      uint32_t bytes = 0;
      const uint8_t* d = smk::trackData(s, 0, &bytes);
      for (uint32_t k = 0; d && k < bytes; k += wide ? 2 : 1) {
        int16_t v = wide ? int16_t(d[k] | d[k + 1] << 8) : int16_t((int(d[k]) - 128) << 8);
        want.push_back(v);
      }
      SmackNextFrame(s);
    }
    SmackClose(s);
  }
  fs::current_path(before);
  for (size_t i = 0; i + 1 < heard.size(); i += 2) out.centered = out.centered && heard[i] == heard[i + 1];
  std::vector<int16_t> mono;
  for (size_t i = 0; i + 1 < heard.size(); i += 2) mono.push_back(heard[i]);
  size_t first = 0;
  while (first < want.size() && want[first] == 0) ++first;
  constexpr size_t kKey = 64;
  if (first + kKey > want.size()) return out;
  size_t lead = 0;
  for (; lead + kKey <= mono.size(); ++lead)
    if (std::equal(want.begin() + long(first), want.begin() + long(first + kKey), mono.begin() + long(lead))) break;
  if (lead + kKey > mono.size()) return out;
  out.found = true;
  lead -= first;
  out.compared = frames > 8 ? (frames - 8) * samplesPerFrame : 0;
  for (size_t i = 0; i < out.compared && i < want.size(); ++i)
    out.wrong += lead + i >= mono.size() || mono[lead + i] != want[i];
  return out;
}

void expectWholeSound(const Heard& h) {
  EXPECT(h.found);
  EXPECT(h.centered);
  EXPECT(h.compared > 100000);
  EXPECT(h.wrong == 0);
  if (h.wrong != 0) std::printf("  %zu of %zu samples are not the track's\n", h.wrong, h.compared);
}

// The opening (16-bit, the CD's), its first ten seconds.
TEST(mcg_opening_sound_is_centered_and_whole) {
  headless();
  const std::string opening = std::string(MCG_GAME_DIR) + "/disc/DATA/MOVIES/OPENING.SMK";
  expectWholeSound(heardAgainstDecoded(opening.c_str(), false, 150, 1.0));
}

// A clock that runs slow or fast against the sound (the way the real one drifts on a machine under load) breaks neither
// the sound nor the order of the frames: the movie follows the sound.
TEST(mcg_movie_sound_keeps_up_with_a_drifting_clock) {
  headless();
  expectWholeSound(heardAgainstDecoded(kMovie, false, 120, 0.8));
  expectWholeSound(heardAgainstDecoded(kMovie, false, 120, 1.3));
}

// The briefing's way (a window over the picture): an operation video (8-bit) and a mission video (16-bit).
TEST(mcg_movie_sound_in_a_window_is_whole) {
  headless();
  expectWholeSound(heardAgainstDecoded(kMovie, true, 120, 1.0));
  expectWholeSound(heardAgainstDecoded("data\\movies\\mcxvid1.smk", true, 120, 1.0));
}

// The debug start's map (MC1-46): a map shown with no units fills the screen with its ground, and the cursor at an
// edge scrolls the view that way (scrollCamera) and redraws it: at the top left (where it starts) up and left, then
// moved to the right edge, right.
TEST(mcg_shows_a_map_and_scrolls_with_the_cursor) {
  headless();
  static std::vector<std::vector<uint8_t>> frames;
  static std::vector<vector_3d> where;
  frames.clear();
  where.clear();
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_map";
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  static void (*sdlPresent)(const uint8_t*, int32_t, int32_t, const uint8_t*) = nullptr;
  sdlPresent = display.present;
  display.present = [](const uint8_t* pixels, int32_t w, int32_t h, const uint8_t* c) {
    frames.emplace_back(pixels, pixels + size_t(w) * size_t(h));
    sdlPresent(pixels, w, h, c);
  };
  DebugStart d;
  d.map = "m0101";
  d.frames = 10;
  d.eachFrame = [](int32_t frame) {
    if (Camera* c = debugMapCamera()) where.push_back(c->position);
    if (frame == 3) {
      int n = 0;
      SDL_Window** all = SDL_GetWindows(&n);
      SDL_Event e{};
      e.type = SDL_EVENT_MOUSE_MOTION;
      e.motion.windowID = all && n > 0 ? SDL_GetWindowID(all[0]) : 0;
      e.motion.x = 639;
      e.motion.y = 240;
      SDL_free(all);
      SDL_PushEvent(&e);
    }
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  EXPECT(where.size() >= 10);  // the quit posted at frame 10 is seen a frame later
  EXPECT(frames.size() >= 4);
  if (where.size() < 10 || frames.size() < 4) return;
  // The cursor starts at the top left corner: each frame the view goes 24 pixels left and 24 up (scrollCamera(-24,
  // -24): x down 48, y as it was). At the right edge, 24 right (x and y each up 24).
  const size_t n = where.size();
  EXPECT(where[2].x - where[1].x == -48.0f && where[2].y == where[1].y);
  EXPECT(where[n - 1].x - where[n - 2].x == 24.0f && where[n - 1].y - where[n - 2].y == 24.0f);
  int lit = 0;
  for (uint8_t p : frames[frames.size() - 3]) lit += p != 0;
  EXPECT(lit > 640 * 480 * 9 / 10);  // the ground over the whole screen
  EXPECT(frames.back() != frames[frames.size() - 3]);  // scrolled
}

// The debug start's units (MC1-48): the map shown with twelve units, one or more of each appearance kind, through
// Camera::render, against the same map with none. The units change the picture where they stand, the frames go on
// past their first step of states (frame 90: setTypeId, setDamageLvl, setCombatMode, setGestureGoal) and later
// frames keep changing.
// Each map frame's two mechs' (gesture, legs' frame), from debugMechPose (-1 when there is none).
static std::vector<std::array<int32_t, 4>> mechPoses;
static std::vector<std::vector<uint8_t>> runMapFrames(bool units, int32_t count) {
  // frames[k]: the last picture shown during the map's frame k (the start's screens before it are left out).
  static std::vector<std::vector<uint8_t>> frames;
  static int32_t current;
  frames.clear();
  mechPoses.clear();
  current = -1;
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_map_units";
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  static void (*sdlPresent)(const uint8_t*, int32_t, int32_t, const uint8_t*) = nullptr;
  sdlPresent = display.present;
  display.present = [](const uint8_t* pixels, int32_t w, int32_t h, const uint8_t* c) {
    if (current >= 0) {
      if (frames.size() <= size_t(current)) frames.resize(size_t(current) + 1);
      frames[size_t(current)].assign(pixels, pixels + size_t(w) * size_t(h));
    }
    sdlPresent(pixels, w, h, c);
  };
  DebugStart d;
  d.map = "m0101";
  d.units = units;
  d.frames = count;
  // The cursor in the middle: no scrolling, so both runs show the same ground.
  d.eachFrame = [](int32_t frame) {
    current = frame;
    // Each frame as long as the game's locked rate makes it (1/15 s), with no sleep: the units step by
    // shell.frameLength, and headless frames a millisecond apart would leave a mech's legs where they were (MC1-60).
    shell.frameLength = 0.06666667f;
    std::array<int32_t, 4> pose{-1, -1, -1, -1};
    for (int32_t k = 0; k < 2; ++k) debugMechPose(k, &pose[size_t(2 * k)], &pose[size_t(2 * k + 1)]);
    if (frame >= 0) {
      if (mechPoses.size() <= size_t(frame)) mechPoses.resize(size_t(frame) + 1, {-1, -1, -1, -1});
      mechPoses[size_t(frame)] = pose;
    }
    if (frame != 1) return;
    int n = 0;
    SDL_Window** all = SDL_GetWindows(&n);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = all && n > 0 ? SDL_GetWindowID(all[0]) : 0;
    e.motion.x = 320;
    e.motion.y = 240;
    SDL_free(all);
    SDL_PushEvent(&e);
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  return frames;
}

TEST(mcg_shows_units_of_each_kind_on_a_map) {
  headless();
  const std::vector<std::vector<uint8_t>> bare = runMapFrames(false, 12);
  const std::vector<std::vector<uint8_t>> units = runMapFrames(true, 150);
  EXPECT(bare.size() >= 10 && units.size() >= 140);
  if (bare.size() < 10 || units.size() < 140) return;
  // Frame 8: the cursor long since in the middle, the view still.
  EXPECT(bare[8] == bare[9]);
  int differ = 0;
  for (size_t i = 0; i < bare[8].size(); ++i) differ += bare[8][i] != units[8][i];
  EXPECT(differ > 3000);  // twelve units' pixels, not a stray one
  // The units animate (each frame 1/15 s, set before the map's frame), and the step at frame 90 turns them and
  // changes their states.
  EXPECT(units[2] != units[60]);
  EXPECT(units[89] != units[91]);
  EXPECT(units[91] != units[149]);
  // Each mech animates (MC1-52): standing, then from the step at frame 90 starting to walk; its legs' frame moves
  // through at least three (the poses as the last update left them, read before each frame's input).
  EXPECT(mechPoses.size() >= 140);
  if (mechPoses.size() < 140) return;
  for (size_t k = 0; k < 2; ++k) {
    std::set<int32_t> legFrames, gestures;
    for (size_t f = 2; f < mechPoses.size(); ++f) {
      EXPECT(mechPoses[f][2 * k] != -1);
      legFrames.insert(mechPoses[f][2 * k + 1]);
      gestures.insert(mechPoses[f][2 * k]);
    }
    EXPECT(legFrames.size() >= 3);
    std::printf("  mech %zu: %zu gestures, %zu leg frames\n", k, gestures.size(), legFrames.size());
  }
}

// MC1-322: the setup kit's menu over the game (docs/setup-menu.md). Its keys open it; while it is open no game frame
// runs and the game's clock stands still (no catch-up after); DISPLAY saves the screen shape in mcg.cfg and switches the
// window to full screen as the menu closes, saved as prefs.cfg's DirectDraw.
namespace {
#if defined(__APPLE__)
constexpr SDL_Keycode kKitMod = SDLK_LGUI;
constexpr SDL_Scancode kKitModSc = SDL_SCANCODE_LGUI;
constexpr SDL_Keymod kKitModBit = SDL_KMOD_LGUI;
#else
constexpr SDL_Keycode kKitMod = SDLK_LALT;
constexpr SDL_Scancode kKitModSc = SDL_SCANCODE_LALT;
constexpr SDL_Keymod kKitModBit = SDL_KMOD_LALT;
#endif
void pushKey(bool down, SDL_Keycode k, SDL_Scancode sc, SDL_Keymod mod) {
  SDL_Event e{};
  e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  e.key.type = static_cast<SDL_EventType>(e.type);
  e.key.key = k, e.key.scancode = sc, e.key.mod = mod, e.key.down = down;
  int n = 0;
  SDL_Window** all = SDL_GetWindows(&n);
  e.key.windowID = all && n > 0 ? SDL_GetWindowID(all[0]) : 0;
  SDL_free(all);
  SDL_PushEvent(&e);
}
struct MenuRun {
  int32_t frame = -1, heldAt = -1, held = 0, openAt = -1;
  bool frameMovedWhileHeld = false;
  uint32_t ticksBefore = 0, ticksAfter = 0;
  uint64_t wallBefore = 0, wallAfter = 0;
  int32_t fullBefore = -1, fullAfter = -1;
  bool windowFullAfter = false;
  size_t keys = 0;
  float runningBefore = 0.0f, runningAfter = 0.0f;
  uint32_t heldFirst[3] = {}, heldLast[3] = {};
};
void readGameClocks(uint32_t* out) {
  out[0] = soundTime();
  out[1] = logScreenHooks.counter();
  out[2] = smk::clock ? smk::clock() : uint32_t(SDL_GetTicks());
}
MenuRun menuRun;
const std::pair<SDL_Keycode, SDL_Scancode> kMenuKeys[] = {
    {SDLK_DOWN, SDL_SCANCODE_DOWN},   {SDLK_RIGHT, SDL_SCANCODE_RIGHT}, {SDLK_RETURN, SDL_SCANCODE_RETURN},  // FIT MY SCREEN
    {SDLK_DOWN, SDL_SCANCODE_DOWN},   {SDLK_RETURN, SDL_SCANCODE_RETURN},                                   // ORIGINAL 4:3
    {SDLK_DOWN, SDL_SCANCODE_DOWN},   {SDLK_DOWN, SDL_SCANCODE_DOWN},   {SDLK_RETURN, SDL_SCANCODE_RETURN},  // FULLSCREEN
    {SDLK_ESCAPE, SDL_SCANCODE_ESCAPE}};
}  // namespace

TEST(mcg_setup_menu_holds_the_game_and_sets_the_display) {
  headless();
  const char* kitTest = SDL_getenv("RE_KIT_TEST");
  const std::string savedKitTest = kitTest ? kitTest : "";
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "RE_KIT_TEST");
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "REKIT_SPLASH_SECONDS", "0", true);  // MC1-325: no start splash
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_setup_menu";
  fs::remove_all(dir);
  const int32_t fullScreenBefore = shell.gFullScreen, segmentBefore = shell.globalGameSegment;
  menuRun = MenuRun{};
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = dir;
  o.mission = "mis0101";
  o.frames = 2000;
  o.eachFrame = [](int frame) {
    menuRun.frame = frame;
    if (menuRun.openAt < 0 && MissionStartTime != 0 && runningTime > 0.2f && frame >= 5) {
      menuRun.openAt = frame;
      menuRun.fullBefore = shell.gFullScreen;
      menuRun.ticksBefore = ::display.tickCount();
      menuRun.runningBefore = runningTime;
      menuRun.wallBefore = SDL_GetTicks();
      pushKey(true, SDLK_LSHIFT, SDL_SCANCODE_LSHIFT, SDL_KMOD_LSHIFT);
      pushKey(true, kKitMod, kKitModSc, SDL_Keymod(SDL_KMOD_LSHIFT | kKitModBit));
      pushKey(true, SDLK_F1, SDL_SCANCODE_F1, SDL_Keymod(SDL_KMOD_LSHIFT | kKitModBit));
      pushKey(false, SDLK_F1, SDL_SCANCODE_F1, SDL_Keymod(SDL_KMOD_LSHIFT | kKitModBit));
      pushKey(false, kKitMod, kKitModSc, SDL_KMOD_LSHIFT);
      pushKey(false, SDLK_LSHIFT, SDL_SCANCODE_LSHIFT, SDL_KMOD_NONE);
    }
    if (menuRun.openAt >= 0 && frame == menuRun.openAt + 2) {
      menuRun.ticksAfter = ::display.tickCount(), menuRun.wallAfter = SDL_GetTicks();
      menuRun.runningAfter = runningTime;
    }
    if (menuRun.openAt >= 0 && frame == menuRun.openAt + 20) {
      menuRun.fullAfter = shell.gFullScreen;
      int n = 0;
      SDL_Window** all = SDL_GetWindows(&n);
      menuRun.windowFullAfter = all && n > 0 && (SDL_GetWindowFlags(all[0]) & SDL_WINDOW_FULLSCREEN) != 0;
      SDL_free(all);
      ::display.postQuit();
    }
  };
  sdlfe::kitmenu::whileHeld() = [] {
    if (menuRun.held++ == 0) menuRun.heldAt = menuRun.frame, readGameClocks(menuRun.heldFirst);
    readGameClocks(menuRun.heldLast);
    if (menuRun.frame != menuRun.heldAt) menuRun.frameMovedWhileHeld = true;
    if (menuRun.held % 3 == 0 && menuRun.keys < std::size(kMenuKeys)) {
      const auto [k, sc] = kMenuKeys[menuRun.keys++];
      pushKey(true, k, sc, SDL_KMOD_NONE);
      pushKey(false, k, sc, SDL_KMOD_NONE);
    }
    SDL_Delay(5);
  };
  EXPECT(sdlfe::run_app(o) == 0);
  sdlfe::kitmenu::whileHeld() = nullptr;
  shell.gFullScreen = fullScreenBefore, shell.globalGameSegment = segmentBefore;
  if (!savedKitTest.empty()) SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "RE_KIT_TEST", savedKitTest.c_str(), true);
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "REKIT_SPLASH_SECONDS");
  // Held: every key went through, over many held frames, and no game frame ran meanwhile.
  EXPECT(menuRun.keys == std::size(kMenuKeys) && menuRun.held > 3 * int32_t(std::size(kMenuKeys)));
  EXPECT(menuRun.openAt >= 5 && menuRun.heldAt >= menuRun.openAt && menuRun.heldAt <= menuRun.openAt + 1);
  EXPECT(!menuRun.frameMovedWhileHeld);
  // The clock stood still: the wall clock went on for the held time, the game's moved by about a frame.
  EXPECT(menuRun.wallAfter - menuRun.wallBefore >= 5u * uint64_t(menuRun.held));
  EXPECT(menuRun.ticksAfter - menuRun.ticksBefore < 100);
  // The mission's clock (Scenario::update's timeGetTime) too, and the sound's, logistics' and the movies' clocks.
  EXPECT(menuRun.runningBefore > 0.0f && menuRun.runningAfter - menuRun.runningBefore < 0.1f);
  EXPECT(menuRun.heldLast[0] - menuRun.heldFirst[0] < 20u && menuRun.heldLast[2] - menuRun.heldFirst[2] < 20u);
  EXPECT(menuRun.heldLast[1] - menuRun.heldFirst[1] < logScreenHooks.frequency() / 50u);
  // DISPLAY: the shape saved for the next start, the window full screen once the menu closed, saved for the original.
  std::ifstream cfg(dir + "/mcg.cfg");
  const std::string cfgText((std::istreambuf_iterator<char>(cfg)), std::istreambuf_iterator<char>());
  EXPECT(cfgText.compare(0, 17, "resolution = off\n") == 0);
  EXPECT(cfgText.size() == 17 || cfgText.compare(17, 10, "display = ") == 0);  // MC1-424: the screen it ended on
  std::ifstream prefs(dir + "/prefs.cfg", std::ios::binary);
  const std::string prefsText((std::istreambuf_iterator<char>(prefs)), std::istreambuf_iterator<char>());
  EXPECT(prefsText.find("b DirectDraw=TRUE") != std::string::npos);
  EXPECT(menuRun.fullBefore == 0 && menuRun.fullAfter == 1 && menuRun.windowFullAfter);
  std::printf("  held %d frames, wall %llu ms, game clock %u ms, mission clock %.3f s (from %.3f)\n", menuRun.held,
              static_cast<unsigned long long>(menuRun.wallAfter - menuRun.wallBefore), menuRun.ticksAfter - menuRun.ticksBefore,
              double(menuRun.runningAfter - menuRun.runningBefore), double(menuRun.runningBefore));
}

namespace {
int honorbStages = 0;
bool sawNoMPlayer = false;
bool sawMission = false, sawSound = false, sawColors = false, sawGameSystem = false, sawDebugger = false;
aCallback* honorbQuit = nullptr;
int honorbFrames = 0;
void honorbFrame() {
  if (++honorbFrames >= 3) ::display.postQuit();
}
int32_t honorbUserInit() {
  const int32_t callbacksBefore = application->numCallbacks;
  const int32_t result = userInit();
  honorbStages |= 2;
  sawNoMPlayer = events.MPlayer == nullptr && launchedFromLobby == 0;  // 0x0075a7a0: made, deleted when not lobbied
  sawMission = events.mission != nullptr;
  sawSound = soundSystem != nullptr;
  sawColors = colorCallback != nullptr && colorCallback->execRoutine == cycleColors &&
              application->numCallbacks > callbacksBefore;
  sawGameSystem = GameSystemWindow != nullptr;
  sawDebugger = ABLDebuggerWindow != nullptr;
  honorbQuit = new aCallback;
  honorbQuit->setExec(honorbFrame);
  application->addCallback(honorbQuit);
  return result;
}
void honorbSystemInit() {
  systemInit();
  honorbStages |= 1;
}
void honorbUserDestroy() {
  application->removeCallback(honorbQuit);
  freeCallback(honorbQuit);
  honorbQuit = nullptr;
  honorbStages |= 4;
  userDestroy();
}

// The files of a folder: how many, and their sizes added.
std::pair<size_t, uintmax_t> folderSize(const fs::path& dir) {
  size_t count = 0;
  uintmax_t bytes = 0;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; it != end;
       it.increment(ec)) {
    if (!it->is_regular_file(ec)) continue;
    count++;
    bytes += it->file_size(ec);
  }
  return {count, bytes};
}

// A game folder of links to the player's copy, but for a system.cfg of its own.
fs::path linkedGame(const char* name, const std::string& systemCfg) {
  const fs::path dir = fs::path(MCG_TEST_TMP) / name;
  fs::remove_all(dir);
  fs::create_directories(dir);
  for (const auto& e : fs::directory_iterator(install()))
    if (e.path().filename() != "system.cfg") fs::create_symlink(fs::absolute(e.path()), dir / e.path().filename());
  std::ofstream(dir / "system.cfg", std::ios::binary) << systemCfg;
  return dir;
}

// What WinMain runs with the original's own systemInit, userInit and userDestroy, in the folder given and a write
// folder of its own: the stages it reached.
int runHonorB(const fs::path& game, const fs::path& write) {
  honorbStages = 0;
  honorbFrames = 0;
  sawMission = sawSound = sawColors = sawGameSystem = sawDebugger = sawNoMPlayer = false;
  GameSystemWindow = nullptr;  // the original never lets go of it (docs/discoveries.md): the last run's is gone
  const fs::path before = fs::current_path();
  fs::current_path(game);
  fs::create_directories(write);
  setWriteFolder(write.string());
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  sdlfe::useNetDirectPlay();
  installHonorB();
  gameHooks.systemInit = honorbSystemInit;
  gameHooks.userInit = honorbUserInit;
  gameHooks.userDestroy = honorbUserDestroy;
  char line[] = "";
  const int code = WinMain(line);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  sessionManagerHooks.createDirectPlay = nullptr;
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  return code;
}
}  // namespace

// The program started the way a player starts it (no debug option): systemInit, userInit and userDestroy are the
// original's (docs/startup.md): the settings read from the game's own system.cfg and prefs.cfg, the CD check passed by
// the player's copy, the sound system, the color cycling and the mission made, and all of it taken down again, with
// nothing written into the game's folder.
TEST(mcg_starts_and_shuts_down_with_the_originals_own_functions) {
  headless();
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_honorb";
  fs::remove_all(write);
  const auto before = folderSize(install());
  EXPECT(runHonorB(install(), write) == 0);
  EXPECT(honorbStages == 7 && sawNoMPlayer);
  EXPECT(sawMission && sawSound && sawColors);
  EXPECT(!sawGameSystem && !sawDebugger);
  // Everything made is gone again.
  EXPECT(events.mission == nullptr);
  EXPECT(soundSystem == nullptr);
  EXPECT(colorCallback == nullptr);
  EXPECT(ABLDebuggerWindow == nullptr);
  EXPECT(events.MPlayer == nullptr && launchedFromLobby == 0);
  EXPECT(numFastFiles == 0 && maxFastFiles == 0);
  // The settings of the game's system.cfg (the shipped one's), and the disc's paths now the game's own.
  EXPECT(systemHeapSize == 4095999 && guiHeapSize == 4095999 && LogisticsHeapSize == 16777215);
  EXPECT(std::strcmp(savePath, "data\\savegame\\") == 0);
  EXPECT(std::strcmp(saveTempPath, "data\\savegame\\temp\\") == 0);
  EXPECT(std::strcmp(CDspritePath, "data\\sprites\\") == 0);
  EXPECT(std::strcmp(CDmoviePath, "data\\movies\\") == 0);
  EXPECT(std::strcmp(missionName, "MechCmdr1") == 0);
  EXPECT(fs::is_directory(write / "data" / "savegame" / "temp"));
  EXPECT(folderSize(install()) == before);
}

// The program started straight into a mission (--mission mis0101, docs/mission-start.md), in a process of its own so a
// crash is a failed test, not a dead test binary: it runs frames, takes screenshots, and ends by itself with no assert.
#ifndef _WIN32
std::string runProgram(const std::string& args, int& status) {
  const std::string cmd = std::string("SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy ASAN_OPTIONS=detect_leaks=0 '") +
                          MCG_PROGRAM + "' " + args + " 2>&1";
  std::string out;
  if (FILE* pipe = popen(cmd.c_str(), "r")) {
    char buf[512];
    while (size_t n = fread(buf, 1, sizeof buf, pipe)) out.append(buf, n);
    status = pclose(pipe);
  } else {
    status = -1;
  }
  return out;
}

// MC1-258: the campaign plays from the main menu through mission 1, its results and the next briefing into mission 2,
// driven by the script runner (docs/shell.md), headless, in a process of its own, with no assert. The shots are
// compared by the screen's regions: the briefing's chrome is the same on each briefing, mission 2 stands still between
// its two shots, the results differ from the mission, and the saves land in the write folder.
uint32_t regionHash(const std::vector<uint8_t>& tga, int x0, int y0, int x1, int y1) {
  uint32_t h = 2166136261u;
  for (int y = y0; y < y1; y++)
    for (int x = x0; x < x1; x++) h = (h ^ tga[18 + 768 + size_t(y) * 640 + size_t(x)]) * 16777619u;
  return h;
}

TEST(mcg_campaign_plays_into_mission_2) {
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_campaign";
  fs::remove_all(write);
  fs::create_directories(write);
  {
    std::ofstream script(write / "campaign.txt");
    script << "600 shot\n700 click 480 160\n1200 drag 90 375 260 60\n1300 shot\n1400 click 585 337\n1700 shot\n"
              "2000 win 4\n2200 shot\n2300 click 540 30\n2800 shot\n3000 drag 90 375 260 60\n3300 shot\n"
              "3400 click 585 337\n3900 shot\n4300 shot\n4301 quit\n";
  }
  int status = 0;
  const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() + "' --script '" +
                                         (write / "campaign.txt").string() + "'",
                                     status);
  // A failed run says what it saw (the status, the program's last lines, each shot's regions) and keeps its folder.
  struct Report {
    const fs::path& write;
    const int& status;
    const std::string& out;
    const decltype(check::failures) before = check::failures;
    ~Report() {
      if (check::failures == before) return;
      std::printf("  campaign run: status %d, output ends: %s\n", status,
                  out.substr(out.size() > 300 ? out.size() - 300 : 0).c_str());
      for (int i = 1; i <= 8; i++) {
        char name[32];
        std::snprintf(name, sizeof name, "scrn%04d.tga", i);
        const std::vector<uint8_t> tga = readAll((write / name).string());
        if (tga.size() != 18 + 768 + 640 * 480) {
          std::printf("  shot %d: %zu bytes\n", i, tga.size());
          continue;
        }
        std::printf("  shot %d: whole %08x menu %08x right %08x\n", i, regionHash(tga, 0, 0, 640, 480),
                    regionHash(tga, 0, 14, 208, 90), regionHash(tga, 130, 0, 640, 480));
      }
      const fs::path kept = write.parent_path() / "mcg_campaign_failed";
      std::error_code ec;
      fs::remove_all(kept, ec);
      fs::copy(write, kept, fs::copy_options::recursive, ec);
      std::printf("  the run's folder is kept in %s\n", kept.string().c_str());
    }
  } report{write, status, out};
  EXPECT(status == 0);
  EXPECT(out.find("ssert") == std::string::npos && out.find("Fatal") == std::string::npos);
  std::vector<std::vector<uint8_t>> shot;
  for (int i = 1; i <= 8; i++) {
    char name[32];
    std::snprintf(name, sizeof name, "scrn%04d.tga", i);
    shot.push_back(readAll((write / name).string()));
    EXPECT(shot.back().size() == 18 + 768 + 640 * 480);
    if (shot.back().size() != 18 + 768 + 640 * 480) return;
  }
  const auto menu = [&](int i) { return regionHash(shot[size_t(i)], 0, 14, 208, 90); };
  const auto whole = [&](int i) { return regionHash(shot[size_t(i)], 0, 0, 640, 480); };
  EXPECT(menu(0) == 0xa26014e1u);  // the main menu
  EXPECT(menu(1) == menu(4) && menu(4) == menu(5));  // the briefing's chrome, both briefings
  EXPECT(menu(1) != menu(0));
  EXPECT(regionHash(shot[6], 130, 0, 640, 480) == regionHash(shot[7], 130, 0, 640, 480));  // mission 2, at rest (the minimap's strip animates)
  EXPECT(regionHash(shot[6], 130, 0, 640, 480) == 0x35c00b58u);  // left of it, the one thing that varies
  EXPECT(whole(2) != whole(6) && whole(3) != whole(2) && whole(3) != whole(6));  // mission 1, its results, mission 2
  const fs::path saves = write / "data" / "savegame";
  EXPECT(fs::exists(saves / "start1.pkk") && fs::exists(saves / "start2.pkk") && fs::exists(saves / "MIS0101.pkk"));
}

// MC1-295: the first campaign's missions 1 to 3 played from the main menu to their results, with real orders (Hunter sent to a spot, then each of three
// mechs sent across the map twice) and a scripted win, headless in a process of its own: no assert, no error file, status
// 0, and each mission's saves in the write folder. `play` is the steps each mission is played before the win.
// `extra` is the briefing's added width (MC1-346): the begin button is that much further right.
std::string campaignScript(int play, int extra = 0, int missions = 3, bool visit = false) {
  std::ostringstream s;
  int t = 600;
  s << t << " shot\n";
  t += 100;
  s << t << " click 480 160\n";
  t += 500;
  const int icons[3][2] = {{28, 440}, {68, 440}, {108, 440}};
  const int first[3][2] = {{470, 340}, {500, 300}, {440, 380}};
  const int second[3][2] = {{400, 150}, {550, 200}, {350, 350}};
  for (int mission = 0; mission < missions; mission++) {
    if (visit && mission == 3) {  // mission 4's briefing: Purchasing, the Mech Bay, back to the briefing (nothing changed)
      const int visits[3][2] = {{60, 62}, {60, 80}, {60, 43}};
      for (const auto& click : visits) {
        s << t << " click " << click[0] << ' ' << click[1] << "\n";
        t += 150;
        s << t << " shot\n";
        t += 60;
      }
    }
    s << t << " drag 90 375 260 60\n";
    t += 40;
    s << t << " drag 45 375 315 60\n";
    t += 40;
    s << t << " drag 35 370 260 105\n";
    t += 60;
    s << t << " shot\n";
    t += 100;
    s << t << " click " << 585 + extra << " 337\n";
    t += 400;
    s << t << " shot\n";
    t += 60;
    // Hunter alone, to a spot inside every mission's drop area: the `state` lines before and after give his places.
    s << t << " click " << icons[0][0] << ' ' << icons[0][1] << "\n";
    t += 30;
    s << t << " state\n";
    t += 10;
    s << t << " click 250 160\n";
    t += 300;
    s << t << " state\n";
    t += 10;
    for (int k = 0; k < 3; k++) {
      s << t << " click " << icons[k][0] << ' ' << icons[k][1] << "\n";
      t += 30;
      s << t << " click " << first[k][0] << ' ' << first[k][1] << "\n";
      t += 30;
    }
    t += play / 3;
    s << t << " shot\n";
    for (int k = 0; k < 3; k++) {
      s << t + 10 << " click " << icons[k][0] << ' ' << icons[k][1] << "\n";
      t += 30;
      s << t + 10 << " click " << second[k][0] << ' ' << second[k][1] << "\n";
      t += 30;
    }
    t += play / 3;
    s << t + 1 << " shot\n";
    t += play / 3 + 10;
    s << t << " win 4\n";
    t += 200;
    s << t << " shot\n";
    t += 100;
    s << t << " click 540 30\n";
    t += 500;
    s << t << " shot\n";
    t += 100;
  }
  s << t << " quit\n";
  return s.str();
}

// `missions` missions from the main menu; with `visit`, mission 4's briefing visits Purchasing and the Mech Bay (three
// more shots) before the lance is deployed. Per mission: the deployment, its first step, two later ones, the results
// and the next briefing (six shots, then three more once), and two `state` lines.
void playMissions(int play, const char* folder, int missions, bool visit) {
  const fs::path write = fs::path(MCG_TEST_TMP) / folder;
  fs::remove_all(write);
  fs::create_directories(write);
  { std::ofstream(write / "campaign.txt") << campaignScript(play, 0, missions, visit); }
  int status = 0;
  const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() + "' --script '" +
                                         (write / "campaign.txt").string() + "'",
                                     status);
  EXPECT(status == 0);
  EXPECT(out.find("ssert") == std::string::npos && out.find("Fatal") == std::string::npos);
  EXPECT(!fs::exists(write / "default.err"));
  const fs::path saves = write / "data" / "savegame";
  for (int mission = 1; mission <= missions; mission++) {
    char name[32];
    std::snprintf(name, sizeof name, "MIS01%02d.pkk", mission);
    EXPECT(fs::exists(saves / name));
    std::snprintf(name, sizeof name, "start%d.pkk", mission);
    EXPECT(fs::exists(saves / name));
  }
  const int visitShots = visit ? 3 : 0;
  const int shots = 1 + 6 * missions + visitShots;
  std::vector<std::vector<uint8_t>> shot;
  for (int i = 1; i <= shots; i++) {
    char name[32];
    std::snprintf(name, sizeof name, "scrn%04d.tga", i);
    shot.push_back(readAll((write / name).string()));
    EXPECT(shot.back().size() == 18 + 768 + 640 * 480);
    if (shot.back().size() != 18 + 768 + 640 * 480) return;
  }
  const auto whole = [&](int i) { return regionHash(shot[size_t(i)], 0, 0, 640, 480); };
  // The selected mech's place, before and after the move order, from each mission's two `state` lines.
  std::vector<std::string> places;
  for (size_t at = out.find("\n  part "); at != std::string::npos; at = out.find("\n  part ", at + 1))
    places.push_back(out.substr(at + 1, out.find('\n', at + 1) - at - 1));
  EXPECT(places.size() == size_t(2 * missions));
  if (places.size() == size_t(2 * missions))
    for (int mission = 0; mission < missions; mission++) EXPECT(places[size_t(2 * mission)] != places[size_t(2 * mission) + 1]);
  for (int mission = 0; mission < missions; mission++) {
    const int base = 1 + 6 * mission + (visit && mission >= 3 ? visitShots : 0);  // the deployment, then the steps
    EXPECT(whole(base) != whole(base + 1));
    EXPECT(whole(base + 1) != whole(base + 4) && whole(base + 4) != whole(base + 5));
    EXPECT(whole(base + 1) != whole(base + 2));
  }
}

void playThreeMissions(int play, const char* folder) { playMissions(play, folder, 3, false); }

// MC1-296: the game closed with the mission results screen up (a win, then the program's quit): it ends with status 0 and
// no error file. The results screen is a child of the screen window until the mission's destroy closes it (docs/fixes.md).
TEST(mcg_quits_from_the_results_screen) {
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_quit_results";
  fs::remove_all(write);
  fs::create_directories(write);
  { std::ofstream(write / "quit.txt") << "700 click 480 160\n1200 drag 90 375 260 60\n1400 click 585 337\n1800 win 4\n2000 shot\n2100 quit\n"; }
  int status = 0;
  const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() + "' --script '" +
                                         (write / "quit.txt").string() + "'",
                                     status);
  EXPECT(status == 0);
  EXPECT(out.find("ssert") == std::string::npos && out.find("Fatal") == std::string::npos);
  EXPECT(!fs::exists(write / "default.err"));
  EXPECT(fs::exists(write / "scrn0001.tga"));
}

TEST(mcg_campaign_plays_missions_1_to_3) { playThreeMissions(600, "mcg_campaign_three"); }

TEST(mcg_campaign_plays_missions_1_to_3_all) { playThreeMissions(2400, "mcg_campaign_three_all"); }

// MC1-300: on from the third mission's results through missions 4 to 6, with a visit to Purchasing and the Mech Bay in mission 4's briefing.
TEST(mcg_campaign_plays_missions_1_to_6) { playMissions(600, "mcg_campaign_six", 6, true); }

TEST(mcg_campaign_plays_missions_1_to_6_all) { playMissions(2400, "mcg_campaign_six_all", 6, true); }

TEST(mcg_mission_start_draws_frame_1) {
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_mission";
  fs::remove_all(write);
  int status = 0;
  const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() +
                                         "' --mission mis0101 --frames 1 --screenshot-frame 1",
                                     status);
  EXPECT(out.find("ssert") == std::string::npos && out.find("Fatal") == std::string::npos);
  const std::vector<uint8_t> tga = readAll((write / "scrn0001.tga").string());
  EXPECT(tga.size() == 18 + 768 + 640 * 480);
  if (tga.size() != 18 + 768 + 640 * 480) return;
  // The interface's tactical panel (top left, 150 x 240) and the lance bar (bottom left, 155 x 60) are drawn: many
  // colors in each, not one fill.
  const auto colors = [&](int x0, int y0, int x1, int y1) {
    std::set<uint8_t> seen;
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x) seen.insert(tga[18 + 768 + size_t(479 - y) * 640 + x]);
    return seen.size();
  };
  EXPECT(colors(0, 0, 150, 240) >= 8);
  EXPECT(colors(0, 420, 155, 480) >= 8);
}

// MC1-223: the pilots' brains run (their scripts read each mover's weapons through the real classes) for 300 turns.
TEST(mcg_mission_runs_300_frames) {
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_mission_run";
  fs::remove_all(write);
  int status = 0;
  const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() +
                                         "' --mission mis0101 --frames 300 --screenshot-frame 300",
                                     status);
  EXPECT(status == 0);
  EXPECT(out.find("ssert") == std::string::npos && out.find("Fatal") == std::string::npos);
  EXPECT(readAll((write / "scrn0001.tga").string()).size() == 18 + 768 + 640 * 480);
}

// MC1-224: the camera follows its mover (0x6aebc3 on) and the cursor starts mid-screen, so the main view shows the
// terrain, not black (index 16), after 300 turns.
TEST(mcg_mission_main_view_shows_terrain) {
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_mission_view";
  fs::remove_all(write);
  int status = 0;
  runProgram("--game '" + install() + "' --write-dir '" + write.string() +
                 "' --mission mis0101 --frames 300 --screenshot-frame 300",
             status);
  EXPECT(status == 0);
  const std::vector<uint8_t> tga = readAll((write / "scrn0001.tga").string());
  EXPECT(tga.size() == 18 + 768 + 640 * 480);
  if (tga.size() != 18 + 768 + 640 * 480) return;
  int lit = 0;
  for (int y = 250; y < 400; ++y)  // the picture is stored bottom-up: rows 80..230 from the top, right of the panel
    for (int x = 200; x < 600; ++x)
      if (tga[18 + 768 + size_t(479 - y) * 640 + size_t(x)] != 16) ++lit;
  EXPECT(lit > 150 * 400 * 9 / 10);
}

// MC1-279 (N12): two rebuilds play a network game over this machine's loopback, each headless in its own process,
// through the real menus (docs/testing.md, "Two rebuilds over the network"): one hosts, the other finds the game on
// the LAN and joins; the host puts both on teams in the lobby and loads Arena; each buys a mech and a pilot, pairs
// them, turns the briefing to its mission page and back to the operation's (MC1-298: the chat window and the lobby
// timers) and deploys; both play the mission until the joiner leaves it (Escape, Enter), which ends it for both; both
// pass the results to the main menu and quit there. The scripts' waits keep the two in step.
const char* kNetLogistics =
    "2500 wait screen 3\n2700 click 105 61\n2900 drag 300 60 100 200\n3000 click 316 299\n3150 click 200 190\n"
    "3300 drag 300 50 100 200\n3450 click 316 299\n3600 click 105 79\n3750 click 200 125\n"
    "3850 drag 60 122 420 240\n4000 click 200 190\n4100 drag 60 122 265 65\n4250 click 105 43\n"
    "4320 click 201 280\n4360 click 201 160\n4400 drag 36 375 260 60\n4550 click 570 337\n4600 wait mission 7\n";

std::string lastLine(const std::string& out, const std::string& prefix) {
  const size_t at = out.rfind(prefix);
  return at == std::string::npos ? std::string() : out.substr(at, out.find('\n', at) - at);
}

TEST(mcg_network_game_two_rebuilds) {
  const fs::path host = fs::path(MCG_TEST_TMP) / "mcg_net_host", join = fs::path(MCG_TEST_TMP) / "mcg_net_join";
  fs::remove_all(host);
  fs::remove_all(join);
  fs::create_directories(host);
  fs::create_directories(join);
  const char* logistics = kNetLogistics;
  const char* hostMission = "4700 chat Mission hello from the host\n5000 chatlog\n";
  const char* ending = "5500 wait mission 6\n5600 click 537 30\n5800 wait mission 3\n5900 wait screen 1\n6000 click 480 393\n";
  {
    std::ofstream h(host / "host.txt");
    h << "600 click 480 218\n750 click 477 228\n900 click 366 268\n1050 click 557 325\n1200 click 557 315\n"
         "1300 wait players 2\n1400 click 560 253\n1500 wait screen 8\n1520 click 60 312\n1550 chat Lobby hello from the host\n"
         "1680 chatlog\n1700 drag 60 361 340 315\n1800 drag 60 361 535 315\n"
         "1900 click 310 218\n2100 click 375 177\n2200 click 568 397\n2400 click 540 445\n"
      << logistics << hostMission << ending;
    std::ofstream j(join / "join.txt");
    j << "600 click 480 218\n750 click 477 228\n900 click 366 268\n1100 wait games 1\n1150 click 400 176\n"
         "1300 click 557 303\n1400 wait players 2\n1500 wait screen 8\n1520 click 60 312\n1600 chatlog\n"
         "1620 chat Lobby reply from the joiner\n"
      << logistics << "4650 lobbygame\n4900 chatlog\n4950 chat Mission reply from the joiner\n5200 key 27\n5300 key 13\n" << ending;
  }
  const auto args = [](const fs::path& write, const char* script, const char* net) {
    return "--game '" + install() + "' --write-dir '" + write.string() + "' --script '" + (write / script).string() +
           "' --frames 20000 " + net;
  };
  int hostStatus = 0, joinStatus = 0;
  std::string hostOut;
  std::thread hosting([&] { hostOut = runProgram(args(host, "host.txt", "--host"), hostStatus); });
  SDL_Delay(3000);
  const std::string joinOut = runProgram(args(join, "join.txt", "--join 127.0.0.1"), joinStatus);
  hosting.join();
  struct Report {
    const std::string &hostOut, &joinOut;
    const decltype(check::failures) before = check::failures;
    ~Report() {
      if (check::failures == before) return;
      std::printf("  host's run ends: %s\n  joiner's run ends: %s\n",
                  hostOut.substr(hostOut.size() > 1500 ? hostOut.size() - 1500 : 0).c_str(),
                  joinOut.substr(joinOut.size() > 1500 ? joinOut.size() - 1500 : 0).c_str());
    }
  } report{hostOut, joinOut};
  for (const std::string* out : {static_cast<const std::string*>(&hostOut), &joinOut}) {
    EXPECT(out->find("ssert") == std::string::npos && out->find("SSERT") == std::string::npos);
    EXPECT(out->find("Fatal") == std::string::npos);
    EXPECT(out->find("wait timed out") == std::string::npos);
    EXPECT(out->find(", players 2") != std::string::npos);  // in one session
    EXPECT(out->find("mission 7, screen 3") != std::string::npos);  // the mission
    EXPECT(out->find("mission 6, screen 3") != std::string::npos);  // its results
  }
  EXPECT(lastLine(hostOut, "mcg script: step").find("mission 3, screen 1, games 0, players 0") != std::string::npos);
  EXPECT(hostStatus == 0);
  // MC1-350: the joiner's script made it a lobby game (isMPlayerGame, as a DirectPlay lobby's launch does) and its player is
  // held after the mission: back in logistics killTheGame ends the process at once (status 1), where the host quits by its
  // script at the main menu
  EXPECT(joinStatus == (1 << 8));  // pclose's status: exit code 1
  EXPECT(lastLine(joinOut, "mcg script: step").find("mission 6") != std::string::npos);
  EXPECT(joinOut.find("games 1, players 1") != std::string::npos);  // the joiner found the host's game on the LAN
  // MC1-350: each side's chat window shows the other's line (the script's chatlog prints the last line a chat window drew),
  // in the lobby and in the mission
  EXPECT(joinOut.find(": Lobby hello from the host\n") != std::string::npos);
  EXPECT(hostOut.find(": Lobby reply from the joiner\n") != std::string::npos);
  EXPECT(joinOut.find(": Mission hello from the host\n") != std::string::npos);
  EXPECT(hostOut.find(": Mission reply from the joiner\n") != std::string::npos);
}

// MC1-299: two rebuilds see the same battle. The same lobby and logistics as above on their own ports (--net-port, so this
// can run beside the other), then in the mission each side orders its own mech to move (the script's `move PART X Y`, the
// order a click on the ground sends) and, once both have stopped, to attack the other's (`attack PART TARGET`, the order a
// click on an enemy sends); the mechs walk to each other and fight until one is disabled, which ends the mission. Each
// process prints both mechs' places (`world`) and what each has lost (`damage`). Checked in both outputs: the places agree
// within a few meters (the start, after the moves) and every mech has moved by about what was ordered; both mechs have lost
// armor, the two processes agreeing on how much; no assert, error or timed-out wait; both reach the results and the main menu.
struct NetMover {
  int part = 0;
  double x = 0, y = 0;
};
struct NetLoss {
  double armor = 0, structure = 0;
  int status = 0;
};

TEST(mcg_network_battle_two_rebuilds) {
  const fs::path host = fs::path(MCG_TEST_TMP) / "mcg_battle_host", join = fs::path(MCG_TEST_TMP) / "mcg_battle_join";
  fs::remove_all(host);
  fs::remove_all(join);
  fs::create_directories(host);
  fs::create_directories(join);
  const char* logistics = kNetLogistics;
  const auto both = [&](const char* hostOrder, const char* joinOrder, int frame, std::ostringstream& h, std::ostringstream& j) {
    h << frame << ' ' << hostOrder << '\n';
    j << frame << ' ' << joinOrder << '\n';
  };
  std::ostringstream hostMission, joinMission;
  hostMission << "4700 world\n";
  joinMission << "4700 world\n";
  both("move 512 -1100 -1100", "move 896 1500 800", 4720, hostMission, joinMission);
  hostMission << "5700 world\n";
  joinMission << "5700 world\n";
  both("attack 512 896", "attack 896 512", 5720, hostMission, joinMission);
  for (int frame = 6000; frame <= 9800; frame += 200) {
    hostMission << frame << " damage\n";
    joinMission << frame << " damage\n";
  }
  const char* ending = "10000 wait mission 6\n10100 click 537 30\n10300 wait mission 3\n10400 wait screen 1\n10500 click 480 393\n";
  const int port = 28100;
  {
    std::ofstream h(host / "host.txt");
    h << "600 click 480 218\n750 click 477 228\n900 click 366 268\n1050 click 557 325\n1200 click 557 315\n"
         "1300 wait players 2\n1400 click 560 253\n1500 wait screen 8\n"
         "1700 drag 60 361 340 315\n1800 drag 60 361 535 315\n"
         "1900 click 310 218\n2100 click 375 177\n2200 click 568 397\n2400 click 540 445\n"
      << logistics << hostMission.str() << ending;
    std::ofstream j(join / "join.txt");
    j << "600 click 480 218\n750 click 477 228\n900 click 366 268\n1100 wait games 1\n1150 click 400 176\n"
         "1300 click 557 303\n1400 wait players 2\n1500 wait screen 8\n"
      << logistics << joinMission.str() << ending;
  }
  const auto args = [&](const fs::path& write, const char* script, const std::string& net) {
    return "--game '" + install() + "' --write-dir '" + write.string() + "' --script '" + (write / script).string() +
           "' --frames 20000 --net-port " + std::to_string(port) + " " + net;
  };
  int hostStatus = 0, joinStatus = 0;
  std::string hostOut;
  std::thread hosting([&] { hostOut = runProgram(args(host, "host.txt", "--host"), hostStatus); });
  SDL_Delay(3000);
  const std::string joinOut = runProgram(args(join, "join.txt", "--join 127.0.0.1:" + std::to_string(port)), joinStatus);
  hosting.join();
  struct Report {
    const std::string &hostOut, &joinOut;
    const decltype(check::failures) before = check::failures;
    ~Report() {
      if (check::failures == before) return;
      std::printf("  host's run ends: %s\n  joiner's run ends: %s\n",
                  hostOut.substr(hostOut.size() > 2500 ? hostOut.size() - 2500 : 0).c_str(),
                  joinOut.substr(joinOut.size() > 2500 ? joinOut.size() - 2500 : 0).c_str());
    }
  } report{hostOut, joinOut};
  EXPECT(hostStatus == 0);
  EXPECT(joinStatus == 0);
  std::map<int, std::vector<NetMover>> worlds[2];             // frame -> the movers each `world` listed
  std::map<int, std::map<int, NetLoss>> losses[2];            // frame -> part -> what was lost
  unsigned results[2] = {0, 0};                              // the scenario's result at the last `damage`
  int side = 0;
  for (const std::string* out : {static_cast<const std::string*>(&hostOut), &joinOut}) {
    EXPECT(out->find("ssert") == std::string::npos && out->find("SSERT") == std::string::npos);
    EXPECT(out->find("Fatal") == std::string::npos);
    EXPECT(out->find("wait timed out") == std::string::npos);
    EXPECT(lastLine(*out, "mcg script: step").find("mission 3, screen 1, games 0, players 0") != std::string::npos);
    std::istringstream lines(*out);
    std::vector<NetMover> pending;
    for (std::string text; std::getline(lines, text);) {
      std::istringstream line(text);
      std::string word;
      line >> word;
      if (word == "mover") {
        NetMover m;
        std::string at;
        line >> m.part >> word >> word >> at >> m.x >> m.y;  // "mover P class C at X Y Z ..."
        pending.push_back(m);
      } else if (word == "world") {
        int frame = 0;
        line >> frame;  // "world F:"
        worlds[side][frame] = pending;
        pending.clear();
      } else if (word == "damage") {
        int frame = 0, part = 0;
        std::string w;
        NetLoss loss;
        if (text.find(": result ") != std::string::npos) {
          line >> frame >> w >> w >> results[side];
          continue;
        }
        line >> frame >> w >> w >> part >> w >> w >> loss.armor >> w >> w >> loss.structure >> w >> loss.status;  // "damage F: part P armor lost A structure lost S"
        losses[side][frame][part] = loss;
      }
    }
    ++side;
  }
  const auto place = [&](int s, int frame, int part, NetMover* out) {
    const auto at = worlds[s].find(frame);
    if (at == worlds[s].end()) return false;
    for (const NetMover& m : at->second)
      if (m.part == part) return *out = m, true;
    return false;
  };
  const double starts[2][2] = {{-1250, -1250}, {1625, 925}};
  const int parts[2] = {512, 896};
  const double moved[2][2] = {{-1100, -1100}, {1500, 800}};
  for (int k = 0; k < 2; ++k) {
    NetMover a0, b0, a1, b1;
    const bool found = place(0, 4700, parts[k], &a0) && place(1, 4700, parts[k], &b0) && place(0, 5700, parts[k], &a1) &&
                       place(1, 5700, parts[k], &b1);
    EXPECT(found);
    if (!found) continue;
    EXPECT(std::fabs(a0.x - starts[k][0]) < 1 && std::fabs(a0.y - starts[k][1]) < 1 && std::fabs(b0.x - a0.x) < 1 && std::fabs(b0.y - a0.y) < 1);
    EXPECT(std::hypot(a1.x - starts[k][0], a1.y - starts[k][1]) > 100);                     // it moved
    EXPECT(std::hypot(a1.x - moved[k][0], a1.y - moved[k][1]) < 60);                        // to about where it was sent
    EXPECT(std::hypot(a1.x - b1.x, a1.y - b1.y) < 8);                                       // and the other process sees it there
    if (std::hypot(a1.x - b1.x, a1.y - b1.y) >= 8)
      std::printf("  part %d at %.1f %.1f on the host, %.1f %.1f on the joiner\n", parts[k], a1.x, a1.y, b1.x, b1.y);
  }
  for (int s = 0; s < 2; ++s) EXPECT(!losses[s].empty());
  EXPECT(results[0] != 0 && results[0] == results[1]);
  if (losses[0].empty() || losses[1].empty()) return;
  bool loserOnHost = false;
  for (int k = 0; k < 2; ++k) {
    NetLoss last[2];
    for (int s = 0; s < 2; ++s)
      for (const auto& [frame, byPart] : losses[s])
        if (byPart.count(parts[k])) last[s] = byPart.at(parts[k]);  // the last print: the most it lost
    EXPECT(last[0].armor > 5 && last[1].armor > 5);                                          // the hits landed on both sides
    EXPECT(std::fabs(last[0].armor - last[1].armor) <= std::max(10.0, 0.2 * last[0].armor));  // and both count the same
    if (std::fabs(last[0].armor - last[1].armor) > std::max(10.0, 0.2 * last[0].armor))
      std::printf("  part %d lost %.1f armor on the host, %.1f on the joiner\n", parts[k], last[0].armor, last[1].armor);
    // The mission ends for the joiner when the server's end message (0x00607150) arrives, and the server's hits and mech states
    // go out only on their timers (updateClients 0x00608510): the joiner's last picture of a mech is never ahead of the host's.
    EXPECT(last[1].armor <= last[0].armor + 0.01 && last[1].structure <= last[0].structure + 0.01);
    EXPECT(last[1].status <= last[0].status);
    if (last[1].structure > last[0].structure + 0.01 || last[1].status > last[0].status)
      std::printf("  part %d: host %.1f structure status %d, joiner %.1f status %d\n", parts[k], last[0].structure,
                  last[0].status, last[1].structure, last[1].status);
    loserOnHost = loserOnHost || last[0].status >= 1;
  }
  EXPECT(loserOnHost);  // the mission ended with a mech disabled or destroyed
}

// MC1-297: the SDL front end installs multiPlayerHooks.asyncKeyState (the stand-in for GetAsyncKeyState 0x0077a21c) for
// the length of a run and puts the old one back; the hook pumps SDL's events and answers from winput's key state
// (docs/fixes.md, StartMultiplayerGame). Both callers of the hook run before the window exists, where SDL has no keyboard
// (docs/multiplayer-port.md), so the hook itself is tested: a pushed Escape reads as pressed, once, then held, then up.
TEST(mcg_async_key_state_hook_reads_sdl_escape) {
  headless();
  static bool installed = false;
  installed = false;
  const auto start = gameHooks.startMultiplayerGame;
  gameHooks.startMultiplayerGame = [](char*) -> int32_t {
    installed = multiPlayerHooks.asyncKeyState != nullptr;
    return 0;
  };
  EXPECT(multiPlayerHooks.asyncKeyState == nullptr);
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = std::string(MCG_TEST_TMP) + "/mcg_async_key";
  o.commandLine = "-network x";
  o.frames = 2;
  sdlfe::run_app(o);
  EXPECT(installed);
  EXPECT(multiPlayerHooks.asyncKeyState == nullptr);  // put back
  gameHooks.startMultiplayerGame = start;

  EXPECT(SDL_InitSubSystem(SDL_INIT_VIDEO));
  winput::reset();
  const auto push = [](bool down) {
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = SDL_SCANCODE_ESCAPE;
    e.key.down = down;
    EXPECT(SDL_PushEvent(&e));
  };
  EXPECT(sdlfe::asyncKeyState(0x1b) == 0);
  push(true);
  EXPECT(uint16_t(sdlfe::asyncKeyState(0x1b)) == 0x8001);  // down, and pressed since the last call
  EXPECT(uint16_t(sdlfe::asyncKeyState(0x1b)) == 0x8000);  // held
  push(false);
  EXPECT(sdlfe::asyncKeyState(0x1b) == 0);
  SDL_QuitSubSystem(SDL_INIT_VIDEO);
  winput::reset();
}

// MC1-311: the widescreen upgrade (docs/widescreen.md, ours): the real SDL display opened at each output with the
// frame sharply scaled in it, and a window point mapped to the frame's (the frame's corners, its middle, the bars
// clamped); off, the window is the frame's; the wider and taller frames (MC1-313) map too.
TEST(sdl_widescreen_mouse_through_the_window) {
  headless();
  namespace ws = upgrades::widescreen;
  const Display saved = display;
  const ws::Settings savedSetting = ws::settings();
  sdlfe::useSdlDisplay();
  for (const auto& out : {std::pair{1280, 720}, std::pair{1920, 1080}, std::pair{3840, 2160}}) {
    ws::settings() = {out.first, out.second};
    EXPECT(display.open("mcg widescreen", 640, 480, false));
    const ws::Fit f = ws::fit(out.first, out.second, 640, 480);
    int32_t x = -1, y = -1;
    EXPECT(sdlfe::mouseFromWindow(float(f.x) + 0.25f, float(f.y) + 0.25f, &x, &y) && x == 0 && y == 0);
    EXPECT(sdlfe::mouseFromWindow(float(f.x + f.w) - 0.25f, float(f.y + f.h) - 0.25f, &x, &y) && x == 639 && y == 479);
    EXPECT(sdlfe::mouseFromWindow(float(f.x) + f.w / 2.0f, float(f.y) + f.h / 2.0f, &x, &y) && x == 320 && y == 240);
    EXPECT(sdlfe::mouseFromWindow(float(f.x) + f.w * 0.75f, float(f.y) + f.h * 0.25f, &x, &y) && x == 480 && y == 120);
    EXPECT(sdlfe::mouseFromWindow(1.0f, float(out.second / 2), &x, &y) && x == 0 && y == 240);  // the left bar
    EXPECT(sdlfe::mouseFromWindow(float(out.first - 1), float(out.second / 2), &x, &y) && x == 639 && y == 240);
    display.close();
  }
  ws::settings() = {};
  EXPECT(display.open("mcg", 640, 480, false));
  int32_t x = -1, y = -1;
  EXPECT(sdlfe::mouseFromWindow(100.5f, 200.5f, &x, &y) && x == 100 && y == 200);
  display.close();
  // MC1-313: the frame at the output's shape (854x480 at 16:9, 640x512 at 5:4): its corners, its middle and a point in
  // its right side past the original's 640 columns
  for (const auto& out : {std::pair{1920, 1080}, std::pair{3840, 2160}, std::pair{1280, 1024}, std::pair{1280, 800},
                          std::pair{2560, 1080}, std::pair{1280, 960}}) {
    ws::settings() = {out.first, out.second};
    int32_t fw = 0, fh = 0;
    ws::frameSize(ws::settings(), &fw, &fh);
    EXPECT(display.open("mcg widescreen", fw, fh, false));
    const ws::Fit f = ws::fit(out.first, out.second, fw, fh);
    const auto at = [&](int32_t px, int32_t py, int32_t wantX, int32_t wantY) {
      float ox = 0, oy = 0;
      ws::toOutput(f, fw, fh, px, py, &ox, &oy);
      int32_t mx = -1, my = -1;
      EXPECT(sdlfe::mouseFromWindow(ox, oy, &mx, &my) && mx == wantX && my == wantY);
    };
    at(0, 0, 0, 0);
    at(fw - 1, fh - 1, fw - 1, fh - 1);
    at(fw / 2, fh / 2, fw / 2, fh / 2);
    at(fw - 54, 300, fw - 54, 300);
    // MC1-314, MC1-337: off the mission view, the frame's 640x480 screen in the middle of up to 854 shown columns: its
    // corners and middle, the columns beside it clamped to it
    ws::wholeFrameView() = [] { return false; };
    const int32_t srcW = std::min(fw, 640), shownW = std::min(fw, ws::kScreenColumns), shownH = std::min(fh, 480);
    const int32_t margin = (shownW - srcW) / 2;
    const ws::Fit g = ws::fit(out.first, out.second, shownW, shownH);
    const auto in = [&](int32_t px, int32_t py, int32_t wantX, int32_t wantY) {
      float ox = 0, oy = 0;
      ws::toOutput(g, shownW, shownH, px + margin, py, &ox, &oy);
      int32_t mx = -1, my = -1;
      EXPECT(sdlfe::mouseFromWindow(ox, oy, &mx, &my) && mx == wantX && my == wantY);
    };
    in(0, 0, 0, 0);
    in(srcW - 1, 479, srcW - 1, 479);
    in(320, 240, 320, 240);
    float lx = 0, ly = 0;
    ws::toOutput(g, shownW, shownH, 0, 100, &lx, &ly);
    int32_t mx = -1, my = -1;
    EXPECT(sdlfe::mouseFromWindow(float(g.x) + 0.25f, ly, &mx, &my) && mx == 0);  // the left margin
    EXPECT(sdlfe::mouseFromWindow(float(g.x + g.w) - 0.25f, ly, &mx, &my) && mx == srcW - 1);  // the right margin
    ws::wholeFrameView() = nullptr;
    display.close();
  }
  ws::settings() = savedSetting;
  display = saved;
}

// MC1-337: off the mission view the 640 screen shows in the middle of up to 854 columns, black beside it: the output's
// columns at the 16:9 frame's left margin are black and the screen's first and last columns sit 107 columns in; a
// click in the margin is not the game's, one on the screen is.
TEST(sdl_widescreen_shows_the_screen_in_the_middle_of_854_columns) {
  headless();
  namespace ws = upgrades::widescreen;
  const Display saved = display;
  const ws::Settings savedSetting = ws::settings();
  sdlfe::useSdlDisplay();
  ws::settings() = {1920, 1080};
  int32_t fw = 0, fh = 0;
  ws::frameSize(ws::settings(), &fw, &fh);
  EXPECT(fw == 854 && fh == 480);
  EXPECT(display.open("mcg widescreen", fw, fh, false));
  ws::wholeFrameView() = [] { return false; };
  std::vector<uint8_t> pixels(size_t(fw) * size_t(fh), 1), colors(1024, 0);
  colors[4] = 255;  // index 1: blue 255, as the lut reads each color's first byte as the low one
  const std::string path = std::string(MCG_TEST_TMP) + "/mc1_337_out.bmp";
  sdlfe::requestOutputShot(path);
  display.present(pixels.data(), fw, fh, colors.data());
  SDL_Surface* shot = SDL_LoadBMP(path.c_str());
  EXPECT(shot != nullptr);
  if (shot) {
    const ws::Fit f = ws::fit(1920, 1080, 854, 480);
    const auto at = [&](double column) {
      const int32_t x = int32_t(f.x + column * f.w / 854.0), y = f.y + f.h / 2;
      Uint8 r = 0, g = 0, b = 0;
      SDL_ReadSurfacePixel(shot, x, y, &r, &g, &b, nullptr);
      return int32_t(b) + int32_t(r) + int32_t(g);
    };
    EXPECT(at(2) == 0 && at(100) == 0);        // the left margin
    EXPECT(at(110) != 0 && at(740) != 0);      // the screen
    EXPECT(at(751) == 0 && at(850) == 0);      // the right margin
    SDL_DestroySurface(shot);
  }
  const ws::Fit f = ws::fit(1920, 1080, 854, 480);
  float ox = 0, oy = 0;
  ws::toOutput(f, 854, 480, 50, 200, &ox, &oy);  // in the left margin
  int32_t mx = -1, my = -1;
  EXPECT(sdlfe::mouseFromWindow(ox, oy, &mx, &my) && mx == 0);
  int windows = 0;
  SDL_Window** all = SDL_GetWindows(&windows);
  const SDL_WindowID id = all && windows > 0 ? SDL_GetWindowID(all[0]) : 0;
  SDL_free(all);
  const auto clicks = [&](double column) {
    float cx = 0, cy = 0;
    ws::toOutput(f, 854, 480, int32_t(column), 200, &cx, &cy);
    float wx = cx, wy = cy;
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.windowID = id;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.down = true;
    e.button.clicks = 1;
    e.button.x = wx, e.button.y = wy;
    SDL_PushEvent(&e);
    int seen = 0;
    DisplayMessage m;
    while (display.peekMessage(&m)) seen += m.message == 0x201;  // WM_LBUTTONDOWN
    return seen;
  };
  EXPECT(clicks(50) == 0);   // beside the screen: nothing
  EXPECT(clicks(300) == 1);  // on it
  display.close();
  ws::wholeFrameView() = nullptr;
  ws::settings() = savedSetting;
  display = saved;
}

// MC1-311: the game at 1280x720, 1920x1080 and 3840x2160, headless in a window (prefs.cfg's DirectDraw off): the
// script's shot writes the output (out0001.bmp) beside the frame (scrn0001.tga, the output's shape since MC1-312). The
// output is that size, the main menu's 640x480 shown with black bars (MC1-314) and its pixels where the fit puts them;
// the setting is written to mcg.cfg and the next start keeps it; off, no output shot and the line goes.
std::vector<uint8_t> windowedPrefs() {
  std::ifstream in(install() + "/prefs.cfg", std::ios::binary);
  std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const size_t at = text.find("b DirectDraw = T");
  if (at != std::string::npos) text[at + 15] = 'F';
  return std::vector<uint8_t>(text.begin(), text.end());
}

TEST(mcg_widescreen_shows_the_game_at_each_resolution) {
  namespace ws = upgrades::widescreen;
  const std::vector<uint8_t> prefs = windowedPrefs();
  EXPECT(std::string(prefs.begin(), prefs.end()).find("b DirectDraw = F") != std::string::npos);
  const auto start = [&](const fs::path& write, const std::string& resolution) {
    fs::create_directories(write);
    std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()),
                                                               std::streamsize(prefs.size()));
    std::ofstream(write / "s.txt") << "400 shot\n440 quit\n";
    fs::remove(write / "out0001.bmp");
    fs::remove(write / "scrn0001.tga");
    int status = 0;
    const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() + "' --script '" +
                                           (write / "s.txt").string() + "' --full-color off --pixel-filter none" +
                                           (resolution.empty() ? "" : " --resolution " + resolution),
                                       status);
    EXPECT(status == 0);
    EXPECT(out.find("SSERT") == std::string::npos && out.find("ssert") == std::string::npos);
  };
  const auto cfg = [](const fs::path& write) {  // the resolution lines (full_color = off is the run's own)
    std::ifstream in(write / "mcg.cfg");
    std::string all, line;
    while (std::getline(in, line))
      if (line != "full_color = off" && line.compare(0, 10, "display = ") != 0) all += line + "\n";  // MC1-424: the display line is the run's own
    return all;
  };
  const auto check = [](const fs::path& write, int32_t w, int32_t h) {
    int32_t fw = 0, fh = 0;
    ws::frameSize(ws::Settings{w, h}, &fw, &fh);
    SDL_Surface* loaded = SDL_LoadBMP((write / "out0001.bmp").string().c_str());
    EXPECT(loaded != nullptr);
    if (loaded == nullptr) return;
    SDL_Surface* shot = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_XRGB8888);
    SDL_DestroySurface(loaded);
    const std::vector<uint8_t> tga = readAll((write / "scrn0001.tga").string());
    const size_t tgaSize = 18 + 768 + size_t(fw) * size_t(fh);
    EXPECT(shot != nullptr && shot->w == w && shot->h == h);
    EXPECT(tga.size() == tgaSize);
    if (shot == nullptr || shot->w != w || shot->h != h || tga.size() != tgaSize) {
      if (shot) SDL_DestroySurface(shot);
      return;
    }
    const auto at = [&](int32_t x, int32_t y) {
      return reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(shot->pixels) + size_t(y) * shot->pitch)[x] &
             0xffffffu;
    };
    const bool topDown = (tga[17] & 0x20) != 0;
    const auto frame = [&](int32_t x, int32_t y) {
      const uint8_t i = tga[18 + 768 + size_t(topDown ? y : fh - 1 - y) * size_t(fw) + size_t(x)];
      const uint8_t* c = &tga[18 + size_t(i) * 3];
      return uint32_t(c[2]) << 16 | uint32_t(c[1]) << 8 | c[0];
    };
    const int32_t shownW = std::min(fw, ws::kScreenColumns), margin = (shownW - 640) / 2;
    const ws::Fit f = ws::fit(w, h, shownW, 480);  // the main menu: the frame's 640x480 in the middle of up to 854 columns (MC1-337)
    // the margin beside the 640 screen is the menu's painting (MC1-339: its sides, darkened to 45% at most), the window's own bar black
    const int32_t edge = f.x + int32_t(margin * f.w / double(shownW));
    EXPECT(edge > 0 || margin == 0);
    const auto dim = [](uint32_t c) { return ((c >> 16) & 255) <= 120 && ((c >> 8) & 255) <= 120 && (c & 255) <= 120; };
    EXPECT(dim(at(0, 0)) && at(w - 1, h - 1) == 0);  // the corners: the painting's title rows darkened, the copyright rows black
    int32_t painted = 0;
    for (int32_t x = 0; x < edge - 1; x += 7) {
      EXPECT(dim(at(x, h / 2)));
      painted += at(x, h / 2) != 0;
    }
    EXPECT(margin == 0 || painted > 0);
    int32_t same = 0, tried = 0;
    for (int32_t fy = 4; fy < 480; fy += 16)
      for (int32_t fx = 4; fx < 640; fx += 16) {
        float ox = 0, oy = 0;
        ws::toOutput(f, shownW, 480, 0, fy, &ox, &oy);  // the row; the column from the screen's own left edge (drawn on a whole pixel)
        ox = std::floor(float(f.x + margin * f.w / double(shownW)) + 0.5f) + float((fx + 0.5) * f.w / shownW);
        ++tried;
        // within a pixel of the place (the scale is not a whole number, and the screen sits on a whole column since MC1-337)
        bool hit = false;
        for (int32_t dy = -1; dy <= 1 && !hit; ++dy)
          for (int32_t dx = -1; dx <= 1 && !hit; ++dx) hit = at(int32_t(ox) + dx, int32_t(oy) + dy) == frame(fx, fy);
        if (hit) ++same;
      }
    EXPECT(same * 10 >= tried * 8);
    if (same * 10 < tried * 8) std::printf("  %dx%d: %d of %d frame pixels in place\n", w, h, same, tried);
    SDL_DestroySurface(shot);
  };
  const fs::path root = fs::path(MCG_TEST_TMP) / "mcg_widescreen";
  for (const auto& out : {std::pair{1280, 720}, std::pair{1920, 1080}, std::pair{3840, 2160}, std::pair{3440, 1440},
                          std::pair{5120, 1440}}) {
    const std::string name = std::to_string(out.first) + "x" + std::to_string(out.second);
    fs::remove_all(root / name);
    start(root / name, name);
    check(root / name, out.first, out.second);
    {  // --pixel-filter none is saved beside the resolution (MC1-420)
      const std::string text = cfg(root / name);
      EXPECT(text == "resolution = " + name + "\npixel_filter = none\n" || text == "pixel_filter = none\nresolution = " + name + "\n");
    }
  }
  start(root / "1920x1080", "");  // kept from mcg.cfg
  check(root / "1920x1080", 1920, 1080);
  start(root / "1920x1080", "off");
  EXPECT(!fs::exists(root / "1920x1080" / "out0001.bmp") && fs::exists(root / "1920x1080" / "scrn0001.tga"));
  {  // MC1-321: off is kept
    const std::string text = cfg(root / "1920x1080");
    EXPECT(text == "resolution = off\npixel_filter = none\n" || text == "pixel_filter = none\nresolution = off\n");
  }
}

// MC1-312: the battlefield at 16:9 shows more of the map and plays the same. The first campaign's mission 3 with
// combat, off and at 1920x1080 and 3840x2160 (an 854x480 frame), on the steady clocks with the sound off (the music's
// and the radio's dice follow the sound's real time) and the same seed; the same selection and orders (the view's
// middle 107 pixels to the right). Every mover's place, status, order and sensor contacts, the other objects that
// count, and the game's random numbers are the same at each check; the wide frame shows the map past the original's
// 640 columns.
TEST(mcg_widescreen_battlefield_plays_the_same) {
  const std::vector<uint8_t> prefs = windowedPrefs();
  std::ifstream systemIn(install() + "/system.cfg", std::ios::binary);
  std::string system((std::istreambuf_iterator<char>(systemIn)), std::istreambuf_iterator<char>());
  for (const char* block : {"[UseSound]", "[UseMusic]"}) {
    const size_t at = system.find(block);
    EXPECT(at != std::string::npos);
    if (at != std::string::npos) system.replace(at + 1, 3, "Not");
  }
  const fs::path root = fs::path(MCG_TEST_TMP) / "mcg_widescreen_play";
  const auto play = [&](const std::string& resolution, int32_t dx) {
    const fs::path write = root / (resolution.empty() ? "off" : resolution);
    fs::remove_all(write);
    fs::create_directories(write);
    std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()),
                                                               std::streamsize(prefs.size()));
    std::ofstream(write / "system.cfg", std::ios::binary) << system;
    std::ofstream(write / "s.txt") << "1 steady\n2 seed 7\n400 drag " << 180 + dx << " 150 " << 500 + dx
                                   << " 400\n450 click " << 420 + dx << " 300\n600 shot\n1000 world\n2000 world\n"
                                   << "3000 world\n3001 quit\n";
    int status = 0;
    const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() +
                                           "' --mission mis0103 --script '" + (write / "s.txt").string() + "'" +
                                           (resolution.empty() ? "" : " --resolution " + resolution),
                                       status);
    EXPECT(status == 0);
    std::istringstream lines(out);
    std::string line, world;
    while (std::getline(lines, line))
      if (line.rfind("world ", 0) == 0 || line.rfind("  mover ", 0) == 0 || line.rfind("  camera ", 0) == 0)
        world += line + "\n";
    return std::pair{world, readAll((write / "scrn0001.tga").string())};
  };
  const auto off = play("", 0);
  const auto wide = play("1920x1080", 107);
  const auto widest = play("3840x2160", 107);
  for (const char* check : {"world 1000", "world 2000", "world 3000"}) EXPECT(off.first.find(check) != std::string::npos);
  EXPECT(off.first.find(" status 2 ") != std::string::npos);  // something was destroyed: there was combat
  EXPECT(wide.first == off.first);
  EXPECT(widest.first == off.first);
  if (wide.first != off.first) std::printf("off:\n%s\n1920x1080:\n%s", off.first.c_str(), wide.first.c_str());
  EXPECT(off.second.size() == 18 + 768 + 640 * 480 && wide.second.size() == 18 + 768 + 854 * 480);
  if (wide.second.size() == 18 + 768 + 854 * 480) {
    int32_t lit = 0, tried = 0;
    for (int32_t y = 100; y < 400; y += 10)
      for (int32_t x = 660; x < 850; x += 10, ++tried)
        if (wide.second[18 + 768 + size_t(y) * 854 + size_t(x)] != 0) ++lit;
    EXPECT(lit * 10 >= tried * 9);  // the map past the original's 640 columns
  }
}

// MC1-313: the mission interface on the wider and taller frames (16:9 854x480, 4:3 640x480, 5:4 640x512, and since
// MC1-321 21:9 1146x480 and 32:9 1706x480): the mech
// bar at the frame's bottom (a click on its first icon selects), a click at the frame's right side orders a move
// there, a click in the tactical map moves the camera, and Pause stops the turns with its picture centered.
TEST(mcg_widescreen_mission_interface) {
  namespace ws = upgrades::widescreen;
  const std::vector<uint8_t> prefs = windowedPrefs();
  const fs::path root = fs::path(MCG_TEST_TMP) / "mcg_widescreen_interface";
  for (const auto& out : {std::pair{1920, 1080}, std::pair{1280, 960}, std::pair{1280, 1024}, std::pair{3440, 1440},
                          std::pair{5120, 1440}}) {
    int32_t fw = 0, fh = 0;
    ws::frameSize(ws::Settings{out.first, out.second}, &fw, &fh);
    const std::string name = std::to_string(out.first) + "x" + std::to_string(out.second);
    const fs::path write = root / name;
    fs::remove_all(write);
    fs::create_directories(write);
    std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()),
                                                               std::streamsize(prefs.size()));
    std::ofstream(write / "s.txt") << "1 steady\n300 click 25 " << fh - 20 << "\n330 state\n360 click " << fw - 54
                                   << " 300\n361 state\n700 state\n710 world\n720 click 70 100\n740 world\n760 key 19\n800 state\n"
                                   << "801 shot\n830 state\n840 key 19\n870 state\n871 quit\n";
    int status = 0;
    const std::string log = runProgram("--game '" + install() + "' --write-dir '" + write.string() +
                                           "' --mission mis0103 --resolution " + name + " --script '" +
                                           (write / "s.txt").string() + "'",
                                       status);
    EXPECT(status == 0);
    std::map<int32_t, std::vector<std::string>> at;  // the lines after each state or world line, by its frame
    std::istringstream lines(log);
    std::string line;
    int32_t current = -1;
    while (std::getline(lines, line)) {
      int32_t f = 0;
      if (std::sscanf(line.c_str(), "state %d:", &f) == 1 || std::sscanf(line.c_str(), "world %d:", &f) == 1) {
        current = f;
        at[f].push_back(line);
      } else if (current >= 0 && line.rfind("  ", 0) == 0) {
        at[current].push_back(line);
      }
    }
    const auto find = [&](int32_t f, const char* head) {
      for (const std::string& l : at[f])
        if (l.find(head) != std::string::npos) return l;
      return std::string();
    };
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0, z = 0;
    int32_t part0 = 0, part1 = 0;
    EXPECT(find(330, "selected 1 ") != "");
    // the clicks land on the frame's pixel the script names
    EXPECT(find(330, "state ").find(" mouse 25 " + std::to_string(fh - 20)) != std::string::npos);
    EXPECT(find(361, "state ").find(" mouse " + std::to_string(fw - 54) + " 300") != std::string::npos);
    EXPECT(std::sscanf(find(330, "  part ").c_str(), "  part %d at %f %f %f", &part0, &x0, &y0, &z) == 4);
    EXPECT(std::sscanf(find(700, "  part ").c_str(), "  part %d at %f %f %f", &part1, &x1, &y1, &z) == 4);
    EXPECT(part0 == part1 && std::hypot(x1 - x0, y1 - y0) > 150.0f);  // went toward the frame's right side
    EXPECT(find(740, "  camera at ") != find(700, "  camera at ") || find(710, "  camera at ") != find(740, "  camera at "));
    int32_t turn800 = 0, turn830 = 0, turn870 = 0, paused = 0;
    EXPECT(std::sscanf(find(800, "state ").c_str(), "state %*d: turn %d time %*f actual %*f paused %d", &turn800,
                       &paused) == 2 &&
           paused != 0);
    EXPECT(std::sscanf(find(830, "state ").c_str(), "state %*d: turn %d", &turn830) == 1 && turn830 == turn800);
    EXPECT(std::sscanf(find(870, "state ").c_str(), "state %*d: turn %d", &turn870) == 1 && turn870 > turn830);
    const std::vector<uint8_t> tga = readAll((write / "scrn0001.tga").string());
    EXPECT(tga.size() == 18 + 768 + size_t(fw) * size_t(fh));
    if (tga.size() != 18 + 768 + size_t(fw) * size_t(fh)) continue;
    const bool topDown = (tga[17] & 0x20) != 0;
    const auto pixel = [&](int32_t x, int32_t y) {
      return tga[18 + 768 + size_t(topDown ? y : fh - 1 - y) * size_t(fw) + size_t(x)];
    };
    // the pause picture's panel: the run of its color through the frame's middle column, 36 rows down
    const uint8_t title = pixel(fw / 2, 36);
    int32_t left = fw / 2, right = fw / 2;
    while (left > 0 && pixel(left - 1, 36) == title) --left;
    while (right < fw - 1 && pixel(right + 1, 36) == title) ++right;
    EXPECT(right - left > 150 && std::abs((left + right) / 2 - fw / 2) <= 4);
    if (right - left <= 150 || std::abs((left + right) / 2 - fw / 2) > 4)
      std::printf("  %s: pause title from %d to %d\n", name.c_str(), left, right);
  }
}

// MC1-346: the briefing at 1920x1080 (854x480, panelExtra 214): every object sits inside the screen, the map is in the
// middle of its wider field (black columns either side of it in the frame), the unit panel is 214 wider with its payload
// list 214 further right, the begin button's art stands at the right end, and at 1280x960 (4:3, nothing added) the
// objects are where they were.
TEST(mcg_widescreen_briefing_fits_the_wide_screen) {
  namespace ws = upgrades::widescreen;
  const std::vector<uint8_t> prefs = windowedPrefs();
  struct Run {
    const char* resolution;
    int32_t extra;
  };
  for (const Run& run : {Run{"1920x1080", 214}, Run{"1280x960", 0}}) {
    const fs::path write = fs::path(MCG_TEST_TMP) / (std::string("mcg_widescreen_briefing_") + run.resolution);
    fs::remove_all(write);
    fs::create_directories(write);
    std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()),
                                                               std::streamsize(prefs.size()));
    { std::ofstream(write / "s.txt") << "700 click 480 160\n1300 shot\n1301 rects\n1400 quit\n"; }
    int status = 0;
    const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() + "' --script '" +
                                           (write / "s.txt").string() + "' --resolution " + run.resolution,
                                       status);
    EXPECT(status == 0);
    int32_t box = 0, boxPane = 0, screens = 0, outside = 0;
    for (size_t at = out.find("rect "); at != std::string::npos; at = out.find("rect ", at + 1)) {
      std::istringstream line(out.substr(at, out.find('\n', at) - at));
      std::string tag, name;
      int32_t x = 0, y = 0, w = 0, h = 0;
      line >> tag >> name >> x >> y >> w >> h;
      if (!line) continue;
      const int32_t frameW = 640 + run.extra;
      if (x < 0 || y < 0 || x + w > frameW || y + h > 480) ++outside;
      if (name.find("BriefingScreen") != std::string::npos) screens += (w == frameW && h == 480);
      if (name.find("BriefingBox") != std::string::npos && w == 427 + run.extra) ++box;
      if (name.find("ScrollPane") != std::string::npos && x == 534 + run.extra && w == 98) ++boxPane;
    }
    EXPECT(screens == 1 && box == 1 && boxPane == 1 && outside == 0);
    if (screens != 1 || box != 1 || boxPane != 1 || outside != 0)
      std::printf("  %s: screens %d, box %d, pane %d, outside %d\n", run.resolution, screens, box, boxPane, outside);
    const std::vector<uint8_t> tga = readAll((write / "scrn0001.tga").string());
    const int32_t fw = run.extra > 0 ? 854 : 640, fh = 480;
    EXPECT(tga.size() == 18 + 768 + size_t(fw) * fh);
    if (tga.size() != 18 + 768 + size_t(fw) * fh) continue;
    const bool topDown = (tga[17] & 0x20) != 0;
    const auto lit = [&](int32_t x0, int32_t x1, int32_t y0, int32_t y1) {  // the share of non-black pixels
      int32_t n = 0, all = 0;
      for (int32_t y = y0; y < y1; y += 3)
        for (int32_t x = x0; x < x1; x += 3, ++all) {
          const uint8_t c = tga[18 + 768 + size_t(topDown ? y : fh - 1 - y) * fw + size_t(x)];
          n += (tga[18 + size_t(c) * 3] | tga[18 + size_t(c) * 3 + 1] | tga[18 + size_t(c) * 3 + 2]) > 16;
        }
      return all > 0 ? n * 100 / all : 0;
    };
    if (run.extra > 0) {
      EXPECT(lit(350, 440, 40, 300) < 5);    // the field left of the map
      EXPECT(lit(470, 720, 60, 290) > 80);   // the map
      EXPECT(lit(745, 835, 40, 300) < 5);    // the field right of the map
    } else {
      EXPECT(lit(360, 620, 60, 290) > 80);   // the map, where it was
    }
  }
}

// MC1-347: the purchasing and mech bay screens at 1920x1080 (854x480, panelExtra 214) and 1280x960 (nothing added):
// every object's right edge is inside the screen, the card list is 214 wider with the cards 214 wider and the payload
// pane (mech bay) 214 further right, the list's scroll bar stands at the new right edge (lit columns there), the mech
// bay's buttons stand at their new place with the old place dark, and at 4:3 the objects are where they were.
TEST(mcg_widescreen_purchasing_and_mech_bay_fit_the_wide_screen) {
  const std::vector<uint8_t> prefs = windowedPrefs();
  struct Run {
    const char* resolution;
    int32_t extra;
  };
  for (const Run& run : {Run{"1920x1080", 214}, Run{"1280x960", 0}}) {
    const fs::path write = fs::path(MCG_TEST_TMP) / (std::string("mcg_widescreen_cards_") + run.resolution);
    fs::remove_all(write);
    fs::create_directories(write);
    std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()),
                                                               std::streamsize(prefs.size()));
    { std::ofstream(write / "s.txt") << "700 click 480 160\n1300 click 60 61\n1800 shot\n1801 rects\n2300 click 60 79\n2800 shot\n2801 rects\n2900 quit\n"; }
    int status = 0;
    const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() + "' --script '" +
                                           (write / "s.txt").string() + "' --resolution " + run.resolution,
                                       status);
    EXPECT(status == 0);
    const int32_t frameW = 640 + run.extra;
    int32_t purchaseCards = 0, bayCards = 0, listPanes = 0, payloadPanes = 0, outside = 0, screens = 0;
    for (size_t at = out.find("rect "); at != std::string::npos; at = out.find("rect ", at + 1)) {
      std::istringstream line(out.substr(at, out.find('\n', at) - at));
      std::string tag, name;
      int32_t x = 0, y = 0, w = 0, h = 0;
      line >> tag >> name >> x >> y >> w >> h;
      if (!line) continue;
      if (x < 0 || x + w > frameW) ++outside;
      if (name.find("PurchaseScreen") != std::string::npos || name.find("RepairScreen") != std::string::npos) screens += (w == frameW && h == 480);
      if (name.find("MechPurchaseBlock") != std::string::npos && w == 410 + run.extra) ++purchaseCards;
      if (name.find("MechRepairBlock") != std::string::npos && w == 410 + run.extra) ++bayCards;
      if (name.find("ScrollPane") != std::string::npos && x == 211 && w == 426 + run.extra) ++listPanes;
      if (name.find("ScrollPane") != std::string::npos && x == 211 + 309 + run.extra / 2 && w == 98 + run.extra / 2) ++payloadPanes;
    }
    EXPECT(screens == 2 && purchaseCards >= 4 && bayCards >= 3 && listPanes == 2 && payloadPanes >= 3 && outside == 0);
    if (screens != 2 || purchaseCards < 4 || bayCards < 3 || listPanes != 2 || payloadPanes < 3 || outside != 0)
      std::printf("  %s: screens %d, purchase cards %d, bay cards %d, lists %d, payload panes %d, outside %d\n", run.resolution, screens,
                  purchaseCards, bayCards, listPanes, payloadPanes, outside);
    for (int shot = 1; shot <= 2; ++shot) {
      char name[32];
      std::snprintf(name, sizeof name, "scrn%04d.tga", shot);
      const std::vector<uint8_t> tga = readAll((write / name).string());
      const int32_t fw = run.extra > 0 ? 854 : 640, fh = 480;
      EXPECT(tga.size() == 18 + 768 + size_t(fw) * fh);
      if (tga.size() != 18 + 768 + size_t(fw) * fh) continue;
      const bool topDown = (tga[17] & 0x20) != 0;
      const auto lit = [&](int32_t x0, int32_t x1, int32_t y0, int32_t y1) {  // the share of non-black pixels
        int32_t n = 0, all = 0;
        for (int32_t y = y0; y < y1; y += 2)
          for (int32_t x = x0; x < x1; x += 1, ++all) {
            const uint8_t c = tga[18 + 768 + size_t(topDown ? y : fh - 1 - y) * fw + size_t(x)];
            n += (tga[18 + size_t(c) * 3] | tga[18 + size_t(c) * 3 + 1] | tga[18 + size_t(c) * 3 + 2]) > 16;
          }
        return all > 0 ? n * 100 / all : 0;
      };
      EXPECT(lit(fw - 14, fw - 2, 40, 440) > 60);  // the list's scroll bar at the right edge
      if (shot == 2) {
        // REFIT ALL's button starts where it did and is half the extra longer (the picture area keeps its width, the
        // payload list takes the other half): lit over its old columns and over the added ones
        EXPECT(lit(211 + 234, 211 + 234 + 60, 22, 34) > 40);
        if (run.extra > 0) EXPECT(lit(211 + 234 + 70, 211 + 234 + 66 + run.extra / 2 - 4, 22, 34) > 90);
      }
    }
  }
}

// MC1-356: the round crest in the pane of the purchasing and mech bay screens stays round and centered at 16:9 (1920x1080,
// 214 more columns), 16:10 (1920x1200, 128) and 4:3 (1280x960): on the purchasing screen's empty pilots tab the crest's box
// is the 4:3 one's size (width and height) and as far right as half the extra; on the mech bay, below its cards, the crest's
// width at two rows is the 4:3 one's.
TEST(mcg_widescreen_crest_is_round_on_the_logistics_screens) {
  namespace ws = upgrades::widescreen;
  const std::vector<uint8_t> prefs = windowedPrefs();
  struct Run {
    const char* resolution;
    int32_t w, h;
  };
  struct Crest {
    int32_t extra = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0, chord[2] = {0, 0}, left[2] = {0, 0};
  };
  std::vector<Crest> crests;
  for (const Run& run : {Run{"1280x960", 1280, 960}, Run{"1920x1080", 1920, 1080}, Run{"1920x1200", 1920, 1200}}) {
    int32_t fw = 0, fh = 0;
    ws::frameSize(ws::Settings{run.w, run.h}, &fw, &fh);
    const fs::path write = fs::path(MCG_TEST_TMP) / (std::string("mcg_widescreen_crest_") + run.resolution);
    fs::remove_all(write);
    fs::create_directories(write);
    std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()), std::streamsize(prefs.size()));
    std::ofstream(write / "s.txt") << "700 click 480 160\n1300 click 60 61\n1800 click 203 190\n2300 shot\n2400 click 60 79\n2900 shot\n3000 quit\n";
    int status = 0;
    runProgram("--game '" + install() + "' --write-dir '" + write.string() + "' --script '" + (write / "s.txt").string() + "' --resolution " + run.resolution, status);
    EXPECT(status == 0);
    Crest crest;
    crest.extra = (std::min(fw, ws::kScreenColumns) - 640) & ~1;
    const int32_t frameW = 640 + crest.extra;
    bool ok = true;
    for (int32_t shot = 1; shot <= 2; ++shot) {
      char name[32];
      std::snprintf(name, sizeof name, "scrn%04d.tga", shot);
      const std::vector<uint8_t> tga = readAll((write / name).string());
      if (tga.size() != 18 + 768 + size_t(fw) * fh) {
        ok = false;
        EXPECT(tga.size() == 18 + 768 + size_t(fw) * fh);
        break;
      }
      const bool topDown = (tga[17] & 0x20) != 0;
      const auto lit = [&](int32_t x, int32_t y) {
        const uint8_t c = tga[18 + 768 + size_t(topDown ? y : fh - 1 - y) * fw + size_t(x)];
        return (tga[18 + size_t(c) * 3] | tga[18 + size_t(c) * 3 + 1] | tga[18 + size_t(c) * 3 + 2]) > 24;
      };
      if (shot == 1) {  // the pilots tab: only the crest in the pane
        crest.x0 = frameW, crest.y0 = 480, crest.x1 = crest.y1 = -1;
        for (int32_t y = 40; y < 470; ++y)
          for (int32_t x = 218; x < frameW - 18; ++x)
            if (lit(x, y)) crest.x0 = std::min(crest.x0, x), crest.x1 = std::max(crest.x1, x), crest.y0 = std::min(crest.y0, y), crest.y1 = std::max(crest.y1, y);
      } else {  // the mech bay below its three cards
        int32_t k = 0;
        for (const int32_t y : {400, 430}) {
          int32_t a = frameW, b = -1;
          for (int32_t x = 218; x < frameW - 18; ++x)
            if (lit(x, y)) a = std::min(a, x), b = std::max(b, x);
          crest.chord[k] = b - a + 1, crest.left[k++] = a;
        }
      }
    }
    if (!ok) continue;
    crests.push_back(crest);
  }
  EXPECT(crests.size() == 3);
  if (crests.size() != 3) return;
  const Crest& base = crests[0];
  EXPECT(base.x1 - base.x0 + 1 >= 380 && base.x1 - base.x0 == base.y1 - base.y0);  // the 4:3 crest is round
  for (size_t i = 1; i < crests.size(); ++i) {
    const Crest& c = crests[i];
    EXPECT(c.x1 - c.x0 == base.x1 - base.x0 && c.y1 - c.y0 == base.y1 - base.y0);
    EXPECT(c.x0 == base.x0 + c.extra / 2 && c.y0 == base.y0);
    for (int32_t k = 0; k < 2; ++k) EXPECT(c.chord[k] == base.chord[k] && c.left[k] == base.left[k] + c.extra / 2);
    if (c.x1 - c.x0 != base.x1 - base.x0 || c.chord[0] != base.chord[0])
      std::printf("  extra %d: crest %dx%d at %d,%d (4:3: %dx%d at %d,%d), chords %d %d (%d %d)\n", c.extra, c.x1 - c.x0 + 1, c.y1 - c.y0 + 1, c.x0, c.y0,
                  base.x1 - base.x0 + 1, base.y1 - base.y0 + 1, base.x0, base.y0, c.chord[0], c.chord[1], base.chord[0], base.chord[1]);
  }
}

// MC1-341: the menu and logistics screens at 16:9 (1920x1080), 16:10 (1920x1200), 21:9 (2560x1080) and 4:3 (1280x960),
// reached by clicking through the real flow: the main menu, preferences, the multiplayer access, network, session-host and
// ready-room screens, then the briefing, purchasing (two tabs) and mech bay. Each is the screen it should be (its class and
// controls), every object is inside it, the menu screens are 640 wide with the painted margin beside them (dim, only
// where the shape shows a margin) and black beyond what is shown, the logistics screens fill the shown width; the output
// is the window's size. (The lobby is checked in logsession_widescreen_places and live in MC1-348; load, save, modem and
// serial are disabled at the start of a campaign.)
TEST(mcg_widescreen_screens_at_each_shape) {
  namespace ws = upgrades::widescreen;
  const std::vector<uint8_t> prefs = windowedPrefs();
  struct Shape {
    const char* resolution;
    int32_t w, h;
  };
  struct Rect {
    std::string name;
    int32_t x, y, w, h;
  };
  const char* menuScript =
      "700 shot\n701 rects\n800 click 480 306\n1500 shot\n1501 rects\n1600 click 570 117\n2200 click 480 218\n2900 shot\n2901 rects\n"
      "3000 click 480 228\n3700 click 367 268\n4400 shot\n4401 rects\n4500 click 558 325\n5200 shot\n5201 rects\n5300 click 558 315\n"
      "6200 shot\n6201 rects\n6300 click 580 116\n7000 shot\n7001 rects\n7100 quit\n";
  const char* logisticsScript =
      "700 click 480 160\n1300 shot\n1301 rects\n1400 click 60 61\n1900 shot\n1901 rects\n2000 click 203 285\n2500 shot\n2501 rects\n"
      "2600 click 60 79\n3100 shot\n3101 rects\n3200 quit\n";
  int32_t outsideAt43[2][8] = {};  // objects the original itself leaves past the screen (the purchasing lists' rows)
  for (const Shape& shape : {Shape{"1280x960", 1280, 960}, Shape{"1920x1080", 1920, 1080}, Shape{"1920x1200", 1920, 1200},
                             Shape{"2560x1080", 2560, 1080}}) {
    int32_t fw = 0, fh = 0;
    ws::frameSize(ws::Settings{shape.w, shape.h}, &fw, &fh);
    const int32_t shown = std::min(fw, ws::kScreenColumns), margin = (shown - 640) / 2, extra = (shown - 640) & ~1;
    for (const int32_t logistics : {0, 1}) {
      const fs::path write = fs::path(MCG_TEST_TMP) / (std::string("mcg_widescreen_shapes_") + shape.resolution + (logistics ? "_l" : "_m"));
      fs::remove_all(write);
      fs::create_directories(write);
      std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()), std::streamsize(prefs.size()));
      std::ofstream(write / "s.txt") << (logistics ? logisticsScript : menuScript);
      int status = 0;
      const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() + "' --script '" +
                                             (write / "s.txt").string() + "' --full-color off --pixel-filter none --resolution " + shape.resolution,
                                         status);
      EXPECT(status == 0);
      EXPECT(out.find("SSERT") == std::string::npos && out.find("ssert") == std::string::npos);
      std::vector<std::vector<Rect>> blocks;
      std::istringstream lines(out);
      for (std::string text; std::getline(lines, text);) {
        if (text.compare(0, 5, "rect ") != 0) continue;
        std::istringstream line(text);
        std::string tag;
        Rect r;
        line >> tag >> r.name >> r.x >> r.y >> r.w >> r.h;
        if (!line) continue;
        if (text[5] != ' ') blocks.emplace_back();  // a depth-0 line starts the next dump
        if (!blocks.empty()) blocks.back().push_back(r);
      }
      const size_t want = logistics ? 4 : 7;
      EXPECT(blocks.size() == want);
      if (blocks.size() != want) {
        std::printf("  %s %s: %zu dumps, wanted %zu\n", shape.resolution, logistics ? "logistics" : "menus", blocks.size(), want);
        continue;
      }
      const auto count = [&](size_t block, const char* cls) {
        int32_t n = 0;
        for (const Rect& r : blocks[block]) n += r.name.find(cls) != std::string::npos;
        return n;
      };
      for (size_t b = 0; b < blocks.size(); ++b) {
        const int32_t screenW = logistics ? 640 + extra : 640;
        EXPECT(blocks[b][0].x == 0 && blocks[b][0].y == 0 && blocks[b][0].w == screenW && blocks[b][0].h == 480);
        int32_t outside = 0;
        for (const Rect& r : blocks[b]) outside += r.x < 0 || r.y < 0 || r.x + r.w > screenW || r.y + r.h > 480;
        if (shape.w == 1280) outsideAt43[logistics][b] = outside;
        EXPECT(outside == outsideAt43[logistics][b]);
        if (outside != outsideAt43[logistics][b] || blocks[b][0].w != screenW) std::printf("  %s %s dump %zu: %d outside, screen %dx%d\n", shape.resolution, logistics ? "l" : "m", b, outside, blocks[b][0].w, blocks[b][0].h);
      }
      if (logistics) {
        EXPECT(blocks[0][0].name.find("BriefingScreen") != std::string::npos);
        EXPECT(blocks[1][0].name.find("PurchaseScreen") != std::string::npos && blocks[2][0].name.find("PurchaseScreen") != std::string::npos);
        EXPECT(blocks[3][0].name.find("RepairScreen") != std::string::npos);
        EXPECT(count(1, "MechPurchaseBlock") >= 4 && count(3, "MechRepairBlock") >= 3);
      } else {
        EXPECT(count(0, "lButton") == 10);   // the main menu
        EXPECT(count(1, "lSlider") == 4);    // preferences
        EXPECT(count(2, "lButton") == 5);    // the multiplayer access
        EXPECT(count(3, "GameList") == 1);   // the network connection
        EXPECT(count(4, "lTextObject") >= 2);  // hosting a session
        EXPECT(count(5, "ScrollTextObject") == 1);  // the ready room
        EXPECT(count(6, "GameList") == 1 || count(6, "lButton") >= 3);  // cancelled back to the network screens
      }
      const ws::Fit f = ws::fit(shape.w, shape.h, shown, 480);
      for (size_t b = 0; b < blocks.size(); ++b) {
        char name[32];
        std::snprintf(name, sizeof name, "out%04zu.bmp", b + 1);
        SDL_Surface* loaded = SDL_LoadBMP((write / name).string().c_str());
        EXPECT(loaded != nullptr);
        if (loaded == nullptr) continue;
        SDL_Surface* shot = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_XRGB8888);
        SDL_DestroySurface(loaded);
        EXPECT(shot != nullptr && shot->w == shape.w && shot->h == shape.h);
        if (shot == nullptr || shot->w != shape.w || shot->h != shape.h) {
          if (shot) SDL_DestroySurface(shot);
          continue;
        }
        const auto at = [&](int32_t x, int32_t y) {
          return reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(shot->pixels) + size_t(y) * shot->pitch)[x] & 0xffffffu;
        };
        const auto dim = [](uint32_t c) { return ((c >> 16) & 255) <= 120 && ((c >> 8) & 255) <= 120 && (c & 255) <= 120; };
        const int32_t row = shape.h / 2;
        for (int32_t x = 0; x < f.x - 1; x += 11) EXPECT(at(x, row) == 0);                      // beyond what is shown
        for (int32_t x = f.x + f.w + 2; x < shape.w; x += 11) EXPECT(at(x, row) == 0);
        if (!logistics && margin > 0) {  // the painted margin beside the menu screen
          const int32_t edge = f.x + int32_t(margin * f.w / double(shown));
          int32_t painted = 0;
          for (int32_t x = f.x; x < edge - 1; x += 7) {
            EXPECT(dim(at(x, row)));
            painted += at(x, row) != 0;
          }
          EXPECT(painted > 0);
        }
        if (logistics) {  // the screen fills the shown width: its far column is lit
          int32_t lit = 0;
          for (int32_t y = 40; y < shape.h - 40; y += 9) lit += at(f.x + f.w - 4, y) != 0;
          EXPECT(lit > 3);
        }
        SDL_DestroySurface(shot);
      }
    }
  }
}

// MC1-314: the first campaign's script (MC1-295's, main menu to mission 3) at 1920x1080 with the upgrade on: the
// menus, the briefing and deployment and the results show the frame's 640x480 centered at the sharp scale with black
// bars (out NNNN.bmp against the frame's scrnNNNN.tga), the missions the whole 854x480 frame; the orders land and every
// mission's saves are written.
TEST(mcg_widescreen_campaign) {
  namespace ws = upgrades::widescreen;
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_widescreen_campaign";
  fs::remove_all(write);
  fs::create_directories(write);
  const std::vector<uint8_t> prefs = windowedPrefs();
  std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()),
                                                             std::streamsize(prefs.size()));
  { std::ofstream(write / "campaign.txt") << campaignScript(600, 214); }
  int status = 0;
  const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() + "' --script '" +
                                         (write / "campaign.txt").string() + "' --full-color off --pixel-filter none --resolution 1920x1080",
                                     status);
  EXPECT(status == 0);
  EXPECT(out.find("ssert") == std::string::npos && out.find("Fatal") == std::string::npos);
  EXPECT(!fs::exists(write / "default.err"));
  for (const char* name : {"MIS0101.pkk", "MIS0102.pkk", "MIS0103.pkk", "start1.pkk", "start2.pkk", "start3.pkk"})
    EXPECT(fs::exists(write / "data" / "savegame" / name));
  std::vector<std::string> places;
  for (size_t at = out.find("\n  part "); at != std::string::npos; at = out.find("\n  part ", at + 1))
    places.push_back(out.substr(at + 1, out.find('\n', at + 1) - at - 1));
  EXPECT(places.size() == 6);
  if (places.size() == 6)
    for (size_t mission = 0; mission < 3; mission++) EXPECT(places[2 * mission] != places[2 * mission + 1]);
  const int32_t fw = 854, fh = 480, ow = 1920, oh = 1080;
  for (int i = 1; i <= 19; i++) {
    // the main menu, then each mission's deployment, three steps of it, its results and the next briefing
    const int k = (i - 2) % 6;
    const bool mission = i >= 2 && k >= 1 && k <= 3;
    char name[32];
    std::snprintf(name, sizeof name, "out%04d.bmp", i);
    SDL_Surface* loaded = SDL_LoadBMP((write / name).string().c_str());
    EXPECT(loaded != nullptr);
    if (loaded == nullptr) continue;
    SDL_Surface* shot = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_XRGB8888);
    SDL_DestroySurface(loaded);
    std::snprintf(name, sizeof name, "scrn%04d.tga", i);
    const std::vector<uint8_t> tga = readAll((write / name).string());
    EXPECT(shot != nullptr && shot->w == ow && shot->h == oh && tga.size() == 18 + 768 + size_t(fw) * fh);
    if (shot == nullptr || shot->w != ow || shot->h != oh || tga.size() != 18 + 768 + size_t(fw) * fh) {
      if (shot) SDL_DestroySurface(shot);
      continue;
    }
    const auto at = [&](int32_t x, int32_t y) {
      return reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(shot->pixels) + size_t(y) * shot->pitch)[x] &
             0xffffffu;
    };
    const bool topDown = (tga[17] & 0x20) != 0;
    const auto frame = [&](int32_t x, int32_t y) {
      const uint8_t c = tga[18 + 768 + size_t(topDown ? y : fh - 1 - y) * fw + size_t(x)];
      const uint8_t* rgb = &tga[18 + size_t(c) * 3];
      return uint32_t(rgb[2]) << 16 | uint32_t(rgb[1]) << 8 | rgb[0];
    };
    // The mission and the four widened screens (briefing, purchasing, mech bay, lobby: MC1-345) show the whole 854x480;
    // every other screen is the original's 640x480 in the middle of 854 columns, black beside it (MC1-337).
    const bool panel = i >= 2 && (k == 0 || k == 5);
    const bool whole = mission || panel;
    const int32_t sw = fw, sh = 480, offset = whole ? 0 : (fw - 640) / 2, cols = whole ? fw : 640;
    const ws::Fit f = ws::fit(ow, oh, sw, sh);
    int32_t same = 0, tried = 0, dark = 0, bars = 0;
    for (int32_t fy = 4; fy < sh; fy += 16)
      for (int32_t fx = 4; fx < cols; fx += 16) {
        float ox = 0, oy = 0;
        ws::toOutput(f, sw, sh, fx + offset, fy, &ox, &oy);
        ++tried;
        if (at(int32_t(ox), int32_t(oy)) == frame(fx, fy)) ++same;
      }
    for (int32_t y = 0; y < oh; y += 37)
      for (int32_t x = 0; x < ow; x += 23) {
        int32_t cx = 0, cy = 0;
        ws::toFrame(f, sw, sh, float(x), float(y), &cx, &cy);
        if (!whole && (cx < offset || cx >= offset + 640)) {
          ++bars;
          const uint32_t c = at(x, y);  // black, or the menu's painting darkened (MC1-339)
          if (((c >> 16) & 255) <= 120 && ((c >> 8) & 255) <= 120 && (c & 255) <= 120) ++dark;
        }
      }
    EXPECT(same * 10 >= tried * 8);
    EXPECT(whole ? bars == 0 : bars > 100 && dark == bars);
    if (same * 10 < tried * 8 || dark != bars)
      std::printf("  shot %d (%s): %d of %d frame pixels in place, %d of %d bar pixels black\n", i,
                  mission ? "mission" : panel ? "panel screen" : "screen", same, tried, dark, bars);
    SDL_DestroySurface(shot);
  }
}

TEST(mcg_refuses_a_mission_it_hasnt_got) {
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_no_mission";
  fs::remove_all(write);
  int status = 0;
  const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() +
                                         "' --mission nosuch --frames 5",
                                     status);
  EXPECT(status != 0);
  EXPECT(out.find("no mission nosuch") != std::string::npos);
}
#endif

// With DebugGameSystem or the ABL debugger on, userInit makes the window, and userDestroy takes the debugger's down.
void startWithDebugWindows(const char* name, bool gameSystem, bool debugger) {
  headless();
  std::string cfg;
  {
    std::ifstream in(install() + "/system.cfg", std::ios::binary);
    cfg.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  const std::string on = "ul DebuggerEnabled = 0";
  const size_t at = cfg.find(on);
  EXPECT(at != std::string::npos);
  if (at == std::string::npos) return;
  if (debugger) cfg.replace(at, on.size(), "ul DebuggerEnabled = 1");
  if (gameSystem) cfg.insert(cfg.find("[UseSound]"), "[DebugGameSystem]\r\n\r\n");
  const fs::path game = linkedGame((std::string(name) + "_game").c_str(), cfg);
  const fs::path write = fs::path(MCG_TEST_TMP) / name;
  fs::remove_all(write);
  // The original never takes GameSystemWindow off the screen's children, so the screen's destroy asserts on its
  // children (aObject::destroy 0x0060ecf8), and Ignore goes on.
  static std::vector<std::string> reports;
  reports.clear();
  const AssertHooks savedAsserts = assertHooks;
  assertHooks.showDialog = [](const char* report, uint32_t) {
    reports.push_back(report);
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  const int code = runHonorB(game, write);
  assertHooks = savedAsserts;
  EXPECT(code == 0);
  EXPECT(honorbStages == 7 && sawNoMPlayer);
  EXPECT(reports.empty() != gameSystem);
  for (const auto& r : reports) EXPECT(r.find("Number of Children NOT Zero") != std::string::npos);
  EXPECT(sawGameSystem == gameSystem);
  EXPECT(sawDebugger == debugger);
  EXPECT(ABLDebuggerWindow == nullptr);
  EXPECT(DebugGameSystem == (gameSystem ? 1 : 0) && AblDebuggerEnabled == (debugger ? 1u : 0u));
  DebugGameSystem = 0;
  AblDebuggerEnabled = 0;
}

TEST(mcg_starts_with_the_game_system_window) { startWithDebugWindows("mcg_honorb_gs", true, false); }

TEST(mcg_starts_with_the_abl_debugger_window) { startWithDebugWindows("mcg_honorb_abl", false, true); }

namespace {

// The shell's loop on a simulated clock (docs/shell.md "The frame's time", FIX (A) aSystem::run): a counter that moves
// only when a frame is drawn, by the next length in `frames`; the debug start's per-step hook plays the scenario's
// update (the turn, the scenario's time, one rand) and notes what a step sees.
struct Sim {
  std::vector<int64_t> frames;
  size_t drawn = 0;
  bool started = false;
  int64_t now = 0;
  int32_t sleeps = 0;
  std::vector<uint32_t> sleepMs;
  bool lock = false;
  int32_t steps = 0, badStep = 0, mostInFrame = 0, sinceDraw = 0;
  std::vector<uint8_t> lastPixels;
  std::vector<uint32_t> seeds;
  void (*sdlPostQuit)() = nullptr;
} sim;

struct Outcome {
  int32_t turn = 0;
  float time = 0;
  int rand = 0;
  int32_t mostInFrame = 0, badStep = 0, sleeps = 0, steps = 0;
  std::vector<uint32_t> sleepMs;
  std::vector<uint8_t> pixels;
};

constexpr uint64_t kCounts = 14400;  // a counter that ticks 14400 a second: 1/30 s is 480 counts, 1/60 s 240, 1/144 s 100

Outcome runSimulated(const std::vector<int64_t>& frames, bool noise, bool lock = false) {
  headless();
  sim = Sim{};
  sim.frames = frames;
  sim.lock = lock;
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/mcg_simulated";
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  sdlfe::useSdlDisplay();
  sim.sdlPostQuit = display.postQuit;
  display.counter = [] { return uint64_t(sim.now); };
  display.frequency = [] { return kCounts; };
  display.sleep = [](uint32_t ms) {
    ++sim.sleeps;
    if (sim.started) sim.sleepMs.push_back(ms);
  };
  display.present = [](const uint8_t* pixels, int32_t w, int32_t h, const uint8_t*) {
    sim.lastPixels.assign(pixels, pixels + size_t(w) * size_t(h));
    if (sim.drawn >= 2) sim.mostInFrame = sim.sinceDraw > sim.mostInFrame ? sim.sinceDraw : sim.mostInFrame;
    sim.sinceDraw = 0;
    if (!sim.started) {
      sim.now += 480;
      return;
    }
    if (sim.drawn < sim.frames.size()) sim.now += sim.frames[sim.drawn];
    if (++sim.drawn >= sim.frames.size()) sim.sdlPostQuit();
  };
  static Scenario scenario;
  scenario.noise = noise ? 1 : 0;
  scenario.noiseOdds = noise ? 40 : 0;
  Scenario* const savedScenario = events.scenario;
  events.scenario = &scenario;
  events.turn = 0;
  events.scenarioTime = 0;
  crt_srand(4321);
  DebugStart d;
  d.gif = kGif;
  d.eachFrame = [](int32_t) {
    if (!sim.started) crt_srand(4321);
    if (sim.lock) shell.lockFrameRate = -1;
    sim.started = true;
    ++sim.steps;
    ++sim.sinceDraw;
    ++events.turn;
    events.scenarioTime = float(double(events.scenarioTime) + double(shell.frameLength));
    crt_rand();
    sim.seeds.push_back(crt::randSeed());
    if (!sim.lock && (shell.frameLength != 0.033333335f || shell.frameRate != 30.0f)) ++sim.badStep;
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  events.scenario = savedScenario;
  shell.lockFrameRate = 0;
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  Outcome o;
  o.turn = events.turn;
  o.time = events.scenarioTime;
  o.rand = sim.seeds.empty() ? 0 : int(sim.seeds.back());
  o.mostInFrame = sim.mostInFrame;
  o.badStep = sim.badStep;
  o.sleeps = sim.sleeps;
  o.sleepMs = sim.sleepMs;
  o.steps = sim.steps;
  o.pixels = sim.lastPixels;
  return o;
}

std::vector<int64_t> evenFrames(int64_t each, int64_t total) { return std::vector<int64_t>(size_t(total / each), each); }

}  // namespace

// The same game time at 30, 60 and 144 drawn frames a second makes the same steps: the same turn, scenario time and
// rand state (the callbacks run in steps of exactly 1/30 s, frameLength 1/30 and frameRate 30 inside each). 10 s.
TEST(mcg_the_game_plays_the_same_at_any_frame_rate) {
  const Outcome a = runSimulated(evenFrames(480, 10 * kCounts), false);
  const Outcome b = runSimulated(evenFrames(240, 10 * kCounts), false);
  const Outcome c = runSimulated(evenFrames(100, 10 * kCounts), false);
  EXPECT(a.turn >= 300 && a.turn <= 302);
  EXPECT(a.turn == b.turn && a.turn == c.turn);
  EXPECT(a.time == b.time && a.time == c.time);
  EXPECT(a.rand == b.rand && a.rand == c.rand);
  EXPECT(a.badStep == 0 && b.badStep == 0 && c.badStep == 0);
  EXPECT(a.mostInFrame == 1 && b.mostInFrame == 1 && c.mostInFrame == 1);
  EXPECT(c.sleeps > 0);  // 144 drawn frames a second leave passes with no step owed: they sleep
}

// The screen's noise at a mission's start rolls once per step (not per drawn frame), so rand() is the same at any
// frame rate, and the kept noise is what each drawn frame shows.
TEST(mcg_the_start_noise_is_rolled_per_step) {
  const Outcome a = runSimulated(evenFrames(480, 3 * kCounts), true);
  const Outcome b = runSimulated(evenFrames(100, 3 * kCounts), true);
  const Outcome quiet = runSimulated(evenFrames(480, 3 * kCounts), false);
  EXPECT(a.turn == b.turn);
  EXPECT(a.rand == b.rand);
  EXPECT(a.rand != quiet.rand);
  EXPECT(a.pixels != quiet.pixels);
  EXPECT(b.pixels != quiet.pixels);
}

// A frame that stalls for 2 s owes at most the 0.25 s cap (8 steps), and a frame of no length owes none; neither
// reads or writes out of bounds (run under the address sanitizer).
TEST(mcg_a_stalled_frame_and_a_zero_length_frame) {
  std::vector<int64_t> frames(10, 480);
  frames.push_back(int64_t(2 * kCounts));
  frames.insert(frames.end(), 10, 480);
  const Outcome stall = runSimulated(frames, false);
  EXPECT(stall.mostInFrame >= 2 && stall.mostInFrame <= 8);
  EXPECT(stall.badStep == 0);
  const Outcome none = runSimulated(std::vector<int64_t>(30, 0), false);
  EXPECT(none.steps <= 2);  // the first pass's step (the original's first pass ran its callbacks) and the 1/30 s the clock was moved while the screen started
  EXPECT(none.sleeps >= 20);
  EXPECT(none.badStep == 0);
}

// aAnimation::draw steps its frame once 1/rate s has passed (0x00609723, C0): a NaN rate steps it every draw.
TEST(mcg_an_animation_with_a_nan_rate_steps_every_draw) {
  const std::vector<uint8_t> pak = readAll(install() + "/data/sprites/CURSORS.PAK");
  EXPECT(pak.size() > 16);
  if (pak.size() <= 16) return;
  const auto u32 = [&](size_t at) { return uint32_t(pak[at] | pak[at + 1] << 8 | pak[at + 2] << 16 | uint32_t(pak[at + 3]) << 24); };
  std::vector<uint8_t> arrow(pak.begin() + (u32(8) & 0x1fffffff), pak.begin() + (u32(12) & 0x1fffffff));
  sprites::registerTable(arrow.data(), arrow.size());
  std::vector<uint8_t> pixels(64 * 64, 0);
  WINDOW w{pixels.data(), 63, 63, nullptr, nullptr};
  PANE pane{&w, 0, 0, 63, 63};
  uint32_t (*const savedTick)() = display.tickCount;
  display.tickCount = [] { return uint32_t(5000); };
  aAnimation a;
  a.shapes = arrow.data();
  a.frames = 2;
  a.lastTime = crt_clock();
  a.draw(&pane, 0, 0);
  EXPECT(a.frame == 0);
  a.setFrameRate(std::nanf(""));
  a.draw(&pane, 0, 0);
  EXPECT(a.frame == 1);
  a.draw(&pane, 0, 0);
  EXPECT(a.frame == 0);
  a.shapes = nullptr;
  display.tickCount = savedTick;
  sprites::forgetTable(arrow.data());
}

// The locked rate's sleep (0x0061472c): 67 ms less the frame's time, which a frame of no length counts as 0.0001
// counts (0x006146a7, 0x77b188), so it sleeps 66, not 67; a frame of 1/144 s sleeps 60. The first sleep is the pass
// that turned the lock on (its frame the start's 1/30 s); the last pass of `quick` has a frame of no length.
TEST(mcg_the_locked_rate_sleeps_for_a_frame_of_no_length) {
  const Outcome none = runSimulated(std::vector<int64_t>(10, 0), false, true);
  EXPECT(none.sleepMs.size() == 11);
  for (size_t i = 1; i < none.sleepMs.size(); ++i) EXPECT(none.sleepMs[i] == 66);
  const Outcome quick = runSimulated(std::vector<int64_t>(10, 100), false, true);
  EXPECT(quick.sleepMs.size() == 11);
  for (size_t i = 1; i + 1 < quick.sleepMs.size(); ++i) EXPECT(quick.sleepMs[i] == 60);
  EXPECT(!quick.sleepMs.empty() && quick.sleepMs.back() == 66);
}

// MC1-424: the screen the game was last on (docs/screen.md, ours): the saved line, its reading, and the pick among the
// displays: the saved name at the saved place, else the saved name elsewhere, else the primary display.
TEST(screen_remembers_the_display_and_falls_back) {
  namespace sc = upgrades::screen;
  const std::string path = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/mcg-screen-test.cfg";
  { std::ofstream(path, std::ios::trunc) << "bugfixes = 1\ndisplay = old @ 1,1\n"; }
  EXPECT(sc::save(path, sc::Saved{}));  // nothing set: no line, the others kept
  { std::ifstream in(path); std::stringstream all; all << in.rdbuf(); EXPECT(all.str() == "bugfixes = 1\n"); }
  EXPECT(sc::save(path, sc::Saved{true, "DELL U2720Q", 2560, -200}));
  { std::ifstream in(path); std::stringstream all; all << in.rdbuf(); EXPECT(all.str() == "bugfixes = 1\ndisplay = DELL U2720Q @ 2560,-200\n"); }
  EXPECT(sc::save(path, sc::Saved{true, "Studio", 0, 0}));  // replaced, not added
  { std::ifstream in(path); std::stringstream all; all << in.rdbuf(); EXPECT(all.str() == "bugfixes = 1\ndisplay = Studio @ 0,0\n"); }
  std::remove(path.c_str());
  sc::saved() = {};
  EXPECT(sc::readLine("display", "DELL U2720Q @ 2560,-200") && sc::saved().set && sc::saved().name == "DELL U2720Q" &&
         sc::saved().x == 2560 && sc::saved().y == -200);
  EXPECT(sc::readLine("display", "no place here") && !sc::saved().set);
  EXPECT(!sc::readLine("pixel_filter", "none"));
  const std::vector<sc::Display> two = {{"Studio", 0, 0}, {"DELL U2720Q", 2560, -200}};
  EXPECT(sc::pick(two, sc::Saved{true, "DELL U2720Q", 2560, -200}, 0) == 1);
  EXPECT(sc::pick(two, sc::Saved{true, "DELL U2720Q", 0, 1080}, 0) == 1);  // moved in the layout: still that screen
  EXPECT(sc::pick(two, sc::Saved{true, "GONE", 2560, -200}, 0) == 0);      // gone: the primary, not the place
  EXPECT(sc::pick(two, sc::Saved{}, 1) == 1);                              // nothing saved: the primary
  EXPECT(sc::pick(two, sc::Saved{true, "GONE", 0, 0}, 7) == 0);            // a bad primary falls to the first
  EXPECT(sc::pick({}, sc::Saved{true, "Studio", 0, 0}, 0) == -1);
}

// MC1-424: full screen is the desktop's borderless window with no display mode of its own (the widescreen case used to
// pick one), and the pointer is held on the game's screen while the game has focus in full screen, not in a window
// and not while the setup menu is open (docs/screen.md).
TEST(sdl_full_screen_is_borderless_and_holds_the_pointer) {
  headless();
  sdlfe::useSdlDisplay();
  upgrades::widescreen::settings() = {1920, 1080, false};
  EXPECT(display.open("mcg screen", 854, 480, true));
  int n = 0;
  SDL_Window** all = SDL_GetWindows(&n);
  SDL_Window* w = all && n > 0 ? all[0] : nullptr;
  const SDL_WindowID id = w ? SDL_GetWindowID(w) : 0;
  SDL_free(all);
  EXPECT(w != nullptr);
  const auto send = [id](SDL_EventType type) {
    SDL_Event e{};
    e.type = type;
    e.window.windowID = id;
    SDL_PushEvent(&e);
    DisplayMessage m;
    while (display.peekMessage(&m)) {
    }
  };
  EXPECT((SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) != 0);
  EXPECT(SDL_GetWindowFullscreenMode(w) == nullptr);
  send(SDL_EVENT_WINDOW_FOCUS_GAINED);
  EXPECT(sdlfe::pointerHeldToScreen());
  send(SDL_EVENT_WINDOW_FOCUS_LOST);
  EXPECT(!sdlfe::pointerHeldToScreen());
  send(SDL_EVENT_WINDOW_FOCUS_GAINED);
  EXPECT(sdlfe::pointerHeldToScreen());
  display.setFullScreen(false);
  send(SDL_EVENT_WINDOW_LEAVE_FULLSCREEN);
  EXPECT(!sdlfe::pointerHeldToScreen());
  display.setFullScreen(true);
  send(SDL_EVENT_WINDOW_ENTER_FULLSCREEN);
  EXPECT(sdlfe::pointerHeldToScreen());
  display.close();
  display = headlessDisplay();
  upgrades::widescreen::settings() = {};
  SDL_Quit();
}

// MC1-320: the system pointer hidden over the game whenever the game hides it: through focus lost and regained, the
// mouse leaving and coming back, and a screen change; shown outside (focus elsewhere, mouse out) and once the game
// shows it (docs/fixes.md, display: the pointer and the present queue).
TEST(sdl_pointer_stays_hidden_over_the_game) {
  headless();
  sdlfe::useSdlDisplay();
  EXPECT(display.open("pointer", 640, 480, false));
  int n = 0;
  SDL_Window** all = SDL_GetWindows(&n);
  const SDL_WindowID id = all && n > 0 ? SDL_GetWindowID(all[0]) : 0;
  SDL_free(all);
  const auto send = [id](SDL_EventType type) {
    SDL_Event e{};
    e.type = type;
    e.window.windowID = id;
    SDL_PushEvent(&e);
    DisplayMessage m;
    while (display.peekMessage(&m)) {
    }
  };
  display.setCursorVisible(false);
  send(SDL_EVENT_WINDOW_FOCUS_GAINED);
  send(SDL_EVENT_WINDOW_MOUSE_ENTER);
  EXPECT(sdlfe::pointerHiddenOverGame() && !SDL_CursorVisible());
  send(SDL_EVENT_WINDOW_FOCUS_LOST);
  EXPECT(!sdlfe::pointerHiddenOverGame());
  send(SDL_EVENT_WINDOW_FOCUS_GAINED);
  EXPECT(sdlfe::pointerHiddenOverGame() && !SDL_CursorVisible());
  send(SDL_EVENT_WINDOW_MOUSE_LEAVE);
  EXPECT(!sdlfe::pointerHiddenOverGame());
  send(SDL_EVENT_WINDOW_MOUSE_ENTER);
  EXPECT(sdlfe::pointerHiddenOverGame() && !SDL_CursorVisible());
  display.setFullScreen(true);
  send(SDL_EVENT_WINDOW_ENTER_FULLSCREEN);
  EXPECT(sdlfe::pointerHiddenOverGame() && !SDL_CursorVisible());
  display.setFullScreen(false);
  send(SDL_EVENT_WINDOW_LEAVE_FULLSCREEN);
  EXPECT(sdlfe::pointerHiddenOverGame() && !SDL_CursorVisible());
  display.setCursorVisible(true);
  EXPECT(!sdlfe::pointerHiddenOverGame() && SDL_CursorVisible());
  display.close();
  EXPECT(!sdlfe::pointerHiddenOverGame());
  display = headlessDisplay();
  SDL_Quit();
}

// MC1-319: the hardware cursor (an upgrade, off by default): with it on the game's own cursor shape, in the game's
// colors, is the system's cursor at its hot spot and nothing is drawn into the frame; off, the original's cursor in
// the frame (docs/hardware-cursor.md).
TEST(sdl_hardware_cursor_is_the_games_cursor) {
  headless();
  struct Shot {
    std::vector<uint8_t> pixels, colors;
  };
  static Shot last, off, on;
  static int32_t mx = -1, my = -1, shape = -1;
  static bool offDrawn = false, onClean = false, onShown = false, offAgain = false, made = false;
  static upgrades::cursor::Image img;
  made = false;
  img = upgrades::cursor::Image{};
  last = off = on = Shot{};
  mx = my = shape = -1;
  offDrawn = onClean = onShown = offAgain = false;
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/hardware_cursor";
  fs::remove_all(dir);
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  upgrades::cursor::hardware() = false;
  sdlfe::useSdlDisplay();
  static void (*sdlPresent)(const uint8_t*, int32_t, int32_t, const uint8_t*) = nullptr;
  sdlPresent = display.present;
  display.present = [](const uint8_t* pixels, int32_t w, int32_t h, const uint8_t* c) {
    last.pixels.assign(pixels, pixels + size_t(w) * size_t(h));
    last.colors.assign(c, c + 256 * 4);
    sdlPresent(pixels, w, h, c);
  };
  DebugStart d;
  d.gif = kGif;
  d.frames = 10;
  d.eachFrame = [](int32_t frame) {
    if (frame == 2) {
      int n = 0;
      SDL_Window** all = SDL_GetWindows(&n);
      SDL_Event e{};
      e.type = SDL_EVENT_MOUSE_MOTION;
      e.motion.windowID = all && n > 0 ? SDL_GetWindowID(all[0]) : 0;
      e.motion.x = 200.5f;
      e.motion.y = 150.5f;
      SDL_free(all);
      SDL_PushEvent(&e);
    } else if (frame == 4) {
      off = last;
      offDrawn = mouse.AG_MouseBuffer != 0 && !sdlfe::hardwareCursorShown();
      mx = mouse.AG_mouseX, my = mouse.AG_mouseY, shape = application->cursor;
      made = shape >= 0 && off.colors.size() == 1024 && upgrades::cursor::image(mouse.cursorShapes[shape], 0, off.colors.data(), &img);
      upgrades::cursor::hardware() = true;
    } else if (frame == 6) {
      on = last;
      onClean = mouse.AG_MouseBuffer == 0;
      onShown = sdlfe::hardwareCursorShown() && SDL_CursorVisible();
      upgrades::cursor::hardware() = false;
    } else if (frame == 8) {
      offAgain = !sdlfe::hardwareCursorShown() && !SDL_CursorVisible() && mouse.AG_MouseBuffer != 0;
    }
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  EXPECT(offDrawn);
  EXPECT(onClean);
  EXPECT(onShown);
  EXPECT(offAgain);
  EXPECT(mx == 200 && my == 150 && shape >= 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  upgrades::cursor::hardware() = false;
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  EXPECT(made);
  EXPECT(off.pixels.size() == 640 * 480 && on.pixels.size() == 640 * 480);
  if (!made || off.pixels.size() != 640 * 480 || on.pixels.size() != 640 * 480) return;
  const auto color = [&](uint8_t index) {
    const uint8_t* c = off.colors.data() + index * 4;
    return 0xff000000u | uint32_t(c[2]) << 16 | uint32_t(c[1]) << 8 | c[0];
  };
  int32_t differ = 0, outside = 0, wrong = 0, opaque = 0, misdrawn = 0;
  for (int32_t y = 0; y < 480; ++y)
    for (int32_t x = 0; x < 640; ++x) {
      const size_t at = size_t(y) * 640 + size_t(x);
      if (off.pixels[at] == on.pixels[at]) continue;
      ++differ;
      const int32_t ix = x - mx + img.hotX, iy = y - my + img.hotY;
      if (ix < 0 || iy < 0 || ix >= img.w || iy >= img.h) {
        ++outside;
        continue;
      }
      if (img.argb[size_t(iy) * size_t(img.w) + size_t(ix)] != color(off.pixels[at])) ++wrong;
    }
  for (int32_t iy = 0; iy < img.h; ++iy)
    for (int32_t ix = 0; ix < img.w; ++ix) {
      const uint32_t px = img.argb[size_t(iy) * size_t(img.w) + size_t(ix)];
      if ((px >> 24) == 0) continue;
      ++opaque;
      const int32_t x = mx - img.hotX + ix, y = my - img.hotY + iy;
      if (x >= 0 && y >= 0 && x < 640 && y < 480 && color(off.pixels[size_t(y) * 640 + size_t(x)]) != px) ++misdrawn;
    }
  EXPECT(differ > 10);
  EXPECT(outside == 0);
  EXPECT(wrong == 0);
  EXPECT(opaque >= differ);
  EXPECT(misdrawn == 0);
  std::printf("  hardware cursor: shape %d, %dx%d hot %d,%d, %d opaque, %d frame pixels the original drew\n", shape, img.w,
              img.h, img.hotX, img.hotY, opaque, differ);
}

// MC1-319: the original's cursor reaches the screen in the first present after the game takes in the mouse's move:
// the frames from an SDL motion event read to the one that shows the cursor there (docs/hardware-cursor.md, Why).
TEST(sdl_cursor_shows_in_the_next_present) {
  headless();
  static std::vector<std::pair<int32_t, int32_t>> drawn;
  static size_t pushedAt = 0, takenAt = 0;
  drawn.clear();
  pushedAt = takenAt = 0;
  const fs::path before = fs::current_path();
  fs::current_path(install());
  const std::string dir = std::string(MCG_TEST_TMP) + "/cursor_latency";
  fs::remove_all(dir);
  fs::create_directories(dir);
  setWriteFolder(dir);
  EXPECT(loadStringResources("MCX.EXE"));
  upgrades::cursor::hardware() = false;
  sdlfe::useSdlDisplay();
  static void (*sdlPresent)(const uint8_t*, int32_t, int32_t, const uint8_t*) = nullptr;
  sdlPresent = display.present;
  display.present = [](const uint8_t* pixels, int32_t w, int32_t h, const uint8_t* c) {
    drawn.emplace_back(mouse.AG_MouseBuffer != 0 ? int32_t(mouse.AG_mouseX) : -1, int32_t(mouse.AG_mouseY));
    sdlPresent(pixels, w, h, c);
  };
  static bool (*sdlPeek)(DisplayMessage*) = nullptr;
  sdlPeek = display.peekMessage;
  display.peekMessage = [](DisplayMessage* m) {
    const bool got = sdlPeek(m);
    int32_t x, y;
    winput::cursorPos(&x, &y);
    if (pushedAt > 0 && takenAt == 0 && x == 321 && y == 123) takenAt = drawn.size();
    return got;
  };
  DebugStart d;
  d.gif = kGif;
  d.frames = 8;
  d.eachFrame = [](int32_t frame) {
    if (frame != 4) return;
    int n = 0;
    SDL_Window** all = SDL_GetWindows(&n);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = all && n > 0 ? SDL_GetWindowID(all[0]) : 0;
    e.motion.x = 321.5f;
    e.motion.y = 123.5f;
    SDL_free(all);
    SDL_PushEvent(&e);
    pushedAt = drawn.size();
  };
  installDebugStart(d);
  char line[] = "";
  EXPECT(WinMain(line) == 0);
  display = headlessDisplay();
  gameHooks = GameHooks{};
  setWriteFolder("");
  fs::current_path(before);
  SDL_Quit();
  size_t shown = 0;
  for (size_t i = pushedAt; i < drawn.size() && shown == 0; ++i)
    if (drawn[i] == std::make_pair(321, 123)) shown = i + 1;
  EXPECT(pushedAt > 0 && takenAt >= pushedAt && shown > takenAt);
  EXPECT(shown - takenAt == 1);
  std::printf("  the motion event pushed after present %d, taken in after present %d, the cursor there in present %d\n",
              int(pushedAt), int(takenAt), int(shown));
}

// MC1-414: the pixel filter (docs/pixel-filter.md). The published Scale2x and Scale3x rules on a neighborhood worked by
// hand, flat areas left flat, the edges' own pixels as the neighbors beyond them, and the setting's text.
TEST(pixel_filter_scales_as_the_published_rules) {
  namespace pf = upgrades::filter;
  // A B C / D E F / G H I = 7 2 5 / 2 1 3 / 6 4 8: B == D, B != H, D != F.
  const std::vector<uint32_t> frame = {7, 2, 5, 2, 1, 3, 6, 4, 8};
  std::vector<uint32_t> out;
  pf::apply(pf::Kind::scale2x, frame.data(), 3, 3, out);
  EXPECT(out.size() == 36);
  const auto at2 = [&](int x, int y) { return out[size_t(y) * 6 + size_t(x)]; };
  EXPECT(at2(2, 2) == 2 && at2(3, 2) == 1 && at2(2, 3) == 1 && at2(3, 3) == 1);  // E0 = D (== B); E1, E2, E3 = E
  pf::apply(pf::Kind::scale3x, frame.data(), 3, 3, out);
  EXPECT(out.size() == 81);
  const auto at3 = [&](int x, int y) { return out[size_t(y) * 9 + size_t(x)]; };
  const uint32_t want3[9] = {2, 2, 1, 2, 1, 1, 1, 1, 1};  // E0 = D, E1 = B (D == B, E != C), E3 = D (E != G)
  for (int k = 0; k < 9; ++k) EXPECT(at3(3 + k % 3, 3 + k / 3) == want3[k]);
  // Flat stays flat; the edge pixels' neighbors beyond the frame are themselves (a one-pixel frame).
  const std::vector<uint32_t> flat(16, 0x123456), one = {9};
  for (pf::Kind k : {pf::Kind::scale2x, pf::Kind::scale3x, pf::Kind::scale4x}) {
    pf::apply(k, flat.data(), 4, 4, out);
    EXPECT(out.size() == size_t(16 * pf::factor(k) * pf::factor(k)));
    for (uint32_t v : out) EXPECT(v == 0x123456);
    pf::apply(k, one.data(), 1, 1, out);
    EXPECT(out.size() == size_t(pf::factor(k) * pf::factor(k)));
    for (uint32_t v : out) EXPECT(v == 9);
  }
  pf::apply(pf::Kind::none, frame.data(), 3, 3, out);
  EXPECT(out == frame);
  // Scale4x is Scale2x twice.
  std::vector<uint32_t> two, four;
  pf::apply(pf::Kind::scale2x, frame.data(), 3, 3, two);
  pf::apply(pf::Kind::scale2x, two.data(), 6, 6, four);
  pf::apply(pf::Kind::scale4x, frame.data(), 3, 3, out);
  EXPECT(out == four);
  // The setting's text: a line in mcg.cfg and --pixel-filter's save, other lines kept; scale4x, the default, leaves no
  // line and none says so.
  pf::Kind k = pf::Kind::scale4x;
  EXPECT(pf::parse("scale3x", &k) && k == pf::Kind::scale3x);
  EXPECT(!pf::parse("xbrz", &k) && k == pf::Kind::scale3x);
  const std::string path = std::string(MCG_TEST_TMP) + "/pixel_filter.cfg";
  std::ofstream(path) << "bugfixes = 1\nresolution = 1920x1080\n";
  EXPECT(pf::save(path, pf::Kind::scale2x));
  EXPECT(pf::save(path, pf::Kind::scale3x));
  std::ifstream in(path);
  std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  EXPECT(all == "bugfixes = 1\nresolution = 1920x1080\npixel_filter = scale3x\n");
  pf::kind() = pf::Kind::none;
  EXPECT(pf::readLine("pixel_filter", "scale4x") && pf::kind() == pf::Kind::scale4x);
  EXPECT(pf::readLine("pixel_filter", "bad") && pf::kind() == pf::Kind::scale4x);
  EXPECT(!pf::readLine("resolution", "off"));
  pf::kind() = pf::Kind::none;
  EXPECT(pf::save(path, pf::Kind::scale4x));
  std::ifstream again(path);
  std::string rest((std::istreambuf_iterator<char>(again)), std::istreambuf_iterator<char>());
  EXPECT(rest == "bugfixes = 1\nresolution = 1920x1080\n");
  EXPECT(pf::save(path, pf::Kind::none));
  std::ifstream third(path);
  std::string none((std::istreambuf_iterator<char>(third)), std::istreambuf_iterator<char>());
  EXPECT(none == "bugfixes = 1\nresolution = 1920x1080\npixel_filter = none\n");
}

// MC1-414: with the filter "none" the display shows the frame as it always did (each game pixel its palette color, 2x2
// on a surface twice the frame); "scale2x" changes the staircase's corners and nothing else; "none" again is the first
// frame byte for byte.
TEST(sdl_pixel_filter_none_is_todays_frame_and_scale2x_changes_only_the_corners) {
  headless();
  namespace pf = upgrades::filter;
  const Display saved = display;
  sdlfe::useSdlDisplay();
  sdlfe::requestOutputSurface(1280, 960);
  EXPECT(display.open("mcg pixel filter", 640, 480, false));
  std::vector<uint8_t> pixels(640 * 480, 1), colors(1024, 0);
  for (int y = 0; y < 480; ++y)
    for (int x = 0; x < 640; ++x) pixels[size_t(y) * 640 + size_t(x)] = (x > 100 + y / 2 && x < 500) ? 2 : 1;  // a slanted edge
  colors[4 + 0] = 255;  // index 1: color bytes (b, g, r) as the lut reads them
  colors[8 + 1] = 255;  // index 2
  const auto shot = [&](pf::Kind k, std::vector<uint32_t>* out) {
    pf::kind() = k;
    const std::string path = std::string(MCG_TEST_TMP) + "/pixel_filter_shot.bmp";
    sdlfe::requestOutputShot(path);
    display.present(pixels.data(), 640, 480, colors.data());
    SDL_Surface* s = SDL_LoadBMP(path.c_str());
    EXPECT(s != nullptr && s->w == 1280 && s->h == 960);
    out->assign(size_t(1280) * 960, 0);
    if (!s) return;
    for (int y = 0; y < 960; ++y)
      for (int x = 0; x < 1280; ++x) {
        Uint8 r = 0, g = 0, b = 0;
        SDL_ReadSurfacePixel(s, x, y, &r, &g, &b, nullptr);
        (*out)[size_t(y) * 1280 + size_t(x)] = uint32_t(r) << 16 | uint32_t(g) << 8 | b;
      }
    SDL_DestroySurface(s);
  };
  std::vector<uint32_t> none, scaled, again;
  shot(pf::Kind::none, &none);
  shot(pf::Kind::scale2x, &scaled);
  shot(pf::Kind::none, &again);
  uint32_t lut[3] = {0, 0x0000ff, 0x00ff00};
  int32_t wrong = 0, changed = 0, far = 0;
  for (int y = 0; y < 960; ++y)
    for (int x = 0; x < 1280; ++x) {
      if (none[size_t(y) * 1280 + size_t(x)] != lut[pixels[size_t(y / 2) * 640 + size_t(x / 2)]]) ++wrong;
      if (scaled[size_t(y) * 1280 + size_t(x)] != none[size_t(y) * 1280 + size_t(x)]) {
        ++changed;
        const int px = x / 2, py = y / 2, edge = 100 + py / 2;  // a changed pixel lies beside the slanted edge
        if (std::abs(px - edge) > 2 && std::abs(px - 500) > 2) ++far;
      }
    }
  EXPECT(wrong == 0);
  EXPECT(changed > 0 && far == 0);
  EXPECT(again == none);
  std::printf("  filter none: %d pixels off the palette's colors; scale2x changes %d, %d of them away from the edge\n", wrong,
              changed, far);
  pf::kind() = pf::Kind::none;
  sdlfe::requestOutputSurface(0, 0);
  display = saved;
  SDL_Quit();
}

// MC1-416: full color (docs/full-color.md). A blend keeps its exact color beside the index; the display shows it while the
// pixel still holds that index, follows the palette of the frame shown, and forgets it after the frame.
TEST(sdl_full_color_blend_is_exact_and_loses_to_what_is_drawn_after) {
  headless();
  namespace fc = upgrades::fullcolor;
  const Display saved = display;
  sdlfe::useSdlDisplay();
  sdlfe::requestOutputSurface(1280, 960);
  EXPECT(display.open("mcg full color", 640, 480, false));
  std::vector<uint8_t> pixels(640 * 480, 20), colors(1024, 0);
  const auto setColor = [&](std::vector<uint8_t>& c, int i, int r, int g, int b) {
    c[size_t(i) * 4] = uint8_t(b), c[size_t(i) * 4 + 1] = uint8_t(g), c[size_t(i) * 4 + 2] = uint8_t(r);
  };
  setColor(colors, 20, 200, 100, 40);  // the screen
  setColor(colors, 30, 96, 56, 24);    // what the table's nearest color is for half of it: exactly (100, 50, 20)
  setColor(colors, 40, 10, 240, 10);   // a sprite drawn over
  fc::clearRows();
  fc::setRow(5, 0, 0, 0, 0.0f, 0.5f);  // half the screen
  AlphaTable[(5u << 8) | 20] = 30;
  WINDOW w{pixels.data(), 639, 479, nullptr, nullptr};
  const sprites::Canvas canvas(&w);
  const auto shot = [&](const std::vector<uint8_t>& pal, std::vector<uint32_t>* out) {
    const std::string path = std::string(MCG_TEST_TMP) + "/full_color_shot.bmp";
    sdlfe::requestOutputShot(path);
    display.present(pixels.data(), 640, 480, pal.data());
    SDL_Surface* s = SDL_LoadBMP(path.c_str());
    EXPECT(s != nullptr && s->w == 1280 && s->h == 960);
    out->assign(size_t(640) * 480, 0);
    if (!s) return;
    for (int y = 0; y < 480; ++y)
      for (int x = 0; x < 640; ++x) {
        Uint8 r = 0, g = 0, b = 0;
        SDL_ReadSurfacePixel(s, x * 2, y * 2, &r, &g, &b, nullptr);
        (*out)[size_t(y) * 640 + size_t(x)] = uint32_t(r) << 16 | uint32_t(g) << 8 | b;
      }
    SDL_DestroySurface(s);
  };
  const auto near = [](uint32_t c, int r, int g, int b) {
    return std::abs(int(c >> 16 & 255) - r) <= 1 && std::abs(int(c >> 8 & 255) - g) <= 1 && std::abs(int(c & 255) - b) <= 1;
  };
  const auto blendRows = [&](int y0, int y1) {  // the screen color again, then the blend over it
    for (int y = y0; y < y1; ++y)
      for (int x = 100; x < 140; ++x) {
        pixels[size_t(y) * 640 + size_t(x)] = 20;
        pixels[size_t(y) * 640 + size_t(x)] = canvas.blend(int64_t(y) * 640 + x, 5);
      }
  };
  std::vector<uint32_t> img;
  fc::on = true;
  shot(colors, &img);  // the first frame binds the side record and the palette
  blendRows(100, 140);
  shot(colors, &img);
  EXPECT(pixels[100 * 640 + 100] == 30);
  EXPECT(near(img[100 * 640 + 100], 100, 50, 20));  // exact, not the table's (96, 56, 24)
  EXPECT(near(img[50 * 640 + 50], 200, 100, 40));   // not blended: the palette
  // a sprite drawn over the lower half of it, and a pixel drawn with the blend's own index
  blendRows(100, 140);
  for (int y = 120; y < 140; ++y)
    for (int x = 100; x < 140; ++x) pixels[size_t(y) * 640 + size_t(x)] = 40;
  shot(colors, &img);
  EXPECT(near(img[110 * 640 + 110], 100, 50, 20));
  EXPECT(near(img[130 * 640 + 110], 10, 240, 10));  // the sprite wins
  // the record lasts one frame: a blend elsewhere in the next one leaves these pixels to the palette
  blendRows(200, 210);
  shot(colors, &img);
  EXPECT(near(img[205 * 640 + 110], 100, 50, 20));
  EXPECT(near(img[110 * 640 + 110], 96, 56, 24));
  // a fade over a blend: the palette is half as bright when the frame is shown
  blendRows(100, 140);
  std::vector<uint8_t> dim = colors;
  for (size_t i = 0; i < dim.size(); ++i) dim[i] = uint8_t(dim[i] / 2);
  shot(dim, &img);
  EXPECT(near(img[110 * 640 + 110], 50, 25, 10));
  // off: the same draws show the palette's colors only, and no record is made
  fc::on = false;
  blendRows(100, 140);
  shot(colors, &img);
  EXPECT(pixels[100 * 640 + 100] == 30);
  EXPECT(near(img[110 * 640 + 110], 96, 56, 24));
  std::printf("  full color: exact (100, 50, 20) against the table's (96, 56, 24); a sprite, a fade and off checked\n");
  fc::on = true;
  fc::clearRows();
  std::memset(AlphaTable, 0, sizeof AlphaTable);
  sdlfe::requestOutputSurface(0, 0);
  display = saved;
  SDL_Quit();
}

// MC1-419: full color is on by default (docs/full-color.md). With no setting a blend shows its exact color, with
// full_color = off in mcg.cfg the table's; a saved full_color = on still reads on; --full-color off saves the off line
// and --full-color on takes it away.
TEST(mcg_full_color_is_on_by_default) {
  headless();
  namespace fc = upgrades::fullcolor;
  const std::string root = std::string(MCG_TEST_TMP) + "/mcg_full_color_default";
  fs::remove_all(root);
  const auto start = [&](const std::string& name, const std::string& cfg, const std::string& flag, bool before) {
    const std::string dir = root + "/" + name;
    fs::create_directories(dir);
    if (!cfg.empty()) std::ofstream(dir + "/mcg.cfg") << cfg;
    fc::on = before;
    sdlfe::AppOptions o;
    o.gameDir = install();
    o.writeDir = dir;
    o.showGif = kGif;
    o.frames = 2;
    o.fullColor = flag;
    EXPECT(sdlfe::run_app(o) == 0);
    std::ifstream in(dir + "/mcg.cfg");
    std::string all, line;
    while (std::getline(in, line))
      if (line.compare(0, 10, "display = ") != 0) all += line + "\n";  // MC1-424: the screen it ended on is the run's own
    return all;
  };
  // a blend through the table's row 5 over index 20, shown: (100, 50, 20) exact, (96, 56, 24) the table's
  const auto blendShown = [] {
    const Display saved = display;
    sdlfe::useSdlDisplay();
    sdlfe::requestOutputSurface(640, 480);
    upgrades::filter::kind() = upgrades::filter::Kind::none;  // the shown pixel is the blend's, not a scaler's
    EXPECT(display.open("mcg full color default", 640, 480, false));
    std::vector<uint8_t> pixels(640 * 480, 20), colors(1024, 0);
    colors[20 * 4] = 40, colors[20 * 4 + 1] = 100, colors[20 * 4 + 2] = 200;
    colors[30 * 4] = 24, colors[30 * 4 + 1] = 56, colors[30 * 4 + 2] = 96;
    fc::clearRows();
    fc::setRow(5, 0, 0, 0, 0.0f, 0.5f);
    AlphaTable[(5u << 8) | 20] = 30;
    WINDOW w{pixels.data(), 639, 479, nullptr, nullptr};
    const sprites::Canvas canvas(&w);
    const std::string path = std::string(MCG_TEST_TMP) + "/full_color_default.bmp";
    display.present(pixels.data(), 640, 480, colors.data());
    pixels[100 * 640 + 100] = canvas.blend(100 * 640 + 100, 5);
    sdlfe::requestOutputShot(path);
    display.present(pixels.data(), 640, 480, colors.data());
    uint32_t shown = 0;
    if (SDL_Surface* s = SDL_LoadBMP(path.c_str())) {
      Uint8 r = 0, g = 0, b = 0;
      SDL_ReadSurfacePixel(s, 100, 100, &r, &g, &b, nullptr);
      shown = uint32_t(r) << 16 | uint32_t(g) << 8 | b;
      SDL_DestroySurface(s);
    }
    fc::clearRows();
    std::memset(AlphaTable, 0, sizeof AlphaTable);
    sdlfe::requestOutputSurface(0, 0);
    display = saved;
    SDL_Quit();
    return shown;
  };
  EXPECT(start("none", "", "", false).find("full_color") == std::string::npos && fc::on);
  const uint32_t exact = blendShown();
  EXPECT(start("off", "full_color = off\n", "", true) == "full_color = off\n" && !fc::on);
  const uint32_t table = blendShown();
  EXPECT(start("today", "full_color = on\n", "", false) == "full_color = on\n" && fc::on);
  EXPECT(start("flag", "bugfixes = 1\n", "off", true) == "bugfixes = 1\nfull_color = off\n" && !fc::on);
  EXPECT(start("flag", "", "on", false) == "bugfixes = 1\n" && fc::on);
  std::printf("  no setting shows %06x, full_color = off %06x\n", unsigned(exact), unsigned(table));
  EXPECT(exact == 0x643214 && table == 0x603818);
  fc::on = true;
}

// MC1-420: the pixel filter is scale4x by default (docs/pixel-filter.md). With no setting a start has scale4x and writes no
// line; pixel_filter = none in mcg.cfg gives the original's frame; today's lines (scale2x) still read; --pixel-filter
// none saves the none line, --pixel-filter scale4x takes it away.
TEST(mcg_pixel_filter_is_scale4x_by_default) {
  headless();
  namespace pf = upgrades::filter;
  const std::string root = std::string(MCG_TEST_TMP) + "/mcg_pixel_filter_default";
  fs::remove_all(root);
  const auto start = [&](const std::string& name, const std::string& cfg, const std::string& flag, pf::Kind before) {
    const std::string dir = root + "/" + name;
    fs::create_directories(dir);
    if (!cfg.empty()) std::ofstream(dir + "/mcg.cfg") << cfg;
    pf::kind() = before;
    sdlfe::AppOptions o;
    o.gameDir = install();
    o.writeDir = dir;
    o.showGif = kGif;
    o.frames = 2;
    o.pixelFilter = flag;
    EXPECT(sdlfe::run_app(o) == 0);
    std::ifstream in(dir + "/mcg.cfg");
    std::string all, line;
    while (std::getline(in, line))
      if (line.compare(0, 10, "display = ") != 0) all += line + "\n";  // MC1-424: the screen it ended on is the run's own
    return all;
  };
  EXPECT(start("none", "", "", pf::Kind::none).find("pixel_filter") == std::string::npos && pf::kind() == pf::Kind::scale4x);
  EXPECT(start("old", "bugfixes = 1\n", "", pf::Kind::scale2x) == "bugfixes = 1\n" && pf::kind() == pf::Kind::scale4x);
  EXPECT(start("off", "pixel_filter = none\n", "", pf::Kind::scale4x) == "pixel_filter = none\n" && pf::kind() == pf::Kind::none);
  EXPECT(start("today", "pixel_filter = scale2x\n", "", pf::Kind::none) == "pixel_filter = scale2x\n" && pf::kind() == pf::Kind::scale2x);
  EXPECT(start("flag", "bugfixes = 1\n", "none", pf::Kind::scale4x) == "bugfixes = 1\npixel_filter = none\n" && pf::kind() == pf::Kind::none);
  EXPECT(start("flag", "", "scale4x", pf::Kind::none) == "bugfixes = 1\n" && pf::kind() == pf::Kind::scale4x);
  pf::kind() = pf::Kind::none;
}

// MC1-321: a plain start (no --resolution, no resolution line) is widescreen at the desktop's shape: a 16:9 desktop
// gets the 854x480 frame, --resolution off on it the original 640x480, and SDL's own dummy desktop (1024x768, 4:3)
// 640x480 (docs/widescreen.md, The setting).
// MC1-324: a plain start has the hardware cursor (docs/hardware-cursor.md "The default"), unless mcg.cfg says
// hardware_cursor = 0; on SDL's dummy video, which every test runs on, the cursor stays drawn.
TEST(mcg_plain_start_has_the_hardware_cursor) {
  headless();
  const auto start = [](const char* driver, const char* cfg, const char* name) {
    sdlfe::AppOptions o;
    o.gameDir = install();
    o.writeDir = std::string(MCG_TEST_TMP) + "/" + name;
    fs::remove_all(o.writeDir);
    fs::create_directories(o.writeDir);
    if (cfg) std::ofstream(o.writeDir + "/mcg.cfg") << cfg;
    o.videoDriver = driver;
    o.frames = 3;
    EXPECT(sdlfe::run_app(o) == 0);
    const bool on = upgrades::cursor::hardware();
    upgrades::cursor::hardware() = false;
    return on;
  };
  const bool real = start("cocoa", nullptr, "hw_real");
  const bool turnedOff = start("cocoa", "hardware_cursor = 0\n", "hw_off");
  const bool dummy = start("", nullptr, "hw_dummy");
  const bool offscreen = start("offscreen", nullptr, "hw_offscreen");
  EXPECT(real && !turnedOff && !dummy && !offscreen);
  std::printf("  a real driver %d, hardware_cursor = 0 %d, dummy %d, offscreen %d\n", real, turnedOff, dummy, offscreen);
}

TEST(mcg_plain_start_is_widescreen_at_the_desktops_shape) {
  headless();
  const auto start = [](const std::string& desktop, const std::string& resolution, const char* name) {
    sdlfe::AppOptions o;
    o.gameDir = install();
    o.writeDir = std::string(MCG_TEST_TMP) + "/" + name;
    fs::remove_all(o.writeDir);
    o.desktop = desktop;
    o.resolution = resolution;
    o.frames = 3;
    EXPECT(sdlfe::run_app(o) == 0);
    return std::make_pair(int32_t(shell.displayWidth), int32_t(shell.displayHeight));
  };
  const auto wide = start("1920x1080", "", "plain_wide");
  EXPECT(wide.first == 854 && wide.second == 480);
  {  // MC1-424: a plain start saves nothing but the screen it ended on
    std::ifstream in(std::string(MCG_TEST_TMP) + "/plain_wide/mcg.cfg");
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT(text.empty() || (text.compare(0, 10, "display = ") == 0 && text.find('\n') == text.size() - 1));
  }
  const auto off = start("1920x1080", "off", "plain_off");
  EXPECT(off.first == 640 && off.second == 480);
  const auto dummy = start("", "", "plain_dummy");
  EXPECT(dummy.first == 640 && dummy.second == 480);
  std::printf("  16:9 desktop %dx%d, off %dx%d, the dummy desktop %dx%d\n", wide.first, wide.second, off.first, off.second,
              dummy.first, dummy.second);
}

namespace {
// MC1-332: mis0101's objectives at its start (MIS0101.FIT: three, all primary and incomplete; 1_1INIT.ABI places
// each on a building, by terrain part: 0 the gas tower 15,183, 1 the garrisons 22,102, 22,80, 21,98 (the last
// kept), 2 Camp Beta's HQ 9,337).
struct ObjectiveRun {
  bool read = false;
  int32_t count = 0, first = -1, teamCount = 0;
  ScenarioObjective goals[3] = {};
  bool found[3] = {};
  float at[3][2] = {};
};
ObjectiveRun objectiveRun;

void readObjectives(int frame) {
  ObjectiveRun& r = objectiveRun;
  if (r.read || events.scenario == nullptr || events.turn < 3 || homeTeam == nullptr) return;
  r.read = true;
  r.count = events.scenario->numObjectives;
  r.first = homeTeam->field14, r.teamCount = homeTeam->field18;
  const int32_t parts[3][2] = {{15, 183}, {21, 98}, {9, 337}};
  for (int32_t i = 0; i < 3 && i < r.count; ++i) {
    r.goals[i] = events.scenario->objectives[i];
    BaseObject* const b = objectList->findObjectFromPart((parts[i][0] * 400 + parts[i][1]) * 8 + 0x1000);
    GameObject* const o = b != nullptr ? static_cast<GameObject*>(b) : nullptr;
    r.found[i] = o != nullptr;
    if (o) r.at[i][0] = o->getPosition().x, r.at[i][1] = o->getPosition().y;
  }
  display.postQuit();
}
}  // namespace

// MC1-332: mis0101 at its start shows its three objectives, each at its building (placed by Terrain::updateAllObjects
// at load, before the mission's init script reads them), widescreen on and off.
TEST(mcg_mission_1_objectives_at_their_buildings) {
  headless();
  for (const char* resolution : {"1920x1080", "off"}) {
    objectiveRun = ObjectiveRun{};
    sdlfe::AppOptions o;
    o.gameDir = install();
    o.writeDir = std::string(MCG_TEST_TMP) + "/mis0101_objectives_" + (resolution[0] == 'o' ? "off" : "wide");
    fs::remove_all(o.writeDir);
    o.mission = "mis0101";
    o.resolution = resolution;
    o.frames = 3000;
    o.eachFrame = readObjectives;
    EXPECT(sdlfe::run_app(o) == 0);
    const ObjectiveRun& r = objectiveRun;
    std::printf("  %s: %d objectives, the home team's %d from %d\n", resolution, r.count, r.teamCount, r.first);
    EXPECT(r.read && r.count == 3 && r.first == 0 && r.teamCount == 3);
    for (int32_t i = 0; i < 3; ++i) {
      const ScenarioObjective& g = r.goals[i];
      std::printf("    %d \"%s\" type %u status %u at %.1f,%.1f,%.1f; its building %s at %.1f,%.1f\n", i + 1, g.name, g.type,
                  g.status, double(g.x), double(g.y), double(g.z), r.found[i] ? "found" : "missing", double(r.at[i][0]),
                  double(r.at[i][1]));
      EXPECT(g.type == 0 && g.status == 0 && r.found[i] && g.x == r.at[i][0] && g.y == r.at[i][1]);
      EXPECT(r.at[i][0] != 0.0f || r.at[i][1] != 0.0f);
    }
    EXPECT(r.at[0][0] != r.at[1][0] && r.at[1][0] != r.at[2][0] && r.at[0][0] != r.at[2][0]);
  }
  objectiveRun = ObjectiveRun{};
}

namespace {
// MC1-332: a campaign mission's objectives at its start (turn 3, after the init scripts), each with the object nearest
// to it on the map, and the positions its scripts give it in numbers (setObjectivePos(i, x, y, z) in the mission's
// script and the files it includes).
struct SweepObjective {
  ScenarioObjective goal{};
  float nearest = -1.0f;
  int32_t nearestClass = -1;
  std::vector<std::pair<float, float>> written;
};
struct SweepRun {
  bool read = false;
  std::string script;
  std::vector<SweepObjective> goals;
};
SweepRun sweepRun;

// The mission scripts, unpacked from MISSION.FST by the build's mcgpak, by lowercase name.
const std::map<std::string, fs::path>& missionScripts() {
  static std::map<std::string, fs::path> found;
  if (!found.empty()) return found;
  const fs::path dir = fs::path(MCG_TEST_TMP) / "mission_fst";
  if (!fs::exists(dir / "data")) {
    fs::remove_all(dir);
    const std::string cmd = std::string("\"") + MCG_PAK_PROGRAM + "\" unpack \"" + install() + "/MISSION.FST\" \"" +
                            dir.string() + "\"";
    EXPECT(std::system(cmd.c_str()) == 0);
  }
  std::error_code ec;
  for (const auto& e : fs::recursive_directory_iterator(dir, ec)) {
    std::string name = e.path().filename().string();
    for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (e.is_regular_file()) found[name] = e.path();
  }
  return found;
}

std::string scriptText(const std::string& name, int depth = 0) {
  std::string key = name;
  for (char& c : key) c = char(std::tolower(static_cast<unsigned char>(c)));
  const auto at = missionScripts().find(key);
  if (depth > 4 || at == missionScripts().end()) return {};
  std::ifstream in(at->second, std::ios::binary);
  std::string out;
  static const std::regex include(R"re(^\s*#include_\s*"([^"]+)")re", std::regex::icase);
  for (std::string line; std::getline(in, line);) {
    line = line.substr(0, line.find("//"));
    std::smatch m;
    if (std::regex_search(line, m, include)) out += scriptText(m[1].str(), depth + 1);
    else out += line + "\n";
  }
  return out;
}

void readSweep(int) {
  SweepRun& r = sweepRun;
  if (r.read || events.scenario == nullptr || events.turn < 3 || objectList == nullptr) return;
  r.read = true;
  r.script = events.scenario->scenarioScript;
  for (int32_t i = 0; i < events.scenario->numObjectives; ++i) {
    SweepObjective s;
    s.goal = events.scenario->objectives[i];
    BaseObject* at = nullptr;
    while (objectList->traverse(at) != nullptr) {
      auto* o = static_cast<GameObject*>(at);
      const float dx = o->getPosition().x - s.goal.x, dy = o->getPosition().y - s.goal.y;
      const float d = std::sqrt(dx * dx + dy * dy);
      if (s.nearest < 0.0f || d < s.nearest) s.nearest = d, s.nearestClass = o->objectClass;
    }
    r.goals.push_back(s);
  }
  display.postQuit();
}

// Every objective starts incomplete. One shown on the map (not at the unplaced -99) is where its scripts put it:
// at numbers they write for it, or on an object present at the start (the building, mech or turret whose position
// the script read with getObjectPosition), never at 0,0.
void sweepOne(const std::string& mission) {
  headless();
  sweepRun = SweepRun{};
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = std::string(MCG_TEST_TMP) + "/objectives_" + mission;
  fs::remove_all(o.writeDir);
  o.mission = mission;
  o.resolution = "off";
  o.frames = 3000;
  o.eachFrame = readSweep;
  EXPECT(sdlfe::run_app(o) == 0);
  EXPECT(sweepRun.read && !sweepRun.goals.empty());
  const std::string text = scriptText(sweepRun.script + ".abl");
  EXPECT(!text.empty());
  static const std::regex pos(R"re(setobjectivepos\s*\(\s*(\d+)\s*,\s*(-?[0-9.]+)\s*,\s*(-?[0-9.]+))re",
                              std::regex::icase);
  for (auto m = std::sregex_iterator(text.begin(), text.end(), pos); m != std::sregex_iterator(); ++m) {
    const size_t i = size_t(std::stoi((*m)[1].str()));
    if (i < sweepRun.goals.size()) sweepRun.goals[i].written.push_back({std::stof((*m)[2].str()), std::stof((*m)[3].str())});
  }
  std::printf("  %s (%s.abl): %zu objectives\n", mission.c_str(), sweepRun.script.c_str(), sweepRun.goals.size());
  for (size_t i = 0; i < sweepRun.goals.size(); ++i) {
    const SweepObjective& s = sweepRun.goals[i];
    const ScenarioObjective& g = s.goal;
    const bool unplaced = g.x == -99.0f && g.y == -99.0f;
    bool written = false;
    for (const auto& w : s.written) written = written || (g.x == w.first && g.y == w.second);
    const bool onObject = s.nearest >= 0.0f && s.nearest < 1.0f;
    std::printf("    %zu \"%s\" type %u status %u at %.1f,%.1f: %s; nearest object class %d at %.1f m\n", i + 1, g.name,
                g.type, g.status, double(g.x), double(g.y),
                unplaced ? "not shown" : written ? "the script's numbers" : onObject ? "on an object" : "NOWHERE",
                s.nearestClass, double(s.nearest));
    EXPECT(g.status == 0);
    if (unplaced) continue;
    EXPECT(g.x != 0.0f || g.y != 0.0f);
    EXPECT(written || onObject);
  }
  sweepRun = SweepRun{};
}

// Every mission in this process, one game after another (MC1-349: aSystem::stop clears what the original loads once, docs/testing.md).
// MCG_SWEEP_ONE names a single mission.
void sweepObjectives(const char*, const std::vector<std::string>& missions) {
  if (const char* one = std::getenv("MCG_SWEEP_ONE")) return sweepOne(one);
  EXPECT(!missionScripts().empty());
  for (const std::string& mission : missions) sweepOne(mission);
}

const std::vector<std::string> kSweepQuick = {"mcx0101", "mis0101", "mis0304", "mis0507", "mcx0304"};
}  // namespace

// MC1-332: the objectives of a few campaign missions at their start (the _all twin takes all 42).
TEST(mcg_campaign_objectives_at_their_targets) { sweepObjectives("mcg_campaign_objectives_at_their_targets", kSweepQuick); }

// MC1-332: every mission of both campaigns (MechCmdr1's 42: mis0101-0507 but mis0506, mcx0101-0304; MISSION.FST's
// mis0506 and mis0801 are in neither).
TEST(mcg_campaign_objectives_at_their_targets_all) {
  std::vector<std::string> all;
  for (int c = 1; c <= 5; ++c)
    for (int m = 1; m <= (c == 5 ? 7 : 6); ++m)
      if (c != 5 || m != 6) all.push_back("mis0" + std::to_string(c) + "0" + std::to_string(m));
  for (int c = 1; c <= 3; ++c)
    for (int m = 1; m <= 4; ++m) all.push_back("mcx0" + std::to_string(c) + "0" + std::to_string(m));
  sweepObjectives("mcg_campaign_objectives_at_their_targets_all", all);
}

namespace {
// MC1-331: a game folder with the movies the installer leaves on the CD (the setup copies them), the rest linked.
std::string gameWithCdMovies() {
  const fs::path dir = fs::path(MCG_TEST_TMP) / "game_cd_movies";
  const fs::path from = install();
  std::error_code ec;
  if (!fs::exists(dir / "data/movies/OPENING.SMK", ec)) {
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    for (auto it = fs::recursive_directory_iterator(from, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      const fs::path to = dir / fs::relative(it->path(), from);
      if (it->is_directory()) {
        fs::create_directories(to);
      } else {
        std::error_code e;
        fs::create_hard_link(it->path(), to, e);
        if (e) fs::copy_file(it->path(), to, fs::copy_options::overwrite_existing);
      }
    }
    for (const char* m : {"LOGOS1.SMK", "CLOSING.SMK", "OPENING.SMK"}) {
      const fs::path cd = fs::path(MCG_GAME_DIR) / "disc/DATA/MOVIES" / m, to = dir / "data/movies" / m;
      std::error_code e;
      fs::create_hard_link(cd, to, e);
      if (e) fs::copy_file(cd, to, fs::copy_options::overwrite_existing);
    }
  }
  return dir.string();
}

struct MovieFill {
  std::string write;
  bool wide = true;
  size_t wantMovies = 2;
  bool closingAsked = false;
  bool shotDue = false;
  bool shotForced = false;
  int shotAt = 0;
  const void* shotOf = nullptr;
  const void* smack = nullptr;
  int32_t height = 0, lastFrame = -1;
  bool taking = false, escaped = false;
  int32_t outW = 0, outH = 0;
  struct Taken {
    int32_t x, y, w, h;
    int32_t fw = 0, fh = 0;
    std::vector<uint8_t> pixels, colors;
  };
  std::vector<Taken> taken;
};
MovieFill movieFill;
bool (*movieFillPeekNext)(DisplayMessage*) = nullptr;
void (*movieFillPresentNext)(const uint8_t*, int32_t, int32_t, const uint8_t*) = nullptr;
int movieFillLooks = 0;

void movieFillPresent(const uint8_t* pixels, int32_t w, int32_t h, const uint8_t* colors) {
  MovieFill& m = movieFill;
  int32_t lit = 0, all = 0;
  if (m.shotDue && !m.taken.empty()) {
    const MovieFill::Taken& t = m.taken.back();
    for (int32_t y = t.y; y < t.y + t.h && y < h; y += 4)
      for (int32_t x = t.x; x < t.x + t.w && x < w; x += 4) {
        const uint8_t* c = &colors[size_t(pixels[size_t(y) * size_t(w) + size_t(x)]) * 4];
        ++all;
        lit += (c[0] | c[1] | c[2]) != 0;
      }
  }
  if (m.shotDue && !m.taken.empty() && (lit * 10 >= all * 3 || m.shotForced)) {
    MovieFill::Taken& t = m.taken.back();
    t.fw = w, t.fh = h;
    t.pixels.assign(pixels, pixels + size_t(w) * size_t(h));
    t.colors.assign(colors, colors + 1024);
    if (m.wide) sdlfe::requestOutputShot(m.write + "/out" + std::to_string(m.taken.size()) + ".bmp");
    m.shotDue = false;
  }
  movieFillPresentNext(pixels, w, h, colors);
}

// MC1-331: docs/widescreen.md
void movieFillWindow() {
  int n = 0;
  SDL_Window** all = SDL_GetWindows(&n);
  if (all != nullptr && n > 0 && movieFill.outW > 0) {
    int w = 0, h = 0;
    SDL_GetWindowSize(all[0], &w, &h);
    if (w != movieFill.outW || h != movieFill.outH || (SDL_GetWindowFlags(all[0]) & SDL_WINDOW_FULLSCREEN) != 0) {
      SDL_SetWindowFullscreen(all[0], false);
      SDL_SetWindowSize(all[0], movieFill.outW, movieFill.outH);
      SDL_SyncWindow(all[0]);
    }
  }
  SDL_free(all);
}

// MC1-331: docs/widescreen.md. aSystem::run (0x00614490) peekMessage; the closing: Mission +0x14 = 3, state 10.
void movieFillLook(int frame) {
  MovieFill& m = movieFill;
  movieFillWindow();
  if (display.present != movieFillPresent) movieFillPresentNext = display.present, display.present = movieFillPresent;
  aSmackerWindow* const w = application != nullptr ? application->smackerWindow : nullptr;
  if (w != nullptr && w->smack != nullptr) {
    const Smack* const s = w->smack;
    if (w != m.shotOf || s != m.smack || int32_t(s->Height) != m.height || int32_t(s->FrameNum) < m.lastFrame) {
      m.shotOf = w, m.smack = s, m.height = int32_t(s->Height);
      m.taking = m.escaped = false;
    }
    m.lastFrame = int32_t(s->FrameNum);
    if (!m.taking && s->FrameNum >= 5) {
      m.taken.push_back({w->frame()->x0, w->frame()->y0, w->width(), w->height()});
      m.taking = m.shotDue = true, m.shotForced = false;
      m.shotAt = frame;
    } else if (m.shotDue) {
      m.shotAt = frame;
      m.shotForced = s->FrameNum >= (m.taken.size() == 1 ? 20u : 60u);
    } else if (m.taking && !m.escaped && frame >= m.shotAt + 3) {
      winput::key(0x1b, 0, false, true);
      winput::key(0x1b, 0, false, false);
      m.escaped = true;
    }
  } else if (m.shotOf != nullptr) {
    shell.escapedSmackerMovie = 0;
    m.shotOf = nullptr, m.smack = nullptr, m.lastFrame = -1;
  } else if (m.taken.size() >= m.wantMovies && frame >= m.shotAt + 6) {
    display.postQuit();
  } else if (m.wantMovies == 3 && m.taken.size() == 2 && !m.closingAsked && frame >= m.shotAt + 30 && events.mission != nullptr) {
    shell.escapedSmackerMovie = 0;
    events.mission->movieId = 3, events.mission->state = 10;
    m.closingAsked = true;
  }
  if (frame > 100000) display.postQuit();
}
bool movieFillPeek(DisplayMessage* msg) {
  const bool got = movieFillPeekNext(msg);
  if (!got) movieFillLook(++movieFillLooks);
  return got;
}
void movieFillFrame(int) {
  if (display.peekMessage != movieFillPeek) {
    movieFillPeekNext = display.peekMessage;
    display.peekMessage = movieFillPeek;
  }
}
}  // namespace

// MC1-331: at 16:9 (an 854x480 frame) the screen's movies (LOGOS1, the opening, the closing) are blown up to fill
// the output at their own shape, centered, black in the rest: in each output shot the movie's window, fitted
// whole, matches the frame's pixels there and the bars are black. At 21:9 the opening fills the height, bars at the
// sides. With resolution off (the original 640x480) the movie is where the original puts it.
TEST(mcg_widescreen_full_screen_movies_fill_the_screen) {
  namespace ws = upgrades::widescreen;
  headless();
  const char* kitTest = SDL_getenv_unsafe("RE_KIT_TEST");
  const std::string savedKitTest = kitTest ? kitTest : "";
  const std::string game = gameWithCdMovies();
  const auto run = [&](const std::string& resolution, size_t movies, const char* name) {
    SDL_setenv_unsafe("RE_KIT_TEST", "1", 1);  // MC1-325: docs/widescreen.md
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "RE_KIT_TEST", "1", true);
    movieFill = MovieFill{};
    ws::Settings size;
    movieFill.write = std::string(MCG_TEST_TMP) + "/" + name;
    movieFill.wide = resolution != "off";
    movieFill.wantMovies = movies;
    if (resolution != "off") ws::parse(resolution, size), movieFill.outW = size.width, movieFill.outH = size.height;
    movieFillLooks = 0;
    fs::remove_all(movieFill.write);
    fs::create_directories(movieFill.write);
    sdlfe::AppOptions o;
    o.gameDir = game;
    o.writeDir = movieFill.write;
    o.pixelFilter = "none";  // the shots are compared with the frame
    o.resolution = resolution;
    o.desktop = resolution == "off" ? "1920x1080" : resolution;
    o.fullColor = "off";
    o.eachFrame = movieFillFrame;
    o.frames = 20000;
    EXPECT(sdlfe::run_app(o) == 0);
    if (display.peekMessage == movieFillPeek) display.peekMessage = movieFillPeekNext;
    if (display.present == movieFillPresent) display.present = movieFillPresentNext;
    EXPECT(movieFill.taken.size() == movies);
  };
  // The output's pixels against the frame's in the movie's window, and the bars.
  const auto check = [](size_t n, int32_t outW, int32_t outH, const MovieFill::Taken& t, const char* what) {
    SDL_Surface* loaded = SDL_LoadBMP((movieFill.write + "/out" + std::to_string(n) + ".bmp").c_str());
    const int32_t fw = t.fw, fh = t.fh;
    EXPECT(loaded != nullptr && fw > 0 && t.pixels.size() == size_t(fw) * size_t(fh) && t.colors.size() == 1024);
    if (loaded == nullptr || fw <= 0 || t.pixels.size() != size_t(fw) * size_t(fh) || t.colors.size() != 1024) {
      if (loaded) SDL_DestroySurface(loaded);
      return;
    }
    SDL_Surface* shot = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_XRGB8888);
    SDL_DestroySurface(loaded);
    EXPECT(shot != nullptr && shot->w == outW && shot->h == outH);
    if (shot == nullptr || shot->w != outW || shot->h != outH) {
      std::printf("  %s: the output shot is %dx%d, not %dx%d\n", what, shot ? shot->w : 0, shot ? shot->h : 0, outW, outH);
      if (shot) SDL_DestroySurface(shot);
      return;
    }
    const auto at = [&](int32_t x, int32_t y) {
      return reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(shot->pixels) + size_t(y) * shot->pitch)[x] & 0xffffffu;
    };
    const auto frame = [&](int32_t x, int32_t y) {
      const uint8_t* c = &t.colors[size_t(t.pixels[size_t(y) * size_t(fw) + size_t(x)]) * 4];
      return uint32_t(c[2]) << 16 | uint32_t(c[1]) << 8 | c[0];
    };
    const auto near = [](uint32_t a, uint32_t b) {
      int d = 0;
      for (int s = 0; s < 24; s += 8) d += std::abs(int(a >> s & 0xff) - int(b >> s & 0xff));
      return d < 60;
    };
    const ws::Fit f = ws::fit(outW, outH, t.w, t.h);
    int32_t same = 0, tried = 0, lit = 0;
    for (int32_t my = 2; my < t.h; my += 6)
      for (int32_t mx = 2; mx < t.w; mx += 6) {
        float ox = 0, oy = 0;
        ws::toOutput(f, t.w, t.h, mx, my, &ox, &oy);
        const uint32_t want = frame(t.x + mx, t.y + my);
        ++tried;
        lit += want != 0;
        same += near(at(int32_t(ox), int32_t(oy)), want);
      }
    int32_t bars = 0, barsBlack = 0, lx = outW, ly = outH, hx = -1, hy = -1;
    for (int32_t y = 0; y < outH; y += 3)
      for (int32_t x = 0; x < outW; x += 3) {
        if (x >= f.x - 1 && x <= f.x + f.w && y >= f.y - 1 && y <= f.y + f.h) continue;
        ++bars;
        barsBlack += at(x, y) == 0;
        if (at(x, y) != 0) lx = std::min(lx, x), ly = std::min(ly, y), hx = std::max(hx, x), hy = std::max(hy, y);
      }
    std::printf("  %s at %dx%d: the movie %dx%d at %d,%d in the %dx%d frame, out at %d,%d %dx%d; %d of %d pixels in place (%d lit), "
                "%d of %d bar pixels black (the rest in %d,%d to %d,%d)\n", what, outW, outH, t.w, t.h, t.x, t.y, fw, fh, f.x, f.y, f.w, f.h, same, tried, lit,
                barsBlack, bars, lx, ly, hx, hy);
    EXPECT(lit * 10 >= tried && same * 10 >= tried * 9 && barsBlack == bars);
    SDL_DestroySurface(shot);
  };
  run("1920x1080", 3, "movie_fill_16x9");
  const std::vector<MovieFill::Taken> wide = movieFill.taken;
  const char* names[] = {"LOGOS1", "the opening", "the closing"};
  for (size_t i = 0; i < wide.size() && i < 3; ++i) check(i + 1, 1920, 1080, wide[i], names[i]);
  if (wide.size() >= 2) {
    const ws::Fit f = ws::fit(1920, 1080, wide[1].w, wide[1].h);
    EXPECT(wide[1].w == 640 && wide[1].h == 348 && wide[1].x == (854 - 640) / 2 && f.x == 0 && f.w == 1920 && f.y > 0 &&
           f.y * 2 + f.h == 1080);
  }
  run("3440x1440", 2, "movie_fill_21x9");
  if (movieFill.taken.size() >= 2) {
    check(2, 3440, 1440, movieFill.taken[1], "the opening");
    const ws::Fit f = ws::fit(3440, 1440, movieFill.taken[1].w, movieFill.taken[1].h);
    EXPECT(f.y == 0 && f.h == 1440 && f.x > 0 && f.x * 2 + f.w == 3440);
  }
  // MC1-358: the opening centered at the window sizes players use: 1280x720 and 16:10 (a 768x480 frame).
  for (const auto& [resolution, w, h] : {std::tuple{"1280x720", 1280, 720}, std::tuple{"1920x1200", 1920, 1200}}) {
    run(resolution, 2, "movie_fill_more");
    if (movieFill.taken.size() >= 2) {
      const MovieFill::Taken& t = movieFill.taken[1];
      check(2, w, h, t, "the opening");
      const ws::Fit f = ws::fit(w, h, t.w, t.h);
      EXPECT(t.x * 2 + t.w == t.fw && f.x * 2 + f.w == w && f.y * 2 + f.h == h);
    }
  }
  run("off", 2, "movie_fill_off");
  if (movieFill.taken.size() >= 2) {
    const MovieFill::Taken& t = movieFill.taken[1];
    std::printf("  off: the opening %dx%d at %d,%d\n", t.w, t.h, t.x, t.y);
    EXPECT(t.x == 0 && t.y == (480 - 348) / 2 && !fs::exists(movieFill.write + "/out2.bmp"));
  }
  movieFill = MovieFill{};
  if (kitTest) {
    SDL_setenv_unsafe("RE_KIT_TEST", savedKitTest.c_str(), 1);
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "RE_KIT_TEST", savedKitTest.c_str(), true);
  } else {
    SDL_unsetenv_unsafe("RE_KIT_TEST");
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "RE_KIT_TEST");
  }
}

#ifndef _WIN32
// MC1-415: the sharp ground plays the same. The first campaign's mission 3 with combat, zoomed out, on the steady
// clocks, one game step for each frame drawn (lockstep: the run loop's steps follow the real counter, and the render
// pass changes the game, so a slower frame alone would change play) and the same seed; the same selection and order,
// then zoomed out. Off, on, off with each frame slowed by 40 ms, and off again (the controls). Every frame from 460: the
// random numbers, the objects' hash and the sounds asked for are the same; a heap that differs with the setting on is
// one a control changes too. The game's own 8-bit
// frame is the same but where the control's differs too; on, the replay ran; off, its hooks are not set and it never ran.
TEST(mcg_sharp_ground_plays_the_same) {
  const std::vector<uint8_t> prefs = windowedPrefs();
  std::ifstream systemIn(install() + "/system.cfg", std::ios::binary);
  std::string system((std::istreambuf_iterator<char>(systemIn)), std::istreambuf_iterator<char>());
  for (const char* block : {"[UseSound]", "[UseMusic]"}) {
    const size_t at = system.find(block);
    EXPECT(at != std::string::npos);
    if (at != std::string::npos) system.replace(at + 1, 3, "Not");
  }
  const fs::path root = fs::path(MCG_TEST_TMP) / "mcg_sharp_play";
  struct Run {
    std::vector<std::vector<std::string>> states;
    std::string world, sharp;
    std::vector<uint8_t> frame;
  };
  const auto play = [&](const std::string& name, const std::string& sharp, int32_t slow) {
    const fs::path write = root / name;
    fs::remove_all(write);
    fs::create_directories(write);
    std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()),
                                                               std::streamsize(prefs.size()));
    std::ofstream(write / "system.cfg", std::ios::binary) << system;
    std::ofstream(write / "s.txt") << "1 steady\n1 lockstep\n2 seed 7\n" << (slow ? "2 slow " + std::to_string(slow) + "\n" : "")
                                   << "400 drag 287 150 607 400\n450 click 527 300\n455 key 109 74\n460 states\n"
                                   << "1400 shot\n2000 world\n2001 quit\n";
    int status = 0;
    const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() +
                                           "' --mission mis0103 --resolution 1920x1080 --sharp-ground " + sharp +
                                           " --script '" + (write / "s.txt").string() + "'",
                                       status);
    EXPECT(status == 0);
    Run run;
    std::istringstream lines(out);
    std::string line;
    while (std::getline(lines, line))
      if (line.rfind("state ", 0) == 0) {
        std::istringstream words(line);
        std::vector<std::string> w;
        for (std::string word; words >> word;) w.push_back(word);
        run.states.push_back(w);
      } else if (line.rfind("world ", 0) == 0 || line.rfind("  mover ", 0) == 0) {
        run.world += line + "\n";
      } else if (line.rfind("sharp ", 0) == 0) {
        run.sharp = line;
      }
    run.frame = readAll((write / "scrn0001.tga").string());
    return run;
  };
  const Run off = play("off", "off", 0);
  const Run on = play("on", "on", 0);
  const Run slow = play("slow", "off", 40);
  const Run again = play("again", "off", 0);
  // state F: turn T rand R objects N hash H sounds S heaps h0 h1 ...: the game in words 0 to 11, the heaps from 13
  const auto same = [](const std::vector<std::string>& a, const std::vector<std::string>& b) {
    return a.size() == b.size() && a.size() > 13 && std::equal(a.begin(), a.begin() + 12, b.begin());
  };
  EXPECT(off.states.size() >= 700 && on.states.size() == off.states.size() && slow.states.size() == off.states.size() &&
         again.states.size() == off.states.size());
  // the heaps the controls change: a slower frame, or only another run (blocks the heaps' history leaves differently)
  std::set<size_t> moved;
  for (const Run* control : {&slow, &again})
    for (size_t f = 0; f < off.states.size() && f < control->states.size(); ++f)
      for (size_t h = 13; h < off.states[f].size() && h < control->states[f].size(); ++h)
        if (off.states[f][h] != control->states[f][h]) moved.insert(h - 13);
  int32_t sameGame = 0, heapsOff = 0;
  std::set<size_t> alone;
  for (size_t f = 0; f < off.states.size() && f < on.states.size() && f < slow.states.size(); ++f) {
    if (same(off.states[f], on.states[f]) && same(off.states[f], slow.states[f]) && f < again.states.size() &&
        same(off.states[f], again.states[f]))
      ++sameGame;
    else if (sameGame == int32_t(f))
      std::printf("  first differs at frame %zu: off rand %s on %s slow %s\n", f + 460, off.states[f][5].c_str(),
                  on.states[f][5].c_str(), slow.states[f][5].c_str());
    for (size_t h = 13; h < off.states[f].size() && h < on.states[f].size(); ++h)
      if (off.states[f][h] != on.states[f][h]) {
        ++heapsOff;
        if (!moved.count(h - 13)) alone.insert(h - 13);
      }
  }
  EXPECT(sameGame == int32_t(off.states.size()));
  EXPECT(alone.empty());
  for (size_t h : alone) std::printf("  heap %zu changed by the setting alone\n", h);
  std::printf("  %d frames compared; %d heap differences, in %zu heaps the control changes too\n", int(off.states.size()),
              heapsOff, moved.size());
  EXPECT(off.world.find("world 2000") != std::string::npos && off.world.find(" status 2 ") != std::string::npos);
  EXPECT(on.world == off.world);
  // the game's own frame: a pixel the setting changes is one a control changes too (a few single pixels follow the
  // wall clock at the start, docs/sharp-terrain.md)
  EXPECT(on.frame.size() == off.frame.size() && slow.frame.size() == off.frame.size() && off.frame.size() > 18 + 768);
  int32_t framePixels = 0, frameAlone = 0;
  for (size_t i = 0; i < on.frame.size() && i < off.frame.size() && i < slow.frame.size(); ++i)
    if (on.frame[i] != off.frame[i]) {
      ++framePixels;
      if (slow.frame[i] == off.frame[i] && again.frame[i] == off.frame[i]) {
        ++frameAlone;
        std::printf("  frame byte %zu changed by the setting alone: off %d on %d\n", i, off.frame[i], on.frame[i]);
      }
    }
  EXPECT(frameAlone == 0);
  std::printf("  the game's frame: %d pixels differ, all in the control too\n", framePixels);
  EXPECT(off.sharp.find(": hooks 0 0 replays 0 ") != std::string::npos);
  EXPECT(on.sharp.find(": hooks 1 1 replays ") != std::string::npos && on.sharp.find(" replays 0 ") == std::string::npos);
  std::printf("  off: %s\n  on: %s\n", off.sharp.c_str(), on.sharp.c_str());
}

// MC1-418: the same script run twice draws the same frames. The first campaign's first mission at 1920x1080, the sound
// off, the steady clocks, lockstep and a seed at step 0 (in place of the wall clock RealWinMain seeds with: the load
// screen's noise stays in pixels the battlefield never draws over, docs/testing.md). The runs start apart (a run takes
// several seconds); each game frame shot is the same byte for byte.
TEST(mcg_the_same_script_draws_the_same_frames) {
  const std::vector<uint8_t> prefs = windowedPrefs();
  std::ifstream systemIn(install() + "/system.cfg", std::ios::binary);
  std::string system((std::istreambuf_iterator<char>(systemIn)), std::istreambuf_iterator<char>());
  for (const char* block : {"[UseSound]", "[UseMusic]"}) {
    const size_t at = system.find(block);
    EXPECT(at != std::string::npos);
    if (at != std::string::npos) system.replace(at + 1, 3, "Not");
  }
  const fs::path root = fs::path(MCG_TEST_TMP) / "mcg_same_frames";
  const auto play = [&](const std::string& name) {
    const fs::path write = root / name;
    fs::remove_all(write);
    fs::create_directories(write);
    std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()),
                                                               std::streamsize(prefs.size()));
    std::ofstream(write / "system.cfg", std::ios::binary) << system;
    std::ofstream(write / "s.txt") << "0 seed 7\n1 steady\n1 lockstep\n2 seed 7\n400 drag 287 150 607 400\n450 click 527 300\n"
                                   << "300 shot\n900 shot\n902 quit\n";
    int status = 0;
    const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() +
                                           "' --mission mis0101 --resolution 1920x1080 --script '" + (write / "s.txt").string() + "'",
                                       status);
    EXPECT(status == 0 && fs::exists(write / "scrn0002.tga"));
    if (!fs::exists(write / "scrn0002.tga")) std::printf("  %s: %s\n", name.c_str(), out.substr(out.size() > 1500 ? out.size() - 1500 : 0).c_str());
    return std::vector<std::vector<uint8_t>>{readAll((write / "scrn0001.tga").string()), readAll((write / "scrn0002.tga").string())};
  };
  const auto first = play("first");
  const auto second = play("second");
  for (size_t s = 0; s < first.size(); ++s) {
    EXPECT(first[s].size() == 18 + 768 + 854 * 480 && first[s].size() == second[s].size());
    int32_t differ = 0;
    for (size_t i = 0; i < first[s].size() && i < second[s].size(); ++i) differ += first[s][i] != second[s][i];
    std::printf("  shot %zu: %d bytes differ\n", s + 1, differ);
    EXPECT(differ == 0);
  }
}

// MC1-415: with the sharp ground on, what the game draws over the battlefield after its list still shows, and the
// mouse picks the same cell. The first campaign's first mission at 1920x1080, zoomed out, a mech's name tag and the
// cursor over it: each of their pixels (the tag's green text, the cursor's white) is in the same place in the picture
// on and off. Then a drag selects and a click sends a mech while zoomed out: it has the order at 380, and every mover's
// place and order are the same on and off at 380 and 900.
TEST(mcg_sharp_ground_keeps_the_overlay_and_the_mouse) {
  const std::vector<uint8_t> prefs = windowedPrefs();
  const fs::path root = fs::path(MCG_TEST_TMP) / "mcg_sharp_over";
  const auto play = [&](const std::string& sharp, bool full = false, const std::string& filter = "none") {
    const fs::path write = root / (sharp + (full ? "-full" : "") + (filter == "none" ? "" : "-" + filter));
    fs::remove_all(write);
    fs::create_directories(write);
    std::ofstream(write / "prefs.cfg", std::ios::binary).write(reinterpret_cast<const char*>(prefs.data()),
                                                               std::streamsize(prefs.size()));
    std::ofstream(write / "s.txt") << "1 steady\n1 lockstep\n2 seed 7\n60 key 109 74\n300 shot\n"
                                   << "320 drag 200 100 700 420\n360 click 650 150\n380 world\n900 world\n901 quit\n";
    int status = 0;
    const std::string out = runProgram("--game '" + install() + "' --write-dir '" + write.string() +
                                           "' --mission mis0101 --resolution 1920x1080 --output-size 1920x1080 "
                                           "--sharp-ground " + sharp + " --pixel-filter " + filter + " --full-color " + (full ? "on" : "off") + " --script '" + (write / "s.txt").string() + "'",
                                       status);
    EXPECT(status == 0);
    std::istringstream lines(out);
    std::string line, world, counts;
    while (std::getline(lines, line))
      if (line.rfind("world ", 0) == 0 || line.rfind("  mover ", 0) == 0) world += line + "\n";
      else if (line.rfind("sharp ", 0) == 0) counts = line;
    return std::tuple{world, counts, (write / "out0001.bmp").string()};
  };
  const auto [offWorld, offCounts, offShot] = play("off");
  const auto [onWorld, onCounts, onShot] = play("on");
  const auto [fullWorld, fullCounts, fullShot] = play("on", true);  // MC1-416's blends in the replay
  const auto [filtWorld, filtCounts, filtShot] = play("on", false, "scale4x");  // MC1-420: sharp ground's picture, not the filter's
  EXPECT(filtWorld == offWorld);
  EXPECT(fullWorld == offWorld);
  EXPECT(onCounts.find(" replays 0 ") == std::string::npos && onCounts.find(": hooks 1 1 ") != std::string::npos);
  EXPECT(offWorld.find("world 900") != std::string::npos && onWorld == offWorld);
  int32_t sent = 0;  // a mover with an order: the click reached the map
  std::istringstream movers(offWorld);
  for (std::string m; std::getline(movers, m);)
    if (m.rfind("  mover ", 0) == 0 && m.find(" order 0 ") == std::string::npos && m.find(" order -1 ") == std::string::npos) ++sent;
  EXPECT(sent > 0);
  if (onWorld != offWorld) std::printf("off:\n%s\non:\n%s", offWorld.c_str(), onWorld.c_str());
  SDL_Surface* today = SDL_LoadBMP(offShot.c_str());
  SDL_Surface* sharp = SDL_LoadBMP(onShot.c_str());
  EXPECT(today != nullptr && sharp != nullptr);
  if (today == nullptr || sharp == nullptr) return;
  EXPECT(today->w == 1920 && today->h == 1080 && sharp->w == 1920 && sharp->h == 1080);
  SDL_Surface* full = SDL_LoadBMP(fullShot.c_str());
  EXPECT(full != nullptr && full->w == 1920 && full->h == 1080);
  {  // MC1-420: with sharp ground on, the scale4x setting changes nothing in the shown picture
    SDL_Surface* filt = SDL_LoadBMP(filtShot.c_str());
    EXPECT(filt != nullptr && filt->w == sharp->w && filt->h == sharp->h);
    if (filt != nullptr && filt->pitch == sharp->pitch && filt->h == sharp->h)
      EXPECT(std::memcmp(filt->pixels, sharp->pixels, size_t(sharp->pitch) * size_t(sharp->h)) == 0);
    if (filt != nullptr) SDL_DestroySurface(filt);
  }
  // the sharp picture is the 2x battlefield shown at 1.125 with smoothing, today's frame at 2.25: an edge moves by
  // up to a pixel, so each tag or cursor pixel is looked for within one pixel
  const auto rgb = [](SDL_Surface* s, int32_t x, int32_t y) {
    uint8_t r = 0, g = 0, b = 0;
    if (x >= 0 && y >= 0 && x < s->w && y < s->h) SDL_ReadSurfacePixel(s, x, y, &r, &g, &b, nullptr);
    return std::array<int32_t, 3>{r, g, b};
  };
  const auto isText = [](const std::array<int32_t, 3>& c) { return c[1] > 200 && c[0] < 90 && c[2] < 90; };
  const auto isCursor = [](const std::array<int32_t, 3>& c) { return c[0] > 230 && c[1] > 230 && c[2] > 230; };
  const auto check = [&](SDL_Surface* sharp, const char* name) {
  int32_t text = 0, textSame = 0, cursor = 0, cursorSame = 0, changed = 0;
  for (int32_t y = 0; y < today->h; ++y)
    for (int32_t x = 0; x < today->w; ++x) {
      const auto c = rgb(today, x, y);
      if (c != rgb(sharp, x, y)) ++changed;
      for (int32_t kind = 0; kind < 2; ++kind) {
        if (!(kind == 0 ? isText(c) : isCursor(c))) continue;
        bool near = false;
        for (int32_t dy = -1; dy <= 1 && !near; ++dy)
          for (int32_t dx = -1; dx <= 1 && !near; ++dx) near = kind == 0 ? isText(rgb(sharp, x + dx, y + dy)) : isCursor(rgb(sharp, x + dx, y + dy));
        (kind == 0 ? text : cursor)++;
        (kind == 0 ? textSame : cursorSame) += near;
      }
    }
  std::printf("  %s: tag %d of %d pixels, cursor %d of %d in place; %d pixels changed\n", name, textSame, text, cursorSame,
              cursor, changed);
  EXPECT(text > 100 && textSame * 100 >= text * 98);
  EXPECT(cursor > 50 && cursorSame * 100 >= cursor * 98);
  EXPECT(changed > 1920 * 1080 / 4);  // the battlefield is drawn anew
  };
  check(sharp, "sharp");
  if (full != nullptr) {
    check(full, "sharp and full color");
    int32_t exact = 0;  // the replay's blends take their exact colors
    for (int32_t y = 0; y < full->h; ++y)
      for (int32_t x = 0; x < full->w; ++x) exact += rgb(full, x, y) != rgb(sharp, x, y);
    std::printf("  full color changed %d pixels of the sharp picture\n", exact);
    EXPECT(exact > 1000);
    SDL_DestroySurface(full);
  }
  SDL_DestroySurface(today);
  SDL_DestroySurface(sharp);
}
#endif

// MC1-426: a mission's turrets, as the object blocks make them (TurretType::createInstance 0x0069d960), can pass
// isWeaponReady (0x0069e680): +0xf0, which createInstance never writes, holds what objectCache's block held, the heap's
// fill (0xff) in a fresh mission's heap (docs/turrets.md). 0 there, no turret ever fires.
namespace {
std::vector<int32_t> turretWords;
void turretMade(GameObject* turret) {
  turretWords.push_back(static_cast<Turret*>(turret)->fieldF0);
  turretRosterAdd(turret);
}
}  // namespace

TEST(mcg_mission_turrets_can_fire) {
  headless();
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_mission_turrets";
  fs::remove_all(write);
  fs::create_directories(write);
  turretWords.clear();
  objectBlockHooks.addToTurretRoster = turretMade;
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = write.string();
  o.mission = "mis0101";
  o.frames = 5;
  EXPECT(sdlfe::run_app(o) == 0);
  objectBlockHooks.addToTurretRoster = turretRosterAdd;
  int32_t ready = 0;
  for (const int32_t w : turretWords) ready += w == -1;
  std::printf("  %zu turrets made, %d with +0xf0 the heap's fill\n", turretWords.size(), ready);
  EXPECT(!turretWords.empty() && ready == int32_t(turretWords.size()));
}

// MC1-425: a campaign started from the main menu at 1920x1080, to its first mission. From the click until the briefing
// first draws (the campaign's load, then the palette fade, 0x00614f90) the frame still holds the 640 menu at its left:
// shown as the menu, centered with its painted sides. The briefing, once drawn, wide; the mission's load (scninit's
// noise and bar across the whole frame) and the mission, whole. No frame is shown as another (docs/widescreen.md).
namespace {
struct FadeFrame {
  int32_t left, right;
  bool panel, menu, whole;
};
std::vector<FadeFrame> fadeFrames;
void (*fadePresentNext)(const uint8_t*, int32_t, int32_t, const uint8_t*) = nullptr;
void fadePresent(const uint8_t* pixels, int32_t w, int32_t h, const uint8_t* colors) {
  int32_t left = w, right = -1;
  for (int32_t y = 0; y < h; y += 4)
    for (int32_t x = 0; x < w; ++x) {
      const uint8_t* c = &colors[size_t(pixels[size_t(y) * size_t(w) + size_t(x)]) * 4];
      if ((c[0] | c[1] | c[2]) != 0) left = std::min(left, x), right = std::max(right, x);
    }
  fadeFrames.push_back({left, right, upgrades::widescreen::panelScreenUp(), upgrades::widescreen::menuScreenUp(),
                        upgrades::widescreen::wholeFrameShown()});
  fadePresentNext(pixels, w, h, colors);
}
void fadeHook(int) {
  if (display.present != fadePresent) fadePresentNext = display.present, display.present = fadePresent;
}
}  // namespace

TEST(mcg_widescreen_campaign_fade_keeps_the_sides) {
  headless();
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_widescreen_campaign_fade";
  fs::remove_all(write);
  fs::create_directories(write);
  { std::ofstream(write / "fade.txt") << "700 click 480 160\n1200 drag 90 375 260 60\n1400 click 799 337\n"; }
  fadeFrames.clear();
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = write.string();
  o.script = (write / "fade.txt").string();
  o.resolution = "1920x1080";
  o.desktop = "1920x1080";
  o.fullColor = "off";
  o.frames = 2000;
  o.eachFrame = fadeHook;
  EXPECT(sdlfe::run_app(o) == 0);
  if (display.present == fadePresent) display.present = fadePresentNext;
  int32_t menu = 0, fading = 0, panel = 0, whole = 0, wrong = 0;
  for (const FadeFrame& f : fadeFrames) {
    if (f.right < 0) continue;  // black
    if (f.right < 640) {        // the menu, as drawn or fading
      ++menu;
      fading += f.left > 0;
      wrong += f.whole || f.panel || !f.menu;
    } else {  // the briefing, the mission's load, the mission
      panel += f.panel && !f.whole;
      whole += f.whole;
      wrong += !f.panel && !f.whole;
    }
  }
  std::printf("  %zu frames: %d of the menu (%d fading), %d the wide briefing, %d whole, %d shown as another\n", fadeFrames.size(),
              menu, fading, panel, whole, wrong);
  EXPECT(menu > 0 && fading > 0 && panel > 0 && whole > 0 && wrong == 0);
}

// Elemental +0xe4 (0x0065b4b0, calcCV 0x0065c9c0): the heap's fill; combat values 0 (docs/elementals.md).
TEST(mcg_mission_elementals_combat_value) {
  headless();
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_mission_elementals";
  fs::remove_all(write);
  fs::create_directories(write);
  int32_t seen = 0, filled = 0, jumpers = 0, nanValued = 0;
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = write.string();
  o.mission = "mis0202";
  o.frames = 5;
  o.eachFrame = [&](int frame) {
    if (frame != 4) return;
    int32_t count = 0;
    MechWarrior** warriors = scenarioWarriors(&count);
    for (int32_t i = 0; warriors != nullptr && i < count; i++) {
      Mover* v = warriors[i] != nullptr ? warriors[i]->getVehicle() : nullptr;
      if (v == nullptr || v->objectClass != 4) continue;
      auto* e = static_cast<Elemental*>(v);
      uint32_t tail;
      std::memcpy(&tail, e->name + 0x1c, 4);
      seen++;
      filled += tail == 0xffffffffu;
      if (e->typeCanJump == 0) continue;
      jumpers++;
      nanValued += e->maxCV == 0 && e->curCV == 0;
    }
  };
  EXPECT(sdlfe::run_app(o) == 0);
  std::printf("  %d elementals, %d with +0xe4 the heap's fill; %d jumpers, %d with combat values 0\n", seen,
              filled, jumpers, nanValued);
  EXPECT(seen > 0 && filled == seen && jumpers > 0 && nanValued == jumpers);
}

// VideoWindow +0x4b0..+0x4bc (0x740140, 0x741a79): the heap's fill until the first draw with a star.
TEST(mcg_mission_video_window_fill) {
  headless();
  const fs::path write = fs::path(MCG_TEST_TMP) / "mcg_mission_video_window";
  fs::remove_all(write);
  fs::create_directories(write);
  int32_t checked = -1;
  uint32_t words[4] = {};
  sdlfe::AppOptions o;
  o.gameDir = install();
  o.writeDir = write.string();
  o.mission = "mis0101";
  o.frames = 2;
  o.eachFrame = [&](int) {
    TacticalMap* map = Terrain::terrainTacticalMap;
    if (checked >= 0 || map == nullptr || map->videoWindow == nullptr || map->videoWindow->star != nullptr) return;
    std::memcpy(words, &map->videoWindow->pilotX, 16);
    checked = 0;
    for (uint32_t w : words) checked += w == 0xffffffffu;
  };
  EXPECT(sdlfe::run_app(o) == 0);
  std::printf("  %d of 4 words the heap's fill (%08x %08x %08x %08x)\n", checked, words[0], words[1], words[2], words[3]);
  EXPECT(checked == 4);
}
