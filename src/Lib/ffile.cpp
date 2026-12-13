#include "Lib/ffile.h"

#include <cstdlib>
#include <cstring>
#include <new>

#include "Lib/lzdecomp.h"

using namespace win32;

LZPacketState lzPacket;

namespace {

bool sameName(const char* a, const char* b) {
  for (;; ++a, ++b) {
    unsigned char x = static_cast<unsigned char>(*a), y = static_cast<unsigned char>(*b);
    if (x - 'A' < 26u) x += 0x20;
    if (y - 'A' < 26u) y += 0x20;
    if (x != y) return false;
    if (!x) return true;
  }
}

inline int32_t add32(int32_t a, int32_t b) { return int32_t(uint32_t(a) + uint32_t(b)); }

}

// MCX.EXE 2.99.7.2601 @ 0x00644d10 ??2FastFile@@SAPAXI@Z (FastFile::operator new)
void* FastFile::operator new(size_t size) noexcept { return std::malloc(size); }

// MCX.EXE 2.99.7.2601 @ 0x00644d30 ??3FastFile@@SAXPAX@Z (FastFile::operator delete)
void FastFile::operator delete(void* p) noexcept { std::free(p); }

FastFileRecord* FastFile::record(int32_t index) {
  if (index < 0 || index >= numFiles || !files[index].inUse) return nullptr;
  return &files[index];
}

// MCX.EXE 2.99.7.2601 @ 0x00644d80 ?open@FastFile@@QAEJPAD@Z (FastFile::open)
int32_t FastFile::open(const char* fname) {
  size_t n = std::strlen(fname) + 1;
  fileName = new (std::nothrow) char[n];
  if (!fileName) return FASTFILE_NO_RAM;
  std::strncpy(fileName, fname, n);
  handle = CreateFileA(fileName, GENERIC_READ, OPEN_EXISTING);
  if (handle) {
    logicalPosition = 0;
    if (length == 0) length = int32_t(GetFileSize(handle));
  }
  logicalPosition = int32_t(SetFilePointer(handle, 0, FILE_BEGIN));
  uint32_t got = 0;
  bool ok = ReadFile(handle, &numFiles, 4, &got);
  logicalPosition += 4;
  if (!ok) return int32_t(GetLastError());
  files = static_cast<FastFileRecord*>(std::malloc(size_t(uint32_t(numFiles)) * sizeof(FastFileRecord)));
  for (int32_t i = 0; i < numFiles; i++) {
    files[i].entry = static_cast<FastFileEntry*>(std::malloc(sizeof(FastFileEntry)));
    std::memset(files[i].entry, 0, sizeof(FastFileEntry));
    got = 0;
    ReadFile(handle, files[i].entry, sizeof(FastFileEntry), &got);
    files[i].inUse = 0;
    files[i].position = 0;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00644ed0 ?close@FastFile@@QAEXXZ (FastFile::close)
void FastFile::close() {
  delete[] fileName;
  fileName = nullptr;
  length = 0;
  if (handle) {
    CloseHandle(handle);
    handle = nullptr;
  }
  for (int32_t i = 0; i < numFiles; i++) std::free(files[i].entry);
  std::free(files);
  files = nullptr;
  numFiles = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00644f40 ?openFast@FastFile@@QAEJPAD@Z (FastFile::openFast)
int32_t FastFile::openFast(const char* fname) {
  for (int32_t i = 0; i < numFiles; i++) {
    if (sameName(files[i].entry->name, fname)) {
      files[i].inUse = 1;
      files[i].position = 0;
      return i;
    }
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x00644fb0 ?closeFast@FastFile@@QAEXJ@Z (FastFile::closeFast)
void FastFile::closeFast(int32_t index) {
  if (FastFileRecord* r = record(index)) {
    r->inUse = 0;
    r->position = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00644fe0 ?seekFast@FastFile@@QAEJJJJ@Z (FastFile::seekFast)
int32_t FastFile::seekFast(int32_t index, int32_t offset, int32_t from) {
  FastFileRecord* r = record(index);
  if (!r) return FASTFILE_BAD_INDEX;
  const FastFileEntry* e = r->entry;
  if (from == 0) {
    if (e->size < offset) return FASTFILE_READ_PAST_EOF;
  } else if (from == 1) {
    if (e->size < add32(r->position, offset)) return FASTFILE_READ_PAST_EOF;
  } else if (from == 2) {
    int32_t magnitude = int32_t(uint32_t(offset ^ (offset >> 31)) - uint32_t(offset >> 31));
    if (e->size < magnitude || 0 < offset) return FASTFILE_READ_PAST_EOF;
  }
  int32_t to = 0;
  if (from == 0 || from == 1 || from == 2) {
    to = from == 0 ? offset : add32(from == 1 ? r->position : e->size, offset);
    if (to == -1) return FASTFILE_SEEK_ERROR;
  }
  r->position = to;
  logicalPosition = int32_t(SetFilePointer(handle, add32(e->offset, to), FILE_BEGIN));
  return to;
}

// MCX.EXE 2.99.7.2601 @ 0x006450f0 ?readFast@FastFile@@QAEJJPAXJ@Z (FastFile::readFast)
int32_t FastFile::readFast(int32_t index, void* buf, int32_t size) {
  FastFileRecord* r = record(index);
  if (!r) return FASTFILE_BAD_INDEX;
  const FastFileEntry* e = r->entry;
  uint32_t at = SetFilePointer(handle, add32(r->position, e->offset), FILE_BEGIN);
  uint32_t packed = uint32_t(e->size), real = uint32_t(e->realSize);
  logicalPosition = int32_t(at);
  uint32_t got = 0;
  if (packed == real) {
    logicalPosition = int32_t(at + uint32_t(size));
    if (ReadFile(handle, buf, uint32_t(size), &got)) return int32_t(got);
    return int32_t(GetLastError());
  }
  if (!lzPacket.buffer) {
    lzPacket.buffer = static_cast<uint8_t*>(std::malloc(lzPacket.bufferSize));
    if (!lzPacket.buffer) return 0;
  }
  if (int32_t(lzPacket.bufferSize) < int32_t(packed)) {
    lzPacket.bufferSize = packed;
    std::free(lzPacket.buffer);
    lzPacket.buffer = static_cast<uint8_t*>(std::malloc(lzPacket.bufferSize));
    if (!lzPacket.buffer) return 0;
  }
  logicalPosition = int32_t(at + packed);
  if (!ReadFile(handle, lzPacket.buffer, packed, &got)) return int32_t(GetLastError());
  // FIX (A): docs/fixes.md (FastFile::readFast).
  uint32_t n = uint32_t(LZDecomp(static_cast<uint8_t*>(buf), lzPacket.buffer, packed, real));
  return n == real ? int32_t(n) : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00645260 ?tellFast@FastFile@@QAEJJ@Z (FastFile::tellFast)
int32_t FastFile::tellFast(int32_t index) {
  FastFileRecord* r = record(index);
  return r ? r->position : -1;
}

// MCX.EXE 2.99.7.2601 @ 0x00645290 ?sizeFast@FastFile@@QAEJJ@Z (FastFile::sizeFast): the unpacked size
int32_t FastFile::sizeFast(int32_t index) {
  FastFileRecord* r = record(index);
  return r ? r->entry->realSize : -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006452c0 ?lzSizeFast@FastFile@@QAEJJ@Z (FastFile::lzSizeFast): the size in the archive
int32_t FastFile::lzSizeFast(int32_t index) {
  FastFileRecord* r = record(index);
  return r ? r->entry->size : -1;
}
