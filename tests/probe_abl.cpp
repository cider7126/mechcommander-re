// The probe's ABL part: ABLi_init, ABLi_preProcess and ABLi_close, and ABL's state (MC1-49, for
// tests/differential/test_abl.py); the modules run, with stand-ins for the game's built-ins (MC1-50, for
// test_abl_run.py). Apart from probe.cpp: ablgen.h's globals (stack, level, date) would clash there.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "netplayer.h"
#include "gui/events.h"
#include "network/multplyr.h"
#include "Lib/Heap.h"
#include "abl/abldbug.h"
#include "abl/ablgame.h"
#include "abl/ablgen.h"
#include "Object/mover.h"
#include "Object/warrior.h"
#include "crt/rand.h"
#include "main.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
// How a call stopped: 0 it returned, 1 Fatal (its line), 2 _exit (its code).
struct AblStop {
  int kind;
};
std::string stopText;
std::string printed;

// The game's Fatal and _exit end it; here they unwind to the probe call, which says which it was.
template <typename F>
int stopping(F&& f) {
  stopText.clear();
  try {
    f();
  } catch (const AblStop& s) {
    assertState.inAssert = false;
    return s.kind;
  }
  return 0;
}

// The 32-bit globals, each with the original's address. A pointer into a buffer is given as the original's
// address of the same place; a pointer to something that isn't ABL memory as 0 or 1.
struct Global {
  const char* name;
  uint32_t address;
  uint32_t (*value)();
};
#define W(name, address) {#name, address, [] { return uint32_t(name); }}
#define NZ(name, address) {#name, address, [] { return uint32_t(name != nullptr); }}
const Global globals[] = {
    W(Crunch, 0x0078bb94), W(IncludeDebugInfo, 0x0078bb90), W(codeBuffer, 0x007c3e2c),
    W(codeBufferPtr, 0x007c3e30), W(codeSegmentPtr, 0x007c3e34), W(codeSegmentLimit, 0x007c3e38),
    W(statementStartPtr, 0x007c3e3c), W(MaxCodeBufferSize, 0x007c3e68), NZ(AblSymTableHeap, 0x007d6a58),
    NZ(AblStackHeap, 0x007d6a5c), NZ(AblCodeHeap, 0x007d6a60), W(NumModules, 0x007c3de0),
    W(ModuleRegistry, 0x007c3de4), W(ModuleInstanceRegistry, 0x007c3de8), W(MaxModules, 0x007c3dec),
    W(NumModulesRegistered, 0x007c3df0), W(NumModuleInstances, 0x007c3df4), W(CurModule, 0x007c3df8),
    W(CurLibrary, 0x007c3dfc), W(LibraryInstanceRegistry, 0x007c3e00), W(MaxLibraries, 0x007c3e04),
    W(NumProfileLogLines, 0x007c3e0c), W(TotalProfileLogLines, 0x007c3e10), NZ(ProfileLog, 0x007c3e14),
    W(execLineNumber, 0x007c3e20), W(execStatementCount, 0x007c3e40), W(stack, 0x007c3e44), W(tos, 0x007c3e48),
    W(stackFrameBasePtr, 0x007c3e4c), W(StaticDataPtr, 0x007c3e50), W(StaticVariablesSizes, 0x007c3e54),
    W(eternalOffset, 0x007c3e58), W(MaxStaticVariables, 0x007c3e5c), W(NumStaticVariables, 0x007c3e60),
    W(CurModuleHandle, 0x007c3e64), W(CallModuleInit, 0x007c3e6c), W(InOrdersBlock, 0x007c3e70),
    W(AssertEnabled, 0x007c3e74), W(ProfileABL, 0x007c3e78), W(ABLenabled, 0x007c3ed0),
    W(numLibrariesLoaded, 0x007c3ed4), W(PrintEnabled, 0x0078bb88), W(StringFunctionsEnabled, 0x0078bb8c),
    W(MaxLoopIterations, 0x0078bb84), W(MaxWatchesPerModule, 0x0078b1a0), W(MaxBreakPointsPerModule, 0x0078b1a4),
    W(MaxBreaks, 0x0078ab4c), W(MaxWatches, 0x0078ab50), NZ(debugger, 0x007bbdd8), W(errorCount, 0x007c3e1c),
    W(curToken, 0x007d6954),
    {"bufferp", 0x0078c298, [] { return uint32_t(0x007c5938 + (bufferp - sourceBuffer)); }},
    {"tokenp", 0x0078c29c, [] { return uint32_t(0x007c5134 + (tokenp - tokenString)); }},
    W(lineNumber, 0x007d6a68), W(FileNumber, 0x007d6a6c), NZ(sourceFile, 0x007d6a70), W(printFlag, 0x0078c294),
    W(blockFlag, 0x007d6a74), W(blockType, 0x007d6a78), W(DumbGetCharOn, 0x007d6a84), W(NumOpenFiles, 0x007d6a88),
    W(NumSourceFiles, 0x007d6a8c), W(bufferOffset, 0x007d6a90), W(digitCount, 0x007d6a94),
    W(countError, 0x007d6a98), W(pageNumber, 0x007d6a9c), W(lineCount, 0x0078c2a0), W(eofFlag, 0x007d86e0),
    W(CurModuleIdPtr, 0x007d6a7c), W(CurRoutineIdPtr, 0x007d6a80), W(level, 0x007d6a64),
    W(IntegerTypePtr, 0x007d6ab0), W(CharTypePtr, 0x007d6aa0), W(RealTypePtr, 0x007d6b1c),
    W(BooleanTypePtr, 0x007d6b18), W(NumLibrariesUsed, 0x007d6b20), W(IsUnitOrder, 0x007d86c0),
    NZ(CurGroup, 0x007d86c4), NZ(CurObject, 0x007d86c8), W(CurObjectClass, 0x007d86cc), NZ(CurWarrior, 0x007d86d0),
    NZ(CurContact, 0x007d86d4), W(ExitWithReturn, 0x007d86e4), W(ExitFromTacOrder, 0x007d86e8),
    W(dummyCount, 0x007d86f4), W(TacOrderOrigin, 0x0078d324),
    W(codeToken, 0x007c3e28), W(NumExecutions, 0x007c3ed8), W(CallStackLevel, 0x007c3e08),
    W(returnValue, 0x007d6b44), W(CurMultiplayCode, 0x007d86d8), W(CurMultiplayParam, 0x007d86dc),
    W(NumMissionScriptMessages, 0x007d86ec),
};
#undef W
#undef NZ

