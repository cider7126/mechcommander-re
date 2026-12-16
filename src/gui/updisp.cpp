#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#include "Engine/Writegif.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx3d.h"
#include "crt/ftol.h"
#include "crt/rand.h"
#include "Lib/Heap.h"
#include "gui/asystem.h"
#include "gui/awindow.h"

#include "gui/afont.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "GameOS/soundrenderer.h"
#include "gui/events.h"
#include "mission/mission.h"
#include "gui/mouse.h"
#include "gui/winput.h"
#include "upgrades/cursor/cursor.h"
#include "upgrades/widescreen/widescreen.h"

uint8_t* connectShape = nullptr;  // 0x0080943c
MouseState mouse;
uint8_t MouseBuffer[MOUSE_BUFFER_SIZE];
void (*serviceSoundChannels)() = serviceStreams;

namespace {
WINDOW screenWindowBits{};
PANE screenPane{};
WINDOW tempWINDOW{};
PANE tempPANE{};
}

std::recursive_mutex& mouseCritSec() {
  static std::recursive_mutex m;
  return m;
}

std::recursive_mutex& soundCritSec() {
  static std::recursive_mutex m;
  return m;
}

namespace {
// FIX (A): docs/fixes.md (frame).
void cursorIntoFrame(PANE* frame) {
  int32_t x, y;
  winput::cursorPos(&x, &y);
  mouse.AG_mouseX = x;
  mouse.AG_mouseY = y;
  if (shell.gWidth <= x) mouse.AG_mouseX = shell.gWidth - 1;
  if (shell.gHeight <= y) mouse.AG_mouseY = shell.gHeight - 1;
  if (upgrades::cursor::hardware()) return;  // UPGRADE (hardware cursor): docs/hardware-cursor.md
  if (application->cursor != -1) {
    SaveMouseBackBuffer();
    AG_shape_draw(frame, mouse.cursorShapes[application->cursor], 0, mouse.AG_mouseX, mouse.AG_mouseY);
  }
}

// FIX (A): docs/fixes.md (shell).
void showFrame() {
  if (shell.gFullScreen != 0 && shell.primaryPointer) {
    std::memcpy(shell.primaryPointer, shell.offScreenPointer, size_t(shell.gWidth) * size_t(shell.gHeight));
    display.present(shell.primaryPointer, shell.gWidth, shell.gHeight, shell.dibColors);
  } else {
    display.present(shell.offScreenPointer, shell.gWidth, shell.gHeight, shell.dibColors);
  }
}
}

// MCX.EXE 2.99.7.2601 @ 0x00644b80 ?RollDice@@YAHJ@Z (RollDice)
int32_t RollDice(int32_t percent) { return (crt_rand() * 100 >> 15) < percent; }

PANE* screenFrame() {
  if (screenPort && screenPort->frame()) return screenPort->frame();
  screenWindowBits.buffer = shell.offScreenPointer;
  screenWindowBits.x_max = shell.gWidth - 1;
  screenWindowBits.y_max = shell.gHeight - 1;
  screenPane = PANE{&screenWindowBits, 0, 0, shell.gWidth - 1, shell.gHeight - 1};
  return &screenPane;
}

// MCX.EXE 2.99.7.2601 @ 0x0061e2e0 ?UpdateDisplay@@YAJHHJHJ@Z (UpdateDisplay)
namespace {
// FIX (A): docs/fixes.md (aSystem::run): the noise of the last step.
struct KeptNoise {
  bool drawing = false;
  bool valid = false;
  int32_t width = 0, height = 0;
  std::vector<uint8_t> rolled;
  std::vector<uint8_t> pixels;
} keptNoise;
}  // namespace

// UPGRADE (widescreen): docs/widescreen.md
static int32_t noiseRoll(int32_t row, int32_t odds) {
  return upgrades::widescreen::beyondOriginal(0, row) ? (upgrades::widescreen::ownRand() * 100 >> 15) < odds : RollDice(odds);
}

// UPGRADE (widescreen): docs/widescreen.md
static int noiseRand(int32_t pair, int32_t row) {
  return upgrades::widescreen::beyondOriginal(pair * 2, row) ? upgrades::widescreen::ownRand() : crt_rand();
}

