#pragma once
#include <cstddef>
#include <cstdint>

#include "LinkUp/linkedlist.h"

class FIDPMessage;
struct DPNAME;

class FIDPPlayer {
 public:
  char shortName[0x80];                         // +0x04
  char longName[0x100];                         // +0x84
  uint32_t id;                                  // +0x184
  uint32_t flags;                               // +0x188
  FLinkedList<FIDPMessage> verifyList;          // +0x18c
  FIDPMessage* incoming[0x100];                 // +0x19c
  int32_t latencyIndex;                         // +0x59c
  int32_t latencies[5];                         // +0x5a0
  int32_t averageLatency;                       // +0x5b4
  uint8_t sendCount;                            // +0x5d0
  uint8_t nextToProcess;                        // +0x5d1
  uint8_t nextIncoming;                         // +0x5d2
  int32_t incomingCount;                        // +0x5d4
  int32_t playerNumber;                         // +0x5d8
  uint32_t lastLatency;                         // +0x5dc
  uint32_t x5e0;                                // +0x5e0
  uint32_t x5e4;                                // +0x5e4
  uint32_t x5e8;                                // +0x5e8
  uint32_t x5ec;                                // +0x5ec
  FLinkedList<uint32_t> groups;                 // +0x5f0

  static void* operator new(size_t size);
  static void operator delete(void* block);
  FIDPPlayer();
  FIDPPlayer(uint32_t& playerId, const DPNAME* name, uint32_t playerFlags);
  virtual ~FIDPPlayer();
  void AddToVerifyList(FIDPMessage* message);
  int32_t AverageLatency();
  FIDPMessage* RemoveFromVerifyList(int32_t count);
  int32_t IsVerifyListFull();
  int32_t VerifyCountDifference();
  int32_t HandleIncomingMessage(FIDPMessage* message, int32_t count);
  void SetNextIncomingSendCount();
  FIDPMessage* NextMessageToProcess();
  void JoinGroup(uint32_t group);
  void LeaveGroup(uint32_t group);
  static void ClearList(FLinkedList<FIDPPlayer>& list);
  int32_t IsInGroup(uint32_t group);
};