// The byte areas, each with the original's address and size.
struct Area {
  const char* name;
  uint32_t address;
  const void* data;
  uint32_t size;
};
const Area areas[] = {
    {"curChar", 0x007c5934, &curChar, 1},
    {"curLiteral", 0x007c4528, &curLiteral, sizeof curLiteral},
    {"charTable", 0x007c4d34, charTable, sizeof charTable},
    {"sourceBuffer", 0x007c5938, sourceBuffer, 0x800},
    {"tokenString", 0x007c5134, tokenString, sizeof tokenString},
    {"wordString", 0x007d6154, wordString, sizeof wordString},
    {"SourceFiles", 0x007c6138, SourceFiles, sizeof SourceFiles},
    {"sourceName", 0x007d6958, sourceName, sizeof sourceName},
    {"date", 0x007d6138, date, sizeof date},
    {"SymTableDisplay", 0x007d6aa4, SymTableDisplay, sizeof SymTableDisplay},
    {"DummyType", 0x007d6b28, &DummyType, sizeof DummyType},
    {"LibrariesUsed", 0x007d6ab4, LibrariesUsed, 25 * 4},
    {"ProfileLogBuffer", 0x007bbddc, ProfileLogBuffer, sizeof ProfileLogBuffer},
    {"globalMissionValues", 0x00808bc4, globalMissionValues, sizeof globalMissionValues},
    {"MissionScriptMessageLog", 0x007d6b48, MissionScriptMessageLog, sizeof MissionScriptMessageLog},
};
}  // namespace

