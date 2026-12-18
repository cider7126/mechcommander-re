#pragma once
// FIX (A): docs/fixes.md (aSystem).
#include <cstddef>
#include <cstdint>
#include <mutex>

#include "Vfx/vfx.h"
#include "gui/aobject.h"
#include "gui/display.h"
#include "gui/smuti.h"

class Camera;
class aCallback;
class aSmackerWindow;
class aTimerManager;
class PacketFile;
class UserHeap;
struct VFX_RGB;
struct vector_2d;
namespace gdi {
struct BitmapInfo;
struct Bitmap;
struct Palette;
}

constexpr int16_t GAME_SCREEN_WIDTH = 640;
constexpr int16_t GAME_SCREEN_HEIGHT = 480;

class aSystem : public aObject {
 public:
  bool directDraw = false;  // FIX (A): docs/fixes.md (aSystem).
  bool primarySurface = false;  // FIX (A): docs/fixes.md (aSystem).
  bool flipToGDIFlag = false;        // +0x4cc
  int32_t field4c8 = -1;             // +0x4c8
  uint8_t palette[256 * 3] = {};     // +0x4d0
  int32_t gamma = 0;                 // +0x7d0
  SMUTI smuti;                       // +0x7d4
  int32_t screenWidth = 0;           // +0x8fc
  int32_t screenHeight = 0;          // +0x900
  int32_t screenOffsetXValue = 0;    // +0x904
  int32_t screenOffsetYValue = 0;    // +0x908
  bool windowMade = false;  // FIX (A): docs/fixes.md (aSystem).
  int32_t numCallbacks = 0;          // +0x910
  aCallback* callbacks[99] = {};     // +0x914
  aObject* grabbedObjectValue = nullptr;  // +0xaa0
  aObject* textObjectValue = nullptr;     // +0xaa4
  aObject* currentObjectValue = nullptr;  // +0xaa8
  aObject* modalObjectValue = nullptr;    // +0xaac
  int32_t cursorType = 0;            // +0xadc
  int32_t fieldae0 = 0;              // +0xae0
  aTimerManager* timerManager = nullptr;  // +0xae4
  uint32_t fieldae8 = 0;             // +0xae8
  aSmackerWindow* smackerWindow = nullptr;  // +0xaec
  aSmackerWindow* smackerMovie = nullptr;   // +0xaf0
  aSmackerWindow* openingMovie = nullptr;   // +0xaf4
  int32_t scrollLeft = 0;            // +0xaf8
  int32_t scrollTop = 0;             // +0xafc
  int32_t scrollRight = 0;           // +0xb00
  int32_t scrollBottom = 0;          // +0xb04
  int32_t cursor = -1;               // +0xb08

  static void* operator new(size_t size) { return ::operator new(size); }
  static void operator delete(void* p) { ::operator delete(p); }
  // MCX.EXE 2.99.7.2601 @ 0x00610f50 ??_GaSystem@@UAEPAXI@Z (aSystem::`vector deleting destructor')
  ~aSystem() override = default;
  // MCX.EXE 2.99.7.2601 @ 0x00614780 ?width@aSystem@@UAEJXZ (aSystem::width)
  int32_t width() override { return screenWidth; }
  // MCX.EXE 2.99.7.2601 @ 0x00614790 ?height@aSystem@@UAEJXZ (aSystem::height)
  int32_t height() override { return screenHeight; }

  // MCX.EXE 2.99.7.2601 @ 0x00612c10 ?start@aSystem@@QAEHPAX0PADHFF@Z (aSystem::start)
  int32_t start(void* instance, void* unused, char* commandLine, int32_t show, int16_t width, int16_t height);
  // MCX.EXE 2.99.7.2601 @ 0x00614490 ?run@aSystem@@QAEXXZ (aSystem::run)
  void run();
  // MCX.EXE 2.99.7.2601 @ 0x00613b70 ?stop@aSystem@@QAEXXZ (aSystem::stop)
  void stop();

