#include "LinkUp/linkedlist.h"

#include <cstdio>

#include "Lib/aError.h"

// MCX.EXE 2.99.7.2601 @ 0x0074cde0 ??1FIDPMsgList@@QAE@XZ (FIDPMsgList::~FIDPMsgList)
FIDPMsgList::~FIDPMsgList() {
  while (head) TossHead();
}

// MCX.EXE 2.99.7.2601 @ 0x0074ce00 ?Add@FIDPMsgList@@QAEXPAVFIDPMessage@@@Z (FIDPMsgList::Add)
void FIDPMsgList::Add(FIDPMessage* message) {
  Assert(message != nullptr, uint32_t(reinterpret_cast<uintptr_t>(message)), " Tried to add a NULL Message to the list ");
  auto* link = new FIDPMsgLink(message);
  Assert(link != nullptr, uint32_t(reinterpret_cast<uintptr_t>(link)), " Tried to add a NULL link to the list ");
  if (!head) head = link;
  else tail->next = link;
  tail = link;
  link->next = nullptr;
  ++count;
  Size();
}

// MCX.EXE 2.99.7.2601 @ 0x0074cec0 ?TossHead@FIDPMsgList@@QAEXXZ (FIDPMsgList::TossHead)
void FIDPMsgList::TossHead() {
  FIDPMsgLink* at = head;
  if (!at) return;
  head = at->next;
  delete at;
  --count;
  Size();
}

// MCX.EXE 2.99.7.2601 @ 0x0074cef0 ?Head@FIDPMsgList@@QAEPAVFIDPMessage@@XZ (FIDPMsgList::Head)
FIDPMessage* FIDPMsgList::Head() { return head ? head->message : nullptr; }

// MCX.EXE 2.99.7.2601 @ 0x0074cf00 ?Size@FIDPMsgList@@QAEHXZ (FIDPMsgList::Size)
int32_t FIDPMsgList::Size() {
  uint32_t links = 0;
  for (FIDPMsgLink* at = head; at; at = at->next) ++links;
  if (links != uint32_t(count)) {
    char text[1024];
    std::snprintf(text, sizeof text, "Msg List Trashed:  Cnt: %d  Size: %d", int32_t(links), count);
    Fatal(links, text);
  }
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x0074cf50 ?Clear@FIDPMsgList@@QAEXXZ (FIDPMsgList::Clear)
void FIDPMsgList::Clear() {
  while (head) TossHead();
}

// MCX.EXE 2.99.7.2601 @ 0x0074d4f0 ?ClearList@@YAXPAVFIDPMsgList@@@Z (ClearList)
void ClearList(FIDPMsgList* list) {
  list->Size();
  list->Clear();
}
