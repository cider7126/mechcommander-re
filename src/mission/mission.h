#pragma once
// mission\mission.cpp.
#include <cstdint>

#include "gui/abutton.h"
#include "gui/atextbox.h"
#include "gui/awindow.h"
#include "logistics/misslog.h"

extern int32_t gameOver;       // 0x00808794
extern uint32_t nextGameState;  // 0x00808790
extern int32_t isMPlayerGame;  // 0x007a9e0c
extern int32_t Solo;           // 0x0080865c (logmain.obj)
extern aCallback* interfaceUpdateCallback;  // 0x00808788
extern aCallback* scenarioCallback;         // 0x00808784

class TacticalMap;
class FitIniFile;
class UserHeap;
class MissionResultsScreen;

struct MissionResultsHooks {
  void (*sound)(int32_t betty, uint32_t sample) = nullptr;  // FIX (A): docs/fixes.md (MissionResultsScreen): sees each sample played, for the tests
  void (*leaveSession)(void* multiPlayer) = nullptr;       // stands for MultiPlayer::leaveSession 0x00608fc0
};

extern MissionResultsHooks missionResultsHooks;

// Win32's SYSTEMTIME (16 bytes).
struct SystemTime {
  uint16_t year, month, dayOfWeek, day, hour, minute, second, milliseconds;
};

// The game's flow between logistics and the missions (0x48 bytes, made in userInit 0x0075a7e0).
class Mission {
 public:
  int32_t state = 0;                  // +0x00 run's state
  aObject* field04 = nullptr;         // +0x04 deleted through its vtable by destroy
  aObject* resultsScreen = nullptr;   // +0x08 MissionResultsScreen
  aCallback* runCallback = nullptr;   // +0x0c RunMission's
  uint32_t numMovies = 0;             // +0x10
  int32_t movieId = 0;                // +0x14 SmackerMovieId
  char** movies = nullptr;            // +0x18 (heap)
  uint32_t numScenarios = 0;          // +0x1c
  int32_t scenarioId = 0;             // +0x20 ScenarioId
  char** scenarios = nullptr;         // +0x24 (heap)
  uint32_t heapSize = 0;              // +0x28 HeapSize
  UserHeap* heap = nullptr;           // +0x2c
  FitIniFile* file = nullptr;         // +0x30
  float waitTimer = 0.0f;             // +0x34
  float waitTime = 0.0f;              // +0x38 WaitTime
  int32_t field3c = 1;                // +0x3c
  void* logistics = nullptr;          // +0x40 Logistics (MC1-211)
  int32_t over = 0;                   // +0x44

  // MCX.EXE 2.99.7.2601 @ 0x00729b90 ?init@Mission@@QAEJPAD@Z (Mission::init)
  int32_t init(char* name);
  // MCX.EXE 2.99.7.2601 @ 0x0072a7a0 ?initAgain@Mission@@QAEJPAD@Z (Mission::initAgain)
  int32_t initAgain(char* name);
  // MCX.EXE 2.99.7.2601 @ 0x0072ab70 ?SetupNextSegment@Mission@@QAEJJ@Z (Mission::SetupNextSegment)
  int32_t SetupNextSegment(int32_t segment);
  // MCX.EXE 2.99.7.2601 @ 0x0072ac20 ?init@Mission@@QAEJXZ (Mission::init)
  int32_t init();
  // MCX.EXE 2.99.7.2601 @ 0x0072ac80 ?destroy@Mission@@QAEXXZ (Mission::destroy)
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x0072af00 ?run@Mission@@QAEJXZ (Mission::run)
  int32_t run();
  // MCX.EXE 2.99.7.2601 @ 0x0072b720 ?StartScenario@Mission@@QAEXPAD@Z (Mission::StartScenario)
  void StartScenario(char* name);
  // MCX.EXE 2.99.7.2601 @ 0x0072bc20 ?EndScenario@Mission@@QAEXXZ (Mission::EndScenario)
  void EndScenario();
  // MCX.EXE 2.99.7.2601 @ 0x0072c170 ?saveWindowStatus@Mission@@QAEXXZ (Mission::saveWindowStatus)
  void saveWindowStatus();
  // MCX.EXE 2.99.7.2601 @ 0x0072c290 ?loadWindowStatus@Mission@@QAEXXZ (Mission::loadWindowStatus)
  void loadWindowStatus();
};

// MCX.EXE 2.99.7.2601 @ 0x00729ae0 ?playScenario@@YAXXZ (playScenario)
void playScenario();
// MCX.EXE 2.99.7.2601 @ 0x00729b40 ?RunMission@@YAXXZ (RunMission)
void RunMission();

