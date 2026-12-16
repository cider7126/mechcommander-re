// The original's L:\mcx\HonorB.cpp.
#include "HonorB.h"
#include "crt/atol.h"
#include "crt/x87cmp.h"
#include "logistics/loggen.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "Color/Color.h"
#include "Engine/celement.h"
#include "GameOS/soundrenderer.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Lib/ffile.h"
#include "Lib/win32file.h"
#include "Lib/writefolder.h"
#include "Object/objtype.h"
#include "Sound/soundsys.h"
#include "Terrain/terrtxm.h"
#include "Camera/camlist.h"
#include "abl/abldbug.h"
#include "abl/ablgame.h"
#include "abl/ablgen.h"
#include "crt/strnicmp.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/atextbox.h"
#include "gui/awindow.h"
#include "gui/display.h"
#include "gui/events.h"
#include "gui/mouse.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "Object/warrior.h"
#include "network/multplyr.h"

int32_t ScreenSaverActive = 0;
int32_t LowPowerActive = 0;
int32_t PowerOffActive = 0;
int32_t DebugGameSystem = 0;
uint32_t AblIncludeDebugInfo = 0;
uint32_t AblDebuggerEnabled = 0;
uint32_t AblDebuggerX = 0;
uint32_t AblDebuggerY = 0x190;
uint32_t AblDebuggerWidth = 0x104;
uint32_t AblDebuggerHeight = 0x7d;
uint32_t LogisticsHeapSize = 0xffffff;
uint32_t uMessage = 0;
char moviePath[80] = "data\\movies\\";
char missionName[80] = "MechCmdr1.fit";
char campaignFile[20] = "campaign";
DebuggerWindow* ABLDebuggerWindow = nullptr;
aCallback* colorCallback = nullptr;
HonorBHooks honorBHooks;

