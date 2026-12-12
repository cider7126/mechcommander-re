#pragma once
#include <cstddef>
#include <cstdint>

#include "LinkUp/linkedlist.h"

struct DPNAME;

class FIDPGroup {
 public:
  uint32_t id = 0;                    // +0x04
  uint32_t x8 = 0;                    // +0x08
  char shortName[0x40] = {};          // +0x0c
  char longName[0x100] = {};          // +0x4c
  uint32_t flags = 0;                 // +0x14c
  void* data = nullptr;               // +0x150
  uint32_t dataSize = 0;              // +0x154
  FLinkedList<uint32_t> players;      // +0x158

  static void* operator new(size_t size);
  static void operator delete(void* block);
  FIDPGroup();
  FIDPGroup(uint32_t groupId, uint32_t parentId, const DPNAME* name, uint32_t groupFlags);
  virtual ~FIDPGroup();
  int32_t RemovePlayer(uint32_t& playerId);
  int32_t AddPlayer(uint32_t& playerId);
  void SetGroupData(const void* groupData, uint32_t size);
  static void ClearList(FLinkedList<FIDPGroup>& list);
};