// Fatal (through AssertTest's dialog) and _exit unwind to the probe call; ABL's printf is kept.
PROBE void probe_abl_hooks() {
  assertHooks.stopMovies = [] {};
  assertHooks.symbolFromAddress = [](uint32_t) { return ""; };
  assertHooks.locationFromAddress = [](uint32_t) { return ""; };
  assertHooks.captureAddress = []() -> uint32_t { return 0; };
  assertHooks.initStackWalk = [] {};
  assertHooks.walkStack = []() -> uint32_t { return 0; };
  assertHooks.processorDetails = [](FixedLengthString&) {};
  assertHooks.machineDetails = [](FixedLengthString&) {};
  assertHooks.gameDetails = [](FixedLengthString&) {};
  assertHooks.hideCursor = [] {};
  assertHooks.showDialog = [](const char* report, uint32_t) {
    stopText = report;
    throw AblStop{1};
  };
  ablExitHook = [](int32_t code) {
    stopText = std::to_string(code);
    throw AblStop{2};
  };
  ablPrintHook = [](const char* text) { printed += text; };
}

// The last stop's text (Fatal's report, or _exit's code), then what ABL printed since the last call.
PROBE void probe_abl_stop_text(char* out, uint32_t size) { std::snprintf(out, size, "%s", stopText.c_str()); }
PROBE void probe_abl_printed(char* out, uint32_t size) {
  std::snprintf(out, size, "%s", printed.c_str());
  printed.clear();
}

// The debugger's print callback: each line it is given, kept for the test to compare (the original's stand-in too).
std::string debugText;
void debugCallback(char* text) {
  debugText += text;
  debugText += '\n';
}
PROBE void probe_abl_debug_text(char* out, uint32_t size) {
  std::snprintf(out, size, "%s", debugText.c_str());
  debugText.clear();
}

// ABLi_init as the game calls it (no print callback, no debug information, no debugger, no profile), its heaps
// from `address` on. sizes: the symbol table, stack and code heaps, the stack, the code buffer, the modules and the
// static variables. debugMode: the debugger made, as ABLi_init's argument.
PROBE int probe_abl_init(uint32_t address, const uint32_t* sizes, int debugMode) {
  HeapManager::nextHeapAddress = address;
  return stopping([&] {
    ABLi_init(sizes[0], sizes[1], sizes[2], sizes[3], sizes[4], sizes[5], sizes[6], debugMode ? debugCallback : nullptr,
              0, debugMode, 0);
  });
}

// ABLi_preProcess(name, ...) with name in a buffer it may change (it lowercases it): out gets its result and
// numErrors, numLinesProcessed, numFilesProcessed. nulls: bit 0, 1, 2 pass no numErrors, numLinesProcessed or
// numFilesProcessed.
PROBE int probe_abl_preprocess(char* name, int32_t* out, int nulls) {
  out[0] = out[1] = out[2] = out[3] = -0x55555556;
  return stopping([&] {
    out[0] = ABLi_preProcess(name, nulls & 1 ? nullptr : &out[1], nulls & 2 ? nullptr : &out[2],
                             nulls & 4 ? nullptr : &out[3], 0);
  });
}

// ABLi_loadLibrary(name, ...) likewise: out gets its result, numErrors and numLinesProcessed (numFilesProcessed
// is passed as 0, as the game does).
PROBE int probe_abl_load_library(char* name, int32_t* out) {
  out[0] = out[1] = out[2] = -0x55555556;
  return stopping([&] { out[0] = ABLi_loadLibrary(name, &out[1], &out[2], nullptr, 0); });
}

