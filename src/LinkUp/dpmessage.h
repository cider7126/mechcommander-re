#pragma once
#include <cstddef>
#include <cstdint>

struct IDirectPlay3;

class FIDPMessage {
 public:
  uint32_t dataSize = 0;       // +0x04
  uint32_t playerId = 0;       // +0x08
  uint32_t fromId = 0;         // +0x0c
  uint32_t sendTime = 0;       // +0x10
  uint32_t bufferSize = 0;     // +0x14
  uint8_t* buffer = nullptr;   // +0x18
  uint32_t firstSendTime = 0;  // +0x1c
  uint32_t resendCount = 0;    // +0x20
  uint32_t inVerifyList = 0;   // +0x24

  static void* operator new(size_t size);
  static void operator delete(void* block);
  FIDPMessage(uint32_t playerId, uint32_t bufferSize);
  virtual ~FIDPMessage();
  uint32_t SetMessageBuffer(const void* data, uint32_t size);
  void Clear();
  int32_t ReceiveMessage(IDirectPlay3* directPlay);
};
