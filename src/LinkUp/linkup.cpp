#include "LinkUp/linkup.h"

#include <chrono>

#include "Lib/Heap.h"
#include "Lib/aError.h"

UserHeap* linkUpHeap = nullptr;  // 0x0080a690
uint32_t TicksPerMS = 0;         // 0x0080a630
uint32_t StartTime = 0;          // 0x0080a678
char HomeDirectory[0x200] = {};  // 0x0080a418
LinkUpGuid thisAppGUID;          // 0x0080a650
LinkUpHooks linkUpHooks;

// MCX.EXE 2.99.7.2601 @ 0x0074d4b0
void clearThisAppGuid() { thisAppGUID = LinkUpGuid{}; }

// FIX (A): QueryPerformanceCounter 0x0077a0ac (import).
uint32_t linkUpCounter() {
  if (linkUpHooks.counter) return linkUpHooks.counter();
  return uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

// MCX.EXE 2.99.7.2601 @ 0x00607810 ?Clear@MessageTagger@@QAEXXZ (MessageTagger::Clear)
void MessageTagger::Clear() {
  for (int32_t i = 0; i < 6; ++i) tags[i] = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074d510 ?DebugColor@@YAXEEE@Z (DebugColor): never called; preserved.
// FIX (A): docs/fixes.md (DebugColor).
void DebugColor(uint8_t, uint8_t, uint8_t) {}

// MCX.EXE 2.99.7.2601 @ 0x0074d540 ?TimeStamp@@YAKXZ (TimeStamp): never called; preserved.
uint32_t TimeStamp() { return linkUpMilliseconds() - StartTime; }

// FIX (A): docs/fixes.md (linkUpCounter): timeGetTime 0x0077a304 (import).
uint32_t linkUpMilliseconds() {
  if (linkUpHooks.milliseconds) return linkUpHooks.milliseconds();
  return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

// MCX.EXE 2.99.7.2601 @ 0x0074d810 ?InitLinkUpHeap@@YAXXZ (InitLinkUpHeap)
void InitLinkUpHeap() {
  if (linkUpHeap) return;
  UserHeap* heap = new UserHeap;
  linkUpHeap = heap;
  Assert(heap != nullptr, 0, "No memory for linkup heap");
  const int32_t result = linkUpHeap->init(1900000, "LinkUP");
  linkUpHeap->mallocFatals = 1;
  Assert(result == 0, 0, "Could not initialize linkup heap");
}

// MCX.EXE 2.99.7.2601 @ 0x0074d8c0 ?DestroyLinkUpHeap@@YAXXZ (DestroyLinkUpHeap)
void DestroyLinkUpHeap() {
  if (!linkUpHeap) return;
  delete linkUpHeap;
  linkUpHeap = nullptr;
}