// FIX (A): docs/fixes.md (aSystem::run): the loop of 0x61e522 and 0x61e567 into the kept rows.
void StepNoise(int32_t noise, int32_t noiseOdds) {
  keptNoise.valid = false;
  if (noise == 0 || noiseOdds == 0 || application == nullptr || application->height() <= 0) return;
  keptNoise.width = application->width() & ~1;
  keptNoise.height = application->height();
  keptNoise.rolled.assign(size_t(keptNoise.height), 0);
  keptNoise.pixels.assign(size_t(keptNoise.width) * size_t(keptNoise.height), 0);
  keptNoise.valid = true;
  for (int32_t row = 0; row < keptNoise.height; ++row) {
    if (noiseRoll(row, noiseOdds) == 0) continue;  // 0x61e522
    keptNoise.rolled[size_t(row)] = 1;
    uint8_t* p = keptNoise.pixels.data() + size_t(row) * size_t(keptNoise.width);
    for (int32_t pair = 0; pair < application->width() >> 1; ++pair) {
      const int r = noiseRand(pair, row);  // 0x61e567
      p[0] = uint8_t(r) & 0x1f;
      p[1] = uint8_t(r >> 5) & 0x1f;
      p += 2;
    }
  }
}

bool logisticsIsUp() { return globalLogPtr != nullptr; }

int32_t UpdateDisplayKeptNoise(int32_t screenShot, int32_t noise, int32_t noiseOdds) {
  keptNoise.drawing = true;
  const int32_t result = UpdateDisplay(screenShot, noise, noiseOdds, 0, 0);
  keptNoise.drawing = false;
  return result;
}

