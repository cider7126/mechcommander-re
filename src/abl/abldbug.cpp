// abl\Abldbug: ABL's debugger (the original's L:\mcx\abl\Abldbug.cpp). The Debugger is never made in the game;
// preserved. Its output pane is made by DebuggerWindow, and by userInit as the "Game System" window when the ini
// has a DebugGameSystem block.
// docs/abl.md, "The debugger". MC1-55.
#include "abl/abldbug.h"
#include "crt/atol.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Vfx/vfx.h"
#include "crt/fixed.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/atextbox.h"
#include "gui/display.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "network/multplyr.h"

char Debugger::message[512];

namespace {
// FIX (A): the print callbacks the debuggers were given, by the number Debugger::printCallback holds.
constexpr uint32_t kMaxCallbacks = 16;
void (*printCallbacks[kMaxCallbacks])(char*);

uint32_t callbackNumber(void (*callback)(char*)) {
  if (callback == nullptr) return 0;
  for (uint32_t i = 0; i < kMaxCallbacks; i++) {
    if (printCallbacks[i] == callback) return i + 1;
    if (printCallbacks[i] == nullptr) {
      printCallbacks[i] = callback;
      return i + 1;
    }
  }
  return 0;
}

// FIX (A): the original's sprintf and strcat write any length into the debugger's 512-byte message (or the 512
constexpr size_t kText = sizeof(Debugger::message);
void format(char* dest, const char* f, ...) {
  va_list args;
  va_start(args, f);
  vsnprintf(dest, kText, f, args);
  va_end(args);
}
void append(char* dest, const char* text) {
  size_t used = strlen(dest);
  if (used < kText - 1) strncat(dest, text, kText - 1 - used);
}

ABLModule* moduleAt(AblAddr module) { return ABLModule::at(module); }

// FIX (A): asked for a local when its routine isn't running (the window's "p" between stops), the original walks
// whatever frame is left and reads outside ABL's memory (address 0x10 after a module's run), which crashes. Here
AblAddr itemOf(const SymTableNode* s) {
  AblAddr item = 0;
  switch (s->defn.data.varType) {
  case VAR_TYPE_NORMAL: {
    AblAddr frame = stackFrameBasePtr;
    for (int32_t delta = level - s->level; delta > 0; delta--) {
      if (!ablIsMemory(frame + 4, 4)) return 0;
      frame = static_cast<AblAddr>(ablGet32(frame + 4));
    }
    item = frame + static_cast<AblAddr>(s->defn.data.offset * 4);
    break;
  }
  case VAR_TYPE_STATIC:
    item = StaticDataPtr + static_cast<AblAddr>(s->defn.data.offset * 4);
    break;
  case VAR_TYPE_ETERNAL:
    item = stack + static_cast<AblAddr>(s->defn.data.offset * 4);
    break;
  default:
    return 0;
  }
  return ablIsMemory(item, 4) ? item : 0;
}
}


// MCX.EXE 2.99.7.2601 @ 0x0061f430 ??2WatchManager@@SAPAXI@Z (WatchManager::operator new): never called; preserved.
AblAddr WatchManager::operator_new(uint32_t size) { return ablMalloc(AblStackHeap, size); }

// MCX.EXE 2.99.7.2601 @ 0x0061f450 ??3WatchManager@@SAXPAX@Z (WatchManager::operator delete): never called; preserved.
void WatchManager::operator_delete(AblAddr manager) { ablFree(AblStackHeap, manager); }

