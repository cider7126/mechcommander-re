#include "Lib/File.h"

#include <cstdlib>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <new>

#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/ffile.h"

using namespace win32;

uint32_t File::lastError = 0;
int File::logFileTraffic = 0;
int32_t newPosition = 0;
File* fileTrafficLog = nullptr;


void* File::operator new(size_t size) noexcept { return fileObjectNew(size, 0x4c); }

void File::operator delete(void* p) { fileObjectDelete(p); }

int32_t File::makeChildTable(int32_t numChild) {
  childTable = static_cast<uint32_t*>(runningHeapMalloc(uint32_t(numChild) * 4));
  if (!childTable) return FILE_NO_CHILD_RAM;
  childList = numChild > 0 ? static_cast<File**>(std::calloc(size_t(numChild), sizeof(File*))) : nullptr;
  if (numChild > 0 && !childList) return FILE_NO_CHILD_RAM;
  numChildren = 0;
  for (int32_t i = 0; i < numChild; i++) childTable[i] = 0;
  return 0;
}

void File::imageCopy(uint8_t* to, size_t at, size_t n) const {
  size_t have = at < imageSize ? imageSize - at : 0;
  size_t k = n < have ? n : have;
  if (k) std::memcpy(to, fileImage + at, k);
  if (n > k) std::memset(to + k, 0, n - k);
}

// MCX.EXE 2.99.7.2601 @ 0x00645450 ??1File@@QAE@XZ (File::~File)
File::~File() { File::close(); }

// MCX.EXE 2.99.7.2601 @ 0x0064558f, 0x006455e8, 0x0064568c, 0x006457e0 (File::open's traffic lines, with logFileTraffic set: never
// taken, nothing writes the flag): the log made when there is none, then a line of the 0x12c-byte buffer.
// FIX (A): docs/fixes.md (createTrafficLog): the line is cut to its buffer; no log file: no line.
namespace {
void trafficLine(const char* format, ...) {
  if (fileTrafficLog == nullptr) createTrafficLog();
  char line[0x12c];
  va_list args;
  va_start(args, format);
  std::vsnprintf(line, sizeof line, format, args);
  va_end(args);
  if (fileTrafficLog != nullptr) fileTrafficLog->writeLine(line);
}
}

// MCX.EXE 2.99.7.2601 @ 0x00645480 ?open@File@@UAEJPADW4FileMode@@J@Z (File::open)
int32_t File::open(const char* fname, FileMode mode, int32_t numChild) {
  size_t n = std::strlen(fname) + 1;
  fileName = static_cast<char*>(runningHeapMalloc(uint32_t(n)));
  if (!fileName) return FILE_NO_RAM;
  std::strncpy(fileName, fname, n);
  uint32_t access = 0;
  fileMode = mode;
  switch (mode) {
    case READ: access = GENERIC_READ; break;
    case CREATE: case MC_APPEND: case WRITE: case RDWRITE: access = GENERIC_READ | GENERIC_WRITE; break;
    default: break;
  }
  if (mode == CREATE) {
    handle = CreateFileA(fileName, access, CREATE_ALWAYS);
    if (!handle) {
      lastError = GetLastError();
      return int32_t(lastError);
    }
    return 0;
  }
  handle = CreateFileA(fileName, access, OPEN_EXISTING);
  if (!handle) {
    fastFile = FastFileFind(fileName);
    if (!fastFile) {
      runningHeapFree(fileName);
      fileName = nullptr;
      if (logFileTraffic != 0) trafficLine("FNF       Length: 0000000000    File: %s", "(null)");  // 0x0064558f
      return 2;
    }
    fastFileHandle = fastFile->openFast(fileName);
    if (logFileTraffic != 0) trafficLine("FASTF     Length: %010d    File: %s", int32_t(fileSize()), fileName);  // 0x006455e8
    inRAM = 1;
    imageSize = fileSize();
    fileImage = static_cast<uint8_t*>(systemHeapMalloc(uint32_t(imageSize)));
    if (fileImage) {
      FastFile* ff = fastFile;
      int32_t index = fastFileHandle;
      ff->readFast(index, fileImage, int32_t(fileSize()));
      ff->closeFast(index);
      fastFileHandle = -1;
      fastFile = nullptr;
      logicalPosition = 0;
    }
    return 0;
  }
  if (logFileTraffic != 0) trafficLine("CFHandle  Length: %010d    File: %s", int32_t(fileSize()), fileName);  // 0x0064568c
  logicalPosition = 0;
  length = isOpen() ? fileSize() : 0;
  parent = nullptr;
  parentOffset = 0;
  physicalLength = length;
  childTable = nullptr;
  numChildren = 0;
  maxChildren = numChild;
  return makeChildTable(numChild);
}

