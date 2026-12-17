// FIX (A): docs/fixes.md (startupDirectDraw).
#include "frontend/sdl/display_sdl.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <atomic>
#include <cstring>
#include <string>
#include <vector>

#include <mutex>

#if defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>
#endif

#include "GameOS/soundrenderer.h"
#include "Smacker/smacker.h"
#include "gui/asystem.h"
#include "logistics/logistics.h"
#include "mission/scenario.h"
#include "gui/display.h"
#include "frontend/sdl/audio_sdl.h"
#include "frontend/sdl/kit_menu.h"
#include "gui/winput.h"
#include "gui/mouse.h"
#include "upgrades/cursor/cursor.h"
#include "upgrades/filter/filter.h"
#include "upgrades/screen/screen.h"
#include "upgrades/fullcolor/fullcolor.h"
#include "upgrades/sharp/sharp.h"
#include "upgrades/widescreen/widescreen.h"
#include "frontend/sdl/window_icon.h"

namespace sdlfe {

namespace {
SDL_Window* window = nullptr;
SDL_Renderer* renderer = nullptr;
SDL_Texture* texture = nullptr;
int32_t texWidth = 0, texHeight = 0;
std::vector<uint32_t> argb;
bool videoStarted = false;
// UPGRADE (widescreen): docs/widescreen.md
namespace ws = upgrades::widescreen;
bool wide = false;
SDL_Texture* upscaled = nullptr;
int32_t upscaledFactor = 0, upscaledW = 0, upscaledH = 0;
std::string outputShot;
// UPGRADE (pixel filter): docs/pixel-filter.md (debug: the picture drawn on a surface of this size, for the comparison shots)
int32_t surfaceW = 0, surfaceH = 0;
SDL_Surface* surfaceOut = nullptr;
// UPGRADE (pixel filter): docs/pixel-filter.md
SDL_Texture* filtered = nullptr;
int32_t filteredFactor = 0;
std::vector<uint32_t> filteredPixels;
bool filterShown = false;

// FIX (A): docs/fixes.md (display: the pointer and the present queue).
bool gameHidesPointer = false, keyFocus = false, mouseIn = false, pointerHidden = false;
// UPGRADE (hardware cursor): docs/hardware-cursor.md
SDL_Cursor* hwCursor = nullptr;
bool hwShown = false;
int32_t hwShape = -1, hwFrame = -1;
float hwScale = 0.0f;
uint8_t hwColors[256 * 4] = {};
// MC1-322: docs/setup-menu.md
std::atomic<uint64_t> heldCounter{0}, heldNs{0}, frozenCounter{0}, frozenNs{0};
std::atomic<bool> frozen{false};
uint64_t nowNs() { return frozen ? frozenNs.load() : SDL_GetTicksNS() - heldNs; }
uint32_t heldMs() { return uint32_t(nowNs() / 1000000u); }
uint32_t heldNsLow() { return uint32_t(nowNs()); }
uint32_t nsFrequency() { return 1000000000u; }
uint32_t (*savedSoundTime)() = nullptr;
uint32_t (*savedLogCounter)() = nullptr;
uint32_t (*savedLogFrequency)() = nullptr;
bool scenarioClockOurs = false, smackerClockOurs = false;

void holdGameClocks() {
  savedSoundTime = soundTime, soundTime = heldMs;
  savedLogCounter = logScreenHooks.counter, logScreenHooks.counter = heldNsLow;
  savedLogFrequency = logScreenHooks.frequency, logScreenHooks.frequency = nsFrequency;
  scenarioClockOurs = scenarioHooks.timeGetTime == nullptr;
  if (scenarioClockOurs) scenarioHooks.timeGetTime = heldMs;
  smackerClockOurs = smk::clock == nullptr;
  if (smackerClockOurs) smk::clock = heldMs;
}

void releaseGameClocks() {
  if (soundTime == heldMs) soundTime = savedSoundTime;
  if (logScreenHooks.counter == heldNsLow) logScreenHooks.counter = savedLogCounter;
  if (logScreenHooks.frequency == nsFrequency) logScreenHooks.frequency = savedLogFrequency;
  if (scenarioClockOurs && scenarioHooks.timeGetTime == heldMs) scenarioHooks.timeGetTime = nullptr;
  if (smackerClockOurs && smk::clock == heldMs) smk::clock = nullptr;
  scenarioClockOurs = smackerClockOurs = false;
}
bool menuShown = false;

void systemPointer(bool hide) {
#if defined(__APPLE__)
  reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(reinterpret_cast<id>(objc_getClass("NSCursor")),
                                                    sel_registerName(hide ? "hide" : "unhide"));
#else
  (void)hide;
#endif
}

// UPGRADE (screen): docs/screen.md. In full screen the pointer stays on the game's screen while the game has focus.
bool pointerHeld = false;

void holdPointer(bool hold) {
  if (!window) return;
  SDL_Rect r{0, 0, 0, 0};
  SDL_GetWindowSize(window, &r.w, &r.h);
  const bool full = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
  pointerHeld = hold && full && keyFocus && r.w > 0 && r.h > 0;
  SDL_SetWindowMouseRect(window, pointerHeld ? &r : nullptr);
}

void applyPointer() {
  holdPointer(!kitmenu::isOpen());
  if (kitmenu::isOpen()) {  // MC1-322: docs/setup-menu.md
    SDL_ShowCursor();
    if (pointerHidden) systemPointer(false);
    pointerHidden = false;
    return;
  }
  if (gameHidesPointer && !hwShown) {
    SDL_HideCursor();
    SDL_SetCursor(nullptr);
  } else {
    SDL_ShowCursor();
  }
  const bool hide = gameHidesPointer && !hwShown && keyFocus && mouseIn;
  if (hide != pointerHidden) systemPointer(hide);
  pointerHidden = hide;
}

// UPGRADE (hardware cursor): docs/hardware-cursor.md
float gamePixelScale();

void dropHardwareCursor() {
  if (hwCursor) {
    SDL_SetCursor(SDL_GetDefaultCursor());
    SDL_DestroyCursor(hwCursor);
  }
  hwCursor = nullptr;
  hwShape = hwFrame = -1;
  hwScale = 0.0f;
}

SDL_Surface* cursorSurface(const upgrades::cursor::Image& i) {
  SDL_Surface* from = SDL_CreateSurfaceFrom(i.w, i.h, SDL_PIXELFORMAT_ARGB8888, const_cast<uint32_t*>(i.argb.data()), i.w * 4);
  SDL_Surface* copy = from ? SDL_DuplicateSurface(from) : nullptr;
  SDL_DestroySurface(from);
  return copy;
}

void syncHardwareCursor(const uint8_t* colors) {
  namespace hc = upgrades::cursor;
  const int32_t shape = hc::hardware() && application && !application->smackerMovie && !application->smackerWindow
                            ? application->cursor : -1;
  const bool want = shape >= 0 && shape <= 0x7f && mouse.cursorShapes[shape] != nullptr && colors != nullptr &&
                    !kitmenu::isOpen();
  if (!want) {
    if (hwShown) {
      hwShown = false;
      dropHardwareCursor();
      applyPointer();
    }
    return;
  }
  const int32_t frame = shape == 0x12 ? int32_t(mouse.AG_mouseFrame) : 0;
  const float px = gamePixelScale();
  if (!hwCursor || shape != hwShape || frame != hwFrame || px != hwScale || std::memcmp(colors, hwColors, sizeof hwColors) != 0) {
    hc::Image img;
    if (!hc::image(mouse.cursorShapes[shape], frame, colors, &img)) return;
    const float density = window ? SDL_GetWindowPixelDensity(window) : 1.0f;
    const hc::Image base = hc::scaled(img, px / (density > 0.0f ? density : 1.0f)), sharp = hc::scaled(img, px);
    SDL_Surface* surface = cursorSurface(base);
    if (!surface) return;
    if (sharp.w != base.w)
      if (SDL_Surface* alt = cursorSurface(sharp)) {
        SDL_AddSurfaceAlternateImage(surface, alt);
        SDL_DestroySurface(alt);
      }
    SDL_Cursor* made = SDL_CreateColorCursor(surface, base.hotX, base.hotY);
    SDL_DestroySurface(surface);
    if (!made) return;
    SDL_SetCursor(made);
    if (hwCursor) SDL_DestroyCursor(hwCursor);
    hwCursor = made;
    hwShape = shape, hwFrame = frame, hwScale = px;
    std::memcpy(hwColors, colors, sizeof hwColors);
  }
  if (!hwShown) {
    hwShown = true;
    applyPointer();
  }
}

void fewerDrawables() {
#if defined(__APPLE__)
  if (void* layer = SDL_GetRenderMetalLayer(renderer))
    reinterpret_cast<void (*)(void*, SEL, unsigned long)>(objc_msgSend)(layer, sel_registerName("setMaximumDrawableCount:"), 2);
#endif
}

// UPGRADE (widescreen): docs/widescreen-screens.md (MC1-337). Off the mission view the 640 screen (the top left of the
// frame) sits in the middle of up to 854 shown columns; the columns either side are black. MC1-331: docs/widescreen.md.
struct View {
  int32_t x = 0, y = 0, w = 0, h = 0;
  int32_t columns = 0;
};
View view() {
  ws::Shown movie;
  if (ws::movieShown(&movie)) {
    movie.x = std::clamp(movie.x, 0, texWidth), movie.y = std::clamp(movie.y, 0, texHeight);
    movie.w = std::min(movie.w, texWidth - movie.x), movie.h = std::min(movie.h, texHeight - movie.y);
    if (movie.w > 0 && movie.h > 0) return {movie.x, movie.y, movie.w, movie.h, movie.w};
  }
  if (ws::wholeFrameShown()) return {0, 0, texWidth, texHeight, texWidth};
  const int32_t w = std::min(texWidth, ws::panelScreenUp() ? 640 + ws::panelExtra() : 640);  // MC1-345: a widened screen
  return {0, 0, w, std::min(texHeight, 480), std::min(texWidth, ws::kScreenColumns)};
}
int32_t shownW() { return view().columns; }
int32_t shownOffset() {
  const View v = view();
  return (v.columns - v.w) / 2;
}
int32_t shownH() { return view().h; }

ws::Fit wideFit() {
  int w = 0, h = 0;
  if (renderer) SDL_GetCurrentRenderOutputSize(renderer, &w, &h);
  return ws::fit(w, h, shownW(), shownH());
}

// UPGRADE (widescreen): docs/widescreen-screens.md (MC1-339): the menu painting beside the 640 screen.
SDL_Texture* sideTexture = nullptr;
uint32_t sideGeneration = 0;

void drawMenuSides(const ws::Fit& f, double perColumn) {
  const int32_t margin = std::min(shownOffset(), ws::kMenuSide);
  if (margin <= 0 || view().w != 640 || !ws::menuScreenUp() || texWidth < 640) return;
  if (ws::menuPainting().size() != size_t(ws::kMenuSide) * 480) return;
  const uint32_t generation = ws::menuPaintingGeneration();
  if (!sideTexture) {
    sideTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, ws::kMenuSide, 480);
    if (!sideTexture) return;
    SDL_SetTextureScaleMode(sideTexture, SDL_SCALEMODE_NEAREST);
    sideGeneration = 0;
  }
  if (generation != sideGeneration) {
    SDL_UpdateTexture(sideTexture, nullptr, ws::menuPainting().data(), ws::kMenuSide * 4);
    sideGeneration = generation;
  }
  const SDL_FRect from{float(ws::kMenuSide - margin), 0.0f, float(margin), 480.0f};
  const float width = SDL_floorf(float(margin * perColumn) + 0.5f);
  const SDL_FRect left{float(f.x), float(f.y), width, float(f.h)};
  const SDL_FRect right{SDL_floorf(float(f.x + (shownOffset() + 640) * perColumn) + 0.5f), float(f.y), width, float(f.h)};
  SDL_RenderTexture(renderer, sideTexture, &from, &left);
  SDL_RenderTextureRotated(renderer, sideTexture, &from, &right, 0.0, nullptr, SDL_FLIP_HORIZONTAL);
}

void presentWide() {
  const ws::Fit f = wideFit();
  const View at = view();
  const int32_t sw = at.w, sh = at.h;
  const float k = filterShown ? float(filteredFactor) : 1.0f;  // UPGRADE (pixel filter): docs/pixel-filter.md
  const SDL_FRect from{float(at.x) * k, float(at.y) * k, float(sw) * k, float(sh) * k};
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
  SDL_RenderClear(renderer);
  const double perColumn = shownW() > 0 ? double(f.w) / double(shownW()) : 1.0;
  const SDL_FRect to{SDL_floorf(float(f.x + shownOffset() * perColumn) + 0.5f), float(f.y), SDL_floorf(float(sw * perColumn) + 0.5f), float(f.h)};
  if (filterShown) {  // UPGRADE (pixel filter): docs/pixel-filter.md
    SDL_RenderTexture(renderer, filtered, &from, &to);
  } else if (f.integer || f.upscale <= 1) {
    SDL_RenderTexture(renderer, texture, &from, &to);
  } else {
    if (upscaledFactor != f.upscale || upscaledW != sw || upscaledH != sh) {
      if (upscaled) SDL_DestroyTexture(upscaled);
      upscaled = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, sw * f.upscale,
                                   sh * f.upscale);
      upscaledFactor = upscaled ? f.upscale : 0;
      upscaledW = sw, upscaledH = sh;
      if (upscaled) SDL_SetTextureScaleMode(upscaled, SDL_SCALEMODE_LINEAR);
    }
    if (upscaled) {
      SDL_SetRenderTarget(renderer, upscaled);
      SDL_RenderTexture(renderer, texture, &from, nullptr);
      SDL_SetRenderTarget(renderer, nullptr);
      SDL_RenderTexture(renderer, upscaled, nullptr, &to);
    } else {
      SDL_RenderTexture(renderer, texture, &from, &to);
    }
  }
  drawMenuSides(f, perColumn);
}

