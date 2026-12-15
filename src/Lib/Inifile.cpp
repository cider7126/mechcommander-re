#include "Lib/Inifile.h"

#include "crt/atol.h"
#include "crt/fixed.h"
#include "crt/x87cmp.h"

#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

const char* fitIniHeader = "FITini";
const char* fitIniFooter = "FITend";

namespace {

// FIX (A): docs/fixes.md (crtAtol).
bool crtIsAlpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool crtIsAlnum(int c) { return crtIsAlpha(c) || crtIsDigit(c); }
int crtToUpper(int c) { return c >= 'a' && c <= 'z' ? c - 0x20 : c; }

int crtLower(char c) {
  int u = static_cast<unsigned char>(c);
  return u >= 'A' && u <= 'Z' ? u + 0x20 : u;
}

int crtStrnicmp(const char* a, const char* b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    int x = crtLower(a[i]), y = crtLower(b[i]);
    if (x != y) return x - y;
    if (!x) return 0;
  }
  return 0;
}

uint32_t hexValue(char* s) {
  int32_t len = int32_t(std::strlen(s));
  for (int32_t i = 0; i <= len - 1; i++) {
    int c = static_cast<unsigned char>(s[i]);
    if (!crtIsAlnum(c) || (crtIsAlpha(c) && crtToUpper(c) > 'F')) {
      s[i] = 0;
      break;
    }
  }
  uint32_t value = 0;
  uint8_t shift = 0;
  for (int32_t i = int32_t(std::strlen(s)) - 1; i >= 0; i--, shift += 4) {
    int u = crtToUpper(static_cast<unsigned char>(s[i]));
    if (u >= 'A' && u <= 'F') value += uint32_t(u - 0x37) << (shift & 31);
    else if (u >= '0' && u <= '9') value += uint32_t(u - 0x30) << (shift & 31);
    else return 0;
  }
  return value;
}

uint32_t numberValue(char* num) {
  char* hex = std::strstr(num, "0x");
  return hex ? hexValue(hex + 2) : uint32_t(crtAtol(num));
}

}

// MCX.EXE 2.99.7.2601 @ 0x006490d0 ??1FitIniFile@@QAE@XZ (FitIniFile::~FitIniFile)
FitIniFile::~FitIniFile() { FitIniFile::close(); }

