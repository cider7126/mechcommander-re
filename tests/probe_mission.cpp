// Mission's probe (tests/differential/test_mission.py, MC1-187): one Mission on the widgets' heaps and application
// (probe.cpp's probe_wg_setup), its fields and the globals it reads set from the test's numbers, its functions run,
// and every missionHooks call logged as the original's stand-ins log theirs.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "Camera/viewwin.h"
#include "Engine/font.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/writefolder.h"
#include "Object/cmponent.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "gui/afont.h"
#include "Camera/camera.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/atimer.h"
#include "gui/display.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "netsession.h"
#include "network/multplyr.h"
#include "iface/iface.h"
#include "logistics/loggen.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
bool mrTextWindow = false;
// The tactical map's text window as the original's flow test has it: aObject's own fields and calls (no port, no tab).
struct PlainText : aScrollTextObject {
  void resize(int32_t w, int32_t h) override { aObject::resize(w, h); }
};

// The Logistics the hooks stand for: what the original's block holds at +0x4b4 (the screen up), +0x4cc (the main
// screen), +0xc (the mission), +0x224 and +0x1904 (the network's mission name).
struct MsLogistics {
  int32_t showing = 0;   // +0x4b4's vtable +0x104
  int32_t onMain = 0;    // +0x4b4 == +0x4cc
  int32_t mission = 0;   // +0xc
  int32_t field224 = 0;  // +0x224
  char net[0x20] = {};   // +0x1904's
};
void log(std::initializer_list<int32_t> v);
// +0x4b4 and +0x4cc: the screens the original's block points at (vtable +0xfc and +0x104 log).
struct MsScreen : aObject {
  int32_t showingValue = 0;
  void ShowGUIWindow(int32_t show) override { log({21, show}); }
  int32_t IsShowing() override {
    log({20});
    return showingValue;
  }
};
MsScreen* const msScreens = new MsScreen[2];  // never destroyed: aObject needs the application at exit
char msNetName[0x20];
Mission msMission;
MultiPlayer msNet;
MsLogistics msLog;          // the next one made
MsLogistics* msMade = nullptr;
std::vector<int32_t> msLog32;
std::string msText;          // the strings the hooks were given, each ended by '|'
int32_t msLobbyResult = 0, msBridgeResult = 0, msDrive = 0;  // what setupLobbyGame and the bridge return; CD drive
SystemTime msNow{};

void log(std::initializer_list<int32_t> v) { msLog32.insert(msLog32.end(), v); }
void text(const char* s) { (msText += s ? s : "(null)") += '|'; }
MsLogistics* as(void* log) { return static_cast<MsLogistics*>(log); }
void logisticsChat(FIDPMessage*, void*) {}

void hooks() {
  MissionHooks& h = missionHooks;
  h = MissionHooks{};
  h.newLogistics = []() -> void* {
    msMade = new MsLogistics(msLog);
    msScreens[0].showingValue = msScreens[1].showingValue = msLog.showing;
    logFields.currentScreen = &msScreens[0];
    logFields.mainScreen = msLog.onMain ? &msScreens[0] : &msScreens[1];
    logFields.missionNumber = msLog.mission;
    logFields.screenState = 0;
    std::memcpy(msNetName, msLog.net, sizeof msNetName);
    logFields.networkMission = msNetName;
    return msMade;
  };
  h.logisticsInit = [](void*) { log({1}); };
  h.deleteLogistics = [](void* l, int32_t) {
    log({4});
    if (l == msMade) msMade = nullptr;
    delete as(l);
  };
  h.getCurrentMission = [](void*) { log({2}); };
  h.showLogScreen = [](void*, int32_t a, int32_t b) { log({3, a, b}); };
  h.prepareScenario = [](void*, char* name, const char* bridge) {
    log({5});
    text(name), text(bridge);
    return 0;
  };
  h.loadCampaign = [](void*, const char* name, const char* ext, int32_t a, int32_t b) {
    log({6, a, b});
    text(name), text(ext);
    return 0;
  };
  h.setUpBriefingScreen = [](void*, int32_t a) {
    log({7, a});
    return 0;
  };
  h.lobbyFailedDialog = [](void*, const char* t) {
    log({8});
    text(t);
  };
  h.writeBridge = [](char* name) {
    log({9});
    text(name);
    return msBridgeResult;
  };
  interfaceHooks.called = [](uint32_t address, int32_t, int32_t, int32_t, int32_t) {
    if (address == 0x6d01c0) log({10});
    if (address == 0x6d0320) log({11});
  };
  sessionManagerHooks.setupLobbyConnection = [](SessionManager*, void (*)(), void (*)()) {
    log({12});
    return uint32_t(msLobbyResult);
  };
  h.logisticsChat = logisticsChat;
  h.checkForCDInDrive = [](int32_t planet, int32_t flag) { log({14, planet, flag}); };
  h.killTheGame = []() { log({15}); };
  h.systemTime = [](SystemTime* out) { *out = msNow; };
  h.driveType = [](const char* root) {
    log({19, root[0], root[1], root[2]});
    return uint32_t(root[0] == msDrive ? 5 : 3);
  };
  scenarioHooks.processReceiveList = []() { log({16}); };
}
}

