#pragma once
// L:\mcx\logistics\logsession.cpp
#include <cstddef>
#include <cstdint>

#include "gui/afont.h"
#include "gui/aobject.h"
#include "logistics/loggen.h"
#include "logistics/lport.h"

class SessionManager;
class SessionScreen;
class PlayerNameObject;

// vtable 0x007839f8
class lSpinnerButton : public lButton {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4f4); }
  // MCX.EXE 2.99.7.2601 @ 0x0070ba00 ?handleEvent@lSpinnerButton@@UAEXPAVaEvent@@@Z (lSpinnerButton::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x0070bb40 ?draw@lSpinnerButton@@UAEXXZ (lSpinnerButton::draw)
  void draw() override;

  int32_t toggled = 0;        // +0x4e4
  int32_t field4e8[3] = {};   // +0x4e8
};

// vtable 0x007838c4 (0x4d0 bytes)
class PlayerNameObject : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4d0); }
  // MCX.EXE 2.99.7.2601 @ 0x0070d8f0 ??_EPlayerNameObject@@UAEPAXI@Z (PlayerNameObject::`vector deleting destructor')
  ~PlayerNameObject() override { PlayerNameObject::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x0070c270 ?init@PlayerNameObject@@UAEJJJJJPAD@Z (PlayerNameObject::init)
  int32_t init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char*) override;
  using lObject::init;
  // MCX.EXE 2.99.7.2601 @ 0x0070c2e0 ?destroy@PlayerNameObject@@UAEXXZ (PlayerNameObject::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x0070c320 ?draw@PlayerNameObject@@UAEXXZ (PlayerNameObject::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x0070c390 ?handleEvent@PlayerNameObject@@UAEXPAVaEvent@@@Z (PlayerNameObject::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x0070c4f0 ?setPlayerName@PlayerNameObject@@QAEXPAD@Z (PlayerNameObject::setPlayerName)
  void setPlayerName(const char* newName);
  // MCX.EXE 2.99.7.2601 @ 0x0070c570 ?setPlayerId@PlayerNameObject@@QAEXK@Z (PlayerNameObject::setPlayerId)
  void setPlayerId(uint32_t id);
  // MCX.EXE 2.99.7.2601 @ 0x0070c5c0 ?setFont@PlayerNameObject@@QAEXPAVaFont@@@Z (PlayerNameObject::setFont)
  void setFont(aFont* newFont) { font = newFont; }

  // the inline constructor in SessionScreen::init (0x0070cb30)
  uint8_t fileState = 0xff;  // +0x4bc (0xff none, 0 waiting, 1 lacks the mission file, 2 has it: SessionScreen::fileReport)
  char* name = nullptr;      // +0x4c0 (a block of the logistics heap: PlayerNameObject::destroy frees it)
  aFont* font = nullptr;     // +0x4c4 (PlayerNameObject::setFont 0x0070c5c0)
  uint32_t playerId = 0xffffffff;  // +0x4c8
  int32_t draggable = 0;     // +0x4cc (nonzero: the host may drag the name: SessionScreen::controlsOn)
};

// The functions of other stories (M1b, MC1-288) the screen calls, and a test seam. FIX (A): docs/fixes.md (SessionScreenHooks).
struct SessionScreenHooks {
  void (*cancelToMPlayer)() = nullptr;                        // CancelToMPlayer 0x00703800 (M1b)
  void (*cancelToSession)() = nullptr;                        // CancelToSession 0x007038b0 (M1b)
  void (*sendPing)(SessionManager* manager) = nullptr;        // test seam: SessionManager::SendPing 0x00752f80
};
extern SessionScreenHooks sessionScreenHooks;

