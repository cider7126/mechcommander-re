#pragma once
#include <cstdint>

#include "LinkUp/dplay.h"

class UserHeap;

extern UserHeap* linkUpHeap;  // 0x0080a690
extern uint32_t TicksPerMS;   // 0x0080a630
extern uint32_t StartTime;    // 0x0080a678
extern char HomeDirectory[0x200];  // 0x0080a418

extern LinkUpGuid thisAppGUID;  // 0x0080a650

void clearThisAppGuid();

struct LinkUpHooks {
  uint32_t (*counter)() = nullptr;  // FIX (A): stands for QueryPerformanceCounter 0x0077a0ac (import)
  uint32_t (*milliseconds)() = nullptr;  // FIX (A): stands for timeGetTime 0x0077a304 (import)
};
extern LinkUpHooks linkUpHooks;
uint32_t linkUpCounter();
uint32_t linkUpMilliseconds();

void InitLinkUpHeap();
void DestroyLinkUpHeap();
void DebugColor(uint8_t red, uint8_t green, uint8_t blue);
uint32_t TimeStamp();

struct MessageTagger {
  uint8_t tags[6] = {};  // +0x00
  void Clear();
};