PROBE void probe_ms_setup() {
  hooks();
  msMission = Mission{};
  events.mission = &msMission;
  msLog32.clear(), msText.clear();
}

// The logistics the next newLogistics makes: showing, onMain, mission, its network name.
PROBE void probe_ms_next_logistics(int32_t showing, int32_t onMain, int32_t mission, const char* net) {
  msLog = MsLogistics{};
  msLog.showing = showing, msLog.onMain = onMain, msLog.mission = mission;
  std::strncpy(msLog.net, net, sizeof msLog.net - 1);
}

PROBE void probe_ms_results(int32_t lobby, int32_t bridge, int32_t drive) {
  msLobbyResult = lobby, msBridgeResult = bridge, msDrive = drive;
}

PROBE void probe_ms_now(const uint16_t* st) { std::memcpy(&msNow, st, sizeof msNow); }

// The globals Mission reads, by the test's numbers (test_mission.py's GLOBALS order).
PROBE void probe_ms_global(int32_t k, int32_t v) {
  switch (k) {
    case 0: Solo = v; break;
    case 1:
      events.MPlayer = v ? &msNet : nullptr;
      // MultiPlayer::destroy 0x609400 and delete 0x604e80 logged as 13 (msNet is not on a heap)
      multiPlayerHooks.deleteMultiPlayer = v ? [](MultiPlayer*) { log({13}); } : nullptr;
      break;
    case 2: gameOver = v; break;
    case 3: nextGameState = uint32_t(v); break;
    case 4: shell.globalGameSegment = v; break;
    case 5: InDemo = v; break;
    case 6: events.cheatsOn = v; break;
    case 7: lastScenario = uint32_t(v); break;
    case 8: events.scenarioResult = uint32_t(v); break;
    case 9: shell.keepScreenBlack = v; break;
    case 10: shell.gFullScreen = v; break;
    case 11: shell.escapedSmackerMovie = v; break;
    case 12: shell.movieOver = v; break;
    case 13: playingLogisticsMusic = v; break;
    case 14: events.featureScreenDone = v; break;
    case 15: featureMusicPlaying = v; break;
    case 16: launchedFromLobby = v; break;
    case 17: MasterComponentList = v ? reinterpret_cast<MasterComponent*>(&msNet) : nullptr; break;
    case 18: events.EventsToMissionResultsScreen = v; break;
    case 19: isMPlayerGame = v; break;
    case 20:
      msNet.sessionManager = v ? &testSessionClear() : nullptr;
      if (v) testSessionManager().connectionType = 0x10;  // (setupLobbyGame reads no player list)
      break;
    case 21: msNet.held = v; break;
    case 22: events.CurPlanet = v; break;
    case 23: application->smackerWindow = v ? reinterpret_cast<aSmackerWindow*>(&msNet) : nullptr; break;
    case 24: application->smackerMovie = v ? reinterpret_cast<aSmackerWindow*>(&msNet) : nullptr; break;
    default: break;
  }
}

// The globals back, in probe_ms_global's order (MPlayer, MasterComponentList and the windows as 0 or 1).
PROBE int32_t probe_ms_globals(int32_t* out) {
  const int32_t v[] = {Solo, events.MPlayer != nullptr, gameOver, int32_t(nextGameState), shell.globalGameSegment,
                       InDemo, events.cheatsOn, int32_t(lastScenario), int32_t(events.scenarioResult),
                       shell.keepScreenBlack, shell.gFullScreen, shell.escapedSmackerMovie, shell.movieOver,
                       playingLogisticsMusic, events.featureScreenDone, featureMusicPlaying, launchedFromLobby,
                       MasterComponentList != nullptr, events.EventsToMissionResultsScreen, isMPlayerGame,
                       msNet.sessionManager != nullptr, msNet.held, events.CurPlanet,
                       application->smackerWindow != nullptr, application->smackerMovie != nullptr};
  std::memcpy(out, v, sizeof v);
  return int32_t(sizeof v / sizeof v[0]);
}

