// abl\Ablxstd: the built-in functions and procedures, and the dispatcher that runs them (the original's
// L:\mcx\abl\Ablxstd.cpp). MC1-50 ports those that need none of the game's objects; the rest are in ablxgame.cpp
// (MC1-54, MC1-66, MC1-67) and run here through ablGameRoutines. docs/abl.md, "Built-ins at run time".
#include <cmath>
#include <cstdio>
#include <cstring>

#include "Lib/aError.h"
#include "Lib/cvmath.h"
#include "abl/abldbug.h"
#include "abl/ablgen.h"
#include "crt/fixed.h"
#include "crt/ftol.h"
#include "network/multplyr.h"

int32_t globalMissionValues[50] = {};             // 0x00808bc4
int32_t CurMultiplayCode = 0;                     // 0x007d86d8
int32_t CurMultiplayParam = 0;                    // 0x007d86dc
int32_t NumMissionScriptMessages = 0;             // 0x007d86ec
int16_t MissionScriptMessageLog[1000][3] = {};    // 0x007d6b48
char ChunkDebugMsg[0x1408] = {};                  // 0x007dd100
const char* ExceptionGameMsg = nullptr;           // 0x0080bb04 the text the game's exception handler shows
AblGameState ablGameState = {};

namespace {
float bitsToFloat(int32_t w) {
  float f;
  memcpy(&f, &w, 4);
  return f;
}
AblAddr oneArgument() {
  getCodeToken();
  getCodeToken();
  return execExpression();
}
float actualTime() { return ablGameState.actualTime ? ablGameState.actualTime() : 0.0f; }
bool isServer() { return isNetworkServer(); }  // MPlayer and its +0x2e8
// The source file's name for the debugger's reports. FIX (A): with no file number (-1: a module compiled before
const char* debugSourceFile() {
  return FileNumber < 0 ? "" : str(ABLModule::at(CurModule)->getSourceFile(FileNumber));
}
void debuggerStop(const char* format, int32_t code, const char* message) {
  char text[0x200];  // FIX (A): snprintf, as the original's sprintf runs past its 512 bytes for a long message
  snprintf(text, sizeof(text), format, code, message);
  debugger->print(text);
  ABLModule* m = ABLModule::at(CurModule);
  snprintf(text, sizeof(text), "   MODULE (%d) %s", m->id, m->name);
  debugger->print(text);
  snprintf(text, sizeof(text), "   FILE %s", debugSourceFile());
  debugger->print(text);
  snprintf(text, sizeof(text), "   LINE %d", execLineNumber);
  debugger->print(text);
  debugger->debugMode();
}
AblAddr routineFrame() {
  AblAddr frame = stackFrameBasePtr;
  for (int32_t delta = level - sym(CurRoutineIdPtr)->level - 1; delta > 0; delta--)
    frame = static_cast<AblAddr>(ablGet32(frame + 4));
  return frame;
}
}