// What the game does with a module it compiled (Mission::init for the mission's script, MechWarrior::setBrain
// for a brain): an ABLModule made with its constructor written out (returnVal left as it was), init(handle) and its
// name; the mission's with step set. out gets init's result and the module's address.
PROBE int probe_abl_start_module(int32_t handle, const char* name, int scenario, uint32_t* out) {
  out[0] = out[1] = 0;
  return stopping([&] {
    AblAddr module = ABLModule::operator_new(sizeof(ABLModule));
    out[1] = module;
    if (module == 0) return;
    ABLModule* m = ABLModule::at(module);
    m->id = -1;
    m->name[0] = 0;
    m->handle = -1;
    m->staticData = 0;
    m->initCalled = 0;
    m->watchManager = m->breakPointManager = 0;
    m->trace = m->step = m->traceEntry = m->traceExit = 0;
    out[0] = uint32_t(m->init(handle));
    if (out[0] == 0) m->setName(name);
    if (scenario) m->step = 1;
  });
}

// An instance's 0x48 bytes (ABLModule, in systemHeap).
PROBE const void* probe_abl_module(uint32_t address) { return ABLModule::at(address); }

PROBE int probe_abl_close() {
  return stopping([] { ABLi_close(); });
}

// After a stop the game is over; the test carries on with the next script, its files left as they were but none
// counted open, on both sides.
PROBE void probe_abl_set_open_files(int32_t n) { NumOpenFiles = n; }

// The heaps: 0 the symbol table's, 1 the stack's, 2 the code's.
PROBE UserHeap* probe_abl_heap(int32_t which) {
  return which == 0 ? AblSymTableHeap : which == 1 ? AblStackHeap : AblCodeHeap;
}

PROBE int32_t probe_abl_global_count() { return int32_t(sizeof globals / sizeof globals[0]); }
PROBE uint32_t probe_abl_global(int32_t i, const char** name, uint32_t* address) {
  *name = globals[i].name;
  *address = globals[i].address;
  return globals[i].value();
}

PROBE int32_t probe_abl_area_count() { return int32_t(sizeof areas / sizeof areas[0]); }
PROBE const void* probe_abl_area(int32_t i, const char** name, uint32_t* address, uint32_t* size) {
  *name = areas[i].name;
  *address = areas[i].address;
  *size = areas[i].size;
  return areas[i].data;
}

// openFiles[i]: its name (256 bytes) into name; its file number, last line number and whether it has a file.
PROBE void probe_abl_open_file(int32_t i, char* name, int32_t* out) {
  std::memcpy(name, openFiles[i].fileName, 256);
  out[0] = openFiles[i].fileNumber;
  out[1] = openFiles[i].lastLineNumber;
  out[2] = openFiles[i].filePtr != nullptr;
}