// What the screen hands to its buttons and its paint.
// MCX.EXE 2.99.7.2601 @ 0x0070c730 ?LoadMissionCallback@@YAXXZ (LoadMissionCallback)
void LoadMissionCallback();
// MCX.EXE 2.99.7.2601 @ 0x0070c7d0 ?StartMissionCallback@@YAXXZ (StartMissionCallback)
void StartMissionCallback();
// MCX.EXE 2.99.7.2601 @ 0x0070cac0 ?SessionScreenDrawRoutine@@YAXPAVaObject@@@Z (SessionScreenDrawRoutine)
void SessionScreenDrawRoutine(aObject* object);
// MCX.EXE 2.99.7.2601 @ 0x0070c5d0 ?MPCancelCallback@@YAXXZ (MPCancelCallback)
void MPCancelCallback();
// MCX.EXE 2.99.7.2601 @ 0x0070c5f0 ?MPLoadWorkedCallback@@YAXJ@Z (MPLoadWorkedCallback)
void MPLoadWorkedCallback(int32_t result);
// MCX.EXE 2.99.7.2601 @ 0x0070c900 ?techTabRoutine@@YAXPAVaObject@@PAVaEvent@@@Z (techTabRoutine)
void techTabRoutine(aObject* object, aEvent* event);
// MCX.EXE 2.99.7.2601 @ 0x0070c980 ?incrementTeam1RP@@YAXXZ (incrementTeam1RP)
void incrementTeam1RP();
// MCX.EXE 2.99.7.2601 @ 0x0070c9d0 ?incrementTeam2RP@@YAXXZ (incrementTeam2RP)
void incrementTeam2RP();
// MCX.EXE 2.99.7.2601 @ 0x0070ca20 ?decrementTeam1RP@@YAXXZ (decrementTeam1RP)
void decrementTeam1RP();
// MCX.EXE 2.99.7.2601 @ 0x0070ca70 ?decrementTeam2RP@@YAXXZ (decrementTeam2RP)
void decrementTeam2RP();
// What the buttons' callbacks run for the two M1b functions: each calls its hook (stands for 0x00703800, 0x007038b0).
void CancelToMPlayer();
void CancelToSession();

// MCX.EXE 2.99.7.2601 @ 0x0070e100 ?CompareLong@@YAHPBX0@Z (CompareLong: SessionScreen::activate's qsort callback)
int compareLong(const void* a, const void* b);

extern uint32_t sessionPingUntil;  // 0x00808684: timeGetTime + 3000 when the screen is made active
extern int32_t sessionPinging;     // 0x00808688

