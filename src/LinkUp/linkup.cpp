#include "LinkUp/linkup.h"

#include <chrono>

UserHeap* linkUpHeap = nullptr;  // 0x0080a690
uint32_t TicksPerMS = 0;         // 0x0080a630
LinkUpGuid thisAppGUID;          // 0x0080a650
LinkUpHooks linkUpHooks;

// MCX.EXE 2.99.7.2601 @ 0x0074d4b0
void clearThisAppGuid() { thisAppGUID = LinkUpGuid{}; }

// FIX (A): QueryPerformanceCounter 0x0077a0ac (import).
uint32_t linkUpCounter() {
  if (linkUpHooks.counter) return linkUpHooks.counter();
  return uint32_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

// MCX.EXE 2.99.7.2601 @ 0x00607810 ?Clear@MessageTagger@@QAEXXZ (MessageTagger::Clear)
void MessageTagger::Clear() {
  for (int32_t i = 0; i < 6; ++i) tags[i] = 0;
}
