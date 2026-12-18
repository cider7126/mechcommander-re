#include "Smacker/smacker.h"
#include "crt/atol.h"
#include "gui/asystem.h"

#include "Object/cmponent.h"
#include "iface/iface.h"
#include "gui/awindow.h"

#include "gui/abutton.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/atimer.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <new>

#include "Camera/camera.h"
#include "Camera/viewwin.h"
#include "Lib/ffile.h"
#include "mission/mission.h"
#include "Color/Color.h"
#include "GameOS/soundrenderer.h"
#include "Engine/font.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Lib/cvmath.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "Vfx/canvas.h"
#include "Vfx/sprites.h"
#include "crt/ftol.h"
#include "crt/rand.h"
#include "crt/strcmpi.h"
#include "logistics/misslog.h"
#include "gui/events.h"
#include "gui/gdi.h"
#include "gui/instance.h"
#include "gui/mouse.h"
#include "gui/winput.h"
#include "main.h"
#include "mission/scenario.h"
#include "Lib/Inifile.h"
#include "LinkUp/dplay.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/sessionmanager.h"
#include "network/multplyr.h"

aSystem* application = nullptr;
ShellState shell;
GameHooks gameHooks;
Font* lineFont = nullptr;  // 0x007aa824

const uint8_t GammaColorTranslation[256] = {
    0x00, 0x06, 0x0a, 0x0d, 0x10, 0x13, 0x15, 0x17, 0x19, 0x1b, 0x1d, 0x1f, 0x21, 0x23, 0x25, 0x27,
    0x28, 0x2a, 0x2c, 0x2d, 0x2f, 0x30, 0x32, 0x33, 0x35, 0x36, 0x38, 0x39, 0x3a, 0x3c, 0x3d, 0x3f,
    0x40, 0x41, 0x43, 0x44, 0x45, 0x46, 0x48, 0x49, 0x4a, 0x4b, 0x4d, 0x4e, 0x4f, 0x50, 0x51, 0x53,
    0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f, 0x60, 0x61, 0x62, 0x63, 0x64,
    0x65, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f, 0x70, 0x71, 0x72, 0x73, 0x74, 0x75,
    0x76, 0x77, 0x78, 0x79, 0x7a, 0x7b, 0x7c, 0x7d, 0x7d, 0x7e, 0x7f, 0x80, 0x81, 0x82, 0x83, 0x84,
    0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f, 0x90, 0x91, 0x92, 0x92,
    0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f, 0x9f, 0xa0,
    0xa1, 0xa2, 0xa3, 0xa4, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xad,
    0xae, 0xaf, 0xb0, 0xb1, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xb9, 0xba,
    0xbb, 0xbc, 0xbc, 0xbd, 0xbe, 0xbf, 0xc0, 0xc0, 0xc1, 0xc2, 0xc3, 0xc3, 0xc4, 0xc5, 0xc6, 0xc6,
    0xc7, 0xc8, 0xc9, 0xc9, 0xca, 0xcb, 0xcc, 0xcc, 0xcd, 0xce, 0xcf, 0xcf, 0xd0, 0xd1, 0xd2, 0xd2,
    0xd3, 0xd4, 0xd5, 0xd5, 0xd6, 0xd7, 0xd7, 0xd8, 0xd9, 0xda, 0xda, 0xdb, 0xdc, 0xdc, 0xdd, 0xde,
    0xdf, 0xdf, 0xe0, 0xe1, 0xe1, 0xe2, 0xe3, 0xe4, 0xe4, 0xe5, 0xe6, 0xe6, 0xe7, 0xe8, 0xe8, 0xe9,
    0xea, 0xeb, 0xeb, 0xec, 0xed, 0xed, 0xee, 0xef, 0xef, 0xf0, 0xf1, 0xf1, 0xf2, 0xf3, 0xf4, 0xf4,
    0xf5, 0xf6, 0xf6, 0xf7, 0xf8, 0xf8, 0xf9, 0xfa, 0xfa, 0xfb, 0xfc, 0xfc, 0xfd, 0xfe, 0xfe, 0xff,
};

char savePath[80];
char directXPath[80];
char terrainPath[80];
char artPath[80];
char soundPath[80];       // 0x007aafe0
char spritePath[80];
char profilePath[80] = "data\\missions\\profiles\\";
char warriorPath[80] = "data\\missions\\warriors\\";  // 0x007aa924
char saveTempPath[80] = "data\\save\\temp\\";  // 0x0079451c
char CDspritePath[80];
uint32_t memoryTotalPhys = 0x7fffffff;  // FIX (A): docs/fixes.md (memoryStatus).
int32_t force32MB = 0;
int32_t force16MB = 0;
char interfacePath[80];
char paletteName[80];
char appName[80];
char WindowTitle[80];
UserHeap* guiHeap = nullptr;
uint32_t systemHeapSize = 0x100000;
uint32_t guiHeapSize = 0x100000;
PacketFile* artFile = nullptr;

namespace {
void enterMouseCritSec() { mouseCritSec().lock(); }
void leaveMouseCritSec() { mouseCritSec().unlock(); }

// FIX (A): docs/fixes.md (asystem).
const uint8_t kStaticColors[20][3] = {
    {0, 0, 0},       {128, 0, 0},     {0, 128, 0},     {128, 128, 0},   {0, 0, 128},
    {128, 0, 128},   {0, 128, 128},   {192, 192, 192}, {192, 220, 192}, {166, 202, 240},
    {255, 251, 240}, {160, 160, 164}, {128, 128, 128}, {255, 0, 0},     {0, 255, 0},
    {255, 255, 0},   {0, 0, 255},     {255, 0, 255},   {0, 255, 255},   {255, 255, 255},
};

// LogicalPalette 0x007aa3c4
// DIB colors 0x007a9fb8
void setScreenColor(int32_t i, uint8_t r, uint8_t g, uint8_t b) {
  uint8_t* e = shell.paletteEntries + i * 4;
  e[0] = r, e[1] = g, e[2] = b;
  uint8_t* d = shell.dibColors + i * 4;
  d[0] = b, d[1] = g, d[2] = r;
}

// FIX (A): docs/fixes.md (from).
void showScreenColors() {}

void setPath(char* to, const char* from) { std::strcpy(to, from); }


// FIX (A): docs/fixes.md (tgaColorMap).
void tgaColorMap(const uint8_t* tga, uint32_t size, VFX_RGB* rgb) {
  const auto at = [&](uint32_t i) -> uint8_t { return i < size ? tga[i] : 0; };
  for (uint32_t i = 0; i < 0x100; ++i) {
    rgb[i].r = uint8_t(at(0x14 + i * 3) >> 2);
    rgb[i].g = uint8_t(at(0x13 + i * 3) >> 2);
    rgb[i].b = uint8_t(at(0x12 + i * 3) >> 2);
  }
}

}

// MCX.EXE 2.99.7.2601 @ 0x006440d0 ?FatalMsg@@YAXPAD@Z (FatalMsg)
void FatalMsg(const char* message) { Fatal(0xffffffff, message, nullptr); }

// MCX.EXE 2.99.7.2601 @ 0x006440b0 ?GeneralMsg@@YAXPAD@Z (GeneralMsg)
void GeneralMsg(const char* message) { FatalMsg(message); }

// MCX.EXE 2.99.7.2601 @ 0x0075f760 _WinMain@16 (WinMain)
// FIX (A): docs/fixes.md (WinMain).
// FatalShutDown 0x0075e750
int WinMain(char* commandLine) { return RealWinMain(nullptr, nullptr, commandLine, 1); }

HeapList* globalHeapList = nullptr;  // 0x007d8fb0

// MCX.EXE 2.99.7.2601 @ 0x00610be0 ?RealWinMain@@YAHPAUHINSTANCE__@@0PADH@Z (RealWinMain)
int RealWinMain(void* instance, void* previous, char* commandLine, int show) {
  // FIX (A): docs/fixes.md (RealWinMain).
  crt_srand(gameHooks.startSeed ? gameHooks.startSeed() : uint32_t(std::time(nullptr)));  // FIX (A): docs/fixes.md (GameHooks)
  if (previous) GeneralMsg("An instance of this application is already running.");
  globalHeapList = new HeapList;
  setPath(savePath, "c:\\Program Files\\Honor Bound\\");
  setPath(directXPath, "\\honorb\\directx\\");
  setPath(terrainPath, "data\\terrain\\");
  setPath(palettePath, "data\\palette\\");
  setPath(artPath, "data\\art\\");
  setPath(fontPath, "data\\fonts\\");
  setPath(soundPath, "data\\sound\\");
  setPath(spritePath, "data\\sprites\\");
  setPath(interfacePath, "data\\iface\\");
  setPath(paletteName, "palette.gif");
  application = new aSystem;
  events.oldMouseY = -1;
  events.oldMouseX = -1;
  events.rightMouseButtonDown = 0;
  events.leftMouseButtonDown = 0;
  if (application->start(instance, nullptr, commandLine, show, GAME_SCREEN_WIDTH, GAME_SCREEN_HEIGHT) != 0)
    return -4;
  application->run();
  application->stop();
  if (HeapList* list = globalHeapList) {
    for (auto& record : list->heapRecords) record = nullptr;
    delete list;
  }
  delete application;
  application = nullptr;
  return 0;
}