// MCX.EXE 2.99.7.2601 @ 0x0061f470 ?init@WatchManager@@QAEJJ@Z (WatchManager::init): never called; preserved. Room for
int32_t WatchManager::init(int32_t max) {
  maxWatches = max;
  numWatches = 0;
  watches = ablMalloc(AblStackHeap, static_cast<uint32_t>(max * 0x14));
  return watches != 0 ? 0 : -1;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f4b0 ?destroy@WatchManager@@QAEXXZ (WatchManager::destroy): never called; preserved. The
void WatchManager::destroy() {
  if (watches != 0) {
    ablFree(AblStackHeap, watches);
    watches = 0;
  }
  maxWatches = 0;
  numWatches = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f4e0 ?add@WatchManager@@QAEPAU_Watch@@PAU_SymTableNode@@@Z (WatchManager::add): never
AblAddr WatchManager::add(AblAddr idPtr) {
  SymTableNode* id = sym(idPtr);
  int32_t key = id->defnKey;
  if (key != DFN_CONST && (key < DFN_VAR || key > DFN_REFPARAM)) return 0;
  if (id->info != 0) return id->info;
  if (numWatches >= maxWatches) return 0;
  // FIX (A): after removeAll a stale watch's removal (see remove) can take the count below 0; the original then
  if (numWatches < 0) return 0;
  AblAddr w = watches + static_cast<AblAddr>(numWatches * 0x14);
  id->info = w;
  *ablPtr<Watch>(w) = Watch{idPtr, 0, 0, 0, 0};
  numWatches++;
  return w;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f570 ?remove@WatchManager@@QAEJPAU_SymTableNode@@@Z (WatchManager::remove): never called;
int32_t WatchManager::remove(AblAddr idPtr) {
  if (idPtr == 0) return 1;
  SymTableNode* id = sym(idPtr);
  if (id->info == 0) return 2;
  int32_t index = 0;
  for (AblAddr w = watches; index < numWatches; index++, w += 0x14)
    if (w == id->info) break;
  id->info = 0;
  numWatches--;
  if (index < numWatches) {
    Watch* at = ablPtr<Watch>(watches + static_cast<AblAddr>(index * 0x14));
    for (int32_t n = numWatches - index; n != 0; n--) {
      *at = at[1];
      sym(at->idPtr)->info = watches + static_cast<AblAddr>(index * 0x14);
    }
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f610 ?removeAll@WatchManager@@QAEJXZ (WatchManager::removeAll): never called; preserved.
int32_t WatchManager::removeAll() {
  int32_t count = numWatches;
  Watch* w = ablPtr<Watch>(watches);
  for (int32_t n = count; n > 0; n--, w++) {
    AblAddr idPtr = w->idPtr;
    *w = Watch{};
    sym(idPtr)->info = 0;
  }
  numWatches = 0;
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f650 ?setStore@WatchManager@@QAEJPAU_SymTableNode@@HH@Z (WatchManager::setStore): never
int32_t WatchManager::setStore(AblAddr idPtr, int32_t state, int32_t breakToDebug) {
  if (idPtr == 0) return 1;
  AblAddr w = sym(idPtr)->info;
  if (state != 0) {
    if (w == 0 && (w = add(idPtr)) == 0) return 2;
    ablPtr<Watch>(w)->store = 1;
    ablPtr<Watch>(w)->breakOnStore = breakToDebug;
    return 0;
  }
  if (w != 0) {
    if (ablPtr<Watch>(w)->fetch != 0) {
      ablPtr<Watch>(w)->store = 0;
      ablPtr<Watch>(w)->breakOnStore = 0;
      return 0;
    }
    remove(idPtr);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f6d0 ?setFetch@WatchManager@@QAEJPAU_SymTableNode@@HH@Z (WatchManager::setFetch): never
int32_t WatchManager::setFetch(AblAddr idPtr, int32_t state, int32_t breakToDebug) {
  if (idPtr == 0) return 1;
  AblAddr w = sym(idPtr)->info;
  if (state != 0) {
    if (w == 0 && (w = add(idPtr)) == 0) return 2;
    ablPtr<Watch>(w)->fetch = 1;
    ablPtr<Watch>(w)->breakOnFetch = breakToDebug;
    return 0;
  }
  if (w != 0) {
    if (ablPtr<Watch>(w)->store != 0) {
      ablPtr<Watch>(w)->fetch = 0;
      ablPtr<Watch>(w)->breakOnFetch = 0;
      return 0;
    }
    remove(idPtr);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f750 ?getStore@WatchManager@@QAEJPAU_SymTableNode@@@Z (WatchManager::getStore): never
int32_t WatchManager::getStore(AblAddr idPtr) {
  AblAddr w = sym(idPtr)->info;
  return w == 0 ? 0 : ablPtr<Watch>(w)->store;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f770 ?getFetch@WatchManager@@QAEJPAU_SymTableNode@@@Z (WatchManager::getFetch): never
int32_t WatchManager::getFetch(AblAddr idPtr) {
  AblAddr w = sym(idPtr)->info;
  return w == 0 ? 0 : ablPtr<Watch>(w)->fetch;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f790 ?print@WatchManager@@QAEXXZ (WatchManager::print): never called; preserved. Nothing
void WatchManager::print() {}


// MCX.EXE 2.99.7.2601 @ 0x0061f7a0 ??2BreakPointManager@@SAPAXI@Z (BreakPointManager::operator new): never called;
AblAddr BreakPointManager::operator_new(uint32_t size) { return ablMalloc(AblStackHeap, size); }

// MCX.EXE 2.99.7.2601 @ 0x0061f7c0 ??3BreakPointManager@@SAXPAX@Z (BreakPointManager::operator delete): never called;
void BreakPointManager::operator_delete(AblAddr manager) { ablFree(AblStackHeap, manager); }

// MCX.EXE 2.99.7.2601 @ 0x0061f7e0 ?init@BreakPointManager@@QAEJJ@Z (BreakPointManager::init): never called; preserved.
int32_t BreakPointManager::init(int32_t max) {
  maxBreakPoints = max;
  numBreakPoints = 0;
  breakPoints = ablMalloc(AblStackHeap, static_cast<uint32_t>(max) << 2);
  return breakPoints != 0 ? 0 : -1;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f810 ?destroy@BreakPointManager@@QAEXXZ (BreakPointManager::destroy): never called;
void BreakPointManager::destroy() {
  if (breakPoints != 0) {
    ablFree(AblStackHeap, breakPoints);
    breakPoints = 0;
  }
  maxBreakPoints = 0;
  numBreakPoints = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f840 ?add@BreakPointManager@@QAEJJ@Z (BreakPointManager::add): never called; preserved. A
int32_t BreakPointManager::add(int32_t lineNumber) {
  int32_t count = numBreakPoints;
  if (count == maxBreakPoints) return 1;
  if (lineNumber < 1) return 2;
  int32_t index = 0;
  for (; index < count; index++) {
    int32_t line = ablGet32(breakPoints + static_cast<AblAddr>(index * 4));
    if (lineNumber == line) return 0;
    if (lineNumber < line) break;
  }
  if (index < count) {
    AblAddr p = breakPoints + static_cast<AblAddr>(index * 4);
    for (int32_t n = count - index; n != 0; n--, p += 4) ablPut32(p + 4, ablGet32(p));
  }
  numBreakPoints = count + 1;
  ablPut32(breakPoints + static_cast<AblAddr>(index * 4), lineNumber);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f8c0 ?remove@BreakPointManager@@QAEJJ@Z (BreakPointManager::remove): never called;
int32_t BreakPointManager::remove(int32_t lineNumber) {
  int32_t index = 0;
  for (; index < numBreakPoints; index++)
    if (lineNumber == ablGet32(breakPoints + static_cast<AblAddr>(index * 4))) break;
  int32_t count = --numBreakPoints;
  if (index < count) {
    AblAddr p = breakPoints + static_cast<AblAddr>(index * 4);
    for (int32_t n = count - index; n != 0; n--, p += 4) ablPut32(p, ablGet32(p + 4));
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f910 ?removeAll@BreakPointManager@@QAEJXZ (BreakPointManager::removeAll): never called;
int32_t BreakPointManager::removeAll() {
  int32_t count = numBreakPoints;
  numBreakPoints = 0;
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f920 ?isBreakPoint@BreakPointManager@@QAEHJ@Z (BreakPointManager::isBreakPoint): never
int32_t BreakPointManager::isBreakPoint(int32_t lineNumber) {
  for (int32_t i = 0; i < numBreakPoints; i++)
    if (lineNumber == ablGet32(breakPoints + static_cast<AblAddr>(i * 4))) return 1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f960 ?print@BreakPointManager@@QAEXXZ (BreakPointManager::print): never called;
void BreakPointManager::print() {}


// MCX.EXE 2.99.7.2601 @ 0x0061f970 ??2Debugger@@SAPAXI@Z (Debugger::operator new): never called; preserved. From
AblAddr Debugger::operator_new(uint32_t size) { return ablMalloc(AblStackHeap, size); }

// MCX.EXE 2.99.7.2601 @ 0x0061f990 ??3Debugger@@SAXPAX@Z (Debugger::operator delete): never called; preserved.
void Debugger::operator_delete(AblAddr d) { ablFree(AblStackHeap, d); }

// MCX.EXE 2.99.7.2601 @ 0x0061f9b0 ?init@Debugger@@QAEJP6AXPAD@ZPAVABLModule@@@Z (Debugger::init): never called;
int32_t Debugger::init(void (*callback)(char* s), AblAddr newModule) {
  printCallback = callbackNumber(callback);
  module = newModule;
  if (newModule != 0) {
    watchManager = moduleAt(newModule)->watchManager;
    breakPointManager = moduleAt(newModule)->breakPointManager;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061f9e0 ?destroy@Debugger@@QAEXXZ (Debugger::destroy): never called; preserved. Nothing.
void Debugger::destroy() {}

// MCX.EXE 2.99.7.2601 @ 0x0061f9f0 ?print@Debugger@@QAEJPAD@Z (Debugger::print)
// Caller: MechWarrior::debugPrint 0x006a81d0.
int32_t Debugger::print(const char* s) {
  if (printCallback != 0 && printCallback <= kMaxCallbacks) printCallbacks[printCallback - 1](const_cast<char*>(s));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061fa10 ?setModule@Debugger@@QAEXPAVABLModule@@@Z (Debugger::setModule): never called;
void Debugger::setModule(AblAddr newModule) {
  ABLModule* m = moduleAt(newModule);
  module = newModule;
  breakPointManager = m->breakPointManager;
  watchManager = m->watchManager;
  step = m->step;
  traceExit = m->trace;
  traceEntry = m->trace;
  trace = m->trace;
}

// MCX.EXE 2.99.7.2601 @ 0x0061fa40 ?setWatch@Debugger@@QAEJJ@Z (Debugger::setWatch): never called; preserved.
int32_t Debugger::setWatch(int32_t states) {
  getToken();
  if (curToken != TKN_IDENTIFIER) {
    if (curToken != TKN_SEMICOLON) return 0;
    print("Variables currently watched:\n");
    WatchManager::at(watchManager)->print();
    return 0;
  }
  AblAddr idPtr = 0;
  searchAndFindAllSymTables(idPtr);
  getToken();
  int32_t breakToDebug = (states >> 4) & 1;
  WatchManager* w = WatchManager::at(watchManager);
  if ((states & WATCH_STORE_OFF) != 0)
    w->setStore(idPtr, 0, breakToDebug);
  else if ((states & WATCH_STORE_ON) != 0)
    w->setStore(idPtr, 1, breakToDebug);
  if ((states & WATCH_FETCH_OFF) != 0)
    w->setFetch(idPtr, 0, breakToDebug);
  else if ((states & WATCH_FETCH_ON) != 0)
    w->setFetch(idPtr, 1, breakToDebug);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061fb10 ?addBreakPoint@Debugger@@QAEJXZ (Debugger::addBreakPoint): never called;
int32_t Debugger::addBreakPoint() {
  getToken();
  if (curToken == TKN_NUMBER) {
    if (curLiteral.type == LIT_INTEGER) BreakPointManager::at(breakPointManager)->add(curLiteral.integer);
    getToken();
  } else if (curToken == TKN_SEMICOLON) {
    print("Variables currently watched:\n");
    BreakPointManager::at(breakPointManager)->print();
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061fb60 ?removeBreakPoint@Debugger@@QAEJXZ (Debugger::removeBreakPoint): never called;
int32_t Debugger::removeBreakPoint() {
  getToken();
  if (curToken == TKN_NUMBER) {
    if (curLiteral.type == LIT_INTEGER) BreakPointManager::at(breakPointManager)->remove(curLiteral.integer);
    getToken();
  } else if (curToken == TKN_SEMICOLON) {
    BreakPointManager::at(breakPointManager)->removeAll();
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0061fbb0 ?sprintStatement@Debugger@@QAEXPAD@Z (Debugger::sprintStatement): never called;
void Debugger::sprintStatement(char* dest) {
  AblAddr p = statementStartPtr;
  bool last = false;
  do {
    int32_t code = static_cast<int8_t>(ablByte(p));
    AblAddr next = p + 1;
    switch (code) {
    case TKN_SEMICOLON: case TKN_END_IF: case TKN_END_WHILE: case TKN_END_FOR: case TKN_END_FUNCTION:
    case TKN_END_MODULE: case TKN_END_LIBRARY: case TKN_END_CASE: case TKN_END_SWITCH: case TKN_THEN:
      last = true;
      break;
    case TKN_STATEMENT_MARKER:
      return;
    default:
      break;
    }
    switch (code) {
    case TKN_IDENTIFIER:
    case TKN_NUMBER:
    case TKN_STRING:
      append(dest, " ");
      append(dest, str(sym(static_cast<AblAddr>(ablGet32(p + 1)))->name));
      next = p + 5;
      break;
    case TKN_ADDRESS_MARKER:
      next = p + 5;
      break;
    default:
      append(dest, " ");
      // FIX (A): a byte that is no token reads past TokenStrings in the original; the code never holds one.
      if (code >= 0 && code < NUM_TOKENS) append(dest, TokenStrings[code]);
      break;
    }
    p = next;
  } while (!last);
}

// MCX.EXE 2.99.7.2601 @ 0x0061fd80 ?sprintLineNumber@Debugger@@QAEXPAD@Z (Debugger::sprintLineNumber): never
void Debugger::sprintLineNumber(char* dest) { format(dest, "LINE#"); }

// MCX.EXE 2.99.7.2601 @ 0x0061fda0 ?sprintDataValue@Debugger@@QAEXPADPATStackItem@@PAU_Type@@@Z
void Debugger::sprintDataValue(char* dest, AblAddr data, AblAddr dataType) {
  if (typ(dataType)->form == FRM_ENUM && dataType != BooleanTypePtr) dataType = IntegerTypePtr;
  if (dataType == IntegerTypePtr) {
    format(dest, "%d", ablGet32(data));
  } else if (dataType == RealTypePtr) {
    format(dest, "%s", crtFixed(static_cast<double>(ablGetReal(data)), 6).c_str());
  } else if (dataType == BooleanTypePtr) {
    format(dest, "%s", ablGet32(data) == 1 ? "true" : "false");
  } else if (dataType == CharTypePtr) {
    format(dest, "%c", ablByte(data));
  } else if (typ(dataType)->form == FRM_ARRAY) {
    format(dest, typ(dataType)->info.array.elementTypePtr == CharTypePtr ? "CHAR ARRAY" : "ARRAY");
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0061fea0 ?sprintSimpleValue@Debugger@@QAEJPADPAU_SymTableNode@@@Z
int32_t Debugger::sprintSimpleValue(char* dest, AblAddr symbol) {
  const SymTableNode* s = sym(symbol);
  AblAddr type = s->typePtr;
  if (s->defnKey == DFN_CONST) {
    if (type == IntegerTypePtr)
      format(dest, "%d", s->defn.constant.integer);
    else if (type == CharTypePtr)
      format(dest, "%c", static_cast<int32_t>(s->defn.constant.character));
    else
      format(dest, "%s", crtFixed(static_cast<double>(s->defn.constant.real), 4).c_str());
    return 0;
  }
  AblAddr item = itemOf(s);
  if (s->defnKey == DFN_REFPARAM && typ(type)->form != FRM_ARRAY && item != 0) {
    item = static_cast<AblAddr>(ablGet32(item));
    if (!ablIsMemory(item, 4)) item = 0;  // FIX (A): as itemOf's
  }
  if (item == 0) {
    dest[0] = 0;
    return 0;
  }
  AblAddr base = baseType(type);
  if (typ(type)->form == FRM_ARRAY)
    format(dest, "ARRAY");
  else if (base == IntegerTypePtr || typ(type)->form == FRM_ENUM)
    format(dest, "%d", ablGet32(item));
  else if (base == CharTypePtr)
    format(dest, "\"%c\"", static_cast<int32_t>(static_cast<int8_t>(ablByte(item))));
  else
    format(dest, "%s", crtFixed(static_cast<double>(ablGetReal(item)), 4).c_str());
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00620030 ?sprintArrayValue@Debugger@@QAEJPADPAU_SymTableNode@@0@Z
int32_t Debugger::sprintArrayValue(char* dest, AblAddr symbol, char* subscriptString) {
  const SymTableNode* s = sym(symbol);
  if (s->defnKey == DFN_CONST) {
    format(dest, "\"%s\"", str(s->defn.constant.stringPtr));
    return 0;
  }
  AblAddr item = itemOf(s);
  if (item == 0) {
    dest[0] = 0;
    return 0;
  }
  AblAddr type = s->typePtr;
  AblAddr data = static_cast<AblAddr>(ablGet32(item));
  if (subscriptString != nullptr) {
    for (char* token = strtok(subscriptString + 1, ",]"); token != nullptr; token = strtok(nullptr, ",]")) {
      int32_t index = crtAtol(token);
      if (index < 0 || index >= typ(type)->info.array.elementCount) return 1;
      type = typ(type)->info.array.elementTypePtr;
      data += static_cast<AblAddr>(typ(type)->size * index);
    }
  }
  AblAddr base = baseType(type);
  if (typ(type)->form == FRM_ARRAY) {
    if (typ(type)->info.array.elementTypePtr == CharTypePtr)
      format(dest, "\"%s\"", str(data));
    else
      format(dest, "Could you be more specific?");
  } else if (base == IntegerTypePtr || typ(type)->form == FRM_ENUM) {
    format(dest, "%d", ablGet32(data));
  } else if (base == CharTypePtr) {
    format(dest, "\"%c\"", static_cast<int32_t>(static_cast<int8_t>(ablByte(data))));
  } else {
    format(dest, "%s", crtFixed(static_cast<double>(ablGetReal(data)), 4).c_str());
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006201d0 ?sprintValue@Debugger@@QAEJPAD0@Z (Debugger::sprintValue): never called; preserved.
int32_t Debugger::sprintValue(char* dest, char* exprString) {
  char* bracket = strchr(exprString, '[');
  if (bracket == nullptr) {
    ABLModule* m = moduleAt(debugModule);
    AblAddr symbol = m->findSymbol(exprString, CurRoutineIdPtr, 0);
    if (symbol == 0) return 1;
    if (typ(sym(symbol)->typePtr)->form != FRM_ARRAY) {
      sprintSimpleValue(dest, symbol);
      return 0;
    }
    symbol = m->findSymbol(exprString, CurRoutineIdPtr, 0);
    if (symbol == 0) return 1;
    sprintArrayValue(dest, symbol, nullptr);
    return 0;
  }
  // FIX (A): the original strcpy's the subscripts into 256 bytes, any length; here they stop at 255.
  char subscripts[256];
  snprintf(subscripts, sizeof(subscripts), "%s", bracket);
  *bracket = 0;
  AblAddr symbol = moduleAt(debugModule)->findSymbol(exprString, CurRoutineIdPtr, 0);
  if (symbol == 0) return 1;
  sprintArrayValue(dest, symbol, subscripts);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006202f0 ?traceStatementExecution@Debugger@@QAEJXZ (Debugger::traceStatementExecution): never
int32_t Debugger::traceStatementExecution() {
  int32_t stepping = step;
  if (breakPointManager != 0 && BreakPointManager::at(breakPointManager)->isBreakPoint(execLineNumber) != 0) {
    ABLModule* m = moduleAt(module);
    format(message, "HIT BP: (%d) %s [%d]", m->id, m->name, execLineNumber);
    print(message);
    debugMode();
    return 0;
  }
  if (stepping != 0) debugMode();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00620360 ?traceRoutineEntry@Debugger@@QAEJPAU_SymTableNode@@@Z (Debugger::traceRoutineEntry):
int32_t Debugger::traceRoutineEntry(AblAddr idPtr) {
  if (traceEntry != 0) {
    ABLModule* m = moduleAt(module);
    format(message, "ENTER (%d) %s:%s", m->id, m->name, str(sym(idPtr)->name));
    print(message);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006203b0 ?traceRoutineExit@Debugger@@QAEJPAU_SymTableNode@@@Z (Debugger::traceRoutineExit):
int32_t Debugger::traceRoutineExit(AblAddr idPtr) {
  if (traceExit != 0) {
    ABLModule* m = moduleAt(module);
    format(message, "EXIT (%d) %s:%s", m->id, m->name, str(sym(idPtr)->name));
    print(message);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00620400 ?traceDataStore@Debugger@@QAEJPAU_SymTableNode@@PAU_Type@@PATStackItem@@1@Z
int32_t Debugger::traceDataStore(AblAddr id, AblAddr idType, AblAddr target, AblAddr targetType) {
  AblAddr w = sym(id)->info;
  if (w == 0 || ablPtr<Watch>(w)->store == 0) return 0;
  // FIX (A): the original's buffer is left as it was when the type has no text (none does in practice).
  char value[256] = "";
  sprintDataValue(value, target, targetType);
  ABLModule* m = moduleAt(module);
  format(message,
         typ(idType)->form == FRM_ARRAY ? "STORE: (%d) %s [%d] -> %s[#] = %s\n" : "STORE: (%d) %s [%d] -> %s = %s\n",
         m->id, m->name, execLineNumber, str(sym(id)->name), value);
  print(message);
  if (ablPtr<Watch>(w)->breakOnStore != 0) debugMode();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006204a0 ?traceDataFetch@Debugger@@QAEJPAU_SymTableNode@@PAU_Type@@PATStackItem@@@Z
int32_t Debugger::traceDataFetch(AblAddr id, AblAddr idType, AblAddr data) {
  AblAddr w = sym(id)->info;
  if (w == 0 || ablPtr<Watch>(w)->fetch == 0) return 0;
  char value[256] = "";  // FIX (A): as traceDataStore's
  sprintDataValue(value, data, idType);
  ABLModule* m = moduleAt(module);
  format(message,
         typ(sym(id)->typePtr)->form == FRM_ARRAY ? "FETCH: (%d) %s [%d] - %s[#] = %s\n"
                                                  : "FETCH: (%d) %s [%d] - %s = %s\n",
         m->id, m->name, execLineNumber, str(sym(id)->name), value);
  print(message);
  if (ablPtr<Watch>(w)->breakOnFetch != 0) debugMode();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00620540 ?showValue@Debugger@@QAEXXZ (Debugger::showValue): never called; preserved.
void Debugger::showValue() {
  getToken();
  if (curToken == TKN_SEMICOLON) {
    print("Bad Expression.\n");
    return;
  }
  AblAddr type = expression();
  if (errorCount >= 1) return;
  AblAddr savedCode = codeSegmentPtr;
  int32_t savedToken = codeToken;
  execExpression();
  if (typ(type)->form == FRM_ARRAY) {
    print("SHOW ARRAY\n");
  } else {
    char value[256] = "";  // FIX (A): as traceDataStore's
    sprintDataValue(value, tos, type);
    strncat(value, "\n", sizeof(value) - strlen(value) - 1);
    print(value);
  }
  pop();
  codeSegmentPtr = savedCode;
  codeToken = savedToken;
}

// MCX.EXE 2.99.7.2601 @ 0x00620620 ?assignVariable@Debugger@@QAEXXZ (Debugger::assignVariable): never called;
void Debugger::assignVariable() { getToken(); }

// MCX.EXE 2.99.7.2601 @ 0x00620630 ?displayModuleInstanceRegistry@Debugger@@QAEXJ@Z
void Debugger::displayModuleInstanceRegistry(int32_t /*columns*/) {
  for (int32_t row = 0, right = 1; row < (NumModuleInstances + 1) / 2; row++, right += 2) {
    char line[200];
    char second[40];
    ABLModule* left = ABLModule::at(static_cast<AblAddr>(ablWord(ModuleInstanceRegistry + 8 * row)));
    snprintf(line, sizeof(line), "(%02d) %-20s ", left->id, left->name);
    if (right < NumModuleInstances) {
      ABLModule* m = ABLModule::at(static_cast<AblAddr>(ablWord(ModuleInstanceRegistry + 8 * row + 4)));
      snprintf(second, sizeof(second), "(%02d) %-20s ", m->id, m->name);
      strncat(line, second, sizeof(line) - strlen(line) - 1);
    }
    print(line);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00620720 ?processCommand@Debugger@@QAEXJPADJPAVABLModule@@@Z (Debugger::processCommand):
void Debugger::processCommand(int32_t commandId, char* strParam1, int32_t numParam1, AblAddr moduleParam1) {
  switch (commandId) {
  case DEBUG_COMMAND_SET_MODULE:
    if (moduleParam1 == 0) {
      print(" ");
      displayModuleInstanceRegistry(2);
      format(message, "CURRENT MODULE: %s", moduleAt(debugModule)->name);
    } else {
      debugModule = moduleParam1;
      print(" ");
      format(message, "SET MODULE: %s", moduleAt(debugModule)->name);
    }
    break;
  case DEBUG_COMMAND_TRACE: {
    ABLModule* m = moduleAt(debugModule);
    if (numParam1 == 0) {
      m->trace = 0;
      m->traceEntry = 0;
      m->traceExit = 0;
      if (module != debugModule) return;
      trace = traceEntry = traceExit = 0;
      return;
    }
    m->trace = 1;
    m->traceEntry = 1;
    m->traceExit = 1;
    m->step = 0;
    if (module != debugModule) return;
    trace = traceEntry = traceExit = 1;
    step = 0;
    return;
  }
  case DEBUG_COMMAND_STEP: {
    ABLModule* m = moduleAt(debugModule);
    if (numParam1 == 0) {
      m->step = 0;
      if (module != debugModule) return;
      step = 0;
      return;
    }
    m->step = 1;
    m->trace = 0;
    m->traceEntry = 0;
    m->traceExit = 0;
    if (module != debugModule) return;
    step = 1;
    trace = traceEntry = traceExit = 0;
    return;
  }
  case DEBUG_COMMAND_BREAKPOINT_SET: {
    print(" ");
    ABLModule* m = moduleAt(debugModule);
    BreakPointManager::at(m->breakPointManager)->add(numParam1);
    format(message, "SET BP: %s (%d)", m->name, numParam1);
    break;
  }
  case DEBUG_COMMAND_BREAKPOINT_REMOVE: {
    print(" ");
    ABLModule* m = moduleAt(debugModule);
    BreakPointManager::at(m->breakPointManager)->remove(numParam1);
    format(message, "REMOVE BP: %s (%d)", m->name, numParam1);
    break;
  }
  case DEBUG_COMMAND_WATCH_SET: {
    print(" ");
    ABLModule* m = moduleAt(debugModule);
    AblAddr idPtr = m->findSymbol(strParam1, 0, 0);
    if (idPtr == 0) {
      print("Unknown identifier in current scope.\n");
      return;
    }
    WatchManager* w = WatchManager::at(m->watchManager);
    int32_t breakToDebug = (numParam1 >> 4) & 1;
    if ((numParam1 & WATCH_STORE_ON) != 0 && w->setStore(idPtr, 1, breakToDebug) == 2) {
      print("Reached max watch limit--unable to set watch.\n");
      return;
    }
    if ((numParam1 & WATCH_FETCH_ON) != 0 && w->setFetch(idPtr, 1, breakToDebug) == 2) {
      print("Reached max watch limit--unable to set watch.\n");
      return;
    }
    if ((numParam1 & WATCH_STORE_OFF) != 0) w->setStore(idPtr, 0, breakToDebug);
    if ((numParam1 & WATCH_FETCH_OFF) != 0) w->setFetch(idPtr, 0, breakToDebug);
    int32_t store = w->getStore(idPtr);
    int32_t fetch = w->getFetch(idPtr);
    if (store == 0 && fetch == 0) {
      format(message, "REMOVE WATCH: %s.%s", m->name, strParam1);
    } else {
      format(message, "SET WATCH: %s.%s (", m->name, strParam1);
      if (store != 0) append(message, "s");
      if (fetch != 0) append(message, "f");
      append(message, ")");
    }
    break;
  }
  case DEBUG_COMMAND_WATCH_REMOVE_ALL:
    WatchManager::at(moduleAt(debugModule)->watchManager)->removeAll();
    return;
  case DEBUG_COMMAND_PRINT: {
    print(" ");
    int32_t result = sprintValue(message, strParam1);
    if (result == 0) break;
    if (result == 1) print("Unknown identifier in current scope.");
    return;
  }
  case DEBUG_COMMAND_CONTINUE:
    debugCommand = 0;
    return;
  case DEBUG_COMMAND_HELP:
    print(" ");
    print("b{+|-} <line#>         set/remove breakpt");
    print("m [0 thru warrior #]   set current module (or list them)");
    print("w[f|s]{+|-}{.} <variable> set/remove variable watch (fetch & store)");
    print("p <variable>           display current value of variable");
    print("s{+|-}                 start/stop step mode");
    print("t{+|-}                 start/stop trace mode");
    print("??                     current module info");
    print("?                      help");
    return;
  case DEBUG_COMMAND_INFO: {
    print(" ");
    format(message, "CURRENT MODULE: %s", moduleAt(debugModule)->name);
    print(message);
    ABLModule* m = moduleAt(debugModule);
    int32_t numStaticVars = 0, totalSize = 0, largest = 0;
    m->getInfo(numStaticVars, totalSize, nullptr);
    if (numStaticVars < 0x101) {
      int32_t sizes[256];
      m->getInfo(numStaticVars, totalSize, sizes);
      for (int32_t i = 0; i < numStaticVars; i++)
        if (largest < sizes[i]) largest = sizes[i];
    }
    format(message, "%d static vars, %d bytes, %d largest", numStaticVars, totalSize, largest);
    break;
  }
  default:
    return;
  }
  print(message);
}

// MCX.EXE 2.99.7.2601 @ 0x00620cff (Debugger::debugMode's MPlayer->processReceiveList)
void ablProcessReceiveList() {
  if (events.MPlayer != nullptr) static_cast<MultiPlayer*>(events.MPlayer)->processReceiveList();  // 0x620d09
}

// MCX.EXE 2.99.7.2601 @ 0x00620c50 ?debugMode@Debugger@@QAEXXZ (Debugger::debugMode)
// Caller: MechWarrior::debugPrint 0x006a81d0.
void Debugger::debugMode() {
  message[0] = 0;
  debugModule = module;
  sprintStatement(message);
  print(message);
  debugCommand = 1;
  do {
    shell.startTime = ::display.counter();
    // FIX (A): Windows' PeekMessage, TranslateMessage and DispatchMessage are the front end's and the shell's own
    DisplayMessage msg;
    while (::display.peekMessage(&msg)) {
      if (msg.message == WM_QUIT) {
        debugCommand = halt = trace = step = traceEntry = traceExit = 0;
        break;
      }
      winput::translate(msg);
      WndProc(msg.message, msg.wParam, msg.lParam);
    }
    if (shell.applicationActive != 0) {
      UpdateDisplay(shell.takeScreenShot, 0, 0, 0, 0);
      shell.takeScreenShot = 0;
      shell.stopTime = ::display.counter();
      if (ablGameState.processReceiveList) ablGameState.processReceiveList();
      CheckMouse();
    }
    const int32_t hiDiff = int32_t(uint32_t(shell.stopTime >> 32) - uint32_t(shell.startTime >> 32));
    const uint32_t loDiff = uint32_t(shell.stopTime) - uint32_t(shell.startTime);
    shell.prevStart = shell.startTime;
    shell.frameRate = float((double(int32_t(shell.countsPerSecond >> 32)) * 4294967296.0 +
                             double(int32_t(uint32_t(shell.countsPerSecond)))) /
                            (double(hiDiff) * 4294967296.0 + double(loDiff)));
  } while (debugCommand != 0);
}

// MCX.EXE 2.99.7.2601 @ 0x00620d90 ?ABLi_getDebugger@@YAPAVDebugger@@XZ (ABLi_getDebugger)
Debugger* ABLi_getDebugger() { return debugger; }


// MCX.EXE 2.99.7.2601 @ 0x00620ef0 ??_GScrollingTextWindow@@UAEPAXI@Z (ScrollingTextWindow::`vector deleting
ScrollingTextWindow::~ScrollingTextWindow() { aObject::destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x00620fe0 ?init@ScrollingTextWindow@@UAEXXZ (ScrollingTextWindow::init)
void ScrollingTextWindow::init() {
  cols = 0;
  rows = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00620ff0 ?init@ScrollingTextWindow@@UAEJJJJJPAD@Z (ScrollingTextWindow::init)
int32_t ScrollingTextWindow::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  int32_t result = aObject::init(atX, atY, w, h, name);
  if (result != 0) return result;
  cols = w / 10;
  rows = h / 10;
  VFX_pane_wipe(port()->frame(), backColor());
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00621080 ?handleEvent@ScrollingTextWindow@@UAEXPAVaEvent@@@Z
void ScrollingTextWindow::handleEvent(aEvent* event) { aObject::handleEvent(event); }

// MCX.EXE 2.99.7.2601 @ 0x00621090 ?resize@ScrollingTextWindow@@UAEXJJ@Z (ScrollingTextWindow::resize)
void ScrollingTextWindow::resize(int32_t w, int32_t h) {
  cols = w / 10;
  rows = h / 10;
  aObject::resize(w, h);
  int32_t color = backColor();
  VFX_pane_wipe(portValue->frame(), color);
}

// MCX.EXE 2.99.7.2601 @ 0x00621100 ?print@ScrollingTextWindow@@UAEXPAD@Z (ScrollingTextWindow::print)
void ScrollingTextWindow::print(char* s) {
  PANE* pane = port()->frame();
  VFX_pane_scroll(pane, 0, -10, 0, backColor());
  aFont::writeString(guiFonts.systemFont, pane, 2, rows * 10 - 10, reinterpret_cast<uint8_t*>(s), -1);
}

// MCX.EXE 2.99.7.2601 @ 0x00621160 ?draw@ScrollingTextWindow@@UAEXXZ (ScrollingTextWindow::draw)
void ScrollingTextWindow::draw() { aObject::draw(); }


ScrollingTextWindow* ABLDebuggerOut = nullptr;
ScrollingTextWindow* GameSystemWindow = nullptr;
aTextObject* ABLDebuggerIn = nullptr;

int32_t DebuggerWindow::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  int32_t error = aTitleWindow::init(atX, atY, w, h, name);
  if (error != 0) return error;
  setBackColor(10);
  auto* out = new ScrollingTextWindow;
  if (out == nullptr) {
    ABLDebuggerOut = nullptr;
    Fatal(0, "Not enough memory to make debugger windows");
  } else {
    out->init();
    ABLDebuggerOut = out;
  }
  if ((error = ABLDebuggerOut->init(0, 0, w, h - 0x28, "ABL Out")) != 0) return error;
  addChild(ABLDebuggerOut);
  auto* in = new aTextObject;
  if (in == nullptr) {
    ABLDebuggerIn = nullptr;
    Fatal(0, "Not enough memory to make debugger windows");
  } else {
    ABLDebuggerIn = in;
  }
  if ((error = ABLDebuggerIn->init(0, height() - 0x24, 0x104, 0x24, nullptr)) != 0) return error;
  ABLDebuggerIn->setText("\"?\" for help");
  addChild(ABLDebuggerIn);
  draw();
  return 0;
}

void DebuggerWindow::destroy() {
  if (ABLDebuggerIn != nullptr) {
    ABLDebuggerIn->destroy();
    delete ABLDebuggerIn;
    ABLDebuggerIn = nullptr;
  }
  if (ABLDebuggerOut != nullptr) {
    ABLDebuggerOut->destroy();
    delete ABLDebuggerOut;
    ABLDebuggerOut = nullptr;
  }
  aTitleWindow::destroy();
}

void DebuggerWindow::resize(int32_t w, int32_t h) {
  ABLDebuggerOut->resize(w, h - 0x28);
  ABLDebuggerIn->resize(w, 0x24);
  ABLDebuggerIn->moveTo(0, h - 0x24, 0);
  aTitleWindow::resize(w, h);
  draw();
}