// ===== Running modules (MC1-50).
namespace {
// The game's built-ins not ported yet stood in for (the same on the original's side, test_abl_run.py): each
// argument read as an expression (a lone variable reads the same tokens as a reference argument), recorded with its
// type, then a function's value: a small number from the call's count and key (0 to 3; a boolean's 0 or 1, a
// real's half of it). kinds: 0 a procedure, 1 an integer function, 2 a real one, 3 a boolean one, 4 a function
// whose type is none (nothing pushed).
int32_t standInKinds[0xc9];
int32_t standInCalls = 0;
std::vector<int32_t> records;
// runBrain's pilot, its vehicle and its group (MC1-152): the brain's selection globals by what they name (0 none, 1
// the pilot, 2 the vehicle, 3 the group, -1 anything else), recorded at each built-in while a brain runs.
MechWarrior* runPilot = nullptr;
Mover* runVehicle = nullptr;
alignas(8) char runGroup[8];
bool runningBrain = false;
int32_t named(const void* p) {
  if (p == nullptr) return 0;
  if (p == runPilot) return 1;
  if (p == runVehicle) return 2;
  if (p == runGroup) return 3;
  return -1;
}
void selection(int32_t* out) {
  out[0] = IsUnitOrder, out[1] = named(CurGroup), out[2] = named(CurWarrior), out[3] = named(CurObject);
  out[4] = CurObjectClass, out[5] = named(CurContact);
}

AblAddr standIn(AblAddr routineIdPtr) {
  int32_t key = sym(routineIdPtr)->defn.routine.key;
  if (runningBrain) {
    int32_t now[6];
    selection(now);
    records.push_back(-4);
    records.insert(records.end(), now, now + 6);
  }
  records.push_back(key);
  size_t countAt = records.size();
  records.push_back(0);
  getCodeToken();
  if (codeToken == TKN_LPAREN) {
    do {
      getCodeToken();
      AblAddr t = execExpression();
      records.push_back(int32_t(t));
      records.push_back(ablGet32(tos));
      records[countAt]++;
      pop();
    } while (codeToken == TKN_COMMA);
    getCodeToken();
  }
  int32_t v = (standInCalls * 7 + key * 3) % 4;
  standInCalls++;
  AblAddr type = 0;
  int32_t value = 0;
  switch (standInKinds[key]) {
  case 1: type = IntegerTypePtr; value = v; break;
  case 2: {
    type = RealTypePtr;
    float f = float(v) * 0.5f;
    std::memcpy(&value, &f, 4);
    break;
  }
  case 3: type = BooleanTypePtr; value = v & 1; break;
  default: break;
  }
  records.push_back(int32_t(type));
  records.push_back(value);
  if (type != 0) pushInteger(value);
  return type;
}

// The game's state the built-ins read, as the test sets it.
struct RunState {
  float time = 0;
  int32_t limit = -1;
  uint32_t warriors = 0;
  int32_t statuses[256] = {};  // (a mission has up to 255 pilots here)
  uint32_t tick = 0;
  int server = 0;
} runState;
}  // namespace

PROBE void probe_abl_run_setup(const int32_t* kinds) {
  for (int32_t k = 0; k < 0xc9; k++) {
    standInKinds[k] = kinds[k];
    ablGameRoutines[k] = kinds[k] >= 0 ? standIn : nullptr;
  }
  ablGameState.actualTime = [] { return runState.time; };
  ablGameState.timeLimit = [] { return runState.limit; };
  ablGameState.numWarriors = [] { return runState.warriors; };
  ablGameState.warrior = [](uint32_t id) { return int32_t(id < 256 && id <= runState.warriors ? 1 : 0); };
  ablGameState.warriorStatus = [](uint32_t id) { return runState.statuses[id]; };
  // A timer for each id whose low two bits aren't 0: started at id * 1000 ms, 5 s long.
  ablGameState.getTimer = [](int16_t id, uint32_t* start, uint32_t* duration) {
    if ((id & 3) == 0) return 0;
    *start = uint32_t(uint16_t(id)) * 1000;
    *duration = 5000;
    return 1;
  };
  ablGameState.tickCount = [] { return runState.tick; };
  // A network game's message, recorded among the stand-ins' calls as -2, code, param.
  ablGameState.addMissionScriptMessageChunk = [](int32_t code, int32_t param) {
    records.push_back(-2);
    records.push_back(code);
    records.push_back(param);
  };
  // print's text in the chat window (the original's processChatString(0, text, -1)): -3, 0, -1, its length and
  // bytes.
  ablGameState.chatPrint = [](char* text) {
    size_t n = std::strlen(text);
    records.insert(records.end(), {-3, 0, -1, int32_t(n)});
    for (size_t i = 0; i < n; i++) records.push_back(uint8_t(text[i]));
  };
  // A stand-in: the point moved by the distance in x and the angle in y; z the flags' low byte.
  ablGameState.relativePositionToPoint = [](float r[3], const float p[3], float angle, float distance,
                                            uint32_t flags) {
    r[0] = float(double(p[0]) + double(distance));
    r[1] = float(double(p[1]) + double(angle));
    r[2] = float(flags & 0xff);
  };
}