// What the flow calls that isn't ported, and the Logistics functions the tests stand in for. FIX (A): docs/fixes.md (MissionHooks).
void missionGetCurrentMission(void* log);                      // Logistics::getCurrentMission 0x006fc810
void missionShowLogScreen(void* log, int32_t a, int32_t b);    // Logistics::showLogScreen 0x006f1a20
int32_t missionSetUpBriefingScreen(void* log, int32_t a);      // Logistics::setUpBriefingScreen 0x006f3dc0
int32_t missionLoadCampaign(void* log, const char* name, const char* ext, int32_t a, int32_t b);  // Logistics::loadCampaign 0x006f4de0
void missionDeleteLogistics(void* log, int32_t fromStart);  // Logistics::destroy 0x006f0d90
int32_t missionPrepareScenario(void* log, char* name, const char* bridge);  // Logistics::prepareScenario 0x006f6b60
void* missionNewLogistics();                                  // operator new 0x007602a4 (0x1908 bytes) and Logistics' inline constructor
void missionLogisticsInit(void* log);                         // Logistics::init 0x006edcc0
void missionLobbyFailedDialog(void* log, const char* text);   // Mission::init's lobby-failed dialog 0x0072a310..0x0072a3c7
struct MissionHooks {
  // the real operator new 0x007602a4 and Logistics' inline constructor by default (a test seam)
  void* (*newLogistics)() = missionNewLogistics;
  void (*logisticsInit)(void* log) = missionLogisticsInit;  // the real Logistics::init 0x006edcc0 by default
  // the real Logistics::destroy 0x006f0d90 by default; its inline destructor and delete stand with it (MC1-211): 0x0072adc2 in
  // destroy (its first lists Del'd, the third freed node by node), 0x0072b7fd in StartScenario (all three Del'd)
  void (*deleteLogistics)(void* log, int32_t fromStart) = missionDeleteLogistics;
  void (*getCurrentMission)(void* log) = missionGetCurrentMission;  // the real Logistics::getCurrentMission 0x006fc810 by default
  void (*showLogScreen)(void* log, int32_t a, int32_t b) = missionShowLogScreen;  // the real Logistics::showLogScreen 0x006f1a20 by default
  // the real Logistics::prepareScenario 0x006f6b60 by default
  int32_t (*prepareScenario)(void* log, char* name, const char* bridge) = missionPrepareScenario;
  // the real Logistics::loadCampaign 0x006f4de0 by default
  int32_t (*loadCampaign)(void* log, const char* name, const char* ext, int32_t a, int32_t b) = missionLoadCampaign;
  // the real Logistics::setUpBriefingScreen 0x006f3dc0 by default
  int32_t (*setUpBriefingScreen)(void* log, int32_t a) = missionSetUpBriefingScreen;
  // the real lobby-failed dialog on Logistics 0x0072a310..0x0072a3c7 by default
  void (*lobbyFailedDialog)(void* log, const char* text) = missionLobbyFailedDialog;
  // MissionLogisticsBridge::missionResultsStartingFitWriter 0x007111e0 (the real writer by default)
  int32_t (*writeBridge)(char* name) = missionWriteBridge;
  int32_t (*setupLobbyGame)(void* net) = nullptr;  // stands for MultiPlayer::setupLobbyGame 0x00605810 (MC1-171)
  // stands for MultiPlayer::destroy 0x00609400 and delete 0x00604e80 (MC1-171)
  void (*deleteMultiPlayer)(void* net) = nullptr;
  void (*logisticsChat)(class FIDPMessage* message, void* data) = nullptr;  // stands for LogisticsChatCallback 0x006fe650 (MC1-211)
  void (*checkForCDInDrive)(int32_t planet, int32_t flag) = nullptr;  // stands for checkForCDInDrive 0x00758da0 (MC1-191)
  void (*killTheGame)() = nullptr;  // stands for killTheGame 0x00758d50 (MC1-191)
  // FIX (A): docs/fixes.md (Mission): GetSystemTime and GetDriveTypeA.
  void (*systemTime)(SystemTime* out) = nullptr;
  uint32_t (*driveType)(const char* root) = nullptr;
};
extern MissionHooks missionHooks;

extern uint32_t lastScenario;              // 0x008087a4
extern int32_t playingLogisticsMusic;      // 0x008087ac
extern int32_t featureMusicPlaying;        // 0x008087a0
extern float totalLogisticsTime;           // 0x008087b4
extern float totalScenarioTime;            // 0x008087b0
extern int32_t ResourcePoints;             // 0x00808638
extern int32_t StartingResourcePoints;     // 0x0080863c
extern int32_t LastLogisticsMissionState;  // 0x00808640
extern int32_t launchedFromLobby;          // 0x0080a850
extern aCallback* setupCallback;           // 0x008087b8
extern void* globalLogPtr;                 // 0x00808634 Logistics (MC1-211)
extern SystemTime logisticsStart;          // 0x00808758
extern SystemTime logisticsEnd;            // 0x00808768
extern char CDmoviePath[80];               // 0x007946ac