// Mission's words: +0, +0x10, +0x14, +0x1c, +0x20, +0x28, +0x34, +0x38 (bits), +0x3c, +0x44, then whether +0x8, +0xc,
// +0x2c, +0x30, +0x40 are set, globalLogPtr == +0x40, and the logistics' showing, onMain, mission, +0x224.
PROBE int32_t probe_ms_mission(int32_t* out) {
  const Mission& m = msMission;
  int32_t w = 0, x = 0;
  std::memcpy(&w, &m.waitTimer, 4);
  std::memcpy(&x, &m.waitTime, 4);
  MsLogistics* l = as(m.logistics);
  const int32_t v[] = {m.state, int32_t(m.numMovies), m.movieId, int32_t(m.numScenarios), m.scenarioId,
                       int32_t(m.heapSize), w, x, m.field3c, m.over, m.resultsScreen != nullptr,
                       m.runCallback != nullptr, m.heap != nullptr, m.file != nullptr, m.logistics != nullptr,
                       globalLogPtr == m.logistics, l ? l->showing : 0,
                       l ? int32_t(logFields.currentScreen == logFields.mainScreen) : 0, l ? logFields.missionNumber : 0,
                       l ? logFields.screenState : 0};
  std::memcpy(out, v, sizeof v);
  return int32_t(sizeof v / sizeof v[0]);
}

// The movies' (0) or scenarios' (1) names, each ended by '|'.
PROBE int32_t probe_ms_names(int32_t which, char* out, int32_t size) {
  std::string s;
  const uint32_t n = which ? msMission.numScenarios : msMission.numMovies;
  char** names = which ? msMission.scenarios : msMission.movies;
  if (names == nullptr && n != 0) return -1;  // (let go with initAgain's old heap)
  if (names != nullptr)
    for (uint32_t i = 0; i < n; ++i) (s += names[i] ? names[i] : "(null)") += '|';
  std::strncpy(out, s.c_str(), size_t(size));
  return int32_t(s.size());
}

PROBE int32_t probe_ms_log(int32_t* out, int32_t size) {
  const int32_t n = int32_t(msLog32.size());
  std::memcpy(out, msLog32.data(), sizeof(int32_t) * size_t(n < size ? n : size));
  return n;
}

PROBE int32_t probe_ms_text(char* out, int32_t size) {
  std::strncpy(out, msText.c_str(), size_t(size));
  return int32_t(msText.size());
}

PROBE void probe_ms_clear_log() { msLog32.clear(), msText.clear(); }

// The application's callbacks, by routine: 1 RunMission, 2 playScenario, 3 the mouse's, 0 another.
PROBE int32_t probe_ms_callbacks(int32_t* out) {
  for (int32_t i = 0; i < application->numCallbacks; ++i) {
    void (*r)() = application->callbacks[i]->execRoutine;
    out[i] = r == RunMission ? 1 : r == playScenario ? 2 : r == UpdateMouseStateCallback ? 3 : 0;
  }
  return application->numCallbacks;
}

// The two callbacks' globals set: scenarioCallback (0) and interfaceUpdateCallback (1); 2 setupCallback.
PROBE int32_t probe_ms_callback_set(int32_t which) {
  aCallback* c = which == 0 ? scenarioCallback : which == 1 ? interfaceUpdateCallback : setupCallback;
  return c != nullptr;
}

// A posted WM_CLOSE (run's state 16): 1 if one is waiting, taken.
PROBE int32_t probe_ms_closed() {
  DisplayMessage m{};
  int32_t n = 0;
  while (winput::peek(&m)) n += m.message == WM_CLOSE;
  return n;
}

// The calls: 0 init(name), 1 initAgain(name), 2 SetupNextSegment(segment), 3 init(), 4 destroy, 5 run, 6 playScenario,
// 7 RunMission.
PROBE int32_t probe_ms_call(int32_t which, char* name, int32_t segment) {
  switch (which) {
    case 0: return msMission.init(name);
    case 1: return msMission.initAgain(name);
    case 2: return msMission.SetupNextSegment(segment);
    case 3: return msMission.init();
    case 4: msMission.destroy(); return 0;
    case 5: return msMission.run();
    case 6: playScenario(); return 0;
    case 7: RunMission(); return 0;
    default: return -1;
  }
}