// UPGRADE (screen): docs/screen.md
void placeOnSavedDisplay() {
  int n = 0;
  SDL_DisplayID* ids = SDL_GetDisplays(&n);
  if (!ids) return;
  std::vector<upgrades::screen::Display> all;
  for (int i = 0; i < n; ++i) {
    SDL_Rect r{};
    SDL_GetDisplayBounds(ids[i], &r);
    const char* name = SDL_GetDisplayName(ids[i]);
    all.push_back({name ? name : "", r.x, r.y});
  }
  const SDL_DisplayID primary = SDL_GetPrimaryDisplay();
  int32_t primaryAt = 0;
  for (int i = 0; i < n; ++i)
    if (ids[i] == primary) primaryAt = i;
  const int32_t at = upgrades::screen::pick(all, upgrades::screen::saved(), primaryAt);
  if (at >= 0 && SDL_GetDisplayForWindow(window) != ids[at])
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED_DISPLAY(ids[at]), SDL_WINDOWPOS_CENTERED_DISPLAY(ids[at]));
  SDL_free(ids);
}

void rememberDisplay() {
  const std::string& path = upgrades::screen::configPath();
  const SDL_DisplayID id = window ? SDL_GetDisplayForWindow(window) : 0;
  SDL_Rect r{};
  if (path.empty() || !id || !SDL_GetDisplayBounds(id, &r)) return;
  const char* name = SDL_GetDisplayName(id);
  upgrades::screen::Saved now{true, name ? name : "", r.x, r.y};
  upgrades::screen::Saved& was = upgrades::screen::saved();
  if (was.set && was.name == now.name && was.x == now.x && was.y == now.y) return;
  was = now;
  if (!upgrades::screen::save(path, now)) SDL_Log("mcg: mcg.cfg in the write folder couldn't be written");
}