// MCX.EXE 2.99.7.2601 @ 0x00645780 ?open@File@@UAEJPAV1@KJ@Z (File::open, a child)
int32_t File::open(File* parentFile, uint32_t fileSize_, int32_t numChild) {
  if (!parentFile || parentFile->fastFile) return FILE_BAD_PARENT;
  FileMode parentMode = parentFile->fileMode;
  parent = parentFile;
  if (parentMode != READ) return FILE_PARENT_NOT_READ;
  physicalLength = fileSize_;
  parentOffset = parentFile->logicalPosition;
  logicalPosition = 0;
  fileName = parentFile->getFilename();
  fileMode = parentFile->fileMode;
  handle = parentFile->handle;
  if (logFileTraffic != 0) trafficLine("CHILD     Length: %010d    File: %s", int32_t(fileSize_), parentFile->getFilename());  // 0x006457e0
  int32_t result = parentFile->addChild(this);
  if (result != 0) return result;
  if (numChild == -1) {
    maxChildren = 0;
    inRAM = 1;
    fileImage = static_cast<uint8_t*>(systemHeapMalloc(fileSize_));
    imageSize = fileImage ? fileSize_ : 0;
    if (!fileImage) inRAM = 0;
    if (parentFile->getFileClass() == PACKETFILE) {
      auto* pf = static_cast<PacketFile*>(parentFile);
      pf->readPacket(pf->getCurrentPacket(), fileImage);
      return 0;
    }
    uint32_t got = 0;
    if (!ReadFile(handle, fileImage, fileSize_, &got)) lastError = GetLastError();
    return 0;
  }
  maxChildren = numChild;
  return makeChildTable(numChild);
}

// MCX.EXE 2.99.7.2601 @ 0x00645940 ?create@File@@UAEJPAD@Z (File::create): the virtual open with CREATE and 50
int32_t File::create(const char* fname) { return open(fname, CREATE, 50); }

// MCX.EXE 2.99.7.2601 @ 0x00645960 ?addChild@File@@QAEJPAV1@@Z (File::addChild): the first empty slot
int32_t File::addChild(File* child) {
  if (maxChildren != 0) {
    for (int32_t i = 0; i < maxChildren; i++) {
      if (!childList[i]) {
        childList[i] = child;
        childTable[i] = fileObjectBlock(child);  // FIX (A): docs/fixes.md (File::childTable).
        return 0;
      }
    }
  }
  return FILE_TOO_MANY_CHILDREN;
}

