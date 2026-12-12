#pragma once
#include <cstdint>

class UserHeap;

extern UserHeap* linkUpHeap;  // 0x0080a690
extern uint32_t TicksPerMS;   // 0x0080a630
extern uint32_t StartTime;    // 0x0080a678
extern char HomeDirectory[0x200];  // 0x0080a418

struct LinkUpGuid {
  uint32_t data1 = 0;
  uint16_t data2 = 0, data3 = 0;
  uint8_t data4[8] = {};
};
extern LinkUpGuid thisAppGUID;  // 0x0080a650

void clearThisAppGuid();

struct DPNAME {
  uint32_t dwSize = 0;               // +0x00
  uint32_t dwFlags = 0;              // +0x04
  const char* lpszShortNameA = nullptr;  // +0x08
  const char* lpszLongNameA = nullptr;   // +0x0c
};

// FIX (A): docs/multiplayer-port.md section 4.
struct IDirectPlay3 {
  virtual ~IDirectPlay3() = default;
  // vtable +0x64
  virtual int32_t Receive(uint32_t* idFrom, uint32_t* idTo, uint32_t flags, void* data, uint32_t* dataSize) = 0;
};
constexpr int32_t DPERR_BUFFERTOOSMALL = static_cast<int32_t>(0x8877001eu);
constexpr uint32_t DPRECEIVE_ALL = 1;

struct LinkUpHooks {
  uint32_t (*counter)() = nullptr;  // FIX (A): stands for QueryPerformanceCounter 0x0077a0ac (import)
};
extern LinkUpHooks linkUpHooks;
uint32_t linkUpCounter();

void InitLinkUpHeap();
void DestroyLinkUpHeap();
void DebugColor(uint8_t red, uint8_t green, uint8_t blue);
uint32_t TimeStamp();

struct MessageTagger {
  uint8_t tags[6] = {};  // +0x00
  void Clear();
};