namespace {
constexpr uint32_t MB_RETRYCANCEL = 5;
constexpr uint32_t MB_ICONEXCLAMATION = 0x30;
constexpr int32_t IDCANCEL = 2;

// 0x0079413c
const uint8_t WaterMagicColors[8] = {0x5a, 0x59, 0x5a, 0x5b, 0x5d, 0x5c, 0x5b, 0x59};
uint8_t currentMagic = 0;  // 0x00809400

// FIX (A): docs/fixes.md (HonorBHooks): MessageBoxA.
int32_t messageBox(const char* text, const char* caption, uint32_t flags) {
  if (honorBHooks.messageBox) return honorBHooks.messageBox(text, caption, flags);
  std::fprintf(stderr, "%s: %s\n", caption, text);
  return IDCANCEL;
}

// FIX (A): docs/fixes.md (cycleColors).
uint32_t ticks() { return ::display.tickCount != nullptr ? ::display.tickCount() : 0; }  // GetTickCount
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006b3ee0 ?cycleColors@@YAXXZ (cycleColors)
void cycleColors() {
  static uint8_t started = 0;      // 0x007f09a0
  static uint32_t firstTime = 0;   // 0x007f0998
  static uint32_t lastCycle = 0;   // 0x007f099c
  if (!(started & 1)) {
    started |= 1;
    firstTime = ticks();
  }
  if (!(started & 2)) {
    started |= 2;
    lastCycle = ticks();
  }
  (void)firstTime;
  if (events.scenario == nullptr) return;
  const double elapsed = double(int64_t(ticks() - lastCycle));
  if (!x87Below(double(events.scenario->cycleLength) * 1000.0, elapsed)) return;  // 0x006b3f54: C0 (NaN too)
  lastCycle = ticks();
  if (application->field4c8 == 0) return;
  uint32_t at = currentMagic;
  for (int32_t i = 0; i < 8; ++i) {
    const uint8_t* entry = gamePalette->rgb + 3 * WaterMagicColors[at];  // 0x006b3f8d
    VFX_RGB color = {entry[0], entry[1], entry[2]};
    gamePalette->tweakPalette(0xd8 + i, 1, &color);
    if (int32_t(++at) > 7) at = 0;
  }
  if (++currentMagic > 7) currentMagic = 0;
  gamePalette->animate(0xd8, 8);
}

// MCX.EXE 2.99.7.2601 @ 0x00758d50 ?killTheGame@@YAXXZ (killTheGame)
void killTheGame() {
  if (events.MPlayer != nullptr) {
    deleteMultiPlayer(static_cast<MultiPlayer*>(events.MPlayer));
    events.MPlayer = nullptr;
  }
  MouseTimerKill();
  SoundRendererUninstall();
  application->shutdownDirectDraw();
  FatalShutDown();
  assertHooks.exitGame(1);  // _exit 0x00760c4e
}

// MCX.EXE 2.99.7.2601 @ 0x00758da0 ?checkForCDInDrive@@YA_NJ_N@Z (checkForCDInDrive)
// FIX (A): docs/fixes.md (checkForCDInDrive).
bool checkForCDInDrive(int32_t which, bool allowExit) {
  if (which == 0) return true;
  bool result = true;  // [ebp-1]
  while (result) {
    bool found = false;
    // 0x00758df4 to 0x00758e92: the drives C to Z, the first with a CD with these files. FIX (A): the game's folder is
    // the one disc.
    FullPathFileName pak;
    if (which == 1) pak.init(".", "\\data\\tiles\\gtiles90", ".pak");
    found = pak.fullName != nullptr && fileExists(pak.fullName) != 0;
    if (found) {
      // 0x00758f65 to 0x007590a0: the paths that name a drive (C:\...) now name the disc's. FIX (A): none is left.
      char* const paths[] = {savePath,   saveTempPath, terrainPath, palettePath,   artPath,    interfacePath,
                             fontPath,   spritePath,   soundPath,   objectPath,    missionPath, cameraPath,
                             tilePath,   tile90Path,   directXPath, warriorPath,   profilePath, moviePath,
                             shapesPath, CDsoundPath,  CDspritePath, CDmoviePath};
      for (char* p : paths) {
        const size_t length = std::strlen(p);
        if (length >= 2 && p[1] == ':') {
          const size_t drive = (p[2] == '\\' || p[2] == '/') ? 3 : 2;  // 0x00758f6d
          std::memmove(p, p + drive, length - drive + 1);
        }
      }
      return result;
    }
    // 0x00758e92 to 0x00758f60
    char first[0x162], caption[0x162], text[0x162];
    cLoadString(nullptr, 0x366, first, sizeof first);
    cLoadString(nullptr, 0x367, caption, sizeof caption);
    cLoadString(nullptr, 0x4e8, text, sizeof text);
    if (which == 1 && messageBox(text, caption, MB_RETRYCANCEL) == IDCANCEL) {
      if (allowExit) {
        killTheGame();
        return false;  // 0x00758f47: _exit does not return
      }
      result = false;
    }
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x007597a0 (systemInit's .fst scan)
// FIX (A): docs/fixes.md (openFastFiles).
void openFastFiles() {
  std::vector<std::string> names;
  std::error_code ec;
  for (const auto& e : std::filesystem::directory_iterator(".", ec)) {
    const std::string n = e.path().filename().string();
    if (n.size() > 4 && crt_strnicmp(n.c_str() + n.size() - 4, ".fst", 4) == 0) names.push_back(n);
  }
  std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
    std::string x = a, y = b;
    for (char& c : x)
      if (c >= 'a' && c <= 'z') c = char(c - 0x20);
    for (char& c : y)
      if (c >= 'a' && c <= 'z') c = char(c - 0x20);
    return x < y;
  });
  maxFastFiles = int32_t(names.size());
  if (maxFastFiles == 0) return;
  fastFiles = static_cast<FastFile**>(std::calloc(size_t(maxFastFiles), sizeof(FastFile*)));
  for (const auto& n : names) FastFileInit(n.c_str());
}

bool startWindowed = false;

// MCX.EXE 2.99.7.2601 @ 0x007590d0 _systemInit (systemInit)
void systemInit() {
  uMessage = 0;  // FIX (A): docs/fixes.md (systemInit): RegisterWindowMessageA 0x007590e1
  if (fileOpenAlready("system.cfg")) {
    messageBox("MechCommander Expansion or Editor already running.", "MechCommander Closing", MB_ICONEXCLAMATION);
    killTheGame();
  }
  {
    FitIniFile cfg;
    int32_t result = cfg.open("system.cfg", READ, 50);
    if (result != 0) {
      messageBox("MechCommander Expansion or Editor already running.", "MechCommander Closing", MB_ICONEXCLAMATION);
      killTheGame();
    } else {
      result = cfg.seekBlock("systemHeap");
      if (result != 0) {
        Fatal(uint32_t(result), "Could not find systemHeap.  Using Defaults.", nullptr);
      } else {
        result = cfg.readIdULong("systemHeapSize", systemHeapSize);
        if (result != 0) Fatal(uint32_t(result), "Could not find systemHeapSize.  Using Default.", nullptr);
        result = cfg.readIdULong("guiHeapSize", guiHeapSize);
        if (result != 0) Fatal(uint32_t(result), "Could not find guiHeapSize.  Using Default.", nullptr);
        result = cfg.readIdULong("logisticsHeapSize", LogisticsHeapSize);
        if (result != 0) Fatal(uint32_t(result), "Could not find logisticsHeapSize.  Using Default.", nullptr);
      }
      useSound = cfg.seekBlock("UseSound") == 0 ? 1 : 0;
      if (cfg.seekBlock("UseMusic") == 0) {
        useMusic = 1;
        if (useSound == 0) useMusic = 0;
      } else {
        useSound = 0;
        useMusic = 0;
      }
      if (cfg.seekBlock("DebugGameSystem") == 0) DebugGameSystem = 1;
      if (cfg.seekBlock("ABL") != 0) Fatal(0, " Unable to find ABL settings. ", nullptr);
      auto ulongOf = [&](const char* key, uint32_t& value, const char* error) {
        const int32_t r = cfg.readIdULong(key, value);
        if (r != 0) Fatal(uint32_t(r), error, nullptr);
      };
      ulongOf("SymbolTableHeapSize", AblSymbolTableHeapSize, "Could not find ABL SymbolTableHeapSize. ");
      ulongOf("StackHeapSize", AblStackHeapSize, "Could not find ABL StackHeapSize. ");
      ulongOf("CodeHeapSize", AblCodeHeapSize, "Could not find ABL CodeHeapSize. ");
      ulongOf("RunTimeStackSize", AblRunTimeStackSize, "Could not find ABL RunTimeStackSize. ");
      ulongOf("MaxCodeBlockSize", AblMaxCodeBlockSize, "Could not find ABL MaxCodeBlockSize. ");
      ulongOf("MaxRegisteredModules", AblMaxRegisteredModules, "Could not find ABL MaxRegisteredModules. ");
      ulongOf("MaxStaticVariables", AblMaxStaticVariables, "Could not find ABL MaxStaticVariables. ");
      ulongOf("IncludeDebugInfo", AblIncludeDebugInfo, "Could not find ABL IncludeDebugInfo. ");
      ulongOf("DebuggerEnabled", AblDebuggerEnabled, "Could not find ABL DebuggerEnabled. ");
      result = cfg.readIdLong("MaxWatchesPerModule", MaxWatchesPerModule);
      if (result != 0) Fatal(uint32_t(result), "Could not find ABL MaxWatchesPerModule. ", nullptr);
      result = cfg.readIdLong("MaxBreakPointsPerModule", MaxBreakPointsPerModule);
      if (result != 0) Fatal(uint32_t(result), "Could not find ABL MaxBreakPointsPerModule. ", nullptr);
      result = cfg.seekBlock("systemPaths");
      if (result != 0) {
        Fatal(uint32_t(result), "Could not find systemPaths.  Using Defaults.", nullptr);
      } else {
        auto pathOf = [&](const char* key, char* buffer, const char* error) {
          const int32_t r = cfg.readIdString(key, buffer, 0x4f);
          if (r != 0) Fatal(uint32_t(r), error, nullptr);
        };
        pathOf("savePath", savePath, " Could not find save path ");
        std::snprintf(saveTempPath, sizeof saveTempPath, "%stemp\\", savePath);  // 0x0075946e
        // FIX (A): docs/fixes.md (systemInit): _mkdir 0x00762764 makes the folder in the write folder.
        {
          std::string folder = inWriteFolder("x");
          folder.pop_back();
          std::error_code ec;
          std::filesystem::create_directories(folder + win32::diskPath(saveTempPath), ec);
        }
        pathOf("terrainPath", terrainPath, " Could not find terrain path ");
        pathOf("palettePath", palettePath, " Could not find palette path ");
        pathOf("artPath", artPath, " Could not find art path ");
        pathOf("fontPath", fontPath, " Could not find font path ");
        pathOf("soundPath", soundPath, " Could not find sound path ");
        pathOf("spritePath", spritePath, " Could not find sprite path ");
        pathOf("shapesPath", shapesPath, " Could not find shapes path ");
        pathOf("objectPath", objectPath, " Could not find object path ");
        pathOf("missionPath", missionPath, " Could not find mission path ");
        pathOf("warriorPath", warriorPath, " Could not find warrior path ");
        pathOf("profilePath", profilePath, " Could not find profile path ");
        pathOf("cameraPath", cameraPath, " Could not find camera path ");
        pathOf("tilePath", tilePath, " Could not find tile path ");
        pathOf("tile90Path", tile90Path, " Could not find tile90 path ");
        pathOf("interfacePath", interfacePath, " Could not find interface path ");
        pathOf("moviePath", moviePath, " Could not find movie path ");
        pathOf("missionName", missionName, " Could not find Mission File Name ");
        pathOf("CDsoundPath", CDsoundPath, " Could not find CD sound path ");
        pathOf("CDspritePath", CDspritePath, " Could not find CD sprite path ");
        pathOf("CDmoviePath", CDmoviePath, " Could not find CD movie path ");
      }
      openFastFiles();
      cfg.close();
    }
  }
  {
    FitIniFile prefs;
    int32_t result = prefs.open("prefs.cfg", READ, 50);
    if (result != 0) {
      Fatal(uint32_t(result), "Could not open prefs.cfg.", nullptr);
    } else if ((result = prefs.seekBlock("MechCommander")) != 0) {
      Fatal(uint32_t(result), "Could not find MechCommander Prefs.", nullptr);
    } else {
      if (prefs.readIdBoolean("PaletteCycle", application->field4c8) != 0) application->field4c8 = 0;
      if (prefs.readIdLong("Gamma", application->gamma) != 0) application->gamma = 0;
      if (prefs.readIdBoolean("Use90Pixel", use90PixelSprite) != 0) use90PixelSprite = 0;
      if (prefs.readIdBoolean("Force45Pixel", only45Pixel) != 0) only45Pixel = 0;
      if (use90PixelSprite != 0) {
        if (only45Pixel != 0) use90PixelSprite = 0;
      } else if (only45Pixel == 0) {
        only45Pixel = 1;
      }
      if (prefs.readIdBoolean("Force32Mb", force32MB) != 0) force32MB = 0;
      if (prefs.readIdBoolean("Force16Mb", force16MB) != 0) {
        force16MB = 0;
      } else if (force16MB != 0 && force32MB != 0) {
        force32MB = 0;
      }
      int32_t directDraw = 0;
      if (prefs.readIdBoolean("DirectDraw", directDraw) != 0) directDraw = 0;
      shell.gFullScreen = directDraw != 0 && !startWindowed ? 1 : 0;  // 0x007599be; FIX (A): docs/fixes.md (AppOptions::mission)
      int32_t resolution = 0;
      if (prefs.readIdLong("Resolution", resolution) == 0) {
        if (resolution == 1) {
          shell.displayMode = 1;
          shell.displayWidth = 0x320;
          shell.displayHeight = 0x258;
        } else if (resolution == 2) {
          shell.displayMode = 2;
          shell.displayWidth = 0x400;
          shell.displayHeight = 0x300;
        } else if (resolution == 3) {
          shell.displayMode = 3;
          shell.displayWidth = 0x500;
          shell.displayHeight = 0x400;
        }
      }
      if (prefs.readIdLong("Language", languageOffset) != 0) languageOffset = 0;
      if (prefs.readIdLong("Difficulty", GameDifficulty) != 0) GameDifficulty = 1;
      if (prefs.readIdLong("Brightness", application->gamma) != 0) application->gamma = 0;
      if (prefs.readIdLong("MusicVolume", MusicVolume) != 0) MusicVolume = 0x40;
      if (prefs.readIdLong("RadioVolume", RadioVolume) != 0) RadioVolume = 0x40;
      if (prefs.readIdLong("SFXVolume", SFXVolume) != 0) SFXVolume = 0x60;
    }
    prefs.close();
  }
  checkForCDInDrive(1, false);
}

int32_t ABLDebuggerPending = 0;  // 0x007a5514

namespace {
SessionManager* debugGlobalManager() { return SessionManager::GetGlobalPointer(nullptr); }  // 0x007546b0
MultiPlayer* debugNewPlayer() {
  auto* player = new MultiPlayer;  // MultiPlayer::operator new 0x00604e40, size 0x2458
  if (player != nullptr) player->init();  // 0x00604ec0
  events.MPlayer = player;
  player->init(0x7d000, 0x100, 100);  // 0x00604f20
  return player;
}
SessionManager* debugNewManager() {
  const LinkUpGuid application = {0x09608800, 0x4815, 0x11d2, {0x92, 0xd2, 0x00, 0x60, 0x97, 0x3c, 0xfb, 0x2c}};
  return new SessionManager(application);  // SessionManager::operator new 0x0074dd70, size 0xba0; 0x0074ddb0
}
}

AblDebuggerHooks ablDebuggerHooks = {
    [](int32_t command, char* text, int32_t number, AblAddr module) {
      ABLi_getDebugger()->processCommand(command, text, number, module);  // 0x00620720
    },
    []() { ABLi_getDebugger()->debugMode(); },  // 0x00620c50
    debugGlobalManager,
    [](SessionManager* manager) { manager->StartGame(); },  // 0x00752f00
    [](SessionManager* manager, FIDPSession& session, const char* name) { manager->HostSession(session, name); },  // 0x0074f660
    [](SessionManager* manager) { return manager->GetSessions(); },  // 0x00751750
    [](SessionManager* manager, const LinkUpGuid* guid, const char* name) { manager->JoinSession(guid, name); },  // 0x0074f8a0
    [](SessionManager* manager, const char* address) { manager->ConnectTCP(address); },  // 0x00750490
    [](SessionManager* manager) { manager->ProcessSystemMessages(); },  // 0x00751d90
    InitLinkUpHeap,  // 0x0074d810
    debugNewManager,
    debugNewPlayer,
    [](MultiPlayer* player) { return player->connectIPX(); },  // 0x006061d0
};

namespace {
// 0x00759f03 to 0x00759f39 (p o), 0x00759f6c to 0x00759f94 (f).
// FIX (A): docs/fixes.md (ABLDebuggerEventRoutine): out of the table, or no pilot there: none (the original reads through 0).
MechWarrior* debuggedWarrior() {
  Debugger* const debugger = ABLi_getDebugger();
  Scenario* const scenario = events.scenario;
  if (debugger == nullptr || debugger->debugModule == 0 || scenario == nullptr) return nullptr;
  const int32_t id = ablPtr<ABLModule>(debugger->debugModule)->id;
  if (id < 1 || scenario->numWarriors < id || scenario->warriors == nullptr) return nullptr;
  return scenario->warriors[id];
}

void debuggerCommand(int32_t command, char* text, int32_t number, AblAddr module) {
  ablDebuggerHooks.processCommand(command, text, number, module);
}
}

// MCX.EXE 2.99.7.2601 @ 0x00759b40 ?ABLDebuggerEventRoutine@@YAXPAVaObject@@PAVaEvent@@@Z (ABLDebuggerEventRoutine)
void ABLDebuggerEventRoutine(aObject* object, aEvent* event) {
  if (ABLi_getDebugger() == nullptr) return;
  AblDebuggerHooks& hooks = ablDebuggerHooks;
  if (ABLDebuggerPending != 0) {
    const Scenario* const scenario = events.scenario;
    // FIX (A): docs/fixes.md (ABLDebuggerEventRoutine): no scenario: no module (the original reads +0x1b4 through 0).
    debuggerCommand(0, nullptr, 0, scenario != nullptr ? AblAddr(scenario->module) : 0);
    ABLDebuggerPending = 0;
  }
  if (event->type != EVENT_CHAR) return;
  if (event->key != 0xd) return;
  aTextObject* const input = static_cast<aTextObject*>(object);
  char* const text = input->text;  // +0x4b0
  switch (text[0]) {
    case '?':
      if (text[1] == 0) {
        debuggerCommand(9, nullptr, 0, 0);
      } else if (text[1] == '?') {
        debuggerCommand(10, nullptr, 0, 0);
      }
      break;
    case 'b': {
      const int32_t number = crtAtol(text + 3);
      if (text[1] == '+') {
        debuggerCommand(3, nullptr, number, 0);
      } else if (text[1] == '-') {
        debuggerCommand(4, nullptr, crtAtol(text + 3), 0);
      }
      break;
    }
    case 'c':
      debuggerCommand(8, nullptr, 0, 0);
      break;
    case 'f': {
      MechWarrior* const warrior = debuggedWarrior();
      const int32_t value = crtAtol(text + 1);
      // FIX (A): docs/fixes.md (ABLDebuggerEventRoutine): no pilot: no store (0x00759fa7 stores through 0).
      if (warrior != nullptr) warrior->debugFlag = value;  // +0x1e44
      break;
    }
    case 'm':
      if (text[1] != 0) {
        debuggerCommand(0, nullptr, 0, ABLi_getModule(crtAtol(text + 2)));
      } else {
        debuggerCommand(0, nullptr, 0, 0);
      }
      break;
    case 'n':
      switch (text[1]) {
        case 'd':
          if (events.MPlayer != nullptr) {
            deleteMultiPlayer(static_cast<MultiPlayer*>(events.MPlayer));
            events.MPlayer = nullptr;
            input->setText(nullptr);
            return;
          }
          break;
        case 'g': {
          SessionManager* const manager = hooks.globalManager();
          if (manager != nullptr && manager->connectionType != 0 && manager->isServer != 0) {  // +0xb0, +0x130
            hooks.startGame(manager);
            input->setText(nullptr);
            return;
          }
          break;
        }
        case 'h': {
          SessionManager* const manager = hooks.globalManager();
          if (manager != nullptr && manager->connectionType != 0) {
            FIDPSession session;
            session.SetName("Trooper");
            session.desc.dwMaxPlayers = 6;  // +0x2c
            hooks.hostSession(manager, session, "Host");
            ABLi_getDebugger()->print("Successfully hosted session.");
            input->setText(nullptr);
            return;
          }
          break;
        }
        case 'i': {
          if (events.MPlayer == nullptr) {
            hooks.newPlayer();
          }
          const int32_t failed = hooks.connectIPX(static_cast<MultiPlayer*>(events.MPlayer));
          ABLi_getDebugger()->print(failed != 0 ? "Connection Failed" : "Connection Established");
          input->setText(nullptr);
          return;
        }
        case 'j': {
          SessionManager* const manager = hooks.globalManager();
          if (manager != nullptr && manager->connectionType != 0) {
            FLinkedList<FIDPSession>* const sessions = hooks.getSessions(manager);
            if (sessions->count != 0) {
              sessions->current = sessions->head;
              FIDPSession* const found = sessions->head != nullptr ? sessions->head->data : nullptr;
              // FIX (A): docs/fixes.md (ABLDebuggerEventRoutine): a list with no first session joins none (the original reads 0xc).
              if (found != nullptr) hooks.joinSession(manager, &found->desc.guidInstance, "Client");  // +0xc
              ABLi_getDebugger()->print("Successfully joined.");
              input->setText(nullptr);
              return;
            }
          }
          break;
        }
        case 'o': {
          SessionManager* const manager = hooks.globalManager();
          if (manager != nullptr) {
            hooks.connectTCP(manager, "");
            ABLi_getDebugger()->print("Successfully connected.");
            input->setText(nullptr);
            return;
          }
          break;
        }
        case 'p': {
          SessionManager* const manager = hooks.globalManager();
          if (manager != nullptr && manager->connectionType != 0) hooks.processSystemMessages(manager);
          break;
        }
        case 's':
          if (hooks.globalManager() == nullptr) {
            hooks.initLinkUpHeap();
            hooks.newManager();
            ABLi_getDebugger()->print("Created SessionManager.");
            input->setText(nullptr);
            return;
          }
          break;
        case 't':
          if (events.MPlayer == nullptr) {
            ABLi_getDebugger()->print("Not Connected");
          } else {
            multiPlayerHooks.sendChat(static_cast<MultiPlayer*>(events.MPlayer), 0, text + 3);
          }
          input->setText(nullptr);
          return;
        default:
          break;
      }
      break;
    case 'p':
      if (text[1] != 'o') {
        debuggerCommand(7, text + 2, 0, 0);
      } else if (MechWarrior* const warrior = debuggedWarrior()) {
        warrior->debugOrders();
      }
      break;
    case 's':
      if (text[1] == '+') {
        debuggerCommand(2, nullptr, 1, 0);
      } else if (text[1] == '-') {
        debuggerCommand(2, nullptr, 0, 0);
      }
      break;
    case 't':
      if (text[1] == '+') {
        debuggerCommand(1, nullptr, 1, 0);
      } else if (text[1] == '-') {
        debuggerCommand(1, nullptr, 0, 0);
      }
      break;
    case 'w':
      switch (text[1]) {
        case '+':
          if (text[2] != '.') {
            debuggerCommand(5, text + 3, 10, 0);
          } else {
            debuggerCommand(5, text + 4, 0x1a, 0);
          }
          break;
        case '-':
          if (text[2] != 0) {
            debuggerCommand(5, text + 3, 5, 0);
          } else {
            debuggerCommand(6, nullptr, 0, 0);
          }
          break;
        case 'f':
          if (text[2] != '+') {
            if (text[2] == '-') debuggerCommand(5, text + 4, 4, 0);
          } else if (text[3] == '.') {
            debuggerCommand(5, text + 5, 0x18, 0);
          } else {
            debuggerCommand(5, text + 4, 8, 0);
          }
          break;
        case 's':
          if (text[2] != '+') {
            if (text[2] == '-') debuggerCommand(5, text + 4, 1, 0);
          } else if (text[3] == '.') {
            debuggerCommand(5, text + 5, 0x12, 0);
          } else {
            debuggerCommand(5, text + 4, 2, 0);
          }
          break;
        default:
          break;
      }
      break;
    case 'z':
      hooks.debugMode();
      break;
    default:
      break;
  }
  input->setText(nullptr);
}

// MCX.EXE 2.99.7.2601 @ 0x0075a470 _userInit (userInit)
int32_t userInit() {
  // 0x0075a477 to 0x0075a4cf: the screen saver, low power and power off timeouts (SystemParametersInfoA).
  // FIX (A): docs/fixes.md (userInit): none is read or changed, the three flags stay 0.
  globalPane = screenPort->frame();
  globalWindow = screenPort->frame()->window;
  if (DebugGameSystem != 0) {
    GameSystemWindow = new ScrollingTextWindow;
    GameSystemWindow->init();
    GameSystemWindow->init(10, 20, 250, 300, "Game System");
    events.screenWindow->addChild(GameSystemWindow);
  }
  if (AblDebuggerEnabled != 0) {
    FitIniFile fit;
    FullPathFileName path;
    path.init(interfacePath, "iface", ".fit");
    if (fit.open(path.fullName, READ, 50) == 0) {
      if (fit.seekBlock("ABL Window") == 0) {
        uint32_t value = 0;
        if (fit.readIdULong("X", value) == 0) AblDebuggerX = value;
        if (fit.readIdULong("Y", value) == 0) AblDebuggerY = value;
        if (fit.readIdULong("Width", value) == 0) AblDebuggerWidth = value;
        if (fit.readIdULong("Height", value) == 0) AblDebuggerHeight = value;
      }
      fit.close();
    }
    ABLDebuggerWindow = new DebuggerWindow;
    ABLDebuggerWindow->init(int32_t(AblDebuggerX), int32_t(AblDebuggerY), int32_t(AblDebuggerWidth),
                            int32_t(AblDebuggerHeight), "ABL Developer Studio (tm)");
    events.screenWindow->addChild(ABLDebuggerWindow);
    ABLDebuggerIn->setEventRoutine(ABLDebuggerEventRoutine);
  }
  if (soundSystem == nullptr) {
    soundSystem = new SoundSystem;
    globalSoundUninstalled = 0;  // FIX (A): docs/fixes.md (userInit): a second start in one process.
    soundSystem->init("sound");
  }
  colorCallback = new aCallback;
  colorCallback->setExec(cycleColors);
  application->addCallback(colorCallback);
  auto* player = new MultiPlayer;  // 0x0075a73f
  if (player != nullptr) player->init();
  events.MPlayer = player;
  Assert(player != nullptr, 0, " Unable to create MultiPlayer object ");
  player->init(0x7d000, 0x100, 0x64);
  if (sessionManagerHooks.wasLaunchedFromLobby(static_cast<SessionManager*>(player->sessionManager)) != 0) {
    launchedFromLobby = 1;
  } else {
    launchedFromLobby = 0;
    deleteMultiPlayer(player);
    events.MPlayer = nullptr;
  }
  events.mission = new Mission;
  const int32_t result = events.mission->init(shell.globalGameSegment != 0 ? missionName : campaignFile);
  if (result != 0) Fatal(uint32_t(result), "Error initializing mission.", nullptr);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0075a880 _userDestroy (userDestroy)
void userDestroy() {
  if (ABLDebuggerWindow != nullptr) {
    ABLDebuggerWindow->destroy();
    delete ABLDebuggerWindow;
    ABLDebuggerWindow = nullptr;
  }
  // 0x0075a8ae to 0x0075a8e1: the three timeouts back (SystemParametersInfoA). FIX (A): docs/fixes.md (userDestroy).
  if (events.mission != nullptr) {
    events.mission->destroy();
    if (events.mission != nullptr) {
      events.mission->destroy();
      delete events.mission;
    }
    events.mission = nullptr;
  }
  if (colorCallback != nullptr) {
    application->removeCallback(colorCallback);
    colorCallback->destroy();
    freeCallback(colorCallback);
    colorCallback = nullptr;
  }
  if (events.MPlayer != nullptr) {
    deleteMultiPlayer(static_cast<MultiPlayer*>(events.MPlayer));
    events.MPlayer = nullptr;
  }
  FastFileFini();
  numFastFiles = maxFastFiles = 0;  // FIX (A): docs/fixes.md (openFastFiles): a second start in one process.
  delete soundSystem;
  soundSystem = nullptr;
}

// FIX (A): docs/fixes.md (installHonorB).
void installHonorB() {
  gameHooks.systemInit = systemInit;
  gameHooks.userInit = userInit;
  gameHooks.userDestroy = userDestroy;
  // FIX (A): docs/fixes.md (NewCampaign): the main screen's two campaign buttons (Callback 0 and 0x28).
  genericScreenCallbacks.newCampaign = NewMCXCampaign;
  splashHooks.menu[0x28] = NewCampaign;  // 0x00700aa0
  // FIX (A): docs/fixes.md (LogMainHooks): the solo menu's buttons and the preference screen's controls.
  genericScreenCallbacks.showPreferences = ShowPreferences;
  genericScreenCallbacks.replayCinema = ReplayCinema;
  genericScreenCallbacks.returnToGame = ReturnToGame;
  genericScreenCallbacks.gameOverMan = GameOverMan;
  splashHooks.menu[0x23] = CancelPrefs;
  splashHooks.menu[0x24] = WritePrefs;
  splashHooks.easyToggle = EasyToggle;
  splashHooks.regularToggle = RegularToggle;
  splashHooks.hardToggle = HardToggle;
  splashHooks.slideEvent[0] = SlideScreenBrightness;
  splashHooks.slideEvent[1] = SlideMusicVolume;
  splashHooks.slideEvent[2] = SlideRadioVolume;
  splashHooks.slideEvent[3] = SlideFXVolume;
  // FIX (A): docs/fixes.md (LogMainHooks): the save and load screens' buttons.
  genericScreenCallbacks.saveScreen = SaveScreen;
  genericScreenCallbacks.loadScreen = LoadScreen;
  genericScreenCallbacks.loadGame = LoadGame;
  genericScreenCallbacks.saveGame = SaveGame;
  genericScreenCallbacks.deleteGame = DeleteGame;
  splashHooks.menu[0x29] = SoloLoadScreen;
  // FIX (A): docs/fixes.md (LogNetHooks): the connect screens' buttons and event routines (M1b).
  genericScreenCallbacks.connectScreen = ConnectScreen;
  splashHooks.menu[0xc] = ShowModemScreen;
  splashHooks.menu[0xd] = ShowSerialScreen;
  splashHooks.menu[0xe] = ShowLANScreen;
  splashHooks.menu[0xf] = ShowInternet;
  splashHooks.menu[0x10] = CancelToConnect;
  splashHooks.menu[0x11] = CancelToLAN;
  splashHooks.menu[0x12] = HostGame;
  splashHooks.menu[0x13] = JoinGame;
  splashHooks.menu[0x14] = CreateSession;
  splashHooks.menu[0x15] = GO;
  splashHooks.menu[0x16] = Leave;
  splashHooks.menu[0x17] = WaitForCall;
  splashHooks.menu[0x18] = GetNumber;
  splashHooks.menu[0x19] = Dial;
  splashHooks.menu[0x25] = CreateSerialSession;
  splashHooks.menu[0x26] = SerialJoinButtonPressed;
  splashHooks.imageEvent = ImageHandleEvent;
  logInitHooks.lanScreen = LanScreenHandleEvent;
  logInitHooks.playerList = PlayerListHandleEvent;
  logInitHooks.modemScreen = ModemScreenHandleEvent;
  logInitHooks.modemList = ModemListHandleEvent;
  logInitHooks.serialScreen = SerialScreenHandleEvent;
  logInitHooks.comPortText = ComPortTextHandleEvent;
  logInitHooks.readyRoomPlayerList = ReadyRoomPlayerListHandleEvent;
  installGameHooks();
}
