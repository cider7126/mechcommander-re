#include "LinkUp/filetransfer.h"

#include <cstdio>
#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/linkup.h"

// MCX.EXE 2.99.7.2601 @ 0x0074c6b0 ??0FileTransferInfo@@QAE@KKPAD0KW4TransferType@0@@Z (FileTransferInfo::FileTransferInfo)
FileTransferInfo::FileTransferInfo(uint32_t messagePlayer, uint32_t toPlayer, const char* name, const char* folder,
                                   uint32_t size, TransferType type) {
  const size_t folderLength = folder ? std::strlen(folder) : 0;  // FIX (A): docs/fixes.md (FileTransferInfo).
  fileName = static_cast<char*>(linkUpHeap->malloc(uint32_t(std::strlen(name) + 1)));
  std::strcpy(fileName, name);
  if (!folder) {
    directory = static_cast<char*>(linkUpHeap->malloc(2));
    std::strcpy(directory, "\\");
  } else {
    directory = static_cast<char*>(linkUpHeap->malloc(uint32_t(folderLength + 2)));
    std::strcpy(directory, folder);
    if (directory[folderLength - 1] != '\\') std::strcat(directory, "\\");
  }
  char path[512];
  std::snprintf(path, sizeof path, "%s\\%s%s", HomeDirectory, directory, name);  // FIX (A): docs/fixes.md (FileTransferInfo).
  if (type == RECEIVE) {
    file = win32::CreateFileA(path, win32::GENERIC_WRITE, win32::CREATE_ALWAYS);  // FIX (A): docs/fixes.md (FileTransferInfo).
    fileSize = size;
  } else {
    file = win32::CreateFileA(path, win32::GENERIC_READ, win32::OPEN_EXISTING);  // FIX (A): docs/fixes.md (FileTransferInfo).
    fileSize = file ? win32::GetFileSize(file) : 0xffffffffu;
  }
  message = new FIDPMessage(messagePlayer, 0x200);
  message->playerId = toPlayer;
  done = nullptr;
  buffer = static_cast<uint8_t*>(linkUpHeap->malloc(600));
}

// MCX.EXE 2.99.7.2601 @ 0x0074c940 ??1FileTransferInfo@@UAE@XZ (FileTransferInfo::~FileTransferInfo)
FileTransferInfo::~FileTransferInfo() {
  linkUpHeap->free(buffer);
  if (message) delete message;
  win32::CloseHandle(file);  // FIX (A): docs/fixes.md (FileTransferInfo).
  linkUpHeap->free(directory);
  linkUpHeap->free(fileName);
}

// MCX.EXE 2.99.7.2601 @ 0x0074c9d0 ?PrepareNextMessage@FileTransferInfo@@QAEHXZ (FileTransferInfo::PrepareNextMessage)
int32_t FileTransferInfo::PrepareNextMessage() {
  uint8_t* header = message->buffer;
  for (int32_t i = 0; i < 6; ++i) header[i + 2] = 0;
  uint16_t kind = 0;
  kind |= 0x1000;
  kind &= 0xfc00;
  kind |= 8;
  std::memcpy(header, &kind, 2);
  header[8] = 0;
  uint32_t read = 0;
  win32::ReadFile(file, header + 9, 100, &read);  // FIX (A): docs/fixes.md (FileTransferInfo).
  message->dataSize = read + 9;
  return header[read + 8] == 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074caa0 ?AddBytes@FileTransferInfo@@QAEHPAXH@Z (FileTransferInfo::AddBytes)
int32_t FileTransferInfo::AddBytes(const void* bytes, int32_t count) {
  uint32_t written = 0;
  win32::WriteFile(file, bytes, uint32_t(count), &written);  // FIX (A): docs/fixes.md (FileTransferInfo).
  return static_cast<const char*>(bytes)[count - 1] == 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0074caf0 ?CreateBeginTransferMessage@FileTransferInfo@@QAEPAVFIBeginFileTransferMessage@@AAH@Z (FileTransferInfo::CreateBeginTransferMessage)
uint8_t* FileTransferInfo::CreateBeginTransferMessage(int32_t& size) {
  const uint32_t length = uint32_t(std::strlen(fileName) + 0xb + std::strlen(directory));
  auto* begin = static_cast<uint8_t*>(linkUpHeap->malloc(length));
  uint16_t kind = 0;
  kind &= 0xfc00;
  kind |= 7;
  std::memcpy(begin, &kind, 2);
  uint32_t bytes = 0;
  std::memcpy(begin + 2, &bytes, 4);
  begin[6] = 0;
  char* text = reinterpret_cast<char*>(begin + 7);
  if (directory[0] == '\\') std::snprintf(text, length - 7, "%s%s", fileName, directory);
  else std::snprintf(text, length - 7, "%s\\%s", fileName, directory);
  begin[6] = uint8_t(transferId);
  std::memcpy(begin + 2, &fileSize, 4);
  size = int32_t(length);
  return begin;
}

// MCX.EXE 2.99.7.2601 @ 0x0074cbf0 ?ClearList@FileTransferInfo@@SAXAAV?$FLinkedList@VFileTransferInfo@@@@@Z (FileTransferInfo::ClearList)
void FileTransferInfo::ClearList(FLinkedList<FileTransferInfo>& list) {
  const int32_t n = list.count;
  list.current = list.head;
  for (int32_t i = 0; i < n; ++i) {
    FileTransferInfo* info = list.current->data;
    list.Del(info);
    if (info) delete info;
  }
  Assert(list.count == 0, 0, nullptr);
}
