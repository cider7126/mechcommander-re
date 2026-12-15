#pragma once
#include <cstdint>

#include "Lib/File.h"
#include "Lib/Heap.h"

constexpr int32_t FIT_NO_BLOCK = -0x5260000;         // 0xfada0000
constexpr int32_t FIT_NO_MORE_BLOCKS = -0x525fffa;   // 0xfada0006
constexpr int32_t FIT_NOT_FOUND = -0x525fff7;        // 0xfada0009
constexpr int32_t FIT_SYNTAX = -0x525fff6;           // 0xfada000a no '=' (or '"'); a block name without ']'
constexpr int32_t FIT_TOO_FEW = -0x525fff5;          // 0xfada000b
constexpr int32_t FIT_END_OF_LINE = -0x525fff4;      // 0xfada000c
constexpr int32_t FIT_TOO_LONG = -0x525fffd;         // 0xfada0003
constexpr int32_t FIT_NOT_FIT = -0x525fffc;          // 0xfada0004
constexpr int32_t FIT_NO_RAM = -0x525fffb;
constexpr int32_t FIT_TOO_MANY_BLOCKS = -0x525fff9;
constexpr int32_t FIT_BLOCK_COUNT = -0x525fff8;
constexpr int32_t FIT_COUNT_TOO_LONG = -0x525fff2;   // 0xfada000e
constexpr int32_t FIT_TOO_MANY = -0x525fff3;         // 0xfada000d

extern const char* fitIniHeader;  // 0x0078e328
extern const char* fitIniFooter;  // 0x0078e330

class FitIniFile : public File {
 public:
  static void* operator new(size_t size) noexcept { return fileObjectNew(size, 0x60); }
  struct Block {
    char name[0x34];
    uint32_t offset;  // +0x34
  };
  static_assert(sizeof(Block) == 0x38, "56-byte blocks");

  int32_t totalBlocks = 0;      // +0x4c
  Block* fileBlocks = nullptr;  // +0x50
  Block* currentBlockId = nullptr;  // +0x54
  uint32_t currentBlockOffset = 0;  // +0x58
  uint32_t currentBlockSize = 0;    // +0x5c

  // MCX.EXE 2.99.7.2601 @ 0x00649090 ??0FitIniFile@@QAE@XZ (FitIniFile::FitIniFile)
  FitIniFile() = default;
  ~FitIniFile();


  int32_t open(File* parentFile, uint32_t fileSize, int32_t numChildren = 50) override;
  int32_t open(const char* fname, FileMode mode = READ, int32_t numChildren = 50) override;
  int32_t create(const char* fname) override;
  void close() override;
  // MCX.EXE 2.99.7.2601 @ 0x006490c0 ?getFileClass@FitIniFile@@UAE?AW4FileClass@@XZ (FitIniFile::getFileClass)
  FileClass getFileClass() override { return FITINIFILE; }

  int32_t seekBlock(const char* blockId);

  int32_t readIdFloat(const char* varName, float& value);
  int32_t readIdLong(const char* varName, int32_t& value);
  int32_t readIdBoolean(const char* varName, int32_t& value);
  int32_t readIdShort(const char* varName, int16_t& value);
  int32_t readIdChar(const char* varName, char& value);
  int32_t readIdULong(const char* varName, uint32_t& value);
  int32_t readIdUShort(const char* varName, uint16_t& value);
  int32_t readIdUChar(const char* varName, uint8_t& value);
  int32_t readIdString(const char* varName, char* result, uint32_t bufferSize);
  int32_t getIdStringLength(const char* varName);

  int32_t readIdFloatArray(const char* varName, float* result, uint32_t numElements);
  int32_t readIdLongArray(const char* varName, int32_t* result, uint32_t numElements);
  int32_t readIdULongArray(const char* varName, uint32_t* result, uint32_t numElements);
  int32_t readIdShortArray(const char* varName, int16_t* result, uint32_t numElements);
  int32_t readIdUShortArray(const char* varName, uint16_t* result, uint32_t numElements);
  int32_t readIdCharArray(const char* varName, char* result, uint32_t numElements);
  int32_t readIdUCharArray(const char* varName, uint8_t* result, uint32_t numElements);
  uint32_t getIdFloatArrayElements(const char* varName);
  uint32_t getIdLongArrayElements(const char* varName);
  uint32_t getIdULongArrayElements(const char* varName);
  uint32_t getIdShortArrayElements(const char* varName);
  uint32_t getIdUShortArrayElements(const char* varName);
  uint32_t getIdCharArrayElements(const char* varName);
  uint32_t getIdUCharArrayElements(const char* varName);