  // MCX.EXE 2.99.7.2601 @ 0x0060db20 ?startupDirectDraw@aSystem@@QAEJJJJ@Z (aSystem::startupDirectDraw)
  int32_t startupDirectDraw(int32_t width, int32_t height, int32_t depth);
  // MCX.EXE 2.99.7.2601 @ 0x0060df40 ?resetDirectDraw@aSystem@@QAEJJJJ@Z (aSystem::resetDirectDraw)
  int32_t resetDirectDraw(int32_t width, int32_t height, int32_t depth);
  // MCX.EXE 2.99.7.2601 @ 0x0060e330 ?shutdownDirectDraw@aSystem@@QAEJXZ (aSystem::shutdownDirectDraw)
  int32_t shutdownDirectDraw();
  // MCX.EXE 2.99.7.2601 @ 0x0060e3d0 ?setFlipToGDI@aSystem@@QAEXXZ (aSystem::setFlipToGDI)
  void setFlipToGDI() { flipToGDIFlag = true; }
  // MCX.EXE 2.99.7.2601 @ 0x0060e3e0 ?clearFlipToGDI@aSystem@@QAEXXZ (aSystem::clearFlipToGDI)
  void clearFlipToGDI() { flipToGDIFlag = false; }
  // MCX.EXE 2.99.7.2601 @ 0x0060e3f0 ?flipToGDI@aSystem@@QAEXXZ (aSystem::flipToGDI): empty in the exe
  void flipToGDI() {}

  // MCX.EXE 2.99.7.2601 @ 0x006147a0 ?screenOffsetX@aSystem@@QAEJXZ (aSystem::screenOffsetX)
  int32_t screenOffsetX() { return screenOffsetXValue; }
  // MCX.EXE 2.99.7.2601 @ 0x006147b0 ?screenOffsetY@aSystem@@QAEJXZ (aSystem::screenOffsetY)
  int32_t screenOffsetY() { return screenOffsetYValue; }
  // MCX.EXE 2.99.7.2601 @ 0x006147d0 ?setScreenOffsetX@aSystem@@QAEXJ@Z (aSystem::setScreenOffsetX)
  void setScreenOffsetX(int32_t x) { screenOffsetXValue = x; }
  // MCX.EXE 2.99.7.2601 @ 0x006147e0 ?setScreenOffsetY@aSystem@@QAEXJ@Z (aSystem::setScreenOffsetY)
  void setScreenOffsetY(int32_t y) { screenOffsetYValue = y; }

  // MCX.EXE 2.99.7.2601 @ 0x0060e400 ?setScrollRect@aSystem@@QAEXXZ (aSystem::setScrollRect)
  void setScrollRect();
  // MCX.EXE 2.99.7.2601 @ 0x00615690 ?SetCurrentCursor@aSystem@@QAEXW4CursorType@@@Z (aSystem::SetCurrentCursor)
  void SetCurrentCursor(int32_t type);
  // MCX.EXE 2.99.7.2601 @ 0x00615730 ?showCursor@aSystem@@QAEXH@Z (aSystem::showCursor)
  void showCursor(int32_t show);
  // MCX.EXE 2.99.7.2601 @ 0x006148d0 ?setModalObject@aSystem@@QAEXPAVaObject@@@Z (aSystem::setModalObject)
  void setModalObject(aObject* object);
  // MCX.EXE 2.99.7.2601 @ 0x006148f0 ?modalObject@aSystem@@QAEPAVaObject@@XZ (aSystem::modalObject)
  aObject* modalObject() { return modalObjectValue; }
  // MCX.EXE 2.99.7.2601 @ 0x00614900 ?clearModal@aSystem@@QAEXXZ (aSystem::clearModal)
  void clearModal() { modalObjectValue = nullptr; }
  // MCX.EXE 2.99.7.2601 @ 0x00614910 ?grab@aSystem@@QAEXPAVaObject@@@Z (aSystem::grab)
  void grab(aObject* object);
  // MCX.EXE 2.99.7.2601 @ 0x00614970 ?setText@aSystem@@QAEXPAVaObject@@@Z (aSystem::setText)
  void setText(aObject* object);
  // MCX.EXE 2.99.7.2601 @ 0x006149d0 ?setCurrentObject@aSystem@@QAEXPAVaObject@@@Z (aSystem::setCurrentObject)
  void setCurrentObject(aObject* object) { currentObjectValue = object; }
  // MCX.EXE 2.99.7.2601 @ 0x006149e0 ?release@aSystem@@QAEXXZ (aSystem::release)
  void release();
  // MCX.EXE 2.99.7.2601 @ 0x006149f0 ?releaseText@aSystem@@QAEXXZ (aSystem::releaseText)
  void releaseText();
  // MCX.EXE 2.99.7.2601 @ 0x00614a40 ?grabbedObject@aSystem@@QAEPAVaObject@@XZ (aSystem::grabbedObject)
  aObject* grabbedObject() { return grabbedObjectValue; }
  // MCX.EXE 2.99.7.2601 @ 0x00614a50 ?textObject@aSystem@@QAEPAVaObject@@XZ (aSystem::textObject)
  aObject* textObject() { return textObjectValue; }
  // MCX.EXE 2.99.7.2601 @ 0x00614a60 ?currentObject@aSystem@@QAEPAVaObject@@XZ (aSystem::currentObject)
  aObject* currentObject() { return currentObjectValue; }
  // MCX.EXE 2.99.7.2601 @ 0x006147c0 ?window@aSystem@@QAEPAUHWND__@@XZ (aSystem::window): the window's handle
  // (FIX (A): whether the display layer's window is there).
  bool window() { return windowMade; }