// RunMission's clock: stopTime, prevStart and countsPerSecond (low words); frameLength back as bits.
PROBE void probe_ms_clock(uint32_t stop, uint32_t prev, uint32_t counts) {
  shell.stopTime = stop, shell.prevStart = prev, shell.countsPerSecond = counts;
}
PROBE uint32_t probe_ms_frame_length() {
  uint32_t b = 0;
  std::memcpy(&b, &shell.frameLength, 4);
  return b;
}

// The scenario run reads at state 7 and in the sound's end: none (0), or one with its noise (+0x29c).
PROBE void probe_ms_scenario(int32_t on, int32_t noise) {
  static Scenario* s = nullptr;
  if (s == nullptr) s = static_cast<Scenario*>(::operator new(sizeof(Scenario)));
  std::memset(static_cast<void*>(s), 0, sizeof(Scenario));
  s->noise = noise;
  events.scenario = on ? s : nullptr;
}

// Mission's words set: 0 state, 1 movieId, 2 scenarioId, 3 over, 4 waitTime (bits).
PROBE void probe_ms_set(int32_t k, int32_t v) {
  switch (k) {
    case 0: msMission.state = v; break;
    case 1: msMission.movieId = v; break;
    case 2: msMission.scenarioId = v; break;
    case 3: msMission.over = v; break;
    case 4: std::memcpy(&msMission.waitTime, &v, 4); break;
    default: break;
  }
}

// The mission's logistics made now (as init made it), from probe_ms_next_logistics's numbers.
PROBE void probe_ms_make_logistics() {
  msMission.logistics = globalLogPtr = missionHooks.newLogistics();
}

PROBE void probe_ms_free() {
  if (msMission.heap != nullptr) {
    delete msMission.heap;
    msMission.heap = nullptr;
  }
  if (msMission.file != nullptr) {
    delete msMission.file;
    msMission.file = nullptr;
  }
  delete msMade;
  msMade = nullptr;
  msMission.logistics = globalLogPtr = nullptr;
  events.mission = nullptr;
}

// ---- The whole run (tests/differential/test_mission_run.py): StartScenario on a mission Scenario::init loads straight
// through, run, the results screen's end and EndScenario, on test_scninit_finish.py's world (probe_si_env on).
namespace {
std::vector<uint8_t> mrPixels, mrFont;
aFont mrDots;
// A font of one dot for every letter (tests/test_missionres_bounds.cpp's).
std::vector<uint8_t> dotFont() {
  constexpr uint32_t count = 256, glyph = 4 + 2, tableEnd = 0x10 + count * 4;
  std::vector<uint8_t> f(tableEnd + count * glyph, 0);
  auto put = [&](uint32_t at, uint32_t v) { std::memcpy(f.data() + at, &v, 4); };
  put(0, 0x2e31);
  put(4, count);
  put(8, 2);
  for (uint32_t k = 0; k < count; ++k) {
    const uint32_t at = tableEnd + k * glyph;
    put(0x10 + k * 4, at);
    put(at, 1);
    f[at + 4] = f[at + 5] = 0x77;
  }
  return f;
}
}  // namespace

// The GUI on the application now in use: the GUI heap, the art file, a 640 by 480 screen, its timers, dot fonts, the
// line font, the main window (as the interface makes it) and the write folder.
// Whether the tactical map has a text window of aObject's own fields (test_mission_flow.py's; the original's has one).
PROBE void probe_mrun_text_window(int32_t on) { mrTextWindow = on != 0; }