// A session's start: the stand-ins' count and the C runtime's rand seed.
PROBE void probe_abl_run_session(uint32_t seed) {
  standInCalls = 0;
  records.clear();
  crt::randSeed() = seed;
}

PROBE void probe_abl_run_state(float time, int32_t limit, uint32_t warriors, const int32_t* statuses,
                               uint32_t tick) {
  runState.time = time;
  runState.limit = limit;
  runState.warriors = warriors;
  for (uint32_t i = 0; i < 256; i++) runState.statuses[i] = i <= warriors ? statuses[i] : 0;
  runState.tick = tick;
}

// The stand-ins' records since the last call (key, argument count, each argument's type and value, the result's
// type and value): their count into out (up to max).
PROBE int32_t probe_abl_records(int32_t* out, int32_t max) {
  int32_t n = int32_t(records.size());
  for (int32_t i = 0; i < n && i < max; i++) out[i] = records[size_t(i)];
  records.clear();
  return n;
}

// ABLModule::execute(params): out[0] its result.
PROBE int probe_abl_execute(uint32_t module, uint32_t params, int32_t* out) {
  out[0] = -0x55555556;
  return stopping([&] { out[0] = ABLModule::at(module)->execute(params); });
}

// MechWarrior::runBrain (MC1-152) on the test's pilot, its brain module and its vehicle of class cls: out[0] its
// answer, out[1..6] the selection after (selection's order).
PROBE int probe_abl_run_brain(uint32_t module, int32_t cls, int32_t* out) {
  if (runPilot == nullptr) runPilot = ::new MechWarrior, runVehicle = ::new Mover;  // (never deleted)
  runPilot->brain = module;
  runPilot->vehicle = runVehicle;
  runVehicle->objectClass = cls;
  runVehicle->group = reinterpret_cast<MoverGroup*>(runGroup);
  out[0] = -0x55555556;
  runningBrain = true;
  const int kind = stopping([&] { out[0] = runPilot->runBrain(); });
  runningBrain = false;
  selection(out + 1);
  return kind;
}

// ABLModule::execute(params, function, functionParams): out[0] its result.
PROBE int probe_abl_execute_child(uint32_t module, uint32_t params, uint32_t function, uint32_t functionParams,
                                  int32_t* out) {
  out[0] = -0x55555556;
  return stopping([&] { out[0] = ABLModule::at(module)->execute(params, function, functionParams); });
}

// Whether this is a network game's server (MPlayer and its +0x2e8).
PROBE void probe_abl_run_server(int server) {
  runState.server = server;
  testMultiPlayer().isServer = server;
  events.MPlayer = server != 0 ? static_cast<void*>(&testMultiPlayer()) : nullptr;
}

// ABLi_createParamList(n), then each parameter set (kinds[i] 1 ABLi_setIntegerParam, 2 ABLi_setRealParam, else
// left): out[0] the list.
PROBE int probe_abl_param_list(int32_t n, const int32_t* kinds, const int32_t* ints, const float* reals,
                               uint32_t* out) {
  out[0] = 0xaaaaaaaa;
  return stopping([&] {
    out[0] = ABLi_createParamList(n);
    for (int32_t i = 0; i < n; i++) {
      if (kinds[i] == 1) ABLi_setIntegerParam(out[0], i, ints[i]);
      if (kinds[i] == 2) ABLi_setRealParam(out[0], i, reals[i]);
    }
  });
}