bool open(const char* title, int32_t width, int32_t height, bool fullScreen) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    SDL_Log("mcg: SDL_Init failed: %s", SDL_GetError());
    return false;
  }
  videoStarted = true;
  heldCounter = heldNs = frozenCounter = frozenNs = 0, frozen = false;  // MC1-423: docs/setup-menu.md
  wide = ws::enabled();  // UPGRADE (widescreen): docs/widescreen.md
  const int32_t windowW = wide ? ws::settings().width : width, windowH = wide ? ws::settings().height : height;
  if (!SDL_CreateWindowAndRenderer(title, windowW, windowH, SDL_WINDOW_RESIZABLE, &window, &renderer)) {
    SDL_Log("mcg: no window: %s", SDL_GetError());
    return false;
  }
  if (SDL_Surface* icon = SDL_CreateSurfaceFrom(kWindowIconSize, kWindowIconSize, SDL_PIXELFORMAT_RGBA32, const_cast<uint8_t*>(kWindowIcon), kWindowIconSize * 4)) {
    SDL_SetWindowIcon(window, icon);
    SDL_DestroySurface(icon);
  }
  if (surfaceW > 0 && surfaceH > 0) {  // UPGRADE (pixel filter): docs/pixel-filter.md
    SDL_DestroyRenderer(renderer);
    surfaceOut = SDL_CreateSurface(surfaceW, surfaceH, SDL_PIXELFORMAT_XRGB8888);
    renderer = surfaceOut ? SDL_CreateSoftwareRenderer(surfaceOut) : nullptr;
    if (!renderer) {
      SDL_Log("mcg: no output surface: %s", SDL_GetError());
      return false;
    }
    fullScreen = false;
  }
  SDL_SetRenderVSync(renderer, 1);
  fewerDrawables();  // FIX (A): docs/fixes.md (display: the pointer and the present queue).
  if (!wide) SDL_SetRenderLogicalPresentation(renderer, width, height, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
  if (!texture) {
    SDL_Log("mcg: no screen texture: %s", SDL_GetError());
    return false;
  }
  SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
  texWidth = width;
  texHeight = height;
  argb.assign(size_t(width) * size_t(height), 0);
  placeOnSavedDisplay();  // UPGRADE (screen): docs/screen.md
  if (fullScreen) SDL_SetWindowFullscreen(window, true);
  winput::reset();
  const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
  keyFocus = (flags & SDL_WINDOW_INPUT_FOCUS) != 0;
  mouseIn = (flags & SDL_WINDOW_MOUSE_FOCUS) != 0;
  SDL_StartTextInput(window);
  kitmenu::start(window);  // MC1-322: docs/setup-menu.md
  holdGameClocks();
  return true;
}