  // MCX.EXE 2.99.7.2601 @ 0x006147f0 ?addCallback@aSystem@@QAEJPAVaCallback@@@Z (aSystem::addCallback)
  int32_t addCallback(aCallback* callback);
  // MCX.EXE 2.99.7.2601 @ 0x00614840 ?removeCallback@aSystem@@QAEJPAVaCallback@@@Z (aSystem::removeCallback)
  int32_t removeCallback(aCallback* callback);

  // MCX.EXE 2.99.7.2601 @ 0x00615530 ?AddTimer@aSystem@@QAEJPAVaObject@@FJJJH@Z (aSystem::AddTimer)
  int32_t AddTimer(aObject* object, int16_t id, int32_t interval, int32_t eventType, int32_t param,
                   int32_t scenarioTimed);
  // MCX.EXE 2.99.7.2601 @ 0x00615590 ?AddUniqueTimer@aSystem@@QAEJPAVaObject@@FJJJH@Z (aSystem::AddUniqueTimer)
  int32_t AddUniqueTimer(aObject* object, int16_t id, int32_t interval, int32_t eventType, int32_t param,
                         int32_t scenarioTimed);
  // MCX.EXE 2.99.7.2601 @ 0x006155f0 ?RemoveTimer@aSystem@@QAEXPAVaObject@@F@Z (aSystem::RemoveTimer)
  void RemoveTimer(aObject* object, int16_t id);
  // MCX.EXE 2.99.7.2601 @ 0x00615640 ?RemoveTimers@aSystem@@QAEXPAVaObject@@@Z (aSystem::RemoveTimers)
  void RemoveTimers(aObject* object);