namespace {
int16_t escapeKey() { return multiPlayerHooks.asyncKeyState ? multiPlayerHooks.asyncKeyState(0x1b) : 0; }
// [[MPlayer +0x04] +0xc8] +0x5d8: the local player's number.
// FIX (A): docs/fixes.md (StartMultiplayerGame): no manager or local player: -1, not yet (the original reads through 0).
int32_t localPlayerNumber() {
  auto* manager = static_cast<SessionManager*>(static_cast<MultiPlayer*>(events.MPlayer)->sessionManager);
  return manager != nullptr && manager->localPlayer != nullptr ? manager->localPlayer->playerNumber : -1;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006106a0 ?StartMultiplayerGame@@YAHPAD@Z (StartMultiplayerGame)
// FIX (A): docs/fixes.md (StartMultiplayerGame): GetAsyncKeyState 0x0077a21c through multiPlayerHooks.asyncKeyState,
// Sleep 0x0077a094 through the display.
int32_t StartMultiplayerGame(char* name) {
  int32_t result = 0;  // ebx
  FullPathFileName path;
  FitIniFile file;
  escapeKey();  // 0x6106bd
  path.init(missionPath, name, "");
  if (file.open(path, READ, 0x32) != 0 || file.seekBlock("Multiplayer") != 0) return 0;
  uint32_t spins = 0;  // the argument's slot, [ebp+8]
  auto* player = new MultiPlayer;  // MultiPlayer::operator new 0x00604e40, size 0x2458
  if (player != nullptr) player->init();
  events.MPlayer = player;
  Assert(player != nullptr, 0, " Unable to create MultiPlayer object ", nullptr);
  const int32_t made = static_cast<MultiPlayer*>(events.MPlayer)->init(0x7d000, 0x100, 100);
  Assert(made == 0, 0, "could not initialize multiplayer", nullptr);
  auto* mp = static_cast<MultiPlayer*>(events.MPlayer);
  if (mp->init(&file) == DPERR_NOTLOBBIED) {  // vtable slot 0, 0x610795
    const int32_t wanted = mp->numPlayers();
    if (mp->isServer != 0) {
      mp->createSession(nullptr, nullptr, 6);
      while (mp->playersInSession() < wanted) {
        if (++spins % 0x32 == 0) {
          mp->processReceiveList();
          Assert((~uint8_t(escapeKey()) & 1) != 0, 0, "User exited", nullptr);  // the low bit, 0x610809
        }
      }
      Assert(mp->playersInSession() > 1, 0, "No other players joined in time.", nullptr);
    } else {
      int32_t joined;
      do {
        while (++spins % 0x32 != 0) {
        }
        Assert(((~uint32_t(uint16_t(escapeKey())) >> 0xf) & 1) != 0, 0, "User exited", nullptr);
        joined = mp->joinSession(nullptr, nullptr);
        Assert(joined != -2, uint32_t(joined), "Error joining session!", nullptr);
      } while (joined != 0);
    }
    result = -1;
  }
  ::display.sleep(200);  // 0x6108b3
  mp->processReceiveList();
  while (localPlayerNumber() < 0) {
    mp->processReceiveList();
    Assert(((~uint32_t(uint16_t(escapeKey())) >> 0xf) & 1) != 0, 0, "User exited", nullptr);
  }
  SendAndReceiveTestMessages();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x00610940 ?ParseCommandLine@@YAXPAD@Z (ParseCommandLine)
// FIX (A): docs/fixes.md (ParseCommandLine).
void ParseCommandLine(char* commandLine) {
  constexpr int kAddress = 30, kNetwork = 31, kCount = 32, kSlots = 33;
  intptr_t slot[kSlots] = {};
  const size_t length = std::strlen(commandLine);
  auto isWord = [&](intptr_t v) {
    const char* p = reinterpret_cast<const char*>(v);
    return p >= commandLine && p <= commandLine + length;
  };
  int32_t count = 0;
  int32_t at = 0;
  if (commandLine[0] != '\0') {
    do {
      // FIX (A): docs/fixes.md (ParseCommandLine).
      if (count < kSlots) slot[count] = reinterpret_cast<intptr_t>(commandLine + at);
      ++count;
      while (commandLine[at] != ' ' && commandLine[at] != '\0') ++at;
      while (commandLine[at] == ' ') commandLine[at++] = '\0';
    } while (commandLine[at] != '\0');
  }
  slot[kCount] = count;
  for (int32_t i = 0; i < slot[kCount]; ++i) {
    if (!isWord(slot[i])) break;  // FIX (A): docs/fixes.md (ParseCommandLine).
    const char* word = reinterpret_cast<const char*>(slot[i]);
    const bool hasNext = i + 1 < slot[kCount];
    const char* next = hasNext && isWord(slot[i + 1]) ? reinterpret_cast<const char*>(slot[i + 1]) : nullptr;
    if (hasNext && !next && (crt_strcmpi(word, "-mission") == 0 || std::strcmp(word, "+") == 0 ||
                             crt_strcmpi(word, "-load") == 0)) {
      break;  // FIX (A): docs/fixes.md (ParseCommandLine).
    }
    if (crt_strcmpi(word, "-mission") == 0) {
      if (hasNext) {
        shell.globalGameSegment = crtAtol(next);
        if (shell.globalGameSegment < 1 || shell.globalGameSegment > 99) shell.globalGameSegment = 0;
      }
      ++i;
    } else if (std::strcmp(word, "+") == 0) {
      if (hasNext) {
        shell.globalGameSegment = crtAtol(next);
        if (shell.globalGameSegment < 1 || shell.globalGameSegment > 50) shell.globalGameSegment = 0;
      }
      ++i;
    } else if (crt_strcmpi(word, "-network") == 0) {
      if (hasNext) {
        const intptr_t address = slot[i + 1];
        slot[kNetwork] = -1;
        slot[kAddress] = address;
      }
      ++i;
    } else if (crt_strcmpi(word, "-load") == 0) {
      if (hasNext) {
        shell.startupPakFile = new char[std::strlen(next) + 1];
        std::strcpy(shell.startupPakFile, next);
      }
      ++i;
    }
  }
  if (count > 0 && slot[kNetwork] != 0 && gameHooks.startMultiplayerGame)
    gameHooks.startMultiplayerGame(reinterpret_cast<char*>(slot[kAddress]));
}

// MCX.EXE 2.99.7.2601 @ 0x00612c10 ?start@aSystem@@QAEHPAX0PADHFF@Z (aSystem::start)
int32_t aSystem::start(void* instance, void*, char* commandLine, int32_t, int16_t width, int16_t height) {
  directDraw = primarySurface = false;
  windowMade = false;
  numCallbacks = 0;
  gamma = 0;
  smackerWindow = smackerMovie = nullptr;
  flipToGDIFlag = false;
  field4c8 = -1;
  char title[0xfe], unused[0xfe];
  cLoadString(instance, 0x284, title, sizeof title);
  cLoadString(instance, 0x283, title, sizeof title);
  cLoadString(instance, 0x280, unused, sizeof unused);
  cLoadString(instance, 0x281, unused, sizeof unused);
  cLoadString(instance, 0x282, unused, sizeof unused);
  std::snprintf(appName, sizeof appName, "%s", title);
  std::strcpy(WindowTitle, appName);
  screenOffsetXValue = screenOffsetYValue = 0;
  // FIX (A): docs/fixes.md (aSystem::start).
  if (!claimSingleInstance()) return -1;
  // FIX (A): docs/fixes.md (aSystem::start).
  shell.processor = 1;
  shell.displayWidth = width;
  shell.displayHeight = height;
  if (gameHooks.systemInit) gameHooks.systemInit();
  screenWidth = int16_t(shell.displayWidth);
  screenHeight = int16_t(shell.displayHeight);
  for (auto& c : callbacks) c = nullptr;
  systemHeap = new UserHeap;
  if (systemHeap->init(systemHeapSize, "SystemHeap") != 0) GeneralMsg("Unable to initialize system heap");
  systemHeap->mallocFatals = -1;
  guiHeap = new UserHeap;
  if (guiHeap->init(guiHeapSize, "GuiHeap") != 0) GeneralMsg("Unable to initialize GUI heap");
  guiHeap->mallocFatals = -1;
  ParseCommandLine(commandLine);
  if (!::display.open(appName, screenWidth, screenHeight, shell.gFullScreen != 0)) return -2;
  windowMade = true;
  loadGuiFonts();
  lineFont = new Font;
  lineFont->color = 0xf;
  lineFont->scale = 2.0f;
  lineFont->field14 = 0;
  lineFont->scaled = -1;
  for (auto& l : lineFont->letters) l = Font::NOT_LOOKED_UP;
  lineFont->init("font");
  gamePalette = new Palette;
  gamePalette->init();
  if (const uint32_t error = uint32_t(gamePalette->init("palette")))
    Fatal(error, " Unable to initialize game palette ", nullptr);
  InitAlphaLookup(reinterpret_cast<VFX_RGB*>(gamePalette->rgb));
  artFile = new PacketFile;
  Assert(artFile != nullptr, 0, "Not enough RAM for artFile (Something's way wrong...)", nullptr);
  {
    FullPathFileName path;
    path.init(artPath, "art", ".pak");
    if (artFile->open(path, READ, 50) != 0) Fatal(0, "Error opening art file", nullptr);
  }
  startupDirectDraw(screenWidth, screenHeight, 8);
  // FIX (A): docs/fixes.md (aSystem::start).
  mouse.cursorShapes = static_cast<uint8_t**>(systemHeap->malloc(uint32_t(0x80 * sizeof(uint8_t*))));
  for (int32_t i = 0; i < 0x80; ++i) mouse.cursorShapes[i] = nullptr;
  {
    FullPathFileName path;
    path.init(spritePath, "cursors", ".pak");
    auto* cursors = new PacketFile;
    if (cursors->open(path, READ, 50) != 0) {
      FullPathFileName cd;
      cd.init(CDspritePath, "cursors", ".pak");
      if (cursors->open(cd, READ, 50) != 0) Fatal(0, "Cannot find cursors.pak file", nullptr);
    }
    const int32_t count = cursors->getNumPackets();
    if (count > 0x7f) Fatal(-1, " Too Many cursor Shapes ", nullptr);
    for (int32_t i = 0; i < count; ++i) {
      cursors->seekPacket(i);
      const uint32_t size = cursors->getPacketSize();
      mouse.cursorShapes[i] = static_cast<uint8_t*>(systemHeap->malloc(size));
      if (!mouse.cursorShapes[i]) Fatal(-1, " no RAM for cursors ", nullptr);
      cursors->readPacket(i, mouse.cursorShapes[i]);
      sprites::registerTable(mouse.cursorShapes[i], size);
    }
    cursors->close();
    cursors->PacketFile::~PacketFile();
    File::operator delete(cursors);
  }
  winput::showCursor(false);
  if (::display.setCursorVisible) ::display.setCursorVisible(false);
  cursor = -1;
  MouseTimerInit();
  screenPort = new aPort;
  if (const int32_t error = screenPort->init(screenWidth, screenHeight)) Fatal(uint32_t(error), "Unable to create screenPort", nullptr);
  screenPort->bitmap()->buffer = nullptr;
  events.screenWindow = new aObject;
  events.screenWindow->init(0, 0, screenWidth, screenHeight, nullptr);
  events.screenWindow->setDepth(-100);
  events.screenWindow->field58 = 1;
  activatePaletteHook = [](const uint8_t* rgb, int32_t first, int32_t count) {
    if (application) application->activatePalette(rgb, first, count);
  };
  gamePalette->activate(0, 0);
  shell.countsPerSecond = ::display.frequency();
  UpdateDisplay(0, 0, 0, 0, 0);
  aUnlockScreen();
  timerManager = new aTimerManager;
  timerManager->Init();
  events.theInterface = new InterfaceObject;  // 0x613a95
  if (events.theInterface == nullptr) return 2;
  events.theInterface->init();  // 0x613ad6
  if (gameHooks.userInit && gameHooks.userInit() != 0) return -10;
  setScrollRect();
  fieldae0 = 0;
  SetCurrentCursor(0);
  showCursor(0);
  fieldae8 = 0xddac0000;
  events.mouseTrackerCallback = new aCallback;
  events.mouseTrackerCallback->setExec(CheckMouse);
  addCallback(events.mouseTrackerCallback);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00614490 ?run@aSystem@@QAEXXZ (aSystem::run)
void aSystem::run() {
  int32_t done = 0;
  for (int32_t i = 0; i < events.screenWindow->numberOfChildren(); ++i) events.screenWindow->child(i)->draw();
  UpdateDisplay(0, 0, 0, 0, 0);
  // FIX (A): docs/fixes.md (aSystem::run): the callbacks run in steps of exactly 1/30 s (1/15 s with lockFrameRate).
  int64_t owed = 0;
  bool first = true;
  for (;;) {
    shell.startTime = ::display.counter();
    const int32_t stepRate = shell.lockFrameRate != 0 ? 15 : 30;
    const int64_t stepCounts = int64_t(shell.countsPerSecond) / stepRate;
    const int64_t capCounts = int64_t(shell.countsPerSecond) / 4;
    if (first) owed = stepCounts;
    first = false;
    int64_t steps = 0;
    DisplayMessage msg;
    while (::display.peekMessage(&msg)) {
      if (msg.message == WM_QUIT) {
        done = -1;
        break;
      }
      winput::translate(msg);  // FIX (A): docs/fixes.md (aSystem::run).
      WndProc(msg.message, msg.wParam, msg.lParam);
    }
    if (shell.applicationActive == 0) {
      if (done == 0) {
        ::display.waitMessage();
      } else {
        if (smackerMovie)
          endMovie(smackerMovie);
        else if (smackerWindow)
          endMovie(smackerWindow);
        if (events.featureScreen) {
          events.screenWindow->removeChild(events.featureScreen);
          delete events.featureScreen;
          events.featureScreen = nullptr;
        }
      }
    } else {
      steps = stepCounts > 0 ? owed / stepCounts : 1;
      owed -= steps * stepCounts;
      for (int64_t step = 0; step < steps && !smackerMovie && !smackerWindow; ++step) {
        shell.frameLength = shell.lockFrameRate != 0 ? 0.06666667f : 0.033333335f;
        shell.frameRate = float(stepRate);
        for (int32_t n = numCallbacks, i = 0; n != 0; --n, ++i)
          if (callbacks[i]) callbacks[i]->exec();
        int32_t noise = 0, noiseOdds = 0;
        if (events.scenario) {
          noise = events.scenario->noise;
          noiseOdds = events.scenario->noiseOdds;
        }
        StepNoise(noise, noiseOdds);  // FIX (A): docs/fixes.md (aSystem::run).
      }
      int32_t noise = 0, noiseOdds = 0;
      if (events.scenario) {
        noise = events.scenario->noise;
        noiseOdds = events.scenario->noiseOdds;
      }
      UpdateDisplayKeptNoise(shell.takeScreenShot, noise, noiseOdds);  // 0x61e2e0
      shell.takeScreenShot = 0;
    }
    shell.stopTime = ::display.counter();
    shell.prevStart = shell.startTime;
    int64_t elapsed = int64_t(shell.stopTime - shell.startTime);
    if (shell.lockFrameRate != 0) {
      const double counted = elapsed == 0 ? double(9.99999975e-05f) : double(elapsed);  // 0x006146a7: C3, 0x77b188
      const float measured = float(counted / double(uint32_t(shell.countsPerSecond)));  // 0x006146c7: the low dword
      const int32_t ms = crt_ftol(67.0 - double(measured > 0.25f ? 0.25f : measured) * 1000.0);
      if (ms > 0) {
        ::display.sleep(uint32_t(ms));
        elapsed = stepCounts;
      }
    } else if (steps == 0 && shell.applicationActive != 0) {
      ::display.sleep(1);  // FIX (A): docs/fixes.md (aSystem::run): no spinning while no step is owed.
    }
    owed += elapsed < capCounts ? elapsed : capCounts;
    if (owed > capCounts) owed = capCounts;
    if (done != 0) return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00613b70 ?stop@aSystem@@QAEXXZ (aSystem::stop)
void aSystem::stop() {
  destroyAllFITFiles(saveTempPath);  // 0x00613b7e
  removeCallback(events.mouseTrackerCallback);
  freeCallback(events.mouseTrackerCallback);
  events.mouseTrackerCallback = nullptr;
  if (events.mission != nullptr && events.mission->resultsScreen != nullptr) {  // 0x613bb3 to 0x613be0
    aObject* const screen = events.mission->resultsScreen;
    screen->destroy();  // vtable +8
    delete screen;      // vtable +0 (1)
    events.mission->resultsScreen = nullptr;
  }
  if (gameHooks.userDestroy) gameHooks.userDestroy();
  if (events.MPlayer != nullptr) {  // 0x613be7: the vtable set, MultiPlayer::destroy, then delete
    deleteMultiPlayer(static_cast<MultiPlayer*>(events.MPlayer));
    events.MPlayer = nullptr;
  }
  MouseTimerKill();
  SoundRendererUninstall();
  winput::showCursor(true);
  if (::display.setCursorVisible) ::display.setCursorVisible(true);
  shutdownDirectDraw();
  // FIX (A): docs/fixes.md (aSystem::stop).
  setCurrentObject(nullptr);
  delete[] shell.startupPakFile;
  shell.startupPakFile = nullptr;
  if (events.theInterface != nullptr) {  // 0x613c4c
    events.theInterface->destroy();
    delete events.theInterface;  // guiHeap free 0x613c68
    events.theInterface = nullptr;
  }
  if (mainHolder != nullptr) {  // 0x613c73
    mainHolder->destroy();      // vtable +8
    delete mainHolder;          // vtable +0 (1)
    mainHolder = nullptr;
  }
  if (events.screenWindow) {
    events.screenWindow->destroy();
    if (events.screenWindow) delete events.screenWindow;
    events.screenWindow = nullptr;
  }
  activatePaletteHook = nullptr;
  if (gamePalette) {
    gamePalette->destroy();
    delete gamePalette;
    gamePalette = nullptr;
  }
  if (artFile) {
    artFile->close();
    artFile->PacketFile::~PacketFile();
    File::operator delete(artFile);
    artFile = nullptr;
  }
  freeGuiFonts();
  if (lineFont) {
    systemHeap->free(lineFont->data);
    lineFont->data = nullptr;
    for (auto& l : lineFont->letters) l = Font::NOT_LOOKED_UP;
    delete lineFont;
    lineFont = nullptr;
  }
  if (aTimerManager* m = timerManager) {
    m->destroy();
    aTimerManager::operator delete(m);
  }
  timerManager = nullptr;
  if (shell.paletteRgb) {  // FIX (A): docs/fixes.md (aSystem::stop).
    guiHeap->free(shell.paletteRgb);
    shell.paletteRgb = nullptr;
  }
  if (guiHeap) {
    guiHeap->destroy();
    delete guiHeap;
    guiHeap = nullptr;
  }
  if (mouse.cursorShapes) {  // FIX (A): docs/fixes.md (aSystem::stop).
    for (int32_t i = 0; i < 0x80; ++i)
      if (mouse.cursorShapes[i]) sprites::forgetTable(mouse.cursorShapes[i]);
    mouse.cursorShapes = nullptr;
  }
  if (systemHeap) {
    systemHeap->destroy();
    delete systemHeap;
    systemHeap = nullptr;
  }
  MasterComponentList = nullptr;  // FIX (A): docs/fixes.md (aSystem::stop).
  NumMasterComponents = 0;
  if (lzPacket.buffer != nullptr) {  // LZPacketBuffer, freed after systemHeap
    std::free(lzPacket.buffer);
    lzPacket.buffer = nullptr;
  }
  ::display.close();
  windowMade = false;
  releaseSingleInstance();  // FIX (A): docs/fixes.md (aSystem::stop).
}

// MCX.EXE 2.99.7.2601 @ 0x0060e400 ?setScrollRect@aSystem@@QAEXXZ (aSystem::setScrollRect)
void aSystem::setScrollRect() {
  scrollLeft = 1;
  scrollRight = width() - 4;
  scrollTop = 1;
  scrollBottom = height() - 4;
}

// MCX.EXE 2.99.7.2601 @ 0x00615690 ?SetCurrentCursor@aSystem@@QAEXW4CursorType@@@Z (aSystem::SetCurrentCursor)
void aSystem::SetCurrentCursor(int32_t type) {
  if (fieldae0 != 0) return;
  mouse.AG_mouseFrame = 0;
  cursorType = type;
  cursor = type;
  const bool hasInterface = events.theInterface != nullptr;
  if (type == 0xf) {
    if (hasInterface) cursor = events.theInterface->cursorBase + 0xf;  // +0x28
  } else if (type == 0x10) {
    if (hasInterface) cursor = events.theInterface->cursorBase + 0x2f;
  } else if (type == 0x11) {
    if (hasInterface) cursor = events.theInterface->cursorBase + 0x4f;
  } else if (type == 0x12) {
    cursor = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00615730 ?showCursor@aSystem@@QAEXH@Z (aSystem::showCursor)
void aSystem::showCursor(int32_t show) {
  if (show != 0) {
    fieldae0 = 0;
    SetCurrentCursor(0);
    return;
  }
  cursor = -1;
  fieldae0 = -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006148d0 ?setModalObject@aSystem@@QAEXPAVaObject@@@Z (aSystem::setModalObject)
void aSystem::setModalObject(aObject* object) {
  modalObjectValue = object;
  object->bringToFront(0);
}

// MCX.EXE 2.99.7.2601 @ 0x00614910 ?grab@aSystem@@QAEXPAVaObject@@@Z (aSystem::grab)
void aSystem::grab(aObject* object) {
  const bool ok = events.recordClicks == 0 || !eventHooks.isTacticalMapObject || !eventHooks.isTacticalMapObject(object);
  Assert(ok, 0, " Get Jon! Or save this for him!", nullptr);
  grabbedObjectValue = object;
  winput::setCapture(true);
  if (::display.captureMouse) ::display.captureMouse(true);
}

// MCX.EXE 2.99.7.2601 @ 0x00614970 ?setText@aSystem@@QAEXPAVaObject@@@Z (aSystem::setText)
void aSystem::setText(aObject* object) {
  if (textObjectValue) releaseText();
  textObjectValue = object;
  if (object) {
    aEvent e;
    e.clear();
    e.type = EVENT_TEXT_FOCUS;
    e.object = object;
    e.wParam = 7;
    object->handleEvent(&e);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006149e0 ?release@aSystem@@QAEXXZ (aSystem::release)
void aSystem::release() {
  grabbedObjectValue = nullptr;
  winput::setCapture(false);
  if (::display.captureMouse) ::display.captureMouse(false);
}

// MCX.EXE 2.99.7.2601 @ 0x006149f0 ?releaseText@aSystem@@QAEXXZ (aSystem::releaseText)
void aSystem::releaseText() {
  aObject* object = textObjectValue;
  if (!object) return;
  aEvent e;
  e.clear();
  e.type = EVENT_TEXT_FOCUS;
  e.wParam = 8;
  e.object = object;
  object->handleEvent(&e);
  textObjectValue = nullptr;
}

namespace {
struct TimerLock {
  TimerLock() {
    if (mouse.mouseThreadStarted != 0) mouseCritSec().lock();
  }
  ~TimerLock() {
    if (mouse.mouseThreadStarted != 0) mouseCritSec().unlock();
  }
};
}

// MCX.EXE 2.99.7.2601 @ 0x00615530 ?AddTimer@aSystem@@QAEJPAVaObject@@FJJJH@Z (aSystem::AddTimer)
int32_t aSystem::AddTimer(aObject* object, int16_t id, int32_t interval, int32_t eventType, int32_t param,
                          int32_t scenarioTimed) {
  TimerLock lock;
  return timerManager->AddTimer(object, id, uint32_t(interval), eventType, param, scenarioTimed);
}

// MCX.EXE 2.99.7.2601 @ 0x00615590 ?AddUniqueTimer@aSystem@@QAEJPAVaObject@@FJJJH@Z (aSystem::AddUniqueTimer)
int32_t aSystem::AddUniqueTimer(aObject* object, int16_t id, int32_t interval, int32_t eventType, int32_t param,
                                int32_t scenarioTimed) {
  TimerLock lock;
  return timerManager->AddUniqueTimer(object, id, uint32_t(interval), eventType, param, scenarioTimed);
}

// MCX.EXE 2.99.7.2601 @ 0x006155f0 ?RemoveTimer@aSystem@@QAEXPAVaObject@@F@Z (aSystem::RemoveTimer)
void aSystem::RemoveTimer(aObject* object, int16_t id) {
  if (!timerManager) return;
  TimerLock lock;
  timerManager->RemoveTimer(object, id);
}

// MCX.EXE 2.99.7.2601 @ 0x00615640 ?RemoveTimers@aSystem@@QAEXPAVaObject@@@Z (aSystem::RemoveTimers)
void aSystem::RemoveTimers(aObject* object) {
  if (!timerManager) return;
  TimerLock lock;
  timerManager->RemoveTimers(object);
}

// MCX.EXE 2.99.7.2601 @ 0x006147f0 ?addCallback@aSystem@@QAEJPAVaCallback@@@Z (aSystem::addCallback)
int32_t aSystem::addCallback(aCallback* callback) {
  if (numCallbacks + 1 == 99) return 3;
  if (!callback) return 2;
  callbacks[numCallbacks] = callback;
  ++numCallbacks;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00614840 ?removeCallback@aSystem@@QAEJPAVaCallback@@@Z (aSystem::removeCallback)
int32_t aSystem::removeCallback(aCallback* callback) {
  if (!callback) return 2;
  int32_t i = 0;
  while (i < numCallbacks && callbacks[i] != callback) ++i;
  if (i >= numCallbacks) return 1;
  for (; i < numCallbacks - 1; ++i) callbacks[i] = callbacks[i + 1];
  --numCallbacks;
  callbacks[numCallbacks] = nullptr;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00614390 ?startSmackerMovie@aSystem@@QAEJPADKPAVaObject@@H@Z (aSystem::startSmackerMovie)
int32_t aSystem::startSmackerMovie(const char* name, uint32_t flags, aObject* window, int32_t fullScreen) {
  Smack* movie = SmackOpen(name, flags, SMACKAUTOEXTRA);
  if (!movie) return -0x22222ffe;
  if (!window) {
    const int32_t w = int32_t(movie->Width);
    const int32_t h = int32_t(movie->Height);
    const int32_t screenW = width();
    const int32_t screenH = height();
    auto* made = new aSmackerWindow;
    window = made;
    const int32_t r = window->init(int32_t(uint32_t(screenW - w) >> 1), int32_t(uint32_t(screenH - h) >> 1), w,
                                   int32_t(movie->Height), "Movie Time");
    if (r != 0) return r;
  }
  smackWindowPointer = window;
  auto* movieWindow = static_cast<aSmackerWindow*>(window);
  const int32_t r = movieWindow->startSmackerMovie(movie, fullScreen);
  if (r != 0) return r;
  if (fullScreen != 0) smackerWindow = movieWindow;
  window->setDepth(100);
  events.screenWindow->addChild(window);
  window->draw();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00614a70 ?tweakDDPalette@aSystem@@QAEHHHPAUVFX_RGB@@H@Z (aSystem::tweakDDPalette)
int32_t aSystem::tweakDDPalette(int32_t first, int32_t count, const uint8_t* rgb, int32_t sixBit) {
  if (shell.gOutputReady == 0) return 0;
  if (smackerWindow == nullptr) {
    if (first < 10) {
      rgb += (10 - first) * 3;
      count = count - 10 + first;
      first = 10;
    }
    if (count + first > 0xf6) count = 0xf6 - first;
  }
  const int32_t end = count + first;
  for (int32_t i = first; i < end; ++i, rgb += 3) {
    uint8_t* c = palette + i * 3;
    for (int k = 0; k < 3; ++k) c[k] = sixBit ? uint8_t(rgb[k] << 2) : rgb[k];
    setScreenColor(i, c[0], c[1], c[2]);
  }
  if (gamma != 0) {
    for (int32_t i = first; i < end; ++i) {
      const uint8_t* c = palette + i * 3;
      setScreenColor(i, GammaColorTranslation[c[0]], GammaColorTranslation[c[1]], GammaColorTranslation[c[2]]);
    }
    if (gamma == 2) {
      for (int32_t i = first; i < end; ++i) {
        const uint8_t* e = shell.paletteEntries + i * 4;
        setScreenColor(i, GammaColorTranslation[e[0]], GammaColorTranslation[e[1]], GammaColorTranslation[e[2]]);
      }
    }
  }
  showScreenColors();
  return shell.gFullScreen == 0 ? -1 : 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00614d60 ?gammaCorrectCurrentPalette@aSystem@@QAEXXZ (aSystem::gammaCorrectCurrentPalette)
void aSystem::gammaCorrectCurrentPalette() {
  if (shell.gOutputReady == 0) return;
  if (++gamma > 3) gamma = 0;
  gammaCorrectCurrentPalette(gamma);
}

// MCX.EXE 2.99.7.2601 @ 0x00614da0 ?gammaCorrectCurrentPalette@aSystem@@QAEXJ@Z (aSystem::gammaCorrectCurrentPalette)
void aSystem::gammaCorrectCurrentPalette(int32_t level) {
  if (shell.gOutputReady == 0) return;
  gamma = level;
  for (int32_t i = 10; i < 0xf6; ++i) {
    const uint8_t* c = palette + i * 3;
    if (level == 0)
      setScreenColor(i, c[0], c[1], c[2]);
    else
      setScreenColor(i, GammaColorTranslation[c[0]], GammaColorTranslation[c[1]], GammaColorTranslation[c[2]]);
  }
  const int passes = level < 2 ? 0 : (level == 3 ? 2 : 1);  // 0x00614e3e: > 1, then == 3
  for (int pass = 0; pass < passes; ++pass) {
    for (int32_t i = 10; i < 0xf6; ++i) {
      const uint8_t* e = shell.paletteEntries + i * 4;
      setScreenColor(i, GammaColorTranslation[e[0]], GammaColorTranslation[e[1]], GammaColorTranslation[e[2]]);
    }
  }
  showScreenColors();
}

// MCX.EXE 2.99.7.2601 @ 0x00614f90 ?fadeDownCurrentPalette@aSystem@@QAEXXZ (aSystem::fadeDownCurrentPalette)
// FIX (A): docs/fixes.md (aSystem::fadeDownCurrentPalette).
void aSystem::fadeDownCurrentPalette() {
  if (shell.gOutputReady == 0 || palette[30] == 0) return;
  int32_t step = 1;
  int32_t total = 0;
  do {
    const uint64_t begin = ::display.counter();
    for (int32_t i = 10; i < 0xf6; ++i) {
      uint8_t* c = palette + i * 3;
      for (int k = 0; k < 3; ++k) c[k] = step < c[k] ? uint8_t(c[k] - step) : 0;
      setScreenColor(i, c[0], c[1], c[2]);
    }
    showScreenColors();
    if (shell.offScreenPointer)
      ::display.present(shell.offScreenPointer, shell.gWidth, shell.gHeight, shell.dibColors);
    total += step;
    const double perSecond =
        double(uint32_t(shell.countsPerSecond)) + double(uint32_t(shell.countsPerSecond >> 32)) * 4294967296.0;
    double elapsed;
    do {
      const uint64_t now = ::display.counter();
      const int32_t hi = int32_t(uint32_t(now >> 32) - uint32_t(begin >> 32));
      const int32_t lo = int32_t(uint32_t(now) - uint32_t(begin));
      elapsed = (double(hi) * 4294967296.0 + double(lo)) / perSecond;
    } while (elapsed < 0.00390625);
    step = crt_ftol(elapsed * 256.0);
  } while (total < 0x100);
}

// MCX.EXE 2.99.7.2601 @ 0x006151c0 ?activatePalette@aSystem@@QAEXPAEHH@Z (aSystem::activatePalette)
// FIX (A): docs/fixes.md (aSystem::activatePalette).
void aSystem::activatePalette(const uint8_t* rgb, int32_t first, int32_t count) {
  if (first != 0) {
    tweakDDPalette(first, count, rgb + first * 3, -1);
    return;
  }
  if (!shell.paletteRgb) shell.paletteRgb = static_cast<uint8_t*>(guiHeap->malloc(0x300));
  shell.globalEntries = count;
  shell.globalFirst = 0;
  uint32_t bytes = uint32_t(count * 3);
  if (bytes > 0x300) bytes = 0x300;
  std::memcpy(shell.paletteRgb, rgb, bytes);
}

// MCX.EXE 2.99.7.2601 @ 0x00615400 ?activatePaletteFromGIF@aSystem@@QAEXPAD@Z (aSystem::activatePaletteFromGIF)
void aSystem::activatePaletteFromGIF(const char* name) {
  File file;
  char path[128];
  std::snprintf(path, sizeof path, "%s%s", palettePath, name);
  if (!fileExists(path)) {
    std::strncpy(path, name, 0x7f);
    Assert(fileExists(path), 0, "Unable to find palette .gif", nullptr);
  }
  file.open(path, READ, 50);
  const uint32_t size = file.fileSize();
  Assert(size != 0, 0, "Error reading from palette gif", nullptr);
  auto* gif = static_cast<uint8_t*>(guiHeap->malloc(size));
  Assert(gif != nullptr, 0, "Error allocating memory for palette gif", nullptr);
  file.read(gif, size);
  file.close();
  uint8_t colors[0x300];
  VFX_GIF_palette(gif, colors, size);
  guiHeap->free(gif);
}

// MCX.EXE 2.99.7.2601 @ 0x00615240 ?activatePaletteFromTGA@aSystem@@QAEXPAD@Z (aSystem::activatePaletteFromTGA)
void aSystem::activatePaletteFromTGA(const char* name) {
  File file;
  char path[252];
  char message[256];
  // FIX (A): docs/fixes.md (aSystem::activatePaletteFromTGA).
  std::snprintf(path, sizeof path, "%s%s", artPath, name);
  if (file.open(path, READ, 50) != 0) {
    std::snprintf(path, sizeof path, "%s", name);
    if (file.open(path, READ, 50) != 0) {
      std::snprintf(message, sizeof message, "Error reading '%s'", path);
      GeneralMsg(message);
      return;
    }
  }
  const uint32_t size = file.fileSize();
  if (size == 0) {
    std::snprintf(message, sizeof message, "Error reading '%s'", path);
    GeneralMsg(message);
    return;
  }
  auto* tga = static_cast<uint8_t*>(guiHeap->malloc(size));
  if (!tga) return;
  file.read(tga, size);
  file.close();
  auto* rgb = static_cast<VFX_RGB*>(guiHeap->malloc(0x300));
  // FIX (A): docs/fixes.md (aSystem::activatePaletteFromTGA).
  if (!rgb) {
    guiHeap->free(tga);
    return;
  }
  tgaColorMap(tga, size, rgb);
  guiHeap->free(tga);
  activatePalette(reinterpret_cast<uint8_t*>(rgb), 0, 0x100);
  InitAlphaLookup(rgb);
  guiHeap->free(rgb);
}

// MCX.EXE 2.99.7.2601 @ 0x0060da40 (the thunk of Asystem.cpp's static initializers, each one a jmp to the next, then:)
// MCX.EXE 2.99.7.2601 @ 0x0060da50 (FUN_0060da50, Asystem.cpp line 239): prevDisplayMode (0x007aadf4) =
// displayMode 0x007ab1d8
// MCX.EXE 2.99.7.2601 @ 0x0060da70 (FUN_0060da70, line 547): prevStart = 0 (shell.prevStart's default).
// MCX.EXE 2.99.7.2601 @ 0x0060da90 (FUN_0060da90, line 548): startTime = 0 (shell.startTime's).
// MCX.EXE 2.99.7.2601 @ 0x0060dab0 (FUN_0060dab0, line 549): stopTime = 0 (shell.stopTime's).
// MCX.EXE 2.99.7.2601 @ 0x0060dad0 (FUN_0060dad0, line 550): routineStart (0x007aa3b8) = 0; nothing else uses it.
// MCX.EXE 2.99.7.2601 @ 0x0060daf0 (FUN_0060daf0, line 551): routineStop (0x007a9e78) = 0; nothing else uses it.
// MCX.EXE 2.99.7.2601 @ 0x0060db10 (FUN_0060db10, line 567): countsPerSecond = 0 (shell.countsPerSecond's).
// thunks 0x0060da60, 0x0060da80, 0x0060daa0, 0x0060dac0, 0x0060dae0, 0x0060db00


namespace {
void fillLogPalette(gdi::LogPalette* p, const uint8_t* rgb, int32_t shift) {
  p->palNumEntries = 0x100;
  p->palVersion = 0x300;
  for (int32_t i = 0; i < 0x100; ++i) {
    p->palPalEntry[i * 4] = uint8_t(rgb[i * 3] << shift);
    p->palPalEntry[i * 4 + 1] = uint8_t(rgb[i * 3 + 1] << shift);
    p->palPalEntry[i * 4 + 2] = uint8_t(rgb[i * 3 + 2] << shift);
    p->palPalEntry[i * 4 + 3] = 4;
  }
}

gdi::Palette* paletteFromColors(const void* colors, int32_t shift) {
  uint8_t rgb[0x300];
  std::memcpy(rgb, colors, sizeof rgb);
  auto* logical = static_cast<gdi::LogPalette*>(guiHeap->malloc(0x408));
  if (!logical) return nullptr;  // FIX (A): docs/fixes.md (Palette).
  fillLogPalette(logical, rgb, shift);
  gdi::Palette* palette = gdi::CreatePalette(logical);  // FIX (A): docs/fixes.md (Palette).
  guiHeap->free(logical);
  return palette;
}
}

// MCX.EXE 2.99.7.2601 @ 0x00610070 ?createDIBSection@@YAJJJAAPAUtagBITMAPINFO@@AAPAUHBITMAP__@@AAPAE@Z (createDIBSection)
int32_t createDIBSection(int32_t width, int32_t height, gdi::BitmapInfo*& info, gdi::Bitmap*& bitmap, uint8_t*& bits) {
  if (!info) info = static_cast<gdi::BitmapInfo*>(guiHeap->malloc(0x428));
  gdi::BitmapInfo* bmi = info;
  if (!bmi) return 3;
  for (int32_t i = 0; i < 0x100; ++i) {
    bmi->bmiColors[i * 2] = uint8_t(i);
    bmi->bmiColors[i * 2 + 1] = uint8_t(uint32_t(i) >> 8);
  }
  bmi->bmiHeader.biHeight = -height;
  bmi->bmiHeader.biSize = 0x28;
  bmi->bmiHeader.biWidth = width;
  bmi->bmiHeader.biPlanes = 1;
  bmi->bmiHeader.biBitCount = 8;
  bmi->bmiHeader.biCompression = 0;
  bmi->bmiHeader.biSizeImage = 0;
  bmi->bmiHeader.biXPelsPerMeter = 0;
  bmi->bmiHeader.biYPelsPerMeter = 0;
  bmi->bmiHeader.biClrUsed = 0;
  bmi->bmiHeader.biClrImportant = 0;
  // FIX (A): docs/fixes.md (createDIBSection).
  gdi::Bitmap* made = gdi::CreateDIBSection(bmi, &bits);
  bitmap = made;
  return made ? 0 : 2;
}

// MCX.EXE 2.99.7.2601 @ 0x00610140 ?CreatePaletteFromGIF@@YAPAUHPALETTE__@@PAD@Z (CreatePaletteFromGIF)
gdi::Palette* CreatePaletteFromGIF(const char* name) {
  File file;
  char path[128];
  char message[256];
  // FIX (A): docs/fixes.md (CreatePaletteFromGIF).
  std::snprintf(path, sizeof path, "%s%s", palettePath, name);
  if (fileExists(path) == 0) {
    std::snprintf(message, sizeof message, "Unable to find '%s'", path);
  } else {
    file.open(path, READ, 50);
    const uint32_t size = file.fileSize();
    if (size == 0) {
      std::snprintf(message, sizeof message, "Error reading from '%s'", path);
      GeneralMsg(message);
      return nullptr;
    }
    auto* gif = static_cast<uint8_t*>(guiHeap->malloc(size));
    if (gif) {
      file.read(gif, size);
      file.close();
      // FIX (A): docs/fixes.md (CreatePaletteFromGIF).
      uint8_t colors[0x300] = {};
      VFX_GIF_palette(gif, colors, size);
      guiHeap->free(gif);
      auto* logical = static_cast<gdi::LogPalette*>(guiHeap->malloc(0x408));
      if (!logical) return nullptr;  // FIX (A): docs/fixes.md (CreatePaletteFromGIF).
      fillLogPalette(logical, colors, 2);
      gdi::Palette* palette = gdi::CreatePalette(logical);  // FIX (A): docs/fixes.md (CreatePaletteFromGIF).
      guiHeap->free(logical);
      return palette;
    }
    std::snprintf(message, sizeof message, "Error allocating memory for '%s'", path);
  }
  GeneralMsg(message);
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006102f0 ?CreatePaletteFromRAM@@YAPAUHPALETTE__@@PAX@Z (CreatePaletteFromRAM)
gdi::Palette* CreatePaletteFromRAM(const void* colors) { return paletteFromColors(colors, 2); }

// MCX.EXE 2.99.7.2601 @ 0x00610380 ?CreateSmackPaletteFromRAM@@YAPAUHPALETTE__@@PAX@Z (CreateSmackPaletteFromRAM)
gdi::Palette* CreateSmackPaletteFromRAM(const void* colors) { return paletteFromColors(colors, 0); }

// MCX.EXE 2.99.7.2601 @ 0x00612a60 ?GetPaletteFromArt@@YAPAUVFX_RGB@@PAD@Z (GetPaletteFromArt)
VFX_RGB* GetPaletteFromArt(const char* name) {
  File file;
  char path[252];
  char message[256];
  std::snprintf(path, sizeof path, "%s%s", artPath, name);  // FIX (A): docs/fixes.md (GetPaletteFromArt).
  if (file.open(path, READ, 50) != 0) {
    std::snprintf(path, sizeof path, "%s", name);
    if (file.open(path, READ, 50) != 0) {
      std::snprintf(message, sizeof message, "Error reading '%s'", path);
      GeneralMsg(message);
      return nullptr;
    }
  }
  const uint32_t size = file.fileSize();
  if (size == 0) {
    std::snprintf(message, sizeof message, "Error reading '%s'", path);
    GeneralMsg(message);
    return nullptr;
  }
  auto* tga = static_cast<uint8_t*>(systemHeap->malloc(size));
  if (!tga) return nullptr;
  file.read(tga, size);
  file.close();
  auto* rgb = static_cast<VFX_RGB*>(systemHeap->malloc(0x300));
  if (rgb) tgaColorMap(tga, size, rgb);  // FIX (A): docs/fixes.md (GetPaletteFromArt).
  systemHeap->free(tga);
  return rgb;
}

// MCX.EXE 2.99.7.2601 @ 0x00610b30 ?parseCommandLine@@YAJPADJ0J@Z (parseCommandLine)
int32_t parseCommandLine(const char* line, int32_t index, char* word, int32_t size) {
  while (*line == ' ' || *line == '\t') ++line;
  if (index != 0) {
    uint32_t n = 0;
    do {
      if (*line == '\0') break;
      while (*line != ' ' && *line != '\t' && *line != '\0') ++line;
      ++n;
    } while (n != uint32_t(index));
  }
  if (*line == '\0') {
    *word = '\0';
    return 0;
  }
  while (*line == ' ' || *line == '\t') ++line;
  const char* end = line;
  while (*end != ' ' && *end != '\t' && *end != '\0') ++end;
  const int32_t count = int32_t(end - line);
  if (count < size) {
    std::strncpy(word, line, size_t(count));
    word[count] = '\0';
    return count;
  }
  *word = '\0';
  return -1;
}

ScrollHooks scrollHooks;

// MCX.EXE 2.99.7.2601 @ 0x00611cd0 ?ScrollScreen@@YAXXZ (ScrollScreen)
void ScrollScreen() {
  Camera* camera = nullptr;
  const int32_t left = application->scrollLeft, top = application->scrollTop;
  const int32_t right = application->scrollRight, bottom = application->scrollBottom;
  if (!events.theInterface) return;
  if (events.scenario && events.turn < 5) return;
  const InterfaceObject& in = *events.theInterface;
  int16_t speed = in.scrollSpeed;  // +0xaa
  if (scrollHooks.mainCamera) camera = scrollHooks.mainCamera();
  int32_t dx = 0, dy = 0;
  if (camera) {
    if (camera->cameraScale == 100) speed = int16_t(speed / 2);
    const float step = float(double(shell.frameLength) * double(14.999999f) * double(int32_t(speed)));
    const int32_t forward = crt_ftol(double(step)), back = crt_ftol(-double(step));
    bool move = true;
    if (in.viewDirection == -1) {
      int32_t x = 0, y = 0;
      winput::cursorPos(&x, &y);  // FIX (A): docs/fixes.md (ScrollScreen).
      if (left <= x && x < right && top <= y && y < bottom) {
        shell.scrollWait = 0;
        move = false;
      } else {
        if (shell.scrollWait == 0) {
          shell.scrollWait = ::display.tickCount();  // FIX (A): docs/fixes.md (ScrollScreen).
        } else if (uint32_t(int32_t(in.scrollStart)) + shell.scrollWait > ::display.tickCount()) {
          move = false;
        }
        if (move) {
          if (x < left)
            dx = back;
          else if (x > right)
            dx = forward;
          if (y < top)
            dy = back;
          else if (y > bottom)
            dy = forward;
        }
      }
    } else {
      switch (in.viewDirection) {
        case 0: dy = back; break;
        case 1: dx = forward, dy = back; break;
        case 2: dx = forward; break;
        case 3: dx = dy = forward; break;
        case 4: dy = forward; break;
        case 5: dx = back, dy = forward; break;
        case 6: dx = back; break;
        case 7: dx = dy = back; break;
        default: move = false; break;
      }
    }
    if (move && (dx != 0 || dy != 0)) {
      // FIX (A): docs/fixes.md (ScrollScreen).
      vector_2d* point = scrollHooks.viewPoint ? scrollHooks.viewPoint(camera) : nullptr;
      vector_3d world{};
      if (point) camera->inverseProject(*point, world);
      camera->scrollCamera(dx, dy);
      if (point) {
        const vector_3d at = camera->position;
        const double half = camera->cameraScale == 1 ? 0.5 : 1.0;
        const float y0 = float(double(world.y) - double(at.y));
        const float z0 = float(double(world.z) - double(at.z));
        const float a = float((double(world.x) - double(at.x)) * half);
        const float b = float(double(y0) * half);
        const double c = half * double(z0);
        point->x = float(double(b) * double(camera->projCos) + double(a) * double(camera->projCos) +
                         double(camera->halfWidth));
        point->y = float(double(a) * double(camera->projSin) + double(camera->halfHeight) -
                         double(b) * double(camera->projSin) - c);
      }
    }
  }
  if (!Terrain::terrainTacticalMap) return;
  const int32_t s = in.tacScrollSpeed;
  int32_t mx = 0, my = 0;
  switch (in.mapDirection) {
    case 0: my = -s; break;
    case 1: mx = s, my = -s; break;
    case 2: mx = s; break;
    case 3: mx = my = s; break;
    case 4: my = s; break;
    case 5: mx = -s, my = s; break;
    case 6: mx = -s; break;
    case 7: mx = my = -s; break;
    default: return;
  }
  if (mx != 0 || my != 0) Terrain::terrainTacticalMap->scrollMap(mx, my);  // 0x745500
}

// MCX.EXE 2.99.7.2601 @ 0x00612080 ?WndProc@@YGJPAUHWND__@@IIJ@Z (WndProc)
// FIX (A): docs/fixes.md (WndProc).
intptr_t WndProc(uint32_t message, uintptr_t wParam, intptr_t lParam) {
  // uMessage 0x0080a878
  const bool movie = application->smackerMovie || application->smackerWindow;
  switch (message) {
    case WM_DESTROY:
      ::display.postQuit();
      break;
    case WM_MOVE:
      application->setScreenOffsetX(int32_t(lParam & 0xffff));
      application->setScreenOffsetY(int32_t(uint32_t(lParam) >> 16));
      break;
    case WM_SIZE:
      shell.gWinHeight = int32_t(uint32_t(lParam) >> 16);
      shell.gWinWidth = int32_t(lParam & 0xffff);
      // FIX (A): docs/fixes.md (WndProc).
      return 0;
    case WM_PAINT:
      if (shell.gOutputReady != 0 && shell.gFullScreen == 0) UpdateDisplay(0, 0, 0, 0, 0);
      break;
    case WM_ERASEBKGND:
      if (shell.gOutputReady != 0) return -1;
      break;
    case WM_QUERYNEWPALETTE:
      if (shell.gOutputReady == 0 || shell.gFullScreen != 0) return 0;
      return -1;
    case WM_PALETTECHANGED:
      return 0;
    case WM_ACTIVATEAPP:
      if (application->smackerMovie) endMovie(application->smackerMovie);
      if (application->smackerWindow) endMovie(application->smackerWindow);
      if (events.MPlayer == nullptr) {  // 0x0061235a
        shell.applicationActive = int32_t(wParam);
      } else if (shell.gFullScreen != 0 && shell.applicationActive != 0) {
        InitWindowMode();  // 0x00612370
      }
      if (shell.applicationActive != 0 && shell.gOutputReady != 0) UpdateDisplay(0, 0, 0, 0, 0);
      break;
    case WM_KEYDOWN:
      if (wParam == 0x1b) {
        if (application->smackerMovie) {
          blankScreen();
          blankScreen();
          endMovie(application->smackerMovie);
          shell.escapedSmackerMovie = -1;
        } else if (application->smackerWindow) {
          application->smackerWindow->endSmackerMovie();
          shell.escapedSmackerMovie = -1;
        }
      }
      break;
    default:
      break;
  }
  if (translateMessage(uint32_t(message), uint32_t(wParam), int32_t(lParam)) != 0) return 0;
  switch (message) {
    case WM_SYSKEYDOWN:
      if (wParam == 0xd && shell.allowMagicWindowSwitching != 0) {
        if (application->smackerMovie || shell.gOutputReady == 0 || application->smackerWindow) {
          ::display.beep();
        } else if (shell.gFullScreen != 0) {
          InitWindowMode();
        } else {
          InitFullScreen();
        }
        return 0;
      }
      break;
    case WM_SYSCHAR:
      return 0;
    case WM_SYSCOMMAND:
      if (wParam == SC_KEYMENU || shell.allowMagicWindowSwitching == 0 || wParam == SC_MINIMIZE) return 0;
      if (wParam == SC_MAXIMIZE) {
        if (shell.gFullScreen != 0 || shell.gOutputReady == 0 || movie)
          ::display.beep();
        else
          InitFullScreen();
        return 0;
      }
      break;
    default:
      break;
  }
  return ::display.defWindowProc(message, wParam, lParam);
}

// MCX.EXE 2.99.7.2601 @ 0x006125d0 ?InitWindowMode@@YAXXZ (InitWindowMode)
void InitWindowMode() {
  if (shell.gFullScreen == 0) return;
  enterMouseCritSec();
  shell.inMouseCritSec = 1;
  shell.gFullScreen = 0;
  application->resetDirectDraw(shell.gWidth, shell.gHeight, 8);
  shell.gOutputReady = 0;
  ::display.setFullScreen(false);  // FIX (A): docs/fixes.md (display).
  shell.gOutputReady = 1;
  leaveMouseCritSec();
  shell.inMouseCritSec = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00612710 ?InitFullScreen@@YAXXZ (InitFullScreen)
void InitFullScreen() {
  if (shell.gFullScreen != 0 || !application->directDraw) return;
  enterMouseCritSec();
  shell.inMouseCritSec = 1;
  shell.gOutputReady = 0;
  shell.savedPosition = 1;  // FIX (A): docs/fixes.md (shell).
  shell.gFullScreen = 1;
  application->resetDirectDraw(shell.gWidth, shell.gHeight, 8);
  leaveMouseCritSec();
  shell.inMouseCritSec = 0;
}

namespace {
// FIX (A): docs/fixes.md (shell).
void makePrimary() {
  delete[] shell.primaryPointer;
  shell.primaryPointer = new uint8_t[size_t(shell.gWidth) * size_t(shell.gHeight)]();
  shell.gBackbuffers = 2;
}
}

// MCX.EXE 2.99.7.2601 @ 0x0060db20 ?startupDirectDraw@aSystem@@QAEJJJJ@Z (aSystem::startupDirectDraw)
// FIX (A): docs/fixes.md (aSystem::startupDirectDraw).
int32_t aSystem::startupDirectDraw(int32_t width, int32_t height, int32_t depth) {
  directDraw = true;
  for (int32_t i = 0; i < 256; ++i) {
    const uint8_t* s = i < 10 ? kStaticColors[i] : i >= 246 ? kStaticColors[i - 236] : nullptr;
    if (s) setScreenColor(i, s[0], s[1], s[2]);
  }
  delete[] shell.offScreenPointer;
  shell.offScreenPointer = new uint8_t[size_t(width) * size_t(height)]();
  shell.gWidth = width;
  shell.gHeight = height;
  shell.gBitDepth = depth;
  shell.gBackbuffers = 0;
  if (shell.gFullScreen != 0) {  // FIX (A): docs/fixes.md (aSystem::startupDirectDraw).
    primarySurface = true;
    makePrimary();
  }
  shell.gOutputReady = 1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0060df40 ?resetDirectDraw@aSystem@@QAEJJJJ@Z (aSystem::resetDirectDraw)
int32_t aSystem::resetDirectDraw(int32_t width, int32_t height, int32_t depth) {
  enterMouseCritSec();
  shell.inMouseCritSec = 1;
  if (primarySurface) {
    aLockScreen();
    VFX_pane_wipe(screenFrame(), 0);
    aUnlockScreen();
    primarySurface = false;
  }
  shell.gHeight = height;
  shell.gBitDepth = depth;
  shell.gWidth = width;
  shell.gBackbuffers = 0;
  delete[] shell.primaryPointer;
  shell.primaryPointer = nullptr;
  if (shell.gFullScreen != 0) {
    primarySurface = true;
    makePrimary();
    aLockScreen();
    VFX_pane_wipe(screenFrame(), 0);
    aUnlockScreen();
  }
  ::display.setFullScreen(shell.gFullScreen != 0);
  shell.gOutputReady = 1;
  leaveMouseCritSec();
  shell.inMouseCritSec = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0060e330 ?shutdownDirectDraw@aSystem@@QAEJXZ (aSystem::shutdownDirectDraw)
int32_t aSystem::shutdownDirectDraw() {
  primarySurface = false;
  delete[] shell.primaryPointer;
  shell.primaryPointer = nullptr;
  directDraw = false;
  delete[] shell.offScreenPointer;
  shell.offScreenPointer = nullptr;
  shell.gOutputReady = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00610450 ?aLockScreen@@YAJXZ (aLockScreen)
int32_t aLockScreen() {
  if (shell.lockActive == 0) {
    shell.lockActive = -1;
    if (screenPort) {
      screenPort->resize(shell.gWidth, shell.gHeight);
      screenPort->bitmap()->buffer = shell.offScreenPointer;
    } else {
      screenFrame();  // FIX (A): docs/fixes.md (asystem).
    }
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00610530 ?aUnlockScreen@@YAJXZ (aUnlockScreen)
int32_t aUnlockScreen() {
  if (shell.lockActive != 0) shell.lockActive = 0;
  return 0;
}

int32_t aHolderObject::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char*) {
  widthValue = maxW = normalW = iconW = w;
  heightValue = maxH = normalH = iconH = h;
  xValue = maxX = normalX = iconX = atX;
  yValue = maxY = normalY = iconY = atY;
  slide = 0;
  hidden = 0;
  stateValue = 0;
  showing = -1;
  draggingValue = 0;
  backColorValue = 0xff;
  portValue = nullptr;
  if (frameValue) {
    ::operator delete(frameValue);
    frameValue = nullptr;
  }
  frameValue = static_cast<PANE*>(::operator new(sizeof(PANE), std::nothrow));
  if (!frameValue) return 3;
  frameValue->window = screenPort->bitmap();
  frameValue->x0 = atX;
  frameValue->y0 = atY;
  frameValue->x1 = atX + w;
  frameValue->y1 = atY + h;
  if (paintRoutine) paintRoutine = nullptr;
  if (eventRoutine) eventRoutine = nullptr;
  numChildren = 0;
  parent = nullptr;
  depthValue = 0;
  animationValue = nullptr;
  animating = 0;
  iconValue = nullptr;
  field58 = -1;
  vertical = 0;
  activePane = -1;
  panes[0] = nullptr;
  panes[1] = nullptr;
  tiled = 0;
  return 0;
}

void aHolderObject::destroy() {
  aObject::destroy();
  panes[0] = nullptr;
  panes[1] = nullptr;
}

void aHolderObject::display() {
  if (showing == 0) return;
  if ((IsHidden() != 0 && slide == 0) || stateValue == 2) return;
  for (int32_t i = 0; i < numChildren; i++) childList[i]->display();
}

void aHolderObject::resize(int32_t w, int32_t h) {
  if (w <= 0 || h <= 0) return;
  if (gridSnap != 0) {
    if (w % 0x28 > 0x13) w += 0x28;
    w -= w % 0x28;
    if (w == 0) w = 0x28;
    if (h % 0x28 > 0x13) h += 0x28;
    h -= h % 0x28;
  }
  widthValue = w;
  heightValue = h;
  frameValue->x1 = frameValue->x0 - 1 + w;
  frameValue->y1 = frameValue->y0 - 1 + h;
  Retile();
}

void aHolderObject::removeChild(aObject* child) {
  if (panes[0] == child) panes[0] = nullptr;
  if (panes[1] == child) panes[1] = nullptr;
  aObject::removeChild(child);
}

void aHolderObject::SetTiled(int32_t on) {
  tiled = on;
  if (on == 0) {
    if (GetInactivePane()) GetInactivePane()->ShowGUIWindow(0);
  } else {
    if (panes[0]) panes[0]->ShowGUIWindow(-1);
    if (panes[1]) panes[1]->ShowGUIWindow(-1);
  }
  Retile();
}

void aHolderObject::Retile() {
  int16_t i = 0;
  int32_t atX = 0;
  int32_t atY = 0;
  int32_t w = width();
  int32_t h = height();
  if (panes[1] != nullptr && tiled != 0) {
    if (vertical == 0)
      h /= 2;
    else
      w /= 2;
  }
  int16_t end;
  if (tiled == 0) {
    i = activePane;
    end = int16_t(i + 1);
    if (end <= i) return;
    // FIX (A): docs/fixes.md (aHolderObject::Retile).
    if (i < 0) return;
  } else {
    end = 2;
  }
  do {
    aObject* pane = panes[i];
    if (pane == nullptr) return;
    pane->moveTo(atX, atY, 0);
    pane->resize(w, h);
    if (tiled != 0) {
      if (vertical == 0) {
        if (height() % 2 != 0) h++;
        atY += h;
      } else {
        if (width() % 2 != 0) w++;
        atX += w;
      }
    }
    i++;
  } while (i < end);
}

void aHolderObject::AddPane(aObject* pane) {
  if (panes[0] == nullptr) {
    addChild(pane);
    panes[0] = pane;
    activePane = 0;
    Retile();
    return;
  }
  if (panes[1] == nullptr) {
    addChild(pane);
    panes[1] = pane;
  }
  Retile();
}

void aHolderObject::RemovePane(aObject* pane) {
  aObject* second = panes[1];
  if (second == pane) {
    panes[1] = nullptr;
    removeChild(pane);
    Retile();
    return;
  }
  if (panes[0] == pane) {
    if (second == nullptr) {
      panes[0] = nullptr;
      activePane = -1;
    } else {
      panes[0] = second;
    }
    removeChild(pane);
  }
  Retile();
}

aObject* aHolderObject::GetActivePane() { return activePane >= 0 ? panes[activePane] : nullptr; }

aObject* aHolderObject::GetInactivePane() {
  if (activePane == 0) return panes[1];
  if (activePane != 1) return nullptr;
  return panes[0];
}

void aHolderObject::SetActivePaneNumber(int8_t which) {
  if (which == 0 || (which == 1 && panes[1] != nullptr)) activePane = which;
  Retile();
}

int32_t aMessageBox::init(const char* text) {
  aFont* font = guiFonts.whiteFont;
  if (font == nullptr) return -3;
  int32_t w = font->width(reinterpret_cast<const uint8_t*>(text)) + 0xc;
  if (w < 0x48) w = 0x48;
  const int32_t fontHeight = font->height();
  const int32_t error = aObject::init((application->width() - w) / 2, (application->height() - (fontHeight + 0x28)) / 2,
                                      w, fontHeight + 0x28, nullptr);
  if (error != 0) return error;
  auto* b = new aButton;
  button = b;
  // FIX (A): docs/fixes.md (aMessageBox::init).
  if (b == nullptr) return 3;
  if (const int32_t e = b->init((w - 0x30) / 2, fontHeight + 0xe, 0x3c, 0x14, nullptr)) return e;
  b->setUpPicture(0x10);
  b->setDownPicture(0x11);
  b->callback()->setExec(DestroyVersion);
  b->setDepth(100);
  addChild(b);
  button->draw();
  aPort* p = portValue;
  VFX_pane_wipe(p->frame(), 0x11);
  const int32_t textWidth = font->width(reinterpret_cast<const uint8_t*>(text));
  aFont::writeString(font, p->frame(), (w - textWidth) / 2, 8,
                     reinterpret_cast<uint8_t*>(const_cast<char*>(text)), -1);
  drawBox(0x1f, -1, -1, -1, -1);
  return 0;
}

void aMessageBox::destroy() {
  if (aButton* b = button) {
    b->destroy();
    delete b;
    button = nullptr;
  }
  aObject::destroy();
}
