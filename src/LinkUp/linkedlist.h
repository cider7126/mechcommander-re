#pragma once
#include <cstdint>

class FIDPMessage;

template <class T>
class FLink {
 public:
  FLink* next = nullptr;  // +0x04
  T* data = nullptr;      // +0x08

  explicit FLink(T* item) : data(item) {}
  // 0x0074bc90, 0x0074bcd0, 0x00700790, 0x007573d0, 0x00757410, 0x00757450, 0x00757490, 0x007574d0
  virtual ~FLink() { next = nullptr; }
};

template <class T>
class FLinkedList {
 public:
  FLink<T>* tail = nullptr;     // +0x00
  FLink<T>* current = nullptr;  // +0x04
  int32_t count = 0;            // +0x08
  FLink<T>* head = nullptr;     // +0x0c

  // MCX.EXE 2.99.7.2601 @ 0x0074a420 ?Head@?$FLinkedList@VFIDPNetworkProtocol@@@@QAEPAVFIDPNetworkProtocol@@XZ (FLinkedList<FIDPNetworkProtocol>::Head)
  T* Head() {
    current = head;
    return head ? head->data : nullptr;
  }
  // MCX.EXE 2.99.7.2601 @ 0x0074a450 ?Size@?$FLinkedList@VFIDPNetworkProtocol@@@@QAEHXZ (FLinkedList<FIDPNetworkProtocol>::Size)
  int32_t Size() { return count; }
  // MCX.EXE 2.99.7.2601 @ 0x0074a470 ?ReadAndNext@?$FLinkedList@VFIDPNetworkProtocol@@@@QAEPAVFIDPNetworkProtocol@@XZ (FLinkedList<FIDPNetworkProtocol>::ReadAndNext)
  T* ReadAndNext() {
    FLink<T>* at = current;
    if (!at) return nullptr;
    current = current->next;
    return at->data;
  }
  // inline in 0x0074af50, 0x0074b720
  void Add(T* item) {
    auto* link = new FLink<T>(item);
    if (!head) {
      head = link;
      tail = link;
    } else {
      tail->next = link;
      tail = link;
    }
    link->next = nullptr;
    ++count;
  }
  // MCX.EXE 2.99.7.2601 @ 0x00756e50 ?Del@?$FLinkedList@VFIDPPlayer@@@@QAEXPAVFIDPPlayer@@@Z (FLinkedList<FIDPPlayer>::Del)
  // MCX.EXE 2.99.7.2601 @ 0x00756fb0 ?Del@?$FLinkedList@VFIDPGroup@@@@QAEXPAVFIDPGroup@@@Z (FLinkedList<FIDPGroup>::Del)
  // MCX.EXE 2.99.7.2601 @ 0x00757110 ?Del@?$FLinkedList@VFileTransferInfo@@@@QAEXPAVFileTransferInfo@@@Z (FLinkedList<FileTransferInfo>::Del)
  // MCX.EXE 2.99.7.2601 @ 0x00757270 ?Del@?$FLinkedList@VFIDPNetworkProtocol@@@@QAEXPAVFIDPNetworkProtocol@@@Z (FLinkedList<FIDPNetworkProtocol>::Del)
  // MCX.EXE 2.99.7.2601 @ 0x007006f0 ?Del@?$FLinkedList@D@@QAEXPAD@Z (FLinkedList<char>::Del)
  // inline in 0x0074ab40, 0x0074b110, 0x0074b7f0, 0x0074ba00
  void Del(T* item) {
    FLink<T>* at = head;
    if (!at) return;  // FIX (A): docs/fixes.md (FLinkedList::Del).
    if (at->data == item) {
      --count;
      head = at->next;
      if (tail == at) {
        tail = head;
        current = head;
      } else if (current == at) {
        current = at->next;
      }
      delete at;
      return;
    }
    for (; at->next; at = at->next) {
      if (at->next->data == item) {
        --count;
        FLink<T>* gone = at->next;
        if (tail == gone) {
          tail = at;
          current = head;
        } else if (current == gone) {
          current = gone->next;
        }
        at->next = gone->next;
        delete gone;
        return;
      }
    }
  }
};

class FIDPMsgLink {
 public:
  FIDPMsgLink* next = nullptr;      // +0x04
  FIDPMessage* message = nullptr;   // +0x08

  explicit FIDPMsgLink(FIDPMessage* m) : message(m) {}
  // 0x0074ce90
  virtual ~FIDPMsgLink() { next = nullptr; }
};

class FIDPMsgList {
 public:
  FIDPMsgLink* tail = nullptr;  // +0x00
  int32_t count = 0;            // +0x04
  FIDPMsgLink* head = nullptr;  // +0x08

  // MCX.EXE 2.99.7.2601 @ 0x0074cdd0 ??0FIDPMsgList@@QAE@XZ (FIDPMsgList::FIDPMsgList)
  FIDPMsgList() = default;
  ~FIDPMsgList();
  void Add(FIDPMessage* message);
  void TossHead();
  FIDPMessage* Head();
  int32_t Size();
  void Clear();
};

void ClearList(FIDPMsgList* list);