void setFullScreen(bool on) {
  if (window) SDL_SetWindowFullscreen(window, on);
}

void close() {
  rememberDisplay();  // UPGRADE (screen): docs/screen.md
  kitmenu::stop();  // MC1-322: docs/setup-menu.md
  releaseGameClocks();
  menuShown = false;
  hwShown = false;  // UPGRADE (hardware cursor): docs/hardware-cursor.md
  dropHardwareCursor();
  if (pointerHidden) systemPointer(false);
  pointerHidden = keyFocus = mouseIn = false;
  if (upscaled) SDL_DestroyTexture(upscaled);  // UPGRADE (widescreen): docs/widescreen.md
  if (sideTexture) SDL_DestroyTexture(sideTexture);
  sideTexture = nullptr;
  sideGeneration = 0;
  upscaled = nullptr;
  upscaledFactor = 0;
  wide = false;
  if (texture) SDL_DestroyTexture(texture);
  if (filtered) SDL_DestroyTexture(filtered);  // UPGRADE (pixel filter): docs/pixel-filter.md
  filtered = nullptr;
  if (surfaceOut) SDL_DestroySurface(surfaceOut);
  surfaceOut = nullptr;
  filteredFactor = 0;
  filterShown = false;
  if (renderer) SDL_DestroyRenderer(renderer);
  if (window) SDL_DestroyWindow(window);
  texture = nullptr;
  renderer = nullptr;
  window = nullptr;
  if (videoStarted) SDL_QuitSubSystem(SDL_INIT_VIDEO);
  videoStarted = false;
}