// vtable 0x0078317c (0x554 bytes, made by Logistics::init). FIX (A): docs/fixes.md (SessionScreen).
class SessionScreen : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x554); }
  static void operator delete(void* p) { lObject::operator delete(p); }

  SessionScreen() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006f04f0 ??_ESessionScreen@@UAEPAXI@Z (SessionScreen::`vector deleting destructor')
  ~SessionScreen() override { SessionScreen::destroy(); }

  // MCX.EXE 2.99.7.2601 @ 0x0070cb30 ?init@SessionScreen@@UAEJJJJJPAD@Z (SessionScreen::init)
  int32_t init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) override;
  using lObject::init;
  // MCX.EXE 2.99.7.2601 @ 0x0070d970 ?destroy@SessionScreen@@UAEXXZ (SessionScreen::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x0070dbe0 ?draw@SessionScreen@@UAEXXZ (SessionScreen::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x0070ddd0 ?handleEvent@SessionScreen@@UAEXPAVaEvent@@@Z (SessionScreen::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x0070e120 ?activate@SessionScreen@@QAEXJ@Z (SessionScreen::activate)
  void activate(int32_t joined);
  // MCX.EXE 2.99.7.2601 @ 0x0070e6b0 ?assignPlayer@SessionScreen@@QAEXKDDH@Z (SessionScreen::assignPlayer)
  void assignPlayer(uint32_t id, char team, char slot, int32_t flag);
  // MCX.EXE 2.99.7.2601 @ 0x0070ec40 ?setTeam1RP@SessionScreen@@QAEXJ@Z (SessionScreen::setTeam1RP)
  void setTeam1RP(int32_t points);
  // MCX.EXE 2.99.7.2601 @ 0x0070ec80 ?setTeam2RP@SessionScreen@@QAEXJ@Z (SessionScreen::setTeam2RP)
  void setTeam2RP(int32_t points);
  // MCX.EXE 2.99.7.2601 @ 0x0070ecc0 ?setMap@SessionScreen@@QAEXPAD@Z (SessionScreen::setMap)
  void setMap(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x0070ee90 ?setMissionName@SessionScreen@@QAEXPAD@Z (SessionScreen::setMissionName)
  void setMissionName(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x0070ef10 ?setMapName@SessionScreen@@QAEXPAD@Z (SessionScreen::setMapName)
  void setMapName(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x0070ef90 ?someoneCheckedIn@SessionScreen@@QAEXXZ (SessionScreen::someoneCheckedIn)
  void someoneCheckedIn();
  // MCX.EXE 2.99.7.2601 @ 0x0070f040 ?fileReport@SessionScreen@@QAEXKH@Z (SessionScreen::fileReport)
  void fileReport(uint32_t id, int32_t haveIt);
  // MCX.EXE 2.99.7.2601 @ 0x0070f290 ?loadMission@SessionScreen@@QAEXPAD@Z (SessionScreen::loadMission)
  void loadMission(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x0070fa30 ?cancelMission@SessionScreen@@QAEXXZ (SessionScreen::cancelMission)
  void cancelMission();
  // MCX.EXE 2.99.7.2601 @ 0x0070fac0 ?fillDPIDArray@SessionScreen@@QAEXPAKAAJH@Z (SessionScreen::fillDPIDArray)
  void fillDPIDArray(uint32_t* ids, int32_t* count, int32_t team);
  // MCX.EXE 2.99.7.2601 @ 0x0070fb70 ?checkGoodToGo@SessionScreen@@QAEXXZ (SessionScreen::checkGoodToGo)
  void checkGoodToGo();
  // MCX.EXE 2.99.7.2601 @ 0x0070fc10 ?removePlayer@SessionScreen@@QAEXK@Z (SessionScreen::removePlayer: never called; preserved)
  void removePlayer(uint32_t id);
  // MCX.EXE 2.99.7.2601 @ 0x0070fec0 ?setTeamTechBase@SessionScreen@@QAEXDD@Z (SessionScreen::setTeamTechBase)
  void setTeamTechBase(char team, char techBase);
  // MCX.EXE 2.99.7.2601 @ 0x00710030 ?controlsOn@SessionScreen@@IAEXXZ (SessionScreen::controlsOn)
  void controlsOn();
  // MCX.EXE 2.99.7.2601 @ 0x00710180 ?controlsOff@SessionScreen@@IAEXXZ (SessionScreen::controlsOff)
  void controlsOff();
  // MCX.EXE 2.99.7.2601 @ 0x007102c0 ?lockControls@SessionScreen@@IAEXH@Z (SessionScreen::lockControls)
  void lockControls(int32_t lock);

  lToolButton* sessionButton = nullptr;     // +0x4bc
  lToolButton* exitButton = nullptr;        // +0x4c0
  lButton* loadButton = nullptr;            // +0x4c4
  lButton* beginButton = nullptr;           // +0x4c8
  lTextObject* team1Points = nullptr;       // +0x4cc
  lTextObject* team2Points = nullptr;       // +0x4d0
  lScrollTextObject* description = nullptr;  // +0x4d4
  lSpinnerButton* team1Up = nullptr;        // +0x4d8
  lSpinnerButton* team1Down = nullptr;      // +0x4dc
  lSpinnerButton* team2Up = nullptr;        // +0x4e0
  lSpinnerButton* team2Down = nullptr;      // +0x4e4
  char mapName[12] = {};                    // +0x4e8
  lToolButton* techButton[4] = {};          // +0x4f4 (team 1's Inner Sphere and Clan, team 2's)
  int8_t techbase1 = 0;                     // +0x504
  int8_t techbase2 = 0;                     // +0x505
  PlayerNameObject* playerNames[6] = {};    // +0x508
  int32_t numPlayers = 0;                   // +0x520
  int32_t rowsFilled = 0;                   // +0x524
  int32_t slotA[3] = {};                    // +0x528
  int32_t slotB[3] = {};                    // +0x534
  int32_t team1Sent = 0;                    // +0x540
  int32_t team2Sent = 0;                    // +0x544
  char* missionText = nullptr;              // +0x548
  char* missionFile = nullptr;              // +0x54c (the mission file chosen: loadMission)
  char* playersText = nullptr;              // +0x550
};
aObject* newSessionScreen();
void logActivateSession(aObject* screen, int32_t joined);
// docs/multiplayer-port.md
void logAssignPlayer(aObject* screen, uint32_t id, int32_t team, int32_t slot, int32_t flag);
void logSetTeam1RP(aObject* screen, int32_t points);
void logSetTeam2RP(aObject* screen, int32_t points);
void logSetTeamTechBase(aObject* screen, int32_t team, int32_t techBase);
void logFileReport(aObject* screen, uint32_t id, int32_t haveIt);
void logLoadMission(aObject* screen, const char* name);
void logSomeoneCheckedIn();