class aOpeningSmackerWindow : public aSmackerWindow {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x0072c360 ?init@aOpeningSmackerWindow@@QAEJPAUtagRECT@@PAUtagPOINT@@@Z
  int32_t init(const GuiRect* r, const GuiPoint* at);
  // MCX.EXE 2.99.7.2601 @ 0x0072c390 ?display@aOpeningSmackerWindow@@UAEXXZ (aOpeningSmackerWindow::display).
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x0072c420 ?endSmackerMovie@aOpeningSmackerWindow@@UAEXXZ
  void endSmackerMovie() override;
  // MCX.EXE 2.99.7.2601 @ 0x0072c460 ?escapeSmackerMovie@aOpeningSmackerWindow@@QAEXXZ
  void escapeSmackerMovie();

  int32_t slid = 0;  // +0x4c0
};

// PilotRecord (0x1c bytes).
struct PilotRecord {
  class MechWarrior* warrior;  // +0x00
  int32_t skills[4];           // +0x04
  int32_t rank;                // +0x14
  int32_t score;               // +0x18
};

// The qsort callbacks of the results window (0x72c4c0, 0x72c500) and its two button routines.
int32_t ComparePilots(const void* a, const void* b);
int32_t CompareCommanders(const void* a, const void* b);
void moveOnButtonHandleEvent(aObject* object, aEvent* event);
void PilotSwitchHandleEvent(aObject* object, aEvent* event);

// vtable 0x00784058
class MissionResultsScreen : public aObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x55c); }
  // MCX.EXE 2.99.7.2601 @ 0x0072c5b0 ?init@MissionResultsScreen@@QAEJXZ (MissionResultsScreen::init)
  int32_t init();
  using aObject::init;
  // MCX.EXE 2.99.7.2601 @ 0x0072ca00 ?destroy@MissionResultsScreen@@UAEXXZ (MissionResultsScreen::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x0072cc10 ?handleEvent@MissionResultsScreen@@UAEXPAVaEvent@@@Z
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x0072cf00 ?display@MissionResultsScreen@@UAEXXZ (MissionResultsScreen::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x0072d140 ?drawRPs@MissionResultsScreen@@IAEXXZ (MissionResultsScreen::drawRPs)
  void drawRPs();
  // MCX.EXE 2.99.7.2601 @ 0x0072d280 ?drawStats@MissionResultsScreen@@IAEXXZ (MissionResultsScreen::drawStats)
  void drawStats();
  // MCX.EXE 2.99.7.2601 @ 0x0072d450 ?drawObjectives@MissionResultsScreen@@IAEXXZ
  void drawObjectives();
  // MCX.EXE 2.99.7.2601 @ 0x0072d900 ?drawPilots@MissionResultsScreen@@IAEXXZ (MissionResultsScreen::drawPilots)
  void drawPilots();
  // MCX.EXE 2.99.7.2601 @ 0x0072e190 ?drawMPPilots@MissionResultsScreen@@QAEXH@Z
  void drawMPPilots(int32_t team);
  // MCX.EXE 2.99.7.2601 @ 0x0072f800 ?drawMPObjectives@MissionResultsScreen@@QAEXXZ
  void drawMPObjectives();
  // MCX.EXE 2.99.7.2601 @ 0x0072e820 ?activate@MissionResultsScreen@@QAEJXZ (MissionResultsScreen::activate)
  int32_t activate();

  int32_t stage = 0;              // +0x4ac
  int32_t index = 0;              // +0x4b0
  int32_t cursorY = 0;            // +0x4b4
  aScrollTextObject* text = nullptr;  // +0x4b8
  aPort* donePort = nullptr;      // +0x4bc guimr08.tga
  aPort* failedPort = nullptr;    // +0x4c0 guimr07.tga
  aPort* port4c4 = nullptr;       // +0x4c4 mr_ms00.tga
  aButton* moveOn = nullptr;      // +0x4c8
  aToolButton* pilotSwitch = nullptr;  // +0x4cc
  PilotRecord* pilots = nullptr;  // +0x4d0
  int32_t pilotCount = 0;         // +0x4d4
  int32_t stats[5] = {};          // +0x4d8
  int32_t resourcePoints = 0;     // +0x4ec
  GuiRect scrollUp{}, scrollDown{}, scrollTab{};  // +0x4f0, +0x500, +0x510
  aObject* upArrow = nullptr;     // +0x520
  aObject* downArrow = nullptr;   // +0x524
  int32_t field528 = 0;           // +0x528
  int32_t field52c = 0;           // +0x52c
  int32_t field530[7] = {};       // +0x530
  uint32_t nextTick = 0;          // +0x54c
  int32_t objectiveHeader = 0;    // +0x550
  int32_t skip = 0;               // +0x554
  int32_t ended = 0;              // +0x558
};
static_assert(sizeof(GuiRect) == 0x10, "GuiRect");