const char* const ablGameRoutineNames[0xc9] = {
    nullptr, nullptr, "execStdReturn", "execStdPrint",
    "execStdConcat", "execStdAbs", "execStdRound", "execStdSqrt",
    "execStdTrunc", "execStdRandom", "execStdSetMaxLoops", "execStdFatal",
    "execStdAssert", "execStdGetModHandle", nullptr, nullptr,
    nullptr, nullptr, nullptr, "execHbGetId",
    "execHbGetTime", "execHbGetTimeLeft", "execHbGetWarriorStatus", "execHbSelectUnit",
    "execHbSelectWarrior", "execHbSelectObject", "execHbGetContacts", "execHbGetEnemyCount",
    "execHbSelectContact", "execHbGetContactId", "execHbIsContact", "execHbGetContactStatus",
    "execHbGetContactRelativePosition", nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, nullptr,
    "execHbGetTarget", "execHbSetTarget", "execHbGetWeapons", "execHbGetWeapons",
    "execHbGetWeapons", "execHbGetWeaponShots", "execHbGetWeaponRanges", "execHbGetObjectPosition",
    "execHbGetMemoryInteger", "execHbGetMemoryReal", "execHbGetAlarmTriggers", "execHbGetChallenger",
    "execHbGetFireRanges", "execHbGetAttackers", "execHbGetAttackerInfo", "execHbSetChallenger",
    "execHbGetTimeWithoutOrders", "execHbSetRadio", nullptr, nullptr,
    nullptr, nullptr, "execHbSetMoveGoal", "execHbSetMemoryInteger",
    "execHbSetMemoryReal", nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, nullptr,
    "execHbHasMoveGoal", "execHbHasMovePath", "execHbSortWeapons", nullptr,
    nullptr, "execHbGetVisualRange", "execHbGetUnitMates", "execHbGetTacOrder",
    "execHbGetLastTacOrder", "execHbSetOrderMode", nullptr, "execHbWait",
    "execHbMoveToPoint", "execHbMoveToObject", "execHbMoveToContact", nullptr,
    nullptr, "execHbOrderPowerUp", "execHbOrderPowerDown", "execHbOrderAttackObject",
    "execHbOrderAttackContact", nullptr, nullptr, nullptr,
    nullptr, "execHbObjWithdraw", nullptr, nullptr,
    nullptr, "execHbDamageObject", "execHbSetAttackRadius", "execHbOrderTest",
    "execHbPlaySmacker", nullptr, "execHbObjectChangeSides", "execHbDistanceToObject",
    "execHbDistanceToPosition", "execHbObjectSuicide", "execHbObjectCreate", "execHbObjectExists",
    "execHbObjectStatus", "execHbObjectVisible", "execHbObjectClass", "execHbObjectSide",
    "execHbObjectCommander", "execHbSetTimer", "execHbChkTimer", "execHbEndTimer",
    "execHbSetObjectiveTimer", "execHbCheckObjectiveTimer", "execHbSetObjectiveStatus", "execHbCheckObjectiveStatus",
    "execHbSetObjectiveType", "execHbCheckObjectiveType", "execHbPlayDigitalMusic", "execHbStopMusic",
    "execHbPlaySoundEffect", "execHbPlayVideo", "execHbPlaySpeech", "execHbPlayBetty",
    "execHbSetObjActive", "execHbObjInWithdraw", "execHbObjTypeId", "execHbTerrainObjectId",
    "execHbVehicleId", "execHbGetWeaponAmmo", "execHbObjectStatusCount", "execHbInArea",
    "execHbRelPosPoint", "execHbRelPosObject", "execHbGetSensors", "execHbGetBRValue",
    nullptr, "execHbGetArmor", nullptr, "execHbGetPilotId",
    "execHbGetPilotWounds", "execHbSetPilotWounds", "execHbGetObjActive", nullptr,
    "execHbGetObjDmgPts", "execHbGetObjDamage", "execHbSetObjDamage", "execHbGetGlobalValue",
    "execHbSetGlobalValue", "execHbSetObjectivePos", nullptr, nullptr,
    "execHbSetPotentialContact", "execHbSetSensorRange", "execHbSetTonnage", "execHbPlayWave",
    "execHbSetExplDmg", "execHbSetExplRad", "execHbGetSalvage", "execHbSetSalvage",
    "execHbSetSalvageStatus", "execHbSetAnimation", "execHbSetRevealed", "execHbRefit",
    "execHbCaptureObject", "execHbSetCaptured", "execHbSetCaptureable", "execHbIsCaptured",
    "execHbIsCapturable", "execHbWasEverCapturable", "execHbSetBuildingName", "execHbCallStrike",
    "execHbLoadElementals", "execHbDeployElementals", "execHbAddPrisoner", "execHbSetTrainSpeed",
    "execHbLockGateOpen", "execHbLockGateClosed", "execHbReleaseGateLock", "execHbIsGateOpen",
    "execHbCallStrikeEx", "execHbGetUnitStatus", "execHbRepair", "execHbGetFixed",
    "execHbGetRepairState", "execHbIsTeamTargeting", "execHbSendMessage", "execHbGetMessage",
    "execHbGetHomeTeam", "execHbSetStrikes", "execHbGetStrikes", "execHbIsServer",
    "execHbAddStrikes"
};