// The bookkeeping calls (op 1 ABLi_getModule(a), 2 ABLi_setIntegerParam(none, a, b), 3 ABLi_setRealParam(none, a, b's
// bits), 4 ABLi_createParamList(a), 5 ABLModule::getSourceFile(file number b) of the module at a): out[0] the address
// answered.
PROBE int probe_abl_book(int op, int32_t a, int32_t b, uint32_t* out) {
  out[0] = 0xaaaaaaaa;
  return stopping([&] {
    float real;
    std::memcpy(&real, &b, 4);
    if (op == 1) out[0] = ABLi_getModule(a);
    if (op == 2) ABLi_setIntegerParam(0, a, b);
    if (op == 3) ABLi_setRealParam(0, a, real);
    if (op == 4) out[0] = ABLi_createParamList(a);
    if (op == 5) out[0] = ABLModule::at(a)->getSourceFile(b);
  });
}

// A module's trace, step, traceEntry and traceExit (+0x38 to +0x44), set as the debugger's commands set them.
PROBE void probe_abl_trace(uint32_t module, int32_t trace, int32_t entry, int32_t exit) {
  ABLModule* m = ABLModule::at(module);
  m->trace = trace;
  m->traceEntry = entry;
  m->traceExit = exit;
}

// ABLModule::findSymbol(name, function, searchLibraries): out[0] the node.
PROBE int probe_abl_find_symbol(uint32_t module, char* name, uint32_t function, int searchLibraries, uint32_t* out) {
  out[0] = 0xaaaaaaaa;
  return stopping([&] { out[0] = ABLModule::at(module)->findSymbol(name, function, searchLibraries); });
}

// ABLModule's static setters: which 0 setStaticInteger, 1 setStaticReal (values[0] its bits), 2
// setStaticIntegerArray, 3 setStaticRealArray. out[0] the result.
PROBE int probe_abl_set_static(uint32_t module, int which, char* name, int32_t size, const uint32_t* values,
                               int32_t* out) {
  out[0] = -0x55555556;
  return stopping([&] {
    ABLModule* m = ABLModule::at(module);
    float f;
    std::memcpy(&f, values, 4);
    switch (which) {
    case 0: out[0] = m->setStaticInteger(name, int32_t(values[0])); break;
    case 1: out[0] = m->setStaticReal(name, f); break;
    case 2: out[0] = m->setStaticIntegerArray(name, size, reinterpret_cast<const int32_t*>(values)); break;
    default: out[0] = m->setStaticRealArray(name, size, reinterpret_cast<const float*>(values)); break;
    }
  });
}

// MechWarrior::loadBrainParameters (MC1-104) on a pilot whose plain data from +0x068 to +0x46c (its brain at
// +0x388, the cells from +0x2c0) is run's 0x404 bytes, the FIT file f open: run then holds them after, out[0] the
// result.
static MechWarrior* brainPilot() {
  static MechWarrior* pilot = ::new MechWarrior;  // (never deleted)
  return pilot;
}
PROBE int probe_abl_load_brain(FitIniFile* f, int32_t index, uint8_t* run, int32_t* out) {
  MechWarrior* pilot = brainPilot();
  std::memcpy(&pilot->alignment, run, 0x404);
  out[0] = -0x55555556;
  const int kind = stopping([&] { out[0] = pilot->loadBrainParameters(f, index); });
  std::memcpy(run, &pilot->alignment, 0x404);
  return kind;
}