// MC1-322: docs/setup-menu.md
void menuPointer() {
  const bool open = kitmenu::isOpen();
  if (open == menuShown) return;
  menuShown = open;
  if (open && hwShown) {
    hwShown = false;
    dropHardwareCursor();
  }
  applyPointer();
}

// UPGRADE (pixel filter): docs/pixel-filter.md
void filterFrame(int32_t width, int32_t height) {
  const upgrades::filter::Kind kind = upgrades::filter::kind();
  filterShown = false;
  if (kind == upgrades::filter::Kind::none) return;
  const int32_t n = upgrades::filter::factor(kind);
  if (!filtered || filteredFactor != n) {
    if (filtered) SDL_DestroyTexture(filtered);
    filtered = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, width * n, height * n);
    filteredFactor = filtered ? n : 0;
    if (!filtered) return;
    SDL_SetTextureScaleMode(filtered, SDL_SCALEMODE_LINEAR);
  }
  upgrades::filter::apply(kind, argb.data(), width, height, filteredPixels);
  SDL_UpdateTexture(filtered, nullptr, filteredPixels.data(), width * n * 4);
  filterShown = true;
}

// UPGRADE (sharp ground): docs/sharp-terrain.md
std::vector<uint32_t> sharpArgb;
bool sharpFrame(const uint8_t* pixels, int32_t width, int32_t height, const uint32_t* lut, const uint8_t* colors) {
  const auto start = std::chrono::steady_clock::now();
  if (!upgrades::sharp::compose(pixels, width, height, argb.data(), lut, colors, sharpArgb)) return false;
  if (!filtered || filteredFactor != 2) {
    if (filtered) SDL_DestroyTexture(filtered);
    filtered = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, width * 2, height * 2);
    filteredFactor = filtered ? 2 : 0;
    if (!filtered) return false;
    SDL_SetTextureScaleMode(filtered, SDL_SCALEMODE_LINEAR);
  }
  SDL_UpdateTexture(filtered, nullptr, sharpArgb.data(), width * 2 * 4);
  filterShown = true;
  upgrades::sharp::noteShown(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
  return true;
}

void showFrame() {
  if (wide && texture) {  // UPGRADE (widescreen): docs/widescreen.md
    presentWide();
  } else {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    if (texture) SDL_RenderTexture(renderer, filterShown ? filtered : texture, nullptr, nullptr);
  }
  kitmenu::drawOver(renderer);  // MC1-322: docs/setup-menu.md
  menuPointer();
  if (!outputShot.empty()) {  // UPGRADE (widescreen): docs/widescreen.md
    if (SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr)) {
      if (!SDL_SaveBMP(shot, outputShot.c_str())) SDL_Log("mcg: no output screenshot: %s", SDL_GetError());
      SDL_DestroySurface(shot);
    }
    outputShot.clear();
  }
  SDL_RenderPresent(renderer);
}

void present(const uint8_t* pixels, int32_t width, int32_t height, const uint8_t* colors) {
  if (!renderer || !texture || !pixels || width != texWidth || height != texHeight) return;
  uint32_t lut[256];
  for (int i = 0; i < 256; ++i) {
    const uint8_t* c = colors + i * 4;
    lut[i] = uint32_t(c[2]) << 16 | uint32_t(c[1]) << 8 | c[0];
  }
  const size_t n = size_t(width) * size_t(height);
  for (size_t i = 0; i < n; ++i) argb[i] = lut[pixels[i]];
  if (upgrades::fullcolor::on) {  // UPGRADE (full color): docs/full-color.md
    upgrades::fullcolor::bind(pixels, int64_t(n));
    upgrades::fullcolor::apply(pixels, int64_t(n), colors, argb.data());
  }
  SDL_UpdateTexture(texture, nullptr, argb.data(), width * 4);
  // UPGRADE (sharp ground): docs/sharp-terrain.md; a frame sharp ground composes is shown as it is, without the pixel filter
  filterShown = false;
  if (!(upgrades::sharp::enabled() && sharpFrame(pixels, width, height, lut, colors)))
    filterFrame(width, height);  // UPGRADE (pixel filter): docs/pixel-filter.md
  if (upgrades::fullcolor::on) upgrades::fullcolor::setPalette(colors);  // UPGRADE (full color): docs/full-color.md
  syncHardwareCursor(colors);  // UPGRADE (hardware cursor): docs/hardware-cursor.md
  showFrame();
  kitmenu::applyPending();  // MC1-322: docs/setup-menu.md
}

// UPGRADE (hardware cursor): docs/hardware-cursor.md
float gamePixelScale() {
  if (wide) {
    const ws::Fit f = wideFit();
    return shownW() > 0 ? float(f.w) / float(shownW()) : 1.0f;
  }
  int w = 0, h = 0;
  if (!renderer || !SDL_GetCurrentRenderOutputSize(renderer, &w, &h) || texWidth <= 0 || texHeight <= 0) return 1.0f;
  return std::min(float(w) / float(texWidth), float(h) / float(texHeight));
}

