#include "LinkUp/dpplayer.h"

#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/linkup.h"

// FIX (A): docs/fixes.md (FIDPPlayer): no critical section at +0x5b8.

// MCX.EXE 2.99.7.2601 @ 0x0074a720 ??2FIDPPlayer@@SAPAXI@Z (FIDPPlayer::operator new)
void* FIDPPlayer::operator new(size_t size) { return linkUpHeap->malloc(uint32_t(size)); }

// MCX.EXE 2.99.7.2601 @ 0x0074a740 ??3FIDPPlayer@@SAXPAX@Z (FIDPPlayer::operator delete)
void FIDPPlayer::operator delete(void* block) { linkUpHeap->free(block); }

// MCX.EXE 2.99.7.2601 @ 0x0074a760 ??0FIDPPlayer@@QAE@XZ (FIDPPlayer::FIDPPlayer)
FIDPPlayer::FIDPPlayer() {
  verifyList = {};
  groups = {};
  lastLatency = 0;
  x5e0 = 0;
  averageLatency = 0;
  x5ec = 0;
  incomingCount = 0;
  latencyIndex = 0;
  for (int32_t i = 0; i < 5; ++i) latencies[i] = 0;
  x5e8 = 0x5dc;
  sendCount = 0xff;
  id = 0;
  std::strcpy(shortName, "");
  std::strcpy(longName, "");
  flags = 0;
  nextToProcess = 0;
  nextIncoming = 0;
  playerNumber = -1;
  x5e4 = 1;
  for (int32_t i = 0; i < 0x100; ++i) incoming[i] = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0074a940 ??0FIDPPlayer@@QAE@AAKPBUDPNAME@@K@Z (FIDPPlayer::FIDPPlayer)
FIDPPlayer::FIDPPlayer(uint32_t& playerId, const DPNAME* name, uint32_t playerFlags) {
  verifyList = {};
  groups = {};
  lastLatency = 0;
  x5e0 = 0;
  averageLatency = 0;
  x5ec = 0;
  incomingCount = 0;
  latencyIndex = 0;
  for (int32_t i = 0; i < 5; ++i) latencies[i] = 0;
  x5e8 = 0x5dc;
  sendCount = 0xff;
  id = playerId;
  if (!name->lpszShortNameA) std::strcpy(shortName, "");
  else std::strncpy(shortName, name->lpszShortNameA, 0x7f);
  if (!name->lpszLongNameA) std::strcpy(longName, "");
  else std::strncpy(longName, name->lpszLongNameA, 0xff);
  flags = playerFlags;
  playerNumber = -1;
  x5e4 = 1;
  for (int32_t i = 0; i < 0x100; ++i) incoming[i] = nullptr;
  nextToProcess = 0;
  nextIncoming = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074ab40 ??1FIDPPlayer@@UAE@XZ (FIDPPlayer::~FIDPPlayer)
FIDPPlayer::~FIDPPlayer() {
  for (int32_t i = 0; i < 0x100; ++i)
    if (incoming[i]) delete incoming[i];
  const int32_t n = groups.count;
  groups.current = groups.head;
  for (int32_t i = 0; i < n; ++i) linkUpHeap->free(groups.ReadAndNext());
  while (groups.head) groups.Del(groups.head->data);
  while (verifyList.head) verifyList.Del(verifyList.head->data);
}

// MCX.EXE 2.99.7.2601 @ 0x0074af50 ?AddToVerifyList@FIDPPlayer@@QAEXPAVFIDPMessage@@@Z (FIDPPlayer::AddToVerifyList)
void FIDPPlayer::AddToVerifyList(FIDPMessage* message) {
  message->sendTime = linkUpCounter();
  if (message->resendCount == 0) message->firstSendTime = message->sendTime;
  verifyList.Add(message);
  message->inVerifyList = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074b060 ?AverageLatency@FIDPPlayer@@QAEJXZ (FIDPPlayer::AverageLatency)
int32_t FIDPPlayer::AverageLatency() {
  int32_t total = 0, n = 0;
  for (int32_t i = 0; i < 5; ++i) {
    total += latencies[i];
    if (latencies[i] > 0) ++n;
  }
  averageLatency = n < 1 ? 500 : total / n;
  return averageLatency;
}

// MCX.EXE 2.99.7.2601 @ 0x0074b110 ?RemoveFromVerifyList@FIDPPlayer@@QAEPAVFIDPMessage@@H@Z (FIDPPlayer::RemoveFromVerifyList)
FIDPMessage* FIDPPlayer::RemoveFromVerifyList(int32_t count) {
  verifyList.current = verifyList.head;
  const int32_t n = verifyList.count;
  FIDPMessage* message = nullptr;
  int32_t i = 0;
  for (;; ++i) {
    if (i >= n) return nullptr;
    message = verifyList.current->data;
    if (uint32_t(message->buffer[2 + playerNumber]) == uint32_t(count)) break;
    if (verifyList.current && verifyList.current != verifyList.tail) verifyList.current = verifyList.current->next;
  }
  const uint32_t now = linkUpCounter();
  if (message->resendCount == 0) {
    lastLatency = (now - message->sendTime) / TicksPerMS;
    latencies[latencyIndex] = int32_t(lastLatency);
    if (++latencyIndex > 4) latencyIndex = 0;
  }
  verifyList.Del(verifyList.current->data);
  return message;
}

// MCX.EXE 2.99.7.2601 @ 0x0074b3f0 ?IsVerifyListFull@FIDPPlayer@@QAEHXZ (FIDPPlayer::IsVerifyListFull)
int32_t FIDPPlayer::IsVerifyListFull() { return VerifyCountDifference() > 0x7f; }

// MCX.EXE 2.99.7.2601 @ 0x0074b420 ?VerifyCountDifference@FIDPPlayer@@QAEHXZ (FIDPPlayer::VerifyCountDifference)
int32_t FIDPPlayer::VerifyCountDifference() {
  verifyList.current = verifyList.head;
  FIDPMessage* first = verifyList.head ? verifyList.head->data : nullptr;
  if (!first) return 0;
  const uint8_t oldest = first->buffer[2 + playerNumber];
  const uint8_t next = uint8_t(sendCount + 1);
  if (next < oldest) return int32_t(next) + (0x100 - int32_t(oldest));
  return int32_t(next) - int32_t(oldest);
}

// MCX.EXE 2.99.7.2601 @ 0x0074b520 ?HandleIncomingMessage@FIDPPlayer@@QAEHPAVFIDPMessage@@H@Z (FIDPPlayer::HandleIncomingMessage)
int32_t FIDPPlayer::HandleIncomingMessage(FIDPMessage* message, int32_t count) {
  uint16_t type;
  std::memcpy(&type, message->buffer, 2);
  Assert(type & 0x1000, 0, "Should not call HandleIncomingMessage for non-guaranteed");
  const int32_t ahead = count < int32_t(nextIncoming) ? count + (0x100 - nextIncoming) : count - nextIncoming;
  if (ahead < 0 || ahead > 0x7f || incoming[count]) return 0;
  incoming[count] = message;
  ++incomingCount;
  if (uint32_t(count) == nextIncoming) SetNextIncomingSendCount();
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074b600 ?SetNextIncomingSendCount@FIDPPlayer@@QAEXXZ (FIDPPlayer::SetNextIncomingSendCount)
void FIDPPlayer::SetNextIncomingSendCount() {
  ++nextIncoming;
  const uint8_t first = nextIncoming;
  while (incoming[nextIncoming]) {
    ++nextIncoming;
    Assert(nextIncoming != first, 0, "Guaranteed message send_count problem2");
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0074b690 ?NextMessageToProcess@FIDPPlayer@@QAEPAVFIDPMessage@@XZ (FIDPPlayer::NextMessageToProcess)
FIDPMessage* FIDPPlayer::NextMessageToProcess() {
  FIDPMessage* message = incoming[nextToProcess];
  if (!message) return nullptr;
  incoming[nextToProcess] = nullptr;
  ++nextToProcess;
  --incomingCount;
  return message;
}

// MCX.EXE 2.99.7.2601 @ 0x0074b720 ?JoinGroup@FIDPPlayer@@QAEXK@Z (FIDPPlayer::JoinGroup)
void FIDPPlayer::JoinGroup(uint32_t group) {
  auto* id = static_cast<uint32_t*>(linkUpHeap->malloc(4));
  *id = group;
  groups.Add(id);
}

// MCX.EXE 2.99.7.2601 @ 0x0074b7f0 ?LeaveGroup@FIDPPlayer@@QAEXK@Z (FIDPPlayer::LeaveGroup)
void FIDPPlayer::LeaveGroup(uint32_t group) {
  FLink<uint32_t>* at = groups.head;
  uint32_t* id = at ? at->data : nullptr;
  for (;;) {
    if (!id) return;
    if (*id == group) break;
    Assert(at != nullptr, 0, nullptr);
    at = at->next;
    id = at ? at->data : nullptr;
  }
  groups.Del(id);
  linkUpHeap->free(id);
}

// MCX.EXE 2.99.7.2601 @ 0x0074ba00 ?ClearList@FIDPPlayer@@SAXAAV?$FLinkedList@VFIDPPlayer@@@@@Z (FIDPPlayer::ClearList)
void FIDPPlayer::ClearList(FLinkedList<FIDPPlayer>& list) {
  const int32_t n = list.count;
  list.current = list.head;
  for (int32_t i = 0; i < n; ++i) {
    FIDPPlayer* player = list.current->data;
    list.Del(player);
    if (player) delete player;
  }
  Assert(list.count == 0, 0, nullptr);
}

// MCX.EXE 2.99.7.2601 @ 0x0074bbf0 ?IsInGroup@FIDPPlayer@@QAEHK@Z (FIDPPlayer::IsInGroup)
int32_t FIDPPlayer::IsInGroup(uint32_t group) {
  FLink<uint32_t>* at = groups.head;
  uint32_t* id = at ? at->data : nullptr;
  for (;;) {
    if (!id) return 0;
    if (*id == group) return 1;
    Assert(at != nullptr, 0, nullptr);
    at = at->next;
    id = at ? at->data : nullptr;
  }
}
