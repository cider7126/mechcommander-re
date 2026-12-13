#pragma once
#include <cstddef>
#include <cstdint>

#include "Lib/win32file.h"

class FastFile;

enum FileMode { NOMODE = 0, READ = 1, CREATE = 2, MC_APPEND = 3, WRITE = 4, RDWRITE = 5 };
enum FileClass { BASEFILE = 0, FITINIFILE = 1, PACKETFILE = 2 };

constexpr int32_t FILE_NO_RAM = -0x4520fff3;
constexpr int32_t FILE_READ_PAST_EOF = -0x4520fff8;
constexpr int32_t FILE_SEEK_ERROR = -0x4520fff7;
constexpr int32_t FILE_WRITE_ERROR = -0x4520fff6;
constexpr int32_t FILE_TOO_MANY_CHILDREN = -0x4520fff1;
constexpr int32_t FILE_BAD_PARENT = -0x4520fff2;
constexpr int32_t FILE_PARENT_NOT_READ = -0x4520ffef;
constexpr int32_t FILE_NO_CHILD_RAM = -0x4520ffee;
constexpr uint32_t FILE_NOT_OPEN = 0xbadf0010;
constexpr uint32_t FILE_IS_CHILD = 0xbadf0011;

class File {
 public:
  static uint32_t lastError;     // 0x007d8f9c
  static int logFileTraffic;     // 0x007d8fa0

  char* fileName = nullptr;          // +0x04
  FileMode fileMode = NOMODE;        // +0x08
  win32::HANDLE handle = nullptr;    // +0x0c
  FastFile* fastFile = nullptr;      // +0x10
  int32_t fastFileHandle = 0;        // +0x14
  uint32_t length = 0;               // +0x18
  uint32_t logicalPosition = 0;      // +0x1c
  int32_t unknown20 = 0;             // +0x20
  uint32_t* childTable = nullptr;    // +0x24
  File** childList = nullptr;  // FIX (A): docs/fixes.md (File).
  int32_t numChildren = 0;           // +0x28
  int32_t maxChildren = 0;           // +0x2c
  File* parent = nullptr;            // +0x30
  uint32_t parentOffset = 0;         // +0x34
  uint32_t physicalLength = 0;       // +0x38
  int32_t inRAM = 0;                 // +0x44
  uint8_t* fileImage = nullptr;      // +0x48

  // MCX.EXE 2.99.7.2601 @ 0x006453a0 ??2File@@SAPAXI@Z (File::operator_new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006453d0 ??3File@@SAXPAX@Z (File::operator_delete)
  static void operator delete(void* p);
  int32_t makeChildTable(int32_t numChild);

  // MCX.EXE 2.99.7.2601 @ 0x00645400 ??0File@@QAE@XZ (File::File)
  File() = default;
  ~File();

  virtual int32_t open(File* parentFile, uint32_t fileSize, int32_t numChildren = 50);
  virtual int32_t open(const char* fname, FileMode mode = READ, int32_t numChildren = 50);
  virtual int32_t create(const char* fname);
  virtual void close();
  // MCX.EXE 2.99.7.2601 @ 0x00645440 ?getFileClass@File@@UAE?AW4FileClass@@XZ (File::getFileClass)
  virtual FileClass getFileClass() { return BASEFILE; }

  int32_t addChild(File* child);
  void removeChild(File* child);
  void deleteFile();

  int32_t seek(int32_t position, int32_t from = 0);
  void seekEnd();
  void skip(int32_t bytes);

  int32_t read(uint32_t position, uint8_t* buffer, int32_t len);
  int32_t read(uint8_t* buffer, int32_t len);
  uint8_t readByte();
  int16_t readWord();
  int16_t readShort();
  int32_t readLong();
  int32_t readString(uint8_t* buffer);
  int32_t readLine(uint8_t* buffer, int32_t maxLength);
  int32_t readLineEx(uint8_t* buffer, int32_t maxLength);

  int32_t write(uint32_t position, const uint8_t* buffer, int32_t len);
  int32_t write(const uint8_t* buffer, int32_t len);
  int32_t writeByte(uint8_t value);
  int32_t writeWord(int16_t value);
  int32_t writeShort(int16_t value);
  int32_t writeLong(int32_t value);
  int32_t writeFloat(float value);
  int32_t writeString(const char* text);
  int32_t writeLine(const char* text);

  int isOpen();
  int eof();
  char* getFilename();
  uint32_t getLength();
  uint32_t fileSize();
  uint32_t getNumLines();

 private:
  // FIX (bug): docs/fixes.md (File).
  size_t imageSize = 0;
  uint8_t imageAt(size_t at) const { return at < imageSize ? fileImage[at] : 0; }
  void imageCopy(uint8_t* to, size_t at, size_t n) const;
};

extern int32_t newPosition;  // 0x007d8fa8
extern File* fileTrafficLog;  // 0x007d8fa4
// MCX.EXE 2.99.7.2601 @ 0x006452f0 ?createTrafficLog@@YAXXZ (createTrafficLog)
void createTrafficLog();

// MCX.EXE 2.99.7.2601 @ 0x00645340 ?fileExists@@YAHPAD@Z (fileExists)
int fileExists(const char* fname);
// MCX.EXE 2.99.7.2601 @ 0x00645360 ?fileOpenAlready@@YAHPAD@Z (fileOpenAlready)
int fileOpenAlready(const char* fname);