// FIX (A): docs/fixes.md (on SDL, a texture scaled to the window).
void toScreen(float wx, float wy, int32_t* x, int32_t* y, bool* margin = nullptr) {
  float lx = wx, ly = wy;
  if (renderer) SDL_RenderCoordinatesFromWindow(renderer, wx, wy, &lx, &ly);
  if (wide) {  // UPGRADE (widescreen): docs/widescreen.md
    const View at = view();
    ws::toFrame(wideFit(), at.columns, at.h, lx, ly, x, y);
    *x -= (at.columns - at.w) / 2;  // UPGRADE (widescreen): the columns beside the 640 screen are not the game's
    if (margin) *margin = *x < 0 || *x >= at.w;
    *x = std::clamp(*x, 0, at.w - 1);
    *x += at.x, *y += at.y;
    return;
  }
  *x = int32_t(SDL_floorf(lx));
  *y = int32_t(SDL_floorf(ly));
  if (margin) *margin = false;
}

bool translate(const SDL_Event& e, DisplayMessage* m) {
  switch (e.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      *m = DisplayMessage{WM_CLOSE, 0, 0};
      return true;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
      keyFocus = true;  // FIX (A): docs/fixes.md (display: the pointer and the present queue).
      applyPointer();
      *m = DisplayMessage{WM_ACTIVATEAPP, 1, 0};
      return true;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      keyFocus = false;
      applyPointer();
      *m = DisplayMessage{WM_ACTIVATEAPP, 0, 0};
      return true;
    case SDL_EVENT_WINDOW_MOUSE_ENTER:
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
      mouseIn = e.type == SDL_EVENT_WINDOW_MOUSE_ENTER;
      applyPointer();
      return false;
    case SDL_EVENT_WINDOW_SHOWN:
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
      applyPointer();
      return false;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
      rememberDisplay();  // UPGRADE (screen): docs/screen.md
      applyPointer();
      return false;
    case SDL_EVENT_WINDOW_EXPOSED:
      *m = DisplayMessage{WM_PAINT, 0, 0};
      return true;
    case SDL_EVENT_WINDOW_MOVED:
      *m = DisplayMessage{WM_MOVE, 0, intptr_t((uint32_t(e.window.data2) & 0xffff) << 16 | (uint32_t(e.window.data1) & 0xffff))};
      return true;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
      *m = DisplayMessage{WM_SIZE, 0, intptr_t((uint32_t(e.window.data2) & 0xffff) << 16 | (uint32_t(e.window.data1) & 0xffff))};
      return true;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
      uint8_t vk, scan;
      bool extended;
      if (windowsKey(int32_t(e.key.scancode), &vk, &scan, &extended)) winput::key(vk, scan, extended, e.key.down);
      return false;
    }
    case SDL_EVENT_TEXT_INPUT:
      winput::text(e.text.text);
      return false;
    case SDL_EVENT_MOUSE_MOTION: {
      int32_t x, y;
      toScreen(e.motion.x, e.motion.y, &x, &y);
      winput::mouseMove(x, y);
      return false;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
      int32_t x, y;
      bool margin = false;
      toScreen(e.button.x, e.button.y, &x, &y, &margin);
      winput::mouseMove(x, y);
      if (margin && e.button.down) return false;  // UPGRADE (widescreen): a click beside the 640 screen does nothing
      const MouseButton b = e.button.button == SDL_BUTTON_LEFT    ? MouseButton::left
                            : e.button.button == SDL_BUTTON_RIGHT ? MouseButton::right
                                                                  : MouseButton::middle;
      if (e.button.button <= SDL_BUTTON_RIGHT) winput::mouseButton(b, e.button.down, e.button.clicks);
      return false;
    }
    default:
      return false;
  }
}

void gameEvent(const SDL_Event& e) {
  DisplayMessage now;
  if (translate(e, &now)) winput::post(now.message, now.wParam, now.lParam);
}

// MC1-322: docs/setup-menu.md
void holdForMenu() {
  if (!kitmenu::holds() || !renderer) return;
  frozenCounter = SDL_GetPerformanceCounter() - heldCounter, frozenNs = SDL_GetTicksNS() - heldNs;
  frozen = true;
  holdAudio(true);
  while (kitmenu::holds()) {
    SDL_Event e;
    if (SDL_WaitEventTimeout(&e, 10)) {
      kitmenu::event(e, gameEvent);
      while (SDL_PollEvent(&e)) kitmenu::event(e, gameEvent);
    }
    if (kitmenu::whileHeld()) kitmenu::whileHeld()();
    showFrame();
  }
  holdAudio(false);
  heldCounter = SDL_GetPerformanceCounter() - frozenCounter;
  heldNs = SDL_GetTicksNS() - frozenNs;
  frozen = false;
  showFrame();
  kitmenu::applyPending();
}

void pump() {
  SDL_Event e;
  while (SDL_PollEvent(&e)) kitmenu::event(e, gameEvent);
  holdForMenu();
}

