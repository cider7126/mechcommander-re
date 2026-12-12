#include "LinkUp/dpmessage.h"

#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "LinkUp/linkup.h"

// MCX.EXE 2.99.7.2601 @ 0x0074a4b0 ??2FIDPMessage@@SAPAXI@Z (FIDPMessage::operator new)
void* FIDPMessage::operator new(size_t size) { return linkUpHeap->malloc(uint32_t(size)); }

// MCX.EXE 2.99.7.2601 @ 0x0074a4d0 ??3FIDPMessage@@SAXPAX@Z (FIDPMessage::operator delete)
void FIDPMessage::operator delete(void* block) { linkUpHeap->free(block); }

// MCX.EXE 2.99.7.2601 @ 0x0074a4f0 ??0FIDPMessage@@QAE@KK@Z (FIDPMessage::FIDPMessage)
FIDPMessage::FIDPMessage(uint32_t player, uint32_t size) {
  dataSize = 0;
  fromId = 0;
  firstSendTime = 0;
  sendTime = 0;
  inVerifyList = 0;
  Clear();
  buffer = static_cast<uint8_t*>(linkUpHeap->malloc(size));
  Assert(buffer != nullptr, 0, "Message buffer is null: malloc failed");
  bufferSize = size;
  playerId = player;
  resendCount = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074a5d0 ??1FIDPMessage@@UAE@XZ (FIDPMessage::~FIDPMessage)
FIDPMessage::~FIDPMessage() {
  if (buffer) linkUpHeap->free(buffer);
}

// MCX.EXE 2.99.7.2601 @ 0x0074a600 ?SetMessageBuffer@FIDPMessage@@QAEKPAXK@Z (FIDPMessage::SetMessageBuffer)
uint32_t FIDPMessage::SetMessageBuffer(const void* data, uint32_t size) {
  dataSize = size < bufferSize ? size : bufferSize;
  std::memcpy(buffer, data, dataSize);
  return dataSize;
}

// MCX.EXE 2.99.7.2601 @ 0x0074a660 ?Clear@FIDPMessage@@QAEXXZ (FIDPMessage::Clear)
void FIDPMessage::Clear() {
  fromId = 0;
  sendTime = 0;
  inVerifyList = 0;
  resendCount = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074a6a0 ?ReceiveMessage@FIDPMessage@@QAEJPAUIDirectPlay3@@@Z (FIDPMessage::ReceiveMessage)
int32_t FIDPMessage::ReceiveMessage(IDirectPlay3* directPlay) {
  fromId = 0;
  uint32_t to;
  uint32_t size = bufferSize;
  const int32_t result = directPlay->Receive(&fromId, &to, DPRECEIVE_ALL, buffer, &size);
  Assert(result != DPERR_BUFFERTOOSMALL, bufferSize, " DP Buffer too small ");
  if (result == 0) dataSize = size;
  return result;
}
