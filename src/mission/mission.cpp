// mission\mission.cpp (L:\mcx\mission\mission.cpp).
#include "mission/mission.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/sessionmanager.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "Color/Color.h"
#include "crt/qsort.h"
#include "Camera/camera.h"
#include "Camera/viewwin.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "crt/splitpath.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/writefolder.h"
#include "Engine/celement.h"
#include "Object/cmponent.h"
#include "Object/objtype.h"
#include "Lib/aError.h"
#include "logistics/loggen.h"
#include "logistics/logdlg.h"
#include "logistics/logistics.h"
#include "Object/mover.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Vfx/sprites.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "Smacker/smacker.h"
#include "Vfx/vfx.h"
#include "Vfx/vfx3d.h"
#include "iface/iface.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/display.h"
#include "gui/mouse.h"
#include "gui/winput.h"
#include "main.h"
#include "mission/scenario.h"
#include "network/multplyr.h"

int32_t gameOver = 0;
uint32_t nextGameState = 0;
aCallback* interfaceUpdateCallback = nullptr;  // 0x00808788
aCallback* scenarioCallback = nullptr;         // 0x00808784
int32_t Solo = 0;
int32_t isMPlayerGame = 0;
MissionResultsHooks missionResultsHooks;
MissionHooks missionHooks;
uint32_t lastScenario = 0;              // 0x008087a4
int32_t playingLogisticsMusic = 0;      // 0x008087ac
int32_t featureMusicPlaying = 0;        // 0x008087a0
float totalLogisticsTime = 0.0f;        // 0x008087b4
float totalScenarioTime = 0.0f;         // 0x008087b0
int32_t ResourcePoints = 0;             // 0x00808638
int32_t StartingResourcePoints = 0;     // 0x0080863c
int32_t LastLogisticsMissionState = 0;  // 0x00808640
int32_t launchedFromLobby = 0;          // 0x0080a850
aCallback* setupCallback = nullptr;     // 0x008087b8
void* globalLogPtr = nullptr;           // 0x00808634
SystemTime logisticsStart{};            // 0x00808758
SystemTime logisticsEnd{};              // 0x00808768
char CDmoviePath[80] = "data\\movies\\";

namespace {
MultiPlayer* netPlayer() { return static_cast<MultiPlayer*>(events.MPlayer); }

// FIX (A): docs/fixes.md (Mission): GetSystemTime, SystemTimeToFileTime, FileTimeToSystemTime and GetDriveTypeA.
void getSystemTime(SystemTime* out) {
  if (missionHooks.systemTime) {
    missionHooks.systemTime(out);
    return;
  }
  const auto now = std::chrono::system_clock::now();
  const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
  int64_t days = ms / 86400000;
  int64_t rest = ms % 86400000;
  if (rest < 0) rest += 86400000, --days;
  days += 719468;
  const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
  const int64_t doe = days - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int64_t month = mp < 10 ? mp + 3 : mp - 9;
  out->year = uint16_t(yoe + era * 400 + (month <= 2));
  out->month = uint16_t(month);
  out->day = uint16_t(doy - (153 * mp + 2) / 5 + 1);
  out->dayOfWeek = uint16_t((days - 719468 + 4) % 7 < 0 ? (days - 719468 + 4) % 7 + 7 : (days - 719468 + 4) % 7);
  out->hour = uint16_t(rest / 3600000);
  out->minute = uint16_t(rest / 60000 % 60);
  out->second = uint16_t(rest / 1000 % 60);
  out->milliseconds = uint16_t(rest % 1000);
}

int64_t daysFrom1601(int64_t y, int64_t m, int64_t d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 584388;  // 1601-03-01 counts from 0000-03-01
}

bool systemTimeToFileTime(const SystemTime& st, uint32_t ft[2]) {
  static const uint8_t monthDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (st.year < 1601 || st.year > 30827 || st.month < 1 || st.month > 12 || st.hour > 23 || st.minute > 59 ||
      st.second > 59 || st.milliseconds > 999)
    return false;
  const bool leap = (st.year % 4 == 0 && st.year % 100 != 0) || st.year % 400 == 0;
  if (st.day < 1 || st.day > monthDays[st.month - 1] + (st.month == 2 && leap)) return false;
  const int64_t days = daysFrom1601(st.year, st.month, st.day) - daysFrom1601(1601, 1, 1);
  const uint64_t t = ((((uint64_t(days) * 24 + st.hour) * 60 + st.minute) * 60 + st.second) * 1000 + st.milliseconds) *
                     10000;
  ft[0] = uint32_t(t);
  ft[1] = uint32_t(t >> 32);
  return true;
}

bool fileTimeToSystemTime(const uint32_t ft[2], SystemTime* st) {
  const uint64_t t = uint64_t(ft[1]) << 32 | ft[0];
  if (t >> 63) return false;
  const uint64_t ms = t / 10000;
  const int64_t day = int64_t(ms / 86400000);
  const uint64_t rest = ms % 86400000;
  int64_t y = 1601, m = 1;
  int64_t left = day;
  for (;;) {
    const int64_t len = daysFrom1601(y + 1, 1, 1) - daysFrom1601(y, 1, 1);
    if (left < len) break;
    left -= len, ++y;
  }
  while (m < 12 && left >= daysFrom1601(y, m + 1, 1) - daysFrom1601(y, m, 1)) left -= daysFrom1601(y, m + 1, 1) -
                                                                                     daysFrom1601(y, m, 1), ++m;
  st->year = uint16_t(y);
  st->month = uint16_t(m);
  st->day = uint16_t(left + 1);
  st->dayOfWeek = uint16_t((day + 1) % 7);  // 1601-01-01 was a Monday
  st->hour = uint16_t(rest / 3600000);
  st->minute = uint16_t(rest / 60000 % 60);
  st->second = uint16_t(rest / 1000 % 60);
  st->milliseconds = uint16_t(rest % 1000);
  return true;
}

uint32_t driveType(const char* root) { return missionHooks.driveType ? missionHooks.driveType(root) : 1; }

void freeFitFile(FitIniFile*& file) {
  delete file;  // 0x006490d0, 0x006453d0
  file = nullptr;
}

// 0x00729e8b..0x00729f84, 0x0072a024..0x0072a0c7 (and initAgain's): "Movie%d" / "Scenario%d" into the heap.
int32_t readNames(FitIniFile* file, UserHeap* heap, const char* format, char** names, uint32_t count) {
  for (int32_t i = 0; i < int32_t(count); ++i) {
    char key[0x20], text[0x64];
    std::snprintf(key, sizeof key, format, i);
    const int32_t result = file->readIdString(key, text, 0x63);
    if (result != 0) return result;
    const size_t length = std::strlen(text) + 1;
    names[i] = static_cast<char*>(heap->malloc(uint32_t(length)));
    std::strncpy(names[i], text, length);
  }
  return 0;
}

// operator new 0x007602a4 for a heap's table of names. FIX (A): a pointer's own size (docs/fixes.md, Mission).
char** newNames(UserHeap* heap, uint32_t count) {
  char** names = static_cast<char**>(heap->malloc(count * uint32_t(sizeof(char*))));
  if (names) std::memset(names, 0, count * sizeof(char*));
  return names;
}

void resetDisplay() {
  const int32_t h = application->height();  // vtable +0x10
  application->resetDirectDraw(application->width(), h, 8);  // +0xc, 0x60df40
}

aCallback* newCallback() {
  aCallback* callback = new aCallback;  // 0x615770, 0x6157c0
  return callback;
}

void* newLogistics() {
  void* log = missionHooks.newLogistics ? missionHooks.newLogistics() : nullptr;
  return log;
}
}

