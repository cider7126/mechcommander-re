// FIX (A): docs/fixes.md (FLinkedList::Del).
#include <cstdint>
#include <cstring>
#include <string>

#include "Lib/Heap.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/filetransfer.h"
#include "LinkUp/linkedlist.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "check.h"

TEST(linkup_del_on_an_empty_list) {
  FLinkedList<char> empty;
  char item = 0;
  empty.Del(&item);
  EXPECT(empty.head == nullptr && empty.tail == nullptr && empty.current == nullptr && empty.count == 0);
  FLinkedList<char> one;
  one.Add(&item);
  one.Del(&item);
  one.Del(&item);
  EXPECT(one.head == nullptr && one.tail == nullptr && one.count == 0);
}

// 0x0074d810, 0x0074d8c0
TEST(linkup_heap_made_once) {
  UserHeap* before = linkUpHeap;
  linkUpHeap = nullptr;
  InitLinkUpHeap();
  UserHeap* made = linkUpHeap;
  EXPECT(made != nullptr && made->mallocFatals == 1 && std::string(made->heapName) == "LinkUP");
  InitLinkUpHeap();
  EXPECT(linkUpHeap == made);
  DestroyLinkUpHeap();
  EXPECT(linkUpHeap == nullptr);
  DestroyLinkUpHeap();
  linkUpHeap = before;
}

// FIX (A): docs/fixes.md (FileTransferInfo).
TEST(linkup_transfer_without_folder_or_file) {
  UserHeap* before = linkUpHeap;
  linkUpHeap = nullptr;
  InitLinkUpHeap();
  const uint32_t left = linkUpHeap->totalCoreLeft();
  std::string home = "/nonexistent-mcg-home/";
  home.append(0x1f0, 'a');
  std::strncpy(HomeDirectory, home.c_str(), sizeof HomeDirectory - 1);
  auto* receive = new FileTransferInfo(1, 2, "x.dat", nullptr, 5, FileTransferInfo::RECEIVE);
  EXPECT(std::string(receive->directory) == "\\" && receive->file == nullptr);
  const char bytes[] = {1, 2, 0};
  EXPECT(receive->AddBytes(bytes, 3) == 1);
  delete receive;
  auto* send = new FileTransferInfo(1, 2, "missing.dat", "sub", 0, FileTransferInfo::SEND);
  EXPECT(send->file == nullptr && send->fileSize == 0xffffffffu);
  EXPECT(send->PrepareNextMessage() == 1 && send->message->dataSize == 9);
  delete send;
  EXPECT(linkUpHeap->totalCoreLeft() == left);
  DestroyLinkUpHeap();
  linkUpHeap = before;
  HomeDirectory[0] = 0;
}

// FIX (A): docs/fixes.md (DPSESSIONDESC2).
TEST(linkup_session_size_past_the_object) {
  DPSESSIONDESC2 d;
  d.dwSize = 0x1000;
  d.lpszSessionNameA = "game";
  FIDPSession session(d);
  EXPECT(session.desc.dwSize == 0x1000 && std::string(session.name) == "game" &&
         session.desc.lpszSessionNameA == session.name);
}