// MCX.EXE 2.99.7.2601 @ 0x006459a0 ?removeChild@File@@QAEXPAV1@@Z (File::removeChild)
void File::removeChild(File* child) {
  if (maxChildren == 0 || !childList) return;
  for (int32_t i = 0; i < maxChildren; i++) {
    if (childList[i] == child) {
      childList[i] = nullptr;
      childTable[i] = 0;
      return;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006459e0 ?close@File@@UAEXXZ (File::close)
void File::close() {
  if (!parent) runningHeapFree(fileName);
  fileName = nullptr;
  length = 0;
  if (isOpen()) {
    if (!parent && handle) CloseHandle(handle);
    handle = nullptr;
    if (fastFile) fastFile->closeFast(fastFileHandle);
    fastFile = nullptr;
    fastFileHandle = -1;
  }
  if (maxChildren != 0) {
    if (childList && maxChildren > 0)
      for (int32_t i = 0; i < maxChildren; i++)
        if (childList[i]) childList[i]->close();
    runningHeapFree(childTable);
    std::free(childList);
  }
  if (parent) parent->removeChild(this);
  childTable = nullptr;
  childList = nullptr;
  numChildren = 0;
  if (inRAM) {
    systemHeapFree(fileImage);
    fileImage = nullptr;
    imageSize = 0;
    inRAM = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00645ae0 ?deleteFile@File@@QAEXXZ (File::deleteFile)
void File::deleteFile() {
  if (isOpen() && !parent) close();
}

// MCX.EXE 2.99.7.2601 @ 0x00645b00 ?seek@File@@QAEJJJ@Z (File::seek)
int32_t File::seek(int32_t position, int32_t from) {
  if (from == 0) {
    if (int32_t(getLength()) < position) return FILE_READ_PAST_EOF;
  } else if (from == 1) {
    if (getLength() < logicalPosition + uint32_t(position)) return FILE_READ_PAST_EOF;
  } else if (from == 2) {
    int32_t magnitude = int32_t(uint32_t(position ^ (position >> 31)) - uint32_t(position >> 31));
    if (int32_t(getLength()) < magnitude || 0 < position) return FILE_READ_PAST_EOF;
  }
  if (!inRAM || !fileImage) {
    if (fastFile) {
      newPosition = fastFile->seekFast(fastFileHandle, position, from);
    } else {
      if (!parent) {
        newPosition = int32_t(SetFilePointer(handle, position, uint32_t(from)));
      } else if (from == 0) {
        newPosition = int32_t(SetFilePointer(handle, int32_t(parentOffset + uint32_t(position)), FILE_BEGIN) -
                              parentOffset);
      } else if (from == 1) {
        newPosition = int32_t(SetFilePointer(handle, position, FILE_CURRENT) - parentOffset);
      } else if (from == 2) {
        newPosition = int32_t(SetFilePointer(handle, int32_t(getLength() + parentOffset), FILE_END));
        newPosition = int32_t(SetFilePointer(handle, position, FILE_CURRENT) - parentOffset);
      } else {
        newPosition = int32_t(uint32_t(newPosition) - parentOffset);
      }
      if (newPosition == -1) return FILE_SEEK_ERROR;
    }
  } else {
    if (from == 0) newPosition = position;
    else if (from == 1) newPosition = int32_t(uint32_t(newPosition) + uint32_t(position));
    else if (from == 2) newPosition = int32_t(getLength() + (parent ? parentOffset : 0) + uint32_t(position));
    if (newPosition == -1) return FILE_SEEK_ERROR;
  }
  logicalPosition = uint32_t(newPosition);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00646930 ?seekEnd@File@@QAEXXZ (File::seekEnd)
void File::seekEnd() { seek(0, 2); }

// MCX.EXE 2.99.7.2601 @ 0x00646940 ?skip@File@@QAEXJ@Z (File::skip)
void File::skip(int32_t bytes) {
  if (bytes != 0) seek(int32_t(logicalPosition + uint32_t(bytes)), 0);
}

// MCX.EXE 2.99.7.2601 @ 0x00645cb0 ?read@File@@QAEJKPAEJ@Z (File::read, at a position)
int32_t File::read(uint32_t position, uint8_t* buffer, int32_t len) {
  uint32_t got = 0;
  if (inRAM && fileImage) {
    imageCopy(buffer, position, uint32_t(len));  // FIX (bug): docs/fixes.md (File::read).
    return len;
  }
  if (fastFile) {
    if (logicalPosition != position) fastFile->seekFast(fastFileHandle, int32_t(position), 0);
    return fastFile->readFast(fastFileHandle, buffer, len);
  }
  if (!isOpen()) {
    lastError = FILE_NOT_OPEN;
    return 0;
  }
  if (logicalPosition != position) seek(int32_t(position), 0);
  if (!ReadFile(handle, buffer, uint32_t(len), &got)) lastError = GetLastError();
  return int32_t(got);
}

// MCX.EXE 2.99.7.2601 @ 0x00646010 ?read@File@@QAEJPAEJ@Z (File::read)
int32_t File::read(uint8_t* buffer, int32_t len) {
  uint32_t got = 0;
  if (inRAM && fileImage) {
    imageCopy(buffer, logicalPosition, uint32_t(len));  // FIX (bug): docs/fixes.md (File::read).
    logicalPosition += uint32_t(len);
    return len;
  }
  if (fastFile) {
    int32_t r = fastFile->readFast(fastFileHandle, buffer, len);
    logicalPosition += uint32_t(r);
    return r;
  }
  if (isOpen()) {
    if (!ReadFile(handle, buffer, uint32_t(len), &got)) {
      lastError = GetLastError();
      return int32_t(got);
    }
    logicalPosition += got;
    return int32_t(got);
  }
  lastError = FILE_NOT_OPEN;
  return int32_t(got);
}

// FIX (bug): docs/fixes.md (File::read).

// MCX.EXE 2.99.7.2601 @ 0x00645da0 ?readByte@File@@QAEEXZ (File::readByte)
uint8_t File::readByte() {
  uint8_t value = 0;
  uint32_t got = 0;
  if (inRAM && fileImage) {
    value = imageAt(logicalPosition);
    logicalPosition++;
    return value;
  }
  if (fastFile) {
    fastFile->readFast(fastFileHandle, &value, 1);
    logicalPosition++;
    return value;
  }
  if (!isOpen()) {
    lastError = FILE_NOT_OPEN;
    return value;
  }
  logicalPosition++;
  if (!ReadFile(handle, &value, 1, &got)) lastError = GetLastError();
  return value;
}

// MCX.EXE 2.99.7.2601 @ 0x00645e50 ?readWord@File@@QAEFXZ (File::readWord)
int16_t File::readWord() {
  uint8_t b[2] = {0, 0};
  uint32_t got = 0;
  if (inRAM && fileImage) {
    imageCopy(b, logicalPosition, 2);
    logicalPosition += 2;
  } else if (fastFile) {
    fastFile->readFast(fastFileHandle, b, 2);
    logicalPosition += 2;
  } else if (!isOpen()) {
    lastError = FILE_NOT_OPEN;
  } else {
    logicalPosition += 2;
    if (!ReadFile(handle, b, 2, &got)) lastError = GetLastError();
  }
  return int16_t(b[0] | b[1] << 8);
}

// MCX.EXE 2.99.7.2601 @ 0x00645f00 ?readShort@File@@QAEFXZ (File::readShort): readWord
int16_t File::readShort() { return readWord(); }

// MCX.EXE 2.99.7.2601 @ 0x00645f10 ?readLong@File@@QAEJXZ (File::readLong)
int32_t File::readLong() {
  uint8_t b[4] = {0, 0, 0, 0};
  uint32_t got = 0;
  if (inRAM && fileImage) {
    imageCopy(b, logicalPosition, 4);
    logicalPosition += 4;
  } else if (fastFile) {
    fastFile->readFast(fastFileHandle, b, 4);
    logicalPosition += 4;
  } else if (!isOpen()) {
    lastError = FILE_NOT_OPEN;
  } else {
    logicalPosition += 4;
    if (!ReadFile(handle, b, 4, &got)) lastError = GetLastError();
  }
  return int32_t(uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24);
}

// MCX.EXE 2.99.7.2601 @ 0x00645fc0 ?readString@File@@QAEJPAE@Z (File::readString)
int32_t File::readString(uint8_t* buffer) {
  int32_t n = 0;
  if (!isOpen()) {
    lastError = FILE_NOT_OPEN;
    return 0;
  }
  uint8_t c = readByte();
  buffer[0] = c;
  if (c == 0) return 0;
  do {
    n++;
    c = readByte();
    buffer[n] = c;
  } while (c != 0);
  return n;
}

// MCX.EXE 2.99.7.2601 @ 0x006460e0 ?readLine@File@@QAEJPAEJ@Z (File::readLine)
int32_t File::readLine(uint8_t* buffer, int32_t maxLength) {
  uint32_t i = 0;
  if (!inRAM || !fileImage) {
    if (fastFile) {
      FastFile* ff = fastFile;
      int32_t index = fastFileHandle;
      int32_t got = ff->readFast(index, buffer, maxLength);
      if (got < maxLength) maxLength = got;
      while (int32_t(i) < maxLength && buffer[i] != '\r') i++;
      buffer[i] = 0;
      uint8_t after = buffer[i + 1];
      logicalPosition += i + 1;
      if (after == '\n') logicalPosition++;
      ff->seekFast(index, int32_t(logicalPosition), 0);
      return int32_t(i + 1);
    }
    if (isOpen()) {
      uint32_t got = 0;
      if (!ReadFile(handle, buffer, uint32_t(maxLength), &got)) {
        lastError = GetLastError();
        return int32_t(got);
      }
      if (int32_t(got) < maxLength) maxLength = int32_t(got);
      while (int32_t(i) < maxLength && buffer[i] != '\r') i++;
      buffer[i] = 0;
      uint8_t after = buffer[i + 1];
      logicalPosition += i + 1;
      if (after == '\n') logicalPosition++;
      seek(int32_t(logicalPosition), 0);
      return int32_t(i + 1);
    }
  } else if (isOpen()) {
    size_t at = logicalPosition;
    while (int32_t(i) < maxLength && imageAt(at + i) != '\r') i++;  // FIX (bug): docs/fixes.md (File::readLine).
    imageCopy(buffer, at, i);
    buffer[i] = 0;
    uint8_t after = imageAt(at + i + 1);
    logicalPosition += i + 1;
    if (after == '\n') logicalPosition++;
    return int32_t(i + 1);
  }
  lastError = FILE_NOT_OPEN;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00646290 ?readLineEx@File@@QAEJPAEJ@Z (File::readLineEx)
int32_t File::readLineEx(uint8_t* buffer, int32_t maxLength) {
  int32_t i = 0;
  if (!inRAM || !fileImage) {
    if (fastFile) {
      FastFile* ff = fastFile;
      int32_t index = fastFileHandle;
      int32_t got = ff->readFast(index, buffer, maxLength);
      int32_t limit = got < maxLength ? got : maxLength;
      while (i < limit && buffer[i] != '\n') i++;
      buffer[i + 1] = 0;
      logicalPosition += uint32_t(i + 1);
      ff->seekFast(index, int32_t(logicalPosition), 0);
      return i + 2;
    }
    if (isOpen()) {
      uint32_t got = 0;
      if (!ReadFile(handle, buffer, uint32_t(maxLength), &got)) {
        lastError = GetLastError();
        return int32_t(got);
      }
      int32_t limit = int32_t(got) < maxLength ? int32_t(got) : maxLength;
      while (i < limit && buffer[i] != '\n') i++;
      buffer[i + 1] = 0;
      logicalPosition += uint32_t(i + 1);
      seek(int32_t(logicalPosition), 0);
      return i + 2;
    }
  } else if (isOpen()) {
    size_t at = logicalPosition;
    while (i < maxLength && imageAt(at + size_t(i)) != '\n') i++;  // FIX (bug): docs/fixes.md (File::readLineEx).
    imageCopy(buffer, at, size_t(i) + 1);
    buffer[i + 1] = 0;
    logicalPosition += uint32_t(i + 1);
    return i + 2;
  }
  lastError = FILE_NOT_OPEN;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00646410 ?write@File@@QAEJKPAEJ@Z (File::write, at a position)
int32_t File::write(uint32_t position, const uint8_t* buffer, int32_t len) {
  uint32_t done = 0;
  if (parent) {
    lastError = FILE_IS_CHILD;
    return 0;
  }
  if (!isOpen()) {
    lastError = FILE_NOT_OPEN;
    return 0;
  }
  if (logicalPosition != position) seek(int32_t(position), 0);
  if (!WriteFile(handle, buffer, uint32_t(len), &done)) lastError = GetLastError();
  return int32_t(done);
}

// MCX.EXE 2.99.7.2601 @ 0x006467a0 ?write@File@@QAEJPAEJ@Z (File::write)
int32_t File::write(const uint8_t* buffer, int32_t len) {
  uint32_t done = 0;
  if (parent) {
    lastError = FILE_IS_CHILD;
    return 0;
  }
  if (!isOpen()) {
    lastError = FILE_NOT_OPEN;
    return 0;
  }
  if (!WriteFile(handle, buffer, uint32_t(len), &done)) {
    lastError = GetLastError();
    return int32_t(done);
  }
  logicalPosition += done;
  return int32_t(done);
}

namespace {
int32_t writeValue(File& f, const void* bytes, uint32_t n) {
  uint32_t done = 0;
  if (f.parent) {
    File::lastError = FILE_IS_CHILD;
    return 0;
  }
  if (!f.isOpen()) {
    File::lastError = FILE_NOT_OPEN;
    return 0;
  }
  WriteFile(f.handle, bytes, n, &done);
  if (done != n) return FILE_WRITE_ERROR;
  f.logicalPosition += n;
  return 0;
}
}

// MCX.EXE 2.99.7.2601 @ 0x006464a0 ?writeByte@File@@QAEJE@Z (File::writeByte)
int32_t File::writeByte(uint8_t value) { return writeValue(*this, &value, 1); }

// MCX.EXE 2.99.7.2601 @ 0x00646520 ?writeWord@File@@QAEJF@Z (File::writeWord)
int32_t File::writeWord(int16_t value) {
  uint8_t b[2] = {uint8_t(value), uint8_t(uint16_t(value) >> 8)};
  return writeValue(*this, b, 2);
}

// MCX.EXE 2.99.7.2601 @ 0x006465a0 ?writeShort@File@@QAEJF@Z (File::writeShort): writeWord
int32_t File::writeShort(int16_t value) { return writeWord(value); }

// MCX.EXE 2.99.7.2601 @ 0x006465b0 ?writeLong@File@@QAEJJ@Z (File::writeLong)
int32_t File::writeLong(int32_t value) {
  uint32_t v = uint32_t(value);
  uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
  return writeValue(*this, b, 4);
}

// MCX.EXE 2.99.7.2601 @ 0x00646630 ?writeFloat@File@@QAEJM@Z (File::writeFloat)
int32_t File::writeFloat(float value) {
  uint32_t v;
  std::memcpy(&v, &value, 4);
  uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
  return writeValue(*this, b, 4);
}

// MCX.EXE 2.99.7.2601 @ 0x006466b0 ?writeString@File@@QAEJPAD@Z (File::writeString)
int32_t File::writeString(const char* text) {
  if (parent) {
    lastError = FILE_IS_CHILD;
    return -1;
  }
  if (!isOpen()) {
    lastError = FILE_NOT_OPEN;
    return -1;
  }
  const char* p = text;
  for (; *p; p++) writeByte(uint8_t(*p));
  return int32_t(p - text);
}

// MCX.EXE 2.99.7.2601 @ 0x00646720 ?writeLine@File@@QAEJPAD@Z (File::writeLine)
int32_t File::writeLine(const char* text) {
  if (parent) {
    lastError = FILE_IS_CHILD;
    return -1;
  }
  if (!isOpen()) {
    lastError = FILE_NOT_OPEN;
    return -1;
  }
  const char* p = text;
  for (; *p; p++) writeByte(uint8_t(*p));
  writeByte('\r');
  writeByte('\n');
  return int32_t(p - text);
}

// MCX.EXE 2.99.7.2601 @ 0x00646830 ?isOpen@File@@QAEHXZ (File::isOpen)
int File::isOpen() { return handle || fileImage ? 1 : 0; }

// MCX.EXE 2.99.7.2601 @ 0x00645460 ?eof@File@@QAEHXZ (File::eof)
int File::eof() { return getLength() <= logicalPosition; }

// MCX.EXE 2.99.7.2601 @ 0x00646850 ?getFilename@File@@QAEPADXZ (File::getFilename)
char* File::getFilename() { return fileName; }

// MCX.EXE 2.99.7.2601 @ 0x00646860 ?getLength@File@@QAEKXZ (File::getLength)
uint32_t File::getLength() {
  if (fastFile && length == 0) return length = uint32_t(fastFile->sizeFast(fastFileHandle));
  if (parent) return length = physicalLength;
  if (isOpen() && (length == 0 || fileMode > READ)) length = GetFileSize(handle);
  return length;
}

// MCX.EXE 2.99.7.2601 @ 0x006468c0 ?fileSize@File@@QAEKXZ (File::fileSize): getLength
uint32_t File::fileSize() { return getLength(); }

// MCX.EXE 2.99.7.2601 @ 0x006468d0 ?getNumLines@File@@QAEKXZ (File::getNumLines): the '\n's, read byte by byte
uint32_t File::getNumLines() {
  uint32_t lines = 0;
  uint32_t at = logicalPosition;
  seek(0, 0);
  for (uint32_t i = 0; i < getLength(); i++)
    if (readByte() == '\n') lines++;
  seek(int32_t(at), 0);
  return lines;
}

// MCX.EXE 2.99.7.2601 @ 0x00645340 ?fileExists@@YAHPAD@Z (fileExists)
int fileExists(const char* fname) { return GetFileAttributesA(fname) != INVALID_FILE_ATTRIBUTES; }

// MCX.EXE 2.99.7.2601 @ 0x00645360 ?fileOpenAlready@@YAHPAD@Z (fileOpenAlready)
// FIX (A): docs/fixes.md (fileOpenAlready).
int fileOpenAlready(const char* fname) {
  HANDLE h = CreateFileA(fname, GENERIC_READ, OPEN_EXISTING);
  if (!h) return 1;
  CloseHandle(h);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006452f0 ?createTrafficLog@@YAXXZ (createTrafficLog)
// FIX (A): docs/fixes.md (createTrafficLog): no memory for the file: not created (the original calls create on 0).
void createTrafficLog() {
  if (fileTrafficLog != nullptr && fileTrafficLog->isOpen() != 0) return;
  fileTrafficLog = new File;
  if (fileTrafficLog != nullptr) fileTrafficLog->create("filetraffic.log");
}