// MechWarrior::checkAlarms (MC1-104) on the same pilot, its brain the module brain, each alarm's function fns[k]
// and count counts[k] (the causes 0), its unit a zeroed stand-in (class 0, no group, status 0), CurAlarm first
// curAlarm; net 0 no network game, 1 its server, 2 a client. out: the answer, CurAlarm after, the 17 counts after.
PROBE int probe_abl_check_alarms(uint32_t brain, const uint32_t* fns, const uint8_t* counts, int32_t curAlarm,
                                 int32_t net, int32_t* out) {
  MechWarrior* pilot = brainPilot();
  alignas(16) static uint8_t unit[sizeof(Mover)] = {};  // (never constructed: only its plain fields are read)
  std::memset(unit, 0, sizeof unit);
  pilot->vehicle = reinterpret_cast<Mover*>(unit);
  pilot->brain = brain;
  for (int32_t k = 0; k < NUM_ALARMS; k++) {
    pilot->alarmFns[k] = int32_t(fns[k]);
    pilot->alarms[k] = AlarmRecord{};
    pilot->alarms[k].triggerCount = counts[k];
  }
  pilot->curTacOrder.code = 0;
  CurAlarm = curAlarm;
  static int32_t network;
  network = net;
  static MultiPlayer player;
  void* const savedPlayer = events.MPlayer;
  player.isServer = network == 1;
  events.MPlayer = network != 0 ? &player : nullptr;
  out[0] = -0x55555556;
  const int kind = stopping([&] { out[0] = pilot->checkAlarms(); });
  events.MPlayer = savedPlayer;
  pilot->vehicle = nullptr;
  out[1] = CurAlarm;
  for (int32_t k = 0; k < NUM_ALARMS; k++) out[2 + k] = pilot->alarms[k].triggerCount;
  return kind;
}

// ABLModule::findFunction(name, searchLibraries): out[0] the node.
PROBE int probe_abl_find_function(uint32_t module, char* name, int searchLibraries, uint32_t* out) {
  out[0] = 0xaaaaaaaa;
  return stopping([&] { out[0] = ABLModule::at(module)->findFunction(name, searchLibraries); });
}

// ABLModule::destroy on a module instance (the game's pilot->destroy, scenario.cpp).
PROBE int probe_abl_destroy(uint32_t module) {
  return stopping([&] { ABLModule::at(module)->destroy(); });
}

// ===== The debugger's lists (MC1-55, test_abl_debugger.py).

// A heap's malloc (0 the symbol table's, 1 the stack's), and ABL memory written and read.
PROBE uint32_t probe_abl_malloc(int32_t heap, uint32_t size) {
  return ablMalloc(heap == 0 ? AblSymTableHeap : AblStackHeap, size);
}
PROBE void probe_abl_write(uint32_t address, const uint8_t* data, uint32_t size) {
  std::memcpy(ablAt(address), data, size);
}
PROBE void probe_abl_read(uint32_t address, uint8_t* out, uint32_t size) { std::memcpy(out, ablAt(address), size); }

// One of WatchManager's and BreakPointManager's functions (test_abl_debugger.py's op numbers) on the one at
// `manager`, with up to three arguments; its result (0 for those that return nothing).
PROBE int32_t probe_abl_debug_list(int32_t op, uint32_t manager, int32_t a, int32_t b, int32_t c) {
  WatchManager* w = WatchManager::at(manager);
  BreakPointManager* p = BreakPointManager::at(manager);
  switch (op) {
  case 0: return int32_t(WatchManager::operator_new(uint32_t(a)));
  case 1: WatchManager::operator_delete(manager); return 0;
  case 2: return w->init(a);
  case 3: w->destroy(); return 0;
  case 4: return int32_t(w->add(uint32_t(a)));
  case 5: return w->remove(uint32_t(a));
  case 6: return w->removeAll();
  case 7: return w->setStore(uint32_t(a), b, c);
  case 8: return w->setFetch(uint32_t(a), b, c);
  case 9: return w->getStore(uint32_t(a));
  case 10: return w->getFetch(uint32_t(a));
  case 11: w->print(); return 0;
  case 20: return int32_t(BreakPointManager::operator_new(uint32_t(a)));
  case 21: BreakPointManager::operator_delete(manager); return 0;
  case 22: return p->init(a);
  case 23: p->destroy(); return 0;
  case 24: return p->add(a);
  case 25: return p->remove(a);
  case 26: return p->removeAll();
  case 27: return p->isBreakPoint(a);
  case 28: p->print(); return 0;
  default: return -0x55555556;
  }
}
