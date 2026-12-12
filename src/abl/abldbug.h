#pragma once
// abl\Abldbug: ABL's debugger (the original's L:\mcx\abl\Abldbug.cpp): breakpoints, watched variables, tracing and
// a command set, printed to a window of its own. The game never asks for it (ABLi_init's debug mode is 0), so none
// of this runs in the game; ported for preservation. docs/abl.md, "The debugger". MC1-55.
//
// Memory (as the rest of ABL, docs/abl.md "Memory"): the Debugger, each module's WatchManager and
// BreakPointManager and their lists live in AblStackHeap, linked by 32-bit addresses as in the original. A watched
// variable's node holds its watch's address in its info (+0x14).
#include <cstdint>

#include "abl/ablgen.h"
#include "gui/aobject.h"
#include "gui/awindow.h"

// The commands (processCommand's): MC2's DebugCommandCode names.
enum DebugCommandCode : int32_t {
  DEBUG_COMMAND_SET_MODULE, DEBUG_COMMAND_TRACE, DEBUG_COMMAND_STEP, DEBUG_COMMAND_BREAKPOINT_SET,
  DEBUG_COMMAND_BREAKPOINT_REMOVE, DEBUG_COMMAND_WATCH_SET, DEBUG_COMMAND_WATCH_REMOVE_ALL, DEBUG_COMMAND_PRINT,
  DEBUG_COMMAND_CONTINUE, DEBUG_COMMAND_HELP, DEBUG_COMMAND_INFO, NUM_DEBUG_COMMANDS
};

enum : int32_t { WATCH_STORE_OFF = 1, WATCH_STORE_ON = 2, WATCH_FETCH_OFF = 4, WATCH_FETCH_ON = 8, WATCH_BREAK = 16 };

// A watched variable (0x14 bytes, in its WatchManager's list).
struct Watch {
  AblAddr idPtr;         // +0x00 its node
  int32_t store;         // +0x04 its stores printed
  int32_t breakOnStore;  // +0x08 and stopped at
  int32_t fetch;         // +0x0c its reads printed
  int32_t breakOnFetch;  // +0x10 and stopped at
};
static_assert(sizeof(Watch) == 0x14, "Watch");

// A module's watched variables (0xc bytes).
struct WatchManager {
  int32_t maxWatches;  // +0x00
  int32_t numWatches;  // +0x04
  AblAddr watches;     // +0x08 maxWatches Watches

  static WatchManager* at(AblAddr manager) { return ablPtr<WatchManager>(manager); }
  // MCX.EXE 2.99.7.2601 @ 0x0061f430 ??2WatchManager@@SAPAXI@Z (WatchManager::operator new): never called; preserved.
  static AblAddr operator_new(uint32_t size);
  // MCX.EXE 2.99.7.2601 @ 0x0061f450 ??3WatchManager@@SAXPAX@Z (WatchManager::operator delete): never called;
  static void operator_delete(AblAddr manager);
  int32_t init(int32_t max);
  void destroy();
  AblAddr add(AblAddr idPtr);
  int32_t remove(AblAddr idPtr);
  int32_t removeAll();
  int32_t setStore(AblAddr idPtr, int32_t state, int32_t breakToDebug);
  int32_t setFetch(AblAddr idPtr, int32_t state, int32_t breakToDebug);
  int32_t getStore(AblAddr idPtr);
  int32_t getFetch(AblAddr idPtr);
  void print();
};
static_assert(sizeof(WatchManager) == 0xc, "WatchManager");

// A module's breakpoints: line numbers, kept in order (0xc bytes).
struct BreakPointManager {
  int32_t maxBreakPoints;  // +0x00
  int32_t numBreakPoints;  // +0x04
  AblAddr breakPoints;     // +0x08 maxBreakPoints lines, a word each

  static BreakPointManager* at(AblAddr manager) { return ablPtr<BreakPointManager>(manager); }
  // MCX.EXE 2.99.7.2601 @ 0x0061f7a0 ??2BreakPointManager@@SAPAXI@Z (BreakPointManager::operator new): never called;
  static AblAddr operator_new(uint32_t size);
  // MCX.EXE 2.99.7.2601 @ 0x0061f7c0 ??3BreakPointManager@@SAXPAX@Z (BreakPointManager::operator delete): never called;
  static void operator_delete(AblAddr manager);
  int32_t init(int32_t max);
  void destroy();
  int32_t add(int32_t lineNumber);
  int32_t remove(int32_t lineNumber);
  int32_t removeAll();
  int32_t isBreakPoint(int32_t lineNumber);
  void print();
};
static_assert(sizeof(BreakPointManager) == 0xc, "BreakPointManager");

// The debugger (0x30 bytes, AblStackHeap; ABLi_init makes the one there is).
struct Debugger {
  AblAddr module;             // +0x00 the module running
  AblAddr watchManager;       // +0x04 its
  AblAddr breakPointManager;  // +0x08 its
  AblAddr debugModule;        // +0x0c the module the commands work on
  int32_t enabled;            // +0x10 (nothing reads it)
  int32_t debugCommand;       // +0x14 in debug mode: debugMode runs frames until it is 0 (continue, or the quit)
  int32_t halt;               // +0x18 (nothing sets it)
  int32_t trace;              // +0x1c
  int32_t step;               // +0x20 debug mode at every statement
  int32_t traceEntry;         // +0x24 routines' entries printed
  int32_t traceExit;          // +0x28 and their exits
  // +0x2c the print callback. FIX (A): a 32-bit field can't hold our function pointer; it holds the callback's
  uint32_t printCallback;