  // MCX.EXE 2.99.7.2601 @ 0x00614a70 ?tweakDDPalette@aSystem@@QAEHHHPAUVFX_RGB@@H@Z (aSystem::tweakDDPalette)
  int32_t tweakDDPalette(int32_t first, int32_t count, const uint8_t* rgb, int32_t sixBit);
  // MCX.EXE 2.99.7.2601 @ 0x00614d60 ?gammaCorrectCurrentPalette@aSystem@@QAEXXZ (aSystem::gammaCorrectCurrentPalette)
  void gammaCorrectCurrentPalette();
  // MCX.EXE 2.99.7.2601 @ 0x00614da0 ?gammaCorrectCurrentPalette@aSystem@@QAEXJ@Z (aSystem::gammaCorrectCurrentPalette)
  void gammaCorrectCurrentPalette(int32_t level);
  // MCX.EXE 2.99.7.2601 @ 0x00614f90 ?fadeDownCurrentPalette@aSystem@@QAEXXZ (aSystem::fadeDownCurrentPalette)
  void fadeDownCurrentPalette();
  // MCX.EXE 2.99.7.2601 @ 0x006151c0 ?activatePalette@aSystem@@QAEXPAEHH@Z (aSystem::activatePalette)
  void activatePalette(const uint8_t* rgb, int32_t first, int32_t count);
  // MCX.EXE 2.99.7.2601 @ 0x00615400 ?activatePaletteFromGIF@aSystem@@QAEXPAD@Z (aSystem::activatePaletteFromGIF)
  void activatePaletteFromGIF(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00615240 ?activatePaletteFromTGA@aSystem@@QAEXPAD@Z (aSystem::activatePaletteFromTGA)
  void activatePaletteFromTGA(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00614390 ?startSmackerMovie@aSystem@@QAEJPADKPAVaObject@@H@Z (aSystem::startSmackerMovie)
  int32_t startSmackerMovie(const char* name, uint32_t flags, aObject* window, int32_t fullScreen);
  // MCX.EXE 2.99.7.2601 @ 0x00615510 ?activateSmackerPalette@aSystem@@QAEXPAE@Z (aSystem::activateSmackerPalette)
  void activateSmackerPalette(const uint8_t* rgb) { tweakDDPalette(0, 0x100, rgb, 0); }
};

// MCX.EXE 2.99.7.2601 @ 0x007aae80 ?application@@3PAVaSystem@@A
extern aSystem* application;

struct ShellState {
  int32_t displayWidth = 0;          // 0x007a9e70
  int32_t displayHeight = 0;         // 0x007aa920
  int32_t gFullScreen = 0;           // 0x007ab0e4
  int32_t displayMode = 0;           // 0x007ab1d8
  int32_t gOutputReady = 0;          // 0x007ab108
  int32_t gWidth = 0x280;            // 0x00789f70
  int32_t gHeight = 0x1e0;           // 0x00789f74
  int32_t gBitDepth = 8;             // 0x00789f78
  int32_t gBackbuffers = 0;          // 0x007ab0d4
  int32_t gWinWidth = 0;             // 0x007aaee8
  int32_t gWinHeight = 0;            // 0x007a9f04
  int32_t applicationActive = -1;    // 0x00789f7c
  int32_t allowMagicWindowSwitching = -1;  // 0x0078a08c
  int32_t savedPosition = 0;         // 0x007ab110
  uint8_t* offScreenPointer = nullptr;  // 0x007ab104
  // FIX (A): docs/fixes.md (ShellState).
  uint8_t* primaryPointer = nullptr;
  // LogicalPalette 0x007aa3c4
  // DIB colors 0x007a9fb8
  uint8_t paletteEntries[256 * 4] = {};
  uint8_t dibColors[256 * 4] = {};
  int32_t lockActive = 0;            // 0x007ab11c
  int32_t agLocked = 0;              // 0x007bbbb8
  int32_t inMouseCritSec = 0;        // 0x007bbbb0
  int32_t takeScreenShot = 0;        // 0x007ab124
  int32_t shotNum = 0;               // 0x007bbbc4
  char gifName[80] = {};             // 0x007bbaac
  int32_t keepScreenBlack = 0;       // 0x007bbbcc
  int32_t andyFramerate = 0;         // 0x007bbba4
  float frameRateArray[0x200] = {};  // 0x007ab2a8
  uint32_t frPointer = 0;            // 0x007bbba8
  float frameRate = 0;               // 0x007a9f08
  float frameLength = 0.05f;         // 0x00794730
  int32_t lockFrameRate = 0;         // 0x007ab118
  uint64_t countsPerSecond = 0;      // 0x007aa7c8
  uint64_t startTime = 0;            // 0x007aaee0
  uint64_t stopTime = 0;             // 0x007a9e68
  uint64_t prevStart = 0;            // 0x007ab0d8
  int32_t movieOver = 0;             // 0x007ab294
  int32_t escapedSmackerMovie = 0;   // 0x007ab204
  int32_t globalGameSegment = 0;     // 0x007ab15c
  char* startupPakFile = nullptr;    // 0x007ab210
  // processor 0x007ab10c
  int32_t processor = 0;  // FIX (A): docs/fixes.md (ShellState).
  // the palette activatePalette holds 0x007ab1ec, 0x007ab1f0, 0x007ab1f4
  uint8_t* paletteRgb = nullptr;
  int32_t globalEntries = 0;
  int32_t globalFirst = 0;
  uint32_t scrollWait = 0;           // 0x007ab12c
};
extern ShellState shell;

// MCX.EXE 2.99.7.2601 @ 0x00789f8c ?GammaColorTranslation@@3PAEA
extern const uint8_t GammaColorTranslation[256];

extern char savePath[80];       // 0x007aa828
extern char directXPath[80];    // 0x007aaf90
extern char terrainPath[80];    // 0x007aa8d0
extern char artPath[80];        // 0x007ab080
extern char fontPath[80];
extern char soundPath[80];
extern char spritePath[80];     // 0x007aada0
// profilePath 0x007aae88
extern char profilePath[80];
extern char warriorPath[80];    // 0x007aa924
extern char saveTempPath[80];  // 0x0079451c
extern char CDspritePath[80];   // 0x007aa878
extern char interfacePath[80];
extern char paletteName[80];
extern char appName[80];        // 0x007aa9a0
extern char WindowTitle[80];    // 0x007f050c
extern UserHeap* guiHeap;       // 0x007aae78
extern uint32_t systemHeapSize; // 0x00789f84
extern uint32_t guiHeapSize;    // 0x00789f88
extern PacketFile* artFile;     // 0x007ab20c
extern uint32_t memoryTotalPhys;  // 0x007ab1e4 memoryStatus->dwTotalPhys (+0x8)
extern int32_t force32MB;         // 0x0080a870
extern int32_t force16MB;         // 0x0080a874

// MCX.EXE 2.99.7.2601 @ 0x006106a0 ?StartMultiplayerGame@@YAHPAD@Z (StartMultiplayerGame)
int32_t StartMultiplayerGame(char* name);

// MCX.EXE 2.99.7.2601 @ 0x00808634 (globalLogPtr, read by UpdateDisplay): true while Logistics exists. FIX (A): docs/fixes.md (GameHooks).
bool logisticsIsUp();

struct GameHooks {
  void (*systemInit)() = nullptr;  // stands for systemInit 0x007590d0
  int32_t (*userInit)() = nullptr;  // stands for userInit 0x0075a470
  void (*userDestroy)() = nullptr;  // stands for userDestroy 0x0075a880
  // test seam: StartMultiplayerGame 0x006106a0
  int32_t (*startMultiplayerGame)(char* address) = StartMultiplayerGame;
  // globalLogPtr 0x00808634
  bool (*logisticsUp)() = logisticsIsUp;  // globalLogPtr != 0
  // _time 0x00760435 at 0x00610c7d
  uint32_t (*startSeed)() = nullptr;
};
extern GameHooks gameHooks;

// MCX.EXE 2.99.7.2601 @ 0x0075f760 _WinMain@16 (WinMain)
// FIX (A): docs/fixes.md (GameHooks).
int WinMain(char* commandLine);
// MCX.EXE 2.99.7.2601 @ 0x00610be0 ?RealWinMain@@YAHPAUHINSTANCE__@@0PADH@Z (RealWinMain)
int RealWinMain(void* instance, void* previous, char* commandLine, int show);
// MCX.EXE 2.99.7.2601 @ 0x00610940 ?ParseCommandLine@@YAXPAD@Z (ParseCommandLine)
void ParseCommandLine(char* commandLine);
// MCX.EXE 2.99.7.2601 @ 0x00612080 ?WndProc@@YGJPAUHWND__@@IIJ@Z (WndProc)
intptr_t WndProc(uint32_t message, uintptr_t wParam, intptr_t lParam);
// MCX.EXE 2.99.7.2601 @ 0x006125d0 ?InitWindowMode@@YAXXZ (InitWindowMode)
void InitWindowMode();
// MCX.EXE 2.99.7.2601 @ 0x00612710 ?InitFullScreen@@YAXXZ (InitFullScreen)
void InitFullScreen();
// MCX.EXE 2.99.7.2601 @ 0x00610450 ?aLockScreen@@YAJXZ (aLockScreen)
int32_t aLockScreen();
// MCX.EXE 2.99.7.2601 @ 0x00610530 ?aUnlockScreen@@YAJXZ (aUnlockScreen)
int32_t aUnlockScreen();
// MCX.EXE 2.99.7.2601 @ 0x0061e2e0 ?UpdateDisplay@@YAJHHJHJ@Z (UpdateDisplay)
int32_t UpdateDisplay(int32_t screenShot, int32_t noise, int32_t noiseOdds, int32_t connecting, int32_t connectTime);
// FIX (A): docs/fixes.md (aSystem::run): UpdateDisplay's noise rolls (0x61e522, 0x61e567) made once per step by StepNoise, drawn from what it kept.
void StepNoise(int32_t noise, int32_t noiseOdds);
int32_t UpdateDisplayKeptNoise(int32_t screenShot, int32_t noise, int32_t noiseOdds);
// MCX.EXE 2.99.7.2601 @ 0x0061e080 ?blankScreen@@YAXXZ (blankScreen)
void blankScreen();
// MCX.EXE 2.99.7.2601 @ 0x0061f2f0 ?LockScreen@@YAHXZ (LockScreen)
int32_t LockScreen();
// MCX.EXE 2.99.7.2601 @ 0x0061f3f0 ?UnLockScreen@@YAXXZ (UnLockScreen)
void UnLockScreen();

// MCX.EXE 2.99.7.2601 @ 0x00610070 ?createDIBSection@@YAJJJAAPAUtagBITMAPINFO@@AAPAUHBITMAP__@@AAPAE@Z (createDIBSection)
// FIX (A): docs/fixes.md (GameHooks).
int32_t createDIBSection(int32_t width, int32_t height, gdi::BitmapInfo*& info, gdi::Bitmap*& bitmap, uint8_t*& bits);
// MCX.EXE 2.99.7.2601 @ 0x00610140 ?CreatePaletteFromGIF@@YAPAUHPALETTE__@@PAD@Z (CreatePaletteFromGIF)
gdi::Palette* CreatePaletteFromGIF(const char* name);
// MCX.EXE 2.99.7.2601 @ 0x006102f0 ?CreatePaletteFromRAM@@YAPAUHPALETTE__@@PAX@Z (CreatePaletteFromRAM)
gdi::Palette* CreatePaletteFromRAM(const void* colors);
// MCX.EXE 2.99.7.2601 @ 0x00610380 ?CreateSmackPaletteFromRAM@@YAPAUHPALETTE__@@PAX@Z (CreateSmackPaletteFromRAM)
gdi::Palette* CreateSmackPaletteFromRAM(const void* colors);
// MCX.EXE 2.99.7.2601 @ 0x00612a60 ?GetPaletteFromArt@@YAPAUVFX_RGB@@PAD@Z (GetPaletteFromArt)
VFX_RGB* GetPaletteFromArt(const char* name);
// MCX.EXE 2.99.7.2601 @ 0x00610b30 ?parseCommandLine@@YAJPADJ0J@Z (parseCommandLine)
int32_t parseCommandLine(const char* line, int32_t index, char* word, int32_t size);

struct ScrollHooks {
  Camera* (*mainCamera)() = nullptr;  // inline in 0x00611cd0 (ScrollScreen)
  vector_2d* (*viewPoint)(Camera* camera) = nullptr;  // inline in 0x00611cd0 (ScrollScreen)
};
extern ScrollHooks scrollHooks;
// MCX.EXE 2.99.7.2601 @ 0x00611cd0 ?ScrollScreen@@YAXXZ (ScrollScreen)
void ScrollScreen();

// MouseCritSec 0x007bbb88
std::recursive_mutex& mouseCritSec();

// MCX.EXE 2.99.7.2601 @ 0x00644b80 ?RollDice@@YAHJ@Z (RollDice)
int32_t RollDice(int32_t percent);
// MCX.EXE 2.99.7.2601 @ 0x006440b0 ?GeneralMsg@@YAXPAD@Z (GeneralMsg)
void GeneralMsg(const char* message);
// MCX.EXE 2.99.7.2601 @ 0x006440d0 ?FatalMsg@@YAXPAD@Z (FatalMsg)
void FatalMsg(const char* message);
extern uint8_t* connectShape;  // 0x0080943c
class Font;
extern Font* lineFont;         // 0x007aa824

// FIX (A): docs/fixes.md (screenFrame).
PANE* screenFrame();

class aButton;

class aHolderObject : public aObject {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x00616180 ?init@aHolderObject@@UAEJJJJJPAD@Z (aHolderObject::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006162c0 ?destroy@aHolderObject@@UAEXXZ (aHolderObject::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006162e0 ?display@aHolderObject@@UAEXXZ (aHolderObject::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x00616330 ?resize@aHolderObject@@UAEXJJ@Z (aHolderObject::resize)
  void resize(int32_t w, int32_t h) override;
  // MCX.EXE 2.99.7.2601 @ 0x0061d6d0 ?removeChild@aHolderObject@@UAEXPAVaObject@@@Z (aHolderObject::removeChild)
  void removeChild(aObject* child) override;
  // MCX.EXE 2.99.7.2601 @ 0x0061d6b0 ?drawFramed@aHolderObject@@UAEXHH@Z (aHolderObject::drawFramed)
  void drawFramed(int32_t, int32_t) override {}
  using aObject::drawBox;
  // MCX.EXE 2.99.7.2601 @ 0x0061d6c0 ?drawBox@aHolderObject@@UAEXEJJJJ@Z (aHolderObject::drawBox)
  void drawBox(uint8_t, int32_t, int32_t, int32_t, int32_t) override {}

  // MCX.EXE 2.99.7.2601 @ 0x006165f0 ?SetTiled@aHolderObject@@UAEXH@Z (aHolderObject::SetTiled)
  virtual void SetTiled(int32_t on);
  // MCX.EXE 2.99.7.2601 @ 0x0061d710 ?GetTiled@aHolderObject@@UAEHXZ (aHolderObject::GetTiled)
  virtual int32_t GetTiled() { return tiled; }
  // MCX.EXE 2.99.7.2601 @ 0x006163c0 ?Retile@aHolderObject@@UAEXXZ (aHolderObject::Retile)
  virtual void Retile();
  // MCX.EXE 2.99.7.2601 @ 0x0061d720 ?SetVertical@aHolderObject@@UAEXH@Z (aHolderObject::SetVertical)
  virtual void SetVertical(int32_t on) {
    vertical = on;
    Retile();
  }
  // MCX.EXE 2.99.7.2601 @ 0x0061d740 ?GetVertical@aHolderObject@@UAEHXZ (aHolderObject::GetVertical)
  virtual int32_t GetVertical() { return vertical; }
  // MCX.EXE 2.99.7.2601 @ 0x006164e0 ?AddPane@aHolderObject@@UAEXPAVaObject@@@Z (aHolderObject::AddPane)
  virtual void AddPane(aObject* pane);
  // MCX.EXE 2.99.7.2601 @ 0x00616550 ?RemovePane@aHolderObject@@UAEXPAVaObject@@@Z (aHolderObject::RemovePane)
  virtual void RemovePane(aObject* pane);
  // MCX.EXE 2.99.7.2601 @ 0x0061d750 ?GetPane@aHolderObject@@UAEPAVaObject@@D@Z (aHolderObject::GetPane)
  virtual aObject* GetPane(int8_t which) { return which >= 0 && which < 2 ? panes[which] : nullptr; }
  // MCX.EXE 2.99.7.2601 @ 0x0061d780 ?GetActivePane@aHolderObject@@UAEPAVaObject@@XZ (aHolderObject::GetActivePane)
  virtual aObject* GetActivePane();
  // MCX.EXE 2.99.7.2601 @ 0x0061d7a0 ?GetInactivePane@aHolderObject@@UAEPAVaObject@@XZ
  virtual aObject* GetInactivePane();
  // MCX.EXE 2.99.7.2601 @ 0x0061d7c0 ?GetActivePaneNumber@aHolderObject@@UAEDXZ (aHolderObject::GetActivePaneNumber)
  virtual int8_t GetActivePaneNumber() { return activePane; }
  // MCX.EXE 2.99.7.2601 @ 0x006165c0 ?SetActivePane@aHolderObject@@UAEXPAVaObject@@@Z (aHolderObject::SetActivePane)
  virtual void SetActivePane(aObject* pane) { activePane = pane == panes[1] ? 1 : 0; }
  // MCX.EXE 2.99.7.2601 @ 0x0061d7d0 ?SetActivePaneNumber@aHolderObject@@UAEXD@Z
  virtual void SetActivePaneNumber(int8_t which);

  aObject* panes[2] = {};   // +0x4ac
  int32_t tiled = 0;        // +0x4b4
  int8_t activePane = 0;    // +0x4b8
  int32_t vertical = 0;     // +0x4bc
};

// vtable 0x0077b03c
class aMessageBox : public aObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4b0); }
  aMessageBox() = default;
  // MCX.EXE 2.99.7.2601 @ 0x00611790 ??_EaMessageBox@@UAEPAXI@Z (aMessageBox::`vector_deleting_destructor')
  ~aMessageBox() override = default;
  using aObject::init;
  // MCX.EXE 2.99.7.2601 @ 0x00616660 ?init@aMessageBox@@QAEJPAD@Z (aMessageBox::init)
  int32_t init(const char* text);
  // MCX.EXE 2.99.7.2601 @ 0x00616820 ?destroy@aMessageBox@@UAEXXZ (aMessageBox::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x0061ded0 ?handleEvent@aMessageBox@@UAEXPAVaEvent@@@Z (aMessageBox::handleEvent)
  void handleEvent(aEvent* event) override;

  aButton* button = nullptr;  // +0x4ac
};
