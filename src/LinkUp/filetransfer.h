#pragma once
#include <cstdint>

#include "LinkUp/linkedlist.h"
#include "Lib/win32file.h"

class FIDPMessage;

class FileTransferInfo {
 public:
  enum TransferType : int32_t { RECEIVE = 0, SEND = 1 };

  uint8_t* buffer = nullptr;       // +0x04
  FIDPMessage* message = nullptr;  // +0x08
  uint32_t transferId = 0;         // +0x0c
  win32::HANDLE file = nullptr;    // +0x10
  char* fileName = nullptr;        // +0x14
  char* directory = nullptr;       // +0x18
  uint32_t fileSize = 0;           // +0x1c
  uint32_t x20 = 0;                // +0x20
  void (*done)(const char* fileName, uintptr_t) = nullptr;  // +0x24

  FileTransferInfo(uint32_t messagePlayer, uint32_t toPlayer, const char* name, const char* folder, uint32_t size,
                   TransferType type);
  virtual ~FileTransferInfo();
  int32_t PrepareNextMessage();
  int32_t AddBytes(const void* bytes, int32_t count);
  uint8_t* CreateBeginTransferMessage(int32_t& size);
  static void ClearList(FLinkedList<FileTransferInfo>& list);
};
