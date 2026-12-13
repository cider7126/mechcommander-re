#pragma once
// The original's L:\mcx\HonorB.cpp.
#include <cstdint>

#include "LinkUp/dplay.h"
#include "LinkUp/linkedlist.h"
#include "abl/ablgen.h"

class aCallback;
class aObject;
struct aEvent;
class DebuggerWindow;
class FIDPSession;
class MultiPlayer;
class SessionManager;

extern int32_t ScreenSaverActive;   // 0x0080a838
extern int32_t LowPowerActive;      // 0x0080a83c
extern int32_t PowerOffActive;      // 0x0080a840
extern int32_t DebugGameSystem;     // 0x0080a834
extern uint32_t AblIncludeDebugInfo;  // 0x0080a844
extern uint32_t AblDebuggerEnabled;   // 0x0080a848
extern uint32_t AblDebuggerX;         // 0x0080a84c
extern uint32_t AblDebuggerY;         // 0x007a5480 0x190
extern uint32_t AblDebuggerWidth;     // 0x007a5484 0x104
extern uint32_t AblDebuggerHeight;    // 0x007a5488 0x7d
extern uint32_t LogisticsHeapSize;    // 0x00797854 0xffffff
extern uint32_t uMessage;             // 0x0080a878
extern char moviePath[80];            // 0x0079447c "data\movies\"
extern char missionName[80];          // 0x007a54ac "MechCmdr1.fit"
extern char campaignFile[20];         // 0x007a5498 "campaign"
extern DebuggerWindow* ABLDebuggerWindow;  // 0x0080a828
extern aCallback* colorCallback;      // 0x0080a82c

// FIX (A): docs/fixes.md (HonorBHooks): the message boxes (MessageBoxA).
struct HonorBHooks {
  // MessageBoxA 0x00758f37
  int32_t (*messageBox)(const char* text, const char* caption, uint32_t flags) = nullptr;
};
extern HonorBHooks honorBHooks;

// MCX.EXE 2.99.7.2601 @ 0x006b3ee0 ?cycleColors@@YAXXZ (cycleColors)
void cycleColors();
// MCX.EXE 2.99.7.2601 @ 0x00758d50 ?killTheGame@@YAXXZ (killTheGame)
void killTheGame();
// MCX.EXE 2.99.7.2601 @ 0x00758da0 ?checkForCDInDrive@@YA_NJ_N@Z (checkForCDInDrive)
// FIX (A): docs/fixes.md (checkForCDInDrive).
bool checkForCDInDrive(int32_t which, bool allowExit);
// MCX.EXE 2.99.7.2601 @ 0x007590d0 _systemInit (systemInit)
void systemInit();
// FIX (A): docs/fixes.md (ABLDebuggerEventRoutine): the routine's calls into the debugger and the network.
struct AblDebuggerHooks {
  void (*processCommand)(int32_t command, char* text, int32_t number, AblAddr module);  // Debugger::processCommand 0x00620720
  void (*debugMode)();                                                                  // Debugger::debugMode 0x00620c50
  SessionManager* (*globalManager)();                       // SessionManager::GetGlobalPointer 0x007546b0
  void (*startGame)(SessionManager*);                       // 0x00752f00
  void (*hostSession)(SessionManager*, FIDPSession&, const char* name);  // 0x0074f660
  FLinkedList<FIDPSession>* (*getSessions)(SessionManager*);              // 0x00751750
  void (*joinSession)(SessionManager*, const LinkUpGuid*, const char* name);  // 0x0074f8a0
  void (*connectTCP)(SessionManager*, const char* address);                   // 0x00750490
  void (*processSystemMessages)(SessionManager*);                             // 0x00751d90
  void (*initLinkUpHeap)();                                                   // 0x0074d810
  SessionManager* (*newManager)();                                            // 0x0074dd70, 0x0074ddb0
  MultiPlayer* (*newPlayer)();                                                // 0x00604e40, 0x00604ec0
  int32_t (*connectIPX)(MultiPlayer*);                                        // 0x006061d0
};
extern AblDebuggerHooks ablDebuggerHooks;
// MCX.EXE 2.99.7.2601 @ 0x00759b40 ?ABLDebuggerEventRoutine@@YAXPAVaObject@@PAVaEvent@@@Z (ABLDebuggerEventRoutine)
void ABLDebuggerEventRoutine(aObject* object, aEvent* event);
extern int32_t ABLDebuggerPending;  // 0x007a5514
// MCX.EXE 2.99.7.2601 @ 0x0075a470 _userInit (userInit)
int32_t userInit();
// MCX.EXE 2.99.7.2601 @ 0x0075a880 _userDestroy (userDestroy)
void userDestroy();

// FIX (A): docs/fixes.md (openFastFiles).
// systemInit's FastFile part 0x007597a0
void openFastFiles();

// FIX (A): docs/fixes.md (installHonorB): the program's start through the original's own functions.
void installHonorB();
// FIX (A): docs/fixes.md (AppOptions::mission): set, the prefs' DirectDraw flag does not make the window full screen.
extern bool startWindowed;
