#pragma once
// L:\mcx\logistics\logbri.cpp (docs/logistics.md, L11: MechBriefBlock)
#include <cstddef>
#include <cstdint>

#include "gui/aobject.h"
#include "gui/scrlpane.h"
#include "logistics/logistics.h"
#include "logistics/lport.h"

class BriefingBox;

class aSmackerWindow;
struct Smack;

// vtable 0x00782f14 (0x5cc bytes, allocated by Logistics::init). FIX (A): docs/fixes.md (BriefingScreen).
class BriefingScreen : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x5cc); }
  static void operator delete(void* p) { lObject::operator delete(p); }

  BriefingScreen() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006f0310 ??_EBriefingScreen@@UAEPAXI@Z (BriefingScreen::`vector deleting destructor')
  ~BriefingScreen() override { BriefingScreen::destroy(); }

  // MCX.EXE 2.99.7.2601 @ 0x006da4b0 ?init@BriefingScreen@@QAEXXZ (BriefingScreen::init)
  void init();
  using lObject::init;
  // MCX.EXE 2.99.7.2601 @ 0x006da9c0 ?drawBackground@BriefingScreen@@QAEXXZ (BriefingScreen::drawBackground)
  void drawBackground();
  // MCX.EXE 2.99.7.2601 @ 0x006db5b0 ?display@BriefingScreen@@UAEXXZ (BriefingScreen::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x006db6d0 ?draw@BriefingScreen@@UAEXXZ (BriefingScreen::draw)
  void draw() override {}
  // MCX.EXE 2.99.7.2601 @ 0x006db6e0 ?destroy@BriefingScreen@@UAEXXZ (BriefingScreen::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006db880 ?mpCalcTonnages@BriefingScreen@@QAEXXZ (BriefingScreen::mpCalcTonnages)
  void mpCalcTonnages();
  // MCX.EXE 2.99.7.2601 @ 0x006dbb10 ?calcTonnages@BriefingScreen@@QAEXXZ (BriefingScreen::calcTonnages)
  void calcTonnages();
  // MCX.EXE 2.99.7.2601 @ 0x006dbee0 ?drawTonnageBar@BriefingScreen@@QAEXXZ (BriefingScreen::drawTonnageBar)
  void drawTonnageBar();
  // MCX.EXE 2.99.7.2601 @ 0x006dc270 ?handleEvent@BriefingScreen@@UAEXPAVaEvent@@@Z (BriefingScreen::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x006dcef0 ?ShowGUIWindow@BriefingScreen@@UAEXH@Z (BriefingScreen::ShowGUIWindow)
  void ShowGUIWindow(int32_t show) override;
  // MCX.EXE 2.99.7.2601 @ 0x006dcf30 ?setUpOperation@BriefingScreen@@QAEXXZ (BriefingScreen::setUpOperation)
  void setUpOperation();
  // MCX.EXE 2.99.7.2601 @ 0x006dd290 ?setUpMission@BriefingScreen@@QAEXXZ (BriefingScreen::setUpMission)
  void setUpMission();
  // MCX.EXE 2.99.7.2601 @ 0x006dd3b0 ?StopSmackerMovies@BriefingScreen@@QAEXXZ (BriefingScreen::StopSmackerMovies)
  void StopSmackerMovies();
  // MCX.EXE 2.99.7.2601 @ 0x006dd410 ?setUpDeploy@BriefingScreen@@QAEXXZ (BriefingScreen::setUpDeploy)
  void setUpDeploy();

  int32_t mechCount = 0;                 // +0x4bc
  int32_t* mechIndex = nullptr;          // +0x4c0 (the mechs in the pane, by index in the list)
  int32_t movieSeen = 0;                 // +0x4c4
  int32_t field4c8 = 0;                  // +0x4c8
  int32_t chatTimer = 0;                 // +0x4cc
  int32_t chatBlinking = 0;              // +0x4d0
  int32_t field4d4 = 0;                  // +0x4d4
  ScrollPane* missionPane = nullptr;     // +0x4d8
  lPort* missionPort = nullptr;          // +0x4dc
  lPort* movieEndPort = nullptr;         // +0x4e0
  lPort* slotPort = nullptr;             // +0x4e8
  lPort* chatBlinkPort = nullptr;        // +0x4ec
  lPort* chatRegularPort = nullptr;      // +0x4f0
  Smack* smack = nullptr;                // +0x4f4
  aSmackerWindow* movieWindow = nullptr; // +0x4f8
  BriefingBox* shownBox = nullptr;       // +0x4fc
  GuiRect slots[12] = {};                // +0x500 (3 rows of 4)
  ScrollPane* mechPane = nullptr;        // +0x5c0
  int32_t state = 0;                     // +0x5c4
  int32_t field5c8 = 0;                  // +0x5c8
};

// FIX (A): docs/fixes.md (BriefingHooks)
struct BriefingHooks {
  void (*sendAddMech)(LogMech* mech, int32_t row, int32_t column) = nullptr;        // stands for Logistics::SendAddMechMessage 0x006fe1c0
  void (*sendAddVehicle)(LogVehicle* vehicle, int32_t row, int32_t column) = nullptr;  // stands for Logistics::SendAddVehicleMessage 0x006fe330
  void (*sendRemoveForce)(int32_t row, int32_t column) = nullptr;                   // stands for Logistics::SendRemoveForceMessage 0x006fe160
};
extern BriefingHooks briefingHooks;

// FIX (A): docs/fixes.md (BriefingScreenHooks)
void briefStartScenario(char* name);        // Mission::StartScenario 0x0072b720 on events.mission
int32_t briefIsChannelPlaying(int32_t channel);  // SoundSystem::isChannelPlaying 0x0073a6c0
void briefDrawScreenButtons();                   // Logistics::drawScreenButtons 0x006f3c30
void briefSetUpPurchaseScreen(int32_t slide);    // Logistics::setUpPurchaseScreen 0x006f3780
void briefSetUpRepairScreen(int32_t slide);      // Logistics::setUpRepairScreen 0x006f43f0
void briefSetUpMainScreen(int32_t keepPrevious);  // Logistics::setUpMainScreen 0x006f1a80
void briefSetUpBriefingScreen(int32_t slide);     // Logistics::setUpBriefingScreen 0x006f3dc0
void CheckExit();  // 0x007062d0 (logmain.cpp)
struct BriefingScreenHooks {
  void (*drawScreenButtons)() = briefDrawScreenButtons;           // stands for Logistics::drawScreenButtons 0x006f3c30
  void (*setUpPurchaseScreen)(int32_t) = briefSetUpPurchaseScreen;  // stands for Logistics::setUpPurchaseScreen 0x006f3780
  void (*setUpRepairScreen)(int32_t) = briefSetUpRepairScreen;    // stands for Logistics::setUpRepairScreen 0x006f43f0
  void (*setUpMainScreen)(int32_t) = briefSetUpMainScreen;      // stands for Logistics::setUpMainScreen 0x006f1a80
  void (*setUpBriefingScreen)(int32_t) = briefSetUpBriefingScreen;  // stands for Logistics::setUpBriefingScreen 0x006f3dc0
  void (*processCheatCode)(int16_t) = nullptr;     // stands for Logistics::processCheatCode 0x006ffa50
  void (*checkExit)() = CheckExit;                 // CheckExit 0x007062d0
  void (*startScenario)(char* name) = briefStartScenario;  // stands for Mission::StartScenario 0x0072b720
  int32_t (*isChannelPlaying)(int32_t channel) = briefIsChannelPlaying;  // stands for SoundSystem::isChannelPlaying 0x0073a6c0
  void (*showSessionScreen)(int32_t show) = nullptr;       // stands for the screen at Logistics +0x50c, vtable +0xfc
  void (*removeLobbyTimers)() = nullptr;           // stands for the screens at Logistics +0x4e4 and +0x4e8: RemoveTimer 7 and 8, +0x4c0 cleared
  int32_t (*homeTeamCount)() = nullptr;            // stands for MultiPlayer::playersOnHomeTeam 0x006086c0, its count at +8
  int32_t (*team)() = nullptr;                     // stands for MPlayer +0x2f8
  void (*sendReadyForBattle)() = nullptr;          // stands for MultiPlayer::sendReadyForBattle 0x00606b60
  void (*sendChat)(uint32_t to, const char* text) = nullptr;  // stands for MultiPlayer::sendChat 0x00606690
  const char* (*localPlayerName)() = nullptr;      // stands for the name at [[MPlayer +4] +0xc8] +4
};
extern BriefingScreenHooks briefingScreenHooks;

struct MechBriefDrag {
  int32_t mouseDown = 0;  // 0x008080b0
  int32_t dragging = 0;  // 0x008080b4
  int32_t pressed = 0;   // 0x008080b8
  int32_t dragX = 0;     // 0x008080bc
  int32_t dragY = 0;     // 0x008080c0
  int32_t fromSlot = 0;  // 0x008080c4
};
extern MechBriefDrag mechBriefDrag;

// vtable 0x00781470 (0x4c4 bytes)
class MechBriefBlock : public lObject {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x006dd760 ??0MechBriefBlock@@QAE@XZ (MechBriefBlock::MechBriefBlock)
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4c4); }
  static void operator delete(void* p) { lObject::operator delete(p); }

  MechBriefBlock() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006dd780 ??_EMechBriefBlock@@UAEPAXI@Z (MechBriefBlock::`vector deleting destructor')
  ~MechBriefBlock() override { MechBriefBlock::destroy(); }

  // MCX.EXE 2.99.7.2601 @ 0x006dd7c0 ?init@MechBriefBlock@@QAEXPAVLogMech@@PAVlObject@@JJ@Z (MechBriefBlock::init)
  void init(LogMech* newMech, lObject* owner, int32_t atX, int32_t atY);
  // MCX.EXE 2.99.7.2601 @ 0x006dd810 ?init@MechBriefBlock@@QAEXPAVLogVehicle@@PAVlObject@@JJ@Z (MechBriefBlock::init)
  void init(LogVehicle* newVehicle, lObject* owner, int32_t atX, int32_t atY);
  // MCX.EXE 2.99.7.2601 @ 0x006dd860 ?destroy@MechBriefBlock@@UAEXXZ (MechBriefBlock::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006dd880 ?handleEvent@MechBriefBlock@@UAEXPAVaEvent@@@Z (MechBriefBlock::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x006deb90 ?drawBackground@MechBriefBlock@@QAEXXZ (MechBriefBlock::drawBackground)
  void drawBackground();

  LogMech* mech = nullptr;        // +0x4bc
  LogVehicle* vehicle = nullptr;  // +0x4c0
};