bool peekMessage(DisplayMessage* m) {
  pump();
  return winput::peek(m);
}

// FIX (A): docs/fixes.md (StartMultiplayerGame): GetAsyncKeyState 0x0077a21c reads the keyboard with no message loop;
// the waits that read it never reach peekMessage, so the pending events are taken here first.
int16_t pumpedKeyState(int32_t vk) {
  pump();
  return winput::asyncKeyState(vk);
}

void waitMessage() {
  if (!winput::waiting()) SDL_WaitEvent(nullptr);
}

void postQuit() { winput::post(WM_QUIT, 0, 0); }

intptr_t defWindowProc(uint32_t message, uintptr_t, intptr_t) {
  if (message == WM_CLOSE) WndProc(WM_DESTROY, 0, 0);
  return 0;
}

uint64_t counter() { return frozen ? frozenCounter.load() : SDL_GetPerformanceCounter() - heldCounter; }
uint64_t frequency() { return SDL_GetPerformanceFrequency(); }
uint32_t tickCount() { return heldMs(); }
void sleep(uint32_t ms) { SDL_Delay(ms); }
void beep() {}

void setCursorVisible(bool visible) {
  gameHidesPointer = !visible;
  applyPointer();
}

void captureMouse(bool on) { SDL_CaptureMouse(on); }

void warpCursor(int32_t x, int32_t y) {
  if (!window) return;
  float wx = float(x), wy = float(y);
  float rx = float(x) + 0.5f, ry = float(y) + 0.5f;
  if (wide) {  // UPGRADE (widescreen): docs/widescreen.md
    const View at = view();
    ws::toOutput(wideFit(), at.columns, at.h, x - at.x + (at.columns - at.w) / 2, y - at.y, &rx, &ry);
  }
  if (renderer) SDL_RenderCoordinatesToWindow(renderer, rx, ry, &wx, &wy);
  SDL_WarpMouseInWindow(window, wx, wy);
}

void setTitle(const char* title) {
  if (window) SDL_SetWindowTitle(window, title);
}

void showPrimaryNow(void*) {
  std::lock_guard<std::recursive_mutex> g(mouseCritSec());
  if (shell.primaryPointer) present(shell.primaryPointer, shell.gWidth, shell.gHeight, shell.dibColors);
}
void showPrimaryLater() { SDL_RunOnMainThread(showPrimaryNow, nullptr, false); }
}