int32_t UpdateDisplay(int32_t screenShot, int32_t noise, int32_t noiseOdds, int32_t connecting, int32_t connectTime) {
  int32_t row = 0;
  if (application->smackerMovie) {
    application->smackerMovie->display();
    if (shell.movieOver == 0) return 0;
    endMovie(application->smackerMovie);
    return 0;
  }
  if (shell.inMouseCritSec != 0) return 0;
  if (shell.paletteRgb) application->fadeDownCurrentPalette();
  mouseCritSec().lock();
  shell.inMouseCritSec = 1;
  if (!application->smackerWindow) {
    // globalLogPtr 0x00808634
    if (gameHooks.logisticsUp && gameHooks.logisticsUp() && events.screenWindow->frame()->window->buffer)
      VFX_pane_wipe(events.screenWindow->frame(), 0);
    for (int32_t i = 0; i < events.screenWindow->numberOfChildren(); ++i) events.screenWindow->child(i)->display();
    upgrades::widescreen::screenDrawn(noise != 0 || connecting != 0);  // UPGRADE (widescreen): docs/widescreen.md
  } else {
    // FIX (A): docs/fixes.md (UpdateDisplay).
    aLockScreen();
    application->smackerWindow->display();
    aUnlockScreen();
  }
  mouse.AG_MouseBuffer = 0;
  aLockScreen();
  PANE* frame = screenFrame();
  if (screenShot != 0) {
    ++shell.shotNum;
    std::snprintf(shell.gifName, sizeof shell.gifName, "scrn%04d.tga", shell.shotNum);
    writeTGA8Bit(shell.gifName, frame->window->buffer, uint32_t(application->width()),
                 uint32_t(application->height()));
  }
  if (keptNoise.drawing) {
    // FIX (A): docs/fixes.md (aSystem::run): the rolls at 0x61e522 and 0x61e567 were made by StepNoise.
    const int32_t width = application->width() & ~1;
    if (keptNoise.valid && keptNoise.width == width && keptNoise.height == application->height())
      for (int32_t y = 0; y < keptNoise.height; ++y)
        if (keptNoise.rolled[size_t(y)] != 0)
          std::copy_n(keptNoise.pixels.begin() + ptrdiff_t(y) * width, width,
                      frame->window->buffer + (frame->window->x_max + 1) * y);
  } else if (noise != 0 && noiseOdds != 0 && application->height() > 0) {
    do {
      if (noiseRoll(row, noiseOdds) != 0) {  // 0x61e522
        uint8_t* p = frame->window->buffer + (frame->window->x_max + 1) * row;
        if ((application->width() & ~1) > 0) {
          int32_t pair = 0;
          do {
            const int r = noiseRand(pair, row);  // 0x61e567
            p[0] = uint8_t(r) & 0x1f;
            p[1] = uint8_t(r >> 5) & 0x1f;
            p += 2;
            ++pair;
          } while (pair < application->width() >> 1);
        }
      }
      ++row;
    } while (row < application->height());
  }
  if (connectShape && connecting != 0) {
    const int32_t cy = application->height() >> 1;
    const int32_t cx = application->width() >> 1;
    AG_shape_draw(frame, connectShape, 0, cx, cy);
    const int32_t left = cx - 0x5f;
    const int32_t right = crt_ftol(double(connectTime) * 0.01 * 188.0 + double(left));
    SCRNVERTEX v[4] = {};
    v[0] = SCRNVERTEX{uint32_t(left), uint32_t(cy + 3), 0xe40000, 0, 0, 0};
    v[1] = SCRNVERTEX{uint32_t(right), uint32_t(cy + 3), 0xe40000, 0, 0, 0};
    v[2] = SCRNVERTEX{uint32_t(right), uint32_t(cy + 10), 0xe40000, 0, 0, 0};
    v[3] = SCRNVERTEX{uint32_t(left), uint32_t(cy + 10), 0xe40000, 0, 0, 0};
    VFX_flat_polygon(frame, 4, v);
  }
  shell.frameRateArray[shell.frPointer] = shell.frameRate > 60.0f ? 60.0f : shell.frameRate;
  shell.frPointer = (shell.frPointer + 1) & 0x1ff;
  if (shell.andyFramerate != 0) {
    static uint8_t top[] = "60+ f/s", bottom[] = "0   f/s";
    aFont::writeString(guiFonts.whiteFont, events.screenWindow->frame(), 0x20, 7, top, -1);
    aFont::writeString(guiFonts.whiteFont, events.screenWindow->frame(), 0x20, 0xbb, bottom, -1);
    std::fill_n(frame->window->buffer + frame->window->x_max * 9 + 0x49, 0x200, uint8_t(0xff));
    std::fill_n(frame->window->buffer + frame->window->x_max * 0xbf + 0xff, 0x200, uint8_t(0xff));
    for (int32_t y = 0xaf; y > 10; y -= 0xf) AG_pixel_write(frame, 0x240, y, 0xff);
    uint32_t at = shell.frPointer;
    for (int32_t x = 0; x < 0x200; ++x) {
      AG_pixel_write(frame, x + 0x40, 0xbe - crt_ftol(double(shell.frameRateArray[at]) * 3.0), 0xf9);
      at = (at + 1) & 0x1ff;
    }
  }
  if (shell.keepScreenBlack != 0) VFX_pane_wipe(frame, 0);
  aUnlockScreen();
  if (application->smackerMovie) {
    if (shell.movieOver != 0) endMovie(application->smackerMovie);
    mouseCritSec().unlock();
    shell.inMouseCritSec = 0;
    return 0;
  }
  if (application->smackerWindow) {
    // FIX (A): docs/fixes.md (UpdateDisplay).
    if (shell.movieOver == 0) {
      application->smackerWindow->checkSmackerPalette();
      showFrame();
    } else {
      endMovie(application->smackerWindow);
    }
    mouseCritSec().unlock();
    shell.inMouseCritSec = 0;
    return 0;
  }
  cursorIntoFrame(screenFrame());
  // FIX (A): docs/fixes.md (UpdateDisplay).
  showFrame();
  application->flipToGDI();
  if (shell.paletteRgb) {
    display.sleep(0x11);
    if (shell.gBitDepth != 0x10)
      application->tweakDDPalette(shell.globalFirst, shell.globalEntries, shell.paletteRgb, 1);
    shell.globalFirst = 0;
    shell.globalEntries = 0;
    guiHeap->free(shell.paletteRgb);
    shell.paletteRgb = nullptr;
  }
  mouseCritSec().unlock();
  shell.inMouseCritSec = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061e080 ?blankScreen@@YAXXZ (blankScreen)
void blankScreen() {
  aLockScreen();
  VFX_pane_wipe(screenFrame(), 0);
  aUnlockScreen();
  cursorIntoFrame(screenFrame());
  showFrame();
}

// MCX.EXE 2.99.7.2601 @ 0x0061f2f0 ?LockScreen@@YAHXZ (LockScreen)
// FIX (A): docs/fixes.md (LockScreen).
int32_t LockScreen() {
  if (shell.agLocked != 0) return 1;
  tempWINDOW.buffer = shell.primaryPointer;
  tempPANE.window = &tempWINDOW;
  tempWINDOW.x_max = shell.gWidth - 1;
  tempWINDOW.y_max = shell.gHeight - 1;
  tempPANE.x0 = 0;
  tempPANE.y0 = 0;
  tempPANE.x1 = shell.gWidth - 1;
  tempPANE.y1 = shell.gHeight - 1;
  if (shell.primaryPointer) {
    shell.agLocked = 1;
    return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f3f0 ?UnLockScreen@@YAXXZ (UnLockScreen)
// FIX (A): docs/fixes.md (UnLockScreen).
void UnLockScreen() {
  if (application && application->primarySurface && shell.gFullScreen != 0 && shell.gBackbuffers != 0 &&
      shell.agLocked != 0 && display.showPrimaryLater)
    display.showPrimaryLater();
  shell.agLocked = 0;
}

namespace {

void cursorBox() {
  const uint32_t size = VFX_shape_resolution(mouse.cursorShapes[application->cursor], 0);
  mouse.AG_oldMouseW = int32_t(size) >> 16;
  mouse.AG_oldMouseH = int32_t(size & 0xffff);
  const uint32_t min = VFX_shape_minxy(mouse.cursorShapes[application->cursor], 0);
  mouse.AG_oldMouse = application->cursor;
  mouse.AG_oldMouseXh = mouse.AG_mouseX;
  mouse.AG_oldMouseX = (int32_t(min) >> 16) + mouse.AG_mouseX;
  mouse.AG_oldMouseY = int32_t(int16_t(min)) + mouse.AG_mouseY;
  mouse.AG_oldMouseYh = mouse.AG_mouseY;
  if (mouse.AG_oldMouseX < 0) {
    mouse.AG_oldMouseW += mouse.AG_oldMouseX;
    mouse.AG_oldMouseX = 0;
  }
  if (mouse.AG_oldMouseY < 0) {
    mouse.AG_oldMouseH += mouse.AG_oldMouseY;
    mouse.AG_oldMouseY = 0;
  }
}

// FIX (A): docs/fixes.md (updisp).
bool boxFits() {
  return mouse.AG_oldMouseW > 0 && mouse.AG_oldMouseH > 0 &&
         int64_t(mouse.AG_oldMouseW) * mouse.AG_oldMouseH <= MOUSE_BUFFER_SIZE;
}

void boxToBuffer(const uint8_t* surface, int32_t pitch) {
  if (!boxFits()) return;
  const uint8_t* src = surface + mouse.AG_oldMouseX + pitch * mouse.AG_oldMouseY;
  uint8_t* dst = MouseBuffer;
  for (int32_t row = 0; row < mouse.AG_oldMouseH; ++row) {
    std::memcpy(dst, src, size_t(mouse.AG_oldMouseW));
    dst += mouse.AG_oldMouseW;
    src += pitch;
  }
}

void bufferToBox(uint8_t* surface, int32_t pitch) {
  if (!boxFits()) return;
  uint8_t* dst = surface + mouse.AG_oldMouseX + pitch * mouse.AG_oldMouseY;
  const uint8_t* src = MouseBuffer;
  for (int32_t row = 0; row < mouse.AG_oldMouseH; ++row) {
    std::memcpy(dst, src, size_t(mouse.AG_oldMouseW));
    src += mouse.AG_oldMouseW;
    dst += pitch;
  }
}

// FIX (A): docs/fixes.md (thread).
std::thread timerThread;
std::atomic<bool> timerRunning{false};
bool timerMade = false;  // // HTimer 0x007abaa8

}

// MCX.EXE 2.99.7.2601 @ 0x0061df00 ?SaveMouseBackBuffer@@YAXXZ (SaveMouseBackBuffer)
void SaveMouseBackBuffer() {
  mouse.AG_MouseBuffer = 1;
  cursorBox();
  if (shell.gWidth < mouse.AG_oldMouseX + mouse.AG_oldMouseW) mouse.AG_oldMouseW = shell.gWidth - mouse.AG_oldMouseX;
  if (shell.gHeight < mouse.AG_oldMouseY + mouse.AG_oldMouseH)
    mouse.AG_oldMouseH = shell.gHeight - mouse.AG_oldMouseY;
  const int32_t rows = mouse.AG_oldMouseH;
  if (mouse.AG_oldMouseW < 0) mouse.AG_oldMouseW = 0;
  if (mouse.AG_oldMouseH < 0) mouse.AG_oldMouseH = 0;
  if (rows > 0) boxToBuffer(shell.offScreenPointer, shell.gWidth);
}

// MCX.EXE 2.99.7.2601 @ 0x0061eff0 ?EraseMouse@@YAXXZ (EraseMouse)
void EraseMouse() {
  if (LockScreen() == 0) return;
  if (mouse.AG_oldMouseH != 0) bufferToBox(tempWINDOW.buffer, tempWINDOW.x_max + 1);
  mouse.AG_MouseBuffer = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f080 ?EraseMouseInBuffer@@YAXXZ (EraseMouseInBuffer)
void EraseMouseInBuffer() {
  if (mouse.AG_MouseBuffer == 0) return;
  if (mouse.AG_oldMouseH != 0) bufferToBox(shell.offScreenPointer, shell.gWidth);
  mouse.AG_MouseBuffer = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f100 ?DrawMouse@@YAXXZ (DrawMouse)
void DrawMouse() {
  if (LockScreen() == 0) return;
  if (application->cursor < 0 || application->cursor > 0x7f) return;
  cursorBox();
  if (tempPANE.x1 + 1 < mouse.AG_oldMouseX + mouse.AG_oldMouseW)
    mouse.AG_oldMouseW = tempPANE.x1 - mouse.AG_oldMouseX + 1;
  if (tempPANE.y1 + 1 < mouse.AG_oldMouseY + mouse.AG_oldMouseH)
    mouse.AG_oldMouseH = tempPANE.y1 - mouse.AG_oldMouseY + 1;
  if (mouse.AG_oldMouseH != 0) boxToBuffer(tempWINDOW.buffer, tempWINDOW.x_max + 1);
  if (application->cursor == 0x12) {
    ++mouse.AG_mouseFrame;
    if (mouse.AG_mouseFrame >= VFX_shape_count(mouse.cursorShapes[0x12])) mouse.AG_mouseFrame = 0;
  } else {
    mouse.AG_mouseFrame = 0;
  }
  VFX_shape_draw(&tempPANE, mouse.cursorShapes[application->cursor], mouse.AG_mouseFrame, mouse.AG_mouseX,
                 mouse.AG_mouseY);
  mouse.AG_MouseBuffer = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0061ee80 ?MouseTimer@@YGXIIKKK@Z (MouseTimer)
void MouseTimer() {
  mouse.inTimerThread = 1;
  mouseCritSec().lock();
  bool unlock = true;
  if (!application->smackerMovie) {
    if (shell.gFullScreen == 0 || shell.gBackbuffers == 0 || shell.gBitDepth != 8) {
      unlock = false;
    } else if (upgrades::cursor::hardware()) {  // UPGRADE (hardware cursor): docs/hardware-cursor.md
      unlock = false;
      if (application->cursor == 0x12 && ++mouse.AG_mouseFrame >= VFX_shape_count(mouse.cursorShapes[0x12]))
        mouse.AG_mouseFrame = 0;
    } else if (application->cursor == -1) {
      if (mouse.AG_MouseBuffer != 0) EraseMouse();
    } else {
      int32_t x, y;
      winput::cursorPos(&x, &y);
      mouse.AG_mouseX = x;
      mouse.AG_mouseY = y;
      bool draw = true;
      if (mouse.AG_MouseBuffer != 0) {
        if (application->cursor == mouse.AG_oldMouse && x == mouse.AG_oldMouseXh && y == mouse.AG_oldMouseYh)
          draw = false;
        else
          EraseMouse();
      }
      if (draw) DrawMouse();
    }
  }
  if (unlock) UnLockScreen();
  ++mouse.MouseTicks;
  mouseCritSec().unlock();
  ++mouse.gSoundTimer;
  if (MOUSE_REFRESH_RATE / 2 < mouse.gSoundTimer) {
    mouse.gSoundTimer = 0;
    std::lock_guard<std::recursive_mutex> g(soundCritSec());
    if (serviceSoundChannels) serviceSoundChannels();
  }
  mouse.inTimerThread = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061ed30 ?MouseTimerInit@@YAXXZ (MouseTimerInit)
// FIX (A): docs/fixes.md (MouseTimerInit).
void MouseTimerInit() {
  g_SRData = SRData{};
  shell.inMouseCritSec = 0;
  timerRunning = true;
  timerThread = std::thread([] {
    auto next = std::chrono::steady_clock::now();
    while (timerRunning) {
      next += std::chrono::milliseconds(1000 / MOUSE_REFRESH_RATE);
      std::this_thread::sleep_until(next);
      if (!timerRunning) break;
      MouseTimer();
    }
  });
  timerMade = true;
  for (float& f : shell.frameRateArray) f = 0.0f;
  mouse.mouseThreadStarted = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0061edd0 ?MouseTimerKill@@YAXXZ (MouseTimerKill)
void MouseTimerKill() {
  mouse.mouseThreadStarted = 0;
  if (!timerMade) return;
  if (shell.inMouseCritSec != 0) {
    mouseCritSec().unlock();
    shell.inMouseCritSec = 0;
  }
  while (mouse.inTimerThread != 0) std::this_thread::yield();
  timerRunning = false;
  if (timerThread.joinable()) timerThread.join();
  while (mouse.inTimerThread != 0) std::this_thread::yield();
  timerMade = false;
}