// MCX.EXE 2.99.7.2601 @ 0x0062ef30 ?execOrderReturn@@YAXPAU_SymTableNode@@J@Z (execOrderReturn)
// An order's result (the order built-ins', in ablxgame.cpp) as the routine's return value; anything but 1
void execOrderReturn(AblAddr /*routineIdPtr*/, int32_t returnVal) {
  AblAddr frame = routineFrame();
  ablPut32(frame, returnVal);
  returnValue = returnVal;
  if (debugger != nullptr) {
    AblAddr type = sym(CurRoutineIdPtr)->typePtr;
    debugger->traceDataStore(CurRoutineIdPtr, type, frame, type);
  }
  ExitWithReturn = 1;
  ExitFromTacOrder = 1;
  if (returnVal != 1) {
    codeSegmentPtr = kExitOrderCodeSegment;
    getCodeToken();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0062efa0 ?execStdReturn@@YAXPAU_SymTableNode@@@Z (execStdReturn)
void execStdReturn(AblAddr /*routineIdPtr*/) {
  returnValue = 0;
  AblAddr returnType = sym(CurRoutineIdPtr)->typePtr;
  if (returnType != 0) {
    AblAddr frame = routineFrame();
    getCodeToken();
    getCodeToken();
    AblAddr t = execExpression();
    if (returnType == RealTypePtr && baseType(t) == IntegerTypePtr) {
      ablPutReal(frame, static_cast<float>(ablGet32(tos)));
    } else if (typ(returnType)->form == FRM_ARRAY) {
      uint32_t size = static_cast<uint32_t>(typ(returnType)->size);
      AblAddr src = static_cast<AblAddr>(ablGet32(tos));
      for (uint32_t i = 0; i < size; i++) ablByte(frame + i) = ablByte(src + i);
    } else {
      ablPut32(frame, ablGet32(tos));
    }
    pop();
    returnValue = ablGet32(frame);
    if (debugger != nullptr) debugger->traceDataStore(CurRoutineIdPtr, returnType, frame, returnType);
  }
  getCodeToken();
  codeSegmentPtr = kExitRoutineCodeSegment;
  ExitWithReturn = 1;
  getCodeToken();
}

// MCX.EXE 2.99.7.2601 @ 0x0062f0c0 ?execStdPrint@@YAXPAU_SymTableNode@@@Z (execStdPrint)
void execStdPrint(AblAddr /*routineIdPtr*/) {
  getCodeToken();
  getCodeToken();
  AblAddr base = baseType(execExpression());
  // FIX (A): the original's buffer is 20 bytes (a real past 1e15 or so runs over its frame), and left unset for a
  char buffer[64] = "";
  const char* text = buffer;
  if (base == IntegerTypePtr)
    snprintf(buffer, sizeof(buffer), "%d", ablGet32(tos));
  else if (base == CharTypePtr)
    snprintf(buffer, sizeof(buffer), "%c", ablByte(tos));
  else if (base == RealTypePtr)
    snprintf(buffer, sizeof(buffer), "%s", crtFixed(static_cast<double>(ablGetReal(tos)), 4).c_str());
  else if (typ(base)->form == FRM_ARRAY && typ(base)->info.array.elementTypePtr == CharTypePtr)
    text = str(static_cast<AblAddr>(ablGet32(tos)));
  pop();
  if (debugger == nullptr) {
    if (ablGameState.chatPrint) ablGameState.chatPrint(const_cast<char*>(text));
    getCodeToken();
    return;
  }
  char line[0x200];  // FIX (A): snprintf, as fatal's
  snprintf(line, sizeof(line), "PRINT:  \"%s\"", text);
  debugger->print(line);
  snprintf(line, sizeof(line), "   MODULE %s", ABLModule::at(CurModule)->name);
  debugger->print(line);
  snprintf(line, sizeof(line), "   FILE %s", debugSourceFile());
  debugger->print(line);
  snprintf(line, sizeof(line), "   LINE %d", execLineNumber);
  debugger->print(line);
  getCodeToken();
}

// MCX.EXE 2.99.7.2601 @ 0x0062f270 ?execStdConcat@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdConcat)
AblAddr execStdConcat(AblAddr /*routineIdPtr*/) {
  getCodeToken();
  getCodeToken();
  execExpression();
  AblAddr dest = static_cast<AblAddr>(ablGet32(tos));
  pop();
  getCodeToken();
  AblAddr t = baseType(execExpression());
  // FIX (A): the original's buffer is 20 bytes; a real's text past 23 characters (1e20 and up) overruns its stack
  char text[64];
  bool append = true;
  AblAddr src = 0;
  if (t == IntegerTypePtr) {
    snprintf(text, sizeof(text), "%d", ablGet32(tos));
  } else if (t == CharTypePtr) {
    snprintf(text, sizeof(text), "%c", ablByte(tos));
  } else if (t == RealTypePtr) {
    snprintf(text, sizeof(text), "%s", crtFixed(static_cast<double>(ablGetReal(tos)), 4).c_str());
  } else if (typ(t)->form == FRM_ARRAY && typ(t)->info.array.elementTypePtr == CharTypePtr) {
    src = static_cast<AblAddr>(ablGet32(tos));
  } else {
    append = false;
  }
  if (append) {
    // FIX (A): the writes and reads stop at the end of ABL's memory, where the original's would run on into
    AblAddr end = dest;
    while (ablIsMemory(end, 1) && ablByte(end) != 0) end++;
    for (uint32_t i = 0;; i++) {
      uint8_t c;
      if (src != 0) {
        if (!ablIsMemory(src + i, 1)) break;
        c = ablByte(src + i);
      } else {
        c = static_cast<uint8_t>(text[i]);
      }
      if (!ablIsMemory(end + i, 1)) break;
      ablByte(end + i) = c;
      if (c == 0) break;
    }
  }
  ablPut32(tos, 0);
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f380 ?execStdAbs@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdAbs)
AblAddr execStdAbs(AblAddr /*routineIdPtr*/) {
  if (baseType(oneArgument()) == IntegerTypePtr) {
    int32_t v = ablGet32(tos);
    if (v < 0) ablPut32(tos, static_cast<int32_t>(0u - static_cast<uint32_t>(v)));
    getCodeToken();
    return IntegerTypePtr;
  }
  float v = ablGetReal(tos);
  if (v < 0.0f || std::isnan(v))
    ablPut32(tos, static_cast<int32_t>(static_cast<uint32_t>(ablGet32(tos)) ^ 0x80000000u));
  getCodeToken();
  return RealTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f3e0 ?execStdRound@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdRound)
AblAddr execStdRound(AblAddr /*routineIdPtr*/) {
  oneArgument();
  double v = ablGetReal(tos);
  ablPut32(tos, v > 0.0 ? crt_ftol(v + 0.5) : crt_ftol(v - 0.5));
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f440 ?execStdSqrt@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdSqrt)
AblAddr execStdSqrt(AblAddr /*routineIdPtr*/) {
  if (baseType(oneArgument()) == IntegerTypePtr) ablPutReal(tos, static_cast<float>(ablGet32(tos)));
  float v = ablGetReal(tos);
  if (v < 0.0f || std::isnan(v)) {
    runtimeError(6);
    getCodeToken();
    return RealTypePtr;
  }
  ablPutReal(tos, std::sqrt(v));
  getCodeToken();
  return RealTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f4b0 ?execStdTrunc@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdTrunc)
AblAddr execStdTrunc(AblAddr /*routineIdPtr*/) {
  if (baseType(oneArgument()) == RealTypePtr) ablPut32(tos, crt_ftol(ablGetReal(tos)));
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f4f0 ?execStdRandom@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdRandom)
AblAddr execStdRandom(AblAddr /*routineIdPtr*/) {
  oneArgument();
  ablPut32(tos, RandomNumber(ablGet32(tos)));
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f530 ?execStdGetModHandle@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdGetModHandle)
AblAddr execStdGetModHandle(AblAddr /*routineIdPtr*/) {
  pushInteger(CurModuleHandle);
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f550 ?execStdGetModName@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdGetModName)
AblAddr execStdGetModName(AblAddr /*routineIdPtr*/) { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x0062f560 ?execStdSetModName@@YAXPAU_SymTableNode@@@Z (execStdSetModName)
void execStdSetModName(AblAddr /*routineIdPtr*/) {
  AblAddr t = baseType(oneArgument());
  if (typ(t)->form != FRM_ARRAY || typ(t)->info.array.elementTypePtr != CharTypePtr) runtimeError(6);
  getCodeToken();
}

// MCX.EXE 2.99.7.2601 @ 0x0062f5a0 ?execStdSetMaxLoops@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdSetMaxLoops)
AblAddr execStdSetMaxLoops(AblAddr /*routineIdPtr*/) {
  oneArgument();
  MaxLoopIterations = static_cast<int32_t>(static_cast<uint32_t>(ablGet32(tos)) + 1);
  pop();
  getCodeToken();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f5d0 ?execStdFatal@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdFatal)
AblAddr execStdFatal(AblAddr /*routineIdPtr*/) {
  oneArgument();
  int32_t code = ablGet32(tos);
  pop();
  getCodeToken();
  execExpression();
  AblAddr message = static_cast<AblAddr>(ablGet32(tos));
  pop();
  if (debugger != nullptr) {
    debuggerStop("FATAL:  [%d] \"%s\"", code, str(message));
    getCodeToken();
    return 0;
  }
  Fatal(0, str(message));
  getCodeToken();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f720 ?execStdAssert@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStdAssert)
AblAddr execStdAssert(AblAddr /*routineIdPtr*/) {
  oneArgument();
  int32_t condition = ablGet32(tos);
  pop();
  getCodeToken();
  execExpression();
  int32_t code = ablGet32(tos);
  pop();
  getCodeToken();
  execExpression();
  AblAddr message = static_cast<AblAddr>(ablGet32(tos));
  pop();
  if (condition == 0 && debugger != nullptr) {
    debuggerStop("ASSERT:  [%d] \"%s\"", code, str(message));
  } else if (condition == 0) {
    // FIX (A): snprintf; the original's sprintf overruns its 512-byte buffer for a message near that long.
    char text[512];
    snprintf(text, sizeof(text), "ABL ASSERT: [%d] %s", code, str(message));
    Fatal(0, text);
  }
  getCodeToken();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f8d0 ?execHbGetTime@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbGetTime)
AblAddr execHbGetTime(AblAddr /*routineIdPtr*/) {
  pushReal(actualTime());
  getCodeToken();
  return RealTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062f8f0 ?execHbGetTimeLeft@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbGetTimeLeft)
AblAddr execHbGetTimeLeft(AblAddr /*routineIdPtr*/) {
  int32_t limit = ablGameState.timeLimit ? ablGameState.timeLimit() : -1;
  if (limit <= -1) {
    pushReal(-1.0f);
  } else {
    double left = static_cast<double>(limit) - static_cast<double>(actualTime());
    pushReal(left > 0.0 ? static_cast<float>(left) : 0.0f);
  }
  getCodeToken();
  return RealTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062fbe0 ?execHbSelectUnit@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbSelectUnit)
AblAddr execHbSelectUnit(AblAddr /*routineIdPtr*/) {
  oneArgument();
  ablPut32(tos, -1);
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x0062fd00 ?execHbGetWarriorStatus@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbGetWarriorStatus)
AblAddr execHbGetWarriorStatus(AblAddr /*routineIdPtr*/) {
  oneArgument();
  uint32_t id = static_cast<uint32_t>(ablGet32(tos));
  if (static_cast<int32_t>(id) > 0 && ablGameState.numWarriors && id <= ablGameState.numWarriors() &&
      ablGameState.warrior(id) != 0) {
    ablPut32(tos, ablGameState.warriorStatus(id));
  } else {
    ablPut32(tos, -1);
  }
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x006311b0 ?execHbSetOrderMode@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbSetOrderMode)
AblAddr execHbSetOrderMode(AblAddr /*routineIdPtr*/) {
  oneArgument();
  int32_t was = IsUnitOrder != 0;
  IsUnitOrder = 0;
  ablPut32(tos, was);
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x006317b0 ?execHbOrderTest@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbOrderTest)
AblAddr execHbOrderTest(AblAddr /*routineIdPtr*/) {
  oneArgument();
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x006317d0 ?execHbPlaySmacker@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbPlaySmacker)
AblAddr execHbPlaySmacker(AblAddr /*routineIdPtr*/) {
  oneArgument();
  ablPut32(tos, 0);
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x006329e0 ?execHbChkTimer@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbChkTimer)
AblAddr execHbChkTimer(AblAddr /*routineIdPtr*/) {
  oneArgument();
  uint32_t start = 0, duration = 0;
  uint32_t left = 0;
  if (ablGameState.getTimer && ablGameState.getTimer(static_cast<int16_t>(ablGet32(tos)), &start, &duration))
    left = duration + start - (ablGameState.tickCount ? ablGameState.tickCount() : 0);
  ablPutReal(tos, static_cast<float>(static_cast<double>(left) * 0.001));
  getCodeToken();
  return RealTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x006331a0 ?execHbTerrainObjectId@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbTerrainObjectId)
AblAddr execHbTerrainObjectId(AblAddr /*routineIdPtr*/) {
  oneArgument();
  uint32_t row = static_cast<uint32_t>(ablGet32(tos));
  pop();
  getCodeToken();
  execExpression();
  ablPut32(tos, static_cast<int32_t>((row * 400 + static_cast<uint32_t>(ablGet32(tos))) * 8 + 0x1000));
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x006331f0 ?execHbVehicleId@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbVehicleId)
AblAddr execHbVehicleId(AblAddr /*routineIdPtr*/) {
  oneArgument();
  pop();
  getCodeToken();
  execExpression();
  ablPut32(tos, -1);
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x00634040 ?execHbGetGlobalValue@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbGetGlobalValue)
AblAddr execHbGetGlobalValue(AblAddr /*routineIdPtr*/) {
  oneArgument();
  int32_t index = ablGet32(tos);
  ablPut32(tos, 0);
  if (index > -1 && index < 50) ablPut32(tos, globalMissionValues[index]);
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x00634080 ?execHbSetGlobalValue@@YAXPAU_SymTableNode@@@Z (execHbSetGlobalValue)
void execHbSetGlobalValue(AblAddr /*routineIdPtr*/) {
  oneArgument();
  int32_t index = ablGet32(tos);
  pop();
  getCodeToken();
  execExpression();
  int32_t value = ablGet32(tos);
  pop();
  if (index > -1 && index < 50) globalMissionValues[index] = value;
  getCodeToken();
}

// MCX.EXE 2.99.7.2601 @ 0x006346e0 ?execHbPlayWave@@YAXPAU_SymTableNode@@@Z (execHbPlayWave)
void execHbPlayWave(AblAddr /*routineIdPtr*/) {
  oneArgument();
  pop();
  getCodeToken();
}

// MCX.EXE 2.99.7.2601 @ 0x00635be0 ?execHbRelPosPoint@@YAXPAU_SymTableNode@@@Z (execHbRelPosPoint)
void execHbRelPosPoint(AblAddr /*routineIdPtr*/) {
  getCodeToken();
  getCodeToken();
  baseType(execVariable(getCodeSymTableNodePtr(), USE_REFPARAM));
  AblAddr point = static_cast<AblAddr>(ablGet32(tos));
  pop();
  getCodeToken();
  execExpression();
  float angle = bitsToFloat(ablGet32(tos));
  pop();
  getCodeToken();
  execExpression();
  float distance = bitsToFloat(ablGet32(tos));
  pop();
  getCodeToken();
  execExpression();
  uint32_t flags = static_cast<uint32_t>(ablGet32(tos));
  pop();
  getCodeToken();
  baseType(execVariable(getCodeSymTableNodePtr(), USE_REFPARAM));
  AblAddr result = static_cast<AblAddr>(ablGet32(tos));
  pop();
  float from[3] = {ablGetReal(point), ablGetReal(point + 4), 0.0f};
  float to[3] = {0.0f, 0.0f, 0.0f};
  if (ablGameState.relativePositionToPoint) ablGameState.relativePositionToPoint(to, from, angle, distance, flags);
  ablPutReal(result, to[0]);
  ablPutReal(result + 4, to[1]);
  ablPutReal(result + 8, to[2]);
  getCodeToken();
}

// MCX.EXE 2.99.7.2601 @ 0x006364a0 ?execHbSendMessage@@YAXPAU_SymTableNode@@@Z (execHbSendMessage)
void execHbSendMessage(AblAddr /*routineIdPtr*/) {
  oneArgument();
  CurMultiplayCode = ablGet32(tos);
  pop();
  getCodeToken();
  execExpression();
  CurMultiplayParam = ablGet32(tos);
  pop();
  if (isServer()) {
    if (ablGameState.addMissionScriptMessageChunk)
      ablGameState.addMissionScriptMessageChunk(CurMultiplayCode, CurMultiplayParam);
    if (NumMissionScriptMessages == 1000) {
      DebugMissionScriptMessages();
      Assert(0, static_cast<uint32_t>(NumMissionScriptMessages), " Way too many Mission Script Messages! ");
    }
    // FIX (A): a 1001st entry would be past the log; the original's Assert has stopped the game by then.
    if (NumMissionScriptMessages < 1000) {
      MissionScriptMessageLog[NumMissionScriptMessages][0] = static_cast<int16_t>(execLineNumber);
      MissionScriptMessageLog[NumMissionScriptMessages][1] = static_cast<int16_t>(CurMultiplayCode);
      MissionScriptMessageLog[NumMissionScriptMessages][2] = static_cast<int16_t>(CurMultiplayParam);
    }
    NumMissionScriptMessages++;
  }
  getCodeToken();
}

// MCX.EXE 2.99.7.2601 @ 0x00636570 ?execHbGetMessage@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbGetMessage)
AblAddr execHbGetMessage(AblAddr /*routineIdPtr*/) {
  getCodeToken();
  getCodeToken();
  baseType(execVariable(getCodeSymTableNodePtr(), USE_REFPARAM));
  AblAddr param = static_cast<AblAddr>(ablGet32(tos));
  pop();
  ablPut32(param, CurMultiplayParam);
  pushInteger(CurMultiplayCode);
  getCodeToken();
  return IntegerTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x00636890 ?execHbIsServer@@YAPAU_Type@@PAU_SymTableNode@@@Z (execHbIsServer)
AblAddr execHbIsServer(AblAddr /*routineIdPtr*/) {
  pushInteger(isServer() ? 1 : 0);
  getCodeToken();
  return BooleanTypePtr;
}

// MCX.EXE 2.99.7.2601 @ 0x00636370 ?DebugMissionScriptMessages@@YAXXZ (DebugMissionScriptMessages)
void DebugMissionScriptMessages() {
  // FIX (A): the text stops at the buffer's end; the original's 1000 lines (about 22,000 bytes) run about
  ChunkDebugMsg[0] = 0;
  char line[512];
  snprintf(line, sizeof(line), "\n%d Mission Script Messages\n\n", NumMissionScriptMessages);
  strncat(ChunkDebugMsg, line, sizeof(ChunkDebugMsg) - strlen(ChunkDebugMsg) - 1);
  for (int32_t i = 0; i < NumMissionScriptMessages && i < 1000; i++) {
    snprintf(line, sizeof(line), "line %5d: %5d, %5d\n", MissionScriptMessageLog[i][0],
             MissionScriptMessageLog[i][1], MissionScriptMessageLog[i][2]);
    strncat(ChunkDebugMsg, line, sizeof(ChunkDebugMsg) - strlen(ChunkDebugMsg) - 1);
  }
  if (ablGameState.writeDebugFile) ablGameState.writeDebugFile("scriptmsg.dbg", ChunkDebugMsg);
  ExceptionGameMsg = ChunkDebugMsg;
}

namespace {
AblAddr gameRoutine(AblAddr routineIdPtr) {
  int32_t key = sym(routineIdPtr)->defn.routine.key;
  if (ablGameRoutines[key] == nullptr) {
    char text[256];
    snprintf(text, sizeof(text), " ABL: %s isn't ported yet", ablGameRoutineNames[key]);
    Fatal(0, text);
    return 0;
  }
  return ablGameRoutines[key](routineIdPtr);
}
}

// MCX.EXE 2.99.7.2601 @ 0x00636900 ?execStandardRoutineCall@@YAPAU_Type@@PAU_SymTableNode@@@Z (execStandardRoutineCall)
AblAddr execStandardRoutineCall(AblAddr routineIdPtr) {
  switch (sym(routineIdPtr)->defn.routine.key) {
  case 0x2:
    execStdReturn(routineIdPtr);
    return 0;
  case 0x3:
    execStdPrint(routineIdPtr);
    return 0;
  case 0x4:
    return execStdConcat(routineIdPtr);
  case 0x5:
    return execStdAbs(routineIdPtr);
  case 0x6:
    return execStdRound(routineIdPtr);
  case 0x7:
    return execStdSqrt(routineIdPtr);
  case 0x8:
    return execStdTrunc(routineIdPtr);
  case 0x9:
    return execStdRandom(routineIdPtr);
  case 0xa:
    return execStdSetMaxLoops(routineIdPtr);
  case 0xb:
    return execStdFatal(routineIdPtr);
  case 0xc:
    return execStdAssert(routineIdPtr);
  case 0xd:
    return execStdGetModHandle(routineIdPtr);
  case 0x13:
    return gameRoutine(routineIdPtr);
  case 0x14:
    return execHbGetTime(routineIdPtr);
  case 0x15:
    return execHbGetTimeLeft(routineIdPtr);
  case 0x16:
    return execHbGetWarriorStatus(routineIdPtr);
  case 0x17:
    return execHbSelectUnit(routineIdPtr);
  case 0x18:
    return gameRoutine(routineIdPtr);
  case 0x19:
    return gameRoutine(routineIdPtr);
  case 0x1a:
    return gameRoutine(routineIdPtr);
  case 0x1b:
    return gameRoutine(routineIdPtr);
  case 0x1c:
    return gameRoutine(routineIdPtr);
  case 0x1d:
    return gameRoutine(routineIdPtr);
  case 0x1e:
    return gameRoutine(routineIdPtr);
  case 0x1f:
    return gameRoutine(routineIdPtr);
  case 0x20:
    return gameRoutine(routineIdPtr);
  case 0x28:
    return gameRoutine(routineIdPtr);
  case 0x29:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x2a: case 0x2b: case 0x2c:
    return gameRoutine(routineIdPtr);
  case 0x2d:
    return gameRoutine(routineIdPtr);
  case 0x2e:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x2f:
    return gameRoutine(routineIdPtr);
  case 0x30:
    return gameRoutine(routineIdPtr);
  case 0x31:
    return gameRoutine(routineIdPtr);
  case 0x32:
    return gameRoutine(routineIdPtr);
  case 0x33:
    return gameRoutine(routineIdPtr);
  case 0x34:
    return gameRoutine(routineIdPtr);
  case 0x35:
    return gameRoutine(routineIdPtr);
  case 0x36:
    return gameRoutine(routineIdPtr);
  case 0x37:
    return gameRoutine(routineIdPtr);
  case 0x38:
    return gameRoutine(routineIdPtr);
  case 0x39:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x3e:
    return gameRoutine(routineIdPtr);
  case 0x3f:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x40:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x48:
    return gameRoutine(routineIdPtr);
  case 0x49:
    return gameRoutine(routineIdPtr);
  case 0x4a:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x4d:
    return gameRoutine(routineIdPtr);
  case 0x4e:
    return gameRoutine(routineIdPtr);
  case 0x4f:
    return gameRoutine(routineIdPtr);
  case 0x50:
    return gameRoutine(routineIdPtr);
  case 0x51:
    return execHbSetOrderMode(routineIdPtr);
  case 0x53:
    return gameRoutine(routineIdPtr);
  case 0x54:
    return gameRoutine(routineIdPtr);
  case 0x55:
    return gameRoutine(routineIdPtr);
  case 0x56:
    return gameRoutine(routineIdPtr);
  case 0x59:
    return gameRoutine(routineIdPtr);
  case 0x5a:
    return gameRoutine(routineIdPtr);
  case 0x5b:
    return gameRoutine(routineIdPtr);
  case 0x5c:
    return gameRoutine(routineIdPtr);
  case 0x61:
    return gameRoutine(routineIdPtr);
  case 0x65:
    return gameRoutine(routineIdPtr);
  case 0x66:
    return gameRoutine(routineIdPtr);
  case 0x67:
    return execHbOrderTest(routineIdPtr);
  case 0x68:
    return execHbPlaySmacker(routineIdPtr);
  case 0x6a:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x6b:
    return gameRoutine(routineIdPtr);
  case 0x6c:
    return gameRoutine(routineIdPtr);
  case 0x6d:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x6e:
    return gameRoutine(routineIdPtr);
  case 0x6f:
    return gameRoutine(routineIdPtr);
  case 0x70:
    return gameRoutine(routineIdPtr);
  case 0x71:
    return gameRoutine(routineIdPtr);
  case 0x72:
    return gameRoutine(routineIdPtr);
  case 0x73:
    return gameRoutine(routineIdPtr);
  case 0x74:
    return gameRoutine(routineIdPtr);
  case 0x75:
    return gameRoutine(routineIdPtr);
  case 0x76:
    return execHbChkTimer(routineIdPtr);
  case 0x77:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x78:
    return gameRoutine(routineIdPtr);
  case 0x79:
    return gameRoutine(routineIdPtr);
  case 0x7a:
    return gameRoutine(routineIdPtr);
  case 0x7b:
    return gameRoutine(routineIdPtr);
  case 0x7c:
    return gameRoutine(routineIdPtr);
  case 0x7d:
    return gameRoutine(routineIdPtr);
  case 0x7e:
    return gameRoutine(routineIdPtr);
  case 0x7f:
    return gameRoutine(routineIdPtr);
  case 0x80:
    return gameRoutine(routineIdPtr);
  case 0x81:
    return gameRoutine(routineIdPtr);
  case 0x82:
    return gameRoutine(routineIdPtr);
  case 0x83:
    return gameRoutine(routineIdPtr);
  case 0x84:
    return gameRoutine(routineIdPtr);
  case 0x85:
    return gameRoutine(routineIdPtr);
  case 0x86:
    return gameRoutine(routineIdPtr);
  case 0x87:
    return execHbTerrainObjectId(routineIdPtr);
  case 0x88:
    return execHbVehicleId(routineIdPtr);
  case 0x89:
    return gameRoutine(routineIdPtr);
  case 0x8a:
    return gameRoutine(routineIdPtr);
  case 0x8b:
    return gameRoutine(routineIdPtr);
  case 0x8c:
    execHbRelPosPoint(routineIdPtr);
    return 0;
  case 0x8d:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x8e:
    return gameRoutine(routineIdPtr);
  case 0x8f:
    return gameRoutine(routineIdPtr);
  case 0x91:
    return gameRoutine(routineIdPtr);
  case 0x93:
    return gameRoutine(routineIdPtr);
  case 0x94:
    return gameRoutine(routineIdPtr);
  case 0x95:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x96:
    return gameRoutine(routineIdPtr);
  case 0x98:
    return gameRoutine(routineIdPtr);
  case 0x99:
    return gameRoutine(routineIdPtr);
  case 0x9a:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x9b:
    return execHbGetGlobalValue(routineIdPtr);
  case 0x9c:
    execHbSetGlobalValue(routineIdPtr);
    return 0;
  case 0x9d:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xa0:
    return gameRoutine(routineIdPtr);
  case 0xa1:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xa2:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xa3:
    execHbPlayWave(routineIdPtr);
    return 0;
  case 0xa4:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xa5:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xa6:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xa7:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xa8:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xa9:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xaa:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xab:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xac:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xad:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xae:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xaf:
    return gameRoutine(routineIdPtr);
  case 0xb0:
    return gameRoutine(routineIdPtr);
  case 0xb1:
    return gameRoutine(routineIdPtr);
  case 0xb2:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xb3:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xb4:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xb5:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xb6:
    return gameRoutine(routineIdPtr);
  case 0xb7:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xb8:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xb9:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xba:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xbb:
    return gameRoutine(routineIdPtr);
  case 0xbc:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xbd:
    return gameRoutine(routineIdPtr);
  case 0xbe:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xbf:
    return gameRoutine(routineIdPtr);
  case 0xc0:
    return gameRoutine(routineIdPtr);
  case 0xc1:
    return gameRoutine(routineIdPtr);
  case 0xc2:
    execHbSendMessage(routineIdPtr);
    return 0;
  case 0xc3:
    return execHbGetMessage(routineIdPtr);
  case 0xc4:
    return gameRoutine(routineIdPtr);
  case 0xc5:
    gameRoutine(routineIdPtr);
    return 0;
  case 0xc6:
    return gameRoutine(routineIdPtr);
  case 0xc7:
    return execHbIsServer(routineIdPtr);
  case 0xc8:
    gameRoutine(routineIdPtr);
    return 0;
  case 0x57: case 0x58: case 0x5e: case 0x5f: case 0x62: case 0x64:
    return 0;
  default: {
    char text[256];
    snprintf(text, sizeof(text), " ABL: Undefined ABL RoutineKey in %s:%d", ABLModule::at(CurModule)->name,
             execLineNumber);
    Fatal(0, text);
    return 0;
  }
  }
}