namespace {
char emptyName[1] = {};
// FIX (A): docs/fixes.md (Mission).
char* nameAt(char** table, uint32_t count, int32_t i) {
  if (table == nullptr || uint32_t(i) >= count || table[i] == nullptr) return emptyName;
  return table[i];
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00729ae0 ?playScenario@@YAXXZ (playScenario)
void playScenario() {
  globalPane = screenPort->frame();  // 0x60cbe0
  globalWindow = screenPort->frame()->window;
  if (events.scenario != nullptr && events.scenarioResult == 0) events.scenarioResult = events.scenario->run();
  if (soundSystem != nullptr && useSound != 0) soundSystem->update();
}

// MCX.EXE 2.99.7.2601 @ 0x00729b40 ?RunMission@@YAXXZ (RunMission)
void RunMission() {
  events.mission->run();
  if (events.scenario != nullptr) return;
  const uint32_t ticks = uint32_t(shell.stopTime) - uint32_t(shell.prevStart);
  shell.frameLength = float(double(ticks) / double(int32_t(uint32_t(shell.countsPerSecond))));
}

// MCX.EXE 2.99.7.2601 @ 0x00729b90 ?init@Mission@@QAEJPAD@Z (Mission::init)
int32_t Mission::init(char* name) {
  if (shell.globalGameSegment != 0) {
    // 0x0072a40c
    events.cheatsOn = 1;
    init();
    file = new FitIniFile;
    if (file == nullptr) return 3;
    FullPathFileName path;
    path.init(missionPath, name, ".fit");
    int32_t result = file->open(path, READ, 0x32);
    if (result != 0) return result;
    if ((result = file->seekBlock("HeapInfo")) != 0) return result;
    if ((result = file->readIdULong("HeapSize", heapSize)) != 0) return result;
    heap = new UserHeap;
    if (heap == nullptr) return int32_t(0xfacc0002);
    if ((result = heap->init(heapSize, nullptr)) != 0) return result;
    if ((result = file->seekBlock("Movies")) != 0) return result;
    if ((result = file->readIdULong("NumMovies", numMovies)) != 0) return result;
    movies = newNames(heap, numMovies);
    if (movies == nullptr) return int32_t(0xfacc0003);
    if ((result = readNames(file, heap, "Movie%d", movies, numMovies)) != 0) return result;
    if (file->readIdFloat("WaitTime", waitTime) != 0) waitTime = 120.0f;
    if ((result = file->seekBlock("Scenarios")) != 0) return result;
    if ((result = file->readIdULong("NumScenarios", numScenarios)) != 0) return result;
    scenarios = newNames(heap, numScenarios);
    if (scenarios == nullptr) return int32_t(0xfacc0003);
    if ((result = readNames(file, heap, "Scenario%d", scenarios, numScenarios)) != 0) return result;
    return SetupNextSegment(shell.globalGameSegment);
  }
  init();
  getSystemTime(&logisticsStart);
  file = new FitIniFile;
  if (file == nullptr) return 3;
  FullPathFileName path;
  path.init(missionPath, name, ".fit");
  int32_t result = file->open(path, READ, 0x32);
  if (result != 0) return result;
  if ((result = file->seekBlock("Control")) != 0) return result;
  uint32_t numCampaigns = 0;
  if ((result = file->readIdULong("NumCampaigns", numCampaigns)) != 0) return result;
  char campaignFile[0x50] = {};  // FIX (A): docs/fixes.md (Mission): read only with one campaign
  if (numCampaigns <= 1) {
    if ((result = file->seekBlock("Campaign0")) != 0) return result;
    if ((result = file->readIdString("CampaignFile", campaignFile, 0x4f)) != 0) return result;
  }
  if (file != nullptr) {
    file->close();  // +0xc
    freeFitFile(file);
  }
  char drive[3], dir[0x100], fname[0x100], ext[0x100];
  crt_splitpath(campaignFile, drive, dir, fname, ext);  // 0x761c49
  path.init(missionPath, fname, ".fit");
  file = new FitIniFile;
  if (file == nullptr) return 3;
  if ((result = file->open(path, READ, 0x32)) != 0) return result;
  if ((result = file->seekBlock("HeapInfo")) != 0) return result;
  if ((result = file->readIdULong("HeapSize", heapSize)) != 0) return result;
  heap = new UserHeap;
  if (heap == nullptr) return int32_t(0xfacc0002);
  if ((result = heap->init(heapSize, nullptr)) != 0) return result;
  if ((result = file->seekBlock("Movies")) != 0) return result;
  if ((result = file->readIdULong("NumMovies", numMovies)) != 0) return result;
  if (file->readIdBoolean("InDemo", InDemo) != 0) InDemo = 0;
  if (fileExists("ixtlriimceourl")) events.cheatsOn = 1;
  if (numMovies != 0) {
    movies = newNames(heap, numMovies);
    if (movies == nullptr) return int32_t(0xfacc0003);
    if ((result = readNames(file, heap, "Movie%d", movies, numMovies)) != 0) return result;
  } else {
    movies = nullptr;
  }
  if (file->readIdFloat("WaitTime", waitTime) != 0) waitTime = 120.0f;
  if ((result = file->seekBlock("Scenarios")) != 0) return result;
  if ((result = file->readIdULong("NumScenarios", numScenarios)) != 0) return result;
  if ((result = file->readIdULong("LastScenario", lastScenario)) != 0) return result;
  scenarios = newNames(heap, numScenarios);
  if (scenarios == nullptr) return int32_t(0xfacc0003);
  if ((result = readNames(file, heap, "Scenario%d", scenarios, numScenarios)) != 0) return result;
  if (MasterComponentList == nullptr) {
    // 0x0072a0d4
    FullPathFileName gameSys;
    gameSys.init(missionPath, "gamesys", ".fit");
    FitIniFile* sys = new FitIniFile;
    if (sys == nullptr) Fatal(0xfaaf0001, " Game System File ", nullptr);
    result = sys->open(gameSys, READ, 0x32);
    Assert(result == 0, uint32_t(result), " Could not open GameSys.Fit file ", nullptr);
    result = sys->seekBlock("General");
    Assert(result == 0, uint32_t(result), " Could not find General Block in GameSys ", nullptr);
    float maxVisualRange = 0, maxWeaponRange = 0, baseSensorRange = 0;
    result = sys->readIdFloat("MaxVisualRange", maxVisualRange);
    Assert(result == 0, uint32_t(result), " Could not find MaxVisualRange in GameSys ", nullptr);
    result = sys->readIdFloat("MaxWeaponRange", maxWeaponRange);
    Assert(result == 0, uint32_t(result), " Could not find MaxWeaponRange in GameSys ", nullptr);
    const int32_t sensorResult = sys->readIdFloat("BaseSensorRange", baseSensorRange);
    Assert(sensorResult == 0, uint32_t(sensorResult), " Could not find BaseSensorRange in GameSys ", nullptr);
    sys->close();  // +0xc; never deleted
    FullPathFileName compBas;
    compBas.init(objectPath, "compbas", ".csv");
    result = initMasterComponentListEXCEL(compBas, 0xff, maxVisualRange / maxWeaponRange, baseSensorRange);
    Assert(result == 0, uint32_t(sensorResult), " Could not load compBas.csv ", nullptr);  // 0x72a236: ebx
  }
  // 0x0072a25b
  logistics = globalLogPtr = newLogistics();
  if (missionHooks.logisticsInit) missionHooks.logisticsInit(logistics);
  if (launchedFromLobby == 0) {
    SetupNextSegment(shell.globalGameSegment);
    return 0;
  }
  Assert(events.MPlayer != nullptr, 0, nullptr, nullptr);
  state = 3;
  if (static_cast<MultiPlayer*>(events.MPlayer)->setupLobbyGame() != 0) {
    char text[0xfe];
    cLoadString(thisInstance, 0x370, text, 0xfe);
    if (missionHooks.lobbyFailedDialog) missionHooks.lobbyFailedDialog(globalLogPtr, text);
    logFields.currentScreen = logFields.mainScreen;
    logFields.screenState = 1;
    if (missionHooks.showLogScreen) missionHooks.showLogScreen(globalLogPtr, 0, 0);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0072a7a0 ?initAgain@Mission@@QAEJPAD@Z (Mission::initAgain)
int32_t Mission::initAgain(char* name) {
  FullPathFileName path;
  path.init(missionPath, name, ".fit");
  FitIniFile* f = new FitIniFile;
  if (f == nullptr) return 3;
  int32_t result = f->open(path, READ, 0x32);
  if (result != 0) return result;
  if ((result = f->seekBlock("HeapInfo")) != 0) return result;
  if ((result = f->readIdULong("HeapSize", heapSize)) != 0) return result;
  if (heap != nullptr) {
    delete heap;  // 0x647ed0, 0x7602b2
    movies = scenarios = nullptr;  // FIX (A): docs/fixes.md (Mission): the tables were in that heap
  }
  heap = new UserHeap;
  if (heap == nullptr) return int32_t(0xfacc0002);
  if ((result = heap->init(heapSize, nullptr)) != 0) return result;
  if ((result = f->seekBlock("Movies")) != 0) return result;
  if ((result = f->readIdULong("NumMovies", numMovies)) != 0) return result;
  if (numMovies != 0) {
    movies = newNames(heap, numMovies);
    if (movies == nullptr) return int32_t(0xfacc0003);
    if ((result = readNames(f, heap, "Movie%d", movies, numMovies)) != 0) return result;
  } else {
    movies = nullptr;
  }
  if (f->readIdFloat("WaitTime", waitTime) != 0) waitTime = 120.0f;
  if ((result = f->seekBlock("Scenarios")) != 0) return result;
  if ((result = f->readIdULong("NumScenarios", numScenarios)) != 0) return result;
  if ((result = f->readIdULong("LastScenario", lastScenario)) != 0) return result;
  scenarios = newNames(heap, numScenarios);
  if (scenarios == nullptr) return int32_t(0xfacc0003);
  if ((result = readNames(f, heap, "Scenario%d", scenarios, numScenarios)) != 0) return result;
  delete f;  // 0x6490d0, 0x6453d0
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0072ab70 ?SetupNextSegment@Mission@@QAEJJ@Z (Mission::SetupNextSegment)
int32_t Mission::SetupNextSegment(int32_t segment) {
  char block[0x34];
  std::snprintf(block, sizeof block, "GameSegment%d", segment);
  int32_t result = file->seekBlock(block);
  if (result != 0) return result;
  if ((result = file->readIdULong("GameState", reinterpret_cast<uint32_t&>(state))) != 0) return result;
  if ((result = file->readIdULong("SmackerMovieId", reinterpret_cast<uint32_t&>(movieId))) != 0) return result;
  if ((result = file->readIdULong("ScenarioId", reinterpret_cast<uint32_t&>(scenarioId))) != 0) return result;
  if ((result = file->readIdULong("NextGameState", nextGameState)) != 0) return result;
  if (shell.globalGameSegment == 0) {
    if (missionHooks.getCurrentMission) missionHooks.getCurrentMission(logistics);
    return 0;
  }
  state = 0xb;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0072ac20 ?init@Mission@@QAEJXZ (Mission::init)
int32_t Mission::init() {
  state = 0;
  resultsScreen = nullptr;
  heap = nullptr;
  field04 = nullptr;
  file = nullptr;
  logistics = nullptr;
  if (runCallback == nullptr) {
    aCallback* callback = newCallback();
    runCallback = callback;
    callback->setExec(RunMission);
    application->addCallback(callback);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0072ac80 ?destroy@Mission@@QAEXXZ (Mission::destroy)
void Mission::destroy() {
  // FIX (bug): docs/fixes.md (Mission::destroy): a results screen still up is closed as moveOnButtonHandleEvent (0x0072c540) closes it.
  if (resultsScreen != nullptr) {
    aObject* const screen = resultsScreen;
    screen->destroy();
    delete screen;
    resultsScreen = nullptr;
  }
  if (heap != nullptr) {
    heap->destroy();
    delete heap;
    heap = nullptr;
    movies = scenarios = nullptr;  // FIX (A): docs/fixes.md (Mission)
  }
  if (file != nullptr) {
    file->close();  // +0xc
    freeFitFile(file);
  }
  if (field04 != nullptr) {
    delete field04;  // vtable +0 (1)
    field04 = nullptr;
  }
  for (aCallback** slot : {&scenarioCallback, &interfaceUpdateCallback}) {
    if (*slot == nullptr) continue;
    application->removeCallback(*slot);
    freeCallback(*slot);
    *slot = nullptr;
  }
  if (events.scenario != nullptr) {
    saveWindowStatus();
    events.scenario->destroy();
    delete events.scenario;
    events.scenario = nullptr;
  }
  if (runCallback != nullptr) {
    application->removeCallback(runCallback);
    freeCallback(runCallback);
    runCallback = nullptr;
  }
  if (globalLogPtr != nullptr) {
    if (logistics != nullptr && missionHooks.deleteLogistics) missionHooks.deleteLogistics(logistics, 0);  // 0x0072adc2
    logistics = nullptr;
    globalLogPtr = nullptr;
  }
  state = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0072af00 ?run@Mission@@QAEJXZ (Mission::run)
int32_t Mission::run() {
  shell.keepScreenBlack = 0;
  bool toLogistics = false;  // 0x0072b2e7
  switch (uint32_t(state)) {
    case 0:
      if (movieId == -1) break;
      if (nextGameState == 10) {
        state = 10;
        break;
      }
      if (shell.gFullScreen != 0) {
        resetDisplay();
        application->field4c8 = 1;
        application->activatePalette(gamePalette->rgb, 0, 0x100);  // 0x6151c0
      }
      toLogistics = true;
      break;
    case 3: {
      void* log = logistics;
      if (log != nullptr && logFields.currentScreen->IsShowing() == 0 && missionHooks.showLogScreen)
        missionHooks.showLogScreen(log, 1, 0);
      shell.escapedSmackerMovie = 0;
      shell.movieOver = 0;
      application->showCursor(1);
      if (soundSystem != nullptr) {
        if (log == nullptr) break;
        const bool onMain = logFields.currentScreen == logFields.mainScreen;
        if (onMain && playingLogisticsMusic != 1) {
          soundSystem->playDigitalMusic(0x17, true);
          playingLogisticsMusic = 1;
        }
        if (!onMain && playingLogisticsMusic != 2) {
          soundSystem->playDigitalMusic(0x16, true);
          playingLogisticsMusic = 2;
        }
      }
      if (log != nullptr && events.MPlayer != nullptr && scenarioHooks.processReceiveList)
        scenarioHooks.processReceiveList();  // 0x6065e0
      break;
    }
    case 6:
      if (events.MPlayer != nullptr && netPlayer()->sessionManager != nullptr && scenarioHooks.processReceiveList)
        scenarioHooks.processReceiveList();
      break;
    case 7:
      if (events.scenarioResult == 0 && over == 0) break;
      if (events.scenario->noise != 0) break;
      events.scenario->setupBonus();
      static_cast<MissionResultsScreen*>(resultsScreen)->activate();  // 0x72e820
      state = 6;
      playingLogisticsMusic = 0;
      break;
    case 10: {
      const int32_t movie = movieId;
      if (movie == -1) break;
      if (shell.escapedSmackerMovie == 0) {
        if (soundSystem != nullptr) soundSystem->stopDigitalMusic();
        FullPathFileName name;
        name.init(CDmoviePath, nameAt(movies, numMovies, movie), ".smk");  // FIX (A): docs/fixes.md (Mission)
        if (!fileExists(name) && movie == 1) {
          char drive[4] = {'C', ':', 0, 0};
          do {
            if (driveType(drive) == 5) name.init(drive, "\\data\\movies\\opening", ".smk");
            ++drive[0];
            if (fileExists(name)) break;
          } while (int8_t(drive[0]) <= 'Z');
        }
        application->startSmackerMovie(name, 0xfe000, nullptr, 1);
        state = 8;
        playingLogisticsMusic = 0;
        break;
      }
      shell.escapedSmackerMovie = 0;
      if (gameOver != 0) {
        state = 0x10;
        break;
      }
      if (shell.gFullScreen != 0) resetDisplay();
      playingLogisticsMusic = 0;
      toLogistics = true;
      break;
    }
    case 11: {
      if (scenarioId == -1) break;
      if (soundSystem != nullptr) soundSystem->stopDigitalMusic();
      char* name = events.MPlayer != nullptr && globalLogPtr != nullptr
                       ? logFields.networkMission  // +0x1904
                       : nameAt(scenarios, numScenarios, scenarioId);  // FIX (A): docs/fixes.md (Mission)
      StartScenario(name);
      application->showCursor(1);
      break;
    }
    case 8:
      if (application->smackerWindow != nullptr) break;  // +0xaec
      if (nextGameState == 10) {
        state = 10;
        ++movieId;
        if (movieId == 2) {
          nextGameState = 3;
        } else if (movieId == 5) {
          nextGameState = 0x10;
          state = 0x10;
        } else {
          nextGameState = 10;
        }
        break;
      }
      if (gameOver != 0) {
        state = 0x10;
        break;
      }
      if (shell.gFullScreen != 0) resetDisplay();
      toLogistics = true;
      break;
    case 13:
      if (application->smackerMovie != nullptr) break;  // +0xaf0
      if (nextGameState == 10) {
        const uint32_t was = uint32_t(movieId);
        movieId = int32_t(was + 1);
        if (was >= 1) {
          state = 10;
          nextGameState = 3;
        } else {
          state = 0xc;
          nextGameState = 10;
        }
        break;
      }
      if (InDemo != 0 && movieId == 2) {
        if (shell.gFullScreen != 0) resetDisplay();
        state = 0x14;
        break;
      }
      if (gameOver != 0 && movieId == 3) {
        state = 0x10;
        break;
      }
      if (shell.gFullScreen != 0) resetDisplay();
      toLogistics = true;
      break;
    case 16:
      winput::post(WM_CLOSE, 0, 0);  // PostMessageA(application->window(), ...). FIX (A): docs/fixes.md (Mission).
      break;
    case 20:
      if (events.featureScreen != nullptr && featureMusicPlaying == 0) {
        soundSystem->playDigitalMusic(8, false);
        featureMusicPlaying = 1;
      }
      if (events.featureScreen == nullptr) {
        File f;
        char name[0xfc];
        std::snprintf(name, sizeof name, "%s%s", artPath, "features.tga");
        if (f.open(name, READ, 0x32) != 0) {
          std::strcpy(name, "features.tga");
          if (f.open(name, READ, 0x32) != 0) {
            char message[0x100];
            std::snprintf(message, sizeof message, "Error reading '%s'", name);
            GeneralMsg(message);
            return 0;
          }
        }
        const uint32_t size = f.fileSize();
        if (size == 0) {
          char message[0x100];
          std::snprintf(message, sizeof message, "Error reading '%s'", name);
          GeneralMsg(message);
          return 0;
        }
        uint8_t* tga = static_cast<uint8_t*>(guiHeap->malloc(size));
        if (tga == nullptr) return 0;
        f.read(tga, int32_t(size));
        f.close();
        uint8_t* rgb = static_cast<uint8_t*>(guiHeap->malloc(0x300));
        for (int32_t i = 0; i < 0x100; ++i) {
          const uint8_t* bgr = tga + 0x12 + 3 * i;
          rgb[3 * i] = bgr[2] >> 2;
          rgb[3 * i + 1] = bgr[1] >> 2;
          rgb[3 * i + 2] = bgr[0] >> 2;
        }
        guiHeap->free(tga);
        application->showCursor(0);
        events.featureScreen = new aObject;  // 0x60e4e0, 0x60e440
        events.featureScreen->init(0, 0, 0x280, 0x1e0, nullptr);  // +4
        aPort* port = new aPort;  // 0x60c400, 0x60c440; never freed
        port->init("features.tga");
        port->copyTo(events.featureScreen->port()->frame(), 0, 0, 0);  // +0xe8
        events.screenWindow->addChild(events.featureScreen);  // +0x28
        events.featureScreen->ShowGUIWindow(1);  // +0xfc
        application->activatePalette(rgb, 0, 0x100);
        guiHeap->free(rgb);
      }
      if (events.featureScreenDone != 0) {
        events.screenWindow->removeChild(events.featureScreen);  // +0x2c
        delete events.featureScreen;  // vtable +0 (1)
        events.featureScreen = nullptr;
        state = 0x10;
      }
      break;
    default:
      break;
  }
  if (toLogistics) {
    state = 3;
    if (shell.globalGameSegment == 0 && missionHooks.getCurrentMission) missionHooks.getCurrentMission(logistics);
  }
  if (soundSystem != nullptr && (events.scenario == nullptr || events.EventsToMissionResultsScreen != 0))
    soundSystem->update();
  return 0;
}

namespace {
// 0x0072b884..0x0072b974: the time from logisticsStart to logisticsEnd, through FILETIMEs.
float logisticsSeconds() {
  uint32_t start[2] = {}, end[2] = {};  // FIX (A): docs/fixes.md (Mission): zero where the call fails
  systemTimeToFileTime(logisticsStart, start);
  systemTimeToFileTime(logisticsEnd, end);
  const double k = std::pow(2.0, 32.0);  // __CIpow
  const double endTime = double(int32_t(end[1])) * k + double(int32_t(end[0]));
  const double startTime = double(int32_t(start[1])) * k + double(int32_t(start[0]));
  const double q = (endTime - startTime) / k;
  const int32_t high = crt_ftol(q);
  const int32_t low = crt_ftol((q - double(high)) * k);
  const uint32_t span[2] = {uint32_t(low), uint32_t(high)};
  SystemTime st{};
  fileTimeToSystemTime(span, &st);
  return float(((double(st.hour) * 3600.0 + double(st.minute) * 60.0) + double(int32_t(st.second))) +
               double(int32_t(st.milliseconds) / 1000));
}

// 0x0072bda9..0x0072be1c: a new Logistics for the next phase.
void* startLogistics(Mission* mission) {
  getSystemTime(&logisticsStart);
  void* log = newLogistics();
  mission->logistics = log;
  globalLogPtr = log;
  Assert(log != nullptr, 0, " Could not start logistics phase ", nullptr);
  if (missionHooks.logisticsInit) missionHooks.logisticsInit(log);
  return log;
}

void loadCampaign(void* log, const char* name, int32_t a) {
  if (missionHooks.loadCampaign) missionHooks.loadCampaign(log, name, ".pkk", a, 0);
  if (missionHooks.setUpBriefingScreen) missionHooks.setUpBriefingScreen(log, 0);
}
}

// MCX.EXE 2.99.7.2601 @ 0x0072b720 ?StartScenario@Mission@@QAEXPAD@Z (Mission::StartScenario)
void Mission::StartScenario(char* name) {
  if (Solo == 0 && events.MPlayer == nullptr && missionHooks.checkForCDInDrive)
    missionHooks.checkForCDInDrive(events.CurPlanet, 0);
  soundSystem->playBettySample(0x13);
  over = 0;
  MissionResultsScreen* results = new MissionResultsScreen;  // 0x60e4e0, vtable 0x784058
  resultsScreen = results;
  results->init();  // 0x72c5b0
  if (shell.globalGameSegment == 0 && missionHooks.prepareScenario)
    missionHooks.prepareScenario(globalLogPtr, name, "bridge");
  if (logistics != nullptr) {
    if (missionHooks.deleteLogistics) missionHooks.deleteLogistics(logistics, 1);  // 0x0072b7fd
    globalLogPtr = nullptr;
    logistics = nullptr;
  }
  getSystemTime(&logisticsEnd);
  totalLogisticsTime = logisticsSeconds();
  gamePalette->activate(0, 0);
  InitAlphaLookup(reinterpret_cast<VFX_RGB*>(gamePalette->rgb));
  application->field4c8 = 1;
  application->showCursor(0);
  scenarioCallback = newCallback();
  if (scenarioCallback == nullptr) Fatal(0, " No RAM for scenario Callback", nullptr);
  Scenario* made = new Scenario;  // 0x7602a4 (0x2ac), the inline constructor 0x0072b9ee:
  made->scriptHandle = -1;        // +0x1b0
  made->captureChance = 2;        // +0x21c
  made->timeLimit = -1;           // +0x290
  events.scenario = made;
  const int32_t result = events.scenario->init(shell.globalGameSegment == 0 ? const_cast<char*>("bridge") : name,
                                               nullptr);
  if (result != 0) Fatal(uint32_t(result), " Couldnt init scenario ", nullptr);
  interfaceStartScenario();  // 0x6d01c0
  loadWindowStatus();
  StartingResourcePoints = ResourcePoints;
  events.scenarioResult = 0;
  state = 7;
  waitTimer = waitTime;
  aRedrawScreen();
  scenarioCallback->setExec(playScenario);
  application->addCallback(scenarioCallback);
  if (interfaceUpdateCallback == nullptr) {
    interfaceUpdateCallback = newCallback();
    if (interfaceUpdateCallback == nullptr) Fatal(0, " No RAM for interface Callback", nullptr);
  }
  interfaceUpdateCallback->setExec(UpdateMouseStateCallback);  // 0x6c88a0
  application->addCallback(interfaceUpdateCallback);
}

// MCX.EXE 2.99.7.2601 @ 0x0072bc20 ?EndScenario@Mission@@QAEXXZ (Mission::EndScenario)
void Mission::EndScenario() {
  totalScenarioTime = events.scenarioTime;
  char unused[0x104];
  if (Solo == 0 && events.MPlayer == nullptr && missionHooks.checkForCDInDrive)
    missionHooks.checkForCDInDrive(events.CurPlanet, 0);
  if (Solo != 0) std::strcpy(unused, events.scenario->scenarioScript);  // +0x160, never read
  (void)unused;
  if (shell.globalGameSegment == 0 && events.MPlayer == nullptr) {
    char name[0x118];
    std::snprintf(name, sizeof name, "%s", events.scenario->scenarioScript);
    const int32_t result = missionHooks.writeBridge ? missionHooks.writeBridge(name) : 0;  // 0x7111e0
    if (result != 0) Fatal(uint32_t(result), " Unable to write Mission to Logistics Bridge File ", nullptr);
  }
  over = 0;
  if (setupCallback != nullptr) {
    freeCallback(setupCallback);
    setupCallback = nullptr;
  }
  application->removeCallback(scenarioCallback);
  freeCallback(scenarioCallback);
  scenarioCallback = nullptr;
  interfaceEndScenario();  // 0x6d0320
  somethingOnFire = 0;
  if (soundSystem != nullptr) soundSystem->purgeSoundSystem();
  events.scenario->getResourcePoints();
  if (events.scenario != nullptr) {
    events.scenario->destroy();
    delete events.scenario;
    events.scenario = nullptr;
  }
  const uint32_t result = events.scenarioResult;
  if (result > 3 && Solo != 0) {
    void* log = startLogistics(this);
    LastLogisticsMissionState = 0;
    state = 3;
    logFields.currentScreen->ShowGUIWindow(0);
    logFields.currentScreen = logFields.mainScreen;
    logFields.screenState = 1;
    if (missionHooks.showLogScreen) missionHooks.showLogScreen(log, 1, 1);
    Solo = 0;
    return;
  }
  if (result > 3 && uint32_t(scenarioId) == lastScenario) gameOver = 1;
  if (result < 3 && Solo != 0) {
    void* log = startLogistics(this);
    LastLogisticsMissionState = 0;
    state = 3;
    Solo = 1;
    logFields.missionNumber = 0;  // +0xc
    scenarioId = 0;
    movieId = 1;
    loadCampaign(log, "start1", 1);
    if (missionHooks.showLogScreen) missionHooks.showLogScreen(log, 1, 0);
    return;
  }
  if (shell.globalGameSegment != 0 || gameOver != 0) {
    state = 0x10;
    waitTimer = waitTime;
    scenarioId = -1;
    return;
  }
  void* log = startLogistics(this);
  if (MultiPlayer* net = netPlayer()) {
    LastLogisticsMissionState = 0;
    net->chatCallback = missionHooks.logisticsChat;  // LogisticsChatCallback 0x6fe650
    state = 3;
    logFields.currentScreen->ShowGUIWindow(0);
    logFields.currentScreen = logFields.mainScreen;
    logFields.screenState = 1;
    if (missionHooks.showLogScreen) missionHooks.showLogScreen(log, 1, 1);
    if (netPlayer()->held == 0) return;  // +0x3d0
    if (isMPlayerGame != 0 && missionHooks.killTheGame) missionHooks.killTheGame();
    if (events.MPlayer != nullptr) deleteMultiPlayer(static_cast<MultiPlayer*>(events.MPlayer));
    events.MPlayer = nullptr;
    return;
  }
  int32_t next = scenarioId;
  if (events.scenarioResult > 3) {
    ++next;
    logFields.missionNumber = next;
    scenarioId = next;
  } else {
    logFields.missionNumber = next;
  }
  movieId = next + 1;
  if (missionHooks.getCurrentMission) missionHooks.getCurrentMission(log);
  const int32_t mission = logFields.missionNumber;
  char name[0x20];
  if (events.scenarioResult > 3) {
    std::snprintf(name, sizeof name, "start%d", mission);
    loadCampaign(log, name, 0);
  } else {
    std::snprintf(name, sizeof name, "start%d", mission + 1);
    loadCampaign(log, name, 1);
  }
  if (missionHooks.showLogScreen) missionHooks.showLogScreen(log, 1, 0);
}

void missionGetCurrentMission(void*) { Logistics().getCurrentMission(); }
void missionShowLogScreen(void*, int32_t a, int32_t b) { Logistics().showLogScreen(a, b); }
int32_t missionSetUpBriefingScreen(void*, int32_t a) { return Logistics().setUpBriefingScreen(a); }
void missionDeleteLogistics(void*, int32_t) { Logistics().destroy(); }
// FIX (A): docs/fixes.md (Logistics::init): the facade has no state, so the block stays a Logistics of one byte, never freed.
void* missionNewLogistics() { return new Logistics; }
void missionLogisticsInit(void*) { Logistics().init(); }
void missionLobbyFailedDialog(void*, const char* text) { logLobbyFailedDialog(logFields.reusableDialog, text); }
int32_t missionPrepareScenario(void*, char* name, const char* bridge) { return Logistics().prepareScenario(name, bridge); }

int32_t missionLoadCampaign(void*, const char* name, const char* ext, int32_t a, int32_t b) {
  return Logistics().loadCampaign(name, ext, a, b);
}

namespace {
// theInterface +0x9c, and its +0x798. FIX (A): docs/fixes.md (Mission::saveWindowStatus): none with no interface
// or map (the original reads through address 0).
aObject* tacticalPanel() { return events.theInterface != nullptr ? events.theInterface->tacMap : nullptr; }
aObject* paletteWindow() {
  TacticalMap* map = events.theInterface != nullptr ? events.theInterface->tacMap : nullptr;
  return map != nullptr ? map->object798 : nullptr;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0072c170 ?saveWindowStatus@Mission@@QAEXXZ (Mission::saveWindowStatus)
void Mission::saveWindowStatus() {
  FitIniFile f;
  // FIX (A): docs/fixes.md (Mission): windows.tmp and windows.fit in the write folder.
  const std::string temp = inWriteFolder("windows.tmp"), saved = inWriteFolder("windows.fit");
  if (f.open(temp.c_str(), CREATE, 0x32) != 0) return;
  f.writeBlock("Info");
  if (mainHolder->GetPane(0) != nullptr && mainHolder->GetPane(0)->GetCamera() != nullptr)  // +0x150, +0x100
    f.writeIdBoolean("MainZoomed", mainHolder->GetPane(0)->GetCamera()->cameraScale != 100);  // +0xe0
  aObject* panel = tacticalPanel();
  f.writeIdBoolean("TacHidden", panel ? panel->IsHidden() : 0);  // +0x10c
  aObject* palette = paletteWindow();
  f.writeIdBoolean("ShowPalette", palette ? palette->IsShowing() : 0);  // +0x104
  f.close();
  std::remove(saved.c_str());
  std::rename(temp.c_str(), saved.c_str());
}

// MCX.EXE 2.99.7.2601 @ 0x0072c290 ?loadWindowStatus@Mission@@QAEXXZ (Mission::loadWindowStatus)
void Mission::loadWindowStatus() {
  FitIniFile f;
  mainHolder->SetTiled(0);  // +0x134
  aObject* panel = tacticalPanel();
  if (panel) panel->ShowGUIWindow(1);  // +0xfc
  mainHolder->ZoomActivePane();
  if (panel) panel->HideMe(0);  // +0x108
  if (f.open(inWriteFolder("windows.fit").c_str(), READ, 0x32) != 0) return;
  if (f.seekBlock("Info") == 0) {
    int32_t show = 0;  // ebp-0x4
    if (f.readIdBoolean("ShowPalette", show) != 0) show = 1;
    aObject* palette = paletteWindow();
    if (palette) palette->ShowGUIWindow(show);  // +0xfc
  }
  f.close();
}


namespace {
// The seven kill counts of a warrior (the original's +0xb0, an int every eight bytes in field6c).
int32_t warriorKills(const MechWarrior* w) {
  int32_t kills = 0;
  for (int32_t i = 0; i < 7; ++i) {
    int32_t v;
    std::memcpy(&v, w->field6c + 0x44 + 8 * i, sizeof v);
    kills += v;
  }
  return kills;
}
bool ptInRect(const GuiRect& r, int32_t x, int32_t y) {
  return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}
void playSample(uint32_t bite) {  // 0x73a6f0
  if (missionResultsHooks.sound) missionResultsHooks.sound(0, bite);
  if (soundSystem != nullptr) soundSystem->playDigitalSample(bite, 1, nullptr, 0, 0);  // FIX (A): docs/fixes.md (MissionResultsScreen)
}
void playBetty(uint32_t sample) {  // 0x73a5d0
  if (missionResultsHooks.sound) missionResultsHooks.sound(1, sample);
  if (soundSystem != nullptr) soundSystem->playBettySample(sample);
}
// theInterface +0xae: the screen's scroll rate (read as a signed word).
int32_t interfaceScrollRate() {
  if (events.theInterface == nullptr) return 0;  // FIX (A): docs/fixes.md (MissionResultsScreen).
  return events.theInterface->scrollStart;  // +0xae
}
}

int32_t aOpeningSmackerWindow::init(const GuiRect* r, const GuiPoint* at) {
  slid = 0;
  application->openingMovie = this;
  return aSmackerWindow::init(r, at);
}

void aOpeningSmackerWindow::display() {
  if (showing == 0) return;
  if (IsHidden() != 0 && slide == 0) return;
  if (slid < 1) {
    aSmackerWindow::display();
  } else {
    VFX_pane_copy(moviePane, 0, 0, frame(), 0, slid, -1);
    slid += 0x14;
  }
  if (height() + 0x14 <= slid) {
    destroy();
    delete this;
  }
}

void aOpeningSmackerWindow::endSmackerMovie() {
  SmackClose(smack);
  smack = nullptr;
  ++slid;
  application->openingMovie = nullptr;
}

void aOpeningSmackerWindow::escapeSmackerMovie() {
  slid += height();
  endSmackerMovie();
  application->smackerWindow->destroy();
  if (application->smackerWindow) delete application->smackerWindow;
  application->smackerWindow = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0072c4c0 ?ComparePilots@@YAHPBX0@Z (ComparePilots)
int32_t ComparePilots(const void* a, const void* b) {
  const int32_t x = static_cast<const PilotRecord*>(a)->score;
  const int32_t y = static_cast<const PilotRecord*>(b)->score;
  return x == y ? 0 : (x < y ? -1 : 1);
}

// MCX.EXE 2.99.7.2601 @ 0x0072c500 ?CompareCommanders@@YAHPBX0@Z (CompareCommanders)
int32_t CompareCommanders(const void* a, const void* b) {
  const int32_t x = *reinterpret_cast<const int32_t*>(static_cast<const char*>(a) + 0x4);
  const int32_t y = *reinterpret_cast<const int32_t*>(static_cast<const char*>(b) + 0x4);
  return x == y ? 0 : (x < y ? 1 : -1);
}

namespace {
void closeResultsScreen() {
  Mission* const mission = events.mission;
  if (mission == nullptr) return;  // FIX (A): docs/fixes.md (MissionResultsScreen).
  if (aObject* screen = mission->resultsScreen) {
    screen->destroy();
    delete screen;
    mission->resultsScreen = nullptr;
  }
}
}

// MCX.EXE 2.99.7.2601 @ 0x0072c540 ?moveOnButtonHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (moveOnButtonHandleEvent)
void moveOnButtonHandleEvent(aObject*, aEvent* event) {
  if (event->type == EVENT_LEFT_UP) closeResultsScreen();
}

// MCX.EXE 2.99.7.2601 @ 0x0072c580 ?PilotSwitchHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (PilotSwitchHandleEvent)
void PilotSwitchHandleEvent(aObject* object, aEvent* event) {
  if (event->type != EVENT_LEFT_DOWN) return;
  if (events.mission == nullptr || events.mission->resultsScreen == nullptr) return;  // FIX (A): docs/fixes.md.
  static_cast<MissionResultsScreen*>(events.mission->resultsScreen)
      ->drawMPPilots(static_cast<aToolButton*>(object)->pushed == 0);  // 0x72c590
}

namespace {
// grab 0x614910, AddTimer 0x615530, ReceiveClick 0x6179f0.
void startScroll(MissionResultsScreen* screen, aObject* arrow, int32_t direction) {
  application->grab(screen);  // 0x614910
  arrow->ShowGUIWindow(1);
  application->AddTimer(screen, 4, interfaceScrollRate(), 0, 0, 0);  // 0x615530
  screen->text->ReceiveClick(direction, 0);                         // 0x6179f0
}
}

// MCX.EXE 2.99.7.2601 @ 0x0072c5b0 ?init@MissionResultsScreen@@QAEJXZ (MissionResultsScreen::init)
int32_t MissionResultsScreen::init() {
  const int32_t error = aObject::init(0x28, 0xf, 0x230, 0x1bc, nullptr);  // 0x72c5c9
  Assert(error == 0, uint32_t(error), " error initializing mission results screen ", nullptr);
  const int32_t portError =
      port()->init(events.MPlayer != nullptr ? "mrm_bkgd.tga" : "mr_bkgd.tga");  // +0xe8, 0x60c6e0
  const bool portOk = portError == 0;
  Assert(portOk, uint32_t(portError), " error initializing mission results screen port ", nullptr);
  port4c4 = new aPort;
  Assert(port4c4 != nullptr, uint32_t(portError), " not enough memory to init mission results screen ", nullptr);
  port4c4->init("mr_ms00.tga");
  Assert(portOk, uint32_t(portError), " error initializing mission results screen display ", nullptr);
  moveOn = new aButton;
  Assert(moveOn != nullptr, uint32_t(portError), " not enough memory to init mission results screen ", nullptr);
  moveOn->init(0x1bc, 6, 0x6b, 0x12, nullptr);
  moveOn->setUpPicture("mr_ms01.tga");
  moveOn->setDownPicture("mr_ms02.tga");
  addChild(moveOn);
  moveOn->setEventRoutine(moveOnButtonHandleEvent);
  moveOn->SetTransparent(1);
  if (events.MPlayer != nullptr) {
    pilotSwitch = new aToolButton;
    Assert(pilotSwitch != nullptr, uint32_t(portError), " not enough memory to init mission results screen ", nullptr);
    pilotSwitch->init(0xe4, 0x1e, 0x148, 0xb, nullptr);
    pilotSwitch->setUpPicture("mrm_bkgd00.tga");
    pilotSwitch->setDownPicture("mrm_bkgd01.tga");
    pilotSwitch->framed = 0;
    pilotSwitch->draw();
    pilotSwitch->draw();
    addChild(pilotSwitch);
    pilotSwitch->setEventRoutine(PilotSwitchHandleEvent);
  }
  donePort = new aPort;
  Assert(donePort != nullptr, uint32_t(portError), " not enough memory to init mission results screen ", nullptr);
  failedPort = new aPort;
  Assert(failedPort != nullptr, uint32_t(portError), " not enough memory to init mission results screen ", nullptr);
  const int32_t doneError = donePort->init("guimr08.tga");
  Assert(doneError == 0, uint32_t(doneError), " error initializing mission results screen display elements ", nullptr);
  const int32_t failedError = failedPort->init("guimr07.tga");
  Assert(failedError == 0, uint32_t(failedError), " error initializing mission results screen display elements ", nullptr);
  nextTick = 0;
  if (events.MPlayer == nullptr) {
    upArrow = new aObject;
    upArrow->init(0, 0, 0xb, 0xb, nullptr);
    upArrow->port()->init("mfddbg04.tga");
    upArrow->ShowGUIWindow(0);
    addChild(upArrow);
    downArrow = new aObject;
    downArrow->init(0, 0, 0xb, 0xb, nullptr);
    downArrow->port()->init("mfddbg05.tga");
    downArrow->ShowGUIWindow(0);
    addChild(downArrow);
    upArrow->moveTo(0xcf, 0x15b, 0);
    scrollUp = GuiRect{0xcf, 0x15b, 0xda, 0x166};
    downArrow->moveTo(0xcf, 0x1a7, 0);
    scrollDown = GuiRect{0xcf, 0x1a7, 0xda, 0x1b2};
    scrollTab = GuiRect{0xcf, 0x169, 0xda, 0x1a4};
  }
  return failedError;
}

// MCX.EXE 2.99.7.2601 @ 0x0072ca00 ?destroy@MissionResultsScreen@@UAEXXZ (MissionResultsScreen::destroy)
void MissionResultsScreen::destroy() {
  events.EventsToMissionResultsScreen = 0;
  ::operator delete(pilots);  // 0x7602b2
  pilots = nullptr;
  for (aPort** slot : {&donePort, &failedPort}) {
    if (aPort* p = *slot) {
      p->destroy();  // +4
      delete p;      // 0x60c460, 0x60c420
      *slot = nullptr;
    }
  }
  for (aObject** slot : {reinterpret_cast<aObject**>(&moveOn), &upArrow, &downArrow,
                         reinterpret_cast<aObject**>(&pilotSwitch)}) {
    if (aObject* child = *slot) {
      removeChild(child);  // +0x2c
      child->destroy();    // +8
      delete child;
      *slot = nullptr;
    }
  }
  removeChild(text);  // +0x2c
  aObject::destroy();  // 0x60e6b0
  application->fieldae0 = 0;
  if (ended != 0 || events.scenario == nullptr) return;
  ended = 1;
  if (events.mission) events.mission->EndScenario();  // 0x72bc20; FIX (A): docs/fixes.md (MissionResultsScreen::destroy)
  Mission* const mission = events.mission;
  if (shell.globalGameSegment != 0) {
    events.gamePaused = 0;
    return;
  }
  if (gameOver == 0) {
    events.gamePaused = 0;
    if (mission) mission->state = 3;
    return;
  }
  if (InDemo != 0) {
    events.gamePaused = 0;
    if (mission) mission->movieId = 2, mission->state = 0x14;
    nextGameState = 0x14;
    return;
  }
  if (mission) mission->movieId = 3, mission->state = 0xa;
  nextGameState = 0xa;
  events.gamePaused = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0072cc10 ?handleEvent@MissionResultsScreen@@UAEXPAVaEvent@@@Z
void MissionResultsScreen::handleEvent(aEvent* event) {
  aObject::handleEvent(event);  // 0x60f950
  switch (event->type) {
    case EVENT_TIMER: {
      if (event->wParam == 4) {
        application->RemoveTimer(this, 4);  // 0x6155f0
        application->AddTimer(this, 5, interfaceScrollRate() / 5, 0, 0, 0);
      } else if (event->wParam != 5) {
        if (event->wParam == 10) closeResultsScreen();  // 0x72cc50
        return;
      }
      const int32_t px = event->x - globalX(), py = event->y - globalY();  // 0x72ccc2
      if (ptInRect(scrollUp, px, py)) {
        text->ReceiveClick(-1, 0);
      } else if (ptInRect(scrollDown, px, py)) {
        text->ReceiveClick(1, 0);
      }
      return;
    }
    case EVENT_LEFT_UP:
      application->RemoveTimer(this, 4);
      application->RemoveTimer(this, 5);
      application->release();  // 0x6149e0
      if (upArrow) upArrow->ShowGUIWindow(0);
      if (downArrow) downArrow->ShowGUIWindow(0);
      return;
    case EVENT_CHAR:
      if (event->key == 0x1b) skip = 1;  // 0x72cd30
      return;
    case EVENT_LEFT_DOWN: {
      if (events.MPlayer != nullptr) return;
      const int32_t px = event->x - globalX(), py = event->y - globalY();  // 0x72cd4b
      if (ptInRect(scrollUp, px, py)) {
        startScroll(this, upArrow, -1);
      } else if (ptInRect(scrollDown, px, py)) {
        startScroll(this, downArrow, 1);
      } else if (ptInRect(scrollTab, px, py)) {
        text->ReceiveClick(0, py - scrollTab.top);  // 0x72ce53
      }
      return;
    }
    default:
      return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0072cf00 ?display@MissionResultsScreen@@UAEXXZ (MissionResultsScreen::display)
void MissionResultsScreen::display() {
  uint8_t* const haze = gamePalette->getHazePalette(-7);  // 0x6b2400
  SCRNVERTEX corners[4] = {};
  const uint32_t w = uint32_t(application->width() - 1), h = uint32_t(application->height() - 1);
  corners[1].vx = w;
  corners[2].vx = w, corners[2].vy = h;
  corners[3].vy = h;
  VFX_translate_polygon(screenPort->frame(), 4, corners, haze);  // 0x773c30
  if (events.MPlayer == nullptr) {
    while (nextTick != 0 && (nextTick <= mouse.MouseTicks || skip != 0)) {  // 0x72cfcd
      switch (stage) {
        case 0:
          if (events.scenarioResult > 3 && Solo == 0) {
            drawRPs();
          } else {
            stage = 1;
          }
          break;
        case 1: drawStats(); break;
        case 2:
        case 3: drawObjectives(); break;
        case 4: drawPilots(); break;
        case 5: {
          text->ShowGUIWindow(1);
          if (text->textBuffer == nullptr || *text->textBuffer == 0) {
            char line[0x100];
            cLoadString(thisInstance, 0x361, line, 0xfe);
            text->fontSize = 1;
            text->Print(line, 0x1f);  // +0x134
          }
          text->draw();
          nextTick = 0;
          stage = 6;
          if (skip == 0) playSample(0x32);
          break;
        }
        default: break;
      }
    }
  }
  if (portValue != nullptr) portValue->copyTo(frameValue, 0, 0, 0);  // 0x60cb40
  for (int32_t i = 0; i < numChildren; ++i) childList[i]->display();
}

// MCX.EXE 2.99.7.2601 @ 0x0072d140 ?drawRPs@MissionResultsScreen@@IAEXXZ (MissionResultsScreen::drawRPs)
void MissionResultsScreen::drawRPs() {
  char line[0x100];
  FillBox(0x149, 9, 0x185, 0x14, 0x10);  // 0x60eec0
  const int32_t count = index;
  const int32_t shown = count * 1000;
  if (shown > resourcePoints) {
    std::snprintf(line, sizeof line, "%i", resourcePoints);  // 0x75f973 with 0x78d65c
    ++stage;
    index = 0;
    nextTick = uint32_t(MOUSE_REFRESH_RATE) + mouse.MouseTicks;
    if (skip == 0) playSample(0x43);
  } else {
    std::snprintf(line, sizeof line, "%i", shown);
    nextTick = uint32_t(MOUSE_REFRESH_RATE / 20) + mouse.MouseTicks;
    if (skip == 0) playSample(0x42);
    index = count + 1;
  }
  aFont::writeString(guiFonts.lgWhiteFont, port()->frame(), 0x14a, 10, reinterpret_cast<uint8_t*>(line), -1);
}

// MCX.EXE 2.99.7.2601 @ 0x0072d280 ?drawStats@MissionResultsScreen@@IAEXXZ (MissionResultsScreen::drawStats)
void MissionResultsScreen::drawStats() {
  char line[0x100];
  nextTick = uint32_t(MOUSE_REFRESH_RATE / 2) + mouse.MouseTicks;
  static const int32_t rows[5] = {0x33, 0x40, 0x4d, 0x5a, 0x67};
  if (index >= 0 && index <= 4) {  // 0x72d2a7
    std::snprintf(line, sizeof line, "%i", stats[index]);
    aFont::writeString(guiFonts.lgWhiteFont, port()->frame(), 0xcc, rows[index], reinterpret_cast<uint8_t*>(line), -1);
    if (index != 4) {
      ++index;
    } else {
      ++stage;
      index = 0;
      nextTick = uint32_t(MOUSE_REFRESH_RATE) + mouse.MouseTicks;
    }
  }
  if (skip == 0) playSample(0x47);
}

// MCX.EXE 2.99.7.2601 @ 0x0072d450 ?drawObjectives@MissionResultsScreen@@IAEXXZ
// FIX (A): docs/fixes.md (MissionResultsScreen): no scenario or objective table draws nothing.
void MissionResultsScreen::drawObjectives() {
  char bonus[0x200], header[0x200], section[0x200], line[0x100];
  const int32_t wantType = stage != 2 ? 1 : 0;  // 0x72d46e
  bool drew = false;
  cLoadString(thisInstance, 0x363, bonus, 0xfe);
  cLoadString(thisInstance, 0x360, header, 0xfe);
  cLoadString(thisInstance, 0x362, section, 0xfe);
  Scenario* const scenario = events.scenario;
  ScenarioObjective* const table = scenario != nullptr ? scenario->objectives : nullptr;
  const int32_t count = scenario != nullptr ? scenario->numObjectives : 0;
  if (table != nullptr && index >= 0 && index <= count) {
    ScenarioObjective absent = {};
    // FIX (A): docs/fixes.md (MissionResultsScreen): index 9 is past the 0x3f0 block of 9 objectives (0x72d450 reads it): zeros.
    ScenarioObjective* const objective = index < SCENARIO_MAX_OBJECTIVES ? &table[index] : &absent;
    if (int32_t(objective->type) == wantType) {  // 0x72d4ec
      drew = true;
      if (wantType == 1 && objectiveHeader == 0) {
        aFont::writeString(guiFonts.medBlueFont, port()->frame(), 0xf, cursorY, reinterpret_cast<uint8_t*>(section), -1);
        objectiveHeader = 1;
        cursorY += 0xe;
      }
      aFont* font = nullptr;
      switch (objective->status) {  // 0x72d56d
        case 0: font = guiFonts.greyFont; break;
        case 1:
          font = guiFonts.greenFont;
          donePort->copyTo(port()->frame(), 0xb, cursorY - 1, 0);
          break;
        case 2:
          font = guiFonts.redFont;
          failedPort->copyTo(port()->frame(), 0xb, cursorY - 1, 0);
          break;
        default: break;
      }
      if (font != nullptr) {
        const int32_t top = cursorY;
        aFont::writeString(font, port()->frame(), 0x17, top, reinterpret_cast<uint8_t*>(objective->name), -1);
        cursorY += 0xa;
        if (events.MPlayer == nullptr && objective->resource != 0) {
          std::snprintf(line, sizeof line, "%i %s", objective->resource, bonus);  // 0x7a1b98
          aFont::writeString(font, port()->frame(), 0x1d, cursorY, reinterpret_cast<uint8_t*>(line), -1);
          cursorY += 0xa;
        } else {
          cursorY += 3;
        }
      }
    }
    if (index == count) {  // 0x72d6e1
      if (events.MPlayer == nullptr && stage == 3 && objective->type == 3 && objective->resource > 0 &&
          events.scenarioResult > 3 && Solo == 0) {
        playBetty(0xa);
        aFont::writeString(guiFonts.blueFont, port()->frame(), 0xf, cursorY, reinterpret_cast<uint8_t*>(header), -1);
        cursorY += 0xb;
        donePort->copyTo(port()->frame(), 0xb, cursorY - 1, 0);
        aFont::writeString(guiFonts.greenFont, port()->frame(), 0x17, cursorY, reinterpret_cast<uint8_t*>(objective->name), -1);
        cursorY += 0xa;
        std::snprintf(line, sizeof line, "%i %s", objective->resource, bonus);
        aFont::writeString(guiFonts.greenFont, port()->frame(), 0x1d, cursorY, reinterpret_cast<uint8_t*>(line), -1);
        drew = true;
        cursorY += 0xb;
      }
      ++stage;
      index = 0;
    } else {
      index = index + 1;
    }
  } else {
    ++stage;  // FIX (A): docs/fixes.md (MissionResultsScreen).
    index = 0;
  }
  if (drew && events.MPlayer == nullptr) {  // 0x72d8b4
    if (skip == 0) playSample(0x47);
    nextTick = uint32_t(MOUSE_REFRESH_RATE) + mouse.MouseTicks;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0072d900 ?drawPilots@MissionResultsScreen@@IAEXXZ (MissionResultsScreen::drawPilots)
// FIX (A): docs/fixes.md (MissionResultsScreen): no pilot table draws nothing; no interface skips the icon.
void MissionResultsScreen::drawPilots() {
  char line[0x100];
  nextTick = uint32_t(MOUSE_REFRESH_RATE) + mouse.MouseTicks;
  const int32_t row = index;
  if (row == pilotCount) {
    index = 0;
    ++stage;
    return;
  }
  const PilotRecord* const record = pilots ? &pilots[row] : nullptr;
  MechWarrior* const pilot = record ? record->warrior : nullptr;
  if (pilot != nullptr) {  // 0x72d963
    const int32_t x = row < 6 ? 0xe8 : 0x18a;
    const int32_t y = row < 6 ? row * 0x42 + 0x2c : row * 0x42 - 0x160;
    const int32_t status = pilot->field34;
    const uint32_t statusText = status == 4 ? 0x356 : (x87BelowOrEqual(double(pilot->wounds), 0.0) ? 0x358 : 0x357);  // 0x72d9c2
    cLoadString(thisInstance, statusText, line, 0xfe);
    const int32_t textY = y + 3;
    aFont::writeString(guiFonts.whiteFont, port()->frame(), x + 3, textY, reinterpret_cast<uint8_t*>(line), -1);
    const int32_t rank = pilot->rank;
    if (rank >= 0 && rank <= 3) cLoadString(thisInstance, uint32_t(0x70 + rank), line, 0xfe);
    aFont* const rankFont = record->rank < rank ? guiFonts.yellowFont : guiFonts.whiteFont;
    aFont::writeString(rankFont, port()->frame(), x + 0x39, textY, reinterpret_cast<uint8_t*>(line), -1);
    std::snprintf(line, sizeof line, "%i", warriorKills(pilot));
    aFont::writeString(guiFonts.whiteFont, port()->frame(), x + 0x8c, textY, reinterpret_cast<uint8_t*>(line), -1);
    static const int32_t skillOrder[4] = {3, 0, 1, 2};  // StevesOrderLUT 0x7a166c
    const double range = double(MaxPilotSkill) - double(MinPilotSkill);
    int32_t barY = y + 0x18;
    for (const int32_t skill : skillOrder) {
      const int32_t start = record->skills[skill];
      const int32_t scaledStart = crt_ftol(double(crt_ftol(double(start) - double(MinPilotSkill)) * 0x37) / range);  // 0x72dbb3, 0x72dbc9
      const int32_t now = crt_ftol(double(pilot->skillLevel[skill]));  // 0x72dbdb
      const int32_t scaledNow = crt_ftol(double(crt_ftol(double(now) - double(MinPilotSkill)) * 0x37) / range);  // 0x72dbec, 0x72dc02
      PANE* pane = port()->frame();
      const int32_t right = x + 0x62;
      VFX_line_draw(pane, right, barY - 1, right, barY, 0, 0xe3);
      if (scaledStart == scaledNow) {
        const int32_t end = scaledStart + right, stop = end - 2;
        VFX_line_draw(port()->frame(), x + 99, barY - 2, stop, barY - 2, 0, 0xe3);
        AG_pixel_write(port()->frame(), end - 1, barY - 2, 0x10);
        VFX_line_draw(port()->frame(), end, barY - 2, end, barY + 1, 0, 0x10);
        AG_pixel_write(port()->frame(), end - 1, barY + 1, 0x10);
        VFX_line_draw(port()->frame(), end - 1, barY - 1, end - 1, barY, 0, 0xe3);
        VFX_line_draw(port()->frame(), x + 99, barY + 1, stop, barY + 1, 0, 0xe5);
        VFX_line_draw(port()->frame(), x + 99, barY - 1, stop, barY - 1, 0, 0xe4);
        VFX_line_draw(port()->frame(), x + 99, barY, stop, barY, 0, 0xe4);
      } else {
        const int32_t startEnd = scaledStart + right;
        const int32_t y2 = barY - 2;
        VFX_line_draw(port()->frame(), x + 99, y2, startEnd, y2, 0, 0xe3);
        VFX_line_draw(port()->frame(), x + 99, barY - 1, startEnd, barY - 1, 0, 0xe4);
        VFX_line_draw(port()->frame(), x + 99, barY, startEnd, barY, 0, 0xe4);
        VFX_line_draw(port()->frame(), x + 99, barY + 1, startEnd, barY + 1, 0, 0xe5);
        const int32_t nowEnd = right + scaledNow, from = startEnd + 1, to = nowEnd - 2;
        VFX_line_draw(port()->frame(), from, y2, to, y2, 0, 0xa3);
        VFX_line_draw(port()->frame(), from, barY - 1, to, barY - 1, 0, 0xf2);
        VFX_line_draw(port()->frame(), from, barY, to, barY, 0, 0xf2);
        VFX_line_draw(port()->frame(), from, barY + 1, to, barY + 1, 0, 0xf1);
        AG_pixel_write(port()->frame(), nowEnd - 1, y2, 0x10);
        VFX_line_draw(port()->frame(), nowEnd, y2, nowEnd, barY + 1, 0, 0x10);
        AG_pixel_write(port()->frame(), nowEnd - 1, barY + 1, 0x10);
        VFX_line_draw(port()->frame(), nowEnd - 1, y2, nowEnd - 1, barY + 1, 0, 0xf1);
      }
      barY += 9;
    }
    FriendlyMechIcon* const icon = pilot->vehicle ? interfaceMechIcon(pilot->vehicle->partId) : nullptr;  // 0x6d34d0
    if (icon != nullptr) {  // 0x72dd91
      aPort* const iconPort = icon->picture;  // +0x52c
      if (status == 3) iconPort->init(pilot->picture);  // 0x60c6e0
      icon->draw();  // +0x40
      PANE* const f = icon->port()->frame();
      f->x0 += 2, f->y0 += 2, f->x1 -= 2, f->y1 -= 2;
      icon->port()->copyTo(port()->frame(), x + 4, y + 0x10, 0);  // 0x60cb40
      PANE* const g = icon->port()->frame();
      g->x0 -= 2, g->y0 -= 2, g->x1 += 2, g->y1 += 2;
      if (status == 3) {
        iconPort->init(4);  // 0x60c580
        icon->draw();
      }
    }
    index = row + 1;
  }
  if (skip == 0) playSample(0x10);  // 0x72e14d
}

// MCX.EXE 2.99.7.2601 @ 0x0072e190 ?drawMPPilots@MissionResultsScreen@@QAEXH@Z
// FIX (A): docs/fixes.md (MissionResultsScreen): no home team, pilot table or interface draws what it can.
void MissionResultsScreen::drawMPPilots(int32_t team) {
  char line[0x100];
  for (int32_t slot = 0; slot < 12; ++slot) {  // 0x72e190
    const int32_t raw = -0x160 + 0x42 * slot;
    const int32_t x = raw < 0x2c ? 0xe8 : 0x18a;
    const int32_t y = raw < 0x2c ? raw + 0x18c : raw;
    FillBox(int16_t(x + 1), int16_t(y + 1), int16_t(x + 0x70), int16_t(y + 10), 0x12);
    FillBox(int16_t(x + 0x8c), int16_t(y + 1), int16_t(x + 0x9a), int16_t(y + 10), 0x12);
    FillBox(int16_t(x + 4), int16_t(y + 0x10), int16_t(x + 0x33), int16_t(y + 0x39), 0x10);
    for (int32_t j = 0; j < 4; ++j) {
      const int32_t yy = y + 0x18 + 9 * j;
      VFX_line_draw(port()->frame(), x + 99, yy - 2, x + 0x97, yy - 2, 0, 0x32);
      VFX_line_draw(port()->frame(), x + 99, yy - 1, x + 0x97, yy - 1, 0, 0x12);
      VFX_line_draw(port()->frame(), x + 99, yy, x + 0x97, yy, 0, 0x12);
      VFX_line_draw(port()->frame(), x + 99, yy + 1, x + 0x97, yy + 1, 0, 0x14);
      VFX_line_draw(port()->frame(), x + 0x62, yy - 1, x + 0x62, yy, 0, 0x32);
      VFX_line_draw(port()->frame(), x + 0x98, yy - 1, x + 0x98, yy, 0, 0x14);
    }
  }
  if (pilots == nullptr || homeTeam == nullptr) return;
  int32_t slot = 0;
  for (int32_t i = 0; i < pilotCount; ++i) {  // 0x72e2a5
    MechWarrior* const pilot = pilots[i].warrior;
    if (pilot == nullptr) continue;
    const bool home = pilot->alignment == homeTeam->alignment;
    if (team == 0 ? home : !home) continue;
    const int32_t raw = -0x160 + 0x42 * slot;
    const int32_t x = raw < 0x2c ? 0xe8 : 0x18a;
    const int32_t y = raw < 0x2c ? raw + 0x18c : raw;
    Mover* const vehicle = pilot->vehicle;
    uint8_t* const name = vehicle ? reinterpret_cast<uint8_t*>(vehicle->netPlayerName) : nullptr;
    if (name != nullptr) aFont::writeString(guiFonts.whiteFont, port()->frame(), x + 3, y + 2, name, -1);
    std::snprintf(line, sizeof line, "%i", warriorKills(pilot));
    aFont::writeString(guiFonts.whiteFont, port()->frame(), x + 0x8c, y + 3, reinterpret_cast<uint8_t*>(line), -1);
    static const int32_t skillOrder[4] = {3, 0, 1, 2};  // StevesOrderLUT 0x7a166c
    const double range = double(MaxPilotSkill) - double(MinPilotSkill);
    int32_t barY = y + 0x17;
    for (const int32_t skill : skillOrder) {
      const int32_t now = crt_ftol(double(pilot->skillLevel[skill]));
      const int32_t scaled = crt_ftol(double(crt_ftol(double(now) - double(MinPilotSkill)) * 0x37) / range);
      const int32_t end = x + 0x62 + scaled, stop = end - 2;
      VFX_line_draw(port()->frame(), x + 0x62, barY, x + 0x62, barY + 1, 0, 0xe3);
      VFX_line_draw(port()->frame(), x + 99, barY - 1, stop, barY - 1, 0, 0xe3);
      AG_pixel_write(port()->frame(), end - 1, barY - 1, 0x10);
      VFX_line_draw(port()->frame(), end, barY - 1, end, barY + 2, 0, 0x10);
      AG_pixel_write(port()->frame(), end - 1, barY + 2, 0x10);
      VFX_line_draw(port()->frame(), end - 1, barY, end - 1, barY + 1, 0, 0xe3);
      VFX_line_draw(port()->frame(), x + 99, barY + 2, stop, barY + 2, 0, 0xe5);
      VFX_line_draw(port()->frame(), x + 99, barY, stop, barY, 0, 0xe4);
      VFX_line_draw(port()->frame(), x + 99, barY + 1, stop, barY + 1, 0, 0xe4);
      barY += 9;
    }
    FriendlyMechIcon* const icon = vehicle ? interfaceMechIcon(vehicle->partId) : nullptr;  // 0x6d34d0
    if (icon != nullptr) {  // 0x72e5ba
      aPort* const iconPort = icon->picture;  // +0x52c
      const int32_t status = pilot->field34;
      if (status == 3) {
        if (team == 0) icon->draw();  // +0x40
        iconPort->init(pilot->picture);
      }
      icon->draw();
      PANE* const f = icon->port()->frame();
      f->x0 += 2, f->y0 += 2, f->x1 -= 2, f->y1 -= 2;
      icon->port()->copyTo(port()->frame(), x + 4, y + 0x10, 0);
      PANE* const g = icon->port()->frame();
      g->x0 -= 2, g->y0 -= 2, g->x1 += 2, g->y1 += 2;
      if (status == 3) {
        iconPort->init(4);
        icon->draw();
      }
    }
    ++slot;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0072f800 ?drawMPObjectives@MissionResultsScreen@@QAEXXZ
// FIX (A): docs/fixes.md (MissionResultsScreen): no scenario, objective table or home team draws nothing.
void MissionResultsScreen::drawMPObjectives() {
  char bonus[0x100], header[0x100], section[0x100];
  cLoadString(thisInstance, 0x363, bonus, 0xfe);
  cLoadString(thisInstance, 0x360, header, 0xfe);
  cLoadString(thisInstance, 0x362, section, 0xfe);
  Scenario* const scenario = events.scenario;
  if (scenario == nullptr || scenario->objectives == nullptr || homeTeam == nullptr) return;
  // The loop over types runs for type 0 only (0x72f9f0: cmp edx, 1; jb).
  const int32_t first = homeTeam->field14;
  for (int32_t n = 0; n < homeTeam->field18; ++n) {  // 0x72f895
    ScenarioObjective* const objective = &scenario->objectives[first + n];
    if (int32_t(objective->type) != 0) continue;
    aFont* font = guiFonts.greyFont;
    if (objective->status != 0) {
      if (objective->status == 1) {
        donePort->copyTo(port()->frame(), 0xb, cursorY - 1, 0);
        font = guiFonts.greenFont;
      } else if (objective->status == 2) {
        failedPort->copyTo(port()->frame(), 0xb, cursorY - 1, 0);
        font = guiFonts.redFont;
      } else {
        continue;
      }
    }
    aFont::writeString(font, port()->frame(), 0x17, cursorY, reinterpret_cast<uint8_t*>(objective->name), -1);
    cursorY += 0xd;
  }
}

namespace {
struct CommanderScore {
  int32_t id;
  int32_t score;
};

// The points a pilot's record takes (0x72f099 to 0x72f1a8): the kills and what the mover lost.
void scoreMultiplayerPilot(PilotRecord* record, MechWarrior* pilot, Mover* mover, CommanderScore* commanders) {
  for (int32_t k = 0; k < 7; ++k) {  // 0x72f099
    int32_t value;
    std::memcpy(&value, pilot->field6c + 0x44 + 8 * k, sizeof value);
    const int32_t commander = mover->getCommanderId();  // +0xd0
    if (commanders[commander].score == -1) commanders[commander].score = 0;
    commanders[commander].score += value;
    record->score += value * -10000;
    record->rank += value;
  }
  const MoverArmorLocation* const armor = static_cast<const MoverArmorLocation*>(mover->armor);
  for (int32_t i = 0; i < int8_t(mover->numArmorLocations); ++i)  // 0x72f109
    record->score = crt_ftol(double(armor[i].max) - double(armor[i].cur) + double(record->score));  // 0x72f136
  for (int32_t i = 0; i < mover->numBodyLocations; ++i) {  // 0x72f14d
    const MoverBodyLocation& b = mover->body[i];
    record->score = crt_ftol((double(b.maxStructure) - double(b.curStructure)) * 2.0 + double(record->score));  // 0x72f18b
  }
}
}

// MCX.EXE 2.99.7.2601 @ 0x0072e820 ?activate@MissionResultsScreen@@QAEJXZ (MissionResultsScreen::activate)
// FIX (A): docs/fixes.md (MissionResultsScreen): the pilot table takes the pilots it counted and no more; no pilot,
// no scenario, no interface or no tactical map draws what it can.
int32_t MissionResultsScreen::activate() {
  events.EventsToMissionResultsScreen = 1;
  skip = 0;
  application->removeCallback(interfaceUpdateCallback);  // 0x614840
  freeCallback(interfaceUpdateCallback);                 // 0x6157e0, 0x6157a0
  interfaceUpdateCallback = nullptr;
  interfaceHideTags();  // 0x72e85b
  application->removeCallback(scenarioCallback);
  freeCallback(scenarioCallback);
  scenarioCallback = nullptr;
  application->fieldae0 = 0;
  application->SetCurrentCursor(0);  // 0x615690
  application->fieldae0 = 1;
  application->release();
  cursorY = 0x92;
  index = 0;
  stage = 0;
  nextTick = mouse.MouseTicks;
  events.screenWindow->addChild(this);
  setDepth(0x5f);
  const int32_t homeAlignment = homeTeam != nullptr ? homeTeam->alignment : 0;
  if (events.MPlayer == nullptr) {  // 0x72e91f
    if (events.scenarioResult < 3) {
      port4c4->destroy();
      port4c4->init("mr_mf00.tga");
      moveOn->setUpPicture("mr_mf01.tga");
      moveOn->setDownPicture("mr_mf02.tga");
    }
  } else if (events.scenarioResult == 3 || (events.scenarioResult == 1 && homeAlignment == -1) ||
             (events.scenarioResult == 2 && homeAlignment == 1)) {
    port4c4->destroy();
    port4c4->init("mr_mf00.tga");
  } else {
    port4c4->destroy();
    port4c4->init("mrm_ms00.tga");
  }
  moveOn->draw();
  port4c4->copyTo(port()->frame(), 4, 4, 1);
  port4c4->destroy();
  delete port4c4;
  port4c4 = nullptr;
  Scenario* scenario = events.scenario;
  const int32_t warriorCount = scenario != nullptr ? scenario->numWarriors : 0;
  auto warrior = [&](int32_t i) -> MechWarrior* {
    return (i > 0 && i <= warriorCount && scenario->warriors != nullptr) ? scenario->warriors[i] : nullptr;
  };
  auto allocate = [&](int32_t count) {
    pilots = static_cast<PilotRecord*>(::operator new(size_t(count) * sizeof(PilotRecord)));  // 0x7602a4
    std::memset(pilots, 0, size_t(count) * sizeof(PilotRecord));
  };
  if (events.MPlayer == nullptr) {
    pilots = nullptr;
    stats[0] = stats[1] = stats[2] = stats[3] = stats[4] = 0;
    for (BaseObject* o = clanMechList ? clanMechList->head : nullptr; o != nullptr; o = o->queueNext) {  // 0x72e9e7
      GameObject* const m = static_cast<GameObject*>(o);
      if ((m->isDestroyed() != 0 || m->isDisabled() != 0) && m->isMarine() == 0) {
        ++stats[0];
        if (m->objectClass == 2) ++stats[1];
      }
    }
    for (BaseObject* o = innerSphereMechList ? innerSphereMechList->head : nullptr; o != nullptr; o = o->queueNext) {
      GameObject* const m = static_cast<GameObject*>(o);
      if ((m->isDestroyed() != 0 || m->isDisabled() != 0) && m->isMarine() == 0) {
        ++stats[3];
        if (m->objectClass == 2 && static_cast<Mover*>(m)->localMoverId != -1) ++stats[4];
      }
    }
    pilotCount = 0;
    for (int32_t i = 1; i <= warriorCount; ++i) {  // 0x72eb36
      MechWarrior* const w = warrior(i);
      Mover* const m = w ? w->vehicle : nullptr;
      if (m != nullptr && m->getAwake() != 0 && m->objectClass == 2 && w->alignment == homeAlignment &&
          m->localMoverId != -1)
        ++pilotCount;
    }
    allocate(pilotCount);
    int32_t filled = 0;
    for (int32_t i = 1; i <= warriorCount; ++i) {  // 0x72ebf7
      MechWarrior* const w = warrior(i);
      Mover* const m = w ? w->vehicle : nullptr;
      if (m == nullptr || m->objectClass != 2 || m->getAwake() == 0) continue;
      if (w->onHomeTeam() == 0) {
        if (w->field34 == 4 && w->alignment != homeAlignment) ++stats[2];
        continue;
      }
      if (filled >= pilotCount) continue;  // FIX (A): docs/fixes.md (MissionResultsScreen)
      PilotRecord* const record = &pilots[filled];
      ++filled;
      record->warrior = w;
      if (m->sensor != nullptr) w->skillPoints[2] = float(double(m->sensor->totalContacts) * double(SensorSkill));  // 0x72ec6c
      w->skillPoints[0] = w->skillPoints[0] + w->skillLevel[0];
      record->rank = w->rank;
      for (int32_t k = 0; k < 4; ++k) {  // 0x72ecad
        float& level = w->skillLevel[k];
        float& points = w->skillPoints[k];
        record->skills[k] = crt_ftol(level);  // 0x72ecb6
        if (events.scenarioResult > 3) {
          int32_t raised = 0;
          while (!x87Equal(double(level), 0.0) && !x87Below(double(points), double(level))) {  // 0x72eccc, 0x72ed11, 0x72ecdf
            points = points - level;
            if (x87Below(double(level), double(MaxPilotSkill)) && raised < 3) {  // 0x72ecf2
              ++raised;
              level = level + 1.0f;
            }
          }
        }
      }
      w->calcRank();
      Assert(record->rank <= w->rank, 0, " Hey, how'd we drop in rank??? ", nullptr);
      record->score = (3 - w->rank) * 10000;
      const char* const callsign = w->callsign;
      for (int32_t k = 0, n = 2; k < 3 && callsign != nullptr; ++k, --n) record->score += (callsign[k] * 10) ^ n;  // 0x72ed8b
    }
    crt_qsort(pilots, size_t(pilotCount), sizeof(PilotRecord), ComparePilots);  // 0x761a7b
    resourcePoints = 0;
    if (scenario != nullptr && scenario->objectives != nullptr) {
      for (int32_t i = 0; i < 9; ++i)  // 0x72ee1a
        if (scenario->objectives[i].status == 1) resourcePoints += scenario->objectives[i].resource;
    }
    text = nullptr;
    if (TacticalMap* const map = Terrain::terrainTacticalMap) {  // FIX (A): docs/fixes.md (MissionResultsScreen)
      map->removeChild(map->text);  // vtable +0x2c 0x72ee4d
      text = map->text;  // +0x73c 0x72ee42
    }
    if (text != nullptr) {
      addChild(text);
      text->moveTo(10, 0x15b, 0);
      text->resize(0xc4, 0x59);
      text->ShowGUIWindow(0);
    }
    playBetty(events.scenarioResult < 4 ? 0xb : 0x12);
  } else {
    if (isMPlayerGame != 0) application->AddTimer(this, 10, 90000, 0, 0, 0);
    CommanderScore commanders[6];
    for (int32_t i = 0; i < 6; ++i) commanders[i] = CommanderScore{i, -1};
    stats[0] = stats[1] = stats[2] = stats[3] = stats[4] = 0;
    pilotCount = 0;
    for (int32_t i = 1; i <= warriorCount; ++i) {  // 0x72ef2c
      MechWarrior* const w = warrior(i);
      Mover* const m = w ? w->vehicle : nullptr;
      if (m != nullptr && m->getAwake() != 0) ++pilotCount;
    }
    allocate(pilotCount);
    int32_t filled = 0;
    for (int32_t i = 1; i <= warriorCount; ++i) {  // 0x72efcb
      MechWarrior* const w = warrior(i);
      Mover* const m = w ? w->vehicle : nullptr;
      if (m == nullptr || m->getAwake() == 0) continue;
      if (m->isDisabled() != 0) {
        if (w->team == homeTeam) {
          ++stats[3];
          if (m->objectClass == 2) ++stats[4];
        } else {
          ++stats[0];
          if (m->objectClass == 2) ++stats[1];
        }
      }
      if (filled >= pilotCount) continue;  // FIX (A): docs/fixes.md (MissionResultsScreen)
      PilotRecord* const record = &pilots[filled];
      ++filled;
      record->warrior = w;
      if (w->field34 == 4 && w->team != homeTeam) ++stats[2];
      scoreMultiplayerPilot(record, w, m, commanders);
    }
    crt_qsort(commanders, 6, 8, CompareCommanders);  // 0x761a7b
    Assert(pilotCount == filled, uint32_t(pilotCount), " warriorcount != warriorcount2! ", nullptr);
    crt_qsort(pilots, size_t(pilotCount), sizeof(PilotRecord), ComparePilots);  // 0x761a7b
    char line[0x100];
    MechWarrior* const top = pilotCount > 0 ? pilots[0].warrior : nullptr;
    if (top != nullptr) {  // 0x72f217
      uint8_t* const name = top->vehicle ? reinterpret_cast<uint8_t*>(top->vehicle->netPlayerName) : nullptr;
      aFont::writeString(guiFonts.medWhiteFont, port()->frame(), 0x70, 0x40, name, 0x68);
      cLoadString(thisInstance, top->alignment == homeAlignment ? 0xb6 : 0xb7, line, 0xfe);
      aFont::writeString(guiFonts.medWhiteFont, port()->frame(), 0x70, 0x4d, reinterpret_cast<uint8_t*>(line), -1);
      std::snprintf(line, sizeof line, "%i", pilots[0].rank);
      aFont::writeString(guiFonts.medWhiteFont, port()->frame(), 0xca, 0x4d, reinterpret_cast<uint8_t*>(line), -1);
      FriendlyMechIcon* const icon = top->vehicle ? interfaceMechIcon(top->vehicle->partId) : nullptr;  // 0x6d34d0
      if (icon != nullptr) {  // 0x72f2e1
        aPort* const iconPort = icon->picture;  // +0x52c
        const int32_t status = top->field34;
        if (status == 3) iconPort->init(top->picture);
        icon->draw();
        PANE* const f = icon->port()->frame();
        f->x0 += 2, f->y0 += 2, f->x1 -= 2, f->y1 -= 2;
        icon->port()->copyTo(port()->frame(), 0xb, 0x2f, 0);
        if (status == 3) {
          iconPort->init(4);
          icon->draw();
        }
        PANE* const g = icon->port()->frame();
        g->x0 -= 2, g->y0 -= 2, g->x1 += 2, g->y1 += 2;
      }
    }
    static const int32_t statRows[5][2] = {{100, 0}, {0x70, 1}, {0x7c, 2}, {0x88, 3}, {0x94, 4}};
    for (const auto& row : statRows) {  // 0x72f464
      char line2[0x100];
      std::snprintf(line2, sizeof line2, "%i", stats[row[1]]);
      aFont::writeString(guiFonts.medWhiteFont, port()->frame(), 0xcc, row[0], reinterpret_cast<uint8_t*>(line2), -1);
    }
    const double seconds = std::fmod(double(events.actualTime), 60.0);  // 0x72f5d1
    std::snprintf(line, sizeof line, "%02i:%02i", crt_ftol(double(events.actualTime)) / 60, crt_ftol(seconds));  // 0x72f5e2, 0x72f5d6
    aFont::writeString(guiFonts.medWhiteFont, port()->frame(), 0xb8, 0xa0, reinterpret_cast<uint8_t*>(line), -1);
    int16_t shown = 0;
    for (int32_t k = 0; k < 6; ++k) {  // 0x72f65a
      if (commanders[k].score < 0) continue;
      FIDPPlayer* const player = networkPlayerNumber(commanders[k].id);  // FIX (A): docs/fixes.md (networkSessionManager).
      if (player == nullptr) continue;
      std::snprintf(line, sizeof line, "%i.", k + 1);
      const int32_t y = shown * 0xc + 0xbe;
      aFont::writeString(guiFonts.medBlueFont, port()->frame(), 0x1a, y, reinterpret_cast<uint8_t*>(line), -1);
      aFont::writeString(guiFonts.medWhiteFont, port()->frame(), 0x28, y, reinterpret_cast<uint8_t*>(player->shortName), 0x68);
      std::snprintf(line, sizeof line, "%i", commanders[k].score);
      aFont::writeString(guiFonts.medWhiteFont, port()->frame(), 0xcc, y, reinterpret_cast<uint8_t*>(line), -1);
      ++shown;
    }
    drawMPPilots(1);
    cursorY = 0x11d;
    drawMPObjectives();
    const bool won = events.scenarioResult == 3 || (events.scenarioResult == 1 && homeAlignment == -1) ||
                     (events.scenarioResult == 2 && homeAlignment == 1);
    playBetty(won ? 0xb : 0x12);
  }
  if (MultiPlayer* const network = static_cast<MultiPlayer*>(events.MPlayer)) {  // 0x72f7b0
    if (network->sessionManager != nullptr && events.mission != nullptr && events.mission->over != 0) {
      network->leaveSession();
      network->held = 1;  // +0x3d0
    }
  }
  somethingOnFire = 0;
  ended = 0;
  return 0;
}