bool windowsKey(int32_t sdlScancode, uint8_t* vk, uint8_t* scan, bool* extended) {
  struct Key {
    uint8_t vk, scan;
    bool extended;
  };
  static const Key letters[26] = {
      {'A', 0x1e, false}, {'B', 0x30, false}, {'C', 0x2e, false}, {'D', 0x20, false}, {'E', 0x12, false},
      {'F', 0x21, false}, {'G', 0x22, false}, {'H', 0x23, false}, {'I', 0x17, false}, {'J', 0x24, false},
      {'K', 0x25, false}, {'L', 0x26, false}, {'M', 0x32, false}, {'N', 0x31, false}, {'O', 0x18, false},
      {'P', 0x19, false}, {'Q', 0x10, false}, {'R', 0x13, false}, {'S', 0x1f, false}, {'T', 0x14, false},
      {'U', 0x16, false}, {'V', 0x2f, false}, {'W', 0x11, false}, {'X', 0x2d, false}, {'Y', 0x15, false},
      {'Z', 0x2c, false}};
  const auto set = [&](uint8_t v, uint8_t s, bool x) {
    *vk = v;
    *scan = s;
    *extended = x;
    return true;
  };
  const int32_t sc = sdlScancode;
  if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) {
    const Key& k = letters[sc - SDL_SCANCODE_A];
    return set(k.vk, k.scan, false);
  }
  if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return set(uint8_t('1' + (sc - SDL_SCANCODE_1)), uint8_t(2 + (sc - SDL_SCANCODE_1)), false);
  if (sc == SDL_SCANCODE_0) return set('0', 0x0b, false);
  if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F10) return set(uint8_t(0x70 + (sc - SDL_SCANCODE_F1)), uint8_t(0x3b + (sc - SDL_SCANCODE_F1)), false);
  if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9) {
    static const uint8_t scans[9] = {0x4f, 0x50, 0x51, 0x4b, 0x4c, 0x4d, 0x47, 0x48, 0x49};
    return set(uint8_t(0x61 + (sc - SDL_SCANCODE_KP_1)), scans[sc - SDL_SCANCODE_KP_1], false);
  }
  switch (sc) {
    case SDL_SCANCODE_RETURN: return set(VK_RETURN, 0x1c, false);
    case SDL_SCANCODE_ESCAPE: return set(VK_ESCAPE, 0x01, false);
    case SDL_SCANCODE_BACKSPACE: return set(VK_BACK, 0x0e, false);
    case SDL_SCANCODE_TAB: return set(VK_TAB, 0x0f, false);
    case SDL_SCANCODE_SPACE: return set(VK_SPACE, 0x39, false);
    case SDL_SCANCODE_MINUS: return set(0xbd, 0x0c, false);
    case SDL_SCANCODE_EQUALS: return set(0xbb, 0x0d, false);
    case SDL_SCANCODE_LEFTBRACKET: return set(0xdb, 0x1a, false);
    case SDL_SCANCODE_RIGHTBRACKET: return set(0xdd, 0x1b, false);
    case SDL_SCANCODE_BACKSLASH: return set(0xdc, 0x2b, false);
    case SDL_SCANCODE_SEMICOLON: return set(0xba, 0x27, false);
    case SDL_SCANCODE_APOSTROPHE: return set(0xde, 0x28, false);
    case SDL_SCANCODE_GRAVE: return set(0xc0, 0x29, false);
    case SDL_SCANCODE_COMMA: return set(0xbc, 0x33, false);
    case SDL_SCANCODE_PERIOD: return set(0xbe, 0x34, false);
    case SDL_SCANCODE_SLASH: return set(0xbf, 0x35, false);
    case SDL_SCANCODE_CAPSLOCK: return set(VK_CAPITAL, 0x3a, false);
    case SDL_SCANCODE_F11: return set(0x7a, 0x57, false);
    case SDL_SCANCODE_F12: return set(VK_F12, 0x58, false);
    case SDL_SCANCODE_PRINTSCREEN: return set(0x2c, 0x37, true);
    case SDL_SCANCODE_SCROLLLOCK: return set(VK_SCROLL, 0x46, false);
    case SDL_SCANCODE_PAUSE: return set(VK_PAUSE, 0x45, false);
    case SDL_SCANCODE_INSERT: return set(0x2d, 0x52, true);
    case SDL_SCANCODE_HOME: return set(0x24, 0x47, true);
    case SDL_SCANCODE_PAGEUP: return set(0x21, 0x49, true);
    case SDL_SCANCODE_DELETE: return set(0x2e, 0x53, true);
    case SDL_SCANCODE_END: return set(0x23, 0x4f, true);
    case SDL_SCANCODE_PAGEDOWN: return set(0x22, 0x51, true);
    case SDL_SCANCODE_RIGHT: return set(0x27, 0x4d, true);
    case SDL_SCANCODE_LEFT: return set(0x25, 0x4b, true);
    case SDL_SCANCODE_DOWN: return set(0x28, 0x50, true);
    case SDL_SCANCODE_UP: return set(0x26, 0x48, true);
    case SDL_SCANCODE_NUMLOCKCLEAR: return set(VK_NUMLOCK, 0x45, true);
    case SDL_SCANCODE_KP_DIVIDE: return set(0x6f, 0x35, true);
    case SDL_SCANCODE_KP_MULTIPLY: return set(0x6a, 0x37, false);
    case SDL_SCANCODE_KP_MINUS: return set(0x6d, 0x4a, false);
    case SDL_SCANCODE_KP_PLUS: return set(0x6b, 0x4e, false);
    case SDL_SCANCODE_KP_ENTER: return set(VK_RETURN, 0x1c, true);
    case SDL_SCANCODE_KP_0: return set(0x60, 0x52, false);
    case SDL_SCANCODE_KP_PERIOD: return set(0x6e, 0x53, false);
    case SDL_SCANCODE_LCTRL: return set(VK_CONTROL, 0x1d, false);
    case SDL_SCANCODE_RCTRL: return set(VK_CONTROL, 0x1d, true);
    case SDL_SCANCODE_LSHIFT: return set(VK_SHIFT, 0x2a, false);
    case SDL_SCANCODE_RSHIFT: return set(VK_SHIFT, 0x36, false);
    case SDL_SCANCODE_LALT: return set(VK_MENU, 0x38, false);
    case SDL_SCANCODE_RALT: return set(VK_MENU, 0x38, true);
    default: return false;
  }
}

// UPGRADE (widescreen): docs/widescreen.md
void requestOutputShot(const std::string& path) { outputShot = path; }
void requestOutputSurface(int32_t w, int32_t h) { surfaceW = w, surfaceH = h; }  // UPGRADE (pixel filter): docs/pixel-filter.md
int32_t mouseFromWindow(float wx, float wy, int32_t* x, int32_t* y) {
  toScreen(wx, wy, x, y);
  return renderer != nullptr;
}

int16_t asyncKeyState(int32_t vk) { return pumpedKeyState(vk); }

bool pointerHeldToScreen() { return pointerHeld; }  // UPGRADE (screen): docs/screen.md

bool pointerHiddenOverGame() { return pointerHidden; }

// UPGRADE (hardware cursor): docs/hardware-cursor.md
bool hardwareCursorShown() { return hwShown && hwCursor != nullptr && SDL_GetCursor() == hwCursor; }

void useSdlDisplay() {
  display = Display{open, setFullScreen, close, present, peekMessage, waitMessage, postQuit, defWindowProc,
                    counter, frequency, sleep, beep, setCursorVisible, captureMouse, showPrimaryLater,
                    tickCount, warpCursor, setTitle};
}

}