// MCX.EXE 2.99.7.2601 @ 0x006490f0 ?findNextBlockStart@FitIniFile@@IAEJPADK@Z (FitIniFile::findNextBlockStart)
int32_t FitIniFile::findNextBlockStart(char* line, uint32_t lineLen) {
  uint8_t own[256];
  uint8_t* text;
  do {
    if (!line) {
      readLine(own, 0xfe);
      text = own;
    } else {
      readLine(reinterpret_cast<uint8_t*>(line), int32_t(lineLen));
      text = reinterpret_cast<uint8_t*>(line);
    }
  } while (!eof() && *text != '[');
  return eof() ? FIT_NO_MORE_BLOCKS : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00649160 ?countBlocks@FitIniFile@@IAEJXZ (FitIniFile::countBlocks)
int32_t FitIniFile::countBlocks() {
  int32_t count = 0;
  uint32_t at = logicalPosition;
  while (findNextBlockStart() != FIT_NO_MORE_BLOCKS) count++;
  seek(int32_t(at), 0);
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x006491a0 ?getNextWord@FitIniFile@@IAEJAAPADPADK@Z (FitIniFile::getNextWord)
int32_t FitIniFile::getNextWord(char*& line, char* buffer, uint32_t bufLen) {
  if (*line == 0 || *line == '/') return FIT_END_OF_LINE;
  do {
    char c = *line;
    if (c != ' ' && c != '\t' && c != ',') break;
    line++;
  } while (*line != 0);
  char* start = line;
  if (*start == 0 || *start == '/') return FIT_END_OF_LINE;
  uint32_t count = 0;
  do {
    char c = *line;
    if (c == ' ' || c == '\t' || c == ',') break;
    line++;
    count++;
  } while (*line != 0);
  if (bufLen < count) return FIT_TOO_LONG;
  std::strncpy(buffer, start, count);
  buffer[count] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00649250 ?afterOpen@FitIniFile@@IAEJXZ (FitIniFile::afterOpen)
int32_t FitIniFile::afterOpen() {
  char line[256] = {};
  if (fileMode == CREATE && !parent) {
    std::snprintf(line, sizeof line, "%s \r\n", fitIniHeader);
    write(reinterpret_cast<const uint8_t*>(line), int32_t(std::strlen(line)));
    totalBlocks = 0;
    return 0;
  }
  char header[12] = {};
  readLine(reinterpret_cast<uint8_t*>(header), 0xb);
  if (!std::strstr(header, fitIniHeader)) return FIT_NOT_FIT;
  totalBlocks = countBlocks();
  tableBytes = size_t(uint32_t(totalBlocks)) * sizeof(Block);
  fileBlocks = static_cast<Block*>(systemHeapMalloc(uint32_t(tableBytes)));
  if (!fileBlocks) return FIT_NO_RAM;
  std::memset(fileBlocks, 0, tableBytes & ~size_t(3));
  uint8_t* table = reinterpret_cast<uint8_t*>(fileBlocks);
  int32_t found = 0;
  size_t entry = 0;
  while (findNextBlockStart(line, 0xfe) != FIT_NO_MORE_BLOCKS) {
    if (found == totalBlocks) return FIT_TOO_MANY_BLOCKS;
    int32_t i = 1;
    uint8_t c = uint8_t(line[1]);
    while (c != ']' && c != '\n') {
      if (i + 1 >= int32_t(sizeof line)) return FIT_SYNTAX;  // FIX (bug): docs/fixes.md (FitIniFile::afterOpen).
      if (entry + size_t(i) - 1 < tableBytes) table[entry + size_t(i) - 1] = c;  // FIX (bug): docs/fixes.md (FitIniFile::afterOpen).
      c = uint8_t(line[i + 1]);
      i++;
    }
    if (line[i] == '\n') return FIT_SYNTAX;
    if (entry + size_t(i) - 1 < tableBytes) table[entry + size_t(i) - 1] = 0;
    std::memcpy(table + entry + 0x34, &logicalPosition, 4);
    found++;
    entry += sizeof(Block);
  }
  if (found != totalBlocks) return FIT_BLOCK_COUNT;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00649400 ?atClose@FitIniFile@@IAEXXZ (FitIniFile::atClose)
void FitIniFile::atClose() {
  if (fileMode == CREATE) {
    seek(0, 2);
    char line[200];
    std::snprintf(line, sizeof line, "%s \r\n", fitIniFooter);
    write(reinterpret_cast<const uint8_t*>(line), int32_t(std::strlen(line)));
  }
  systemHeapFree(fileBlocks);
  fileBlocks = nullptr;
  tableBytes = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00649490 ?textToFloat@FitIniFile@@IAEMPAD@Z (FitIniFile::textToFloat)
double FitIniFile::textToFloat(char* num) { return crtAtof(num); }  // 0x0064949f: atof's st0, not rounded to float

// MCX.EXE 2.99.7.2601 @ 0x006494b0 ?textToLong@FitIniFile@@IAEJPAD@Z (FitIniFile::textToLong)
int32_t FitIniFile::textToLong(char* num) { return int32_t(numberValue(num)); }
// MCX.EXE 2.99.7.2601 @ 0x006495d0 ?textToShort@FitIniFile@@IAEFPAD@Z (FitIniFile::textToShort)
int16_t FitIniFile::textToShort(char* num) { return int16_t(numberValue(num)); }
// MCX.EXE 2.99.7.2601 @ 0x006496e0 ?textToChar@FitIniFile@@IAEDPAD@Z (FitIniFile::textToChar)
char FitIniFile::textToChar(char* num) { return char(numberValue(num)); }
// MCX.EXE 2.99.7.2601 @ 0x006497d0 ?textToULong@FitIniFile@@IAEKPAD@Z (FitIniFile::textToULong)
uint32_t FitIniFile::textToULong(char* num) { return numberValue(num); }
// MCX.EXE 2.99.7.2601 @ 0x006498f0 ?textToUShort@FitIniFile@@IAEGPAD@Z (FitIniFile::textToUShort)
uint16_t FitIniFile::textToUShort(char* num) { return uint16_t(numberValue(num)); }
// MCX.EXE 2.99.7.2601 @ 0x00649a00 ?textToUChar@FitIniFile@@IAEEPAD@Z (FitIniFile::textToUChar)
uint8_t FitIniFile::textToUChar(char* num) { return uint8_t(numberValue(num)); }

// MCX.EXE 2.99.7.2601 @ 0x00649af0 ?booleanToLong@FitIniFile@@IAEJPAD@Z (FitIniFile::booleanToLong)
int32_t FitIniFile::booleanToLong(char* num) {
  int8_t i = 0;
  while (num[i] != 0 && crtIsSpace(static_cast<unsigned char>(num[i]))) i++;
  if (crtToUpper(static_cast<unsigned char>(num[i])) != 'T') return textToLong(num);
  return 1;
}

namespace {
int32_t toText(char* result, uint32_t bufLen, const char* text) {
  uint32_t len = uint32_t(std::strlen(text));
  if (bufLen <= len) return FIT_TOO_LONG;
  std::strncpy(result, text, len);
  result[len] = 0;
  return 0;
}
}

// MCX.EXE 2.99.7.2601 @ 0x00649bc0 ?floatToText@FitIniFile@@IAEJPADMK@Z (FitIniFile::floatToText)
int32_t FitIniFile::floatToText(char* result, float num, uint32_t bufLen) {
  char text[252];
  std::snprintf(text, sizeof text, "%s4", crtFixed(num, 6).c_str());
  return toText(result, bufLen, text);
}
// MCX.EXE 2.99.7.2601 @ 0x00649c30 ?longToTextDec@FitIniFile@@IAEJPADJK@Z (FitIniFile::longToTextDec)
int32_t FitIniFile::longToTextDec(char* result, int32_t num, uint32_t bufLen) {
  char text[252];
  std::snprintf(text, sizeof text, "%d", num);
  return toText(result, bufLen, text);
}
// MCX.EXE 2.99.7.2601 @ 0x00649ca0 ?longToTextHex@FitIniFile@@IAEJPADJK@Z (FitIniFile::longToTextHex)
int32_t FitIniFile::longToTextHex(char* result, int32_t num, uint32_t bufLen) {
  char text[252];
  std::snprintf(text, sizeof text, "0x%x", uint32_t(num));
  return toText(result, bufLen, text);
}
// MCX.EXE 2.99.7.2601 @ 0x00649d10 ?shortToTextDec@FitIniFile@@IAEJPADFK@Z (FitIniFile::shortToTextDec)
int32_t FitIniFile::shortToTextDec(char* result, int16_t num, uint32_t bufLen) {
  char text[252];
  std::snprintf(text, sizeof text, "%d", int(num));
  return toText(result, bufLen, text);
}
// MCX.EXE 2.99.7.2601 @ 0x00649d80 ?shortToTextHex@FitIniFile@@IAEJPADFK@Z (FitIniFile::shortToTextHex)
int32_t FitIniFile::shortToTextHex(char* result, int16_t num, uint32_t bufLen) {
  char text[252];
  std::snprintf(text, sizeof text, "0x%x", uint32_t(int32_t(num)));
  return toText(result, bufLen, text);
}
// MCX.EXE 2.99.7.2601 @ 0x00649df0 ?byteToTextDec@FitIniFile@@IAEJPADEK@Z (FitIniFile::byteToTextDec)
int32_t FitIniFile::byteToTextDec(char* result, uint8_t num, uint32_t bufLen) {
  char text[252];
  std::snprintf(text, sizeof text, "%d", int(num));
  return toText(result, bufLen, text);
}
// MCX.EXE 2.99.7.2601 @ 0x00649e60 ?byteToTextHex@FitIniFile@@IAEJPADEK@Z (FitIniFile::byteToTextHex)
int32_t FitIniFile::byteToTextHex(char* result, uint8_t num, uint32_t bufLen) {
  char text[252];
  std::snprintf(text, sizeof text, "0x%x", unsigned(num));
  return toText(result, bufLen, text);
}

// MCX.EXE 2.99.7.2601 @ 0x00649ed0 ?open@FitIniFile@@UAEJPADW4FileMode@@J@Z (FitIniFile::open)
int32_t FitIniFile::open(const char* fname, FileMode mode, int32_t numChild) {
  int32_t result = File::open(fname, mode, numChild);
  if (result != 0) return result;
  seek(0, 0);
  return afterOpen();
}

// MCX.EXE 2.99.7.2601 @ 0x00649f10 ?open@FitIniFile@@UAEJPAVFile@@KJ@Z (FitIniFile::open, a child)
int32_t FitIniFile::open(File* parentFile, uint32_t size, int32_t) {
  int32_t result = File::open(parentFile, size, -1);
  return result == 0 ? afterOpen() : result;
}

// MCX.EXE 2.99.7.2601 @ 0x00649f40 ?create@FitIniFile@@UAEJPAD@Z (FitIniFile::create)
int32_t FitIniFile::create(const char* fname) { return File::create(fname); }

// MCX.EXE 2.99.7.2601 @ 0x00649f50 ?close@FitIniFile@@UAEXXZ (FitIniFile::close)
void FitIniFile::close() {
  atClose();
  File::close();
}

// MCX.EXE 2.99.7.2601 @ 0x00649f70 ?seekBlock@FitIniFile@@QAEJPAD@Z (FitIniFile::seekBlock)
int32_t FitIniFile::seekBlock(const char* blockId) {
  uint32_t i = 0;
  if (totalBlocks != 0) {
    for (; i < uint32_t(totalBlocks); i++)
      if (std::strcmp(fileBlocks[i].name, blockId) == 0) break;
  }
  if (i == uint32_t(totalBlocks)) return FIT_NO_BLOCK;
  seek(int32_t(fileBlocks[i].offset), 0);
  currentBlockId = &fileBlocks[i];
  currentBlockOffset = fileBlocks[i].offset;
  if (i + 1 != uint32_t(totalBlocks)) currentBlockSize = fileBlocks[i + 1].offset - currentBlockOffset;
  else currentBlockSize = getLength() - currentBlockOffset;
  return 0;
}

bool FitIniFile::findKey(const char* prefix, const char* varName, char* line) {
  seek(int32_t(currentBlockOffset), 0);
  uint32_t end = currentBlockSize + currentBlockOffset;
  char key[256];
  std::snprintf(key, sizeof key, "%s %s", prefix, varName);
  size_t len = std::strlen(key);
  do {
    readLine(reinterpret_cast<uint8_t*>(line), 0xfe);
    if (crtStrnicmp(line, key, len) == 0) {
      char* p = line + len;
      while (crtIsSpace(static_cast<unsigned char>(*p))) p++;
      if (*p == '=') break;
    }
  } while (logicalPosition < end);
  return logicalPosition < end;
}

template <typename T, typename Text>
int32_t FitIniFile::readId(const char* prefix, const char* varName, T& value, Text convert) {
  char line[256] = {};
  if (!findKey(prefix, varName, line)) {
    value = 0;
    return FIT_NOT_FOUND;
  }
  char* eq = std::strstr(line, "=");
  if (!eq) return FIT_SYNTAX;
  const auto v = convert(eq + 1);
  value = T(v);
  if (x87Equal(double(v), 0.0)) value = 0;  // 0x0064a157: the unrounded value, C3
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064a050 ?readIdFloat@FitIniFile@@QAEJPADAAM@Z (FitIniFile::readIdFloat)
int32_t FitIniFile::readIdFloat(const char* varName, float& value) {
  return readId("f", varName, value, [&](char* t) { return textToFloat(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064a190 ?readIdLong@FitIniFile@@QAEJPADAAJ@Z (FitIniFile::readIdLong)
int32_t FitIniFile::readIdLong(const char* varName, int32_t& value) {
  return readId("l", varName, value, [&](char* t) { return textToLong(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064a2c0 ?readIdBoolean@FitIniFile@@QAEJPADAAH@Z (FitIniFile::readIdBoolean)
int32_t FitIniFile::readIdBoolean(const char* varName, int32_t& value) {
  return readId("b", varName, value, [&](char* t) { return booleanToLong(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064a3e0 ?readIdShort@FitIniFile@@QAEJPADAAF@Z (FitIniFile::readIdShort)
int32_t FitIniFile::readIdShort(const char* varName, int16_t& value) {
  return readId("s", varName, value, [&](char* t) { return textToShort(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064a510 ?readIdChar@FitIniFile@@QAEJPADAAD@Z (FitIniFile::readIdChar)
int32_t FitIniFile::readIdChar(const char* varName, char& value) {
  return readId("c", varName, value, [&](char* t) { return textToChar(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064a640 ?readIdULong@FitIniFile@@QAEJPADAAK@Z (FitIniFile::readIdULong)
int32_t FitIniFile::readIdULong(const char* varName, uint32_t& value) {
  return readId("ul", varName, value, [&](char* t) { return textToULong(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064a770 ?readIdUShort@FitIniFile@@QAEJPADAAG@Z (FitIniFile::readIdUShort)
int32_t FitIniFile::readIdUShort(const char* varName, uint16_t& value) {
  return readId("us", varName, value, [&](char* t) { return textToUShort(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064a8a0 ?readIdUChar@FitIniFile@@QAEJPADAAE@Z (FitIniFile::readIdUChar)
int32_t FitIniFile::readIdUChar(const char* varName, uint8_t& value) {
  return readId("uc", varName, value, [&](char* t) { return textToUChar(t); });
}

// MCX.EXE 2.99.7.2601 @ 0x0064a9d0 ?copyString@FitIniFile@@IAEJPAD0K@Z (FitIniFile::copyString)
int32_t FitIniFile::copyString(char* dest, char* src, uint32_t bufLen) {
  while (*src != '"') {
    if (*src == 0) return FIT_TOO_LONG;  // FIX (bug): the original looks on past the line for a '"' (docs/fixes.md)
    src++;
  }
  uint32_t i = 0;
  char* p = src + 1;
  for (char c = *p; c != '"' && c != 0 && i < bufLen; c = *p) {  // FIX (bug): and past its end for the second
    p++;
    dest[i++] = c;
  }
  if (i == bufLen) return FIT_TOO_LONG;
  dest[i] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064aa30 ?readIdString@FitIniFile@@QAEJPAD0K@Z (FitIniFile::readIdString)
int32_t FitIniFile::readIdString(const char* varName, char* result, uint32_t bufferSize) {
  char line[256] = {};
  if (!findKey("st", varName, line)) return FIT_NOT_FOUND;
  char* eq = std::strstr(line, "=");
  if (!eq) return FIT_SYNTAX;
  return copyString(result, eq + 1, bufferSize);
}

// MCX.EXE 2.99.7.2601 @ 0x0064ab50 ?getIdStringLength@FitIniFile@@QAEJPAD@Z (FitIniFile::getIdStringLength)
int32_t FitIniFile::getIdStringLength(const char* varName) {
  char line[256] = {};
  if (!findKey("st", varName, line)) return FIT_NOT_FOUND;
  char* open = std::strchr(line, '"');
  if (open) {
    char* p = open + 1;
    while (*p != '"' && *p != 0) p++;
    if (*p != 0) return int32_t(p + 1 - (open + 1));
  }
  return FIT_SYNTAX;
}

template <typename T, typename Text>
int32_t FitIniFile::readArray(const char* prefix, const char* varName, T* result, uint32_t numElements,
                              Text convert) {
  seek(int32_t(currentBlockOffset), 0);
  uint32_t end = currentBlockSize + currentBlockOffset;
  char open[12], close[256], line[256] = {}, word[12];
  std::snprintf(open, sizeof open, "%s[", prefix);
  std::snprintf(close, sizeof close, "] %s", varName);
  char *a, *b;
  do {
    readLine(reinterpret_cast<uint8_t*>(line), 0xfe);
    a = std::strstr(line, open);
    b = std::strstr(line, close);
    if (a && b) break;
  } while (logicalPosition < end);
  if (end <= logicalPosition) return FIT_NOT_FOUND;
  size_t at = std::strlen(open);
  ptrdiff_t n = b - (a + at);
  if (n > 9 || n < 0) return FIT_COUNT_TOO_LONG;  // FIX (bug): docs/fixes.md (FitIniFile::readArray).
  std::strncpy(word, a + at, size_t(n));
  word[n] = 0;
  uint32_t count = textToULong(word);
  if (numElements < count) return FIT_TOO_MANY;
  char* eq = std::strstr(line, "=");
  uint32_t got = 0;
  if (!eq) return FIT_SYNTAX;
  char* p = eq + 1;
  while (logicalPosition < end && got < count) {
    int32_t r = getNextWord(p, word, 9);
    if (r == FIT_END_OF_LINE) {
      readLine(reinterpret_cast<uint8_t*>(line), 0xfe);
      p = line;
    } else if (r != 0) {
      return r;
    } else {
      const auto v = convert(word);
      result[got] = T(v);
      if (x87Equal(double(v), 0.0)) result[got] = 0;  // 0x0064ade0: the unrounded value, C3
      got++;
    }
  }
  if (end <= logicalPosition && got < count) return FIT_TOO_FEW;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064ac70 ?readIdFloatArray@FitIniFile@@QAEJPADPAMK@Z (FitIniFile::readIdFloatArray)
int32_t FitIniFile::readIdFloatArray(const char* varName, float* result, uint32_t numElements) {
  return readArray("f", varName, result, numElements, [&](char* t) { return textToFloat(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064ae40 ?readIdLongArray@FitIniFile@@QAEJPADPAJK@Z (FitIniFile::readIdLongArray)
int32_t FitIniFile::readIdLongArray(const char* varName, int32_t* result, uint32_t numElements) {
  return readArray("l", varName, result, numElements, [&](char* t) { return textToLong(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064b010 ?readIdULongArray@FitIniFile@@QAEJPADPAKK@Z (FitIniFile::readIdULongArray)
int32_t FitIniFile::readIdULongArray(const char* varName, uint32_t* result, uint32_t numElements) {
  return readArray("ul", varName, result, numElements, [&](char* t) { return textToULong(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064b1e0 ?readIdShortArray@FitIniFile@@QAEJPADPAFK@Z (FitIniFile::readIdShortArray)
int32_t FitIniFile::readIdShortArray(const char* varName, int16_t* result, uint32_t numElements) {
  return readArray("s", varName, result, numElements, [&](char* t) { return textToShort(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064b3c0 ?readIdUShortArray@FitIniFile@@QAEJPADPAGK@Z (FitIniFile::readIdUShortArray)
int32_t FitIniFile::readIdUShortArray(const char* varName, uint16_t* result, uint32_t numElements) {
  return readArray("us", varName, result, numElements, [&](char* t) { return textToUShort(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064b590 ?readIdCharArray@FitIniFile@@QAEJPAD0K@Z (FitIniFile::readIdCharArray)
int32_t FitIniFile::readIdCharArray(const char* varName, char* result, uint32_t numElements) {
  return readArray("c", varName, result, numElements, [&](char* t) { return textToChar(t); });
}
// MCX.EXE 2.99.7.2601 @ 0x0064b760 ?readIdUCharArray@FitIniFile@@QAEJPADPAEK@Z (FitIniFile::readIdUCharArray)
int32_t FitIniFile::readIdUCharArray(const char* varName, uint8_t* result, uint32_t numElements) {
  return readArray("uc", varName, result, numElements, [&](char* t) { return textToUChar(t); });
}

uint32_t FitIniFile::arrayElements(const char* prefix, const char* varName) {
  seek(int32_t(currentBlockOffset), 0);
  uint32_t end = currentBlockSize + currentBlockOffset;
  char open[12], close[256], line[256] = {}, word[12];
  std::snprintf(open, sizeof open, "%s[", prefix);
  std::snprintf(close, sizeof close, "] %s", varName);
  char *a, *b;
  do {
    readLine(reinterpret_cast<uint8_t*>(line), 0xfe);
    a = std::strstr(line, open);
    b = std::strstr(line, close);
    if (a && b) break;
  } while (logicalPosition < end);
  if (end <= logicalPosition) return uint32_t(FIT_NOT_FOUND);
  size_t at = std::strlen(open);
  ptrdiff_t n = b - (a + at);
  if (n > 9 || n < 0) return uint32_t(FIT_COUNT_TOO_LONG);  // FIX (bug): docs/fixes.md (FitIniFile::arrayElements).
  std::strncpy(word, a + at, size_t(n));
  word[n] = 0;
  return textToULong(word);
}

// MCX.EXE 2.99.7.2601 @ 0x0064b930 ?getIdFloatArrayElements@FitIniFile@@QAEKPAD@Z
uint32_t FitIniFile::getIdFloatArrayElements(const char* varName) { return arrayElements("f", varName); }
// MCX.EXE 2.99.7.2601 @ 0x0064ba20 ?getIdLongArrayElements@FitIniFile@@QAEKPAD@Z
uint32_t FitIniFile::getIdLongArrayElements(const char* varName) { return arrayElements("l", varName); }
// MCX.EXE 2.99.7.2601 @ 0x0064bb10 ?getIdULongArrayElements@FitIniFile@@QAEKPAD@Z
uint32_t FitIniFile::getIdULongArrayElements(const char* varName) { return arrayElements("ul", varName); }
// MCX.EXE 2.99.7.2601 @ 0x0064bc00 ?getIdShortArrayElements@FitIniFile@@QAEKPAD@Z
uint32_t FitIniFile::getIdShortArrayElements(const char* varName) { return arrayElements("s", varName); }
// MCX.EXE 2.99.7.2601 @ 0x0064bcf0 ?getIdUShortArrayElements@FitIniFile@@QAEKPAD@Z
uint32_t FitIniFile::getIdUShortArrayElements(const char* varName) { return arrayElements("us", varName); }
// MCX.EXE 2.99.7.2601 @ 0x0064bde0 ?getIdCharArrayElements@FitIniFile@@QAEKPAD@Z
uint32_t FitIniFile::getIdCharArrayElements(const char* varName) { return arrayElements("c", varName); }
// MCX.EXE 2.99.7.2601 @ 0x0064bed0 ?getIdUCharArrayElements@FitIniFile@@QAEKPAD@Z
uint32_t FitIniFile::getIdUCharArrayElements(const char* varName) { return arrayElements("uc", varName); }

int32_t FitIniFile::writeText(const char* text) {
  return write(reinterpret_cast<const uint8_t*>(text), int32_t(std::strlen(text)));
}

// MCX.EXE 2.99.7.2601 @ 0x0064bfc0 ?writeBlock@FitIniFile@@QAEJPAD@Z (FitIniFile::writeBlock)
int32_t FitIniFile::writeBlock(const char* blockId) {
  char line[256];
  std::snprintf(line, sizeof line, "\r\n[%s]\r\n", blockId);
  return writeText(line);
}
// MCX.EXE 2.99.7.2601 @ 0x0064c010 ?writeIdFloat@FitIniFile@@QAEJPADM@Z (FitIniFile::writeIdFloat)
int32_t FitIniFile::writeIdFloat(const char* varName, float value) {
  char line[256];
  std::snprintf(line, sizeof line, "f %s=%s\r\n", varName, crtFixed(value, 6).c_str());
  return writeText(line);
}
// MCX.EXE 2.99.7.2601 @ 0x0064c070 ?writeIdBoolean@FitIniFile@@QAEJPADH@Z (FitIniFile::writeIdBoolean)
int32_t FitIniFile::writeIdBoolean(const char* varName, int32_t value) {
  char line[256];
  std::snprintf(line, sizeof line, "b %s=%s\r\n", varName, value ? "TRUE" : "FALSE");
  return writeText(line);
}
// MCX.EXE 2.99.7.2601 @ 0x0064c0e0 ?writeIdLong@FitIniFile@@QAEJPADJ@Z (FitIniFile::writeIdLong)
int32_t FitIniFile::writeIdLong(const char* varName, int32_t value) {
  char line[256];
  std::snprintf(line, sizeof line, "l %s=%d\r\n", varName, value);
  return writeText(line);
}
// MCX.EXE 2.99.7.2601 @ 0x0064c130 ?writeIdShort@FitIniFile@@QAEJPADF@Z (FitIniFile::writeIdShort)
int32_t FitIniFile::writeIdShort(const char* varName, int16_t value) {
  char line[256];
  std::snprintf(line, sizeof line, "s %s=%d\r\n", varName, int(value));
  return writeText(line);
}
// MCX.EXE 2.99.7.2601 @ 0x0064c190 ?writeIdChar@FitIniFile@@QAEJPADD@Z (FitIniFile::writeIdChar)
int32_t FitIniFile::writeIdChar(const char* varName, char value) {
  char line[256];
  std::snprintf(line, sizeof line, "c %s=%d\r\n", varName, int(static_cast<signed char>(value)));
  return writeText(line);
}
// MCX.EXE 2.99.7.2601 @ 0x0064c1f0 ?writeIdULong@FitIniFile@@QAEJPADK@Z (FitIniFile::writeIdULong)
int32_t FitIniFile::writeIdULong(const char* varName, uint32_t value) {
  char line[256];
  std::snprintf(line, sizeof line, "ul %s=%d\r\n", varName, int32_t(value));
  return writeText(line);
}
// MCX.EXE 2.99.7.2601 @ 0x0064c240 ?writeIdUShort@FitIniFile@@QAEJPADG@Z (FitIniFile::writeIdUShort)
int32_t FitIniFile::writeIdUShort(const char* varName, uint16_t value) {
  char line[256];
  std::snprintf(line, sizeof line, "us %s=%d\r\n", varName, int(value));
  return writeText(line);
}
// MCX.EXE 2.99.7.2601 @ 0x0064c2a0 ?writeIdUChar@FitIniFile@@QAEJPADE@Z (FitIniFile::writeIdUChar)
int32_t FitIniFile::writeIdUChar(const char* varName, uint8_t value) {
  char line[256];
  std::snprintf(line, sizeof line, "uc %s=%d\r\n", varName, int(value));
  return writeText(line);
}
// MCX.EXE 2.99.7.2601 @ 0x0064c300 ?writeIdString@FitIniFile@@QAEJPAD0@Z (FitIniFile::writeIdString)
int32_t FitIniFile::writeIdString(const char* varName, const char* value) {
  char line[256];
  std::snprintf(line, sizeof line, "st %s=\"%s\"\r\n", varName, value);
  return writeText(line);
}

namespace {
template <typename T, typename Format>
int32_t writeArray(FitIniFile& f, const char* first, const char* rest, const char* varName, const T* values,
                   uint32_t count, Format format) {
  char line[256];
  format(line, first, int32_t(count), varName, values[0]);
  int32_t total = f.write(reinterpret_cast<const uint8_t*>(line), int32_t(std::strlen(line)));
  for (uint32_t i = 1; int32_t(count) > 1 && i < count; i++) {
    format(line, rest, 0, nullptr, values[i]);
    total += f.write(reinterpret_cast<const uint8_t*>(line), int32_t(std::strlen(line)));
  }
  return f.write(reinterpret_cast<const uint8_t*>("\r\n"), 2) + total;
}
}

// MCX.EXE 2.99.7.2601 @ 0x0064c350 ?writeIdUShortArray@FitIniFile@@QAEJPADPAGK@Z (FitIniFile::writeIdUShortArray)
int32_t FitIniFile::writeIdUShortArray(const char* varName, const uint16_t* values, uint32_t count) {
  return writeArray(*this, "us[%d] %s=%d,", "%d,", varName, values, count,
                    [](char* out, const char* fmt, int32_t n, const char* name, uint16_t v) {
                      if (name) std::snprintf(out, 256, fmt, n, name, int(v));
                      else std::snprintf(out, 256, fmt, int(v));
                    });
}
// MCX.EXE 2.99.7.2601 @ 0x0064c450 ?writeIdLongArray@FitIniFile@@QAEJPADPAJK@Z (FitIniFile::writeIdLongArray)
int32_t FitIniFile::writeIdLongArray(const char* varName, const int32_t* values, uint32_t count) {
  return writeArray(*this, "l[%d] %s=%d,", "%d,", varName, values, count,
                    [](char* out, const char* fmt, int32_t n, const char* name, int32_t v) {
                      if (name) std::snprintf(out, 256, fmt, n, name, v);
                      else std::snprintf(out, 256, fmt, v);
                    });
}
// MCX.EXE 2.99.7.2601 @ 0x0064c540 ?writeIdFloatArray@FitIniFile@@QAEJPADPAMK@Z (FitIniFile::writeIdFloatArray)
int32_t FitIniFile::writeIdFloatArray(const char* varName, const float* values, uint32_t count) {
  return writeArray(*this, "f[%d] %s=%s,", " %s,", varName, values, count,
                    [](char* out, const char* fmt, int32_t n, const char* name, float v) {
                      if (name) std::snprintf(out, 256, fmt, n, name, crtFixed(v, 2).c_str());
                      else std::snprintf(out, 256, fmt, crtFixed(v, 2).c_str());
                    });
}
// MCX.EXE 2.99.7.2601 @ 0x0064c640 ?writeIdUCharArray@FitIniFile@@QAEJPADPAEK@Z (FitIniFile::writeIdUCharArray)
int32_t FitIniFile::writeIdUCharArray(const char* varName, const uint8_t* values, uint32_t count) {
  return writeArray(*this, "uc[%d] %s=%d,", " %d,", varName, values, count,
                    [](char* out, const char* fmt, int32_t n, const char* name, uint8_t v) {
                      if (name) std::snprintf(out, 256, fmt, n, name, int(v));
                      else std::snprintf(out, 256, fmt, int(v));
                    });
}