  // MCX.EXE 2.99.7.2601 @ 0x007bbbd4 ?message@Debugger@@1PADA (Debugger::message)
  static char message[512];

  static Debugger* at(AblAddr d) { return ablPtr<Debugger>(d); }
  // MCX.EXE 2.99.7.2601 @ 0x0061f970 ??2Debugger@@SAPAXI@Z (Debugger::operator new): never called; preserved. From
  static AblAddr operator_new(uint32_t size);
  // MCX.EXE 2.99.7.2601 @ 0x0061f990 ??3Debugger@@SAXPAX@Z (Debugger::operator delete): never called; preserved.
  static void operator_delete(AblAddr d);
  int32_t init(void (*callback)(char* s), AblAddr newModule);
  void destroy();
  int32_t print(const char* s);
  void setModule(AblAddr newModule);
  int32_t setWatch(int32_t states);
  int32_t addBreakPoint();
  int32_t removeBreakPoint();
  void sprintStatement(char* dest);
  void sprintLineNumber(char* dest);
  void sprintDataValue(char* dest, AblAddr data, AblAddr dataType);
  int32_t sprintSimpleValue(char* dest, AblAddr symbol);
  int32_t sprintArrayValue(char* dest, AblAddr symbol, char* subscriptString);
  int32_t sprintValue(char* dest, char* exprString);
  int32_t traceStatementExecution();
  int32_t traceRoutineEntry(AblAddr idPtr);
  int32_t traceRoutineExit(AblAddr idPtr);
  int32_t traceDataStore(AblAddr id, AblAddr idType, AblAddr target, AblAddr targetType);
  int32_t traceDataFetch(AblAddr id, AblAddr idType, AblAddr data);
  void showValue();
  void assignVariable();
  void displayModuleInstanceRegistry(int32_t columns);
  void processCommand(int32_t commandId, char* strParam1, int32_t numParam1, AblAddr moduleParam1);
  void debugMode();
};
static_assert(sizeof(Debugger) == 0x30, "Debugger");

// MCX.EXE 2.99.7.2601 @ 0x00620d90 ?ABLi_getDebugger@@YAPAVDebugger@@XZ (ABLi_getDebugger)
Debugger* ABLi_getDebugger();

// The debugger window's output pane (0x4b4 bytes in the original): an aObject whose port scrolls up a line for
class ScrollingTextWindow : public aObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4b4); }
  ScrollingTextWindow() = default;
  // MCX.EXE 2.99.7.2601 @ 0x00620ef0 ??_GScrollingTextWindow@@UAEPAXI@Z (ScrollingTextWindow::`vector deleting
  ~ScrollingTextWindow() override;
  // MCX.EXE 2.99.7.2601 @ 0x00620fe0 ?init@ScrollingTextWindow@@UAEXXZ (ScrollingTextWindow::init)
  void init();
  // MCX.EXE 2.99.7.2601 @ 0x00620ff0 ?init@ScrollingTextWindow@@UAEJJJJJPAD@Z (ScrollingTextWindow::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x00621080 ?handleEvent@ScrollingTextWindow@@UAEXPAVaEvent@@@Z
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x00621090 ?resize@ScrollingTextWindow@@UAEXJJ@Z (ScrollingTextWindow::resize)
  void resize(int32_t w, int32_t h) override;
  // MCX.EXE 2.99.7.2601 @ 0x00621100 ?print@ScrollingTextWindow@@UAEXPAD@Z (ScrollingTextWindow::print)
  void print(char* s);
  // MCX.EXE 2.99.7.2601 @ 0x00621160 ?draw@ScrollingTextWindow@@UAEXXZ (ScrollingTextWindow::draw)
  void draw() override;

  int32_t cols = 0;  // +0x4ac its width / 10
  int32_t rows = 0;  // +0x4b0 its height / 10: the lines it shows, 10 pixels each
};

class aTextObject;

// 0x00784a80
class DebuggerWindow : public aTitleWindow {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x0075a850 ??_EDebuggerWindow@@UAEPAXI@Z (DebuggerWindow::`vector deleting destructor'):
  ~DebuggerWindow() override = default;
  // MCX.EXE 2.99.7.2601 @ 0x00620da0 ?init@DebuggerWindow@@UAEJJJJJPAD@Z (DebuggerWindow::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x00620f20 ?destroy@DebuggerWindow@@UAEXXZ (DebuggerWindow::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x00620f80 ?resize@DebuggerWindow@@UAEXJJ@Z (DebuggerWindow::resize)
  void resize(int32_t w, int32_t h) override;
};

extern ScrollingTextWindow* ABLDebuggerOut;  // 0x0080a820
extern ScrollingTextWindow* GameSystemWindow;  // 0x0080a81c
extern aTextObject* ABLDebuggerIn;           // 0x0080a824
