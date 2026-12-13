#pragma once
#include <cstdint>

#include "Lib/win32file.h"

constexpr int32_t FASTFILE_NO_RAM = -0x4520fff3;
constexpr int32_t FASTFILE_BAD_INDEX = -0x4520fff0;
constexpr int32_t FASTFILE_READ_PAST_EOF = -0x4520fff8;
constexpr int32_t FASTFILE_SEEK_ERROR = -0x4520fff7;

#pragma pack(push, 1)
struct FastFileEntry {
  int32_t offset;    // +0x00
  int32_t size;      // +0x04
  int32_t realSize;  // +0x08
  char name[250];    // +0x0c
};
#pragma pack(pop)
static_assert(sizeof(FastFileEntry) == 0x106, "262-byte entries");

struct FastFileRecord {
  int32_t inUse;
  int32_t position;
  FastFileEntry* entry;  // +8
};

class FastFile {
 public:
  int32_t numFiles = 0;                  // +0x00
  FastFileRecord* files = nullptr;       // +0x04
  char* fileName = nullptr;              // +0x08
  win32::HANDLE handle = nullptr;        // +0x0c
  int32_t length = 0;                    // +0x10
  int32_t logicalPosition = 0;           // +0x14

  // MCX.EXE 2.99.7.2601 @ 0x00644d10 ??2FastFile@@SAPAXI@Z (FastFile::operator new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x00644d30 ??3FastFile@@SAXPAX@Z (FastFile::operator delete)
  static void operator delete(void* p) noexcept;

  // MCX.EXE 2.99.7.2601 @ 0x00644d50 ??0FastFile@@QAE@XZ (FastFile::FastFile)
  FastFile() = default;
  // MCX.EXE 2.99.7.2601 @ 0x00644d70 ??1FastFile@@QAE@XZ (FastFile::~FastFile): empty; close is called first.
  ~FastFile() = default;

  int32_t open(const char* fname);
  void close();
  int32_t openFast(const char* fname);
  void closeFast(int32_t index);
  int32_t seekFast(int32_t index, int32_t offset, int32_t from);
  int32_t readFast(int32_t index, void* buf, int32_t size);
  int32_t tellFast(int32_t index);
  int32_t sizeFast(int32_t index);
  int32_t lzSizeFast(int32_t index);

 private:
  FastFileRecord* record(int32_t index);
};

struct LZPacketState {
  uint32_t bufferSize = 512000;      // 0x0078dfb0
  uint8_t* buffer = nullptr;         // 0x007d8f98
};
extern LZPacketState lzPacket;

extern FastFile** fastFiles;  // 0x0080a854
extern int32_t numFastFiles;  // 0x0080a858
extern int32_t maxFastFiles;  // 0x0080a85c
extern int32_t ffLastError;   // 0x007d8f94

int FastFileInit(const char* fname);
void FastFileFini();
FastFile* FastFileFind(const char* fname);
