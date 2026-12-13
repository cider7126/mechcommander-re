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

// vtable 0x007839f8 (lSpinnerButton: M3b's own handleEvent and draw are not ported: it acts as an lButton)
// FIX (A): docs/fixes.md (lSpinnerButton, PlayerNameObject).
class lSpinnerButton : public lButton {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4f4); }
  int32_t field4e4[4] = {};  // +0x4e4
};

// vtable 0x007838c4 (PlayerNameObject: M3b's own functions are not ported: it acts as an lObject whose init makes the
// lObject::init call the original's starts with). FIX (A): docs/fixes.md (lSpinnerButton, PlayerNameObject).
class PlayerNameObject : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4d0); }
  // MCX.EXE 2.99.7.2601 @ 0x0070d8f0 ??_EPlayerNameObject@@UAEPAXI@Z (PlayerNameObject::`vector deleting destructor')
  ~PlayerNameObject() override { PlayerNameObject::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x0070c270 ?init@PlayerNameObject@@UAEJJJJJPAD@Z (PlayerNameObject::init: its lObject::init call)
  int32_t init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char*) override {
    if (name != nullptr) {
      logisticsHeapDelete(name);
      name = nullptr;
    }
    const int32_t result = lObject::init(atX, atY, w, h, nullptr, nullptr);
    font = guiFonts.lgWhiteFont;  // PlayerNameObject::setFont 0x0070c5c0
    backColorValue = 0xff;
    return result;
  }
  using lObject::init;

  // the inline constructor in SessionScreen::init (0x0070cb30)
  uint8_t field4bc = 0xff;   // +0x4bc
  void* name = nullptr;      // +0x4c0 (a block of the logistics heap: PlayerNameObject::destroy frees it)
  aFont* font = nullptr;     // +0x4c4 (PlayerNameObject::setFont 0x0070c5c0)
  uint32_t playerId = 0xffffffff;  // +0x4c8
  int32_t field4cc = 0;      // +0x4cc
};

// The functions of other stories (M3b) the screen calls. FIX (A): docs/fixes.md (SessionScreenHooks).
struct SessionScreenHooks {
  void (*assignPlayer)(SessionScreen* screen, uint32_t id, char team, char slot, int32_t flag) = nullptr;  // SessionScreen::assignPlayer 0x0070e6b0
  void (*cancelMission)(SessionScreen* screen) = nullptr;     // SessionScreen::cancelMission 0x0070fa30
  void (*controlsOn)(SessionScreen* screen) = nullptr;        // SessionScreen::controlsOn 0x00710030
  void (*controlsOff)(SessionScreen* screen) = nullptr;       // SessionScreen::controlsOff 0x00710180
  void (*someoneCheckedIn)(SessionScreen* screen) = nullptr;  // SessionScreen::someoneCheckedIn 0x0070ef90
  void (*setPlayerId)(PlayerNameObject* object, uint32_t id) = nullptr;  // PlayerNameObject::setPlayerId 0x0070c570
  void (*screenSwitch)(aObject* object, aEvent* event) = nullptr;  // lScreenSwitchEventHandler 0x0070b780
  void (*loadMission)() = nullptr;                            // LoadMissionCallback 0x0070c730
  void (*startMission)() = nullptr;                           // StartMissionCallback 0x0070c7d0
  void (*drawRoutine)(aObject* object) = nullptr;             // SessionScreenDrawRoutine 0x0070cac0
  void (*cancelToMPlayer)() = nullptr;                        // CancelToMPlayer 0x00703800
  void (*sendPing)(SessionManager* manager) = nullptr;        // test seam: SessionManager::SendPing 0x00752f80
};
extern SessionScreenHooks sessionScreenHooks;

// What the screen hands to its buttons and its paint: each calls its hook (stands for 0x0070b780, 0x0070c730, 0x0070c7d0, 0x0070cac0, 0x00703800).
void lScreenSwitchEventHandler(aObject* object, aEvent* event);
void LoadMissionCallback();
void StartMissionCallback();
void SessionScreenDrawRoutine(aObject* object);
void CancelToMPlayer();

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
  char* field54c = nullptr;                 // +0x54c
  char* playersText = nullptr;              // +0x550
};
aObject* newSessionScreen();
void logActivateSession(aObject* screen, int32_t joined);