  int32_t writeBlock(const char* blockId);
  int32_t writeIdFloat(const char* varName, float value);
  int32_t writeIdBoolean(const char* varName, int32_t value);
  int32_t writeIdLong(const char* varName, int32_t value);
  int32_t writeIdShort(const char* varName, int16_t value);
  int32_t writeIdChar(const char* varName, char value);
  int32_t writeIdULong(const char* varName, uint32_t value);
  int32_t writeIdUShort(const char* varName, uint16_t value);
  int32_t writeIdUChar(const char* varName, uint8_t value);
  int32_t writeIdString(const char* varName, const char* value);
  int32_t writeIdUShortArray(const char* varName, const uint16_t* values, uint32_t count);
  int32_t writeIdLongArray(const char* varName, const int32_t* values, uint32_t count);
  int32_t writeIdFloatArray(const char* varName, const float* values, uint32_t count);
  int32_t writeIdUCharArray(const char* varName, const uint8_t* values, uint32_t count);

  int32_t findNextBlockStart(char* line = nullptr, uint32_t lineLen = 0);
  int32_t countBlocks();
  int32_t getNextWord(char*& line, char* buffer, uint32_t bufLen);
  int32_t afterOpen();
  void atClose();
  double textToFloat(char* num);
  int32_t textToLong(char* num);
  int16_t textToShort(char* num);
  char textToChar(char* num);
  uint32_t textToULong(char* num);
  uint16_t textToUShort(char* num);
  uint8_t textToUChar(char* num);
  int32_t booleanToLong(char* num);
  // MCX.EXE 2.99.7.2601 @ 0x00649b50 ?mathToFloat@FitIniFile@@IAEMPAD@Z (FitIniFile::mathToFloat)
  float mathToFloat(char*) { return 0.0f; }
  // MCX.EXE 2.99.7.2601 @ 0x00649b60 ?mathToLong@FitIniFile@@IAEJPAD@Z (FitIniFile::mathToLong)
  int32_t mathToLong(char*) { return 0; }
  // MCX.EXE 2.99.7.2601 @ 0x00649b70 ?mathToULong@FitIniFile@@IAEKPAD@Z (FitIniFile::mathToULong)
  uint32_t mathToULong(char*) { return 0; }
  // MCX.EXE 2.99.7.2601 @ 0x00649b80 ?mathToShort@FitIniFile@@IAEFPAD@Z (FitIniFile::mathToShort)
  int16_t mathToShort(char*) { return 0; }
  // MCX.EXE 2.99.7.2601 @ 0x00649b90 ?mathToUShort@FitIniFile@@IAEGPAD@Z (FitIniFile::mathToUShort)
  uint16_t mathToUShort(char*) { return 0; }
  // MCX.EXE 2.99.7.2601 @ 0x00649ba0 ?mathToChar@FitIniFile@@IAEDPAD@Z (FitIniFile::mathToChar)
  char mathToChar(char*) { return 0; }
  // MCX.EXE 2.99.7.2601 @ 0x00649bb0 ?mathToUChar@FitIniFile@@IAEEPAD@Z (FitIniFile::mathToUChar)
  uint8_t mathToUChar(char*) { return 0; }
  int32_t floatToText(char* result, float num, uint32_t bufLen);
  int32_t longToTextDec(char* result, int32_t num, uint32_t bufLen);
  int32_t longToTextHex(char* result, int32_t num, uint32_t bufLen);
  int32_t shortToTextDec(char* result, int16_t num, uint32_t bufLen);
  int32_t shortToTextHex(char* result, int16_t num, uint32_t bufLen);
  int32_t byteToTextDec(char* result, uint8_t num, uint32_t bufLen);
  int32_t byteToTextHex(char* result, uint8_t num, uint32_t bufLen);
  int32_t copyString(char* dest, char* src, uint32_t bufLen);

 private:
  size_t tableBytes = 0;  // FIX (bug): docs/fixes.md (FitIniFile::afterOpen).
  template <typename T, typename Text>
  int32_t readId(const char* prefix, const char* varName, T& value, Text convert);
  bool findKey(const char* prefix, const char* varName, char* line);
  template <typename T, typename Text>
  int32_t readArray(const char* prefix, const char* varName, T* result, uint32_t numElements, Text convert);
  uint32_t arrayElements(const char* prefix, const char* varName);
  int32_t writeText(const char* text);
};
