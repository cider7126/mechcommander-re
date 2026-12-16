// MC1-322: docs/setup-menu.md
#include "frontend/sdl/kit_menu.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "Lib/win32file.h"
#include "build_info.h"
#include "fixes/fixes.h"
#include "frontend/sdl/launcher.h"
#include "frontend/sdl/setup.h"
#include "gui/asystem.h"
#include "gui/display.h"
#include "gui/events.h"
#include "Sound/soundsys.h"
#include "logistics/loggen.h"
#include "rekit/program_record.h"
#include "rekit/sdl/game_menu.h"
#include "upgrades/cursor/cursor.h"
#include "upgrades/filter/filter.h"
#include "upgrades/fullcolor/fullcolor.h"
#include "upgrades/widescreen/widescreen.h"

namespace sdlfe::kitmenu {

namespace {
namespace fs = std::filesystem;
namespace ws = upgrades::widescreen;

Context context;
bool prepared = false;
std::unique_ptr<rekit::sdl::GameMenu> menu;
void (*deliverTo)(const SDL_Event&) = nullptr;

std::vector<unsigned char> pixels;
int pictureW = 0, pictureH = 0;
uint64_t pictureSerial = 0, uploadedSerial = 0;
bool drawn = false;
SDL_Texture* overlay = nullptr;

int shapeChoice = 0;
int pendingWindow = -1;

std::string env(const char* name) {
  const char* v = SDL_getenv(name);
  return v ? v : "";
}

std::string inWriteDir(const char* name) {
  return context.writeDir.empty() ? std::string() : (fs::path(context.writeDir) / name).string();
}

std::string programFolder() {
  if (const std::string appdir = env("APPDIR"), appimage = env("APPIMAGE");
      !appimage.empty() && !appdir.empty() && rekit::self_path() == appimage)
    return appdir;
  const char* base = SDL_GetBasePath();
  return base ? base : "";
}

std::string shapeWords(int c) {
  if (c == (ws::enabled() ? 0 : 1)) return "Saved.";
  return "Saved. It takes effect when MechCommander Gold starts next.";
}

std::string chooseShape(int c) {
  const ws::Settings s = c == 0 ? ws::Settings{} : ws::Settings{0, 0, true};
  const std::string cfg = inWriteDir("mcg.cfg");
  if (cfg.empty() || !ws::save(cfg, s)) return "Could not save it in mcg.cfg.";
  shapeChoice = c;
  return shapeWords(c);
}

bool windowSwitchable() {
  return application && shell.gOutputReady != 0 && !application->smackerMovie && !application->smackerWindow &&
         shell.allowMagicWindowSwitching != 0;
}

// prefs.cfg's DirectDraw (the original's window mode, WritePrefs 0x007026f0) set in the write folder's copy.
bool saveWindowMode(bool fullScreen) {
  const std::string out = inWriteDir("prefs.cfg");
  if (out.empty()) return false;
  std::string from = out;
  std::error_code ec;
  if (!fs::exists(from, ec)) from = win32::diskPath("prefs.cfg");
  std::ifstream in(from, std::ios::binary);
  if (!in) {
    if (!application || !soundSystem) return false;
    WritePrefs();
    return fs::exists(out, ec);
  }
  std::stringstream all;
  all << in.rdbuf();
  in.close();
  std::string text = all.str();
  const std::string line = std::string("b DirectDraw=") + (fullScreen ? "TRUE" : "FALSE");
  const size_t at = text.find("b DirectDraw=");
  if (at != std::string::npos) {
    size_t end = text.find_first_of("\r\n", at);
    if (end == std::string::npos) end = text.size();
    text.replace(at, end - at, line);
  } else {
    const size_t block = text.find("[MechCommander]");
    if (block == std::string::npos) return false;
    size_t after = text.find('\n', block);
    after = after == std::string::npos ? text.size() : after + 1;
    text.insert(after, line + "\r\n");
  }
  std::ofstream o(out, std::ios::binary | std::ios::trunc);
  o << text;
  return bool(o);
}

std::string chooseWindow(int c) {
  const int now = shell.gFullScreen != 0 ? 1 : 0;
  pendingWindow = c == now ? -1 : c;
  if (!saveWindowMode(c == 1)) return "Could not save it in prefs.cfg.";
  if (pendingWindow < 0) return "Saved.";
  return c == 1 ? "Saved. The game goes full screen when you return to it." : "Saved. The game goes into a window when you return to it.";
}

rekit::sdl::MenuHooks hooks(SDL_Window* window) {
  rekit::sdl::MenuHooks h;
  h.window = window;
  h.draw = [](const rekit::sdl::MenuImage& image) {
    drawn = true;
    if (image.serial == pictureSerial && pictureW == image.w && pictureH == image.h && !pixels.empty()) return;
    pictureW = image.w, pictureH = image.h, pictureSerial = image.serial;
    pixels.resize(size_t(image.w) * size_t(image.h) * 4);
    const auto* from = static_cast<const unsigned char*>(image.pixels);
    for (int row = 0; row < image.h; ++row)
      std::memcpy(&pixels[size_t(row) * size_t(image.w) * 4], from + size_t(row) * size_t(image.pitch), size_t(image.w) * 4);
  };
  h.deliver = [](const SDL_Event& e) {
    if (deliverTo) deliverTo(e);
  };
  h.runs_on = [] { return events.MPlayer != nullptr; };
  h.title = "MechCommander Gold";
  h.version = launcher::program_version(mcg::version());
  h.user_folder = context.writeDir;
  h.files_in_use = context.gameDir;
  h.report_url = "https://github.com/telltaleatheist/mechcommander-re/issues";
  std::string file;
  h.install = launcher::installKind(mcg::version(), rekit::self_path(), &file);
  h.update = launcher::updateSource(mcg::version(), h.install, file, context.writeDir);
  h.quit = [] { ::display.postQuit(); };
  h.program_dir = programFolder();
  h.leave_out = {{"unins000.exe", ""}, {"unins000.dat", ""}};
  h.check_game_files = [dir = context.gameDir] {
    std::vector<std::string> problems;
    if (setup::check(dir).state != rekit::Status::kReady)
      problems.push_back("The game folder holds no copy of MechCommander Gold this program can play.");
    return problems;
  };
  h.settings = {inWriteDir("mcg.cfg")};
  h.reset_settings = [] {
    std::error_code ec;
    const std::string cfg = inWriteDir("mcg.cfg");
    if (!cfg.empty()) fs::remove(cfg, ec);
    if (ec) return false;
    mcfix::options() = mcfix::Options{};
    upgrades::cursor::hardware() = upgrades::cursor::defaultFor(SDL_GetCurrentVideoDriver());
    upgrades::filter::kind() = upgrades::filter::Kind::none;  // UPGRADE (pixel filter): docs/pixel-filter.md
    upgrades::fullcolor::on = false;  // UPGRADE (full color): docs/full-color.md
    shapeChoice = 0;
    return true;
  };
  h.restart_for_setup = [] {
    if (!rekit::sdl::relaunch_for_setup({"--setup"})) std::fprintf(stderr, "setup menu: the setup could not be started again\n");
    ::display.postQuit();
  };
  rekit::sdl::DisplaySetting shape;
  shape.label = "Screen shape";
  shape.choices = {"Fit my screen", "Original 4:3"};
  shape.current = [] { return shapeChoice; };
  shape.choose = chooseShape;
  rekit::sdl::DisplaySetting mode;
  mode.label = "Window";
  mode.choices = {"Window", "Fullscreen"};
  mode.current = [] { return pendingWindow >= 0 ? pendingWindow : shell.gFullScreen != 0 ? 1 : 0; };
  mode.choose = chooseWindow;
  h.display = {shape, mode};
  h.splash_line = "For the screen shape, window or fullscreen, updates and your game files.";
  h.log = [](const std::string& line) { std::fprintf(stderr, "setup menu: %s\n", line.c_str()); };
  return h;
}
}  // namespace

void prepare(const Context& c) { context = c, prepared = true; }
void clear() { context = Context{}, prepared = false; }

void start(SDL_Window* window) {
  if (menu || !prepared || window == nullptr) return;
  shapeChoice = ws::enabled() ? 0 : 1;
  pendingWindow = -1;
  try {
    menu = std::make_unique<rekit::sdl::GameMenu>(hooks(window), setup::theme());
  } catch (const std::exception& e) {
    std::fprintf(stderr, "setup menu: none (%s)\n", e.what());
    menu.reset();
  }
}

void stop() {
  menu.reset();
  if (overlay) SDL_DestroyTexture(overlay);
  overlay = nullptr;
  pixels.clear();
  drawn = false;
  deliverTo = nullptr;
}

void event(const SDL_Event& e, void (*game)(const SDL_Event&)) {
  if (!menu) return game(e);
  deliverTo = game;
  menu->event(e);
  if (e.type == SDL_EVENT_QUIT && menu->is_open()) menu->hide();
}

bool isOpen() { return menu && menu->is_open(); }

bool holds() { return menu && menu->holds_game() && events.MPlayer == nullptr; }

void drawOver(SDL_Renderer* renderer) {
  if (!menu || renderer == nullptr) return;
  drawn = false;
  menu->frame();
  if (!drawn || pixels.empty()) return;
  if (overlay) {
    float w = 0, h = 0;
    SDL_GetTextureSize(overlay, &w, &h);
    if (int(w) != pictureW || int(h) != pictureH || SDL_GetRendererFromTexture(overlay) != renderer) {
      SDL_DestroyTexture(overlay);
      overlay = nullptr;
    }
  }
  if (!overlay) {
    overlay = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, pictureW, pictureH);
    if (!overlay) return;
    SDL_SetTextureBlendMode(overlay, SDL_BLENDMODE_BLEND);
    uploadedSerial = pictureSerial - 1;
  }
  if (uploadedSerial != pictureSerial) {
    SDL_UpdateTexture(overlay, nullptr, pixels.data(), pictureW * 4);
    uploadedSerial = pictureSerial;
  }
  int lw = 0, lh = 0;
  SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
  SDL_GetRenderLogicalPresentation(renderer, &lw, &lh, &mode);
  SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
  SDL_RenderTexture(renderer, overlay, nullptr, nullptr);
  SDL_SetRenderLogicalPresentation(renderer, lw, lh, mode);
}

void applyPending() {
  if (pendingWindow < 0 || isOpen() || !windowSwitchable()) return;
  const int want = pendingWindow;
  pendingWindow = -1;
  if (want == 1 && shell.gFullScreen == 0) InitFullScreen();
  if (want == 0 && shell.gFullScreen != 0) InitWindowMode();
}

std::function<void()>& whileHeld() {
  static std::function<void()> f;
  return f;
}

}  // namespace sdlfe::kitmenu
