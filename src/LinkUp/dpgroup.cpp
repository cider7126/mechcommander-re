#include "LinkUp/dpgroup.h"

#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "LinkUp/linkup.h"

// MCX.EXE 2.99.7.2601 @ 0x0074bd10 ??2FIDPGroup@@SAPAXI@Z (FIDPGroup::operator new)
void* FIDPGroup::operator new(size_t size) { return linkUpHeap->malloc(uint32_t(size)); }

// MCX.EXE 2.99.7.2601 @ 0x0074bd30 ??3FIDPGroup@@SAXPAX@Z (FIDPGroup::operator delete)
void FIDPGroup::operator delete(void* block) { linkUpHeap->free(block); }

// MCX.EXE 2.99.7.2601 @ 0x0074bd50 ??0FIDPGroup@@QAE@XZ (FIDPGroup::FIDPGroup)
FIDPGroup::FIDPGroup() {
  players = {};
  data = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0074bdd0 ??0FIDPGroup@@QAE@KKPBUDPNAME@@K@Z (FIDPGroup::FIDPGroup)
FIDPGroup::FIDPGroup(uint32_t groupId, uint32_t, const DPNAME* name, uint32_t groupFlags) {
  players = {};
  id = groupId;
  if (!name->lpszShortNameA) std::strcpy(shortName, "");
  else std::strncpy(shortName, name->lpszShortNameA, 0x40);
  if (!name->lpszLongNameA) std::strcpy(longName, "");
  else std::strncpy(longName, name->lpszLongNameA, 0xff);
  flags = groupFlags;
}

// MCX.EXE 2.99.7.2601 @ 0x0074bea0 ??1FIDPGroup@@UAE@XZ (FIDPGroup::~FIDPGroup)
FIDPGroup::~FIDPGroup() {
  const int32_t n = players.count;
  players.current = players.head;
  for (int32_t i = 0; i < n; ++i) linkUpHeap->free(players.ReadAndNext());
  while (players.head) players.Del(players.head->data);
}

// MCX.EXE 2.99.7.2601 @ 0x0074c0c0 ?RemovePlayer@FIDPGroup@@QAEHAAK@Z (FIDPGroup::RemovePlayer)
int32_t FIDPGroup::RemovePlayer(uint32_t& playerId) {
  players.current = players.head;
  for (int32_t i = 0; i < players.count; ++i) {
    uint32_t* at = players.ReadAndNext();
    if (*at == playerId) {
      players.Del(at);
      linkUpHeap->free(at);
      return 1;
    }
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074c2e0 ?AddPlayer@FIDPGroup@@QAEHAAK@Z (FIDPGroup::AddPlayer)
int32_t FIDPGroup::AddPlayer(uint32_t& playerId) {
  players.current = players.head;
  for (int32_t i = 0; i < players.count; ++i)
    if (playerId == *players.ReadAndNext()) return 0;
  auto* at = static_cast<uint32_t*>(linkUpHeap->malloc(4));
  *at = playerId;
  players.Add(at);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0074c440 ?SetGroupData@FIDPGroup@@QAEXPAXK@Z (FIDPGroup::SetGroupData)
void FIDPGroup::SetGroupData(const void* groupData, uint32_t size) {
  if (data) linkUpHeap->free(data);
  data = linkUpHeap->malloc(size);
  std::memcpy(data, groupData, size);
  dataSize = size;
}

// MCX.EXE 2.99.7.2601 @ 0x0074c4b0 ?ClearList@FIDPGroup@@SAXAAV?$FLinkedList@VFIDPGroup@@@@@Z (FIDPGroup::ClearList)
void FIDPGroup::ClearList(FLinkedList<FIDPGroup>& list) {
  const int32_t n = list.count;
  list.current = list.head;
  for (int32_t i = 0; i < n; ++i) {
    FIDPGroup* group = list.current->data;
    list.Del(group);
    if (group) delete group;
  }
  Assert(list.count == 0, 0, nullptr);
}