PROBE int32_t probe_mrun_gui(const char* artPak, const char* writeFolder) {
  setWriteFolder(writeFolder);
  if (guiHeap == nullptr) {
    guiHeap = new UserHeap;
    if (guiHeap->init(0x400000, "GuiHeap") != 0) return 1;
  }
  artFile = new PacketFile;
  if (artFile->open(artPak) != 0) return 2;
  application->screenWidth = 640;
  application->screenHeight = 480;
  application->numCallbacks = 0;
  application->timerManager = new aTimerManager;
  application->timerManager->Init();
  screenPort = new aPort;
  screenPort->init(640, 480);
  mrPixels.assign(640 * 480, 0);
  screenPort->bitmap()->buffer = mrPixels.data();
  auto* screen = new aObject;
  if (screen->init(0, 0, 640, 480, nullptr) != 0) return 3;
  events.screenWindow = screen;
  mrFont = dotFont();
  mrDots.data = mrFont.data();
  for (int i = 0; i < 256; ++i) mrDots.colors[i] = uint8_t(i);
  aFont** f = &guiFonts.systemFont;
  for (int k = 0; k < 27; ++k) f[k] = &mrDots;
  lineFont = new Font;
  lineFont->height = 8;
  for (auto& l : lineFont->letters) l = Font::NOT_LOOKED_UP;
  terrainHooks.tacticalMapInit = [](TacticalMap* map) {  // stands in for TacticalMap::init 0x7406c0, through terrainHooks.tacticalMapInit
    map->mapPort = new aPort;
    map->mapPort->init(160, 120);
    if (map->text == nullptr && mrTextWindow) {  // the text window the results screen's init takes: a window of aObject's own fields
      map->text = new PlainText;
      map->text->aObject::init(10, 0x15b, 0xc4, 0x59, nullptr);
    }
    return int32_t(0);
  };
  cameraHooks.destroyMainHolder = [] {  // CameraList::destroy 0x6b0330 deletes the main window (the original's 0x6b03aa)
    if (mainHolder == nullptr) return;
    mainHolder->destroy();
    delete mainHolder;
    mainHolder = nullptr;
  };
  mainHolder = new aMainWindow;
  return mainHolder->init() != 0 ? 4 : 0;
}

// StartScenario(name), then whether a scenario is up.
PROBE int32_t probe_mrun_start(const char* name) {
  static char held[0x50];
  if (mainHolder == nullptr) {  // the interface's main window (aMainWindow, 0x6ae19f): EndScenario let the last one go
    mainHolder = new aMainWindow;
    if (mainHolder->init() != 0) return -1;
  }
  std::snprintf(held, sizeof held, "%s", name);
  msMission.StartScenario(held);
  return events.scenario != nullptr;
}

// The results screen's timer 10 (handleEvent 0x72cc10), as the screen's own timer ends it.
PROBE int32_t probe_mrun_timer10() {
  auto* screen = static_cast<MissionResultsScreen*>(msMission.resultsScreen);
  if (screen == nullptr) return 0;
  aEvent ev;
  ev.clear();
  ev.type = EVENT_TIMER;
  ev.wParam = 10;
  screen->handleEvent(&ev);
  return 1;
}

// A network game from here on (MPlayer the probe's, its held flag), or none.
PROBE void probe_mrun_net(int32_t on, int32_t held) {
  msNet = MultiPlayer{};
  msNet.held = held;
  events.MPlayer = on ? &msNet : nullptr;
  // MultiPlayer::destroy 0x609400 and delete 0x604e80 logged as 13 (msNet is not on a heap)
  multiPlayerHooks.deleteMultiPlayer = on ? [](MultiPlayer*) { log({13}); } : nullptr;
}

// The scenario's script name (+0x160) and noise (+0x29c).
PROBE int32_t probe_mrun_scenario(char* script) {
  if (events.scenario == nullptr) return -1;
  std::memcpy(script, events.scenario->scenarioScript, 0x50);
  return events.scenario->noise;
}

// After the calls: scenarioCallback and interfaceUpdateCallback set, a scenario, gamePaused, nextGameState, Solo,
// gameOver, LastLogisticsMissionState, StartingResourcePoints == ResourcePoints, scenarioResult,
// EventsToMissionResultsScreen, MPlayer's chat callback LogisticsChatCallback's, MPlayer set, the application's
// +0x4c8 and +0xae0, the main window up.
PROBE int32_t probe_mrun_state(int32_t* out) {
  const int32_t v[] = {scenarioCallback != nullptr, interfaceUpdateCallback != nullptr, events.scenario != nullptr,
                       events.gamePaused, int32_t(nextGameState), Solo, gameOver, LastLogisticsMissionState,
                       StartingResourcePoints == ResourcePoints, int32_t(events.scenarioResult),
                       events.EventsToMissionResultsScreen, msNet.chatCallback == logisticsChat,
                       events.MPlayer != nullptr, application->field4c8, application->fieldae0,
                       mainHolder != nullptr};
  std::memcpy(out, v, sizeof v);
  return int32_t(sizeof v / sizeof v[0]);
}

PROBE void probe_mrun_paused(int32_t v) { events.gamePaused = v; }
PROBE void probe_mrun_noise(int32_t v) {
  if (events.scenario != nullptr) events.scenario->noise = v;
}
