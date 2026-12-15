// C entry points over ported functions, loaded by tests/differential/*.py to compare them with the original x86
// code running in the emulator (docs/testing.md, Differential tests). Each takes plain C types.
#include <csetjmp>
#include "iface/iface.h"
#include "netplayer.h"
#include "netsession.h"
#include <cstdint>
#include <cstdlib>

#include "mission/scenario.h"
#include "Lib/cvmath.h"
#include "fixes/fixes.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

// The differential tests check the original path: the FIX (bug)s off from the moment the library loads.
namespace {
const bool kBugFixesOff = (mcfix::options().bugFixes = false, true);
}  // namespace

// operator|(vector_3d&, vector_3d&) @ 0x00658270, on two arrays of three floats (x, y, z).
PROBE double probe_cvmath_dot(const float* a, const float* b) {
  vector_3d va{a[0], a[1], a[2]};
  vector_3d vb{b[0], b[1], b[2]};
  return va | vb;
}

// ---- The packed data files (docs/fastfile.md).
#include <cstring>

#include "Lib/File.h"
#include "Lib/ffile.h"
#include "Lib/lzdecomp.h"

// LZDecomp @ 0x0064cc80.
PROBE int32_t probe_lzdecomp(uint8_t* dest, const uint8_t* src, uint32_t len) { return int32_t(LZDecomp(dest, src, len)); }

// FastFile @ 0x00644d50..0x006452c0, one method each.
PROBE FastFile* probe_ff_new() { return new FastFile; }
PROBE void probe_ff_delete(FastFile* f) { delete f; }
PROBE int32_t probe_ff_open(FastFile* f, const char* name) { return f->open(name); }
PROBE void probe_ff_close(FastFile* f) { f->close(); }
PROBE int32_t probe_ff_openfast(FastFile* f, const char* name) { return f->openFast(name); }
PROBE void probe_ff_closefast(FastFile* f, int32_t i) { f->closeFast(i); }
PROBE int32_t probe_ff_seek(FastFile* f, int32_t i, int32_t off, int32_t from) { return f->seekFast(i, off, from); }
PROBE int32_t probe_ff_read(FastFile* f, int32_t i, void* buf, int32_t size) { return f->readFast(i, buf, size); }
PROBE int32_t probe_ff_tell(FastFile* f, int32_t i) { return f->tellFast(i); }
PROBE int32_t probe_ff_size(FastFile* f, int32_t i) { return f->sizeFast(i); }
PROBE int32_t probe_ff_lzsize(FastFile* f, int32_t i) { return f->lzSizeFast(i); }
// The fields the original keeps: count, length, logicalPosition, and whether there is a table, a name, a handle.
PROBE void probe_ff_fields(FastFile* f, int32_t* out) {
  out[0] = f->numFiles;
  out[1] = f->length;
  out[2] = f->logicalPosition;
  out[3] = f->files != nullptr;
  out[4] = f->fileName != nullptr;
  out[5] = f->handle != nullptr;
}
// Entry i's 262 bytes, as read from the archive.
PROBE const void* probe_ff_entry(FastFile* f, int32_t i) { return f->files[i].entry; }
PROBE uint32_t probe_lz_packet_size() { return lzPacket.bufferSize; }

// The registered archives (fastfile.cpp) and File (File.cpp).
PROBE void probe_fastfiles_setup(int32_t slots) {
  maxFastFiles = slots;
  numFastFiles = 0;
  fastFiles = static_cast<FastFile**>(std::calloc(size_t(slots), sizeof(FastFile*)));
}
PROBE int probe_fastfile_init(const char* name) { return FastFileInit(name); }
PROBE void probe_fastfile_fini() { FastFileFini(); }
PROBE int32_t probe_fastfiles_count() { return numFastFiles; }
PROBE int32_t probe_ff_last_error() { return ffLastError; }
PROBE File* probe_file_new() { return new File; }
PROBE void probe_file_delete(File* f) {  // ~File is not virtual in the original: destroyed as exactly a File
  f->File::~File();
  File::operator delete(f);  // the class's own (File::operator new's block)
}
PROBE int32_t probe_file_open(File* f, const char* name, int32_t mode, int32_t children) {
  return f->open(name, FileMode(mode), children);
}
PROBE void probe_file_close(File* f) { f->close(); }
PROBE int32_t probe_file_read(File* f, uint8_t* buf, int32_t len) { return f->read(buf, len); }
PROBE int32_t probe_file_seek(File* f, int32_t pos, int32_t from) { return f->seek(pos, from); }
PROBE uint32_t probe_file_length(File* f) { return f->getLength(); }
PROBE int probe_file_eof(File* f) { return f->eof(); }
PROBE int probe_file_isopen(File* f) { return f->isOpen(); }
PROBE uint32_t probe_file_last_error() { return File::lastError; }
PROBE int32_t probe_new_position() { return newPosition; }
// The fields: fileMode, length, logicalPosition, inRAM, fastFileHandle, maxChildren, numChildren, and whether there
// is a name, a handle, a fastFile, an image, a child list.
PROBE void probe_file_fields(File* f, int32_t* out) {
  out[0] = f->fileMode;
  out[1] = int32_t(f->length);
  out[2] = int32_t(f->logicalPosition);
  out[3] = f->inRAM;
  out[4] = f->fastFileHandle;
  out[5] = f->maxChildren;
  out[6] = f->numChildren;
  out[7] = f->fileName != nullptr;
  out[8] = f->handle != nullptr;
  out[9] = f->fastFile != nullptr;
  out[10] = f->fileImage != nullptr;
  out[11] = f->childList != nullptr;
}
// LZDecomp's globals: the code table, then oldChain, chain, maxIndex, codeMask, freeIndex and oldSuffix.
PROBE void probe_lz_state(uint8_t* table, uint32_t* out) {
  std::memcpy(table, lzState.hashBuffer, sizeof(lzState.hashBuffer));
  out[0] = lzState.oldChain;
  out[1] = lzState.chain;
  out[2] = lzState.maxIndex;
  out[3] = lzState.codeMask;
  out[4] = lzState.freeIndex;
  out[5] = lzState.oldSuffix;
}

// ---- Packet files, FIT files, LZCompress, cLoadString and AssertTest (docs/packetfile.md, docs/fit.md).
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Lib/lzcomp.h"
#include "main.h"
#include "mainwin.h"
#include <string>
#include <vector>
extern const char* ExceptionGameMsg;  // 0x0080bb04
#include "Engine/elements.h"

// LZCompress @ 0x0064c920.
PROBE int32_t probe_lzcompress(uint8_t* dest, const uint8_t* src, uint32_t len) { return LZCompress(dest, src, len); }

// File's other methods, on any File (a PacketFile or FitIniFile too).
PROBE int32_t probe_file_open_child(File* f, File* parent, uint32_t size, int32_t children) {
  return f->open(parent, size, children);
}
PROBE int32_t probe_file_create(File* f, const char* name) { return f->create(name); }
PROBE int32_t probe_file_read_at(File* f, uint32_t pos, uint8_t* buf, int32_t len) { return f->read(pos, buf, len); }
PROBE uint32_t probe_file_read_value(File* f, int32_t kind) {
  switch (kind) {
    case 0: return f->readByte();
    case 1: return uint32_t(uint16_t(f->readWord()));
    case 2: return uint32_t(f->readLong());
    default: return uint32_t(uint16_t(f->readShort()));
  }
}
PROBE int32_t probe_file_read_string(File* f, uint8_t* buf) { return f->readString(buf); }
PROBE int32_t probe_file_read_line(File* f, uint8_t* buf, int32_t len, int32_t ex) {
  return ex ? f->readLineEx(buf, len) : f->readLine(buf, len);
}
PROBE int32_t probe_file_write(File* f, const uint8_t* buf, int32_t len) { return f->write(buf, len); }
PROBE int32_t probe_file_write_at(File* f, uint32_t pos, const uint8_t* buf, int32_t len) {
  return f->write(pos, buf, len);
}
PROBE int32_t probe_file_write_value(File* f, int32_t kind, uint32_t v) {
  switch (kind) {
    case 0: return f->writeByte(uint8_t(v));
    case 1: return f->writeWord(int16_t(v));
    case 2: return f->writeLong(int32_t(v));
    case 3: {
      float x;
      std::memcpy(&x, &v, 4);
      return f->writeFloat(x);
    }
    default: return f->writeShort(int16_t(v));
  }
}
PROBE int32_t probe_file_write_text(File* f, const char* s, int32_t line) {
  return line ? f->writeLine(s) : f->writeString(s);
}
PROBE uint32_t probe_file_num_lines(File* f) { return f->getNumLines(); }
PROBE void probe_file_skip(File* f, int32_t n) { f->skip(n); }
PROBE void probe_file_seek_end(File* f) { f->seekEnd(); }
PROBE void probe_file_delete_file(File* f) { f->deleteFile(); }
PROBE int probe_file_exists(const char* name) { return fileExists(name); }
PROBE int probe_file_open_already(const char* name) { return fileOpenAlready(name); }

// PacketFile @ 0x0064ce50..0x0064d980.
PROBE PacketFile* probe_pak_new() { return new PacketFile; }
PROBE void probe_pak_delete(PacketFile* f) {
  f->PacketFile::~PacketFile();
  File::operator delete(f);  // the class's own (File::operator new's block)
}
PROBE int32_t probe_pak_open(PacketFile* f, const char* name, int32_t mode) { return f->open(name, FileMode(mode)); }
PROBE int32_t probe_pak_create(PacketFile* f, const char* name) { return f->create(name); }
PROBE void probe_pak_close(PacketFile* f) { f->close(); }
PROBE int32_t probe_pak_seek(PacketFile* f, int32_t i) { return f->seekPacket(i); }
PROBE int32_t probe_pak_read(PacketFile* f, int32_t i, uint8_t* buf) { return f->readPacket(i, buf); }
PROBE int32_t probe_pak_read_packed(PacketFile* f, int32_t i, uint8_t* buf) { return f->readPackedPacket(i, buf); }
PROBE uint32_t probe_pak_offset(PacketFile* f, int32_t i, int32_t* type) { return f->readPacketOffset(i, type); }
PROBE void probe_pak_step(PacketFile* f, int32_t up) {
  if (up) ++*f;
  else --*f;
}
PROBE void probe_pak_reserve(PacketFile* f, int32_t n, int32_t sum) { f->reserve(n, sum); }
PROBE int32_t probe_pak_write(PacketFile* f, int32_t i, const uint8_t* buf, int32_t size, int32_t type) {
  return f->writePacket(i, buf, size, uint8_t(type));
}
PROBE int32_t probe_pak_write_in_place(PacketFile* f, int32_t i, const uint8_t* buf) { return f->writePacket(i, buf); }
PROBE int32_t probe_pak_insert(PacketFile* f, int32_t i, const uint8_t* buf, int32_t size, int32_t type) {
  return f->insertPacket(i, buf, size, uint8_t(type));
}
// numPackets, currentPacket, packetSize, packetBase, packetType, packetUnpackedSize, usesCheckSum, a table, and the
// getters: getNumPackets, getCurrentPacket, getPacketSize, getPackedPacketSize, getStorageType.
PROBE void probe_pak_fields(PacketFile* f, int32_t* out) {
  out[0] = f->numPackets;
  out[1] = f->currentPacket;
  out[2] = f->packetSize;
  out[3] = f->packetBase;
  out[4] = f->packetType;
  out[5] = f->packetUnpackedSize;
  out[6] = f->usesCheckSum;
  out[7] = f->seekTable != nullptr;
  out[8] = f->getNumPackets();
  out[9] = f->getCurrentPacket();
  out[10] = f->getPacketSize();
  out[11] = f->getPackedPacketSize();
  out[12] = f->getStorageType();
}
PROBE uint32_t probe_lz_packet_buffer_size() { return lzPacket.bufferSize; }

// FitIniFile @ 0x00649090..0x0064c640.
PROBE FitIniFile* probe_fit_new() { return new FitIniFile; }
PROBE void probe_fit_delete(FitIniFile* f) {
  f->FitIniFile::~FitIniFile();
  File::operator delete(f);  // the class's own (File::operator new's block)
}
PROBE int32_t probe_fit_open(FitIniFile* f, const char* name, int32_t mode) { return f->open(name, FileMode(mode)); }
PROBE int32_t probe_fit_open_child(FitIniFile* f, File* parent, uint32_t size) { return f->open(parent, size, 50); }
PROBE int32_t probe_fit_create(FitIniFile* f, const char* name) { return f->create(name); }
PROBE void probe_fit_close(FitIniFile* f) { f->close(); }
PROBE int32_t probe_fit_seek_block(FitIniFile* f, const char* name) { return f->seekBlock(name); }
// totalBlocks, the current block's index (-1 for none), offset, size.
PROBE void probe_fit_fields(FitIniFile* f, int32_t* out) {
  out[0] = f->totalBlocks;
  out[1] = f->currentBlockId ? int32_t(f->currentBlockId - f->fileBlocks) : -1;
  out[2] = int32_t(f->currentBlockOffset);
  out[3] = int32_t(f->currentBlockSize);
}
PROBE uint32_t probe_fit_block(FitIniFile* f, int32_t i, char* name) {
  std::memcpy(name, f->fileBlocks[i].name, 0x34);
  return f->fileBlocks[i].offset;
}
// Kinds: 0 float, 1 long, 2 boolean, 3 short, 4 char, 5 ulong, 6 ushort, 7 uchar; the value's bytes into out (4).
PROBE int32_t probe_fit_read_id(FitIniFile* f, int32_t kind, const char* name, void* out) {
  switch (kind) {
    case 0: return f->readIdFloat(name, *static_cast<float*>(out));
    case 1: return f->readIdLong(name, *static_cast<int32_t*>(out));
    case 2: return f->readIdBoolean(name, *static_cast<int32_t*>(out));
    case 3: return f->readIdShort(name, *static_cast<int16_t*>(out));
    case 4: return f->readIdChar(name, *static_cast<char*>(out));
    case 5: return f->readIdULong(name, *static_cast<uint32_t*>(out));
    case 6: return f->readIdUShort(name, *static_cast<uint16_t*>(out));
    default: return f->readIdUChar(name, *static_cast<uint8_t*>(out));
  }
}
// Kinds: 0 float, 1 long, 2 ulong, 3 short, 4 ushort, 5 char, 6 uchar.
PROBE int32_t probe_fit_read_array(FitIniFile* f, int32_t kind, const char* name, void* out, uint32_t n) {
  switch (kind) {
    case 0: return f->readIdFloatArray(name, static_cast<float*>(out), n);
    case 1: return f->readIdLongArray(name, static_cast<int32_t*>(out), n);
    case 2: return f->readIdULongArray(name, static_cast<uint32_t*>(out), n);
    case 3: return f->readIdShortArray(name, static_cast<int16_t*>(out), n);
    case 4: return f->readIdUShortArray(name, static_cast<uint16_t*>(out), n);
    case 5: return f->readIdCharArray(name, static_cast<char*>(out), n);
    default: return f->readIdUCharArray(name, static_cast<uint8_t*>(out), n);
  }
}
PROBE uint32_t probe_fit_array_elements(FitIniFile* f, int32_t kind, const char* name) {
  switch (kind) {
    case 0: return f->getIdFloatArrayElements(name);
    case 1: return f->getIdLongArrayElements(name);
    case 2: return f->getIdULongArrayElements(name);
    case 3: return f->getIdShortArrayElements(name);
    case 4: return f->getIdUShortArrayElements(name);
    case 5: return f->getIdCharArrayElements(name);
    default: return f->getIdUCharArrayElements(name);
  }
}
PROBE int32_t probe_fit_read_string(FitIniFile* f, const char* name, char* out, uint32_t n) {
  return f->readIdString(name, out, n);
}
PROBE int32_t probe_fit_string_length(FitIniFile* f, const char* name) { return f->getIdStringLength(name); }
// Writers. Kinds: 0 float, 1 boolean, 2 long, 3 short, 4 char, 5 ulong, 6 ushort, 7 uchar (value's bits in v);
// 8 string (s); 9 block (name).
PROBE int32_t probe_fit_write(FitIniFile* f, int32_t kind, const char* name, uint32_t v, const char* s) {
  float x;
  std::memcpy(&x, &v, 4);
  switch (kind) {
    case 0: return f->writeIdFloat(name, x);
    case 1: return f->writeIdBoolean(name, int32_t(v));
    case 2: return f->writeIdLong(name, int32_t(v));
    case 3: return f->writeIdShort(name, int16_t(v));
    case 4: return f->writeIdChar(name, char(v));
    case 5: return f->writeIdULong(name, v);
    case 6: return f->writeIdUShort(name, uint16_t(v));
    case 7: return f->writeIdUChar(name, uint8_t(v));
    case 8: return f->writeIdString(name, s);
    default: return f->writeBlock(name);
  }
}
// Kinds: 0 ushort, 1 long, 2 float, 3 uchar.
PROBE int32_t probe_fit_write_array(FitIniFile* f, int32_t kind, const char* name, const void* v, uint32_t n) {
  switch (kind) {
    case 0: return f->writeIdUShortArray(name, static_cast<const uint16_t*>(v), n);
    case 1: return f->writeIdLongArray(name, static_cast<const int32_t*>(v), n);
    case 2: return f->writeIdFloatArray(name, static_cast<const float*>(v), n);
    default: return f->writeIdUCharArray(name, static_cast<const uint8_t*>(v), n);
  }
}
// The text conversions. Kinds: 0 float (its bits), 1 long, 2 short, 3 char, 4 ulong, 5 ushort, 6 uchar, 7 boolean.
PROBE uint32_t probe_fit_text_to(int32_t kind, char* text) {
  FitIniFile f;
  switch (kind) {
    case 0: {
      float x = f.textToFloat(text);
      uint32_t v;
      std::memcpy(&v, &x, 4);
      return v;
    }
    case 1: return uint32_t(f.textToLong(text));
    case 2: return uint32_t(uint16_t(f.textToShort(text)));
    case 3: return uint32_t(uint8_t(f.textToChar(text)));
    case 4: return f.textToULong(text);
    case 5: return f.textToUShort(text);
    case 6: return f.textToUChar(text);
    default: return uint32_t(f.booleanToLong(text));
  }
}
// Kinds: 0 float (bits), 1 long dec, 2 long hex, 3 short dec, 4 short hex, 5 byte dec, 6 byte hex.
PROBE int32_t probe_fit_to_text(int32_t kind, char* out, uint32_t v, uint32_t len) {
  FitIniFile f;
  float x;
  std::memcpy(&x, &v, 4);
  switch (kind) {
    case 0: return f.floatToText(out, x, len);
    case 1: return f.longToTextDec(out, int32_t(v), len);
    case 2: return f.longToTextHex(out, int32_t(v), len);
    case 3: return f.shortToTextDec(out, int16_t(v), len);
    case 4: return f.shortToTextHex(out, int16_t(v), len);
    case 5: return f.byteToTextDec(out, uint8_t(v), len);
    default: return f.byteToTextHex(out, uint8_t(v), len);
  }
}
// getNextWord on a line; *used is how far it moved along the line.
PROBE int32_t probe_fit_next_word(char* line, char* out, uint32_t max, int32_t* used) {
  FitIniFile f;
  char* p = line;
  int32_t r = f.getNextWord(p, out, max);
  *used = int32_t(p - line);
  return r;
}
PROBE int32_t probe_fit_copy_string(char* dest, char* src, uint32_t len) {
  FitIniFile f;
  return f.copyString(dest, src, len);
}

// cLoadString @ 0x0075aa30, the strings read from the exe.
PROBE int probe_load_strings(const char* exe) { return loadStringResources(exe) ? 1 : 0; }
PROBE void probe_set_language_offset(int32_t v) { languageOffset = v; }
PROBE int probe_cloadstring(uint32_t id, char* buf, int size) { return cLoadString(nullptr, id, buf, size); }

// AssertTest @ 0x0075e800 and Fatal @ 0x00644180, with the hooks answering as the test's stand-ins do in the
// emulator: the symbol and location given, the walk's frames from a list, each details hook adding a line, and
// the dialog answering `answer` (ErrorReturn).
namespace {
const char* probeSymbol = "";
const char* probeLocation = "";
uint32_t probeCapture = 0;
uint32_t probeFrames[8];
int probeFrame = 0;
int32_t probeAnswer = 0;
int probeCalls[8];  // stopMovies, initStackWalk, walkStack, processor, machine, game, dialog, hideCursor
}  // namespace
PROBE void probe_assert_setup(const char* symbol, const char* location, uint32_t capture, const uint32_t* frames,
                              int32_t answer, uint32_t savedEip, const char* title) {
  probeSymbol = symbol;
  probeLocation = location;
  probeCapture = capture;
  std::memcpy(probeFrames, frames, sizeof probeFrames);
  probeFrame = 0;
  probeAnswer = answer;
  std::memset(probeCalls, 0, sizeof probeCalls);
  assertState.savedEip = savedEip;
  assertState.inAssert = false;
  assertState.errorTitle = title;
  assertHooks.stopMovies = [] { probeCalls[0]++; };
  assertHooks.symbolFromAddress = [](uint32_t) { return probeSymbol; };
  assertHooks.locationFromAddress = [](uint32_t) { return probeLocation; };
  assertHooks.captureAddress = [] { return probeCapture; };
  assertHooks.initStackWalk = [] { probeCalls[1]++; };
  assertHooks.walkStack = [] {
    probeCalls[2]++;
    return probeFrames[probeFrame++ & 7];
  };
  assertHooks.processorDetails = [](FixedLengthString& s) {
    probeCalls[3]++;
    s << "processor\n";
  };
  assertHooks.machineDetails = [](FixedLengthString& s) {
    probeCalls[4]++;
    s << "machine\n";
  };
  assertHooks.gameDetails = [](FixedLengthString& s) {
    probeCalls[5]++;
    s << "game\n";
  };
  assertHooks.showDialog = [](const char*, uint32_t) {
    probeCalls[6]++;
    assertState.errorReturn = probeAnswer;
  };
  assertHooks.hideCursor = [] { probeCalls[7]++; };
}
PROBE int probe_assert(uint32_t flags, const char* text) { return AssertTest(flags, text); }
PROBE void probe_fatal(uint32_t code, const char* message, const char* message2) { Fatal(code, message, message2); }
// errorFlags, savedEip, inAssert, errorReturn, then the hooks' call counts (8); the title into title.
PROBE void probe_assert_state(int32_t* out, char* title) {
  out[0] = int32_t(assertState.errorFlags);
  out[1] = int32_t(assertState.savedEip);
  out[2] = assertState.inAssert;
  out[3] = assertState.errorReturn;
  for (int i = 0; i < 8; i++) out[4 + i] = probeCalls[i];
  std::strcpy(title, assertState.errorTitle ? assertState.errorTitle : "");
}
// The crash report's text (main.cpp, mainwin.cpp): each probe returns what the function returns, copied out.
namespace {
CrashTime probeClock, probeExeClock;
uint32_t probeBoot = 0;
CrashMemory probeMemory;
const char* probeExePath = nullptr;
std::string probeUser, probeMachine, probeOs, probeOsVersion;
}  // namespace
PROBE void probe_crash_setup(const uint16_t* clock, const uint16_t* exeClock, uint32_t boot, const uint32_t* memory,
                             const char* exePath, const char* user, const char* machine, const char* os,
                             const char* osVersion) {
  std::memcpy(&probeClock, clock, sizeof(uint16_t) * 7);
  std::memcpy(&probeExeClock, exeClock, sizeof(uint16_t) * 7);
  probeBoot = boot;
  std::memcpy(&probeMemory, memory, sizeof probeMemory);
  probeExePath = exePath;
  probeUser = user;
  probeMachine = machine;
  probeOs = os;
  probeOsVersion = osVersion;
  crashHooks.localTime = [](CrashTime* t) { *t = probeClock; return true; };
  crashHooks.exeTime = [](CrashTime* t) { *t = probeExeClock; return true; };
  crashHooks.bootMilliseconds = [] { return probeBoot; };
  crashHooks.memoryStatus = [](CrashMemory* m) { *m = probeMemory; };
  crashHooks.exePath = [] { return probeExePath; };
  crashHooks.processor = [] { return "Test Processor"; };
  crashHooks.userName = [] { return probeUser.c_str(); };
  crashHooks.machineName = [] { return probeMachine.c_str(); };
  crashHooks.operatingSystem = [] { return probeOs.c_str(); };
  crashHooks.operatingSystemVersion = [] { return probeOsVersion.c_str(); };
}
PROBE void probe_dec_number(int32_t value, char* out) { std::strcpy(out, DecNumber(value)); }
PROBE void probe_get_time(char* out) { std::strcpy(out, GetTime()); }
PROBE void probe_get_exe_time(char* out) { std::strcpy(out, GetExeTime()); }
PROBE void probe_get_system_time(char* out) { std::strcpy(out, GetSyetemTime()); }
PROBE void probe_exception_message(int32_t code, char* out) { GetExceptionMessage(out, code); }
PROBE void probe_mapi_error(int32_t code, char* out) { std::strcpy(out, GetMapiError(code)); }
PROBE void probe_hex8(int32_t value, char* out) { std::strcpy(out, Hex8Number(value)); }
// FixedLengthString of the given room holding `text`, then << value: the result's text into out.
PROBE void probe_fls_int(int32_t room, const char* text, int32_t value, char* out) {
  std::vector<char> buffer(size_t(room) + 1, 0);
  FixedLengthString s{room, 0, buffer.data()};
  s << text;
  s << value;
  std::strcpy(out, buffer.data());
}
PROBE void probe_processor_text(const char* vendor, uint32_t signature, uint32_t features, uint32_t cache,
                                int32_t cpuid, int32_t noCpuidClass, char* out) {
  ProcessorId id;
  id.cpuid = cpuid;
  id.noCpuidClass = noCpuidClass;
  std::strncpy(id.vendor, vendor, 12);
  id.signature = signature;
  id.features = features;
  id.cacheWord = cache;
  std::strcpy(out, ProcessorText(id));
}
// GetMachineDetails / GetGameDetails into a FixedLengthString of the given room.
PROBE void probe_machine_details(int32_t room, char* out) {
  std::vector<char> buffer(size_t(room) + 1, 0);
  FixedLengthString s{room, 0, buffer.data()};
  GetMachineDetails(s);
  std::strcpy(out, buffer.data());
}
PROBE void probe_game_details(int32_t room, float time, int32_t turn, const float* frequencies, const char* mission,
                              const char* vfx, const char* vfx2, const char* exception, char* out) {
  events.scenarioTime = time;
  events.turn = turn;
  std::memcpy(MultiplayBroadcastFrequencies, frequencies, sizeof(float) * 4);
  std::strncpy(missionAppName, mission, 0x3ff);
  std::strncpy(CurrentVFX(), vfx, 7);
  std::strncpy(CurrentVFX2(), vfx2, 7);
  static std::string text;
  text = exception ? exception : "";
  ExceptionGameMsg = exception ? text.c_str() : nullptr;
  std::vector<char> buffer(size_t(room) + 1, 0);
  FixedLengthString s{room, 0, buffer.data()};
  GetGameDetails(s);
  std::strcpy(out, buffer.data());
}
PROBE void probe_full_error_message(const char* message, const char* notes, char* out) {
  assertState.errorMessage = const_cast<char*>(message);
  char* full = GetFullErrorMessage(notes);
  std::strcpy(out, full);
  std::free(full);
  assertState.errorMessage = nullptr;
}
PROBE void probe_line_from_file(const char* path, int32_t line, char* out) { std::strcpy(out, GetLineFromFile(path, line)); }

// LZCompress's globals: its code table (0xc400 bytes), then prefixCode, freeCode, maxCode, nBits, bitOffset, K.
PROBE void probe_lzc_state(uint8_t* table, uint32_t* out) {
  if (lzcState.hashBuf) std::memcpy(table, lzcState.hashBuf, LZC_HASH_SIZE);
  out[0] = lzcState.prefixCode;
  out[1] = lzcState.freeCode;
  out[2] = lzcState.maxCode;
  out[3] = lzcState.nBits;
  out[4] = lzcState.bitOffset;
  out[5] = lzcState.k;
}

// ---- The memory pools, the lists, the sorts and the memory routines (docs/heaps.md). Addresses in the heaps are
// the heaps' 32-bit addresses, as the original's.
#include <cstdio>
#include <string>
#include <new>
#include <vector>

#include "Lib/Heap.h"
#include "Lib/LList.h"
#include "Lib/Pqueue.h"
#include "Lib/hbTime.h"
#include "Lib/Routines.h"
#include "Object/Sortlist.h"
#include "crt/qsort.h"

static std::string heapOutput;  // walkHeap's lines and ErrorHandler's calls, as the test's stubs record them
// Set while a call runs that stops at a heap's damage report, as the game's Fatal stops it (probe_atl_destroy,
// probe_sm_destroy): the report jumps back out of the call.
static std::jmp_buf* heapStop = nullptr;
PROBE void probe_heap_hooks() {
  heapDebugOutput = [](const char* line) { heapOutput += line; };
  ErrorHandler = [](uint32_t code, const char* message, const char* message2) {
    char head[32];
    std::snprintf(head, sizeof head, "ERR %08X ", code);
    heapOutput += head;
    heapOutput += message ? message : "(null)";
    heapOutput += message2 ? "|+" : "|";
    if (heapStop != nullptr) std::longjmp(*heapStop, 1);
  };
}
PROBE const char* probe_heap_output() { return heapOutput.c_str(); }
PROBE void probe_heap_output_clear() { heapOutput.clear(); }

PROBE UserHeap* probe_heap_new() { return new UserHeap; }
PROBE void probe_heap_delete(UserHeap* h) { delete h; }
PROBE int32_t probe_heap_init(UserHeap* h, uint32_t address, uint32_t size, const char* name) {
  HeapManager::nextHeapAddress = address;
  return h->init(size, name);
}
PROBE int32_t probe_heap_create(UserHeap* h, uint32_t address, uint32_t size) {
  HeapManager::nextHeapAddress = address;
  return h->createHeap(size);
}
PROBE int32_t probe_heap_commit(UserHeap* h, uint32_t size) { return h->commitHeap(size); }
// The heap dump (never called; preserved): a plain HeapManager, a heap's maker, the dump of a list of 256 slots, and
// a lookup in a linker map.
PROBE HeapManager* probe_heapmanager_new() { return new HeapManager; }
PROBE int32_t probe_heapmanager_create(HeapManager* h, uint32_t address, uint32_t size) {
  HeapManager::nextHeapAddress = address;
  const int32_t r = h->createHeap(size);
  return r != 0 ? r : h->commitHeap(size);
}
PROBE void probe_heap_set_owner(HeapManager* h, uint32_t owner) { h->whoMadeMe = owner; }
PROBE void probe_heaplist_dump(HeapManager** slots) {
  HeapList list;
  for (int i = 0; i < 256; i++) list.heapRecords[i] = slots[i];
  list.dumpLog();
}
PROBE int32_t probe_map_lookup(const char* path, uint32_t address, char* name) {
  File map;
  if (map.open(path) != 0) return -1;
  const int32_t r = getStringFromMap(map, address, name);
  map.close();
  return r;
}
PROBE int32_t probe_heap_decommit(UserHeap* h, uint32_t size) { return h->decommitHeap(size); }
PROBE int32_t probe_heap_has_ptr(UserHeap* h) { return h->getHeapPtr() != nullptr; }
PROBE void probe_heap_destroy(UserHeap* h) { h->destroy(); }
PROBE void probe_heapmanager_destroy(UserHeap* h) { h->HeapManager::destroy(); }
PROBE uint32_t probe_heap_malloc(UserHeap* h, uint32_t size) {
  void* p = h->malloc(size);
  return p ? h->addressOf(p) : 0;
}
// free of a 32-bit address; one outside the heap is handed over as a pointer outside it.
PROBE int32_t probe_heap_free(UserHeap* h, uint32_t address) {
  if (address == 0) return h->free(nullptr);
  if (h->heap == nullptr || address < h->heapAddress || address - h->heapAddress > h->totalSize) {
    static uint8_t outside[16];
    return h->free(outside);
  }
  return h->free(h->at(address));
}
// UserHeap::sort on a block (the register EBX of the original's caller).
PROBE void probe_heap_sort(UserHeap* h, uint32_t block) {
  uint32_t unused = 0;
  h->sort(unused, block);
}
PROBE uint32_t probe_heap_total_core_left(UserHeap* h) { return h->totalCoreLeft(); }
PROBE uint32_t probe_heap_core_left(UserHeap* h) { return h->coreLeft(); }
PROBE void probe_heap_walk(UserHeap* h, int32_t printIt, int32_t skipAllocated) { h->walkHeap(printIt, skipAllocated); }
PROBE int32_t probe_heap_last_error(UserHeap* h) { return h->getLastError(); }
PROBE void* probe_heap_calloc(UserHeap* h, uint32_t size) { return h->calloc(size); }
// The heap's memory, from its address for its size.
PROBE const uint8_t* probe_heap_memory(UserHeap* h) { return h->heap; }
PROBE void probe_heap_poke(UserHeap* h, uint32_t address, uint32_t value) { std::memcpy(h->at(address), &value, 4); }
// memReserved, totalSize, committedSize, heapStart, heapEnd, firstNearBlock, heapSize, mallocFatals, heapState,
// whether it has a name.
PROBE void probe_heap_fields(UserHeap* h, uint32_t* out) {
  out[0] = uint32_t(h->memReserved);
  out[1] = h->totalSize;
  out[2] = h->committedSize;
  out[3] = h->heapStart;
  out[4] = h->heapEnd;
  out[5] = h->firstNearBlock;
  out[6] = h->heapSize;
  out[7] = uint32_t(h->mallocFatals);
  out[8] = h->heapState;
  out[9] = h->heapName != nullptr;
}
PROBE uint32_t probe_text_to_long(const char* text) { return textToLong(text); }
PROBE int32_t probe_long_to_text(char* result, int32_t num, uint32_t bufLen) { return longToText(result, num, bufLen); }
PROBE void probe_set_heaps(UserHeap* system, UserHeap* objects) {
  systemHeap = system;
  objectCache = objects;
}

// qsort with a comparison by kind: 0 a signed 32-bit key at the item's start, 1 ascendingCompare, 2
// descendingCompare. Each comparison's two item indexes are recorded.
static std::vector<int32_t> sortCalls;
static const uint8_t* sortBase;
static uint32_t sortWidth;
static int sortKind;
static int probeCompare(const void* a, const void* b) {
  sortCalls.push_back(int32_t((static_cast<const uint8_t*>(a) - sortBase) / sortWidth));
  sortCalls.push_back(int32_t((static_cast<const uint8_t*>(b) - sortBase) / sortWidth));
  if (sortKind == 1) return ascendingCompare(a, b);
  if (sortKind == 2) return descendingCompare(a, b);
  int32_t x, y;
  std::memcpy(&x, a, 4);
  std::memcpy(&y, b, 4);
  return x < y ? -1 : x > y ? 1 : 0;
}
PROBE uint32_t probe_qsort(uint8_t* base, uint32_t num, uint32_t width, int kind) {
  sortCalls.clear();
  sortBase = base;
  sortWidth = width ? width : 1;
  sortKind = kind;
  crt_qsort(base, num, width, probeCompare);
  return uint32_t(sortCalls.size() / 2);
}
PROBE void probe_qsort_calls(int32_t* out) { std::memcpy(out, sortCalls.data(), sortCalls.size() * 4); }

PROBE SortList* probe_sortlist_new() { return new SortList; }
PROBE int32_t probe_sortlist_init(SortList* s, int32_t size) { return s->init(size); }
PROBE void probe_sortlist_clear(SortList* s, int32_t setToMin) { s->clear(setToMin); }
PROBE void probe_sortlist_sort(SortList* s, int32_t descending) { s->sort(descending); }
PROBE void probe_sortlist_destroy(SortList* s) { s->destroy(); }
PROBE uint32_t probe_sortlist_list(SortList* s) { return s->list ? objectCache->addressOf(s->list) : 0; }
PROBE int32_t probe_sortlist_size(SortList* s) { return s->maxSize; }

PROBE PriorityQueue* probe_pq_new() { return new PriorityQueue; }
PROBE int32_t probe_pq_init(PriorityQueue* q, int32_t max, int32_t keyMin) { return q->init(max, keyMin); }
PROBE int32_t probe_pq_insert(PriorityQueue* q, int32_t* node) {
  PQNode n;
  std::memcpy(&n, node, 16);
  return q->insert(n);
}
PROBE void probe_pq_remove(PriorityQueue* q, int32_t* node) {
  PQNode n;
  q->remove(n);
  std::memcpy(node, &n, 16);
}
PROBE void probe_pq_change(PriorityQueue* q, int32_t index, int32_t key) { q->change(index, key); }
PROBE int32_t probe_pq_find(PriorityQueue* q, int32_t id) { return q->find(id); }
PROBE void probe_pq_destroy(PriorityQueue* q) { q->destroy(); }
// The list's address in systemHeap, maxItems, numItems, keyMinimum.
PROBE void probe_pq_fields(PriorityQueue* q, int32_t* out) {
  out[0] = q->pqList ? int32_t(systemHeap->addressOf(q->pqList)) : 0;
  out[1] = q->maxItems;
  out[2] = q->numItems;
  out[3] = q->keyMinimum;
}

// Links that record their deletion and keep their memory, so a deleted one's address is never reused.
struct ProbeLink : Link {
  int32_t id;
  explicit ProbeLink(int32_t i) : id(i) {}
  ~ProbeLink() override;
  static void operator delete(void*) {}
};
static std::vector<int32_t> deletedLinks;
ProbeLink::~ProbeLink() { deletedLinks.push_back(id); }
PROBE LinkedList* probe_ll_new() { return new LinkedList; }
PROBE Link* probe_link_new(int32_t id) { return new ProbeLink(id); }
// A deleted link made again in its own memory (its next null), so the test can use it again.
PROBE void probe_link_revive(Link* l, int32_t id) { new (l) ProbeLink(id); }
PROBE void probe_link_set_next(Link* l, Link* next) { l->next = next; }
PROBE Link* probe_link_next(Link* l) { return l->next; }
PROBE Link* probe_ll_head(LinkedList* ll) { return ll->head; }
PROBE Link* probe_ll_tail(LinkedList* ll) { return ll->tail; }
PROBE void probe_ll_add_head(LinkedList* ll, Link* l) { ll->AddToHead(l); }
PROBE void probe_ll_add_tail(LinkedList* ll, Link* l) { ll->AddToTail(l); }
PROBE void probe_ll_insert_after(LinkedList* ll, Link* after, Link* l) { ll->InsertAfter(after, l); }
PROBE void probe_ll_remove(LinkedList* ll, Link* l, Link* prev) { ll->Remove(l, prev); }
PROBE void probe_ll_destroy(LinkedList* ll, Link* l, Link* prev) { ll->Destroy(l, prev); }
PROBE void probe_ll_kill(LinkedList* ll) { ll->Kill(); }
PROBE int32_t probe_ll_traverse(LinkedList* ll, Link** current) { return ll->Traverse(*current); }
PROBE uint32_t probe_ll_count(LinkedList* ll) { return ll->Count(); }
PROBE uint32_t probe_ll_deleted(int32_t* out) {
  std::memcpy(out, deletedLinks.data(), deletedLinks.size() * 4);
  uint32_t n = uint32_t(deletedLinks.size());
  deletedLinks.clear();
  return n;
}

PROBE void probe_memclear(void* dest, int length) { memclear(dest, length); }
PROBE void probe_memfill(void* dest, int length) { memfill(dest, length); }

// ---- The VFX drawing library's base (docs/vfx.md). Two windows and four panes, set from the test.
#include "Vfx/vfx.h"
#include "Vfx/vfx3d.h"
#include "Engine/cepoly.h"
#include "Vfx/sprites.h"

static WINDOW probeWindows[2];
static PANE probePanes[4];
static int32_t probeLinePoints[2 * 65536];
static uint32_t probeLineCount;

static void probeLinePoint(int32_t x, int32_t y) {
  if (probeLineCount < 65536) {
    probeLinePoints[2 * probeLineCount] = x;
    probeLinePoints[2 * probeLineCount + 1] = y;
  }
  ++probeLineCount;
}

PROBE void probe_vfx_window(int32_t i, uint8_t* buffer, int32_t xMax, int32_t yMax) {
  probeWindows[i] = WINDOW{buffer, xMax, yMax, nullptr, nullptr};
}
PROBE void probe_vfx_pane(int32_t i, int32_t window, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
  probePanes[i] = PANE{&probeWindows[window], x0, y0, x1, y1};
}
PROBE int32_t probe_vfx_pixel_write(int32_t pane, int32_t x, int32_t y, int32_t color) {
  return VFX_pixel_write(&probePanes[pane], x, y, uint8_t(color));
}
PROBE int32_t probe_vfx_pixel_read(int32_t pane, int32_t x, int32_t y) {
  return VFX_pixel_read(&probePanes[pane], x, y);
}
// Mode 2 and above call the probe's own function, which records the points (probe_vfx_line_points).
PROBE int32_t probe_vfx_line_draw(int32_t pane, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t mode,
                                  intptr_t parm) {
  if (mode > LD_TRANSLATE) parm = reinterpret_cast<intptr_t>(&probeLinePoint);
  return VFX_line_draw(&probePanes[pane], x0, y0, x1, y1, mode, parm);
}
PROBE uint32_t probe_vfx_line_points(int32_t* out, uint32_t max) {
  const uint32_t n = probeLineCount;
  for (uint32_t i = 0; i < n && i < max && i < 65536; ++i) {
    out[2 * i] = probeLinePoints[2 * i];
    out[2 * i + 1] = probeLinePoints[2 * i + 1];
  }
  probeLineCount = 0;
  return n;
}
PROBE int32_t probe_vfx_pane_wipe(int32_t pane, int32_t color) { return VFX_pane_wipe(&probePanes[pane], color); }
// The polygons (test_polygons.py): kind 0 flat, 1 Gouraud, 2 dithered (extra: the dither), 3 translated (table),
// 4 illuminated (extra), 5 mapped (extra: the texture's window, mode).
PROBE void probe_vfx_polygon(int32_t kind, int32_t pane, int32_t count, const SCRNVERTEX* list, int32_t extra,
                             const uint8_t* table, int32_t mode) {
  PANE* p = &probePanes[pane];
  switch (kind) {
    case 0: VFX_flat_polygon(p, count, list); break;
    case 1: VFX_Gouraud_polygon(p, count, list); break;
    case 2: VFX_dithered_Gouraud_polygon(p, extra, count, list); break;
    case 3: VFX_translate_polygon(p, count, list, table); break;
    case 4: VFX_illuminate_polygon(p, extra, count, list); break;
    case 5: VFX_map_polygon(p, count, list, &probeWindows[extra], mode); break;
  }
}
PROBE void probe_vfx_map_lookaside(const uint8_t* table) { VFX_map_lookaside(table); }
// Group 4 (test_ellipses.py, test_vfx_math.py, test_shape_transform.py). kind: 0 VFX_ellipse_draw, 1 _fill,
// 2 AG_ellipse_draw, 3 AG_ellipse_fill (these two return 0).
PROBE int32_t probe_vfx_ellipse(int32_t kind, int32_t pane, int32_t cx, int32_t cy, int32_t a, int32_t b,
                                int32_t color) {
  PANE* p = &probePanes[pane];
  switch (kind) {
    case 0: return VFX_ellipse_draw(p, cx, cy, a, b, color);
    case 1: return VFX_ellipse_fill(p, cx, cy, a, b, color);
    case 2: AG_ellipse_draw(p, cx, cy, a, b, color); return 0;
    default: AG_ellipse_fill(p, cx, cy, a, b, color); return 0;
  }
}
PROBE void probe_special_color_set(const uint8_t* special) { std::memcpy(SpecialColor, special, sizeof SpecialColor); }
PROBE int32_t probe_vfx_pane_scroll(int32_t pane, int32_t dx, int32_t dy, int32_t mode, uint8_t* buffer,
                                    int32_t color) {
  return VFX_pane_scroll(&probePanes[pane], dx, dy, mode, mode == 1 ? reinterpret_cast<intptr_t>(buffer) : color);
}
PROBE int32_t probe_vfx_line_to_pane(int32_t pane, int32_t y, const uint8_t* source, int32_t count) {
  return VFX_line_to_pane(&probePanes[pane], y, source, count);
}
PROBE int32_t probe_vfx_shape_remap_colors(uint8_t* table, int32_t shape) { return VFX_shape_remap_colors(table, shape); }
PROBE int32_t probe_vfx_cos_sin(int32_t angle, int32_t* out) { return VFX_Cos_Sin(angle, &out[0], &out[1]); }
PROBE int32_t probe_vfx_fixed_mul(int32_t a, int32_t b, int32_t* out) { return VFX_fixed_mul(a, b, out); }
PROBE int32_t probe_vfx_point_transform(const VFX_POINT* in, VFX_POINT* out, const VFX_POINT* origin, int32_t angle,
                                        int32_t xScale, int32_t yScale) {
  return VFX_point_transform(in, out, origin, angle, xScale, yScale);
}
PROBE int32_t probe_vfx_shape_transform(int32_t pane, const uint8_t* table, int32_t shape, int32_t x, int32_t y,
                                        uint8_t* buffer, int32_t angle, int32_t xScale, int32_t yScale, int32_t flags) {
  return VFX_shape_transform(&probePanes[pane], table, shape, x, y, buffer, angle, xScale, yScale, flags);
}
// The draw list's polygon. The data comes and goes in the original's 32-bit layout (0xbc bytes), its two pointers
// given apart (the port's are 64-bit).
static void polyFromRaw(const uint8_t* raw, PolyElementData& d, uint8_t* texture, uint8_t* table) {
  std::memcpy(&d.numVertices, raw, 4);
  std::memcpy(d.vertices, raw + 4, 0x90);
  std::memcpy(&d.noTexture, raw + 0x94, 4);
  std::memcpy(&d.field98, raw + 0x98, 4);
  std::memcpy(&d.translateTexture, raw + 0x9c, 4);
  std::memcpy(&d.statusBar, raw + 0xa0, 4);
  std::memcpy(&d.statusBarFill, raw + 0xa4, 4);
  std::memcpy(&d.statusBarColor, raw + 0xa8, 4);
  std::memcpy(&d.textureWidth, raw + 0xb0, 4);
  std::memcpy(&d.textureHeight, raw + 0xb4, 4);
  d.texture = texture;
  d.table = table;
}
static void polyToRaw(const PolyElementData& d, uint8_t* raw) {
  std::memset(raw, 0, 0xbc);
  std::memcpy(raw, &d.numVertices, 4);
  std::memcpy(raw + 4, d.vertices, 0x90);
  std::memcpy(raw + 0x94, &d.noTexture, 4);
  std::memcpy(raw + 0x98, &d.field98, 4);
  std::memcpy(raw + 0x9c, &d.translateTexture, 4);
  std::memcpy(raw + 0xa0, &d.statusBar, 4);
  std::memcpy(raw + 0xa4, &d.statusBarFill, 4);
  std::memcpy(raw + 0xa8, &d.statusBarColor, 4);
  std::memcpy(raw + 0xb0, &d.textureWidth, 4);
  std::memcpy(raw + 0xb4, &d.textureHeight, 4);
  const uint32_t t = d.texture ? 1 : 0, b = d.table ? 1 : 0;  // only whether they're set
  std::memcpy(raw + 0xac, &t, 4);
  std::memcpy(raw + 0xb8, &b, 4);
}
PROBE void probe_polygon_element_raw(const uint8_t* raw, uint8_t* texture, uint8_t* table, int32_t depth,
                                     uint8_t* copy) {
  PolyElementData d;
  polyFromRaw(raw, d, texture, table);
  globalPane = &probePanes[0];
  PolygonElement e(&d, depth);
  e.draw();
  polyToRaw(e.data, copy);
  std::memcpy(copy + 0xbc, &e.depth, 4);
}
PROBE float probe_element_depth(float depth) { return Element(depth).depth; }
PROBE void probe_poly_data_init_raw(uint8_t* raw) {
  PolyElementData d;
  uint8_t dummy;
  polyFromRaw(raw, d, &dummy, &dummy);
  d.init();
  polyToRaw(d, raw);
}
// The never-called VFX routines (test_vfx_unused.py). The driver's routines record what they're asked into a log the
// test reads back: DAC reads answer from `probeDac`.
static std::string probeDriverLog;
static uint8_t probeDac[768];
PROBE int32_t probe_vfx_rectangle_hash(int32_t pane, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t color) {
  return VFX_rectangle_hash(&probePanes[pane], x0, y0, x1, y1, uint8_t(color));
}
PROBE int32_t probe_vfx_visible_rectangle(const uint8_t* table, int32_t shape, int32_t x, int32_t y, int32_t flags,
                                          int32_t* rect) {
  return VFX_shape_visible_rectangle(table, shape, x, y, flags, rect);
}
PROBE int32_t probe_vfx_palette_list(const uint8_t* table, uint32_t* list) { return VFX_shape_palette_list(table, list); }
PROBE uint32_t probe_vfx_pixel_fade(int32_t source, int32_t target, int32_t count, uint32_t seed) {
  return VFX_pixel_fade(&probePanes[source], &probePanes[target], count, seed);
}
PROBE int32_t probe_vfx_color_scan(int32_t pane, uint32_t* colors) { return VFX_color_scan(&probePanes[pane], colors); }
PROBE int32_t probe_vfx_shape_scan_lib(int32_t pane, int32_t background, int32_t x, int32_t y, uint8_t* out) {
  return VFX_shape_scan_lib(&probePanes[pane], uint8_t(background), x, y, out);
}
PROBE void probe_vfx_driver(int32_t on, const uint8_t* dac) {
  std::memcpy(probeDac, dac, sizeof probeDac);
  probeDriverLog.clear();
  VFX_DRIVER d{};
  if (on) {
    d.describe_driver = [] { return "A driver for the tests, whose name is long enough to be cut off at 68 letters"; };
    d.DAC_read = [](int32_t color, uint8_t* rgb) {
      char t[32];
      std::snprintf(t, sizeof t, "r%d ", color);
      probeDriverLog += t;
      std::memcpy(rgb, probeDac + 3 * (color & 0xff), 3);
    };
    d.DAC_write = [](int32_t color, const uint8_t* rgb) {
      char t[48];
      std::snprintf(t, sizeof t, "w%d %d,%d,%d ", color, rgb[0], rgb[1], rgb[2]);
      probeDriverLog += t;
    };
    d.wait_vblank_leading = [] { probeDriverLog += "v "; };
  }
  VFX_register_driver(&d);
}
PROBE const char* probe_vfx_driver_name() { return VFX_driver_name(&VFX_driver); }
PROBE const char* probe_vfx_driver_log() { return probeDriverLog.c_str(); }
PROBE void probe_vfx_window_fade(int32_t window, const uint8_t* palette, int32_t intervals) {
  VFX_window_fade(&probeWindows[window], palette, intervals);
}
PROBE uint8_t* probe_vfx_fade_counters() { return VFX_window_fade_counters(); }
PROBE int32_t probe_vfx_pane_copy(int32_t source, int32_t sx, int32_t sy, int32_t target, int32_t tx, int32_t ty,
                                  int32_t fill) {
  return VFX_pane_copy(&probePanes[source], sx, sy, &probePanes[target], tx, ty, fill);
}
PROBE int32_t probe_vfx_shape_draw(int32_t pane, const uint8_t* table, int32_t n, int32_t x, int32_t y,
                                   int32_t translate) {
  return translate ? VFX_shape_translate_draw(&probePanes[pane], table, n, x, y)
                   : VFX_shape_draw(&probePanes[pane], table, n, x, y);
}
PROBE void probe_vfx_shape_lookaside(const uint8_t* table) { VFX_shape_lookaside(table); }
// bounds, origin, resolution, minxy.
PROBE void probe_vfx_shape_info(const uint8_t* table, int32_t n, uint32_t* out) {
  out[0] = VFX_shape_bounds(table, n);
  out[1] = VFX_shape_origin(table, n);
  out[2] = VFX_shape_resolution(table, n);
  out[3] = VFX_shape_minxy(table, n);
}
PROBE int32_t probe_vfx_shape_count(const uint8_t* table) { return VFX_shape_count(table); }
PROBE int32_t probe_vfx_shape_list(const uint8_t* table, uint32_t* list) { return VFX_shape_list(table, list); }
PROBE void probe_vfx_shape_palette(const uint8_t* table, int32_t n, uint8_t* palette) {
  VFX_shape_palette(table, n, palette);
}
PROBE int32_t probe_vfx_shape_colors(const uint8_t* table, int32_t n, uint32_t* colors) {
  return VFX_shape_colors(table, n, colors);
}
PROBE int32_t probe_vfx_shape_set_colors(uint8_t* table, int32_t n, const uint32_t* colors) {
  return VFX_shape_set_colors(table, n, colors);
}
// Shapes drawn in a batch, each record (kind, pane x0, y0, x1, y1, shape number, x, y, result): kind 0 draws,
// 1 draws translated, into one window over `buffer`; the result is written back.
PROBE void probe_vfx_shape_batch(uint8_t* buffer, int32_t xMax, int32_t yMax, const uint8_t* table, int32_t* records,
                                 int32_t n) {
  WINDOW w{buffer, xMax, yMax, nullptr, nullptr};
  for (int32_t i = 0; i < n; ++i) {
    int32_t* r = records + 9 * i;
    PANE p{&w, r[1], r[2], r[3], r[4]};
    r[8] = r[0] ? VFX_shape_translate_draw(&p, table, r[5], r[6], r[7]) : VFX_shape_draw(&p, table, r[5], r[6], r[7]);
  }
}

// ---- Color: the palette and its tables (test_color.py) ----
#include <algorithm>

#include "Color/Color.h"

static std::vector<int32_t> paletteShown;  // where, start, count for each activatePalette

// Where a pointer points: buffer * 0x100000 + offset into one of the palette's buffers (0 rgb, 1 the black and white
// palette, 2 fadeDeltas, 3 the extra palettes, 4 the depth tables, 5 the fade tables, 6 the all fade tables, 7 the
// .pal data), -1 for null, -2 elsewhere. Sizes as the test reads them.
static int32_t paletteWhere(const Palette* p, const void* ptr) {
  if (!ptr) return -1;
  const uint8_t* bufs[8] = {p->rgb, p->bwPalette, reinterpret_cast<const uint8_t*>(p->fadeDeltas),
                            p->extractPalettes, reinterpret_cast<const uint8_t*>(p->depthTables), p->fadeTables,
                            p->allFadeTables, p->paletteData};
  const int64_t sizes[8] = {int64_t(p->numColors) * 3, 772, p->paletteSize, int64_t(p->numExtractPalettes) * 0x304,
                            (int64_t(p->numDepthAtHazeLevelTables) << (p->numDepthHazeEntriesShift & 31)) * 4,
                            int64_t(p->numFadeTables) * 256, int64_t(p->numAllFadeTables) * 256, p->paletteSize};
  const auto* a = static_cast<const uint8_t*>(ptr);
  for (int i = 0; i < 8; ++i)
    if (bufs[i] == a) return i * 0x100000;
  for (int i = 0; i < 8; ++i)
    if (bufs[i] && a > bufs[i] && a - bufs[i] <= sizes[i]) return i * 0x100000 + int32_t(a - bufs[i]);
  return -2;
}

PROBE Palette* probe_palette_new() {
  auto* p = new Palette;
  std::memset(static_cast<void*>(p), 0, sizeof *p);
  p->init();
  gamePalette = p;
  activatePaletteHook = [](const uint8_t* rgb, int32_t start, int32_t count) {
    paletteShown.insert(paletteShown.end(), {paletteWhere(gamePalette, rgb), start, count});
  };
  return p;
}
PROBE int32_t probe_palette_init(Palette* p, const char* name) { return p->init(name); }
PROBE void probe_palette_set_path(const char* path) { std::snprintf(palettePath, sizeof palettePath, "%s", path); }

// The fields in the original's order (0xb8 bytes as 46 numbers); a pointer is where it points.
PROBE void probe_palette_fields(const Palette* p, int32_t* out) {
  std::memset(out, 0, 46 * 4);
  out[0] = int32_t(uint16_t(p->numColors)) | int32_t(uint32_t(uint16_t(p->firstWord)) << 16);
  out[1] = paletteWhere(p, p->rgb);
  out[2] = int32_t(p->paletteSize);
  out[3] = paletteWhere(p, p->bwPalette);
  out[4] = paletteWhere(p, p->fadeDeltas);
  out[5] = paletteWhere(p, p->extractPalettes);
  out[6] = p->maxFadeDelta;
  out[7] = p->fadeReady;
  out[8] = p->fadeTarget;
  out[9] = p->fadeColor[0] | p->fadeColor[1] << 8 | p->fadeColor[2] << 16;
  out[10] = paletteWhere(p, p->depthTables);
  out[11] = p->numDepthAtHazeLevelTables;
  out[12] = paletteWhere(p, p->depthTable);
  out[13] = p->numDepthHazeEntries;
  out[14] = p->numDepthHazeEntriesShift;
  out[15] = p->hazePaletteOffset;
  std::memcpy(out + 16, p->paletteFileName, 48);
  out[28] = paletteWhere(p, p->paletteData);
  out[29] = p->field74;
  out[30] = p->numBitmapHazeLevelsCopy;
  out[31] = p->numBitmapHazeLevels;
  out[32] = p->numColorRanges;
  out[33] = p->numExtractPalettes;
  out[34] = p->colorRanges ? 1 : 0;
  out[35] = int32_t(p->numAllFadeTables);
  out[36] = int32_t(p->numFadeTables);
  out[37] = paletteWhere(p, p->fadeTables);
  out[38] = paletteWhere(p, p->allFadeTables);
  const int32_t tail[10] = {p->hazeShift, p->hazeOne, p->hazeHalf, p->minHazeDepth, p->maxHazeDepth,
                            p->altitudeShift, p->maxAltitude};
  std::memcpy(out + 39, tail, 7 * 4);
}

PROBE const uint8_t* probe_palette_buffer(const Palette* p, int32_t which) {
  const uint8_t* bufs[8] = {p->rgb, p->bwPalette, reinterpret_cast<const uint8_t*>(p->fadeDeltas),
                            p->extractPalettes, reinterpret_cast<const uint8_t*>(p->depthTables), p->fadeTables,
                            p->allFadeTables, p->paletteData};
  return bufs[which];
}

// Each color range as 11 numbers: its palette is this one (1), then the fields in order.
PROBE void probe_palette_ranges(const Palette* p, int32_t* out) {
  for (int32_t i = 0; i < p->numColorRanges; ++i, out += 11) {
    const ColorRange& r = p->colorRanges[i];
    const int32_t v[11] = {r.palette == p, r.lightSourceFlag, r.depthCueFlag, r.calcLightSource, r.calcDepthCue,
                           r.baseColorIndex, r.baseRed, r.baseGreen, r.baseBlue, r.maxLitColor, r.maxHazedColor};
    std::memcpy(out, v, sizeof v);
  }
}

// One call by number (test_color.py's OPS); `amount` in and out for the fades.
PROBE int32_t probe_palette_op(Palette* p, int32_t op, int32_t a, int32_t b, float f, int32_t c, const uint8_t* data,
                               float* amount) {
  switch (op) {
    case 0: return paletteWhere(p, p->getHazePalette(a));
    case 1: return p->hazePercentAtDepth(f);
    case 2: return paletteWhere(p, p->depthHazedShadePalette(a, f));
    case 3: return p->depthHazedShade(a, b, f, c);
    case 4: return p->findColorRange(a);
    case 5: return p->findLightToDarkColorRange(a);
    case 6: p->recalculateDepthVsHazeInfo(a); return 0;
    case 7: p->fadeToPalette(*amount, data); return 0;
    case 8: p->fadeToColor(*amount, int8_t(a), int8_t(b), int8_t(c)); return 0;
    case 9: p->fadeToOriginalPalette(*amount); return 0;
    case 10: p->fadeToBlackAndWhite(*amount); return 0;
    case 11: p->activate(a, b); return 0;
    case 12: p->animate(a, b); return 0;
    case 13: p->tweakPalette(a, b, reinterpret_cast<const VFX_RGB*>(data)); return 0;
    case 14: p->copyNormalToExtractPalette(a); return 0;
    case 15: return p->loadPalette();
    case 16: return p->loadBWPalette();
    case 17: return p->loadExtractPalette();
    case 18: p->fullCycleOff(); return 0;
    case 19: return p->savePalette();
    case 20: return p->saveBWPalette();
    case 21: return p->saveExtractPalette();
    case 22: return p->saveFadePalettes();
    case 23: p->addFadePalette(); return 0;
    case 24: p->removeFadePalette(a); return 0;
    case 25: p->addExtractPalette(); return 0;
    case 26: p->removeExtractPalette(a); return 0;
  }
  return 0;
}

PROBE void probe_palette_statics(int32_t* out) {
  out[0] = Palette::lastMinDepth;
  out[1] = Palette::lastMaxDepth;
  out[2] = Palette::lastHazePercent;
}
PROBE int32_t probe_palette_shown(int32_t* out, int32_t max) {
  const int32_t n = int32_t(paletteShown.size());
  std::memcpy(out, paletteShown.data(), size_t(std::min(n, max)) * 4);
  paletteShown.clear();
  return n;
}

// ---- Fonts: VFX's bitmap fonts (test_vfx_fonts.py) and the line font (test_font.py) ----
#include "Engine/font.h"

PROBE int32_t probe_vfx_font_height(const uint8_t* font) { return VFX_font_height(font); }
PROBE int32_t probe_vfx_character_width(const uint8_t* font, int32_t c) { return VFX_character_width(font, c); }
PROBE int32_t probe_vfx_character_draw(int32_t pane, int32_t x, int32_t y, const uint8_t* font, int32_t c,
                                       const uint8_t* xlat) {
  return VFX_character_draw(&probePanes[pane], x, y, font, c, xlat);
}
PROBE int32_t probe_vfx_string_draw(int32_t pane, int32_t x, int32_t y, const uint8_t* font, const char* s,
                                    const uint8_t* xlat) {
  return VFX_string_draw(&probePanes[pane], x, y, font, s, xlat);
}

// Where a pointer into the font's file is: -1 the not-looked-up marker, 0 null, else 0x10000 plus its offset.
static int32_t fontWhere(const Font* f, const uint8_t* p) {
  if (p == Font::NOT_LOOKED_UP) return -1;
  if (!p) return 0;
  return 0x10000 + int32_t(p - f->data);
}
PROBE Font* probe_font_new() {
  auto* f = new Font;
  return f;
}
PROBE void probe_font_set_path(const char* path) { std::snprintf(fontPath, sizeof fontPath, "%s", path); }
PROBE int32_t probe_font_init(Font* f, const char* name) { return f->init(name); }
// x, y, color, height, the scale's bits, field14, scaled, data (1 when set), then the 256 letters (fontWhere).
PROBE void probe_font_fields(const Font* f, int32_t* out) {
  out[0] = f->x;
  out[1] = f->y;
  out[2] = int32_t(f->color);
  out[3] = f->height;
  std::memcpy(out + 4, &f->scale, 4);
  out[5] = f->field14;
  out[6] = f->scaled;
  out[7] = f->data != nullptr;
  for (int i = 0; i < 256; ++i) out[8 + i] = fontWhere(f, f->letters[i]);
}
PROBE void probe_font_set(Font* f, int32_t x, int32_t y, uint32_t color, float scale, int32_t scaled) {
  f->x = x;
  f->y = y;
  f->color = color;
  f->scale = scale;
  f->scaled = scaled;
}
// One call by number (test_font.py's OPS); pane -1 is null.
PROBE int32_t probe_font_op(Font* f, int32_t op, int32_t a, int32_t b, const char* text, int32_t color,
                            int32_t pane) {
  PANE* p = pane < 0 ? nullptr : &probePanes[pane];
  switch (op) {
    case 0: return fontWhere(f, f->find(uint8_t(a)));
    case 1: return fontWhere(f, f->findLetter(uint8_t(a)));
    case 2: return f->printWidth(uint8_t(a));
    case 3: return f->printWidth(text, a);
    case 4: return f->print(uint8_t(a), p);
    case 5: f->print(text, color, p); return 0;
    case 6: f->print(a, b, text, color, p); return 0;
    case 7: return f->printToNewline(text, color, p);
    case 8: return f->printToNewline(a, b, text, color, p);
  }
  return 0;
}

// ---- The game's sprite drawing (test_sprites.py, test_alpha_palette.py) ----
#include "Vfx/sprites.h"
#include "sprite/vfxshape.h"

static uint8_t spriteLookaside[256];

PROBE void probe_sprite_lookaside(const uint8_t* table) {
  std::memcpy(spriteLookaside, table, 256);
  AG_shape_lookaside(spriteLookaside);
}
PROBE void probe_alpha_table_set(const uint8_t* table) { std::memcpy(AlphaTable, table, sizeof AlphaTable); }
PROBE void probe_alpha_table_get(uint8_t* out, uint8_t* special) {
  std::memcpy(out, AlphaTable, sizeof AlphaTable);
  std::memcpy(special, SpecialColor, sizeof SpecialColor);
}
PROBE void probe_alpha_init(VFX_RGB* palette) { InitAlphaLookup(palette); }
PROBE int32_t probe_find_closest(VFX_RGB* palette, int32_t r, int32_t g, int32_t b) {
  return FindClosest(palette, r, g, b);
}

// Records of 12: kind, the pane's x0, y0, x1, y1, then up to six arguments a..f, and one spare. Kinds: 0
// AG_shape_draw, 1 AG_shape_translate_draw (shape a at (b, c)); 2 AG_pixel_write (a, b, color c); 3 AG_shape_fill,
// 4 AG_shape_translate_fill (as 0); 5 AG_shape_transform, 6 AG_shape_translate_transform (shape a at (b, c), flip
// d, full size e, into `temp`); 7 CopySprite (`source` at (a, b), c by d, flip e, full size f); 8 AG_StatusBar
// (a, b to c, d, color e, fill f); 9 DrawTransparent (`source` as a window e + 1 by f + 1, at (a, b), c by d; its
// result kept in the spare); 10 fastShapeDraw (shape a at (b, c), recolored through lookaside when d); 11 VFX_nTile_draw (the
// table as a tile at (b, c); d 0 copies, -1 fills, 1 recolors through lookaside).
PROBE void probe_sprite_batch(uint8_t* buffer, int32_t xMax, int32_t yMax, uint8_t* table, int32_t* records,
                              int32_t n, uint8_t* temp, uint8_t* source) {
  WINDOW w{buffer, xMax, yMax, nullptr, nullptr};
  for (int32_t i = 0; i < n; ++i) {
    int32_t* r = records + 12 * i;
    PANE p{&w, r[1], r[2], r[3], r[4]};
    switch (r[0]) {
      case 0: AG_shape_draw(&p, table, r[5], r[6], r[7]); break;
      case 1: AG_shape_translate_draw(&p, table, r[5], r[6], r[7]); break;
      case 2: AG_pixel_write(&p, r[5], r[6], uint32_t(r[7])); break;
      case 3: AG_shape_fill(&p, table, r[5], r[6], r[7]); break;
      case 4: AG_shape_translate_fill(&p, table, r[5], r[6], r[7]); break;
      case 5: AG_shape_transform(&p, table, r[5], r[6], r[7], temp, r[8], r[9]); break;
      case 6: AG_shape_translate_transform(&p, table, r[5], r[6], r[7], temp, r[8], r[9]); break;
      case 7: CopySprite(&p, source, r[5], r[6], r[7], r[8], r[9], r[10]); break;
      case 8: AG_StatusBar(&p, r[5], r[6], r[7], r[8], r[9], r[10]); break;
      case 9: {
        WINDOW s{source, r[9], r[10], nullptr, nullptr};
        r[11] = DrawTransparent(&p, &s, r[5], r[6], r[7], r[8]);
        break;
      }
      case 10: r[11] = fastShapeDraw(&p, table, r[5], r[6], r[7], r[8] ? lookaside : nullptr, 0); break;
      case 11: {
        uint8_t* mode = r[8] == 1 ? lookaside : reinterpret_cast<uint8_t*>(intptr_t(r[8]));
        r[11] = VFX_nTile_draw(&p, table, r[6], r[7], mode);
        break;
      }
    }
  }
}

// Shape::init on a block: the result and the fields, as offsets into the block (-1 for null).
PROBE int32_t probe_shape_init(uint8_t* block, int32_t size, int32_t* out) {
  Shape s;
  s.frameList = reinterpret_cast<uint8_t*>(1);  // to see which results leave it
  const int32_t r = s.init(block, reinterpret_cast<AppearanceType*>(0x1234), size);
  out[0] = s.frameList == reinterpret_cast<uint8_t*>(1) ? -2 : s.frameList ? int32_t(s.frameList - block) : -1;
  out[1] = s.stupidHeader ? int32_t(s.stupidHeader - block) : -1;
  out[2] = s.owner ? 1 : 0;
  return r;
}

// VFX_shape_scan on a window of `buffer`, a pane of it, into `out` (or only counting, when null).
PROBE int32_t probe_shape_scan(uint8_t* buffer, int32_t xMax, int32_t yMax, int32_t x0, int32_t y0, int32_t x1,
                               int32_t y1, int32_t background, int32_t x, int32_t y, uint8_t* out) {
  WINDOW w{buffer, xMax, yMax, nullptr, nullptr};
  PANE p{&w, x0, y0, x1, y1};
  return VFX_shape_scan(&p, uint8_t(background), x, y, out);
}

// ---- The picture readers and the screenshot writers (docs/pictures.md).
#include "Engine/Writegif.h"
#include "Lib/writefolder.h"

// kind 0 GIF, 1 PCX, 2 ILBM: drawn into a probe pane.
PROBE int32_t probe_vfx_picture_draw(int32_t kind, int32_t pane, const uint8_t* file, uint32_t size, uint8_t* work) {
  PANE* p = &probePanes[pane];
  if (kind == 0) return VFX_GIF_draw(p, file, work, size);
  if (kind == 1) return VFX_PCX_draw(p, file, size);
  return VFX_ILBM_draw(p, file, size);
}
PROBE void probe_vfx_picture_palette(int32_t kind, const uint8_t* file, uint32_t size, uint8_t* out) {
  if (kind == 0) VFX_GIF_palette(file, out, size);
  else if (kind == 1) VFX_PCX_palette(file, int32_t(size), out);
  else VFX_ILBM_palette(file, out, size);
}
PROBE uint32_t probe_vfx_picture_resolution(int32_t kind, const uint8_t* file, uint32_t size) {
  if (kind == 0) return VFX_GIF_resolution(file, size);
  if (kind == 1) return VFX_PCX_resolution(file, size);
  return VFX_ILBM_resolution(file, size);
}
PROBE void probe_vfx_picture_statics(uint8_t* out) { VFX_picture_statics(out); }
PROBE void probe_vfx_picture_statics_set(const uint8_t* in) { VFX_picture_statics_set(in); }

PROBE void probe_write_folder(const char* folder) { setWriteFolder(folder ? folder : ""); }
// gamePalette as `numColors` colors at `rgb` (none when rgb is null).
PROBE void probe_tga_palette(uint8_t* rgb, int32_t numColors) {
  alignas(Palette) static unsigned char block[sizeof(Palette)];  // not through Palette's new (the game's heap)
  auto* p = reinterpret_cast<Palette*>(block);
  p->rgb = rgb;
  p->numColors = int16_t(numColors);
  gamePalette = rgb ? p : nullptr;
}
PROBE void probe_write_tga(int32_t which, const char* name, const uint8_t* image, uint32_t width, uint32_t height) {
  if (which == 0) writeTGA8Bit(name, image, width, height);
  else writeTGA(name, image, width, height);
}

#include "Vfx/canvas.h"

// ---- Shape tables' registration (Vfx/canvas.h, docs/sprites.md "Damaged shapes"): the tests register each table
// they hand the port, as the game's loaders do.
PROBE void probe_table_register(const void* base, uint32_t size) { sprites::registerTable(base, size); }
PROBE void probe_table_forget(const void* base) { sprites::forgetTable(base); }
PROBE uint32_t probe_tables_stale() { return sprites::staleTables(); }
PROBE uint32_t probe_tables_count() { return uint32_t(sprites::registeredTables()); }
PROBE void probe_tables_assert(int32_t on) { sprites::assertOnStaleTables(on != 0); }

// ---- The draw list (docs/drawlist.md): the pool, one list, its elements made from the test's arguments, and the
// bookkeeping read back in the original's layout (pointers as offsets or indexes).
#include "Camera/camera.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Lib/Heap.h"

static ElementBuffer probeList;  // static, as the original's operator new takes systemHeap
static Camera probeEye;
static uint8_t probeTempBuffer[0x1fa40];

static float probeFloat(int32_t bits) {
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}
static uint32_t probeBits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

PROBE int32_t probe_dl_pool_init(int32_t size) { return ElementPool::init(size); }
PROBE void probe_dl_pool_free() { ElementPool::free(); }
PROBE void probe_dl_pool_reset() { ElementPool::reset(); }
// An element's place in the pool as the original's offset (the port's is twice it, FIX (A)); -1 for none.
PROBE int32_t probe_dl_offset(const void* e) {
  if (!e) return -1;
  return int32_t((static_cast<const uint8_t*>(e) - ElementPool::poolHeap->getHeapPtr()) / 2);
}
PROBE int32_t probe_dl_pool_add(int32_t bytes) { return probe_dl_offset(ElementPool::addElement(bytes)); }
PROBE void probe_dl_pool_state(int32_t* out) {
  out[0] = ElementPool::size;
  out[1] = ElementPool::dataEdge;
  out[2] = ElementPool::elementCount;
}

// The view's zoom (eye+0xe0), the names' block, the counters, the temp buffer (set, as the original's is).
PROBE void probe_dl_setup(int32_t zoom) {
  probeEye.cameraScale = zoom;
  eye = &probeEye;
  tempBuffer = probeTempBuffer;
  globalPane = &probePanes[0];
}
PROBE void probe_dl_globals(int32_t* out, uint8_t* names) {
  out[0] = numElements;
  out[1] = MaxObjectsDrawn;
  std::memcpy(names, CurrentVFXNames, CURRENT_VFX_BYTES);
}
PROBE void probe_dl_set_globals(int32_t elements, int32_t maxObjects, const uint8_t* names) {
  numElements = elements;
  MaxObjectsDrawn = maxObjects;
  std::memcpy(CurrentVFXNames, names, CURRENT_VFX_BYTES);
}

PROBE int32_t probe_dl_list_init(int32_t maxElements, int32_t maxGroups) {
  probeList = ElementBuffer{};
  return probeList.init(maxElements, 0, maxGroups);
}
PROBE void probe_dl_list_free() { probeList.free(); }
// 0 reset, 1 openGroup(), 2 openGroup(a, b), 3 sort, 4 draw.
PROBE void probe_dl_list_op(int32_t op, int32_t a, int32_t b) {
  switch (op) {
    case 0: probeList.reset(); break;
    case 1: probeList.openGroup(); break;
    case 2: probeList.openGroup(a, b); break;
    case 3: probeList.sort(); break;
    case 4: probeList.draw(); break;
  }
}
PROBE void probe_dl_add(void* e) { probeList.add(static_cast<Element*>(e)); }
// maxElements, count, maxGroups, numGroups, the open group's index, the last order entry's index; then `groups`
// groups (count, first, last, depth, start, sortable, whether its buffer is the list); then the order (as group
// indexes) and the elements (as pool offsets). Returns the words written.
PROBE int32_t probe_dl_list_state(int32_t groups, uint32_t* out) {
  ElementBuffer& b = probeList;
  uint32_t* o = out;
  *o++ = uint32_t(b.maxElements);
  *o++ = uint32_t(b.count);
  *o++ = uint32_t(b.maxGroups);
  *o++ = uint32_t(b.numGroups);
  *o++ = uint32_t(b.current - b.groups);
  *o++ = uint32_t(b.lastGroup - b.order());
  for (int32_t i = 0; i < groups; ++i) {
    const ElementGroup& g = b.groups[i];
    *o++ = uint32_t(g.count);
    *o++ = probeBits(g.first);
    *o++ = probeBits(g.last);
    *o++ = probeBits(g.depth);
    *o++ = uint32_t(g.start);
    *o++ = uint32_t(g.sortable);
    *o++ = g.buffer == &b ? 1u : 0u;
  }
  for (int32_t i = 0; i < b.numGroups; ++i) *o++ = uint32_t(b.order()[i] - b.groups);
  for (int32_t i = 0; i < b.count; ++i) *o++ = uint32_t(probe_dl_offset(b.elements[i]));
  return int32_t(o - out);
}

// An element made in the pool: 0 line, 1 ellipse, 2 pane (a[0] the probe's pane), 3 delta, 4 VFX, 5 VFX from floats.
// The arguments as the original's constructor takes them (floats as their bits), the tables apart.
PROBE void* probe_dl_new(int32_t kind, const int32_t* a, uint8_t* shapes, uint8_t* table) {
  switch (kind) {
    case 0: {
      const vector_2d from{probeFloat(a[0]), probeFloat(a[1])}, to{probeFloat(a[2]), probeFloat(a[3])};
      return new LineElement(from, to, a[4], table, a[5], a[6]);
    }
    case 1: {
      const vector_2d c{probeFloat(a[0]), probeFloat(a[1])}, ax{probeFloat(a[2]), probeFloat(a[3])};
      return new EllipseElement(c, ax, a[4], a[5]);
    }
    case 2: return new PaneElement(&probePanes[a[0]], a[1], a[2], a[3], a[4], a[5], a[6]);
    case 3: return new DeltaElement(shapes, a[0], a[1], a[2], a[3], table, a[4], a[5]);
    case 4: return new VFXElement(shapes, a[0], a[1], a[2], a[3], table, a[4], a[5]);
    case 5: return new VFXElement(shapes, probeFloat(a[0]), probeFloat(a[1]), a[2], a[3], table, a[4], a[5]);
  }
  return nullptr;
}
PROBE void probe_dl_names(void* e, const char* names) {
  auto* v = static_cast<VFXElement*>(e);
  std::memcpy(v->name, names, 8);
  std::memcpy(v->type, names + 8, 8);
}
// The element's words from +4 in the original's layout, its pointers as 0.
PROBE int32_t probe_dl_element(int32_t kind, const void* e, uint32_t* out) {
  const auto* el = static_cast<const Element*>(e);
  uint32_t* o = out;
  *o++ = probeBits(el->depth);
  *o++ = uint32_t(el->active);
  switch (kind) {
    case 0: {
      const auto* l = static_cast<const LineElement*>(e);
      *o++ = probeBits(l->from.x), *o++ = probeBits(l->from.y), *o++ = probeBits(l->to.x), *o++ = probeBits(l->to.y);
      *o++ = uint32_t(l->color), *o++ = uint32_t(l->drawn), *o++ = 0;
      break;
    }
    case 1: {
      const auto* l = static_cast<const EllipseElement*>(e);
      *o++ = probeBits(l->center.x), *o++ = probeBits(l->center.y), *o++ = probeBits(l->axes.x);
      *o++ = probeBits(l->axes.y), *o++ = uint32_t(l->color);
      break;
    }
    case 2: {
      const auto* p = static_cast<const PaneElement*>(e);
      *o++ = 0, *o++ = uint32_t(p->x), *o++ = uint32_t(p->y), *o++ = uint32_t(p->left), *o++ = uint32_t(p->top);
      *o++ = uint32_t(p->width), *o++ = uint32_t(p->height);
      break;
    }
    case 3: {
      const auto* d = static_cast<const DeltaElement*>(e);
      *o++ = 0, *o++ = uint32_t(d->frame), *o++ = uint32_t(d->x), *o++ = uint32_t(d->y), *o++ = uint32_t(d->flip);
      *o++ = 0, *o++ = uint32_t(d->field24), *o++ = uint32_t(d->field28);
      break;
    }
    default: {
      const auto* v = static_cast<const VFXElement*>(e);
      *o++ = 0, *o++ = uint32_t(v->frame), *o++ = uint32_t(v->x), *o++ = uint32_t(v->y), *o++ = uint32_t(v->flip);
      *o++ = 0, *o++ = uint32_t(v->direct), *o++ = uint32_t(v->scale);
      std::memcpy(o, v->name, 16);
      o += 4;
      break;
    }
  }
  return int32_t(o - out);
}
PROBE void probe_dl_draw_one(void* e) { static_cast<Element*>(e)->draw(); }
PROBE int32_t probe_dl_scale_draw(uint8_t* shapes, uint32_t frame, int32_t x, int32_t y, int32_t flip,
                                  uint8_t* table, int32_t last) {
  return scaleDraw(shapes, frame, x, y, flip, table, last);
}

// --- The shell (MC1-38): ParseCommandLine and the palette, gui/asystem.cpp ---
#include "gui/asystem.h"

namespace {
aSystem* probeApp() {
  if (!application) application = new aSystem;
  return application;
}
uint64_t clockNow = 0, clockStep = 1;
uint64_t probeCounter() { return clockNow += clockStep; }
}  // namespace

// The words split in place; the -mission/+ number, the -load copy (or ""), and the network game's address (or "")
// with 1 when it would start.
PROBE int32_t probe_parse_command_line(char* line, int32_t* segment, char* pak, char* address, int32_t size) {
  static char* started = nullptr;
  static bool called = false;
  called = false;
  started = nullptr;
  shell.globalGameSegment = *segment;
  delete[] shell.startupPakFile;
  shell.startupPakFile = nullptr;
  const auto savedStart = gameHooks.startMultiplayerGame;
  gameHooks.startMultiplayerGame = [](char* a) {
    called = true;
    started = a;
    return int32_t(0);
  };
  ParseCommandLine(line);
  gameHooks.startMultiplayerGame = savedStart;
  *segment = shell.globalGameSegment;
  std::snprintf(pak, size_t(size), "%s", shell.startupPakFile ? shell.startupPakFile : "");
  // The address as an offset into the line (the original's is a pointer into its own copy): -1 none, -2 not a word
  // of the line (a number from the frame's slots, docs/shell.md).
  int32_t at = -1;
  if (called) {
    const uintptr_t a = reinterpret_cast<uintptr_t>(started), b = reinterpret_cast<uintptr_t>(line);
    at = a >= b && a - b <= 0x10000 ? int32_t(a - b) : -2;
  }
  std::snprintf(address, size_t(size), "%d", at);
  return called ? 1 : 0;
}

// The screen's colors: in, the state before; then the palette as set (768), LogicalPalette's entries and the DIB
// colors (1024 each), the gamma level, the window or full screen, and a movie in a window.
PROBE void probe_shell_set(const uint8_t* palette, const uint8_t* entries, const uint8_t* dib, int32_t gamma,
                           int32_t fullScreen, int32_t movieWindow, int32_t outputReady) {
  aSystem* a = probeApp();
  std::memcpy(a->palette, palette, sizeof a->palette);
  std::memcpy(shell.paletteEntries, entries, sizeof shell.paletteEntries);
  std::memcpy(shell.dibColors, dib, sizeof shell.dibColors);
  a->gamma = gamma;
  shell.gFullScreen = fullScreen;
  a->smackerWindow = movieWindow ? reinterpret_cast<aSmackerWindow*>(a) : nullptr;  // only tested for none
  shell.gOutputReady = outputReady;
}
PROBE void probe_shell_get(uint8_t* palette, uint8_t* entries, uint8_t* dib, int32_t* gamma) {
  aSystem* a = probeApp();
  std::memcpy(palette, a->palette, sizeof a->palette);
  std::memcpy(entries, shell.paletteEntries, sizeof shell.paletteEntries);
  std::memcpy(dib, shell.dibColors, sizeof shell.dibColors);
  *gamma = a->gamma;
}
PROBE int32_t probe_shell_tweak(int32_t first, int32_t count, const uint8_t* rgb, int32_t sixBit) {
  return probeApp()->tweakDDPalette(first, count, rgb, sixBit);
}
// level -1: the step to the next level (gammaCorrectCurrentPalette()).
PROBE void probe_shell_gamma(int32_t level) {
  if (level < 0)
    probeApp()->gammaCorrectCurrentPalette();
  else
    probeApp()->gammaCorrectCurrentPalette(level);
}
// The fade, on a clock that moves `step` counts at each reading, `perSecond` counts a second; each step's
// LogicalPalette entries (1024 bytes) into `steps`, at most `room` of them; returns how many steps.
namespace {
uint8_t* fadeSteps = nullptr;
int32_t fadeRoom = 0, fadeCount = 0;
}  // namespace
PROBE int32_t probe_shell_fade(uint64_t start, uint64_t step, uint64_t perSecond, uint8_t* steps, int32_t room) {
  clockNow = start;
  clockStep = step;
  fadeSteps = steps;
  fadeRoom = room;
  fadeCount = 0;
  display.counter = probeCounter;
  display.present = [](const uint8_t*, int32_t, int32_t, const uint8_t*) {
    if (fadeCount < fadeRoom) std::memcpy(fadeSteps + size_t(fadeCount) * 1024, shell.paletteEntries, 1024);
    ++fadeCount;
  };
  static uint8_t screen[4];
  uint8_t* before = shell.offScreenPointer;
  shell.offScreenPointer = screen;  // the fade shows each step when there is a screen
  shell.countsPerSecond = perSecond;
  probeApp()->fadeDownCurrentPalette();
  shell.offScreenPointer = before;
  display = headlessDisplay();
  return fadeCount;
}
// activatePalette; then the held colors (0x300, or all 0xee with none held), their count and first.
PROBE void probe_shell_activate(const uint8_t* rgb, int32_t first, int32_t count, uint8_t* held, int32_t* entries,
                                int32_t* firstOut) {
  if (!guiHeap) {
    guiHeap = new UserHeap;
    guiHeap->init(0x10000, "GuiHeap");
  }
  probeApp()->activatePalette(rgb, first, count);
  if (shell.paletteRgb)
    std::memcpy(held, shell.paletteRgb, 0x300);
  else
    std::memset(held, 0xee, 0x300);
  *entries = shell.globalEntries;
  *firstOut = shell.globalFirst;
  if (shell.paletteRgb) guiHeap->free(shell.paletteRgb);
  shell.paletteRgb = nullptr;
  shell.globalEntries = shell.globalFirst = 0;
}

// add (op 1) or remove (op 0) a callback (any value, 0 too), then the count and the 99 slots.
// The call's result.
PROBE int32_t probe_shell_callback(int32_t op, uint32_t value, int32_t* count, uint32_t* slots) {
  aSystem* a = probeApp();
  auto* cb = reinterpret_cast<aCallback*>(uintptr_t(value));
  int32_t result = 0;
  if (op == 1)
    result = a->addCallback(cb);
  else if (op == 0)
    result = a->removeCallback(cb);
  else {
    a->numCallbacks = 0;
    for (auto& c : a->callbacks) c = nullptr;
  }
  *count = a->numCallbacks;
  for (int i = 0; i < 99; ++i) slots[i] = uint32_t(reinterpret_cast<uintptr_t>(a->callbacks[i]));
  return result;
}

// ---- The game's events and cursor (MC1-39): test_input.py ----
#include <map>
#include <type_traits>
#include "gui/aobject.h"
#include "gui/smuti.h"
#include "gui/events.h"
#include "mission/mission.h"
#include "Object/gameobj.h"
#include "Object/team.h"
#include "gui/mouse.h"
#include "gui/winput.h"

namespace {
// What the port did, in the order it did it, as test_input.py records the original's: each call a code and a value,
// each event handed on in the original's 0x28-byte layout (objects by their emulator address).
std::vector<int32_t> inputCalls;
std::vector<uint8_t> inputEvents;
Scenario probeScenario;
InterfaceObject probeInterface;
Mission probeMission;
std::vector<uint32_t> objectIds, objectFinds, objectParents;
bool probeTactical = false;

enum : int32_t {
  CALL_BETTY = 1, CALL_HEAL, CALL_DEADEYE, CALL_REVEAL, CALL_DISABLE, CALL_KILL, CALL_INTERFACE, CALL_HANDLE,
  CALL_ENTER, CALL_LEAVE, CALL_BEEP, CALL_BRING_TO_FRONT
};

void call(int32_t code, int32_t value);
void logEvent(const aEvent* e);
uint32_t lookup(const std::vector<uint32_t>& table, uint32_t id);

// Each of test_input.py's objects (its emulator address the id): a real aObject, its virtual functions recording
// what the shell calls, as the original side's vtable does. Made once, never freed (no port, no frame).
class ProbeObject : public aObject {
 public:
  static void* operator new(size_t size) { return ::operator new(size); }
  static void operator delete(void* p) { ::operator delete(p); }
  explicit ProbeObject(uint32_t i) : id(i) {}
  ~ProbeObject() override { parent = nullptr; }  // never destroyed as an aObject (the map keeps them)
  aObject* findObject(int32_t, int32_t) override;
  void handleEvent(aEvent* e) override {
    call(CALL_HANDLE, int32_t(id));
    logEvent(e);
  }
  void enter() override { call(CALL_ENTER, int32_t(id)); }
  void leave() override { call(CALL_LEAVE, int32_t(id)); }
  void bringToFront(int32_t v) override { call(CALL_BRING_TO_FRONT, int32_t(id) + v); }
  uint32_t id;
};
std::map<uint32_t, ProbeObject*> probeObjects;

uint32_t idOf(const aObject* o) {
  if (!o) return 0;
  return static_cast<const ProbeObject*>(o)->id;
}
aObject* objectOf(uint32_t id) {
  if (id == 0) return nullptr;
  ProbeObject*& p = probeObjects[id];
  if (!p) p = new ProbeObject(id);
  return p;
}
aObject* ProbeObject::findObject(int32_t, int32_t) { return objectOf(lookup(objectFinds, id)); }

void logEvent(const aEvent* e) {
  uint8_t b[0x28];
  std::memcpy(b + 0x00, &e->type, 4);
  const uint32_t object = idOf(e->object);
  std::memcpy(b + 0x04, &object, 4);
  b[0x08] = e->left; b[0x09] = e->middle; b[0x0a] = e->right; b[0x0b] = e->alt; b[0x0c] = e->ctrl;
  b[0x0d] = e->shift; b[0x0e] = e->key; b[0x0f] = 0;
  std::memcpy(b + 0x10, &e->scanCode, 2);
  b[0x12] = b[0x13] = 0;
  std::memcpy(b + 0x14, &e->x, 4);
  std::memcpy(b + 0x18, &e->y, 4);
  std::memcpy(b + 0x1c, &e->wParam, 4);
  std::memcpy(b + 0x20, &e->lParam, 4);
  std::memcpy(b + 0x24, &e->field24, 4);
  inputEvents.insert(inputEvents.end(), b, b + 0x28);
}

void call(int32_t code, int32_t value) {
  inputCalls.push_back(code);
  inputCalls.push_back(value);
}

uint32_t lookup(const std::vector<uint32_t>& table, uint32_t id) {
  for (size_t i = 0; i < objectIds.size(); ++i)
    if (objectIds[i] == id) return table[i];
  return 0;
}

// The cheat keys' home team (Ctrl+Alt+D and K, the real disableHomeTeamTargets and killHomeTeamTargets): one unit,
// its pilot's last target a unit that logs CALL_DISABLE when shut down and CALL_KILL at the first of each kill's 100
// hits.
class InputUnit : public BigGameObject {
 public:
  int32_t hits = 0;
  MechWarrior* getPilot() override { return reinterpret_cast<MechWarrior*>(this); }  // (any pilot: never read)
  int32_t calcHitLocation(GameObject*, int32_t, int32_t, int32_t) override { return 0; }
  int32_t handleWeaponHit(_WeaponShotInfo*, int32_t) override {
    if (hits++ % 100 == 0) call(CALL_KILL, 0);
    return 0;
  }
};
InputUnit* inputUnit() {
  auto* raw = static_cast<uint8_t*>(std::calloc(1, 16 + sizeof(InputUnit)));  // (its block's header: 0)
  auto* u = ::new (raw + 16) InputUnit;
  u->objectClass = 2;
  return u;
}
Team inputHome;
int32_t inputRoster[1] = {1};

void inputHooks() {
  static InputUnit* const unit = inputUnit();
  static InputUnit* const target = inputUnit();
  inputHome.rosterSize = 1;
  inputHome.roster = inputRoster;
  homeTeam = &inputHome;
  teamHooks.moverFromPartId = [](int32_t) -> GameObject* { return unit; };
  teamHooks.lastTarget = [](MechWarrior*) -> GameObject* { return target; };
  teamHooks.disable = [](GameObject*, int32_t) { call(CALL_DISABLE, 0); };
  eventHooks.playBettySample = [](int32_t s) { call(CALL_BETTY, s); };
  interfaceHooks.called = [](uint32_t address, int32_t, int32_t, int32_t, int32_t) {
    if (address == 0x6c88c0) call(CALL_HEAL, 0);
    if (address == 0x6c8a20) call(CALL_DEADEYE, 0);
  };
  eventHooks.revealAll = [] { call(CALL_REVEAL, 0); };
  interfaceHooks.handleEvent = [](aEvent* e) {
    call(CALL_INTERFACE, 0);
    logEvent(e);
  };
  eventHooks.isTacticalMapObject = [](aObject*) { return probeTactical; };
  display.beep = [] { call(CALL_BEEP, 0); };
}

// The globals test_input.py sets and reads, in this order.
void stateIO(int32_t* s, bool set) {
  aSystem* a = probeApp();
  auto io = [&](int i, auto& v) {
    if (set)
      v = static_cast<std::remove_reference_t<decltype(v)>>(s[i]);
    else
      s[i] = int32_t(v);
  };
  auto ptr = [&](int i, auto*& p, auto* standIn) {
    if (set)
      p = s[i] ? standIn : nullptr;
    else
      s[i] = p ? 1 : 0;
  };
  auto obj = [&](int i, aObject*& p) {
    if (set)
      p = objectOf(uint32_t(s[i]));
    else
      s[i] = int32_t(idOf(p));
  };
  io(0, shell.applicationActive);
  io(1, events.cheatsOn);
  ptr(2, events.scenario, &probeScenario);
  io(3, events.turn);
  if (set)
    events.MPlayer = s[4] ? static_cast<void*>(&testMultiPlayer()) : nullptr;
  else
    s[4] = events.MPlayer ? 1 : 0;
  io(5, events.CheatPointer);
  io(6, events.CantTouchThis);
  io(7, events.CantBlowSalvage);
  io(8, events.BunnyStrikesOn);
  io(9, events.Duh);
  io(10, shell.andyFramerate);
  io(11, events.oldMouseX);
  io(12, events.oldMouseY);
  io(13, events.leftMouseButtonDown);
  io(14, events.rightMouseButtonDown);
  if (set) {
    mouse.AG_mouseX = s[15];
    mouse.AG_mouseY = s[16];
  } else {
    s[15] = mouse.AG_mouseX;
    s[16] = mouse.AG_mouseY;
  }
  obj(17, events.screenWindow);
  ptr(18, events.mission, &probeMission);
  io(19, events.EventsToMissionResultsScreen);
  if (set)
    events.theInterface = s[20] ? &probeInterface : nullptr;
  else
    s[20] = events.theInterface ? 1 : 0;
  obj(21, events.featureScreen);
  io(22, events.featureScreenDone);
  io(23, events.gamePaused);
  io(24, events.gameAsked);
  io(25, events.scenarioResult);
  if (set)
    events.keySetting = char(s[26]);
  else
    s[26] = int32_t(uint8_t(events.keySetting));
  io(27, events.QueuePlayerOrders);
  io(28, events.drawTerrainGrid);
  io(29, events.displayProfileData);
  io(30, events.forceGatesClosed);
  io(31, shell.lockFrameRate);
  io(32, a->gamma);
  io(33, events.recordClicks);
}
}  // namespace

// The globals in (set 1) or out (set 0): INPUT_STATE values, then the scenario's four, the mission's two (its results
// screen by id), the 128 cheat characters, and the aSystem's grabbed, text, current and modal objects, cursor,
// cursorType, +0xae0, mouseFrame, the scroll box's four.
// The interface's test seam let go (InterfaceHooks::handleEvent), at the test's end.
PROBE void probe_input_unhook() { interfaceHooks.handleEvent = nullptr; }

PROBE void probe_input_state(int32_t set, int32_t* s, int32_t* scenario, int32_t* mission, uint8_t* cheatKey,
                             int32_t* app) {
  inputHooks();
  stateIO(s, set != 0);
  aSystem* a = probeApp();
  if (set) {
    probeScenario.noise = scenario[0];
    probeScenario.noiseOdds = scenario[1];
    probeScenario.turnsA = scenario[2];
    probeScenario.turnsB = scenario[3];
    probeMission.resultsScreen = objectOf(uint32_t(mission[0]));
    probeMission.over = mission[1];
    std::memcpy(events.CheatKey, cheatKey, 128);
    a->grabbedObjectValue = objectOf(uint32_t(app[0]));
    a->textObjectValue = objectOf(uint32_t(app[1]));
    a->currentObjectValue = objectOf(uint32_t(app[2]));
    a->modalObjectValue = objectOf(uint32_t(app[3]));
    a->cursor = app[4];
    a->cursorType = app[5];
    a->fieldae0 = app[6];
    mouse.AG_mouseFrame = app[7];
    a->scrollLeft = app[8];
    a->scrollTop = app[9];
    a->scrollRight = app[10];
    a->scrollBottom = app[11];
    a->smackerWindow = nullptr;
    a->smackerMovie = nullptr;
    inputCalls.clear();
    inputEvents.clear();
  } else {
    scenario[0] = probeScenario.noise;
    scenario[1] = probeScenario.noiseOdds;
    scenario[2] = probeScenario.turnsA;
    scenario[3] = probeScenario.turnsB;
    mission[0] = int32_t(idOf(probeMission.resultsScreen));
    mission[1] = probeMission.over;
    std::memcpy(cheatKey, events.CheatKey, 128);
    app[0] = int32_t(idOf(a->grabbedObjectValue));
    app[1] = int32_t(idOf(a->textObjectValue));
    app[2] = int32_t(idOf(a->currentObjectValue));
    app[3] = int32_t(idOf(a->modalObjectValue));
    app[4] = a->cursor;
    app[5] = a->cursorType;
    app[6] = a->fieldae0;
    app[7] = mouse.AG_mouseFrame;
    app[8] = a->scrollLeft;
    app[9] = a->scrollTop;
    app[10] = a->scrollRight;
    app[11] = a->scrollBottom;
  }
}

// The objects: each one's id, what findObject on it gives and its parent (ids, 0 none); the cursor base and whether
// grab's object is the tactical map's.
PROBE void probe_input_objects(int32_t n, const uint32_t* ids, const uint32_t* finds, const uint32_t* parents,
                               int32_t cursorBase, int32_t tactical) {
  objectIds.assign(ids, ids + n);
  objectFinds.assign(finds, finds + n);
  objectParents.assign(parents, parents + n);
  for (int32_t i = 0; i < n; ++i) objectOf(ids[i])->parent = objectOf(parents[i]);  // the field, +0x474
  probeInterface.cursorBase = cursorBase;
  probeTactical = tactical != 0;
}

// The calls (code, value pairs) and events (0x28 bytes each) since the state was set: how many of each.
PROBE void probe_input_log(int32_t* calls, int32_t* nCalls, uint8_t* eventsOut, int32_t* nEvents, int32_t room) {
  *nCalls = int32_t(std::min<size_t>(inputCalls.size(), size_t(room)));
  std::memcpy(calls, inputCalls.data(), size_t(*nCalls) * 4);
  *nEvents = int32_t(std::min<size_t>(inputEvents.size() / 0x28, size_t(room)));
  std::memcpy(eventsOut, inputEvents.data(), size_t(*nEvents) * 0x28);
}

// Windows' input as the original reads it: nothing pressed, then each of the keys (virtual-key codes) down, the
// cursor at x, y and a message taken (its GetMessagePos).
PROBE void probe_input_keys(const int32_t* keys, int32_t n, int32_t x, int32_t y) {
  winput::reset();
  for (int32_t i = 0; i < n; ++i) winput::key(uint8_t(keys[i]), 0, false, true);
  winput::mouseMove(x, y);
  DisplayMessage m;
  while (winput::peek(&m)) {
  }
  winput::post(0, 0, 0);
  winput::peek(&m);
}

// A mouse button (0 left, 1 right) or key (2: vk, down) down or up, or the cursor moved (3: x, y; AG_mouseX and Y
// too, as the next UpdateDisplay leaves them).
PROBE void probe_input_physical(int32_t what, int32_t a, int32_t b) {
  if (what == 0 || what == 1) {
    winput::mouseButton(what == 0 ? MouseButton::left : MouseButton::right, a != 0, 1);
  } else if (what == 2) {
    winput::key(uint8_t(a), 0, false, b != 0);
  } else {
    winput::mouseMove(a, b);
    mouse.AG_mouseX = a;
    mouse.AG_mouseY = b;
  }
  DisplayMessage m;
  while (winput::peek(&m)) {
  }
}

PROBE int32_t probe_cheat(const char* code) { return Cheat(code); }
PROBE int32_t probe_translate_message(uint32_t message, uint32_t wParam, int32_t lParam) {
  return translateMessage(message, wParam, lParam);
}
PROBE void probe_handle_event(const uint8_t* raw) {
  aEvent e;
  std::memcpy(&e.type, raw, 4);
  uint32_t object;
  std::memcpy(&object, raw + 4, 4);
  e.object = objectOf(object);
  e.left = raw[8]; e.middle = raw[9]; e.right = raw[0xa]; e.alt = raw[0xb]; e.ctrl = raw[0xc]; e.shift = raw[0xd];
  e.key = raw[0xe];
  std::memcpy(&e.scanCode, raw + 0x10, 2);
  std::memcpy(&e.x, raw + 0x14, 4);
  std::memcpy(&e.y, raw + 0x18, 4);
  std::memcpy(&e.wParam, raw + 0x1c, 4);
  std::memcpy(&e.lParam, raw + 0x20, 4);
  std::memcpy(&e.field24, raw + 0x24, 4);
  handleEvent(&e);
}
PROBE void probe_check_mouse() { CheckMouse(); }
// 0 setScrollRect (the screen width, height), 1 SetCurrentCursor(v), 2 showCursor(v), 3 setText(v), 4 releaseText,
// 5 grab(v), 6 release, 7 setModalObject(v).
PROBE void probe_system_call(int32_t which, int32_t v, int32_t width, int32_t height) {
  aSystem* a = probeApp();
  a->screenWidth = width;
  a->screenHeight = height;
  switch (which) {
    case 0: a->setScrollRect(); break;
    case 1: a->SetCurrentCursor(v); break;
    case 2: a->showCursor(v); break;
    case 3: a->setText(objectOf(uint32_t(v))); break;
    case 4: a->releaseText(); break;
    case 5: a->grab(objectOf(uint32_t(v))); break;
    case 6: a->release(); break;
    default: a->setModalObject(objectOf(uint32_t(v))); break;
  }
}

// The cursor saved from the frame (SaveMouseBackBuffer) or put back (EraseMouseInBuffer): the frame, its size, the
// shapes (cursorShapes, 128, registered by the caller) and the cursor's place and shape. Out: the frame,
// MouseBuffer's first `room` bytes and the AG_ globals (oldMouseX, Y, Xh, Yh, oldMouse, W, H, MouseBuffer).
PROBE void probe_mouse_buffer(int32_t erase, uint8_t* frame, int32_t width, int32_t height, uint8_t** shapes,
                              int32_t cursor, int32_t x, int32_t y, int32_t* ag, uint8_t* buffer, int32_t room,
                              int32_t set) {
  aSystem* a = probeApp();
  shell.offScreenPointer = frame;
  shell.gWidth = width;
  shell.gHeight = height;
  mouse.cursorShapes = shapes;
  a->cursor = cursor;
  mouse.AG_mouseX = x;
  mouse.AG_mouseY = y;
  if (set) {
    mouse.AG_oldMouseX = ag[0]; mouse.AG_oldMouseY = ag[1]; mouse.AG_oldMouseXh = ag[2]; mouse.AG_oldMouseYh = ag[3];
    mouse.AG_oldMouse = ag[4]; mouse.AG_oldMouseW = ag[5]; mouse.AG_oldMouseH = ag[6]; mouse.AG_MouseBuffer = ag[7];
    std::memcpy(MouseBuffer, buffer, size_t(room));
  }
  if (erase)
    EraseMouseInBuffer();
  else
    SaveMouseBackBuffer();
  ag[0] = mouse.AG_oldMouseX; ag[1] = mouse.AG_oldMouseY; ag[2] = mouse.AG_oldMouseXh; ag[3] = mouse.AG_oldMouseYh;
  ag[4] = mouse.AG_oldMouse; ag[5] = mouse.AG_oldMouseW; ag[6] = mouse.AG_oldMouseH; ag[7] = mouse.AG_MouseBuffer;
  std::memcpy(buffer, MouseBuffer, size_t(room));
  shell.offScreenPointer = nullptr;
  mouse.cursorShapes = nullptr;
}

// ---- The interface's base (MC1-40): aFont, aObject, the timer manager: test_gui.py ----
#include "Engine/cfont.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/atimer.h"

namespace {
void guiProbeHeap() {
  if (!guiHeap) {
    guiHeap = new UserHeap;
    guiHeap->init(0x4000000, "GuiHeap");
  }
}

// A window and pane on caller memory (VFX's 32-bit layouts are the emulator's; these are the port's).
// pane.window points at window: made in place, never copied (a copy keeps the pointer only under copy elision, which
// MSVC doesn't do here: MC1-323, docs/testing.md).
struct ProbePane {
  WINDOW window;
  PANE pane;
  ProbePane(uint8_t* buffer, int32_t w, int32_t h, const int32_t* p)
      : window{buffer, w - 1, h - 1, nullptr, nullptr}, pane{&window, p[0], p[1], p[2], p[3]} {}
  ProbePane(const ProbePane&) = delete;
  ProbePane& operator=(const ProbePane&) = delete;
};

aFont probeFont;
}  // namespace

// The font's file (its bytes; none: no font loaded, data 0).
PROBE void probe_afont_set(const uint8_t* bytes, int32_t size) {
  guiProbeHeap();
  probeFont.destroy();
  for (int32_t i = 0; i < 0x100; ++i) probeFont.colors[i] = uint8_t(i);
  if (size <= 0) return;
  // Zeros after it, as test_gui.py's emulator side: characters past a short table read on (docs/fonts.md).
  probeFont.data = static_cast<uint8_t*>(guiHeap->malloc(uint32_t(size) + 0x10000));
  std::memset(probeFont.data, 0, size_t(size) + 0x10000);
  std::memcpy(probeFont.data, bytes, size_t(size));
}
// 0 height, 1 width(text), 2 width(text[0]), 3 charactersToWidth(text, a, b). The text may be changed (and put
// back): it comes out too.
PROBE int32_t probe_afont_measure(int32_t which, uint8_t* text, int32_t a, int32_t b) {
  switch (which) {
    case 0: return probeFont.height();
    case 1: return probeFont.width(text);
    case 2: return probeFont.width(text[0]);
    default: return probeFont.charactersToWidth(text, a, b);
  }
}
// 0 writeChar(text[0]), 1 writeString(text, maxWidth), 2 writeStringToNewline; noFont: through no font at all. Into
// a w by h window over `buffer`, on the pane (x0, y0, x1, y1).
PROBE int32_t probe_afont_write(int32_t which, int32_t noFont, uint8_t* buffer, int32_t w, int32_t h,
                                const int32_t* pane, int32_t x, int32_t y, uint8_t* text, int32_t maxWidth) {
  ProbePane p(buffer, w, h, pane);
  aFont* f = noFont ? nullptr : &probeFont;
  switch (which) {
    case 0: return aFont::writeChar(f, &p.pane, x, y, text[0]);
    case 1: return aFont::writeString(f, &p.pane, x, y, text, maxWidth);
    default: return aFont::writeStringToNewline(f, &p.pane, x, y, text);
  }
}

// A FontElement made (on the stack: the pool isn't what's tested) and drawn into globalPane on the pane. out: its
// depth's bits, active, x and y's bits, whether it has a font and a text.
PROBE void probe_font_element(int32_t noFont, int32_t noText, uint8_t* buffer, int32_t w, int32_t h,
                              const int32_t* pane, float x, float y, char* text, int32_t depth, uint32_t* out) {
  ProbePane p(buffer, w, h, pane);
  FontElement e(noFont ? nullptr : &probeFont, vector_2d{x, y}, noText ? nullptr : text, depth);
  std::memcpy(&out[0], &e.depth, 4);
  out[1] = uint32_t(e.active);
  std::memcpy(&out[2], &e.at.x, 4);
  std::memcpy(&out[3], &e.at.y, 4);
  out[4] = e.font != nullptr;
  out[5] = e.text != nullptr;
  PANE* const saved = globalPane;
  globalPane = &p.pane;
  e.draw();
  globalPane = saved;
}

namespace {
// The objects of test_gui.py's trees: plain aObjects (the program's heap, so the tree can be thrown away whole).
class GuiProbeObject : public aObject {
 public:
  static void* operator new(size_t size) { return ::operator new(size); }
  static void operator delete(void* p) { ::operator delete(p); }
};
std::vector<GuiProbeObject*> guiObjects;
std::vector<uint8_t> guiScreen;

int32_t guiIndex(const aObject* o) {
  if (!o) return -1;
  for (size_t i = 0; i < guiObjects.size(); ++i)
    if (guiObjects[i] == o) return int32_t(i);
  return -2;  // not one of ours
}
}  // namespace

// A new set of n objects (made, not initialized) on a w by h screen: screenPort that size over the screen buffer
// (filled with `fill`), the application that size, the last object screenWindow.
PROBE void probe_aobj_reset(int32_t n, int32_t w, int32_t h, int32_t fill) {
  guiProbeHeap();
  for (GuiProbeObject* o : guiObjects) {  // thrown away without destroy (as test_gui.py's emulator side)
    o->portValue = nullptr;
    o->frameValue = nullptr;
    o->numChildren = 0;
    o->parent = nullptr;
    delete o;
  }
  guiObjects.clear();
  aSystem* a = probeApp();
  a->screenWidth = w;
  a->screenHeight = h;
  a->grabbedObjectValue = a->textObjectValue = a->currentObjectValue = a->modalObjectValue = nullptr;
  if (!screenPort) screenPort = new aPort;
  if (screenPort->bitmap()) screenPort->bitmap()->buffer = nullptr;  // the last screen's (not guiHeap's)
  screenPort->destroy();
  screenPort->init(w, h);
  guiScreen.assign(size_t(w) * size_t(h), uint8_t(fill));
  screenPort->bitmap()->buffer = guiScreen.data();
  for (int32_t i = 0; i < n; ++i) guiObjects.push_back(new GuiProbeObject);
  events.screenWindow = guiObjects.empty() ? nullptr : guiObjects.back();
}

// One call on object i (test_gui.py's OPS, in order); its result.
PROBE int32_t probe_aobj_op(int32_t op, int32_t i, int32_t a, int32_t b, int32_t c, int32_t d, int32_t e) {
  aObject* o = guiObjects[size_t(i)];
  auto obj = [](int32_t k) -> aObject* { return k < 0 ? nullptr : guiObjects[size_t(k)]; };
  switch (op) {
    case 0: return o->init(a, b, c, d, nullptr);
    case 1: o->addChild(obj(a)); return 0;
    case 2: o->removeChild(obj(a)); return 0;
    case 3: o->setDepth(a); return 0;
    case 4: o->bringToFront(a); return 0;
    case 5: o->moveTo(a, b, c); return 0;
    case 6: o->resize(a, b); return 0;
    case 7: return o->globalX();
    case 8: return o->globalY();
    case 9: return guiIndex(o->findObject(a, b));
    case 10: return o->pointInside(a, b);
    case 11: return o->rectIntersect(a, b, c, d);
    case 12: return o->rectIntersect(GuiRect{a, b, c, d});
    case 13: return guiIndex(o->child(a));
    case 14: return guiIndex(o->foremostChild(a));
    case 15: o->setState(a); return 0;
    case 16: o->HideMe(a); return 0;
    case 17: o->display(); return 0;
    case 18: o->draw(); return 0;
    case 19: o->drawFramed(a, b); return 0;
    case 20: o->drawBox(uint8_t(a), b, c, d, e); return 0;
    case 21: o->FillBox(int16_t(a), int16_t(b), int16_t(c), int16_t(d), uint8_t(e)); return 0;
    case 22: o->SetBit(a, b, uint8_t(c)); return 0;
    case 23: o->setBackColor(a); return 0;
    case 24: o->SetHideDirection(a); return 0;
    case 25: o->SetTransparent(a); return 0;
    case 26: o->ShowGUIWindow(a); return 0;
    case 27: o->gridSnap = a; return 0;
    case 28: o->iconize(); return 0;
    case 29: o->maximize(); return 0;
    case 30: o->normalize(); return 0;
    case 31: return o->numberOfChildren();
    default: return o->startDrag(a, b), 0;
  }
}

// Object i's fields (test_gui.py's FIELDS order), its port's size, then its children by index.
PROBE int32_t probe_aobj_state(int32_t i, int32_t* out) {
  aObject* o = guiObjects[size_t(i)];
  int32_t* p = out;
  *p++ = o->gridSnap;
  const PANE* f = o->frameValue;
  *p++ = f ? 1 : 0;
  *p++ = f ? f->x0 : 0;
  *p++ = f ? f->y0 : 0;
  *p++ = f ? f->x1 : 0;
  *p++ = f ? f->y1 : 0;
  for (int32_t v : {o->widthValue, o->heightValue, o->xValue, o->yValue, o->depthValue, o->maxW, o->maxH, o->maxX,
                    o->maxY, o->normalW, o->normalH, o->normalX, o->normalY, o->iconW, o->iconH, o->iconX, o->iconY,
                    o->stateValue, o->showing, int32_t(o->field58), o->hidden, o->slide, int32_t(o->hideDirection),
                    o->savedX, o->savedY, o->transparent, o->numChildren, guiIndex(o->parent), o->dragX, o->dragY,
                    o->draggingValue, o->animating, o->backColorValue})
    *p++ = v;
  *p++ = o->portValue ? o->portValue->width() : -9;
  *p++ = o->portValue ? o->portValue->height() : -9;
  const int32_t n = std::min(std::max(o->numChildren, 0), 255);
  for (int32_t k = 0; k < n; ++k) *p++ = guiIndex(o->childList[k]);
  return int32_t(p - out);
}

// Object i's port's pixels (width times height), or the screen's (i -1).
PROBE int32_t probe_aobj_pixels(int32_t i, uint8_t* out) {
  if (i < 0) {
    std::memcpy(out, guiScreen.data(), guiScreen.size());
    return int32_t(guiScreen.size());
  }
  aPort* port = guiObjects[size_t(i)]->portValue;
  if (!port || !port->bits()) return 0;
  const size_t n = size_t(port->width()) * size_t(port->height());
  std::memcpy(out, port->bits(), n);
  return int32_t(n);
}
// Object i's port's pixels set (as many as it has).
PROBE void probe_aobj_set_pixels(int32_t i, const uint8_t* in) {
  aPort* port = guiObjects[size_t(i)]->portValue;
  if (!port || !port->bits()) return;
  std::memcpy(port->bits(), in, size_t(port->width()) * size_t(port->height()));
}

namespace {
// The timer tests' objects: each logs the events it gets and then does its action (test_gui.py's): 0 nothing,
// 1 RemoveTimer(this, its id), 2 RemoveTimers(this), 3 AddTimer(this, its id, 0, 0, 0, 0).
std::vector<int32_t> timerLog;
class TimerProbeObject : public aObject {
 public:
  static void* operator new(size_t size) { return ::operator new(size); }
  static void operator delete(void* p) { ::operator delete(p); }
  void handleEvent(aEvent* e) override {
    timerLog.push_back(index);
    timerLog.push_back(e->type);
    timerLog.push_back(int32_t(e->wParam));
    if (action == 1) application->RemoveTimer(this, int16_t(actionId));
    if (action == 2) application->RemoveTimers(this);
    if (action == 3) application->AddTimer(this, int16_t(actionId), 0, 0, 0, 0);
    timerLog.push_back(application->timerManager->whackCount);  // the removals left waiting for the unlock
  }
  int32_t index = 0, action = 0, actionId = 0;
};
std::vector<TimerProbeObject*> timerObjects;
uint32_t timerTick = 0;
int32_t timerIndex(const aObject* o) {
  for (size_t i = 0; i < timerObjects.size(); ++i)
    if (timerObjects[i] == o) return int32_t(i);
  return o ? -2 : -1;
}
}  // namespace

// A new manager (made, Init) and n objects; the clock at tick.
PROBE void probe_timer_reset(int32_t n) {
  guiProbeHeap();
  aSystem* a = probeApp();
  if (a->timerManager) {
    a->timerManager->destroy();
    aTimerManager::operator delete(a->timerManager);
  }
  a->numCallbacks = 0;
  for (auto& c : a->callbacks) c = nullptr;
  a->timerManager = new aTimerManager;
  a->timerManager->Init();
  for (TimerProbeObject* o : timerObjects) {
    o->parent = nullptr;
    delete o;
  }
  timerObjects.clear();
  for (int32_t i = 0; i < n; ++i) {
    timerObjects.push_back(new TimerProbeObject);
    timerObjects.back()->index = i;
  }
  timerLog.clear();
  display.tickCount = [] { return timerTick; };
}
PROBE void probe_timer_object(int32_t i, int32_t action, int32_t id) {
  timerObjects[size_t(i)]->action = action;
  timerObjects[size_t(i)]->actionId = id;
}
PROBE void probe_timer_clock(uint32_t tick, float scenarioTime) {
  timerTick = tick;
  events.scenarioTime = scenarioTime;
}
// 0 AddTimer, 1 AddUniqueTimer, 2 RemoveTimer(object, id), 3 RemoveTimers(object), 4 RemoveTimer(index), 5 the
// callback (each frame's), 6 GetTimer(index) (its object), 7 GetTimer(object, id) (its index in the list).
PROBE int32_t probe_timer_op(int32_t op, int32_t object, int32_t id, int32_t interval, int32_t type, int32_t param,
                             int32_t scenarioTimed) {
  aTimerManager* m = application->timerManager;
  aObject* o = object < 0 ? nullptr : timerObjects[size_t(object)];
  switch (op) {
    case 0: return m->AddTimer(o, int16_t(id), uint32_t(interval), type, param, scenarioTimed);
    case 1: return m->AddUniqueTimer(o, int16_t(id), uint32_t(interval), type, param, scenarioTimed);
    case 2: m->RemoveTimer(o, int16_t(id)); return 0;
    case 3: m->RemoveTimers(o); return 0;
    case 4: m->RemoveTimer(id); return 0;
    case 5: TimerCallback(); return 0;
    case 6: {
      aTimer* t = m->GetTimer(int16_t(id));
      return t ? timerIndex(t->object) : -1;
    }
    default: {
      aTimer* t = m->GetTimer(o, int16_t(id));
      for (int32_t i = 0; i < m->count; ++i)
        if (m->slot(i) == t) return i;
      return -1;
    }
  }
}
// The manager: count, whackCount, locked, whether its callback is in the application's, then each timer's
// (object, id, interval, last, type, param, flag), then the waiting removals' (object, id); the log since reset.
PROBE int32_t probe_timer_state(int32_t* out, int32_t* log, int32_t* nLog, int32_t room) {
  aTimerManager* m = application->timerManager;
  int32_t* p = out;
  *p++ = m->count;
  *p++ = m->whackCount;
  *p++ = m->locked;
  int32_t in = 0;
  for (int32_t i = 0; i < application->numCallbacks; ++i)
    if (application->callbacks[i] == m->callback) in = 1;
  *p++ = in;
  *p++ = application->numCallbacks;
  for (int32_t i = 0; i < m->count && i < 99; ++i) {
    const aTimer* t = m->slot(i);
    for (int32_t v : {timerIndex(t->object), int32_t(t->id), int32_t(t->interval), int32_t(t->last), t->eventType,
                      t->param, t->scenarioTimed})
      *p++ = v;
  }
  for (int32_t k = 0; k < m->whackCount && k < 99; ++k) {
    void* w = m->whackObject(k);
    *p++ = w ? timerIndex(static_cast<aObject*>(w)) : -1;
    *p++ = m->whackId(k);
  }
  *nLog = int32_t(timerLog.size());  // all of it; `room` entries copied (the caller asks again with more)
  std::memcpy(log, timerLog.data(), size_t(std::min(*nLog, room)) * 4);
  return int32_t(p - out);
}

// ---- The sound (docs/sound.md): the renderer over the DirectSound stand-in, SoundSystem, the radio queue. Fields
// are named by the original's offsets, so a test compares them in one loop.
#include <array>
#include <new>

#include "GameOS/dsound.h"
#include "GameOS/soundrenderer.h"
#include "Sound/radio.h"
#include "Sound/soundsys.h"
#include "crt/rand.h"
#include "gui/asystem.h"
#include "gui/events.h"

namespace {
std::vector<std::array<uint32_t, 5>> soundTrace;
uint32_t soundClock = 0;
float eyeAt[2] = {0, 0};
bool eyeThere = false;
std::vector<std::array<float, 2>> objectAt;  // object k (the pointer k + 1) is at objectAt[k]

uint32_t sndTime() { return soundClock; }
void traceSound(int32_t method, int32_t buffer, uint32_t a, uint32_t b, uint32_t c) {
  soundTrace.push_back({uint32_t(method), uint32_t(buffer), a, b, c});
}
bool sndEye(float* x, float* y) {
  if (!eyeThere) return false;
  *x = eyeAt[0];
  *y = eyeAt[1];
  return true;
}
void sndObject(void* object, float* x, float* y) {
  const size_t k = reinterpret_cast<uintptr_t>(object) - 1;
  *x = objectAt[k][0];
  *y = objectAt[k][1];
}
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fromBits(uint32_t u) {
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
}  // namespace

// The renderer let go (as aSystem::stop does) and nothing else of the last case's left: a fresh start.
PROBE void probe_snd_reset() {
  if (g_SRData.directSound) {
    globalSoundUninstalled = 0;
    SoundRendererUninstall();
  }
  delete soundSystem;
  soundSystem = nullptr;
  g_SRData = SRData{};
  readEntries = 0;
  dsound::trace = traceSound;
  soundTime = sndTime;
  soundTrace.clear();
  soundGame = SoundGame{};
  soundGame.eyePosition = sndEye;
  soundGame.objectPosition = sndObject;
  eyeThere = false;
  objectAt.clear();
}
PROBE void probe_snd_install(int32_t channels) { SoundRendererInstall(channels); }
PROBE void probe_snd_time(uint32_t ms) { soundClock = ms; }
// The DirectSound calls since the last ask: (method, buffer, a, b, c) each; how many there were.
PROBE int32_t probe_snd_trace(uint32_t* out, int32_t room) {
  const int32_t n = int32_t(soundTrace.size());
  for (int32_t i = 0; i < n && i < room; ++i) std::memcpy(out + 5 * i, soundTrace[size_t(i)].data(), 20);
  soundTrace.clear();
  return n;
}

// The renderer's calls.
PROBE void probe_gos_set_volume(int32_t ch, float v) { gos_SetChannelVolume(ch, v); }
PROBE void probe_gos_set_pan(int32_t ch, float v) { gos_SetChannelPanning(ch, v); }
PROBE void probe_gos_set_frequency(int32_t ch, float v) { gos_SetChannelFrequency(ch, v); }
PROBE void probe_gos_set_properties(int32_t ch, uint32_t p) { gos_SetChannelProperties(ch, p); }
PROBE void probe_gos_set_looping(int32_t ch, int32_t loop) { gos_SetChannelLooping(ch, loop != 0); }
PROBE int32_t probe_gos_play(int32_t ch, void* r) { return gos_PlayChannel(ch, r); }
PROBE void probe_gos_stop(int32_t ch) { gos_StopChannel(ch); }
PROBE int32_t probe_gos_status(int32_t ch) { return gos_GetChannelStatus(ch); }
PROBE void* probe_gos_create(const char* name, int32_t type) {
  void* r = nullptr;
  gos_CreateSoundResource(&r, name, gosEnum_SoundResourceType(type), 0);
  return r;
}
PROBE void probe_gos_destroy(void* r) { gos_DestroySoundResource(r); }
PROBE int32_t probe_channel_service(int32_t ch) { return g_SRData.channels[ch]->ServiceBuffer(); }
PROBE void probe_streams_service() { serviceStreams(); }
// The channel's buffer: its play cursor set (not traced), its bytes.
PROBE void probe_channel_set_position(int32_t ch, uint32_t at) {
  auto keep = dsound::trace;
  dsound::trace = nullptr;
  g_SRData.channels[ch]->buffer->SetCurrentPosition(at);
  dsound::trace = keep;
}
PROBE const uint8_t* probe_channel_ring(int32_t ch, uint32_t* bytes) {
  dsound::Buffer* b = g_SRData.channels[ch]->buffer;
  *bytes = b ? b->bytes() : 0;
  return b ? b->data() : nullptr;
}
// A SoundChannel's field at the original's offset (floats as their bits; +0x10 and +0x14 whether there is one).
PROBE uint32_t probe_channel_get(int32_t ch, int32_t off) {
  const SoundChannel* c = g_SRData.channels[ch];
  switch (off) {
    case 0x00: return bits(c->volume);
    case 0x04: return bits(c->panning);
    case 0x08: return bits(c->frequency);
    case 0x0c: return c->properties;
    case 0x10: return c->resource != nullptr;
    case 0x14: return c->buffer != nullptr;
    case 0x18: return c->looping;
    case 0x20: return uint32_t(c->cued);
    case 0x24: return uint32_t(c->streaming);
    case 0x28: return uint32_t(c->paused);
    case 0x30: return c->writePosition;
    case 0x34: return c->ringMilliseconds;
    case 0x38: return c->ringBytes;
    case 0x40: return c->milliseconds;
    case 0x44: return c->startTime;
    case 0x48: return c->elapsed;
    default: return 0xdeadbeef;
  }
}
PROBE void probe_channel_set(int32_t ch, int32_t off, uint32_t v) {
  SoundChannel* c = g_SRData.channels[ch];
  switch (off) {
    case 0x20: c->cued = int32_t(v); break;
    case 0x24: c->streaming = int32_t(v); break;
    case 0x28: c->paused = int32_t(v); break;
    case 0x30: c->writePosition = v; break;
    case 0x44: c->startTime = v; break;
    default: break;
  }
}
PROBE const char* probe_channel_resource_name(int32_t ch) {
  const SoundChannel* c = g_SRData.channels[ch];
  return c->resource && c->resource->fileName ? c->resource->fileName : "";
}

// SoundSystem: made and init (the renderer installed with it), a field at the original's offset, its calls.
PROBE SoundSystem* probe_ss_new() {
  soundSystem = new SoundSystem;
  soundSystem->init();
  return soundSystem;
}
namespace {
uint32_t* ssField(SoundSystem* s, int32_t off) {
  auto u = [](auto& f) { return reinterpret_cast<uint32_t*>(&f); };
  if (off >= 0x6c && off < 0xac) return u(s->channelSampleId[(off - 0x6c) / 4]);
  if (off >= 0xac && off < 0xec) return u(s->channelInUse[(off - 0xac) / 4]);
  if (off >= 0xec && off < 0x1ac) {
    vector_3d& v = s->channelPosition[(off - 0xec) / 12];
    return u(((off - 0xec) % 12 == 0) ? v.x : ((off - 0xec) % 12 == 4) ? v.y : v.z);
  }
  if (off >= 0x1ac && off < 0x1ec) return u(s->fadeDown[(off - 0x1ac) / 4]);
  switch (off) {
    case 0x10: return u(s->ready);
    case 0x1ec: return u(s->numSoundBites);
    case 0x1f8: return u(s->maxSoundDistance);
    case 0x210: return u(s->stream1Active);
    case 0x214: return u(s->stream2Active);
    case 0x230: return u(s->numDMS);
    case 0x254: return u(s->streamFadeDownTime);
    case 0x258: return u(s->stream1Time);
    case 0x25c: return u(s->stream2Time);
    case 0x260: return u(s->currentMusicId);
    case 0x268: return u(s->messagesInQueue);
    case 0x28c: return u(s->currentFragment);
    case 0x290: return u(s->playingNoise);
    case 0x294: return u(s->messageDone);
    case 0x29c: return u(s->contactTune);
    case 0x2a0: return u(s->combatTune);
    case 0x2a4: return u(s->unknown2a4);
    case 0x2a8: return u(s->missionTune);
    case 0x2ac: return u(s->enemyDoneTune);
    case 0x2b0: return u(s->friendlyDoneTune);
    case 0x2b4: return u(s->ablTune);
    case 0x2b8: return u(s->ambientTune);
    default: return nullptr;
  }
}
}  // namespace
PROBE uint32_t probe_ss_get(SoundSystem* s, int32_t off) {
  if (off == 0x298) return s->sfxVolume;
  if (off == 0x299) return s->radioVolume;
  if (off == 0x29a) return s->musicVolume;
  if (off >= 0x24 && off < 0x6c) return s->handle[(off - 0x24) / 4] != nullptr;
  uint32_t* f = ssField(s, off);
  return f ? *f : 0xdeadbeef;
}
PROBE void probe_ss_set(SoundSystem* s, int32_t off, uint32_t v) {
  if (off == 0x298) s->sfxVolume = uint8_t(v);
  else if (off == 0x299) s->radioVolume = uint8_t(v);
  else if (off == 0x29a) s->musicVolume = uint8_t(v);
  else if (uint32_t* f = ssField(s, off)) *f = v;
}
// The tunes' names (sound.snd's DMSn), in the system's own copies.
PROBE void probe_ss_set_tunes(SoundSystem* s, const char* const* names, int32_t n) {
  s->numDMS = n;
  s->digitalMusicIds = new char*[size_t(n)];
  for (int32_t i = 0; i < n; ++i) {
    s->digitalMusicIds[i] = new char[0x1e]();
    std::strncpy(s->digitalMusicIds[i], names[i], 0x1d);
  }
}
// The bites: each a WAV image (copied) and its volume.
PROBE void probe_ss_set_bites(SoundSystem* s, int32_t n, const uint8_t* const* images, const uint32_t* sizes,
                              const float* volumes) {
  s->numSoundBites = uint32_t(n);
  s->sounds = new SoundBite[size_t(n)];
  for (int32_t i = 0; i < n; ++i) {
    s->sounds[i].biteSize = sizes[i];
    s->sounds[i].biteData = new uint8_t[sizes[i]];
    std::memcpy(s->sounds[i].biteData, images[i], sizes[i]);
    s->sounds[i].volume = volumes[i];
  }
}
PROBE void probe_ss_update(SoundSystem* s) { s->update(); }
PROBE int32_t probe_ss_play_music(SoundSystem* s, int32_t tune, int32_t loop) {
  return s->playDigitalMusic(tune, loop != 0);
}
PROBE int32_t probe_ss_play_sample(SoundSystem* s, uint32_t bite, int32_t object, int32_t ambient, int32_t farther) {
  return s->playDigitalSample(bite, 1, object ? reinterpret_cast<void*>(uintptr_t(object)) : nullptr, ambient,
                              farther);
}
PROBE void probe_snd_eye(int32_t there, float x, float y) {
  eyeThere = there != 0;
  eyeAt[0] = x;
  eyeAt[1] = y;
}
// Object k + 1 at (x, y).
PROBE int32_t probe_snd_object(float x, float y) {
  objectAt.push_back({x, y});
  return int32_t(objectAt.size());
}

// The game's globals the sound reads, by the original's address.
PROBE uint32_t probe_snd_global(uint32_t address) {
  switch (address) {
    case 0x7a5460: return uint32_t(useSound);
    case 0x7a2f10: return uint32_t(useMusic);
    case 0x80945c: return uint32_t(inCombat);
    case 0x809460: return uint32_t(inContact);
    case 0x809464: return uint32_t(friendlyDestroyed);
    case 0x809468: return uint32_t(enemyDestroyed);
    case 0x80946c: return uint32_t(justInCombat);
    case 0x809470: return uint32_t(somethingOnFire);
    case 0x809410: return uint32_t(startMusic);
    case 0x808798: return uint32_t(InDemo);
    case 0x807fe8: return uint32_t(events.CurPlanet);
    case 0x794730: return bits(shell.frameLength);
    case 0x7a7074: return crt::randSeed();
    case 0x80a74c: return uint32_t(readEntries);
    case 0x809404: return events.scenario != nullptr;
    default: return 0xdeadbeef;
  }
}
PROBE void probe_snd_set_global(uint32_t address, uint32_t v) {
  switch (address) {
    case 0x7a5460: useSound = int32_t(v); break;
    case 0x7a2f10: useMusic = int32_t(v); break;
    case 0x80945c: inCombat = int32_t(v); break;
    case 0x809460: inContact = int32_t(v); break;
    case 0x809464: friendlyDestroyed = int32_t(v); break;
    case 0x809468: enemyDestroyed = int32_t(v); break;
    case 0x80946c: justInCombat = int32_t(v); break;
    case 0x809470: somethingOnFire = int32_t(v); break;
    case 0x809410: startMusic = int32_t(v); break;
    case 0x808798: InDemo = int32_t(v); break;
    case 0x807fe8: events.CurPlanet = int32_t(v); break;
    case 0x794730: shell.frameLength = fromBits(v); break;
    case 0x7a7074: crt::randSeed() = v; break;
    case 0x809404: events.scenario = v ? reinterpret_cast<Scenario*>(uintptr_t(0x1000)) : nullptr; break;
    default: break;
  }
}

// The radio queue: messages in a heap of their own.
namespace {
UserHeap* messageHeap = nullptr;
}
PROBE RadioData* probe_rd_new(uint32_t msgId, uint32_t type, int32_t turn, uint32_t priority, uint32_t pilot) {
  if (!messageHeap) {
    messageHeap = new UserHeap;
    messageHeap->init(0x100000, nullptr);
  }
  RadioData* m = new (messageHeap->malloc(sizeof(RadioData))) RadioData{};
  m->msgId = msgId;
  m->msgType = type;
  m->turn = turn;
  m->priority = uint8_t(priority);
  m->pilot = reinterpret_cast<void*>(uintptr_t(pilot));
  m->heap = messageHeap;
  return m;
}
PROBE int32_t probe_ss_queue(SoundSystem* s, RadioData* m) { return s->queueRadioMessage(m); }
PROBE int32_t probe_ss_check(SoundSystem* s, uint32_t pilot, uint32_t priority, uint32_t type) {
  return s->checkMessage(reinterpret_cast<void*>(uintptr_t(pilot)), uint8_t(priority), type);
}
PROBE void probe_ss_remove_queued(SoundSystem* s, int32_t i) { s->removeQueuedMessage(i); }
PROBE void probe_ss_move(SoundSystem* s) { s->moveFromQueueToPlaying(); }
PROBE void probe_ss_remove_current(SoundSystem* s) { s->removeCurrentMessage(); }
// The queue's eight, then the one playing.
PROBE void probe_ss_queue_list(SoundSystem* s, RadioData** out) {
  for (int32_t i = 0; i < 8; ++i) out[i] = s->queue[i];
  out[8] = s->currentMessage;
}
PROBE void probe_snd_sound_path(const char* path) {
  std::strncpy(soundPath, path, sizeof soundPath - 1);
  soundPath[sizeof soundPath - 1] = '\0';
}
namespace {
int32_t combatChecks = 0;
void countCombatCheck() { ++combatChecks; }
}  // namespace
// Scenario::checkAnyoneInCombat counted (the test sets the flags it would).
PROBE int32_t probe_snd_combat_checks() {
  soundGame.checkAnyoneInCombat = countCombatCheck;
  return combatChecks;
}
// Fragment k's words and static (WAV images, copied into the message's heap, which frees them; nullptr none).
PROBE void probe_rd_fragment(RadioData* m, int32_t k, const uint8_t* words, uint32_t wordsSize, const uint8_t* noise,
                             uint32_t noiseSize) {
  auto copy = [](const uint8_t* p, uint32_t n) -> uint8_t* {
    if (!p) return nullptr;
    uint8_t* q = static_cast<uint8_t*>(messageHeap->malloc(n));
    std::memcpy(q, p, n);
    return q;
  };
  m->data[k] = copy(words, wordsSize);
  m->noise[k] = copy(noise, noiseSize);
}
// The channel's sound over, as when it plays to its end (not traced).
PROBE void probe_channel_end(int32_t ch) {
  dsound::Buffer* b = g_SRData.channels[ch]->buffer;
  if (!b) return;
  auto keep = dsound::trace;
  dsound::trace = nullptr;
  b->Stop();
  dsound::trace = keep;
}

// The runtime's acos with the game's _matherr (src/crt/acos.h).
#include "crt/atol.h"
#include "crt/fixed.h"
#include "crt/pow10.h"
#include "crt/acos.h"
PROBE double probe_crt_acos(double x) { return crt_acos(x); }
PROBE int32_t probe_crt_atol(const char* s) { return crtAtol(s); }
PROBE double probe_crt_atof(const char* s) { return crtAtof(s); }
PROBE void probe_crt_fixed(double x, int32_t precision, char* out, int32_t size) {
  std::snprintf(out, size_t(size), "%s", crtFixed(x, precision).c_str());
}
PROBE double probe_crt_pow10(int32_t n) { return crtPow10(n); }
PROBE void probe_crt_g(double x, int32_t precision, char* out, int32_t size) {
  std::snprintf(out, size_t(size), "%s", crtG(x, precision).c_str());
}
PROBE void probe_crt_fixed_pad(double x, int32_t width, int32_t precision, char* out, int32_t size) {
  std::snprintf(out, size_t(size), "%s", crtFixedZeroPad(x, width, precision).c_str());
}

// The Smacker decoder (src/Smacker/): its calls as the game makes them; the movie's fields read by the test at the
// library's offsets.
#include "Smacker/smacker.h"
PROBE void* probe_smk_open(const char* name, uint32_t flags) { return SmackOpen(name, flags, SMACKAUTOEXTRA); }
PROBE void probe_smk_close(void* s) { SmackClose(static_cast<Smack*>(s)); }
PROBE void probe_smk_to_buffer(void* s, uint32_t left, uint32_t top, uint32_t pitch, uint32_t height, void* buf) {
  SmackToBuffer(static_cast<Smack*>(s), left, top, pitch, height, buf, 0);
}
PROBE uint32_t probe_smk_do_frame(void* s) { return SmackDoFrame(static_cast<Smack*>(s)); }
PROBE void probe_smk_next_frame(void* s) { SmackNextFrame(static_cast<Smack*>(s)); }
PROBE uint32_t probe_smk_wait(void* s) { return SmackWait(static_cast<Smack*>(s)); }
PROBE void probe_smk_remap(void* s, const void* pal, uint32_t count, uint32_t paltype) {
  SmackColorRemap(static_cast<Smack*>(s), pal, count, paltype);
}
PROBE const uint8_t* probe_smk_track(void* s, int track, uint32_t* bytes) {
  return smk::trackData(static_cast<Smack*>(s), track, bytes);
}
namespace {
uint32_t smkTime = 0;
uint32_t smkClock() { return smkTime; }
}  // namespace
PROBE void probe_smk_time(uint32_t ms) {
  smkTime = ms;
  smk::clock = smkClock;
}

// The terrain (src/Terrain, src/ai/move.cpp): a map loaded as the game loads it, what was made, and the lookups.
#include "Engine/bitflag.h"
#include "Lib/Cident.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "Terrain/terrtxm.h"
#include "Terrain/vertex.h"
#include "ai/move.h"
#include "gui/asystem.h"
#include "gui/events.h"
namespace {
int32_t terObjectResult = 0, terTacticalResult = 0, terObjectCalls = 0, terTacticalCalls = 0;
uint32_t bitsOf(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
}  // namespace
PROBE void probe_ter_setup(const char* terrain, const char* tiles, const char* tiles90, int32_t objectResult,
                           int32_t tacticalResult) {
  std::snprintf(terrainPath, sizeof terrainPath, "%s", terrain);
  std::snprintf(tilePath, sizeof tilePath, "%s", tiles);
  std::snprintf(tile90Path, sizeof tile90Path, "%s", tiles90);
  terObjectResult = objectResult;
  terTacticalResult = tacticalResult;
  terrainHooks.objectBlocksInit = [](const char*) {
    terObjectCalls++;
    return terObjectResult;
  };
  terrainHooks.objectBlocksDestroy = [] {};
  if (!guiHeap) {  // Terrain::init's TacticalMap (0x73bbc9) comes from the gui heap
    guiHeap = new UserHeap;
    guiHeap->init(0x4000000, "GuiHeap");
  }
  if (!application) application = new aSystem;  // (the map's destroy: aObject::destroy's RemoveTimers)
  terrainHooks.tacticalMapInit = [](TacticalMap*) {
    terTacticalCalls++;
    return terTacticalResult;
  };
}
// The seam let go, at the test's end.
PROBE void probe_ter_unhook() { terrainHooks.tacticalMapInit = nullptr; }
PROBE void probe_ter_hook_calls(int32_t* out) {
  out[0] = terObjectCalls;
  out[1] = terTacticalCalls;
}
PROBE void probe_ter_turn(int32_t turn) { events.turn = turn; }
PROBE void probe_heap_next_address(uint32_t address) { HeapManager::nextHeapAddress = address; }
PROBE Terrain* probe_ter_new() {
  land = new Terrain;
  land->init();
  return land;
}
PROBE int32_t probe_ter_init(Terrain* t, const char* name) { return t->init(name); }
PROBE void probe_ter_destroy(Terrain* t) {
  t->destroy();
  delete t;
  land = nullptr;
}
// The terrain's fields (+0x04 to +0x2c) and the statics, as 32-bit words in the original's order.
PROBE void probe_ter_fields(Terrain* t, uint32_t* out) {
  int n = 0;
  for (uint32_t v : {uint32_t(t->field04), uint32_t(t->field08), uint32_t(t->field0c), uint32_t(t->field10),
                     uint32_t(t->numberOfWindows), t->terrainHeapSize, uint32_t(t->field20), bitsOf(t->viewSin),
                     bitsOf(t->viewCos), uint32_t(t->field2c)})
    out[n++] = v;
  for (uint32_t v : {uint32_t(Terrain::currentPass), uint32_t(Terrain::verticesBlockSide),
                     uint32_t(Terrain::blocksMapSide), uint32_t(Terrain::blocksToCache), uint32_t(Terrain::totalBlocks),
                     uint32_t(Terrain::totalVertices), uint32_t(Terrain::visibleVerticesPerSide),
                     uint32_t(Terrain::visibleBlocksPerSide), bitsOf(Terrain::metersPerElevLevel),
                     bitsOf(Terrain::metersPerVertex), bitsOf(Terrain::OneOvermetersPerVertex),
                     bitsOf(Terrain::OneOververticesBlockSide), uint32_t(Terrain::verticesMapSide),
                     bitsOf(Terrain::metersPerVertexDivMAPCELL_DIM), bitsOf(Terrain::metersMapSide),
                     bitsOf(Terrain::metersBlockSide)})
    out[n++] = v;
  const vector_3d* v3[] = {&Terrain::mapTopLeft3d100, &Terrain::mapTopLeft3d50};
  for (auto* v : v3)
    for (float f : {v->x, v->y, v->z}) out[n++] = bitsOf(f);
  for (const vector_2d* v : {&Terrain::mapTopLeft2d100, &Terrain::mapTopLeft2d50, &prevPosition})
    for (float f : {v->x, v->y}) out[n++] = bitsOf(f);
  out[n++] = blockMemSize;
}
// The heaps made, in the order the original reserves them: terrainHeap, the tile cache's, the four flags', the
// blocks', the windows' two pools.
PROBE void probe_ter_heaps(HeapManager** out) {
  out[0] = Terrain::terrainHeap;
  out[1] = Terrain::terrainTiles ? Terrain::terrainTiles->tileHeap : nullptr;
  out[2] = Terrain::terrainVisibleBits ? Terrain::terrainVisibleBits->flagHeap : nullptr;
  out[3] = Terrain::ISSeenBits ? Terrain::ISSeenBits->flagHeap : nullptr;
  out[4] = Terrain::ClanVisibleBits ? Terrain::ClanVisibleBits->flagHeap : nullptr;
  out[5] = Terrain::ClanSeenBits ? Terrain::ClanSeenBits->flagHeap : nullptr;
  out[6] = Terrain::mapBlockManager;
  out[7] = Terrain::vertexManager;
  out[8] = Terrain::terrainTileManager;
}
// A HeapManager's address, size, committed size and whether it reserved.
PROBE void probe_heapmanager_fields(HeapManager* h, uint32_t* out) {
  out[0] = h->heapAddress;
  out[1] = h->totalSize;
  out[2] = h->committedSize;
  out[3] = uint32_t(h->memReserved);
}
PROBE const uint8_t* probe_heapmanager_memory(HeapManager* h) { return h->heap; }
// The heap addresses of what init put in the heaps, in the probe's order (docs: test_terrain.py).
PROBE void probe_ter_addresses(uint32_t* out) {
  UserHeap* th = Terrain::terrainHeap;
  MapBlockManager* m = Terrain::mapBlockManager;
  TerrainTiles* tt = Terrain::terrainTiles;
  int n = 0;
  out[n++] = th->addressOf(Terrain::screenPosX);
  out[n++] = th->addressOf(Terrain::screenPosY);
  out[n++] = th->addressOf(Terrain::blockOffsets);
  out[n++] = heapObjectAddress(th, m);
  out[n++] = m->blocks ? systemHeap->addressOf(m->blocks) : 0;
  out[n++] = th->addressOf(m->blockList);
  out[n++] = th->addressOf(m->field24);
  out[n++] = th->addressOf(m->field38);
  out[n++] = th->addressOf(m->field34);
  out[n++] = heapObjectAddress(th, Terrain::vertexManager);
  out[n++] = Terrain::vertexManager->addressOf(Terrain::vertexManager->windowVertices);
  out[n++] = heapObjectAddress(th, Terrain::terrainTileManager);
  out[n++] = Terrain::terrainTileManager->addressOf(Terrain::terrainTileManager->windowTiles);
  out[n++] = tt->tileHeap->addressOf(tt->tiles);
}
// TerrainTiles' numbers, the cache's counters, numberOfWindows windows' fields (+0x08..+0x30 as words).
PROBE void probe_ter_tiles(uint32_t* out) {
  TerrainTiles* t = Terrain::terrainTiles;
  int n = 0;
  for (uint32_t v : {uint32_t(t->numTiles), uint32_t(t->field04), uint32_t(t->halfTiles),
                     uint32_t(t->notDefaultTiles), uint32_t(tileCacheReqs), uint32_t(tileCacheHits),
                     uint32_t(tileCacheMiss), uint32_t(t->tileHeap->mallocFatals)})
    out[n++] = v;
}
PROBE void probe_ter_window(int32_t i, uint32_t* out) {
  TerrainWindow* w = land->getTerrainWindow(i);
  int n = 0;
  for (uint32_t v : {uint32_t(w->camera != nullptr), uint32_t(w->cameraActive), bitsOf(w->position.x),
                     bitsOf(w->position.y), bitsOf(w->position.z), uint32_t(w->vertices != nullptr),
                     uint32_t(w->tiles != nullptr), uint32_t(w->numVertices), uint32_t(w->numTiles),
                     uint32_t(w->windowNumber), bitsOf(w->topLeft.x), bitsOf(w->topLeft.y)})
    out[n++] = v;
}
// A flag's fields: (rows, columns, totalFlags, totalRAM, and for a BitFlag field04, maskValue, divValue, colWidth).
PROBE void probe_ter_flag(int32_t which, uint32_t* out) {
  if (which == 0 || which == 2) {
    ByteFlag* f = which == 0 ? Terrain::terrainVisibleBits : Terrain::ClanVisibleBits;
    for (uint32_t v : {f->rows, f->columns, f->totalFlags, f->totalRAM, 0u, 0u, 0u, 0u}) *out++ = v;
  } else {
    BitFlag* f = which == 1 ? Terrain::ISSeenBits : Terrain::ClanSeenBits;
    for (uint32_t v : {f->rows, f->columns, f->totalFlags, f->totalRAM, uint32_t(f->field04), uint32_t(f->maskValue),
                       f->divValue, f->colWidth})
      *out++ = v;
  }
}
PROBE uint32_t probe_ter_read_tile(int32_t i) {
  TerrainTile* e = Terrain::terrainTiles->readTile(i);
  return e ? Terrain::terrainTiles->tileHeap->addressOf(e) : 0;
}
PROBE void probe_ter_dump_lru(int32_t bytes) { Terrain::terrainTiles->dumpLRU(bytes); }
PROBE float probe_ter_elevation(float x, float y, float z) {
  vector_3d p{x, y, z};
  return land->getTerrainElevation(p);
}
PROBE float probe_ter_angle(float x, float y, float z, float* normal) {
  vector_3d p{x, y, z}, n{};
  const float a = land->getTerrainAngle(p, &n);
  normal[0] = n.x;
  normal[1] = n.y;
  normal[2] = n.z;
  return a;
}
PROBE void probe_ter_normal(float x, float y, float z, float* out) {
  vector_3d p{x, y, z};
  const vector_3d n = land->getTerrainNormal(p);
  out[0] = n.x;
  out[1] = n.y;
  out[2] = n.z;
}
PROBE int32_t probe_ter_get_tile(int32_t overlay, int32_t block, int32_t vertex) {
  return overlay ? land->getOverlayTile(block, vertex) : land->getTile(block, vertex);
}
PROBE void probe_ter_set_tile(int32_t overlay, int32_t block, int32_t vertex, int32_t tile) {
  if (overlay)
    land->setOverlayTile(block, vertex, tile);
  else
    land->setTile(block, vertex, tile);
}
PROBE uint32_t probe_ter_block_ptr(int32_t block) {
  return Terrain::mapBlockManager->addressOf(Terrain::mapBlockManager->blockPtr(block));
}
PROBE void probe_ter_mark(int32_t radius, float x, float y, float z, float arc, float range, int32_t who) {
  vector_3d p{x, y, z}, f{0, 0, 0};
  if (radius)
    land->markRadiusSeen(p, f, arc, range, uint8_t(who));
  else
    land->markSeen(p, f, arc, range, uint8_t(who));
}
PROBE void probe_ter_reveal_all() { RevealAll(); }
PROBE void probe_ter_list(int32_t mover, int32_t block) {
  if (mover)
    addMoverToList(block);
  else
    addBlockToList(block);
}
PROBE void probe_ter_clear_lists() {
  clearList();
  clearMoverList();
}
PROBE const int32_t* probe_ter_lists(int32_t mover) { return mover ? moverBlockList : usedBlockList; }
PROBE void probe_ter_block_mem(uint32_t size) { blockMemSize = size; }
PROBE int32_t* probe_ter_visual_range() { return visualRangeTable; }
// The scenario map: GameMap read from terrainPath + name + ".dat", as Scenario::init reads it.
PROBE int32_t probe_smap_init(const char* name) {
  FullPathFileName datName;
  datName.init(terrainPath, name, ".dat");
  File f;
  int32_t r = f.open(datName);
  if (r != 0) return r;
  GameMap = new ScenarioMap;
  r = GameMap->init(&f);
  f.close();
  return r;
}
PROBE void probe_smap_destroy() {
  if (!GameMap) return;
  GameMap->destroy();
  delete GameMap;
  GameMap = nullptr;
}
// height, width, baseElevation, and the addresses (in systemHeap) of the object, its cells and pathMap.
PROBE void probe_smap_fields(uint32_t* out) {
  out[0] = uint32_t(GameMap->height);
  out[1] = uint32_t(GameMap->width);
  out[2] = uint32_t(GameMap->baseElevation);
  out[3] = heapObjectAddress(systemHeap, GameMap);
  out[4] = systemHeap->addressOf(GameMap->map);
  out[5] = systemHeap->addressOf(GameMap->pathMap);
}
// The globals: MetersPerCell, MapCellDiagonal, HalfMapCell, VerticesMapSideDivTwo, MetersMapSideDivTwo (as bits),
// then the tables as words: tileMulMAPCELL_DIM, cellToWorldCoord, tileRow, tileCol, cellRow, cellCol.
PROBE void probe_smap_globals(uint32_t* out) {
  int n = 0;
  for (float f : {MetersPerCell, MapCellDiagonal, HalfMapCell, VerticesMapSideDivTwo, MetersMapSideDivTwo})
    out[n++] = bitsOf(f);
  for (int32_t v : tileMulMAPCELL_DIM) out[n++] = uint32_t(v);
  for (float f : cellToWorldCoord) out[n++] = bitsOf(f);
  for (float f : tileRowToWorldCoord) out[n++] = bitsOf(f);
  for (float f : tileColToWorldCoord) out[n++] = bitsOf(f);
  for (float f : cellRowToWorldCoord) out[n++] = bitsOf(f);
  for (float f : cellColToWorldCoord) out[n++] = bitsOf(f);
}
PROBE float probe_smap_elevation(float x, float y, float z) { return GameMap->getTerrainElevation({x, y, z}); }
PROBE float probe_ter_new_elevation(float x, float y, float z) {
  vector_3d p{x, y, z};
  return newTerrainElevation(p);
}
PROBE int32_t probe_smap_passable(float x, float y, float z) { return GameMap->cellPassable({x, y, z}); }
PROBE void probe_smap_positions(float x, float y, float z, int32_t* out) {
  GameMap->worldToMapPos({x, y, z}, out[0], out[1], out[2], out[3]);
  GameMap->worldToMapTilePos({x, y, z}, out[4], out[5]);
  worldCoordToMapCell({x, y, z}, out[6], out[7]);
}
PROBE void probe_smap_tile(int32_t row, int32_t col, uint32_t* out) {
  out[0] = uint32_t(GameMap->inBounds(row, col));
  if (out[0]) {
    const MapTile t = GameMap->getTile(row, col);
    out[1] = t.word0;
    out[2] = t.word1;
  }
}
// The blocks' table (totalBlocks + 1 addresses), the scenario map's cells and pathMap.
PROBE void probe_ter_blocks_table(uint32_t* out) {
  for (int32_t i = 0; i <= Terrain::totalBlocks; i++) out[i] = Terrain::mapBlockManager->blocks[i];
}
PROBE const uint8_t* probe_smap_cells() { return reinterpret_cast<const uint8_t*>(GameMap->map); }
PROBE const uint8_t* probe_smap_path_map() { return GameMap->pathMap; }

// The camera and the terrain's drawing (src/Camera, Terrain's render): one camera, the map's first window, a pane,
// the draw list, and the game world's stand-ins the drawing reads, set as the test sets the original's.
#include "Camera/camera.h"
namespace {
Camera camProbe;
Scenario camScenario;
Team camTeams[2];
GlobalMap camGlobalMap;
Palette camPalette;
}  // namespace
// Window 0 and pane 0 (probe_vfx_window/pane) are the screen; the fade tables the original's.
PROBE void probe_cam_setup(uint8_t* fadeTables, int32_t levels, int32_t offset, int32_t width, int32_t height,
                           int32_t poolSize, int32_t maxElements) {
  if (!application) application = new aSystem;
  application->screenWidth = width;
  application->screenHeight = height;
  camPalette.fadeTables = fadeTables;
  camPalette.numBitmapHazeLevels = levels;
  camPalette.hazePaletteOffset = offset;
  gamePalette = &camPalette;
  globalPane = &probePanes[0];
  events.scenario = &camScenario;
  homeTeam = &camTeams[0];
  innerSphereTeam = &camTeams[1];
  GlobalMoveMap = &camGlobalMap;
  ElementPool::init(poolSize);
  probeList = ElementBuffer{};
  probeList.init(maxElements, 0, 8);
  ElementList = &probeList;
  eye = &camProbe;
}
// The stand-ins: AlwaysRevealed, GodMode, the home team (0 the Inner Sphere's, 1 a Clan one: its id -1), the doors
// (count records of 0x3b bytes), drawTerrainGrid, forceAlways, the turn.
PROBE void probe_cam_world(int32_t revealed, int32_t god, int32_t clan, const uint8_t* doors, int32_t count,
                           int32_t grid, int32_t always, int32_t turn) {
  camScenario.alwaysRevealed = uint8_t(revealed);
  camScenario.godMode = uint8_t(god);
  camTeams[0].alignment = clan ? -1 : 0;
  camTeams[1].alignment = 0;
  homeTeam = clan ? &camTeams[0] : &camTeams[1];
  static std::vector<uint8_t> doorBytes;
  doorBytes.assign(doors, doors + count * 0x3b);
  camGlobalMap.numDoors = count;
  camGlobalMap.doors = reinterpret_cast<GlobalMapDoor*>(doorBytes.data());
  events.drawTerrainGrid = grid;
  forceAlways = uint8_t(always);
  events.turn = turn;
}
PROBE Camera* probe_cam_camera() { return &camProbe; }
PROBE void probe_cam_init() {
  camProbe = Camera{};  // as the test clears the original's
  camProbe.init();
}
// The camera's 0x100 bytes as the original lays them out (pointers: 1 when set), and set from them.
void cameraFields(const Camera& c, uint32_t* out);
PROBE void probe_cam_fields(uint32_t* out) { cameraFields(camProbe, out); }
void cameraFields(const Camera& c, uint32_t* out) {
  std::memset(out, 0, 0x100);
  auto f = [&](int32_t off, float v) { out[off / 4] = probeBits(v); };
  auto i = [&](int32_t off, int32_t v) { out[off / 4] = uint32_t(v); };
  f(0x04, c.pixelScalar), f(0x08, c.projectionAngle), f(0x0c, c.projSin), f(0x10, c.projCos);
  f(0x14, c.width), f(0x18, c.height), f(0x1c, c.halfWidth), f(0x20, c.halfHeight);
  f(0x24, c.screen100.x), f(0x28, c.screen100.y), f(0x2c, c.screen50.x), f(0x30, c.screen50.y);
  f(0x34, c.lastScreen100.x), f(0x38, c.lastScreen100.y), f(0x3c, c.lastScreen50.x), f(0x40, c.lastScreen50.y);
  i(0x44, c.mode), i(0x48, c.backgroundColor), i(0x4c, c.hazeLevel), i(0x50, c.hazeInc), i(0x54, c.field54);
  i(0x58, c.mainWindow), i(0x5c, c.target != nullptr), i(0x60, c.partNumber), i(0x64, c.objectClassId);
  i(0x68, c.fallbackTarget != nullptr);
  std::memcpy(out + 0x6c / 4, c.field6c, sizeof c.field6c);
  f(0x78, c.lastFacing.x), f(0x7c, c.lastFacing.y), f(0x80, c.lastFacing.z);
  f(0x84, c.field84.x), f(0x88, c.field84.y), f(0x8c, c.field84.z);
  f(0x90, c.scrollFrom.x), f(0x94, c.scrollFrom.y), f(0x98, c.scrollFrom.z), i(0x9c, c.scrollDone);
  f(0xa0, c.jumpThreshold), f(0xa4, c.camSpeed), f(0xa8, c.camDistance), i(0xac, c.changed), i(0xb0, c.fieldB0);
  f(0xb4, c.distanceFactor), i(0xb8, c.terrainWindow != nullptr);
  f(0xbc, c.position.x), f(0xc0, c.position.y), f(0xc4, c.position.z);
  std::memcpy(out + 0xc8 / 4, c.fieldC8, sizeof c.fieldC8);
  i(0xd0, c.id), i(0xd4, c.ready), i(0xd8, c.active), i(0xdc, c.window != nullptr), i(0xe0, c.cameraScale);
  i(0xe4, c.swoopy), i(0xe8, c.settled), i(0xec, c.scrollyCam), i(0xf0, c.scrolling);
  f(0xf4, c.speedFactor), f(0xf8, c.distanceThreshold), f(0xfc, c.minScrollSpeed);
}
// The fields the test sets (the view and the look): pixel size, angle and its sine and cosine, the view's size,
// the screen positions, haze, the zoom, the position.
PROBE void probe_cam_set(const uint32_t* w) {
  Camera& c = camProbe;
  auto f = [&](int32_t off) { return probeFloat(int32_t(w[off / 4])); };
  c.projectionAngle = f(0x08), c.projSin = f(0x0c), c.projCos = f(0x10);
  c.width = f(0x14), c.height = f(0x18), c.halfWidth = f(0x1c), c.halfHeight = f(0x20);
  c.screen100 = {f(0x24), f(0x28)}, c.screen50 = {f(0x2c), f(0x30)};
  c.lastScreen100 = {f(0x34), f(0x38)}, c.lastScreen50 = {f(0x3c), f(0x40)};
  c.mode = int32_t(w[0x44 / 4]), c.hazeLevel = int32_t(w[0x4c / 4]), c.hazeInc = int32_t(w[0x50 / 4]);
  c.changed = int32_t(w[0xac / 4]), c.active = int32_t(w[0xd8 / 4]), c.cameraScale = int32_t(w[0xe0 / 4]);
  c.position = {f(0xbc), f(0xc0), f(0xc4)};
}
PROBE void probe_cam_set_position(float x, float y, float z) { camProbe.setPosition({x, y, z}); }
PROBE void probe_cam_scroll(int32_t dx, int32_t dy) { camProbe.scrollCamera(dx, dy); }
PROBE int32_t probe_cam_update() { return camProbe.update(); }

// MC1-224: the camera's target, a stand-in mover (an object of class 0: not a mech) whose position, frame, velocity and
// revealed flag the test sets, and the camera's follow fields (words laid out as the original's, 0x100 bytes).
struct CamTarget : GameObject {
  vector_3d at{}, speed{};
  frame_of_ref frame{};
  int32_t revealed = 1;
  vector_3d getPosition() override { return at; }
  vector_3d getVelocity() override { return speed; }
  frame_of_ref getFrame() override { return frame; }
  int32_t isRevealed() override { return revealed; }
};
CamTarget camTarget;
PROBE void probe_cam_target(const float* v, int32_t revealed, float frameLength) {
  camTarget.objectClass = 0;
  camTarget.at = {v[0], v[1], v[2]};
  camTarget.frame.i = {v[3], v[4], v[5]}, camTarget.frame.j = {v[6], v[7], v[8]}, camTarget.frame.k = {v[9], v[10], v[11]};
  camTarget.speed = {v[12], v[13], v[14]};
  camTarget.revealed = revealed;
  shell.frameLength = frameLength;
}
PROBE void probe_cam_follow(const uint32_t* w) {
  Camera& c = camProbe;
  auto f = [&](int32_t off) { return probeFloat(int32_t(w[off / 4])); };
  c.mode = int32_t(w[0x44 / 4]);
  c.target = w[0x5c / 4] != 0 ? &camTarget : nullptr;
  c.lastFacing = {f(0x78), f(0x7c), f(0x80)};
  c.scrollFrom = {f(0x90), f(0x94), f(0x98)}, c.scrollDone = int32_t(w[0x9c / 4]);
  c.jumpThreshold = f(0xa0), c.camSpeed = f(0xa4), c.camDistance = f(0xa8);
  c.changed = int32_t(w[0xac / 4]), c.fieldB0 = int32_t(w[0xb0 / 4]), c.distanceFactor = f(0xb4);
  c.position = {f(0xbc), f(0xc0), f(0xc4)};
  c.swoopy = int32_t(w[0xe4 / 4]), c.settled = int32_t(w[0xe8 / 4]), c.scrollyCam = int32_t(w[0xec / 4]);
  c.scrolling = int32_t(w[0xf0 / 4]), c.speedFactor = f(0xf4), c.distanceThreshold = f(0xf8);
}
PROBE int32_t probe_cam_change_target(int32_t jump) { return camProbe.changeTarget(static_cast<void*>(&camTarget), jump); }
PROBE void probe_cam_project(float x, float y, float z, float* out) {
  vector_3d p{x, y, z};
  vector_2d a, b;
  land->projectTerrain(p, a, b);
  out[0] = a.x, out[1] = a.y, out[2] = b.x, out[3] = b.y;
}
PROBE int32_t probe_cam_vertex_project(int32_t block, int32_t vertex, float* out) {
  vector_2d s;
  const int32_t r = camProbe.vertexProject(block, vertex, s);
  out[0] = s.x, out[1] = s.y;
  return r;
}
PROBE uint32_t probe_cam_inverse(float x, float y, float* out) {
  vector_2d s{x, y};
  vector_3d w;
  const uint32_t r = camProbe.inverseProject(s, w);
  out[0] = w.x, out[1] = w.y, out[2] = w.z;
  return r;
}
PROBE int32_t probe_cam_screen_pos(int32_t block, int32_t vertex, float* out) {
  vector_2d s;
  const int32_t r = camProbe.terrainWindow->getVertexScreenPos(block, vertex, s);
  out[0] = s.x, out[1] = s.y;
  return r;
}
PROBE int32_t probe_cam_shows(float x, float y, float z) {
  vector_3d p{x, y, z};
  return camProbe.terrainWindow->cameraShowsPosition(p);
}
PROBE void probe_cam_set_top_left(float x, float y) { camProbe.terrainWindow->topLeft = {x, y}; }
PROBE int32_t probe_cam_scale_table(UserHeap* heap, uint8_t* out) {
  cameraHeap = heap;
  scaleTable = nullptr;
  const int32_t r = camProbe.buildScaleTable();
  if (r == 0) std::memcpy(out, scaleTable, 0x700);
  return r;
}
// Terrain::newWindow for the camera, kept as its window; 1 when made.
PROBE int32_t probe_cam_new_window() {
  camProbe.terrainWindow = land->newWindow(&camProbe);
  return camProbe.terrainWindow != nullptr;
}
PROBE int32_t probe_cam_window_update(int32_t force) { return camProbe.terrainWindow->update(force); }
// The frame's drawing: the list reset, Terrain::render, the list sorted and drawn.
PROBE void probe_cam_render(int32_t hazeLevel, int32_t pass, int32_t lines) {
  ElementPool::reset();
  probeList.reset();
  land->render(hazeLevel, uint8_t(pass), &camProbe);
  if (lines) land->drawLines();
}
// The window's fields (+0x08 to +0x2c, the camera as 1), MapBlockManager's +0x28 and +0x2c, the globals.
PROBE void probe_cam_window(uint32_t* out) {
  const TerrainWindow* w = camProbe.terrainWindow;
  int32_t n = 0;
  out[n++] = w->camera != nullptr;
  out[n++] = uint32_t(w->cameraActive);
  out[n++] = probeBits(w->position.x), out[n++] = probeBits(w->position.y), out[n++] = probeBits(w->position.z);
  out[n++] = uint32_t(w->numVertices), out[n++] = uint32_t(w->numTiles), out[n++] = uint32_t(w->windowNumber);
  out[n++] = probeBits(w->topLeft.x), out[n++] = probeBits(w->topLeft.y);
  out[n++] = uint32_t(Terrain::mapBlockManager->blockCol), out[n++] = uint32_t(Terrain::mapBlockManager->blockRow);
  out[n++] = uint32_t(numTerrainFaces), out[n++] = uint32_t(Terrain::forceRedraw);
  out[n++] = uint32_t(tileCacheReqs), out[n++] = uint32_t(tileCacheHits), out[n++] = uint32_t(tileCacheMiss);
}
// The draw list: each group opened (depth's bits, sortable, its elements' count), then each element's line fields
// (depth's bits, from, to, color, drawn, table set). Returns the words written.
PROBE int32_t probe_cam_list(uint32_t* out, int32_t room) {
  ElementBuffer& b = probeList;
  int32_t n = 0;
  out[n++] = uint32_t(b.numGroups);
  for (int32_t g = 0; g < b.numGroups && n + 3 < room; g++) {
    const ElementGroup& grp = b.groups[g];
    out[n++] = probeBits(grp.depth), out[n++] = uint32_t(grp.sortable), out[n++] = uint32_t(grp.count);
  }
  for (int32_t i = 0; i < b.count && n + 8 < room; i++) {
    const auto* l = static_cast<const LineElement*>(b.elements[i]);
    out[n++] = probeBits(l->depth), out[n++] = probeBits(l->from.x), out[n++] = probeBits(l->from.y);
    out[n++] = probeBits(l->to.x), out[n++] = probeBits(l->to.y), out[n++] = uint32_t(l->color);
    out[n++] = uint32_t(l->drawn), out[n++] = l->table != nullptr;
  }
  return n;
}
PROBE void probe_cam_set_z(float z) { camProbe.position.z = z; }

// Camera::render (MC1-48): its hooks stood in for as the test's stubs do on the original's side. The view window's
// pane is probePanes[1]; the craters and objects are counted (the objects' asking for the frame again once when
// told); the camera circle's point is the one given. The screen port's frame is the screen (probePanes[0]).
#include "Camera/camlist.h"
#include "gui/aport.h"
#include "sprite/sprtmgr.h"
namespace {
int32_t crCraters, crObjects, crRestart, crCircle, crCircleX, crCircleY;
alignas(aPort) unsigned char crPortBytes[sizeof(aPort)];
}  // namespace
// The art fast file's slot added (the terrain's kept), artPath, objectCache and the stand-ins.
PROBE int32_t probe_cr_setup(const char* artFst, UserHeap* objects) {
  FastFile** grown = static_cast<FastFile**>(std::calloc(size_t(maxFastFiles + 1), sizeof(FastFile*)));
  for (int32_t i = 0; i < maxFastFiles; i++) grown[i] = fastFiles[i];
  fastFiles = grown;
  maxFastFiles++;
  std::snprintf(artPath, sizeof artPath, "%s", "data\\art\\");
  objectCache = objects;
  if (spriteManager == nullptr) spriteManager = new SpriteManager;
  auto* port = ::new (crPortBytes) aPort;
  port->frameValue = &probePanes[0];
  screenPort = port;
  cameraHooks.windowPane = [](Camera*) { return &probePanes[1]; };
  cameraHooks.renderCraters = [] { crCraters++; };
  cameraHooks.renderObjects = [] {
    crObjects++;
    if (crRestart != 0) crRestart = 0, gRestartRender = 1;
  };
  cameraHooks.circlePoint = [](Camera*, int32_t& x, int32_t& y) {
    x = crCircleX, y = crCircleY;
    return crCircle;
  };
  return FastFileInit(artFst);
}
// One frame: the window set or not, the circle's point (has: the window's object), drawCameraCircle, the pause
// flags, a restart asked for. out: the craters' and objects' counts, lastZoom, currentScaleFactor's bits,
// MaxObjectsDrawn, dumpedRecent, gRestartRender, the pane after (0 the screen's, 1 the window's), pauseShape and
// askedShape loaded.
PROBE void probe_cr_render(int32_t window, int32_t has, int32_t x, int32_t y, int32_t circle, int32_t paused,
                           int32_t asked, int32_t restart, uint32_t* out) {
  static int32_t windowStandIn;
  camProbe.window = window ? &windowStandIn : nullptr;
  crCircle = has, crCircleX = x, crCircleY = y, crRestart = restart;
  drawCameraCircle = circle;
  events.gamePaused = paused;
  events.gameAsked = asked;
  crCraters = crObjects = 0;
  dumpedRecent = 0;
  probeList.reset();
  globalPane = &probePanes[0];
  camProbe.render();
  out[0] = uint32_t(crCraters), out[1] = uint32_t(crObjects), out[2] = uint32_t(lastZoom);
  out[3] = probeBits(currentScaleFactor), out[4] = uint32_t(MaxObjectsDrawn), out[5] = uint32_t(dumpedRecent);
  out[6] = uint32_t(gRestartRender), out[7] = globalPane == &probePanes[1];
  out[8] = pauseShape != nullptr, out[9] = askedShape != nullptr;
}

// ---- The camera list (MC1-48), test_camera_list.py. The view windows and the interface's main window stood in
// (the original's are stubbed the same way): counted when made and let go.
namespace {
int32_t clWindowsMade = 0, clWindowsGone = 0, clMainMade = 0, clMainGone = 0, clMainLive = 0;
int32_t clWindowStandIn = 0;
Camera* clCamera(int32_t index) {
  Link* l = cameraList ? cameraList->head : nullptr;
  for (int32_t i = 0; l != nullptr && i < index; i++) l = l->next;
  return l ? static_cast<CameraNode*>(l)->camera : nullptr;
}
uint32_t clAddress(const Camera* c) { return c ? heapObjectAddress(cameraHeap, c) : 0; }
}  // namespace
// cameraPath and the hooks (test_scninit_world.py's too).
PROBE void probe_cl_hooks() {
  std::snprintf(cameraPath, sizeof cameraPath, "%s", "data\\cameras\\");
  cameraHooks.makeWindow = [](Camera* c, uint32_t, uint32_t, uint32_t, uint32_t, int32_t) {
    clWindowsMade++;
    if (c->mainWindow != 0 && clMainLive == 0) clMainMade++, clMainLive = 1;
    c->window = &clWindowStandIn;
    return int32_t(0);
  };
  cameraHooks.destroyWindow = [](Camera*) { clWindowsGone++; };
  cameraHooks.destroyMainHolder = [] {
    if (clMainLive != 0) clMainGone++, clMainLive = 0;
  };
  cameraHooks.findObject = [](int32_t, int32_t) -> void* { return nullptr; };
  cameraHooks.showWindow = [](Camera*) {};
}
// MISC.FST in a further fast file slot (the terrain's kept), cameraPath, the hooks.
PROBE int32_t probe_cl_setup(const char* fst) {
  FastFile** grown = static_cast<FastFile**>(std::calloc(size_t(maxFastFiles + 1), sizeof(FastFile*)));
  for (int32_t i = 0; i < maxFastFiles; i++) grown[i] = fastFiles[i];
  fastFiles = grown;
  maxFastFiles++;
  probe_cl_hooks();
  return FastFileInit(fst);
}
// The list made as Scenario::init makes it, and init(fit, heapSize).
PROBE int32_t probe_cl_init(const char* fit, uint32_t heapSize) {
  cameraList = new CameraList;
  return cameraList->init(fit, heapSize);
}
// 0 find(name), 1 find(x, name), 2 findNext(camera y, x), 3 activateAllReady, 4 activate(name), 5 activate(x, name),
// 6 deactivateAll, 7 deactivate(name), 8 changeCamera(x, name), 9 changeCamera(camera y), 10 renderView (a window
// no camera has), 11 update, 12 findCameraFromIDNumber(x), 13 findCameraFromObject(none), 14 findNextAvailable,
// 15 remove(camera y), 16 removeAll, 17 destroy, 18 delete. A camera answered as its heap address.
PROBE int32_t probe_cl_call(int32_t op, int32_t x, int32_t y, const char* name) {
  CameraList* l = cameraList;
  static int32_t otherWindow;
  switch (op) {
    case 0: return int32_t(clAddress(l->find(name)));
    case 1: return int32_t(clAddress(l->find(x, name)));
    case 2: return int32_t(clAddress(l->findNext(clCamera(y), x)));
    case 3: return int32_t(clAddress(l->activateAllReady()));
    case 4: return int32_t(clAddress(l->activate(name)));
    case 5: return int32_t(clAddress(l->activate(x, name)));
    case 6: return l->deactivateAll(), 0;
    case 7: return l->deactivate(name), 0;
    case 8: return l->changeCamera(x, name);
    case 9: return l->changeCamera(clCamera(y));
    case 10: return l->renderView(&otherWindow), 0;
    case 11: return l->update();
    case 12: return int32_t(clAddress(l->findCameraFromIDNumber(x)));
    case 13: return int32_t(clAddress(l->findCameraFromObject(nullptr)));
    case 14: return int32_t(clAddress(l->findNextAvailable()));
    case 15: return l->remove(clCamera(y));
    case 16: return l->removeAll(), 0;
    case 17: return l->destroy(), 0;
    case 18: {
      delete l;  // the destructor: destroy again, then the links
      cameraList = nullptr;
      return 0;
    }
  }
  return -1;
}
// out: the list's fields (currentClass, lastCamera, current, field18, heap set, numCameras, destroying), its cameras'
// count, then up to 4 cameras' heap addresses; the windows made and let go, the main window made and let go.
PROBE void probe_cl_fields(uint32_t* out) {
  std::memset(out, 0, 16 * 4);
  out[12] = uint32_t(clWindowsMade), out[13] = uint32_t(clWindowsGone), out[14] = uint32_t(clMainMade);
  out[15] = uint32_t(clMainGone);
  const CameraList* l = cameraList;
  if (l == nullptr) return;
  out[0] = uint32_t(l->currentClass), out[1] = clAddress(l->lastCamera), out[2] = clAddress(l->current);
  out[3] = l->field18 != nullptr, out[4] = l->heap != nullptr, out[5] = l->numCameras, out[6] = uint32_t(l->destroying);
  int32_t n = 0;
  for (Link* k = l->head; k != nullptr; k = k->next, n++)
    if (n < 4) out[8 + n] = clAddress(static_cast<CameraNode*>(k)->camera);
  out[7] = uint32_t(n);
}
// The camera at `index` in the list: its 0x100 bytes as probe_cam_fields gives them (0 when none).
PROBE int32_t probe_cl_camera(int32_t index, uint32_t* out) {
  const Camera* c = clCamera(index);
  if (c == nullptr) return 0;
  cameraFields(*c, out);
  return 1;
}
// A camera's height (+0xc4, the ground's under it: within 1e-5 of the original's) set to the original's.
PROBE void probe_cl_set_z(int32_t index, float z) {
  if (Camera* c = clCamera(index)) c->position.z = z;
}
PROBE UserHeap* probe_cl_heap() { return cameraList ? cameraList->heap : nullptr; }

// The appearance types (src/Appear, src/sprite, MC1-44): the sprite manager and the type list made as the game
// makes them, each type's frames asked for, and what they hold in the original's layout.
#include "Appear/apprtype.h"
#include "Appear/lineappr.h"
#include "sprite/actor.h"
#include "sprite/armactor.h"
#include "sprite/bactor.h"
#include "sprite/elmtree.h"
#include "sprite/gvactor.h"
#include "sprite/lactor.h"
#include "sprite/mactor.h"
#include "sprite/puactor.h"
#include "sprite/sprite.h"
#include "sprite/spritree.h"
#include "sprite/sprtmgr.h"
#include "Sound/soundsys.h"
namespace {
Camera apprEye;  // Camera's operator new is its list's heap's: a plain one here
uint32_t dataAddr(const void* p) { return p ? spriteManager->dataHeap->addressOf(p) : 0; }
uint32_t shapeAddr(const void* p) { return p ? spriteManager->shapeHeap->addressOf(p) : 0; }
uint32_t shapeBlock(const Shape* s) { return heapObjectAddress(spriteManager->dataHeap, s); }
void put32(uint8_t* out, int off, uint32_t v) { std::memcpy(out + off, &v, 4); }
}  // namespace
PROBE void probe_appr_setup(const char* path, const char* cdPath, int32_t use90, int32_t demo) {
  std::snprintf(spritePath, sizeof spritePath, "%s", path);
  std::snprintf(CDspritePath, sizeof CDspritePath, "%s", cdPath);
  use90PixelSprite = use90;
  InDemo = demo;
}
// The camera: -1 none, else one whose cameraScale is `scale` (1 zoomed out).
PROBE void probe_appr_eye(int32_t scale) {
  if (scale < 0) {
    eye = nullptr;
  } else {
    apprEye.cameraScale = scale;
    eye = &apprEye;
  }
}
PROBE int32_t probe_sm_init(uint32_t shapeSize, uint32_t dataSize, const char* name) {
  spriteManager = new SpriteManager;
  return spriteManager->init(shapeSize, dataSize, name);
}
// Returns 1 when a heap's damage report stopped it (the game's Fatal; what it was doing is left as it was).
PROBE int32_t probe_sm_destroy() {
  std::jmp_buf stop;
  heapStop = &stop;
  if (setjmp(stop) != 0) {
    heapStop = nullptr;
    return 1;
  }
  spriteManager->destroy();
  heapStop = nullptr;
  delete spriteManager;
  spriteManager = nullptr;
  return 0;
}
PROBE void probe_sm_heaps(HeapManager** out) {
  out[0] = spriteManager->shapeHeap;
  out[1] = spriteManager->dataHeap;
}
// The manager's 0x40 bytes as the original's (its two heaps' objects, plain allocations, left 0), and the gRestartRender,
// dumpedRecent, dynamicFrameTiming globals.
PROBE void probe_sm_image(uint8_t* out, uint32_t* globals) {
  SpriteManager* m = spriteManager;
  std::memset(out, 0, 0x40);
  put32(out, 8, uint32_t(m->numShapeFiles));
  put32(out, 0xc, m->shapeHeapSize);
  put32(out, 0x10, dataAddr(m->shapeFiles90.words));
  put32(out, 0x14, dataAddr(m->shapeFiles.words));
  for (int i = 0; i < 4; i++) {
    put32(out, 0x18 + 4 * i, m->mechFiles[i].words ? systemHeap->addressOf(m->mechFiles[i].words) : 0);
    put32(out, 0x28 + 4 * i, m->mechFiles90[i].words ? systemHeap->addressOf(m->mechFiles90[i].words) : 0);
  }
  put32(out, 0x38, shapeBlock(m->lruHead));
  put32(out, 0x3c, shapeBlock(m->lruTail));
  globals[0] = uint32_t(gRestartRender);
  globals[1] = uint32_t(dumpedRecent);
  globals[2] = uint32_t(dynamicFrameTiming);
}
// Each Shape in the LRU list, oldest first: its block, then its 0x14 bytes as the original's. Returns the count.
PROBE int32_t probe_sm_lru(uint32_t* out, int32_t room) {
  int32_t n = 0;
  for (Shape* s = spriteManager->lruHead; s != nullptr && n + 6 <= room; s = s->next) {
    out[n++] = shapeBlock(s);
    out[n++] = shapeAddr(s->frameList);
    out[n++] = shapeAddr(s->stupidHeader);
    out[n++] = s->lastTurnUsed;
    out[n++] = shapeBlock(s->next);
    out[n++] = s->owner ? AppearanceType::blockOf(s->owner) : s->orphanOwner;
  }
  return n / 6;
}
// The open packet files' objects in systemHeap (their blocks, the original's File objects there).
PROBE int32_t probe_sm_files(uint32_t* out) {
  int32_t n = 0;
  SpriteManager* m = spriteManager;
  for (PacketFileTable* t : {&m->shapeFiles90, &m->shapeFiles}) out[n++] = (*t)[0] ? fileObjectBlock((*t)[0]) : 0;
  for (int k = 0; k < 2; k++)
    for (int i = 0; i < 4; i++) {
      PacketFileTable& t = k == 0 ? m->mechFiles[i] : m->mechFiles90[i];
      for (int j = 0; j < 25; j++) out[n++] = t.ptrs && t[j] ? fileObjectBlock(t[j]) : 0;
    }
  return n;
}
PROBE int32_t probe_atl_init(const char* name, uint32_t size) {
  appearanceTypeList = new AppearanceTypeList;
  return appearanceTypeList->init(name, size);
}
// Returns 1 when a heap's damage report stopped it, as probe_sm_destroy.
PROBE int32_t probe_atl_destroy() {
  std::jmp_buf stop;
  heapStop = &stop;
  if (setjmp(stop) != 0) {
    heapStop = nullptr;
    return 1;
  }
  appearanceTypeList->destroy();
  heapStop = nullptr;
  delete appearanceTypeList;
  appearanceTypeList = nullptr;
  return 0;
}
PROBE HeapManager* probe_atl_heap() { return AppearanceTypeList::appearanceHeap; }
// The list's 0xc bytes as the original's.
PROBE void probe_atl_image(uint32_t* out) {
  AppearanceTypeList* l = appearanceTypeList;
  out[0] = AppearanceType::blockOf(l->head);
  out[1] = AppearanceType::blockOf(l->tail);
  out[2] = l->spriteFile ? fileObjectBlock(l->spriteFile) : 0;
}
PROBE AppearanceType* probe_atl_get(uint32_t id, int32_t keep) { return appearanceTypeList->getAppearance(id, keep); }
PROBE int32_t probe_atl_remove(AppearanceType* t) { return appearanceTypeList->removeAppearance(t); }
PROBE uint32_t probe_appr_block(AppearanceType* t) { return AppearanceType::blockOf(t); }
// A type's bytes as the original's (its vtable left 0); returns its class (the id's top byte), 0 for unknown.
PROBE int32_t probe_appr_image(AppearanceType* t, uint8_t* out) {
  std::memset(out, 0, 0x58);
  put32(out, 4, uint32_t(t->numUsers));
  put32(out, 8, t->appearanceNum);
  put32(out, 0xc, AppearanceType::blockOf(t->next));
  put32(out, 0x10, uint32_t(t->keep));
  put32(out, 0x14, heapObjectAddress(spriteManager->dataHeap, t->usersHead));
  put32(out, 0x18, heapObjectAddress(spriteManager->dataHeap, t->usersTail));
  put32(out, 0x1c, uint32_t(t->upperLeftX));
  put32(out, 0x20, uint32_t(t->upperLeftY));
  put32(out, 0x24, uint32_t(t->lowerRightX));
  put32(out, 0x28, uint32_t(t->lowerRightY));
  if (auto* v = dynamic_cast<VFXAppearanceType*>(t)) {
    put32(out, 0x2c, dataAddr(v->states));
    put32(out, 0x30, dataAddr(v->subStates));
    put32(out, 0x34, dataAddr(v->shapes.words));
    out[0x38] = v->numStates, out[0x39] = v->scaled;
    std::memcpy(out + 0x3a, &v->numShapes, 2);
    put32(out, 0x3c, uint32_t(v->delta));
    return 2;
  }
  if (auto* v = dynamic_cast<GVAppearanceType*>(t)) {
    put32(out, 0x2c, dataAddr(v->states));
    put32(out, 0x30, dataAddr(v->shapes.words));
    put32(out, 0x34, v->numParts);
    std::memcpy(out + 0x38, &v->turretOffset, 4);
    put32(out, 0x3c, v->numShapes);
    put32(out, 0x40, uint32_t(v->fourStates));
    return 5;
  }
  if (auto* v = dynamic_cast<PUAppearanceType*>(t)) {
    put32(out, 0x2c, dataAddr(v->states));
    put32(out, 0x30, dataAddr(v->shapes.words));
    out[0x34] = v->scaled;
    put32(out, 0x38, v->numShapes);
    return 9;
  }
  if (auto* v = dynamic_cast<ArmAppearanceType*>(t)) {
    put32(out, 0x2c, dataAddr(v->data));
    put32(out, 0x30, dataAddr(v->shapes.words));
    out[0x34] = v->checkForHeader;
    put32(out, 0x38, v->numShapes);
    return 6;
  }
  if (auto* v = dynamic_cast<VFXBuildingAppearanceType*>(t)) {
    put32(out, 0x2c, dataAddr(v->shapes.words));
    put32(out, 0x30, v->numFrames);
    put32(out, 0x34, dataAddr(v->animStates));
    put32(out, 0x38, v->numAnimStates);
    put32(out, 0x3c, v->numShapes);
    return 7;
  }
  if (auto* v = dynamic_cast<LineAppearanceType*>(t)) {
    put32(out, 0x2c, v->states && v->lineHeap ? v->lineHeap->addressOf(v->states) : 0);
    return 4;
  }
  if (auto* v = dynamic_cast<SpriteTree*>(t)) {
    put32(out, 0x2c, dataAddr(v->info));
    put32(out, 0x30, dataAddr(v->gestures));
    put32(out, 0x34, dataAddr(v->special));
    put32(out, 0x38, dataAddr(v->shapes.words));
    put32(out, 0x3c, v->legFile), put32(out, 0x40, v->torsoFile);
    put32(out, 0x44, v->rightArmFile), put32(out, 0x48, v->leftArmFile);
    put32(out, 0x4c, dataAddr(v->transitions));
    put32(out, 0x50, uint32_t(v->preloaded));
    put32(out, 0x54, uint32_t(v->numShapes));
    return 1;
  }
  if (auto* v = dynamic_cast<ElementalTree*>(t)) {
    put32(out, 0x2c, dataAddr(v->gestures));
    put32(out, 0x30, v->numGestures);
    put32(out, 0x34, dataAddr(v->shapes.words));
    put32(out, 0x38, dataAddr(v->jumpMaxDistance));
    put32(out, 0x3c, v->numShapes);
    return 8;
  }
  return 0;
}
// A line type's own heap.
PROBE HeapManager* probe_appr_line_heap(AppearanceType* t) {
  auto* v = dynamic_cast<LineAppearanceType*>(t);
  return v ? v->lineHeap : nullptr;
}
// The frames asked for: each returns the Shape's block (0 for none).
PROBE uint32_t probe_vfx_get_shape(AppearanceType* t, int32_t state, int32_t sub, int32_t rot, float* rate,
                                   int32_t* flip) {
  return shapeBlock(static_cast<VFXAppearanceType*>(t)->getShape(state, uint8_t(sub), rot, 0, *rate, *flip));
}
PROBE uint32_t probe_gv_get_shape(AppearanceType* t, int32_t state, int32_t rot, int32_t part, float* rate) {
  return shapeBlock(static_cast<GVAppearanceType*>(t)->getShape(state, rot, part, *rate));
}
PROBE uint32_t probe_pu_get_shape(AppearanceType* t, int32_t state, int32_t rot, int32_t part, float* rate) {
  return shapeBlock(static_cast<PUAppearanceType*>(t)->getShape(state, rot, part, *rate));
}
PROBE uint32_t probe_arm_get_shape(AppearanceType* t, int32_t rot, float* rate, int32_t* flip) {
  return shapeBlock(static_cast<ArmAppearanceType*>(t)->getShape(rot, 0, *rate, *flip));
}
PROBE uint32_t probe_bld_get_shape(AppearanceType* t, uint32_t frame, int32_t tile) {
  auto* v = static_cast<VFXBuildingAppearanceType*>(t);
  return shapeBlock(tile ? v->getTileShape(frame) : v->getShape(frame));
}
PROBE uint32_t probe_tree_get_gesture(AppearanceType* t, int32_t g, int32_t part, float rot, int32_t* flip,
                                      float* rate, int32_t use90) {
  return shapeBlock(static_cast<SpriteTree*>(t)->getGesture(g, part, rot, 0.0f, *flip, *rate, 0, use90));
}
PROBE void probe_tree_set_gesture(AppearanceType* t, int32_t g, int32_t part, float rot, int32_t* flip, float* rate) {
  static_cast<SpriteTree*>(t)->setGesture(g, part, rot, 0.0f, *flip, *rate);
}
PROBE void probe_tree_preload(AppearanceType* t) { static_cast<SpriteTree*>(t)->preloadGestures(0, 0.0f); }
PROBE uint32_t probe_elm_get_gesture(AppearanceType* t, int32_t g, float rot, float* rate) {
  return shapeBlock(static_cast<ElementalTree*>(t)->getGesture(g, rot, *rate, 0));
}
PROBE void probe_elm_set_gesture(AppearanceType* t, int32_t g, float rot, float* rate) {
  static_cast<ElementalTree*>(t)->setGesture(g, rot, *rate);
}
// A Shape's table (its frames, in the shape heap): the address and the port's pointer, by block.
PROBE const uint8_t* probe_sm_shape_table(uint32_t block) {
  for (Shape* s = spriteManager->lruHead; s != nullptr; s = s->next)
    if (shapeBlock(s) == block) return s->frameList;
  return nullptr;
}
PROBE int32_t probe_sprite_gesture_init(uint8_t* block, int32_t gesture, uint8_t** out) {
  SpriteGesture g;
  const int32_t r = g.init(block, gesture);
  out[0] = g.data, out[1] = g.shapes;
  return r;
}
// An appearance standing in for MC1-48's: the class the type's removeShape looks at, its block in the types' heap
// (0x100 bytes on both sides), each of its frame fields set to the Shape whose block is `shapeBlock` (0 none), and
// added to the type's users.
namespace {
Shape* shapeByBlock(uint32_t block) {
  for (Shape* s = spriteManager->lruHead; s != nullptr; s = s->next)
    if (shapeBlock(s) == block) return s;
  return nullptr;
}
template <class A>
Appearance* newAppearance() {
  void* p = heapObjectNew(AppearanceTypeList::appearanceHeap, sizeof(A), 0x100);
  if (p == nullptr) return nullptr;  // none in a full heap
  // A mech's constructor (its init(0, 0)) reads the shadows the first time; these stand-ins hold frames only, as
  // the original's blocks here do, so it is kept from reading them.
  uint32_t* shadows = MechActor::shadowShapes;
  static uint32_t none[1];
  if (MechActor::shadowShapes == nullptr) MechActor::shadowShapes = none;
  Appearance* a = ::new (p) A;
  MechActor::shadowShapes = shadows;
  return a;
}
}  // namespace
PROBE Appearance* probe_appr_user_add(AppearanceType* t, uint32_t shapeBlock) {
  Shape* s = shapeByBlock(shapeBlock);
  Appearance* a = nullptr;
  if (dynamic_cast<VFXAppearanceType*>(t)) {
    auto* v = static_cast<VFXAppearance*>(a = newAppearance<VFXAppearance>());
    if (v != nullptr) v->currentShape = s;
  } else if (dynamic_cast<GVAppearanceType*>(t)) {
    auto* v = static_cast<GVAppearance*>(a = newAppearance<GVAppearance>());
    if (v != nullptr) v->partShapes[0] = v->partShapes[1] = s;
  } else if (dynamic_cast<PUAppearanceType*>(t)) {
    auto* v = static_cast<PUAppearance*>(a = newAppearance<PUAppearance>());
    if (v != nullptr) v->currentShape = s;
  } else if (dynamic_cast<ArmAppearanceType*>(t)) {
    auto* v = static_cast<ArmAppearance*>(a = newAppearance<ArmAppearance>());
    if (v != nullptr) v->currentShape = s;
  } else if (dynamic_cast<VFXBuildingAppearanceType*>(t)) {
    auto* v = static_cast<VFXBuildingAppearance*>(a = newAppearance<VFXBuildingAppearance>());
    if (v != nullptr) v->currentShape = v->tileShape = s;
  } else if (dynamic_cast<SpriteTree*>(t)) {
    auto* v = static_cast<MechActor*>(a = newAppearance<MechActor>());
    if (v != nullptr) v->shapes[0] = v->shapes[1] = v->shapes[2] = v->shapes[3] = s;
  } else if (dynamic_cast<ElementalTree*>(t)) {
    auto* v = static_cast<ElementalActor*>(a = newAppearance<ElementalActor>());
    if (v != nullptr) v->setCurrentShape(s);
  } else {
    a = newAppearance<VFXAppearance>();
  }
  if (a != nullptr) t->addUsers(a);
  return a;
}
// The appearance's frame fields, as the Shapes' blocks, in the original's order of offsets. Returns how many.
PROBE int32_t probe_appr_user_fields(AppearanceType* t, Appearance* a, uint32_t* out) {
  int32_t n = 0;
  if (dynamic_cast<VFXAppearanceType*>(t)) out[n++] = shapeBlock(static_cast<VFXAppearance*>(a)->currentShape);
  if (dynamic_cast<GVAppearanceType*>(t)) {
    out[n++] = shapeBlock(static_cast<GVAppearance*>(a)->partShapes[0]);
    out[n++] = shapeBlock(static_cast<GVAppearance*>(a)->partShapes[1]);
  }
  if (dynamic_cast<PUAppearanceType*>(t)) out[n++] = shapeBlock(static_cast<PUAppearance*>(a)->currentShape);
  if (dynamic_cast<ArmAppearanceType*>(t)) out[n++] = shapeBlock(static_cast<ArmAppearance*>(a)->currentShape);
  if (dynamic_cast<VFXBuildingAppearanceType*>(t)) {
    out[n++] = shapeBlock(static_cast<VFXBuildingAppearance*>(a)->currentShape);
    out[n++] = shapeBlock(static_cast<VFXBuildingAppearance*>(a)->tileShape);
  }
  if (dynamic_cast<SpriteTree*>(t)) {
    for (Shape* s : static_cast<MechActor*>(a)->shapes) out[n++] = shapeBlock(s);
  }
  if (dynamic_cast<ElementalTree*>(t)) out[n++] = static_cast<ElementalActor*>(a)->currentShapeBlock;
  return n;
}
PROBE void probe_appr_user_remove(AppearanceType* t, Appearance* a) { t->removeUsers(a); }
PROBE uint32_t probe_appr_user_block(Appearance* a) { return AppearanceType::blockOf(a); }
// LineAppearanceType's own init (never called by the game) on packet `packet` of the list's sprite file; `size`
// gets the packet's size.
PROBE int32_t probe_line_init(AppearanceType* t, int32_t packet, uint32_t* size) {
  PacketFile* f = appearanceTypeList->spriteFile;
  f->seekPacket(packet);
  *size = uint32_t(f->getPacketSize());
  return static_cast<LineAppearanceType*>(t)->initLine(f, *size, 0);
}

// The appearances drawn (MC1-48): an object stood in for (its scripted answers in the original's memory image, as
// the test writes the original's), the appearances made, called and imaged, the draw list read and drawn.
#include "Appear/appear.h"
#include "Engine/cepoly.h"
#include "Object/objstandin.h"
namespace {
class ArObject : public ObjectStandIn {
 public:
  vector_2d screen{};
  frame_of_ref frame{};
  int32_t disabled = 0, captured = 0, attackers = 0;
  float damage = 0, refit = 0, effectiveness = 0;
  ObjectTypeStandIn ownType;
  uint8_t refitBlock[0x40] = {};  // what +0x10c names (a refit vehicle's full load at +0x24)
  vector_2d getScreenPos(int32_t) override { return screen; }
  frame_of_ref getFrame() override { return frame; }
  int32_t isDisabled() override { return disabled; }
  float getDamage() override { return damage; }
  int32_t isCaptured() override { return captured; }
  float getRefitPoints() override { return refit; }
  int32_t getNumAttackers() override { return attackers; }
  float getTotalEffectiveness() override { return effectiveness; }
  // A mech's (MC1-52): its frame set, its pilot, the falls and jump effects it was told of, its height tables.
  MechWarriorStandIn pilot;
  int32_t falls = 0, lastFall = -1, jumpEffects = 0;
  std::vector<float> heightValues;
  std::vector<float*> heightTables;
  void setFrame(const frame_of_ref& f) override { frame = f; }
  MechWarriorStandIn* standInPilot() override { return &pilot; }
  int32_t handleFall(int32_t forward) override { return ++falls, lastFall = forward, 0; }
  void createJumpFX() override { ++jumpEffects; }
};
int32_t arSamples = 0, arLastSample = -1;
Team arHome;
template <class T>
T at(const uint8_t* img, int off) {
  T v;
  std::memcpy(&v, img + off, sizeof v);
  return v;
}
}  // namespace
// The pool and the list (as probe_cam_setup's), the screen pane, the temp buffer, the home team, the camera.
PROBE void probe_ar_setup(int32_t poolSize, int32_t maxElements, int32_t maxGroups) {
  ElementPool::init(poolSize);
  probeList = ElementBuffer{};
  probeList.init(maxElements, 0, maxGroups);
  ElementList = &probeList;
  globalPane = &probePanes[0];
  tempBuffer = probeTempBuffer;
  homeTeam = &arHome;
  eye = &apprEye;
}
// frameLength, the home team's id, drawTerrainGrid.
PROBE void probe_ar_world(float frameLength, int32_t home, int32_t grid) {
  shell.frameLength = frameLength;
  arHome.alignment = home;
  events.drawTerrainGrid = grid;
}
// The camera's fields the appearances read, from its 0x100 bytes as the original lays them out.
PROBE void probe_ar_eye(const uint8_t* w) {
  Camera& c = apprEye;
  c.projSin = at<float>(w, 0x0c), c.projCos = at<float>(w, 0x10);
  c.width = at<float>(w, 0x14), c.height = at<float>(w, 0x18);
  c.halfWidth = at<float>(w, 0x1c), c.halfHeight = at<float>(w, 0x20);
  c.position = {at<float>(w, 0xbc), at<float>(w, 0xc0), at<float>(w, 0xc4)};
  c.id = at<int32_t>(w, 0xd0), c.cameraScale = at<int32_t>(w, 0xe0);
  eye = &apprEye;
}
// Fatal reported (the game ends there; the port's goes on, so the test stops calling that appearance): each report's
// text kept, its dialog answered "ignore".
// The report's own allocations kept out of systemHeap (the original's Fatal is stood in for, so it makes none):
// plain ones from its first hook (stopMovies) to its last (hideCursor).
namespace {
int arFatals = 0;
char arFatalText[512];
std::vector<std::string> arFatalTexts;  // every report's text since the last probe_ar_fatals
UserHeap* arSystemHeap = nullptr;
}  // namespace
PROBE void probe_ar_fatal_hooks() {
  static const uint32_t none[8] = {};
  probe_assert_setup("", "", 0, none, ERROR_RETURN_IGNORE, 0, "");
  assertHooks.stopMovies = [] {
    arSystemHeap = systemHeap;
    systemHeap = nullptr;
  };
  assertHooks.hideCursor = [] { systemHeap = arSystemHeap; };
  assertHooks.showDialog = [](const char* report, uint32_t) {
    arFatals++;
    std::snprintf(arFatalText, sizeof arFatalText, "%s", report);
    arFatalTexts.emplace_back(report);
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
}
// The reports since the last call (their count; the last one's text), then none.
PROBE int32_t probe_ar_fatals(char* text) {
  const int32_t n = arFatals;
  std::strcpy(text, n ? arFatalText : "");
  arFatals = 0;
  arFatalTexts.clear();
  return n;
}
// Report k since the last probe_ar_fatals (its text, cut to size); its length, or -1 when there is none.
PROBE int32_t probe_ar_fatal_report(int32_t k, char* text, int32_t size) {
  if (k < 0 || size_t(k) >= arFatalTexts.size()) return -1;
  std::snprintf(text, size_t(size), "%s", arFatalTexts[size_t(k)].c_str());
  return int32_t(arFatalTexts[size_t(k)].size());
}
PROBE GameObject* probe_ar_object_new() { return new ArObject; }
PROBE void probe_ar_object_delete(GameObject* o) { delete o; }
// The object's image (0x900 bytes): +4 class, +0x18 position, +0x28 selected, +0x30 status, +0x34 alignment, +0x8c
// and +0x90 the draw offset, the vehicles' +0x94, +0xd8, +0x8ac and +0x8c8, a turret's +0xe4, a mover's +0x144 and
// +0x148; the answers: +0x100 the screen position, +0x110 the frame (9 floats), +0x140 disabled, +0x158 damage,
// +0x15c captured, +0x14c refit points, +0x150 attackers, +0x154 effectiveness; its type at +0x160 (+4 its number, +0x30 its damage level, +0x44 a train car's
// bar); what +0x10c names at +0x1c0.
PROBE void probe_ar_object_set(GameObject* g, const uint8_t* img) {
  auto* o = static_cast<ArObject*>(g);
  o->objectClass = at<int32_t>(img, 4);
  o->typeStandIn = &o->ownType;
  o->position = {at<float>(img, 0x18), at<float>(img, 0x1c), at<float>(img, 0x20)};
  o->selected = at<int32_t>(img, 0x28), o->status = at<int32_t>(img, 0x30), o->alignment = at<int32_t>(img, 0x34);
  o->drawOffsetX = at<int32_t>(img, 0x8c), o->drawOffsetY = at<int32_t>(img, 0x90);
  o->screen = {at<float>(img, 0x100), at<float>(img, 0x104)};
  std::memcpy(&o->frame, img + 0x110, sizeof o->frame);
  o->disabled = at<int32_t>(img, 0x140), o->damage = at<float>(img, 0x158), o->captured = at<int32_t>(img, 0x15c);
  o->refit = at<float>(img, 0x14c), o->attackers = at<int32_t>(img, 0x150);
  o->effectiveness = at<float>(img, 0x154);
  o->ownType.objectTypeNum = at<int32_t>(img, 0x164), o->ownType.damageLevel = at<int32_t>(img, 0x190);
  o->ownType.field44 = at<int32_t>(img, 0x1a4);
  o->field94 = at<int32_t>(img, 0x94), o->turretFacing = at<float>(img, 0xd8);
  std::memcpy(o->refitBlock, img + 0x1c0, sizeof o->refitBlock);
  o->field10c = o->refitBlock;
  o->turretRotation = at<float>(img, 0x8ac), o->refitVehicle = at<int32_t>(img, 0x8c8);
  o->fieldE4 = at<int32_t>(img, 0xe4), o->field144 = at<float>(img, 0x144), o->field148 = at<float>(img, 0x148);
  o->torsoRotation = at<float>(img, 0x8e0), o->rightArmRotation = at<float>(img, 0x8e4);
  o->leftArmRotation = at<float>(img, 0x8e8), o->field934 = at<float>(img, 0x934);
  o->pilot.field964 = at<int32_t>(img, 0x940), o->pilot.fieldA74 = img[0x944];
  o->ownType.hotSpotHeights = o->heightTables.empty() ? nullptr : o->heightTables.data();
}
// A mech's height tables: `tables` of `per` floats each (none when `tables` is 0), as its type's +0x7c names them.
PROBE void probe_ar_object_heights(GameObject* g, int32_t tables, int32_t per, const float* values) {
  auto* o = static_cast<ArObject*>(g);
  o->heightValues.assign(values, values + size_t(tables) * size_t(per));
  o->heightTables.clear();
  for (int32_t i = 0; i < tables; ++i) o->heightTables.push_back(o->heightValues.data() + size_t(i) * size_t(per));
  o->ownType.hotSpotHeights = tables ? o->heightTables.data() : nullptr;
}
// What a mech's appearance did to its object: the frame (9 floats), the rotations (3), the status, the pilot's
// +0xa74, the falls told (count, last), the jump effects, the sounds played (count, last; then none).
PROBE void probe_ar_object_get(GameObject* g, uint32_t* out) {
  auto* o = static_cast<ArObject*>(g);
  std::memcpy(out, &o->frame, 36);
  std::memcpy(out + 9, &o->torsoRotation, 4);
  std::memcpy(out + 10, &o->rightArmRotation, 4);
  std::memcpy(out + 11, &o->leftArmRotation, 4);
  out[12] = uint32_t(o->status), out[13] = o->pilot.fieldA74;
  out[14] = uint32_t(o->falls), out[15] = uint32_t(o->lastFall), out[16] = uint32_t(o->jumpEffects);
  out[17] = uint32_t(arSamples), out[18] = uint32_t(arLastSample);
}
// The palette's fade tables (`count` of 256 bytes, the first numBitmapHazeLevels `haze`) as gamePalette's.
PROBE void probe_ar_palette(int32_t haze, int32_t count, const uint8_t* tables) {
  static Palette* p = nullptr;
  static std::vector<uint8_t> bytes;
  if (p == nullptr) {
    // From the C library (Palette's own operator new takes systemHeap's, which the tests compare).
    p = static_cast<Palette*>(::operator new(sizeof(Palette)));
    std::memset(static_cast<void*>(p), 0, sizeof *p);
  }
  bytes.assign(tables, tables + count * 0x100);
  p->numBitmapHazeLevels = haze, p->numFadeTables = uint32_t(count), p->fadeTables = bytes.data();
  gamePalette = p;
}
// A word put in the appearance's heap block, at `off` (what the original's block holds there, where the port's
// object holds nothing: a pop-up's +0x60).
PROBE void probe_ar_block_put(Appearance* a, int32_t off, int32_t value) {
  std::memcpy(AppearanceTypeList::appearanceHeap->at(AppearanceType::blockOf(a) + uint32_t(off)), &value, 4);
}
// An appearance of `kind` (2 VFX, 5 GV) made as the objects make it (new, then init with its type), or none when the
// heap gave none.
PROBE Appearance* probe_ar_new(int32_t kind, AppearanceType* t, GameObject* obj) {
  Appearance* a = nullptr;
  switch (kind) {
    case 2: a = new VFXAppearance; break;
    case 5: a = new GVAppearance; break;
    case 9: a = new PUAppearance; break;
    case 6: a = new ArmAppearance; break;
    case 7: a = new VFXBuildingAppearance; break;
    case 8: a = new ElementalActor; break;
    case 1: {
      // BattleMech::init's: made (init(0, 0)), its mech set, then init with the type.
      auto* m = new MechActor;
      if (m != nullptr) m->mech = obj;
      a = m;
      mechActorHooks.playSample = [](uint32_t sample, GameObject*) { ++arSamples, arLastSample = int32_t(sample); };
      break;
    }
  }
  if (a != nullptr) a->init(t, obj);
  return a;
}
PROBE void probe_ar_delete(Appearance* a) { delete a; }
namespace {
// A mech appearance's 32-bit field at the original's offset `off` (none for the pointers, the order bytes and the
// words kept in its block).
void* mechField(MechActor* m, uint32_t off) {
  if (off >= 0x50 && off < 0x60) return &m->frames[(off - 0x50) / 4];
  if (off >= 0x64 && off < 0x74) return &m->field64[(off - 0x64) / 4];
  if (off >= 0x74 && off < 0x84) return &m->rates[(off - 0x74) / 4];
  if (off == 0x84) return &m->stepTime;
  if (off >= 0x88 && off < 0x94) return &m->field88[(off - 0x88) / 4];
  if (off >= 0x94 && off < 0xa4) return &m->field94[(off - 0x94) / 4];
  if (off >= 0xa4 && off < 0xb4) return &m->flips[(off - 0xa4) / 4];
  if (off >= 0xb4 && off < 0xc4) return &m->fieldB4[(off - 0xb4) / 4];
  if (off >= 0xf4 && off < 0x100) return reinterpret_cast<float*>(&m->jumpGoal) + (off - 0xf4) / 4;
  if (off >= 0x100 && off < 0x10c) return reinterpret_cast<float*>(&m->jumpDirection) + (off - 0x100) / 4;
  switch (off) {
    case 0xc4: return &m->firing;
    case 0xc8: return &m->fieldC8;
    case 0xcc: return &m->gesture;
    case 0xd0: return &m->goal;
    case 0xd4: return &m->state;
    case 0xd8: return &m->transitionStep;
    case 0xdc: return &m->nextGesture;
    case 0xe0: return &m->jumpVelocity;
    case 0xe4: return &m->fieldE4;
    case 0xec: return &m->jumping;
    case 0xf0: return &m->jumpTime;
    case 0x10c: return &m->jumpReady;
    case 0x110: return &m->jumpDistance;
    case 0x114: return &m->jumpPlays;
    case 0x118: return &m->jumpSpeed;
    case 0x11c: return &m->field11C;
    case 0x120: return &m->airborne;
    case 0x12c: return &m->leftArmGone;
    case 0x130: return &m->rightArmGone;
    case 0x134: return &m->field134;
    case 0x138: return &m->inTransition;
    case 0x13c: return &m->stepNow;
    case 0x140: return &m->reverse;
    case 0x144: return &m->gestureSet;
    case 0x148: return &m->goalSet;
    case 0x14c: return &m->field14C;
    case 0x150: return &m->field150;
    case 0x154: return &m->field154;
    case 0x158: return &m->paletteIndex;
    case 0x15c: return &m->field15C;
    case 0x160: return &m->lastFrameHeld;
    case 0x164: return &m->turnAfterRise;
    case 0x168: return &m->turnAfterFall;
    case 0x174: return &m->field174;
    case 0x178: return &m->field178;
    case 0x17c: return &m->shapeLeft;
    case 0x180: return &m->shapeTop;
    case 0x184: return &m->shapeWidth;
    case 0x188: return &m->shapeHeight;
    case 0x18c: return &m->destroyed;
    case 0x190: return &m->moveSpeed;
    case 0x194: return &m->field194;
    case 0x198: return &m->gunUp;
    case 0x19c: return &m->raisingGun;
    case 0x1a0: return &m->loweringGun;
    case 0x1a4: return &m->gunPoseReset;
    case 0x1a8: return &m->field1A8;
  }
  return nullptr;
}
MovePath arPath;
}  // namespace
// Mactor.cpp's globals: singleStepMode, Scenario's nextStep and prevStep.
PROBE void probe_ar_mech_globals(int32_t single, int32_t next, int32_t prev) {
  singleStepMode = single, nextStep = next, prevStep = prev;
}
// MechActor::setJumpParameters((x, y, z), 0).
PROBE int32_t probe_ar_mech_jump(Appearance* a, float x, float y, float z) {
  return static_cast<MechActor*>(a)->setJumpParameters(vector_3d{x, y, z}, 0);
}
// calcRotation(angle, rotations).
PROBE int32_t probe_ar_calc_rotation(float angle, int32_t rotations) { return calcRotation(angle, rotations); }
// MechActor::destroyShadows; then the table's address in systemHeap (0 none) and numShadows.
PROBE void probe_ar_destroy_shadows(int32_t call, uint32_t* out) {
  if (call) MechActor::destroyShadows();
  out[0] = MechActor::shadowShapes != nullptr && systemHeapRunning() ? systemHeap->addressOf(MechActor::shadowShapes) : 0;
  out[1] = uint32_t(MechActor::numShadows);
}
// DrawBox(l, t, r, b).
PROBE void probe_ar_draw_box(float l, float t, float r, float b) { DrawBox(l, t, r, b); }
// 0 update, 1 render(x), 2 recalcBounds(x ? eye : none), 3 setTypeId(x, y), 4 setDamageLvl(x), 5 drawBars,
// 6 drawSelectBox(x), 7 drawSelectBrackets(x), 8 stateExists(x), 9 getAppearanceClass, 10 getFrameNumber,
// 11 the loop set to x..y; a pop-up's 12 setCombatMode(x), 13 setDestroyed; an arm's 14 its owner set to its
// object (x 1) or none (as Bullet::init and ProjectileLaser::init set it); 15 +0x08 set to x (a building's
// update reads it); an elemental's 16 setGesture(x), 17 setGestureGoal(x), 18 setVelocityPercentage(x's bits),
// 19 setJumpParameters(x's bits), 20 getVelocityMagnitude, 21 getNumFramesInGesture(x), 22 getVelocityOfGesture(x)
// (the three a float's bits), 23 getGesture, 24 its object's status, 25 +0x8c set to x.
PROBE int32_t probe_ar_call(Appearance* a, int32_t op, int32_t x, int32_t y) {
  auto* v = dynamic_cast<VFXAppearance*>(a);
  if (auto* g = dynamic_cast<GVAppearance*>(a)) {
    if (op == 3) return g->setTypeId(x), 0;
    if (op == 8) return g->stateExists(x);
  }
  if (auto* u = dynamic_cast<PUAppearance*>(a)) {
    if (op == 3) return u->setTypeId(x), 0;
    if (op == 8) return u->stateExists(x);
    if (op == 12) return u->setCombatMode(x);
    if (op == 13) return u->setDestroyed(), 0;
  }
  if (auto* m = dynamic_cast<ArmAppearance*>(a)) {
    if (op == 14) return m->owner = x ? m->object : nullptr, 0;
  }
  if (op == 15) return a->field08 = x, 0;
  if (auto* m = dynamic_cast<MechActor*>(a)) {
    float f;
    std::memcpy(&f, &x, 4);
    auto bits = [](float v) {
      int32_t b;
      std::memcpy(&b, &v, 4);
      return b;
    };
    switch (op) {
      case 30: return m->setGesture(uint32_t(x));
      case 31: return m->setGestureGoal(x);
      case 32: return m->setCombatMode(x), 0;
      case 33: return bits(m->getVelocityMagnitude());
      case 34: return bits(m->getNumFramesInGesture(uint32_t(x)));
      case 35: return bits(m->getVelocityOfGesture(uint32_t(x)));
      case 36: return int32_t(m->getHotSpotIndex(uint32_t(x)));
      case 37:
        // setMovePath: none (x -1), else a path of x steps at step y.
        if (x < 0) return m->setMovePath(nullptr);
        arPath.numSteps = x, arPath.curStep = y;
        return m->setMovePath(&arPath);
      case 38: return m->checkStop();
      case 39: return m->forceStop(), 0;
      case 40: return m->hitMech(x);
      case 41:
        // A field put (the words the original's init leaves: its block's, or the test's).
        if (void* p = mechField(m, uint32_t(x))) std::memcpy(p, &y, 4);
        return 0;
      case 42: return m->preloadGestures(x, f), 0;
      case 43: return m->drawTargetDamage(), 0;
    }
  }
  if (auto* e = dynamic_cast<ElementalActor*>(a)) {
    float f;
    std::memcpy(&f, &x, 4);
    auto bits = [](float v) {
      int32_t b;
      std::memcpy(&b, &v, 4);
      return b;
    };
    switch (op) {
      case 16: return e->setGesture(uint32_t(x));
      case 17: return e->setGestureGoal(x);
      case 18: return e->setVelocityPercentage(f), 0;
      case 19: return e->setJumpParameters(f);
      case 20: return bits(e->getVelocityMagnitude());
      case 21: return bits(e->getNumFramesInGesture(uint32_t(x)));
      case 22: return bits(e->getVelocityOfGesture(uint32_t(x)));
      case 23: return e->getGesture();
      case 24: return e->object->status;
      case 25: return e->jumpPlays = x, 0;
    }
  }
  switch (op) {
    case 0: return a->update();
    case 1: return a->render(x);
    case 2: return a->recalcBounds(x ? eye : nullptr);
    case 3: v->setTypeId(x, uint8_t(y)); return 0;
    case 4: v->setDamageLvl(uint32_t(x)); return 0;
    case 5: a->drawBars(); return 0;
    case 6: a->drawSelectBox(uint8_t(x)); return 0;
    case 7: a->drawSelectBrackets(uint8_t(x)); return 0;
    case 8: return v->stateExists(x);
    case 9: return int32_t(a->getAppearanceClass());
    case 10: return a->getFrameNumber();
    case 11: v->loopStart = x, v->loopEnd = y; return 0;  // a loop set, as Fire::init sets one
  }
  return 0;
}
// Appearance::getScreenPos(x ? eye : none).
PROBE void probe_ar_screen_pos(Appearance* a, int32_t x, float* out) {
  const vector_2d p = a->getScreenPos(x ? eye : nullptr);
  out[0] = p.x, out[1] = p.y;
}
// The appearance's bytes as the original lays them out (`size` of them), the vtable and the object 0, its type as
// its block, its frames as their Shapes' blocks. Returns its class (2 VFX).
extern "C" uint32_t probe_bm_heights_twin(const float* table);

PROBE int32_t probe_ar_image(Appearance* a, uint8_t* out) {
  std::memset(out, 0, 0x200);
  put32(out, 4, a->appearanceClass);
  put32(out, 8, uint32_t(a->field08));
  put32(out, 0xc, uint32_t(a->boundsSet));
  std::memcpy(out + 0x14, &a->screenPos, 8);
  std::memcpy(out + 0x1c, &a->flashTime, 4);
  put32(out, 0x20, uint32_t(a->flashing));
  put32(out, 0x24, uint32_t(a->flashed));
  std::memcpy(out + 0x28, &a->upperLeftX, 16);
  if (auto* v = dynamic_cast<VFXAppearance*>(a)) {
    put32(out, 0x38, v->type ? AppearanceType::blockOf(v->type) : 0);
    put32(out, 0x3c, shapeBlock(v->currentShape));
    put32(out, 0x40, uint32_t(v->currentFrame));
    put32(out, 0x44, uint32_t(v->field44));
    put32(out, 0x48, uint32_t(v->field48));
    std::memcpy(out + 0x4c, &v->time, 8);
    put32(out, 0x54, uint32_t(v->frameCount));
    put32(out, 0x58, uint32_t(v->loopStart));
    put32(out, 0x5c, uint32_t(v->loopEnd));
    put32(out, 0x60, uint32_t(v->state));
    out[0x64] = v->subState;
    put32(out, 0x68, v->table ? 1u : 0u);
    put32(out, 0x6c, uint32_t(v->damageSet));
    put32(out, 0x70, uint32_t(v->changed));
    std::memcpy(out + 0x74, &v->shapeLeft, 16);
    if (auto* b = dynamic_cast<VFXBuildingAppearance*>(a)) {
      put32(out, 0x84, b->damageFrame);
      put32(out, 0x88, b->tile());  // the block's word, as render reads it
      put32(out, 0x8c, b->buildingType ? AppearanceType::blockOf(b->buildingType) : 0);
      put32(out, 0x90, shapeBlock(b->tileShape));
      put32(out, 0x94, uint32_t(b->field94));
      return 7;
    }
    return 2;
  }
  if (auto* g = dynamic_cast<GVAppearance*>(a)) {
    put32(out, 0x38, g->type ? AppearanceType::blockOf(g->type) : 0);
    put32(out, 0x3c, shapeBlock(g->partShapes[0]));
    put32(out, 0x40, shapeBlock(g->partShapes[1]));
    std::memcpy(out + 0x44, g->partFrames, 8);
    std::memcpy(out + 0x4c, g->field4c, 8);
    std::memcpy(out + 0x54, g->partOrder, 8);
    put32(out, 0x5c, g->numParts);
    std::memcpy(out + 0x60, &g->turretOffset, 4);
    put32(out, 0x64, uint32_t(g->field64));
    std::memcpy(out + 0x68, &g->time, 0x18);   // time, frameRate, frameCount, state, the facings
    put32(out, 0x80, uint32_t(g->paletteIndex));
    put32(out, 0x84, g->hazeTable != nullptr ? 1u : 0u);
    std::memcpy(out + 0x88, &g->shapeLeft, 16);
    return 5;
  }
  if (auto* u = dynamic_cast<PUAppearance*>(a)) {
    put32(out, 0x38, u->type ? AppearanceType::blockOf(u->type) : 0);
    put32(out, 0x3c, shapeBlock(u->currentShape));
    put32(out, 0x40, uint32_t(u->currentFrame));
    put32(out, 0x44, uint32_t(u->field44));
    put32(out, 0x48, uint32_t(u->field48));
    std::memcpy(out + 0x4c, &u->time, 8);  // time, frameRate
    put32(out, 0x54, uint32_t(u->frameCount));
    put32(out, 0x58, uint32_t(u->state));
    std::memcpy(out + 0x5c, &u->facing, 4);
    put32(out, 0x60, uint32_t(u->staleIndex()));  // the block's word, as render reads it
    std::memcpy(out + 0x68, &u->shapeLeft, 16);
    return 9;
  }
  if (auto* m = dynamic_cast<ArmAppearance*>(a)) {
    put32(out, 0x38, m->owner != nullptr ? 1u : 0u);  // the owner: its object or none
    put32(out, 0x3c, m->type ? AppearanceType::blockOf(m->type) : 0);
    put32(out, 0x40, shapeBlock(m->currentShape));
    put32(out, 0x44, uint32_t(m->currentFrame));
    put32(out, 0x48, uint32_t(m->field48));
    put32(out, 0x4c, uint32_t(m->flip));
    put32(out, 0x50, uint32_t(m->field50));
    std::memcpy(out + 0x54, &m->time, 8);  // time, frameRate
    put32(out, 0x5c, uint32_t(m->frameCount));
    std::memcpy(out + 0x60, &m->rotation, 4);
    put32(out, 0x64, uint32_t(m->paletteIndex));
    std::memcpy(out + 0x68, &m->shapeLeft, 16);
    return 6;
  }
  if (auto* m = dynamic_cast<MechActor*>(a)) {
    put32(out, 0x38, m->mech != nullptr ? 1u : 0u);  // the mech: its object or none
    put32(out, 0x3c, m->type ? AppearanceType::blockOf(m->type) : 0);
    for (int32_t i = 0; i < 4; ++i) put32(out, 0x40 + 4 * i, shapeBlock(m->shapes[i]));
    std::memcpy(out + 0x60, m->order, 4);
    for (uint32_t off = 0x50; off < 0x1ac; off += 4) {
      if (const void* p = mechField(m, off)) std::memcpy(out + off, p, 4);
    }
    // The height table: 1 + its index in the object's type's tables, 0xffffffff another, 0 none.
    uint32_t table = 0;
    if (m->jumpHeights != nullptr) {
      table = 0xffffffffu;
      if (auto* o = dynamic_cast<ArObject*>(static_cast<GameObject*>(m->object))) {
        for (size_t i = 0; i < o->heightTables.size(); ++i)
          if (o->heightTables[i] == m->jumpHeights) table = uint32_t(i) + 1;
      } else if (const uint32_t twin = probe_bm_heights_twin(m->jumpHeights)) {
        table = twin;  // (the mechs' probe's table: the original's address for it)
      }
    }
    put32(out, 0xe8, table);
    for (uint32_t off : {0x124u, 0x128u, 0x16cu, 0x170u}) put32(out, int(off), uint32_t(m->held(off)));
    return 1;
  }
  if (auto* e = dynamic_cast<ElementalActor*>(a)) {
    put32(out, 0x38, e->type ? AppearanceType::blockOf(e->type) : 0);
    put32(out, 0x3c, e->currentShapeBlock);
    put32(out, 0x40, uint32_t(e->currentFrame));
    put32(out, 0x44, uint32_t(e->field44));
    std::memcpy(out + 0x48, &e->frameRate, 8);  // frameRate, time
    put32(out, 0x50, uint32_t(e->frameCount));
    put32(out, 0x54, uint32_t(e->field54));
    put32(out, 0x58, uint32_t(e->gesture));
    put32(out, 0x5c, uint32_t(e->goal()));  // the block's word until something sets it
    put32(out, 0x60, uint32_t(e->oldGesture));
    std::memcpy(out + 0x64, &e->velocity, 4);
    std::memcpy(out + 0x6c, &e->velocityScale, 4);
    put32(out, 0x70, uint32_t(e->jumping));
    put32(out, 0x74, uint32_t(e->field74));
    put32(out, 0x78, uint32_t(e->field78));
    put32(out, 0x7c, uint32_t(e->field7c));
    put32(out, 0x80, uint32_t(e->field80));
    put32(out, 0x84, uint32_t(e->jumpReady));
    put32(out, 0x8c, uint32_t(e->jumpPlays));
    put32(out, 0x90, uint32_t(e->field90));
    put32(out, 0x94, uint32_t(e->field94));
    put32(out, 0x98, uint32_t(e->field98));
    put32(out, 0x9c, uint32_t(e->field9c));
    put32(out, 0xa0, uint32_t(e->goalSet));
    put32(out, 0xa4, uint32_t(e->paletteIndex));
    std::memcpy(out + 0xa8, &e->shapeLeft, 16);
    return 8;
  }
  return 0;
}
// gRestartRender (then 0, when `clear`).
PROBE int32_t probe_ar_restart(int32_t clear) {
  const int32_t was = gRestartRender;
  if (clear) gRestartRender = 0;
  return was;
}
// A frame begun: the pool and the list reset.
PROBE void probe_ar_frame() {
  ElementPool::reset();
  probeList.reset();
}
// The list: its groups (depth's bits, sortable, count), then each element: its kind (0 line, 3 delta, 4 VFX,
// 6 polygon), its words (probe_dl_element's, its shape table as the shape heap's address; a polygon's data's 0xbc
// bytes). Returns the words written.
PROBE int32_t probe_ar_list(uint32_t* out, int32_t room) {
  ElementBuffer& b = probeList;
  int32_t n = 0;
  out[n++] = uint32_t(b.numGroups);
  for (int32_t g = 0; g < b.numGroups; g++) {
    const ElementGroup& grp = b.groups[g];
    out[n++] = probeBits(grp.depth), out[n++] = uint32_t(grp.sortable), out[n++] = uint32_t(grp.count);
  }
  out[n++] = uint32_t(b.count);
  for (int32_t i = 0; i < b.count && n + 64 < room; i++) {
    const Element* e = b.elements[i];
    int32_t kind = 4;
    const uint8_t* shapes = nullptr;
    if (dynamic_cast<const LineElement*>(e)) kind = 0;
    if (auto* d = dynamic_cast<const DeltaElement*>(e)) kind = 3, shapes = d->shapes;
    if (auto* v = dynamic_cast<const VFXElement*>(e)) shapes = v->shapes;
    if (dynamic_cast<const PolygonElement*>(e)) kind = 6;
    out[n++] = uint32_t(kind);
    if (kind == 6) {
      const auto* p = static_cast<const PolygonElement*>(e);
      out[n++] = probeBits(p->depth), out[n++] = uint32_t(p->active);
      // The data in the original's 0xbc bytes: up to the texture as it is, its pointers as set or not.
      std::memcpy(out + n, &p->data, 0xac);
      out[n + 0xac / 4] = p->data.texture ? 1u : 0u;
      out[n + 0xb0 / 4] = uint32_t(p->data.textureWidth), out[n + 0xb4 / 4] = uint32_t(p->data.textureHeight);
      out[n + 0xb8 / 4] = p->data.table ? 1u : 0u;
      n += 0xbc / 4;
    } else {
      const int32_t k = probe_dl_element(kind == 3 ? 3 : kind == 0 ? 0 : 4, e, out + n);
      // A mech's shadow: its frame's block in systemHeap; any other frame the shape heap's.
      int32_t shadow = -1;
      for (int32_t i = 0; shapes != nullptr && i < MechActor::numShadows; ++i)
        if (shapes == MechActor::shadowShape(i)) shadow = i;
      if (kind != 0) out[n + 2] = shadow >= 0 ? MechActor::shadowShapes[shadow] : shapes ? shapeAddr(shapes) : 0;
      // A VFX shape's recolor table: 1 + its offset in gamePalette's fade tables, 0xffffffff elsewhere, 0 none.
      if (auto* v = dynamic_cast<const VFXElement*>(e); v != nullptr && v->table != nullptr) {
        const uint8_t* f = gamePalette ? gamePalette->fadeTables : nullptr;
        const bool in = f != nullptr && v->table >= f && v->table < f + size_t(gamePalette->numFadeTables) * 0x100;
        out[n + 7] = in ? uint32_t(v->table - f) + 1 : 0xffffffffu;
      }
      n += k;
    }
  }
  return n;
}
// The list's elements drawn in the order they were added (or only the `which`th, when not -1).
PROBE void probe_ar_draw(int32_t which) {
  for (int32_t i = 0; i < probeList.count; i++)
    if (which == -1 || which == i) probeList.elements[i]->draw();
}

// --- The interface's widgets (MC1-64): buttons, the scroll bar, title windows, menus, tool and window bars,
// test_widgets.py ---
#include "gui/abutton.h"
#include "gui/ascroll.h"
#include "gui/atimer.h"
#include "gui/awindow.h"
// MC1-65's: the text and list boxes, the help tip, the holder and its camera window, the message box, the
// debugger's window (test_widget_boxes.py).
#include "Appear/appear.h"
#include "Engine/celement.h"
#include "Engine/font.h"
#include "Object/gameobj.h"
#include "abl/abldbug.h"
#include "gui/ahelp.h"
#include "gui/alistbox.h"
#include "gui/atextbox.h"
#include "sprite/mactor.h"
// MC1-74's: the logistics screens' object and port, and the scroll pane (test_logistics_panes.py).
#include "gui/scrlpane.h"
#include "logistics/lport.h"
#include "logistics/loggen.h"
#include "logistics/logdlg.h"
#include "logistics/ticker.h"
// MC1-97's: the camera's windows (test_camera_windows.py).
#include "Camera/camlist.h"
#include "Camera/viewwin.h"
#include "Terrain/terrain.h"
#include "gui/mouse.h"

#include <iterator>
#include <string>
#include <typeinfo>

namespace {
// Every object the test has made or found, by its index (the walk's order: the screen first, then each object's
// children in order and the objects it points at, depth first); the same on the emulator's side.
std::vector<aObject*> wgObjects;
std::vector<lPort*> tkPorts;  // the ports test_ticker.py's tickers draw into (op 130), deleted by op 133
std::vector<aObject*> wgMade;  // the objects probe_wg_make made, in order (null: let go, probe_wg_forget)
std::vector<uint8_t> wgScreen;
aFont wgFonts[26];  // blkfnt.fnt and white.fnt (probe_wg_setup), then the rest in FONT_FILES' order (probe_wg_fonts)
int32_t wgFontCount = 2;
uint32_t wgTick = 0;
std::vector<int32_t> wgLog;  // the routines' calls: (1, object, type, wParam, lParam, x, y) events, (2, n) a callback

// The event the test sent (op 0): only its wParam and lParam are logged; a posted message's (aEvent::clear) are
// what the original's stack held.
aEvent* wgSent = nullptr;
bool wgMaskPosted = false;  // MC1-230: a posted text-focus event (0x1e): no x, y; the wParam, and the lParam of wParam 3 or 4
void wgLogEvent(aObject* o, aEvent* e) {
  int32_t k = -2;
  for (size_t i = 0; i < wgObjects.size(); ++i)
    if (wgObjects[i] == o) k = int32_t(i);
  const bool sent = e == wgSent;
  if (wgMaskPosted && !sent && e->type == 0x1e) {
    wgLog.insert(wgLog.end(), {1, k, e->type, int32_t(e->wParam), e->wParam == 3 || e->wParam == 4 ? e->lParam : -7, -7, -7});
    return;
  }
  wgLog.insert(wgLog.end(), {1, k, e->type, sent ? int32_t(e->wParam) : -7, sent ? e->lParam : -7, e->x, e->y});
}
void wgLogCallback0() { wgLog.insert(wgLog.end(), {2, 0}); }
void wgLogCallback1() { wgLog.insert(wgLog.end(), {2, 1}); }

int32_t wgIndex(const void* o) {
  if (!o) return -1;
  for (size_t i = 0; i < wgObjects.size(); ++i)
    if (wgObjects[i] == o) return int32_t(i);
  return -2;
}

// Class ids, as test_widgets.py's CLASSES.
// MC1-231's: the dialogs' routines, logged.
void dlgLogCallback1(int32_t result) { wgLog.insert(wgLog.end(), {10, 1, result}); }
void dlgLogCallback2(int32_t result, int32_t amount) { wgLog.insert(wgLog.end(), {10, 2, result, amount}); }

int32_t wgClass(aObject* o) {
  const std::type_info& t = typeid(*o);
  const std::type_info* order[] = {&typeid(aObject),       &typeid(aButton),       &typeid(aCloseButton),
                                   &typeid(aToolButton),   &typeid(aSpinnerButton), &typeid(aSpinner),
                                   &typeid(aScrollButton), &typeid(aScrollArea),   &typeid(aScrollBar),
                                   &typeid(aTitleButton),  &typeid(aTitleBar),     &typeid(aTitleWindow),
                                   &typeid(aMenu),         &typeid(aToolBar),      &typeid(aWindowBar),
                                   &typeid(aTextObject),   &typeid(aScrollTextObject), &typeid(aTransparentTextObject),
                                   &typeid(aChatInput),    &typeid(aChatWindow),   &typeid(aListBox),
                                   &typeid(aComboBox),     &typeid(aFloatHelp),    &typeid(aEmptyTitleWindow),
                                   &typeid(aMessageBox),   &typeid(DebuggerWindow), &typeid(ScrollingTextWindow),
                                   &typeid(lObject),       &typeid(ScrollPane),    &typeid(aStartupWindow),
                                   &typeid(Ticker),        &typeid(viewWindow),    &typeid(aMainWindow),   &typeid(ArtilleryButton),
                                   &typeid(ToolPalButton), &typeid(VideoWindow),   &typeid(TacticalMap),
                                   &typeid(lButton),       &typeid(lTextObject),   &typeid(lScrollTextObject),
                                   &typeid(GameList),      &typeid(lSlider),       &typeid(ReusableDialog), &typeid(RefitDialog),
                                   &typeid(PurchaseDlg),   &typeid(LogDialogBox),  &typeid(lDialogButton),
                                   &typeid(GenericScreen),
                                   &typeid(MCSplashScreen),
                                   &typeid(LogChatWindow)};
  if (t == typeid(FileScrollPane)) return 28;
  if (t == typeid(lChatInput)) return 27;
  const std::type_info& as = t == typeid(lToolButton) ? typeid(lButton) : t;  // lToolButton's own fields are compared apart
  for (int32_t k = 0; k < int32_t(std::size(order)); ++k)
    if (as == *order[k]) return k;
  return 99;
}

// The routines' ids, as test_widgets.py's ROUTINES.
const void* const wgRoutines[] = {reinterpret_cast<const void*>(&ScrollEventHandler),
                         reinterpret_cast<const void*>(&ScrollTabHandler),
                         reinterpret_cast<const void*>(&ScrollTabPaint),
                         reinterpret_cast<const void*>(&handleResizeButtonEvent),
                         reinterpret_cast<const void*>(&handleSwoopyButtonEvent),
                         reinterpret_cast<const void*>(&titleBarPaint),
                         reinterpret_cast<const void*>(&cameraBottomBarPaint),
                         reinterpret_cast<const void*>(&cameraLeftBarPaint),
                         reinterpret_cast<const void*>(&cameraRightBarPaint),
                         reinterpret_cast<const void*>(&bottomBarPaint),
                         reinterpret_cast<const void*>(&leftBarPaint),
                         reinterpret_cast<const void*>(&rightBarPaint),
                         reinterpret_cast<const void*>(&wgLogEvent),
                         reinterpret_cast<const void*>(&PaintScrollTab),
                         reinterpret_cast<const void*>(&ScrollTabEventHandler),
                         reinterpret_cast<const void*>(&CloseListOnMousedown)};
// MC1-207's: the tactical map's routines (test_tacinit.py's TAC_ROUTINES order), ids 100 on.
int32_t wgTacRoutine(const void* f) {
  const void* const table[] = {
      reinterpret_cast<const void*>(&TMCUp),          reinterpret_cast<const void*>(&TMCLeft),
      reinterpret_cast<const void*>(&TMCDown),        reinterpret_cast<const void*>(&TMCRight),
      reinterpret_cast<const void*>(&TMCZoomIn),      reinterpret_cast<const void*>(&TMCZoomOut),
      reinterpret_cast<const void*>(&TogglePalette),  reinterpret_cast<const void*>(&BlinkerHandleEvent),
      reinterpret_cast<const void*>(&ArmorFrontButton), reinterpret_cast<const void*>(&PayloadButton),
      reinterpret_cast<const void*>(&RearButton),     reinterpret_cast<const void*>(&ToolPaletteButtonEvent),
      reinterpret_cast<const void*>(&TabStripEvent),  reinterpret_cast<const void*>(&TabTopEvent),
      reinterpret_cast<const void*>(&TabBottomEvent)};
  for (int32_t k = 0; k < int32_t(std::size(table)); ++k)
    if (f == table[k]) return 100 + k;
  return 0;
}

int32_t wgRoutine(const void* f) {
  if (!f) return 0;
  if (const int32_t id = wgTacRoutine(f)) return id;
  for (int32_t k = 0; k < int32_t(std::size(wgRoutines)); ++k)
    if (f == wgRoutines[k]) return k + 1;
  return 99;
}

int32_t wgExec(void (*f)()) {
  if (!f) return 0;
  if (f == wgLogCallback0) return 1;
  if (f == wgLogCallback1 || f == CancelToMPlayer) return 2;
  if (f == TimerCallback) return 3;
  if (f == DestroyVersion) return 4;
  if (const int32_t id = wgTacRoutine(reinterpret_cast<const void*>(f))) return id;
  return 99;
}

// The object a help tip floats below (op 109 sets it), and its picture's bounds.
struct WgThing : GameObject {
  int32_t visible = 0;
  vector_2d pos{};
  bool hasLook = false;
  int32_t getWindowsVisible() override { return visible; }
  vector_2d getScreenPos(int32_t) override { return pos; }
  void* getAppearance() override;
};
alignas(WgThing) unsigned char wgThingAt[sizeof(WgThing)];
alignas(Appearance) unsigned char wgLookAt[sizeof(Appearance)];
WgThing* wgThing = nullptr;  // ::new in place, never deleted (neither has a heap here)
Appearance* wgLook = nullptr;
void* WgThing::getAppearance() { return hasLook ? wgLook : nullptr; }
int32_t wgDummy = 0;  // what a non-null scenario or network game points at (only tested for null here)

// The chat's network side and SMUTI, as test_widget_boxes.py's stubs: sends logged (3, to, the text's bytes, -1),
// the team 0x77, this player 0x1234, a player's name "P<id>" and color index id % 6; SMUTI's height 8 a 60
// characters, and the text's bytes written on row y from x when there is a port.
int32_t wgSmuti(uint8_t* text, aPort* port, int32_t x, int32_t y) {
  const int32_t n = int32_t(std::strlen(reinterpret_cast<char*>(text)));
  if (port) {
    const int32_t w = port->width();
    auto* bits = static_cast<uint8_t*>(port->bits());
    if (y >= 0 && y < port->height())
      for (int32_t k = 0; k < n; ++k)
        if (x + k >= 0 && x + k < w) bits[y * w + x + k] = text[k];
  }
  return 8 + 8 * (n / 60);
}

void wgPointers(aObject* o);
// An object not yet listed: listed, then what it holds.
void wgFindAt(aObject* o) {
  if (!o || wgIndex(o) != -2) return;
  wgObjects.push_back(o);
  wgPointers(o);
}
// Its children in order, then the objects it points at.
void wgPointers(aObject* o) {
  for (int32_t k = 0; k < std::min(std::max(o->numChildren, 0), 255); ++k) wgFindAt(o->childList[k]);
  if (auto* s = dynamic_cast<aSpinner*>(o)) {
    wgFindAt(s->upButton);
    wgFindAt(s->downButton);
  } else if (auto* b = dynamic_cast<aScrollBar*>(o)) {
    for (aObject* p : {static_cast<aObject*>(b->upButton), static_cast<aObject*>(b->downButton),
                       static_cast<aObject*>(b->areaAbove), static_cast<aObject*>(b->areaBelow), b->tab})
      wgFindAt(p);
  } else if (auto* t = dynamic_cast<aTitleBar*>(o)) {
    for (aObject* p : {static_cast<aObject*>(t->closeButton), static_cast<aObject*>(t->zoomButton1),
                       static_cast<aObject*>(t->zoomButton2), static_cast<aObject*>(t->swoopyButton)})
      wgFindAt(p);
  } else if (auto* w = dynamic_cast<aTitleWindow*>(o)) {
    for (aObject* p : {w->leftBar, w->bottomBar, w->rightBar, w->resizeButton, static_cast<aObject*>(w->titleBar)})
      wgFindAt(p);
    if (auto* tb = dynamic_cast<aToolBar*>(o))
      for (int32_t k = 0; k < std::min(std::max(tb->count, 0), 25); ++k) wgFindAt(tb->buttons[k]);
  } else if (auto* wb = dynamic_cast<aWindowBar*>(o)) {
    for (int32_t k = 0; k < std::min(std::max(wb->count, 0), 25); ++k) wgFindAt(wb->buttons[k]);
  } else if (auto* st = dynamic_cast<aScrollTextObject*>(o)) {
    wgFindAt(st->tab);
  } else if (auto* ci = dynamic_cast<aChatInput*>(o)) {
    wgFindAt(ci->teamButton);
  } else if (auto* cw = dynamic_cast<aChatWindow*>(o)) {
    wgFindAt(cw->input);
  } else if (auto* lb = dynamic_cast<aListBox*>(o)) {
    wgFindAt(lb->scrollBar);
  } else if (auto* cb = dynamic_cast<aComboBox*>(o)) {
    for (aObject* p : {static_cast<aObject*>(cb->text), static_cast<aObject*>(cb->list),
                       static_cast<aObject*>(cb->button)})
      wgFindAt(p);
  } else if (auto* ew = dynamic_cast<aEmptyTitleWindow*>(o)) {
    for (aObject* p : {ew->panes[0], ew->panes[1], ew->leftBar, ew->bottomBar, ew->rightBar, ew->resizeArea,
                       static_cast<aObject*>(ew->titleBar)})
      wgFindAt(p);
  } else if (auto* mb = dynamic_cast<aMessageBox*>(o)) {
    wgFindAt(mb->button);
  } else if (auto* mw = dynamic_cast<aMainWindow*>(o)) {
    for (aObject* p : {mw->panes[0], mw->panes[1], mw->clock}) wgFindAt(p);
  }
}

void wgPort(std::vector<int32_t>& out, aPort* p) {
  if (!p) {
    out.insert(out.end(), {-9, -9});
    return;
  }
  out.insert(out.end(), {p->width(), p->height()});
}
bool wgDeep = false;  // MC1-207: the pictures' pixels too (test_tacinit.py)
int32_t wgHash(aPort* p) {
  if (!p) return -9;
  if (!p->bits()) return -8;
  const auto* bits = static_cast<const uint8_t*>(p->bits());
  const size_t n = size_t(std::max(p->width(), 0)) * size_t(std::max(p->height(), 0));
  uint32_t h = 7;
  for (size_t k = 0; k < n; ++k) h = (h * 31 + bits[k]) & 0x7fffffff;
  return int32_t(h);
}
void wgCallback(std::vector<int32_t>& out, aCallback* c) {
  if (!c) {
    out.insert(out.end(), {-9, -9, -9});
    return;
  }
  out.insert(out.end(), {c->message, wgIndex(c->target), wgExec(c->execRoutine)});
}
// An lPort: none -9; else its size, its pane (-9: none) and its window (-9: none; whether it has pixels).
void lpPort(std::vector<int32_t>& out, aPort* p) {
  if (!p) {
    out.push_back(-9);
    return;
  }
  out.insert(out.end(), {p->width(), p->height()});
  const PANE* f = p->frame();
  if (f)
    out.insert(out.end(), {f->x0, f->y0, f->x1, f->y1, f->window == p->bitmap()});
  else
    out.push_back(-9);
  const WINDOW* w = p->bitmap();
  if (w)
    out.insert(out.end(), {w->x_max, w->y_max, w->buffer != nullptr, w->stencil != nullptr, w->shadow != nullptr});
  else
    out.push_back(-9);
}
int32_t wgFont(const aFont* f) {
  if (!f) return -1;
  for (int32_t k = 0; k < wgFontCount; ++k)
    if (f == &wgFonts[k]) return k;
  return -2;
}

// MC1-97's: the cameras the windows hold (made by probe_cw_camera, never deleted; the emulator's are blocks with a
// vtable of stubs): their activate, deactivate and changeTarget logged (5, camera, 1 / 2 / 3 and the target and
// jump). A target is one of 8 addresses standing for objects (by index).
struct CwCamera : Camera {
  static void* operator new(size_t size) noexcept { return ::operator new(size, std::nothrow); }
  static void operator delete(void* p) { ::operator delete(p); }
  using Camera::changeTarget;
  int32_t activate() override;
  void deactivate() override;
  int32_t changeTarget(void* object, int32_t jump) override;
};
std::vector<CwCamera*> cwCameras;
char cwTargets[8];
int32_t cwCam(const Camera* c) {
  if (!c) return -1;
  for (size_t k = 0; k < cwCameras.size(); ++k)
    if (cwCameras[k] == c) return int32_t(k);
  return -2;
}
int32_t cwTarget(const void* t) {
  if (!t) return -1;
  const auto* p = static_cast<const char*>(t);
  return p >= cwTargets && p < cwTargets + 8 ? int32_t(p - cwTargets) : -2;
}
int32_t CwCamera::activate() {
  wgLog.insert(wgLog.end(), {5, cwCam(this), 1});
  return 0;
}
void CwCamera::deactivate() { wgLog.insert(wgLog.end(), {5, cwCam(this), 2}); }
int32_t CwCamera::changeTarget(void* object, int32_t jump) {
  wgLog.insert(wgLog.end(), {5, cwCam(this), 3, cwTarget(object), jump});
  return 0;
}
// The mission (its time limit), the terrain (no windows: newWindow finds none) and the camera list (destroying:
// remove does nothing), each made once and never deleted; GetStats' result (op 142).
Scenario cwScenario;
alignas(Terrain) unsigned char cwLandAt[sizeof(Terrain)];
alignas(CameraList) unsigned char cwListAt[sizeof(CameraList)];
Terrain* cwLand = nullptr;
CameraList* cwList = nullptr;
int32_t cwStats = 0;
int32_t cwSession = 1;  // the network game has a session manager (MPlayer's +4)
FIDPSession cwCurrentSession;
uint8_t cwScaleDummy[4];
}  // namespace

// The heaps (guiHeap, systemHeap), art.pak, blkfnt.fnt and white.fnt (copied, outside the heaps), the application
// and its timer manager, screenPort w by h over a buffer filled with `fill`, and screenWindow on all of it (its event
// routine the log's), in the original's order. The ticks: probe_wg_tick.
PROBE void probe_wg_setup(UserHeap* gui, UserHeap* sys, PacketFile* art, const uint8_t* black, int32_t blackSize,
                          const uint8_t* white, int32_t whiteSize, int32_t w, int32_t h, int32_t fill) {
  guiHeap = gui;
  systemHeap = sys;
  artFile = art;
  const uint8_t* bytes[2] = {black, white};
  const int32_t sizes[2] = {blackSize, whiteSize};
  for (int32_t k = 0; k < 2; ++k) {
    wgFonts[k].data = static_cast<uint8_t*>(std::calloc(size_t(sizes[k]) + 0x10000, 1));
    std::memcpy(wgFonts[k].data, bytes[k], size_t(sizes[k]));
    for (int32_t i = 0; i < 0x100; ++i) wgFonts[k].colors[i] = uint8_t(i);
  }
  guiFonts.blackFont = &wgFonts[0];
  guiFonts.whiteFont = &wgFonts[1];
  aSystem* a = probeApp();
  a->screenWidth = w;
  a->screenHeight = h;
  a->grabbedObjectValue = a->textObjectValue = a->currentObjectValue = a->modalObjectValue = nullptr;
  a->numCallbacks = 0;
  for (auto& c : a->callbacks) c = nullptr;
  a->timerManager = new aTimerManager;
  a->timerManager->Init();
  display.tickCount = [] { return wgTick; };
  screenPort = new aPort;
  screenPort->init(w, h);
  wgScreen.assign(size_t(w) * size_t(h), uint8_t(fill));
  screenPort->bitmap()->buffer = wgScreen.data();
  auto* screen = new aObject;
  screen->init(0, 0, w, h, nullptr);
  screen->setEventRoutine(wgLogEvent);
  events.screenWindow = screen;
  wgObjects.assign(1, screen);
  wgMade.clear();
}

// MC1-207's: TacticalMap::init's world (test_tacinit.py): the art and terrain folders, the terrain's size and name, the
// home team's alignment, what each side sees (side * blocks squared bytes each), the network game and the 45-pixel
// flag; then the map made by its init and put on the screen window (the original's calls, the draw hook logged as
// 0x7438d0).
namespace {
ByteFlag* tiFlags[2];
Team tiTeam;
char tiName[80];
int32_t tiNetwork = 0;
}  // namespace
PROBE void probe_ti_world(const char* artDir, const char* terrainDir, const char* terrainName, int32_t side,
                          int32_t blocks, int32_t metersBits, int32_t alignment, int32_t network, int32_t only45,
                          const uint8_t* bits0, const uint8_t* bits1) {
  std::snprintf(artPath, sizeof artPath, "%s", artDir);
  std::snprintf(terrainPath, sizeof terrainPath, "%s", terrainDir);
  std::snprintf(tiName, sizeof tiName, "%s", terrainName);
  Terrain::terrainName = tiName;
  Terrain::verticesBlockSide = side;
  Terrain::blocksMapSide = blocks;
  std::memcpy(&Terrain::metersPerVertex, &metersBits, 4);
  tiTeam.alignment = alignment;
  homeTeam = &tiTeam;
  const size_t bytes = size_t(side) * size_t(blocks) * size_t(side) * size_t(blocks);
  const uint8_t* given[2] = {bits0, bits1};
  for (int32_t k = 0; k < 2; ++k) {
    auto* kept = new std::vector<uint8_t>(given[k], given[k] + bytes);  // (each case's own: the maps keep pointing in)
    auto* heap = new HeapManager;
    heap->heap = kept->data();
    heap->memReserved = 1;
    heap->totalSize = heap->committedSize = uint32_t(bytes);
    tiFlags[k] = new ByteFlag;
    tiFlags[k]->flagHeap = heap;
  }
  Terrain::terrainVisibleBits = tiFlags[0];
  Terrain::ClanVisibleBits = tiFlags[1];
  tiNetwork = network;
  events.MPlayer = network ? reinterpret_cast<MultiPlayer*>(&tiNetwork) : nullptr;
  only45Pixel = only45;
  wgDeep = true;
  tacticalMapHooks = TacticalMapHooks{};
  tacticalMapHooks.draw = [](TacticalMap*) { wgLog.insert(wgLog.end(), {0x7438d0}); };
}

PROBE int32_t probe_ti_make(int32_t x, int32_t y) {
  auto* map = new TacticalMap;
  Terrain::terrainTacticalMap = map;
  const int32_t result = map->init(x, y);
  events.screenWindow->addChild(map);
  wgMade.push_back(map);
  return result;
}

// MC1-208's: TacticalMap::SetDisplayType and handleEvent on the map probe_ti_make made last (test_tachandle.py): the
// interface's scroll start, a main holder whose active pane has a camera (its changeTarget logged as 0x7420 and
// whether an object, then the jump), the sound system (the samples logged as 0x73a6f0) and the draw hook (0x7438d0).
namespace {
struct ThCamera : Camera {
  int32_t changeTarget(void* object, int32_t jump) override {
    wgLog.insert(wgLog.end(), {0x7420, object != nullptr ? 1 : 0, jump});
    return 0;
  }
};
struct ThPane : aObject {
  Camera* cam = nullptr;
  Camera* GetCamera() override { return cam; }
};
struct ThHolder : aMainWindow {
  aObject* active = nullptr;
  aObject* GetActivePane() override { return active; }
};
alignas(16) uint8_t thSound[sizeof(SoundSystem)];
// (made on first use and kept in storage: a global's destructor would run at exit, with no application)
alignas(ThHolder) uint8_t thHolderStore[sizeof(ThHolder)];
alignas(ThPane) uint8_t thPaneStore[sizeof(ThPane)];
alignas(ThCamera) uint8_t thCameraStore[sizeof(ThCamera)];
alignas(InterfaceObject) uint8_t thInterfaceStore[sizeof(InterfaceObject)];
alignas(ScenarioMap) uint8_t thScenarioStore[sizeof(ScenarioMap)];
alignas(MapBlockManager) uint8_t thBlocksStore[sizeof(MapBlockManager)];
alignas(Terrain) uint8_t thTerrainStore[sizeof(Terrain)];
ScenarioMap* thScenarioMap = nullptr;
MapBlockManager* thBlocks = nullptr;
Terrain* thTerrain = nullptr;
InterfaceObject* thInterfaceP = nullptr;
ThCamera* thCameraP = nullptr;
ThPane* thPaneP = nullptr;
ThHolder* thHolderP = nullptr;
}  // namespace
PROBE void probe_th_env(int32_t scrollStart) {
  if (thHolderP == nullptr) {
    thScenarioMap = ::new (thScenarioStore) ScenarioMap;
    thBlocks = ::new (thBlocksStore) MapBlockManager;
    thTerrain = ::new (thTerrainStore) Terrain;
    thInterfaceP = ::new (thInterfaceStore) InterfaceObject;
    thCameraP = ::new (thCameraStore) ThCamera;
    thPaneP = ::new (thPaneStore) ThPane;
    thHolderP = ::new (thHolderStore) ThHolder;
  }
  thInterfaceP->scrollStart = int16_t(scrollStart);
  thInterfaceP->order = 0;
  thInterfaceP->field18 = 0;
  events.theInterface = thInterfaceP;
  thPaneP->cam = thCameraP;
  thHolderP->active = thPaneP;
  mainHolder = thHolderP;
  thCameraP->position = vector_3d{};
  soundSystem = ::new (thSound) SoundSystem;
  GameMap = thScenarioMap;  // (no rows: tacMapToWorld's elevation is 0)
  Terrain::mapBlockManager = thBlocks;
  land = thTerrain;
  tacticalMapHooks.sound = [](uint32_t sample) { wgLog.insert(wgLog.end(), {0x73a6f0, int32_t(sample)}); };
}

PROBE void probe_th_unhook() {
  tacticalMapHooks = TacticalMapHooks{};
  events.theInterface = nullptr;
  mainHolder = nullptr;
  soundSystem = nullptr;
  GameMap = nullptr;
  Terrain::mapBlockManager = nullptr;
  land = nullptr;
}

PROBE void probe_th_poke(int32_t field7c0, int32_t field80c, int32_t grabbed, int32_t textFocus, int32_t showing,
                         int32_t timerAt) {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  application->RemoveTimers(map);
  map->ShowGUIWindow(showing);
  if (timerAt != 0) application->AddTimer(map, 1, timerAt, 0, 0, 0);
  map->field7c0 = field7c0;
  map->field80c = field80c;
  application->grabbedObjectValue = grabbed != 0 ? map : nullptr;
  application->textObjectValue = textFocus != 0 && map->chatWindow != nullptr ? map->chatWindow->input : nullptr;
}

PROBE void probe_th_display(int32_t type) { Terrain::terrainTacticalMap->SetDisplayType(type); }

PROBE void probe_th_event(int32_t type, int32_t x, int32_t y, int32_t param) {
  aEvent event;
  event.type = type;
  event.x = x;
  event.y = y;
  event.wParam = uint32_t(param);
  Terrain::terrainTacticalMap->handleEvent(&event);  // vtable +0x54
}

// The interface's order words, the camera's position (as bits) and the map's three scroll rectangles.
PROBE void probe_th_state(int32_t* out) {
  out[0] = thInterfaceP->order;
  out[1] = thInterfaceP->field18;
  std::memcpy(out + 2, &thCameraP->position, 12);
  std::memcpy(out + 5, Terrain::terrainTacticalMap->unused4dc, 0x30);
  out[17] = application->textObjectValue != nullptr ? 1 : 0;
}

// The map's text views (0 the briefing, 1 the salvage text) given a canvas three times as tall (ReceiveClick moves
// nothing on a canvas as tall as the view).
PROBE void probe_th_taller(int32_t which, int32_t times) {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  aObject* const view = which == 0 ? map->object740 : static_cast<aObject*>(map->text);
  view->port()->heightValue = view->height() * times;
}


// ---- MC1-209: TacticalMap::display and drawObjects over a world of stand-in units (test_tacdisplay.py).
#include "Object/artlry.h"
#include "Object/contact.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/warrior.h"
namespace {
constexpr int32_t TD_MAX = 24;
struct TdAnswers {
  int32_t awake = 1, disabled = 0, transport = 0, withdrew = 0, alignment = 1, tagged = 0, building = 0, revealed = 0;
  int32_t existsAwake = 1, rangeIndex = 0;
  vector_3d at{};
};
struct TdMover : Mover {
  TdAnswers a;
  using GameObject::getContactType;
  int32_t getAwake() override { return a.awake; }
  int32_t isDisabled() override { return a.disabled; }
  int32_t inTransport() override { return a.transport; }
  MechWarrior* getPilot() override;
  vector_3d getPosition() override { return a.at; }
  int32_t getAlignment() override { return a.alignment; }
  int32_t getContactType(int32_t, int32_t& tagged) override {
    tagged = a.tagged;
    return 0;
  }
  int32_t isBuilding() override { return a.building; }
  int32_t isRevealed() override { return a.revealed; }
  int32_t getExistsAndAwake() override { return a.existsAwake; }
};
struct TdShot : Artillery {
  TdAnswers a;
  ArtilleryType* type = nullptr;
  using GameObject::getContactType;
  int32_t getAwake() override { return a.awake; }
  vector_3d getPosition() override { return a.at; }
  int32_t getAlignment() override { return a.alignment; }
  int32_t isBuilding() override { return a.building; }
  int32_t isRevealed() override { return a.revealed; }
  int32_t getExistsAndAwake() override { return a.existsAwake; }
  ObjectType* getObjectType() override { return type; }
};
alignas(16) uint8_t tdPilotStore[2][sizeof(MechWarrior)];
alignas(16) uint8_t tdMoverStore[TD_MAX][sizeof(TdMover)];
alignas(16) uint8_t tdShotStore[TD_MAX][sizeof(TdShot)];
alignas(16) uint8_t tdTypeStore[TD_MAX][sizeof(ArtilleryType)];
alignas(16) uint8_t tdSensorStore[TD_MAX][sizeof(SensorSystem)];
alignas(16) uint8_t tdTeamStore[3][sizeof(Team)];
alignas(16) uint8_t tdScenarioStore2[sizeof(Scenario)];
alignas(16) uint8_t tdManagerStore[sizeof(PotentialContactManager)];
alignas(16) uint8_t tdQueueStore[sizeof(ObjectQueue)];
alignas(16) uint8_t tdNodeStore[3][sizeof(ObjectQueueNode)];
alignas(16) uint8_t tdWindowStore[4][sizeof(TerrainWindow)];
TdMover* tdMovers[TD_MAX];
TdShot* tdShots[TD_MAX];
SensorSystem* tdSensors[TD_MAX];
Team* tdTeams[3];
ScenarioObjective tdGoals[8];
_PotentialContact tdRecords[TD_MAX];
BigGameObject* tdOwners[TD_MAX];
SensorSystem* tdTables[3][TD_MAX];
bool tdBuilt = false;
MechWarrior* TdMover::getPilot() { return reinterpret_cast<MechWarrior*>(tdPilotStore[a.withdrew != 0 ? 1 : 0]); }
int32_t tdRangeIndex(GameObject* mover) { return static_cast<TdMover*>(mover)->a.rangeIndex; }
}  // namespace

// The stand-ins made once (the units, shots, sensors, the three sides, the contact manager and the lists), the globals set.
PROBE void probe_td_env() {
  probe_th_env(5);
  if (!tdBuilt) {
    tdBuilt = true;
    for (int32_t k = 0; k < 2; ++k) std::memset(tdPilotStore[k], 0, sizeof(MechWarrior));
    reinterpret_cast<MechWarrior*>(tdPilotStore[1])->field34 = 2;
    for (int32_t k = 0; k < TD_MAX; ++k) {
      tdMovers[k] = ::new (tdMoverStore[k]) TdMover;
      tdShots[k] = ::new (tdShotStore[k]) TdShot;
      tdShots[k]->type = ::new (tdTypeStore[k]) ArtilleryType;
      tdSensors[k] = ::new (tdSensorStore[k]) SensorSystem;
    }
    for (int32_t k = 0; k < 3; ++k) tdTeams[k] = ::new (tdTeamStore[k]) Team;
    for (int32_t k = 0; k < 4; ++k) ::new (tdWindowStore[k]) TerrainWindow;
  }
  events.scenario = reinterpret_cast<Scenario*>(tdScenarioStore2);
  events.scenario->objectives = tdGoals;
  clanTeam = tdTeams[0];
  innerSphereTeam = tdTeams[1];
  homeTeam = tdTeams[2];
  auto* const manager = reinterpret_cast<PotentialContactManager*>(tdManagerStore);
  manager->contacts = tdRecords;
  manager->owners = tdOwners;
  manager->maxContacts = TD_MAX;
  potentialContactManager = manager;
  for (int32_t k = 0; k < TD_MAX; ++k) tdRecords[k].owner = 1;
  thTerrain->windows = reinterpret_cast<TerrainWindow*>(tdWindowStore[0]);
  contactHooks.sensorRangeIndex = tdRangeIndex;
}

PROBE void probe_td_unhook() {
  events.scenario = nullptr;
  clanTeam = innerSphereTeam = homeTeam = nullptr;
  potentialContactManager = nullptr;
  objectList = nullptr;
  clanMechList = innerSphereMechList = nullptr;
  contactHooks.sensorRangeIndex = nullptr;
  probe_th_unhook();
}

// The scene's words: the scenario (time limit, objectives), the clock and the globals drawObjects reads.
PROBE void probe_td_scene(int32_t timeLimit, float actualTime, float frameLength, int32_t revealed, const int32_t* goals,
                          const float* goalXYZR, int32_t numGoals, float clock, int32_t onNowWord, int32_t turn) {
  events.scenario->timeLimit = timeLimit;
  events.actualTime = actualTime;
  shell.frameLength = frameLength;
  drawRevealedTacMap = revealed;
  for (int32_t k = 0; k < numGoals; ++k) {
    tdGoals[k].status = uint32_t(goals[k]);
    tdGoals[k].x = goalXYZR[4 * k];
    tdGoals[k].y = goalXYZR[4 * k + 1];
    tdGoals[k].z = goalXYZR[4 * k + 2];
    tdGoals[k].radius = goalXYZR[4 * k + 3];
  }
  tacFrameLength = clock;
  onNow = onNowWord;
  events.turn = turn;
}

// A stand-in unit (kind 2, 3, 4, 8 or another class), its answers: awake, disabled, transport, withdrew, alignment,
// tagged, building, revealed, existsAwake, rangeIndex; its place; its part id; its status byte; its sensor slot (or 0xff).
PROBE void probe_td_unit(int32_t i, int32_t kind, const int32_t* words, const float* at, int32_t partId, int32_t status,
                         int32_t sensorSlot, int32_t slotBroken, int32_t sensorIndex) {
  TdMover* const u = tdMovers[i];
  u->objectClass = kind;
  u->a = TdAnswers{words[0], words[1], words[2], words[3], words[4], words[5], words[6], words[7], words[8], words[9], {at[0], at[1], at[2]}};
  u->partId = partId;
  u->status = status;
  u->field134[3] = uint8_t(sensorSlot);
  static MoverInventoryItem inventory[TD_MAX][2];
  inventory[i][0].broken = slotBroken;
  inventory[i][1].broken = slotBroken;
  u->inventory = inventory[i];
  u->sensor = sensorIndex >= 0 ? tdSensors[sensorIndex] : nullptr;
  u->queueNext = nullptr;
}

// A stand-in shot (class 7): answers (alignment, building, revealed, existsAwake), its place, its time to impact, its
// type's minor range, its sensor.
PROBE void probe_td_shot(int32_t i, const int32_t* words, const float* at, float impact, float minorRange, int32_t sensorIndex,
                         int32_t partId) {
  TdShot* const s = tdShots[i];
  s->objectClass = 7;
  s->a = TdAnswers{1, 0, 0, 0, words[0], 0, words[1], words[2], words[3], 0, {at[0], at[1], at[2]}};
  s->timeToImpact = impact;
  s->type->nominalMinorRange = minorRange;
  s->sensor = sensorIndex >= 0 ? tdSensors[sensorIndex] : nullptr;
  s->partId = partId;
  s->queueNext = nullptr;
}

// A sensor: its owner (a unit of kind unit==1 or a shot), its team index, multiplier and ranges.
PROBE void probe_td_sensor(int32_t i, int32_t ownerKind, int32_t ownerIndex, int32_t teamIndex, float multiplier,
                           const float* ranges, float current, int32_t targetTurn) {
  SensorSystem* const s = tdSensors[i];
  s->owner = ownerKind == 0 ? static_cast<GameObject*>(tdMovers[ownerIndex]) : static_cast<GameObject*>(tdShots[ownerIndex]);
  s->teamIndex = teamIndex;
  s->multiplier = multiplier;
  for (int32_t k = 0; k < 3; ++k) s->skillRanges[k] = ranges[k];
  s->currentRange = current;
  s->targetTurn = targetTurn;
}

// A side (0 the Clans', 1 the Inner Sphere's, 2 the home team: also set as homeTeam): its id, alignment, objective
// range, contact lists (the units' indices; contact i is unit i), sensors.
PROBE void probe_td_team(int32_t which, int32_t id, int32_t alignment, int32_t first, int32_t count, int32_t numSensed,
                         const int32_t* sensed, int32_t numSeen, const int32_t* seen, int32_t numSensors, const int32_t* sensorIds) {
  Team* const t = tdTeams[which];
  t->id = id;
  t->alignment = alignment;
  t->field14 = first;
  t->field18 = count;
  t->lists.numSensorContacts = numSensed;
  for (int32_t k = 0; k < numSensed; ++k) t->lists.sensorContacts[k] = int16_t(sensed[k]);
  t->lists.numLOSContacts = numSeen;
  for (int32_t k = 0; k < numSeen; ++k) t->lists.losContacts[k] = int16_t(seen[k]);
  for (int32_t k = 0; k < numSensors; ++k) tdTables[which][k] = tdSensors[sensorIds[k]];
  t->sensors = tdTables[which];
  t->numSensors = numSensors;
}

// The contact index k's owner: a unit (kind 0) or a shot (kind 1).
PROBE void probe_td_owner(int32_t k, int32_t kind, int32_t index) {
  tdOwners[k] = kind == 0 ? static_cast<BigGameObject*>(tdMovers[index]) : static_cast<BigGameObject*>(tdShots[index]);
}

// The lists: the mech lists (the Inner Sphere's, the Clans') and the object list's default list, each a chain by
// queueNext of the units (kind 0) or shots (kind 1) listed as (kind, index) pairs; the selected part ids.
PROBE void probe_td_lists(int32_t numIS, const int32_t* is, int32_t numClan, const int32_t* clan, int32_t numAll, const int32_t* all,
                          int32_t numSelected, const int32_t* selected) {
  auto chain = [](ObjectQueueNode*& node, uint8_t* store, const char* name, int32_t n, const int32_t* kinds) {
    node = ::new (store) ObjectQueueNode(name);
    BaseObject* last = nullptr;
    for (int32_t k = 0; k < n; ++k) {
      BaseObject* const object = kinds[2 * k] == 0 ? static_cast<BaseObject*>(tdMovers[kinds[2 * k + 1]])
                                                   : static_cast<BaseObject*>(tdShots[kinds[2 * k + 1]]);
      object->queueNext = nullptr;
      if (last == nullptr) node->head = object; else last->queueNext = object;
      last = object;
    }
    node->tail = last;
  };
  ObjectQueueNode *isNode = nullptr, *clanNode = nullptr, *defaultNode = nullptr;
  chain(isNode, tdNodeStore[0], "ISMECH", numIS, is);
  chain(clanNode, tdNodeStore[1], "CLANMEC", numClan, clan);
  chain(defaultNode, tdNodeStore[2], DEFAULT_LIST_ID, numAll, all);
  innerSphereMechList = isNode;
  clanMechList = clanNode;
  auto* const queue = ::new (tdQueueStore) ObjectQueue;
  queue->head = queue->tail = defaultNode;
  objectList = queue;
  events.theInterface->numSelected = int16_t(numSelected);
  for (int32_t k = 0; k < numSelected; ++k) events.theInterface->selected[k] = selected[k];
}


PROBE void probe_td_home(int32_t which) { homeTeam = tdTeams[which]; }
// The map's words the display reads: showing, hidden, slide, the saved place, the clock, the tick and cursor words,
// the help word and whether it has a text, the reveal word and the sensor-rings word.
PROBE void probe_td_map(int32_t showing, int32_t hidden, int32_t slide, int32_t savedX, int32_t savedY, float shownAt, int32_t tickAt,
                        int32_t inside, int32_t help, int32_t helpOn, int32_t revealedWord, int32_t rings) {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  static const char helpText[] = "help text";
  map->showing = showing;
  map->hidden = hidden;
  map->slide = slide;
  map->savedX = savedX;
  map->savedY = savedY;
  map->field7f0 = shownAt;
  map->field7ec = tickAt;
  map->inside = inside;
  map->field7f8 = help;
  map->helpText = helpOn != 0 ? helpText : nullptr;
  map->field810 = revealedWord;
  map->field558 = rings;
}
PROBE void probe_td_help(int32_t word) { Terrain::terrainTacticalMap->field7f8 = word; }
PROBE void probe_td_sensor_state(int32_t i, int32_t* out) {
  std::memcpy(out, &tdSensors[i]->currentRange, 4);
  out[1] = tdSensors[i]->targetTurn;
}

namespace {
alignas(16) uint8_t tdCameraStore[4][sizeof(Camera)];
vector_3d tdCameraPoints[4][2];
uint32_t tdInverseProject(Camera* camera, vector_2d& screen, vector_3d& world) {
  for (int32_t k = 0; k < 4; ++k)
    if (camera == reinterpret_cast<Camera*>(tdCameraStore[k])) world = tdCameraPoints[k][screen.x == 0.0f && screen.y == 0.0f ? 0 : 1];
  return 0;
}
}  // namespace
// Per window k (9 words): present, id, active, then the two points' x, y, z (floats). The map is every camera's window.
PROBE void probe_td_cameras(const int32_t* w) {
  for (int32_t k = 0; k < 4; ++k) {
    const int32_t* c = w + 9 * k;
    auto* camera = reinterpret_cast<Camera*>(tdCameraStore[k]);
    std::memset(tdCameraStore[k], 0, sizeof(Camera));
    camera->id = c[1];
    camera->active = c[2];
    camera->window = Terrain::terrainTacticalMap;
    std::memcpy(tdCameraPoints[k], c + 3, 24);
    thTerrain->windows[k].camera = c[0] != 0 ? camera : nullptr;
  }
  cameraHooks.inverseProject = tdInverseProject;
}
PROBE void probe_td_cameras_off() {
  for (int32_t k = 0; k < 4; ++k) thTerrain->windows[k].camera = nullptr;
  cameraHooks.inverseProject = nullptr;
}
PROBE void probe_td_display() { Terrain::terrainTacticalMap->display(); }
PROBE void probe_td_draw_objects() { Terrain::terrainTacticalMap->drawObjects(); }
PROBE void probe_td_clock(int32_t* out) {
  out[0] = Terrain::terrainTacticalMap->field810;
  std::memcpy(out + 1, &tacFrameLength, 4);
  out[2] = onNow;
}


// ---- MC1-210: TacticalMap::draw over a shown unit (test_tacpanel.py).
#include "Object/cmponent.h"
#include "Object/comndr.h"
#include "Vfx/canvas.h"
#include "Object/gvehicl.h"
#include "Color/Color.h"
namespace {
constexpr int32_t TP_WORDS = 248;
template <class Base>
struct TpUnit : Base {
  const char* ifaceName = "";
  float tonnage = 0.0f, effectiveness = 0.0f;
  int32_t shots[24] = {};
  Team* teamValue = nullptr;
  MechWarrior* pilotValue = nullptr;
  Team* getTeam() override { return teamValue; }
  MechWarrior* getPilot() override { return pilotValue; }
  float getTonnage() override { return tonnage; }
  float getTotalEffectiveness() override { return effectiveness; }
  int32_t getWeaponShots(int32_t index) override { return shots[uint32_t(index) % 24]; }
  const char* getIfaceName() override { return ifaceName; }
};
alignas(16) uint8_t tpMoverStore[sizeof(TpUnit<Mover>)];
alignas(16) uint8_t tpVehicleStore[sizeof(TpUnit<GroundVehicle>)];
alignas(16) uint8_t tpPaletteStore[sizeof(Palette)];
alignas(16) uint8_t tpPilotStore[5][sizeof(MechWarrior)];
alignas(16) uint8_t tpMasterStore[24][sizeof(MasterComponent)];
TpUnit<Mover>* tpMover = nullptr;
alignas(16) uint8_t tpOtherStore[sizeof(TpUnit<Mover>)];
TpUnit<Mover>* tpOther = nullptr;
TpUnit<GroundVehicle>* tpVehicle = nullptr;
MechWarrior* tpPilots[5];
MoverBodyLocation tpBody[16];
MoverArmorLocation tpArmor[16];
MoverInventoryItem tpInventory[20];
int32_t tpAmmo[15];
std::vector<uint8_t> tpFades, tpShapes;
char tpNames[8][24], tpCalls[8][24];
bool tpBuilt = false;
}  // namespace

PROBE void probe_tp_env(const uint8_t* fades, int32_t fadeSize, int32_t haze, const uint8_t* shapes, int32_t shapeSize,
                        float minSkill, float maxSkill) {
  if (!tpBuilt) {
    tpBuilt = true;
    tpMover = ::new (tpMoverStore) TpUnit<Mover>;
    tpOther = ::new (tpOtherStore) TpUnit<Mover>;
    tpVehicle = ::new (tpVehicleStore) TpUnit<GroundVehicle>;
    for (int32_t k = 0; k < 5; ++k) tpPilots[k] = ::new (tpPilotStore[k]) MechWarrior;
    MasterComponentList = reinterpret_cast<MasterComponent*>(tpMasterStore);
    for (int32_t k = 0; k < 24; ++k) std::memset(tpMasterStore[k], 0, sizeof(MasterComponent));
  }
  tpFades.assign(fades, fades + fadeSize);
  if (!tpShapes.empty()) sprites::forgetTable(tpShapes.data());
  tpShapes.assign(shapes, shapes + shapeSize);
  sprites::registerTable(tpShapes.data(), tpShapes.size());
  auto* const palette = ::new (tpPaletteStore) Palette;
  palette->numBitmapHazeLevels = haze;
  palette->fadeTables = tpFades.data();
  gamePalette = palette;
  tacticalMapHooks.draw = nullptr;
  MinPilotSkill = minSkill;
  MaxPilotSkill = maxSkill;
  if (Terrain::terrainTacticalMap != nullptr) Terrain::terrainTacticalMap->heapBlock7cc = tpShapes.data();
}

// The strings (8 names, 8 callsigns) and the master list's entries: (abbreviation, health, tech base, damage, range).
PROBE void probe_tp_strings(const char* names, const char* calls) {
  for (int32_t k = 0; k < 8; ++k) {
    std::strncpy(tpNames[k], names + 24 * k, 23);
    std::strncpy(tpCalls[k], calls + 24 * k, 23);
  }
}
PROBE void probe_tp_master(int32_t i, const char* abbreviation, int32_t health, int32_t techBase, float damage, float range) {
  auto& m = *reinterpret_cast<MasterComponent*>(tpMasterStore[i]);
  std::memset(m.abbreviation, 0, sizeof m.abbreviation);
  std::strncpy(m.abbreviation, abbreviation, 14);
  m.health = int8_t(health);
  m.techBase = uint8_t(techBase);
  m.weapon.damage = damage;
  m.weapon.range[3] = range;
}

// The unit, as test_tacpanel.py's words lay it out (see its UNIT).
PROBE void probe_tp_unit(const int32_t* w) {
  auto f = [](int32_t bits) {
    float x;
    std::memcpy(&x, &bits, 4);
    return x;
  };
  const int32_t kind = w[0];
  Mover* const m = kind == 3 ? static_cast<Mover*>(tpVehicle) : static_cast<Mover*>(tpMover);
  m->objectClass = kind;
  m->body = tpBody;
  m->numBodyLocations = int8_t(w[1]);
  m->armor = tpArmor;
  m->numArmorLocations = uint8_t(w[2]);
  m->inventory = tpInventory;
  m->numOther = uint8_t(w[3]);
  m->numWeapons = uint8_t(w[4]);
  m->ammoTypeTotals = tpAmmo;
  m->numAmmoTypes = int8_t(w[5]);
  m->field134[3] = uint8_t(w[6]);
  m->ecmItem = uint8_t(w[7]);
  m->jammerItem = uint8_t(w[8]);
  m->field139 = uint8_t(w[9]);
  m->localMoverId = w[10];
  for (int32_t i = 0; i < 16; ++i) {
    tpBody[i].curStructure = f(w[16 + 3 * i]);
    tpBody[i].maxStructure = uint8_t(w[17 + 3 * i]);
    tpBody[i].state = uint8_t(w[18 + 3 * i]);
    tpArmor[i].cur = f(w[64 + 2 * i]);
    tpArmor[i].max = uint8_t(w[65 + 2 * i]);
  }
  for (int32_t i = 0; i < 20; ++i) {
    tpInventory[i].masterId = uint8_t(w[96 + 3 * i]);
    tpInventory[i].health = uint8_t(w[97 + 3 * i]);
    tpInventory[i].broken = w[98 + 3 * i];
  }
  for (int32_t i = 0; i < 15; ++i) tpAmmo[i] = w[176 + i];
  auto setup = [&](auto* u) {
    u->tonnage = f(w[11]);
    u->effectiveness = f(w[12]);
    u->teamValue = w[13] == 0 ? homeTeam : (homeTeam == clanTeam ? innerSphereTeam : clanTeam);
    u->ifaceName = tpNames[w[191]];
    for (int32_t i = 0; i < 20; ++i) u->shots[i] = w[156 + i];
    u->pilotValue = w[192] != 0 ? tpPilots[0] : nullptr;
  };
  setup(tpMover);
  setup(tpVehicle);
  for (int32_t p = 0; p < 5; ++p) {
    MechWarrior* const pilot = tpPilots[p];
    pilot->rank = int8_t(w[193 + 9 * p]);
    for (int32_t s = 0; s < 4; ++s) pilot->skills[s] = int8_t(w[194 + 9 * p + s]);
    pilot->wounds = f(w[198 + 9 * p]);
    pilot->name = tpNames[w[199 + 9 * p]];
    pilot->callsign = tpCalls[w[200 + 9 * p]];
    pilot->vehicle = m;
  }
  tpOther->localMoverId = w[243];
  if (w[242] == 0) tpPilots[0]->vehicle = tpOther;
  tpVehicle->seats = uint8_t(w[14]);
  for (int32_t k = 0; k < 4; ++k) tpVehicle->seatPilots[k] = w[238 + k] != 0 ? tpPilots[1 + k] : nullptr;
  Terrain::terrainTacticalMap->shown = m;
}
PROBE void probe_tp_commander(int32_t small, int32_t large, int32_t sensor, int32_t drones) {
  alignas(16) static uint8_t store[sizeof(Commander)];
  static Commander* commander = nullptr;
  if (commander == nullptr) commander = ::new (store) Commander;
  commander->numSmallStrikes = small;
  commander->numLargeStrikes = large;
  commander->numSensorStrikes = sensor;
  commander->numCameraDrones = drones;
  HomeCommander = commander;
}
PROBE void probe_tp_none() { Terrain::terrainTacticalMap->shown = nullptr; }

// The map's words draw reads: the type, the data mode, the colors flag, the briefing's first pixel.
PROBE void probe_tp_map(int32_t type, int32_t mode, int32_t field804) {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  map->field7c4 = type;
  map->dataDisplayMode = int8_t(mode);
  map->field804 = field804;
}
PROBE void probe_tp_goal(int32_t i, const char* name, int32_t type, int32_t numObjectives) {
  std::strncpy(events.scenario->objectives[i].name, name, 0x4f);
  events.scenario->objectives[i].type = uint32_t(type);
  events.scenario->numObjectives = numObjectives;
}
PROBE void probe_tp_timers(int32_t id, int32_t interval, float scenarioTime) {
  events.scenarioTime = scenarioTime;
  if (id < 0) application->RemoveTimers(application);
  else application->AddTimer(application, int16_t(id), interval, 0x1405, 0, 1);
}
PROBE void probe_tp_turn(int32_t turn) { events.turn = turn; }
// The four pilot pictures' ports (ports574): made and filled with the bytes given (w * h each).
PROBE void probe_tp_ports(int32_t w, int32_t h, const uint8_t* bytes) {
  TacticalMap* const m = Terrain::terrainTacticalMap;
  for (int32_t k = 0; k < 4; ++k) {
    m->ports574[k]->init(w, h);
    std::memcpy(m->ports574[k]->bits(), bytes + size_t(w) * h * k, size_t(w) * h);
  }
}
PROBE void probe_tp_colors(uint8_t* out) {
  std::memcpy(out + 0x100, Terrain::terrainTacticalMap->partColors, 0x18);
}
PROBE void probe_tp_free() {
  TacticalMap* const m = Terrain::terrainTacticalMap;
  for (int32_t k = 0; k < 4; ++k) m->ports574[k]->destroy();
}
PROBE void probe_tp_fill(const uint8_t* bytes, int32_t n) { std::memcpy(Terrain::terrainTacticalMap->port()->bits(), bytes, size_t(n)); }
PROBE void probe_tp_part(int32_t which) {
  TacticalMap* const m = Terrain::terrainTacticalMap;
  switch (which) {
    case 0: m->GetColors(); break;
    case 1: m->DrawParts(); break;
    case 2: m->DrawBar(); break;
    case 3: m->drawPilot(static_cast<Mover*>(m->shown)->getPilot()); break;
    default: m->drawWeapons(); break;
  }
}
PROBE void probe_tp_draw() { Terrain::terrainTacticalMap->draw(); }

// The interface's test seam let go (InterfaceHooks::handleEvent), at the test's end.
PROBE void probe_wg_unhook() { interfaceHooks.handleEvent = nullptr; }

PROBE void probe_wg_tick(uint32_t tick) { wgTick = tick; }

// MC1-65's: the other 24 fonts (FONT_FILES' order after blkfnt.fnt and white.fnt) with the globals (GuiFonts' 27
// pointers, each a font's index or -1) and the table (fonts[10][3]); the line font (font.bin, its height as the
// original's getHeight found it), artPath, globalPane on the screen, the chat's and the help tip's stand-ins.
PROBE void probe_wg_more_setup(const uint8_t* const* datas, const int32_t* sizes, int32_t n, const int32_t* globals,
                               const int32_t* table, const uint8_t* line, int32_t lineSize, int32_t lineHeight,
                               const char* art) {
  for (int32_t k = 0; k < n; ++k) {
    aFont& f = wgFonts[2 + k];
    f.data = static_cast<uint8_t*>(std::calloc(size_t(sizes[k]) + 0x10000, 1));
    std::memcpy(f.data, datas[k], size_t(sizes[k]));
    for (int32_t i = 0; i < 0x100; ++i) f.colors[i] = uint8_t(i);
  }
  wgFontCount = 2 + n;
  auto** slots = reinterpret_cast<aFont**>(&guiFonts);
  for (int32_t k = 0; k < 27; ++k) slots[k] = globals[k] < 0 ? nullptr : &wgFonts[globals[k]];
  for (int32_t k = 0; k < 30; ++k) (&guiFonts.fonts[0][0])[k] = table[k] < 0 ? nullptr : &wgFonts[table[k]];
  lineFont = new Font;
  lineFont->color = 0xf;
  lineFont->scale = 2.0f;
  lineFont->scaled = 1;
  lineFont->data = static_cast<uint8_t*>(std::calloc(size_t(lineSize), 1));
  std::memcpy(lineFont->data, line, size_t(lineSize));
  for (auto& l : lineFont->letters) l = Font::NOT_LOOKED_UP;
  lineFont->height = uint8_t(lineHeight);
  std::snprintf(artPath, sizeof artPath, "%s", art);
  static PANE screenPane;
  screenPane = {screenPort->bitmap(), 0, 0, screenPort->width() - 1, screenPort->height() - 1};
  globalPane = &screenPane;
  wgThing = ::new (wgThingAt) WgThing;
  wgLook = ::new (wgLookAt) Appearance;
  chatHooks.sendChat = [](uint32_t to, const char* t) {
    wgLog.insert(wgLog.end(), {3, int32_t(to)});
    for (const char* c = t; *c; ++c) wgLog.push_back(uint8_t(*c));
    wgLog.push_back(-1);
  };
  testMultiPlayer().teamTarget = 0x77;
  testMultiPlayer().sessionManager = &testSessionPlayers({0, 1, 7, 12, 0x1234}, 0x1234);
  chatHooks.smutiProcess = wgSmuti;
  interfaceHooks.handleEvent = [](aEvent* e) { wgLog.insert(wgLog.end(), {4, e->type}); };
  floatHelpHooks.miscTerrainScreenPos = [](GameObject* o, vector_2d& at) {
    at = static_cast<WgThing*>(o)->pos;
    return true;
  };
}

// A new object of the class (CLASSES) made, initialized and (unless `loose`) added to the screen, its event routine
// the log's when `logged`. A spinner's parent is the screen before its init. The init's result; the object is the
// last listed.
PROBE int32_t probe_wg_make(int32_t kind, int32_t x, int32_t y, int32_t w, int32_t h, const char* name,
                            int32_t loose, int32_t logged) {
  aObject* o = nullptr;
  switch (kind) {
    case 1: o = new aButton; break;
    case 2: o = new aCloseButton; break;
    case 3: o = new aToolButton; break;
    case 4: o = new aSpinnerButton; break;
    case 5: o = new aSpinner; break;
    case 8: o = new aScrollBar; break;
    case 9: o = new aTitleButton; break;
    case 10: o = new aTitleBar; break;
    case 11: o = new aTitleWindow; break;
    case 12: o = new aMenu; break;
    case 13: o = new aToolBar; break;
    case 14: o = new aWindowBar; break;
    case 15: o = new aTextObject; break;
    case 16: o = new aScrollTextObject; break;
    case 17: o = new aTransparentTextObject; break;
    case 18: o = new aChatInput; break;
    case 19: o = new aChatWindow; break;
    case 20: o = new aListBox; break;
    case 21: o = new aComboBox; break;
    case 22: o = new aFloatHelp; break;
    case 23: o = new aEmptyTitleWindow; break;
    case 24: o = new aMessageBox; break;
    case 25: o = new DebuggerWindow; break;
    case 26: {
      auto* t = new ScrollingTextWindow;
      t->init();
      o = t;
      break;
    }
    case 29: o = new aStartupWindow; break;
    case 31: o = new viewWindow; break;
    case 32: o = new aMainWindow; break;
    default: o = new aObject; break;
  }
  if (kind == 5) o->parent = events.screenWindow;
  // The message box's init takes only its text (made in the middle of the screen); the main window's none (the
  // screen's size).
  const int32_t result = kind == 24   ? static_cast<aMessageBox*>(o)->init(name ? name : "")
                         : kind == 32 ? static_cast<aMainWindow*>(o)->init()
                                      : o->init(x, y, w, h, name);
  if (!loose) events.screenWindow->addChild(o);
  if (logged) o->setEventRoutine(wgLogEvent);
  wgMade.push_back(o);
  return result;
}

// The kth object made (null: let go).
PROBE aObject* probe_wg_made_object(int32_t k) { return wgMade[size_t(k)]; }

// The kth object made let go of (the original's code deleted it, or the test did).
PROBE void probe_wg_forget(int32_t k) { wgMade[size_t(k)] = nullptr; }

// The list found again: the screen and what it holds, then each object made (still there) and what it holds. How
// many.
PROBE int32_t probe_wg_walk() {
  wgObjects.resize(1);
  wgPointers(wgObjects[0]);
  for (aObject* o : wgMade) wgFindAt(o);
  return int32_t(wgObjects.size());
}

// The kth object made: its index in the list (-1 let go, -2 not listed).
PROBE int32_t probe_wg_made(int32_t k) { return wgIndex(wgMade[size_t(k)]); }

// Object i: its class, aObject's fields (test_gui.py's), its routines, port size, children, then its class's.
PROBE int32_t probe_wg_state(int32_t i, int32_t* out) {
  aObject* o = wgObjects[size_t(i)];
  std::vector<int32_t> v;
  v.push_back(wgClass(o));
  const PANE* f = o->frameValue;
  v.insert(v.end(), {o->gridSnap, f ? 1 : 0, f ? f->x0 : 0, f ? f->y0 : 0, f ? f->x1 : 0, f ? f->y1 : 0});
  v.insert(v.end(), {o->widthValue, o->heightValue, o->xValue, o->yValue, o->depthValue, o->stateValue, o->showing,
                     o->hidden, o->slide, o->transparent, o->numChildren, wgIndex(o->parent), o->dragX, o->dragY,
                     o->draggingValue, o->animating, o->backColorValue, o->backgroundPort ? 1 : 0});
  v.insert(v.end(), {wgRoutine(reinterpret_cast<const void*>(o->paintRoutine)),
                     wgRoutine(reinterpret_cast<const void*>(o->eventRoutine))});
  wgPort(v, o->portValue);
  if (o->backgroundPort) wgPort(v, o->backgroundPort);
  for (int32_t k = 0; k < std::min(std::max(o->numChildren, 0), 255); ++k) v.push_back(wgIndex(o->childList[k]));
  if (auto* b = dynamic_cast<aButton*>(o)) {
    wgPort(v, b->upPort);
    wgPort(v, b->downPort);
    wgPort(v, b->grayPort);
    wgCallback(v, b->leftCallback);
    wgCallback(v, b->rightCallbackValue);
    v.insert(v.end(), {b->disabled, b->framed});
    if (auto* t = dynamic_cast<aToolButton*>(o)) v.push_back(t->pushed);
  }
  if (auto* s = dynamic_cast<aSpinner*>(o)) v.insert(v.end(), {wgIndex(s->upButton), wgIndex(s->downButton)});
  if (auto* s = dynamic_cast<aScrollButton*>(o)) v.push_back(s->message);
  if (auto* s = dynamic_cast<aScrollArea*>(o)) v.push_back(s->message);
  if (auto* s = dynamic_cast<aScrollBar*>(o))
    v.insert(v.end(), {s->scrollMax, s->scrollPos, wgIndex(s->upButton), wgIndex(s->downButton),
                       wgIndex(s->areaAbove), wgIndex(s->areaBelow), wgIndex(s->tab)});
  if (auto* t = dynamic_cast<aTitleBar*>(o)) {
    v.insert(v.end(), {wgFont(t->font), wgIndex(t->closeButton), wgIndex(t->zoomButton1), wgIndex(t->zoomButton2),
                       wgIndex(t->swoopyButton)});
    for (size_t k = 0; k < sizeof(t->title) && t->title[k]; ++k) v.push_back(uint8_t(t->title[k]));
  }
  if (auto* w = dynamic_cast<aTitleWindow*>(o))
    v.insert(v.end(), {wgIndex(w->leftBar), wgIndex(w->bottomBar), wgIndex(w->rightBar), wgIndex(w->resizeButton),
                       wgIndex(w->titleBar)});
  if (auto* m = dynamic_cast<aMenu*>(o)) {
    v.insert(v.end(), {m->rightAlign, m->count, m->selected, m->hasLetters, wgFont(m->font), m->itemHeight,
                       m->shownOnce});
    for (int32_t k = 0; k < 25; ++k) {
      v.insert(v.end(), {uint8_t(m->letters[k]), m->itemData[k]});
      wgCallback(v, m->callbacks[k]);
    }
    for (int32_t k = 0; k < 1000; ++k) v.push_back(m->items ? uint8_t(m->items[k]) : -1);
  }
  auto bar = [&v](int32_t count, int32_t maxLength, int32_t horizontal, int32_t bw, int32_t bh, auto* buttons) {
    v.insert(v.end(), {count, maxLength, horizontal, bw, bh});
    for (int32_t k = 0; k < 25; ++k) v.push_back(wgIndex(buttons[k]));
  };
  if (auto* t = dynamic_cast<aToolBar*>(o)) bar(t->count, t->maxLength, t->horizontal, t->buttonW, t->buttonH, t->buttons);
  if (auto* t = dynamic_cast<aWindowBar*>(o))
    bar(t->count, t->maxLength, t->horizontal, t->buttonW, t->buttonH, t->buttons);
  // MC1-65's.
  auto bytes = [&v](const void* p, size_t n) {
    for (size_t k = 0; k < n; ++k) v.push_back(static_cast<const uint8_t*>(p)[k]);
  };
  if (auto* t = dynamic_cast<aTextObject*>(o)) {
    v.push_back(wgFont(t->font));
    bytes(t->text, sizeof t->text);
    v.insert(v.end(), {t->pad5af, t->length, t->disabled});
  }
  if (auto* t = dynamic_cast<aScrollTextObject*>(o)) {
    v.push_back(t->firstPixel);
    bytes(t->highlightColor, 4);
    v.insert(v.end(), std::begin(t->highlightLine), std::end(t->highlightLine));
    if (t->textBuffer)
      bytes(t->textBuffer, 0x1000);
    else
      v.push_back(-1);
    v.insert(v.end(), {wgIndex(t->tab), t->lines, t->textLength, t->unused4d4, t->unused4d8, t->failed, t->tabColumn,
                       t->fontSize});
  }
  if (auto* t = dynamic_cast<aTransparentTextObject*>(o)) {
    bytes(t->text, sizeof t->text);
    v.insert(v.end(), {t->length, t->color});
  }
  if (auto* t = dynamic_cast<aChatInput*>(o)) {
    v.push_back(wgIndex(t->teamButton));
    bytes(t->text, sizeof t->text);
    v.insert(v.end(), {t->length, t->cursorX, t->cursorY, t->cursorOff, wgFont(t->font)});
  }
  if (auto* t = dynamic_cast<aChatWindow*>(o)) v.push_back(wgIndex(t->input));
  if (auto* t = dynamic_cast<aListBox*>(o)) {
    v.insert(v.end(), {t->count, t->selected, t->highlighted, t->top});
    if (t->items)
      bytes(t->items, 4000);
    else
      v.push_back(-1);
    v.insert(v.end(), {wgFont(t->font), wgIndex(t->scrollBar), t->itemHeight, t->scrollActive});
  }
  if (auto* t = dynamic_cast<aComboBox*>(o)) v.insert(v.end(), {wgIndex(t->text), wgIndex(t->list), wgIndex(t->button)});
  if (auto* t = dynamic_cast<aFloatHelp*>(o)) {
    bytes(t->text, sizeof t->text);
    v.insert(v.end(), {!t->object ? 0 : t->object == wgThing ? 1 : 2, t->color});
  }
  if (auto* t = dynamic_cast<aEmptyTitleWindow*>(o))
    v.insert(v.end(), {wgIndex(t->panes[0]), wgIndex(t->panes[1]), t->tiled, t->activePane, t->vertical,
                       wgIndex(t->leftBar), wgIndex(t->bottomBar), wgIndex(t->rightBar), wgIndex(t->resizeArea),
                       wgIndex(t->titleBar)});
  if (auto* t = dynamic_cast<aMessageBox*>(o)) v.push_back(wgIndex(t->button));
  if (dynamic_cast<DebuggerWindow*>(o)) v.insert(v.end(), {wgIndex(ABLDebuggerOut), wgIndex(ABLDebuggerIn)});
  if (auto* t = dynamic_cast<ScrollingTextWindow*>(o)) v.insert(v.end(), {t->cols, t->rows});
  // MC1-74's: an lObject's ports (each: its size, pane and window; which of them are the same), a scroll pane's
  // fields and the drag's globals.
  if (auto* l = dynamic_cast<lObject*>(o)) {
    lpPort(v, l->lportValue);
    // A scroll pane's (its first content) may be deleted since (setDisplayPort, and its block made another port's):
    // only whether there is one.
    if (dynamic_cast<ScrollPane*>(o))
      v.push_back(l->displayPort != nullptr);
    else
      lpPort(v, l->displayPort);
    lpPort(v, l->lbackground);
    v.insert(v.end(), {l->field4b8, !dynamic_cast<ScrollPane*>(o) && l->lportValue && l->lportValue == l->displayPort});
  }
  // MC1-230's.
  if (auto* b = dynamic_cast<lButton*>(o)) {
    lpPort(v, b->upPicture);
    lpPort(v, b->downPicture);
    lpPort(v, b->grayPicture);
    lpPort(v, b->overPicture);
    wgCallback(v, b->callbackValue);
    v.insert(v.end(), {b->pressed, b->disabled, b->over, int32_t(b->clickSound), int32_t(b->enterSound)});
  }
  if (auto* t = dynamic_cast<lTextObject*>(o)) {
    v.insert(v.end(), {t->bufferSize, t->length, t->cursor, t->cursorX, t->type, t->blink, wgFont(t->font),
                       t->clearOnFocus});
    for (const char* buffer : {t->buffer, t->original}) {
      if (buffer)
        for (int32_t k = 0; k < t->bufferSize; ++k) v.push_back(uint8_t(buffer[k]));
      else
        v.push_back(-1);
    }
  }
  if (auto* t = dynamic_cast<lScrollTextObject*>(o)) {
    v.push_back(t->firstPixel);
    for (uint8_t c : t->highlightColor) v.push_back(c);
    v.insert(v.end(), std::begin(t->highlightLine), std::end(t->highlightLine));
    if (t->textBuffer)
      for (int32_t k = 0; k < 0x1000; ++k) v.push_back(uint8_t(t->textBuffer[k]));
    else
      v.push_back(-1);
    v.insert(v.end(), {wgIndex(t->tab), t->lines, t->textLength, t->scrolling, t->tabColumn, t->fontSize});
  }
  if (auto* t = dynamic_cast<GameList*>(o)) {
    v.insert(v.end(), {t->numGames, t->selected});
    for (int32_t k = 0; k < 64; ++k)
      for (uint32_t word : t->guids[k]) v.push_back(int32_t(word));
    for (uint32_t word : t->selectedGuid) v.push_back(int32_t(word));
    v.push_back(nextDeletedSession);
  }
  if (auto* t = dynamic_cast<lSlider*>(o)) {
    v.insert(v.end(), {t->minValue, t->maxValue, t->currentValue});
    lpPort(v, t->thumb);
  }
  // MC1-231's.
  auto dlgRoutine = [](const void* f) { return f == nullptr ? 0 : f == reinterpret_cast<const void*>(&dlgLogCallback1) ? 1 : f == reinterpret_cast<const void*>(&dlgLogCallback2) ? 2 : 99; };
  auto dlgText = [&v](const char* t) {
    if (!t) {
      v.push_back(-1);
      return;
    }
    for (; *t; ++t) v.push_back(uint8_t(*t));
    v.push_back(-2);
  };
  if (auto* t = dynamic_cast<LogDialogBox*>(o)) {
    v.insert(v.end(), {t->twoButton, t->spinner, t->field4c4, dlgRoutine(reinterpret_cast<const void*>(t->callbackRoutine)), t->redraw});
    lpPort(v, t->overlay);
    lpPort(v, t->backdrop);
  }
  if (auto* t = dynamic_cast<PurchaseDlg*>(o)) {
    v.insert(v.end(), {t->maxAmount, t->type, t->amount, dlgRoutine(reinterpret_cast<const void*>(t->purchaseCallback)), t->price, purchaseUp, ResourcePoints});
    dlgText(t->title);
    dlgText(t->text);
  }
  if (auto* t = dynamic_cast<ReusableDialog*>(o)) {
    v.insert(v.end(), {t->twoButton, t->middleRows, dlgRoutine(reinterpret_cast<const void*>(t->callbackRoutine)), t->timeout, t->timeoutResult,
                       t->keepCallback, wgIndex(t->button1), wgIndex(t->button2)});
    dlgText(t->text);
    lpPort(v, t->top);
    lpPort(v, t->middle);
    lpPort(v, t->bottom);
  }
  if (auto* t = dynamic_cast<RefitDialog*>(o)) v.insert(v.end(), {t->lineCount, t->drawn});
  if (auto* t = dynamic_cast<lDialogButton*>(o)) v.insert(v.end(), {t->held, t->result});
  if (auto* t = dynamic_cast<ScrollPane*>(o)) {
    v.insert(v.end(), {t->sliderHeight, t->sliderTop, t->sliderMaxTop, t->sliderPixels != nullptr,
                       int32_t(t->sliderBytes)});
    bytes(t->field4d0, sizeof t->field4d0);
    v.insert(v.end(), {t->childOffset, t->field4e8, t->barPixels != nullptr});
    lpPort(v, t->backPort);
    lpPort(v, t->fullPort);
    lpPort(v, t->barPort);
    int32_t f[3];
    std::memcpy(&f[0], &t->scale, 4);
    std::memcpy(&f[1], &t->maxScroll, 4);
    std::memcpy(&f[2], &t->scrollPos, 4);
    v.insert(v.end(), std::begin(f), std::end(f));
    v.insert(v.end(), {t->lportValue == t->fullPort, scrollPaneDrag.lastY, scrollPaneDrag.draggingThumb, scrollPaneDrag.arrowHeld});
  }
  // MC1-232's: the file list and the generic screen.
  if (auto* t = dynamic_cast<FileScrollPane*>(o)) {
    v.insert(v.end(), {t->selected, t->multiplayer, t->count, t->savePane, t->lineHeight, wgIndex(t->nameEdit),
                       t->names != nullptr, t->operations != nullptr, t->missions != nullptr, t->points != nullptr,
                       t->namesBlock != nullptr});
    lpPort(v, t->topArrow);
    lpPort(v, t->bottomArrow);
    for (lObject* h : {t->header1, t->header2, t->header3}) {
      v.push_back(h != nullptr);
      if (h) {
        lpPort(v, h->lportValue);
        v.insert(v.end(), {h->x(), h->y(), h->width(), h->height()});
      }
    }
    dlgText(t->directory);
    for (int32_t k = 0; t->names && k < t->count; ++k) {
      dlgText(t->names[k]);
      if (t->multiplayer == 0 && t->operations && t->missions && t->points)
        v.insert(v.end(), {t->operations[k], t->missions[k], t->points[k]});
    }
  }
  if (auto* t = dynamic_cast<GenericScreen*>(o)) {
    v.insert(v.end(), {t->numElements, t->field4c4, wgIndex(t->filePane), wgIndex(t->actionButton),
                       wgIndex(t->deleteButton), wgIndex(t->cancelButton), t->palette != nullptr,
                       t->elements != nullptr, t->elementsBlock != nullptr});
    if (t->palette)
      for (int32_t k = 0; k < 0x300; ++k) v.push_back(t->palette[k]);
    for (int32_t k = 0; t->elements && k < t->numElements; ++k) v.push_back(wgIndex(t->elements[k]));
  }
  // MC1-233's: the chat window's parts and the strip's picture.
  if (auto* t = dynamic_cast<LogChatWindow*>(o)) {
    v.insert(v.end(), {wgIndex(t->scroll), wgIndex(t->input), t->field4c8, t->scrollback, t->input ? uint8_t(t->input->text[0]) : -1});
    lpPort(v, t->strip);
  }
  // MC1-233's: the splash screen's blocks and the shared background port.
  if (auto* t = dynamic_cast<MCSplashScreen*>(o)) {
    v.insert(v.end(), {t->blockCount, t->blocks != nullptr, t->blocksBlock != nullptr, MCSplashScreen::instanceCount,
                       MCSplashScreen::genericPort != nullptr});
    lpPort(v, MCSplashScreen::genericPort);
    dlgText(MCSplashScreen::genericPortFileName);
    for (int32_t k = 0; t->blocks && k < t->blockCount; ++k) {
      v.push_back(t->blocks[k] != nullptr);
      for (int32_t m = 0; t->blocks[k] && m < t->numElements; ++m) v.push_back(t->blocks[k][m]);
    }
  }
  // MC1-82's: the ticker's text (all 256 bytes), its fields and ports, and whether the logistics screens point at it.
  if (auto* t = dynamic_cast<Ticker*>(o)) {
    bytes(t->text, sizeof t->text);
    v.insert(v.end(), {t->scroll, wgFont(t->font)});
    lpPort(v, t->backPane);
    lpPort(v, t->textPort);
    lpPort(v, t->stripPort);
    v.insert(v.end(), {t->stripX, t->stripY, t->textWidth, t->maxWidth, logisticsTicker == t});
  }
  if (auto* t = dynamic_cast<aStartupWindow*>(o))
    v.insert(v.end(), {t->bunkerShapes != nullptr, t->uplinkShapes != nullptr, t->staticShapes != nullptr, t->step,
                       t->field4bc, t->pen, t->satellite});
  // MC1-97's: a view window's drag box (the bits), camera, field58 and inMainHolder; the main window's holder fields,
  // clock and clockTime (the bits) and field58. lastEvent: probe_cw_event.
  auto fbits = [](float f) {
    int32_t b;
    std::memcpy(&b, &f, 4);
    return b;
  };
  if (auto* t = dynamic_cast<viewWindow*>(o))
    v.insert(v.end(), {fbits(t->boxFrom.x), fbits(t->boxFrom.y), fbits(t->boxTo.x), fbits(t->boxTo.y), cwCam(t->camera),
                       t->field58, t->inMainHolder});
  if (auto* t = dynamic_cast<aMainWindow*>(o))
    v.insert(v.end(), {wgIndex(t->panes[0]), wgIndex(t->panes[1]), t->tiled, t->activePane, t->vertical,
                       wgIndex(t->clock), fbits(t->clockTime), t->field58});
  // MC1-207's: the buttons, the video window and the map, and (wgDeep) every picture's pixels.
  if (auto* t = dynamic_cast<ArtilleryButton*>(o)) {
    bytes(t->text(), 0x34);
    v.insert(v.end(), {t->armed, t->grabbed});
  }
  if (auto* t = dynamic_cast<ToolPalButton*>(o)) {
    v.push_back(t->order);
    bytes(t->name, sizeof t->name);
  }
  if (auto* t = dynamic_cast<VideoWindow*>(o))
    v.insert(v.end(), {t->star != nullptr, fbits(t->pilotX), fbits(t->pilotY), fbits(t->anchorX), fbits(t->anchorY),
                       fbits(t->shownAt), t->blink});
  if (wgDeep) {
    v.push_back(wgHash(o->portValue));
    v.push_back(wgHash(o->backgroundPort));
    if (auto* b = dynamic_cast<aButton*>(o)) v.insert(v.end(), {wgHash(b->upPort), wgHash(b->downPort), wgHash(b->grayPort)});
  }
  if (auto* m = dynamic_cast<TacticalMap*>(o)) {
    for (int32_t word : m->field4ac) v.push_back(word);
    v.insert(v.end(), {m->mapRect.left, m->mapRect.top, m->mapRect.right, m->mapRect.bottom, fbits(m->scale),
                       m->field510, fbits(m->baseScale), m->zoom, m->field51c, m->scrollX, m->scrollY, m->field528[0],
                       m->field528[1], m->field530, m->mapWidth, m->mapHeight, m->field53c, m->field540, m->field544,
                       m->field548, m->field54c, m->field550, m->field554, m->field558});
    for (aPort* port : {m->port55c, m->mapPort, m->port564, m->port568, m->port56c, m->port570}) {
      wgPort(v, port);
      v.push_back(wgHash(port));
    }
    for (aPort* port : m->ports574) wgPort(v, port);
    for (aObject* child : {m->object584, m->object588, m->object58c, static_cast<aObject*>(m->text), m->object740,
                           static_cast<aObject*>(m->videoWindow), m->object75c, m->object798, m->object79c,
                           m->object7ac, m->object7b0, m->object7b4, m->object7b8,
                           static_cast<aObject*>(m->chatWindow), static_cast<aObject*>(m->zoomInButton),
                           static_cast<aObject*>(m->zoomOutButton)})
      v.push_back(wgIndex(child));
    for (ArtilleryButton* b : m->artilleryButtons) v.push_back(wgIndex(b));
    for (aObject* b : m->palButtons) v.push_back(wgIndex(b));
    for (aButton* b : m->scrollButtons) v.push_back(wgIndex(b));
    for (aObject* b : m->objects7a0) v.push_back(wgIndex(b));
    v.insert(v.end(), {m->shown != nullptr, m->window594 ? m->window594->x_max : -9, m->window594 ? m->window594->y_max : -9,
                       m->field590, m->field598, m->field59c, m->field5a0, m->field5a4, m->numSalvage});
    for (GameObject* g : m->salvage) v.push_back(g != nullptr);
    v.insert(v.end(), {m->field7c0, m->field7c4, m->field7c8, m->heapBlock7cc != nullptr, m->field7ec, fbits(m->field7f0),
                       m->helpText != nullptr, m->field7f8, m->calling, m->dataDisplayMode, m->field804, m->inside,
                       m->field80c, m->field810});
    for (int32_t word : m->field814) v.push_back(word);
    for (const char* const* list : {typeString, statusString}) {
      const int32_t count = list == typeString ? 5 : 4;
      for (int32_t k = 0; k < count; ++k) {
        const char* text = list[k];
        v.push_back(text ? int32_t(std::strlen(text)) : -1);
        if (text) bytes(text, std::strlen(text) + 1);
      }
    }
    v.insert(v.end(), {fbits(tacMapCenter.x), fbits(tacMapCenter.y), fbits(tacMapCenter.z)});
  }
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// Object i's port's pixels (the screen's for -1); how many.
PROBE int32_t probe_wg_pixels(int32_t i, uint8_t* out) {
  if (i < 0) {
    std::memcpy(out, wgScreen.data(), wgScreen.size());
    return int32_t(wgScreen.size());
  }
  aPort* port = wgObjects[size_t(i)]->portValue;
  if (!port || !port->bits()) return 0;
  const size_t n = size_t(port->width()) * size_t(port->height());
  std::memcpy(out, port->bits(), n);
  return int32_t(n);
}

// The application: the object with the mouse, its callbacks (by exec id), and the timers (object, id, interval,
// last, event, param, by the clock); then the log since the last call. How many.
PROBE int32_t probe_wg_app(int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  aSystem* a = application;
  v.insert(v.end(), {wgIndex(a->grabbedObjectValue), a->numCallbacks});
  for (int32_t k = 0; k < a->numCallbacks; ++k) v.push_back(a->callbacks[k] ? wgExec(a->callbacks[k]->execRoutine) : -1);
  aTimerManager* m = a->timerManager;
  v.push_back(m->count);
  for (int32_t k = 0; k < std::min(m->count, 99); ++k) {
    const aTimer* t = m->timers[k];
    v.insert(v.end(), {wgIndex(t->object), t->id, int32_t(t->interval), int32_t(t->last), t->eventType, t->param,
                       t->scenarioTimed});
  }
  v.push_back(int32_t(wgLog.size()));
  v.insert(v.end(), wgLog.begin(), wgLog.end());
  wgLog.clear();
  if (int32_t(v.size()) <= room) std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// One call on object i (test_widgets.py's OPS); its result. `text` is the call's string (AddItem may change it).
SMUTI wgSmutiObject;  // the system's (aSystem +0x7d4), on its own
PROBE int32_t probe_wg_op(int32_t op, int32_t i, int32_t a, int32_t b, int32_t c, int32_t d, int32_t e, char* text) {
  aObject* o = i >= 0 ? wgObjects[size_t(i)] : nullptr;
  auto obj = [](int32_t k) -> aObject* { return k < 0 ? nullptr : wgObjects[size_t(k)]; };
  auto* button = dynamic_cast<aButton*>(o);
  auto* scroll = dynamic_cast<aScrollBar*>(o);
  auto* bar = dynamic_cast<aTitleBar*>(o);
  auto* window = dynamic_cast<aTitleWindow*>(o);
  auto* menu = dynamic_cast<aMenu*>(o);
  auto* tools = dynamic_cast<aToolBar*>(o);
  auto* windows = dynamic_cast<aWindowBar*>(o);
  switch (op) {
    case 0: {
      aEvent ev;
      ev.clear();
      ev.type = a;
      ev.x = b;
      ev.y = c;
      ev.wParam = uint32_t(d);
      ev.lParam = e;
      wgSent = &ev;
      o->handleEvent(&ev);
      wgSent = nullptr;
      return 0;
    }
    case 1: o->draw(); return 0;
    case 2: o->moveTo(a, b, c); return 0;
    case 3: o->resize(a, b); return 0;
    case 4: o->ShowGUIWindow(a); return 0;
    case 5: button->setUpPicture(a); return 0;
    case 6: button->setDownPicture(a); return 0;
    case 7: button->setGrayPicture(a); return 0;
    case 8: button->disabled = a; return 0;
    case 9: button->framed = a; return 0;
    case 10: scroll->SetScrollMax(int16_t(a)); return 0;
    case 11: scroll->SetScrollPos(int16_t(a)); return 0;
    case 12: scroll->ResizeAreas(); return 0;
    case 13: bar->setTitle(text); return 0;
    case 14: bar->showCloseButton(a); return 0;
    case 15: bar->showZoomButton(a); return 0;
    case 16: bar->showZoomButtons(a); return 0;
    case 17: bar->showSwoopyButton(a); return 0;
    case 18: return bar->ResizeOK(a);
    case 19: bar->SetZoomCallbacks(); return 0;
    case 20: window->setTitle(text); return 0;
    case 21: return menu->AddItem(text);
    case 22: return menu->RemoveItem(static_cast<const char*>(text));
    case 23: return menu->RemoveItem(int16_t(a));
    case 24: return menu->AddSeparator();
    case 25: menu->SetCallback(int16_t(a), b ? wgLogCallback1 : wgLogCallback0); return 0;
    case 26: menu->SetMessage(int16_t(a), obj(b), c); return 0;
    case 27: return menu->ChangeItemString(int16_t(a), text);
    case 28: menu->KeepOnScreen(); return 0;
    case 29: menu->SetItemData(int16_t(a), b); return 0;
    case 30: return menu->GetItemData(int16_t(a));
    case 31: menu->SetItemLetter(int16_t(a), char(b)); return 0;
    case 32: return int8_t(menu->GetItemLetter(int16_t(a)));
    case 33: menu->ResizeMenu(); return 0;
    case 34: return tools->AddButton(static_cast<aToolButton*>(obj(a)));
    case 35: return tools->RemoveButton(a);
    case 36: return wgIndex(tools->GetButton(a));
    case 37: return tools->IsPushed(a);
    case 38: tools->SetHorizontal(a); return 0;
    case 39: tools->SetMaxLength(int16_t(a)); return 0;
    case 40: tools->PlaceButtons(); return 0;
    case 41: tools->SetButtonSize(a, b); return 0;
    case 42: return windows->InsertButton(static_cast<aButton*>(obj(a)), b);
    case 43: return windows->AddButton(static_cast<aButton*>(obj(a)));
    case 44: return windows->RemoveButton(a);
    case 45: return wgIndex(windows->GetButton(a));
    case 46: windows->SetHorizontal(a); return 0;
    case 47: windows->SetMaxLength(int16_t(a)); return 0;
    case 48: windows->PlaceButtons(); return 0;
    case 49: windows->SetButtonSize(a, b); return 0;
    case 50: TimerCallback(); return 0;
    case 51: button->callback()->setMessage(obj(a), b); return 0;
    case 52: button->rightCallback()->setMessage(obj(a), b); return 0;
    case 53: application->scrollLeft = a, application->scrollTop = b, application->scrollRight = c,
             application->scrollBottom = d;
             return 0;
    case 54: application->release(); return 0;
    case 55: button->setUpPicture(static_cast<const char*>(text)); return 0;
    case 56: button->setDownPicture(static_cast<const char*>(text)); return 0;
    case 57: button->setGrayPicture(static_cast<const char*>(text)); return 0;
    case 58: {  // which of its pictures a getter gives
      aPort* got = a == 0 ? button->getUpPicture() : a == 1 ? button->getDownPicture() : button->getGrayPicture();
      if (!got) return 0;
      return got == button->upPort ? 1 : got == button->downPort ? 2 : got == button->grayPort ? 3 : 9;
    }
    case 59: o->display(); return 0;
    case 60:  // a paint routine given (one of the ids 1..12), then drawn
      o->setPaintRoutine(reinterpret_cast<void (*)(aObject*)>(const_cast<void*>(wgRoutines[a - 1])));
      o->draw();
      return 0;
    // MC1-65's (test_widget_boxes.py's OPS).
    case 61: static_cast<aTextObject*>(o)->setText(text); return 0;
    case 62: static_cast<aScrollTextObject*>(o)->Print(text, uint8_t(a)); return 0;
    case 63: static_cast<aScrollTextObject*>(o)->Print(nullptr, uint8_t(a)); return 0;
    case 64: static_cast<aScrollTextObject*>(o)->PrintWrapped(text, uint8_t(a), b); return 0;
    case 65: static_cast<aScrollTextObject*>(o)->Clear(); return 0;
    case 66: static_cast<aScrollTextObject*>(o)->ResetPortSize(); return 0;
    case 67: static_cast<aScrollTextObject*>(o)->CalcFirstPixel(a); return 0;
    case 68: static_cast<aScrollTextObject*>(o)->PositionScrollTab(); return 0;
    case 69: static_cast<aScrollTextObject*>(o)->ReceiveClick(a, b); return 0;
    case 70: static_cast<aScrollTextObject*>(o)->fontSize = a; return 0;
    case 71: {
      auto* t = static_cast<aScrollTextObject*>(o);
      t->highlightColor[a] = uint8_t(b);
      t->highlightLine[a] = c;
      return 0;
    }
    case 72: static_cast<aTransparentTextObject*>(o)->setText(text); return 0;
    case 73: static_cast<aTransparentTextObject*>(o)->setText(nullptr); return 0;
    case 74: return static_cast<aChatInput*>(o)->drawAndCheck(a);
    case 75: static_cast<aChatInput*>(o)->setCursorPos(a); return 0;
    case 76: {  // a network message: 8 bytes, the flag (to all), the text
      std::vector<uint8_t> m(9 + std::strlen(text) + 1, 0);
      m[8] = uint8_t(b);
      std::memcpy(m.data() + 9, text, std::strlen(text) + 1);
      static_cast<aChatWindow*>(o)->handleNetworkMessage(uint32_t(a), m.data());
      return 0;
    }
    case 77: static_cast<aChatWindow*>(o)->processChatString(uint32_t(a), text, b); return 0;
    case 78: return static_cast<aListBox*>(o)->AddItem(text);
    case 79: return static_cast<aListBox*>(o)->ChangeItemString(int16_t(a), text);
    case 80: return static_cast<aListBox*>(o)->SelectItem(int16_t(a));
    case 81: return static_cast<aListBox*>(o)->ActivateScrollbar();
    case 82: {  // where in the lines the string is (-1 none)
      auto* l = static_cast<aListBox*>(o);
      const char* got = l->GetItemString(int16_t(a));
      return got ? int32_t(got - l->items) : -1;
    }
    case 83: return static_cast<aComboBox*>(o)->ChangeItemString(int16_t(a), text);
    case 84: return static_cast<aComboBox*>(o)->SelectItem(int16_t(a));
    case 85: static_cast<aFloatHelp*>(o)->SetHelpText(text); return 0;
    case 86: static_cast<aFloatHelp*>(o)->tossBitmaps(); return 0;
    case 87: static_cast<aFloatHelp*>(o)->color = uint8_t(a); return 0;
    case 88: static_cast<aFloatHelp*>(o)->object = a ? wgThing : nullptr; return 0;
    case 89: static_cast<aHolderObject*>(o)->SetTiled(a); return 0;
    case 90: return static_cast<aHolderObject*>(o)->GetTiled();
    case 91: static_cast<aHolderObject*>(o)->Retile(); return 0;
    case 92: static_cast<aHolderObject*>(o)->SetVertical(a); return 0;
    case 93: return static_cast<aHolderObject*>(o)->GetVertical();
    case 94: static_cast<aHolderObject*>(o)->AddPane(obj(a)); return 0;
    case 95: static_cast<aHolderObject*>(o)->RemovePane(obj(a)); return 0;
    case 96: return wgIndex(static_cast<aHolderObject*>(o)->GetPane(int8_t(a)));
    case 97: return wgIndex(static_cast<aHolderObject*>(o)->GetActivePane());
    case 98: return wgIndex(static_cast<aHolderObject*>(o)->GetInactivePane());
    case 100: return static_cast<aHolderObject*>(o)->GetActivePaneNumber();
    case 101: static_cast<aHolderObject*>(o)->SetActivePane(obj(a)); return 0;
    case 102: static_cast<aHolderObject*>(o)->SetActivePaneNumber(int8_t(a)); return 0;
    case 103: static_cast<aEmptyTitleWindow*>(o)->setTitle(text); return 0;
    case 104: o->setBackColor(a); return 0;
    case 105: static_cast<ScrollingTextWindow*>(o)->print(text); return 0;
    case 106:  // a global the widgets read
      switch (a) {
        case 0: events.scenario = b ? reinterpret_cast<Scenario*>(&wgDummy) : nullptr; break;
        case 1: events.EventsToMissionResultsScreen = b; break;
        case 2: events.gameAsked = b; break;
        case 3: events.MPlayer = b ? static_cast<void*>(&testMultiPlayer()) : nullptr; break;
        case 4: events.FirstReturn = b; break;
        case 5: events.gamePaused = b; break;
        case 6: only45Pixel = b; break;
        default: events.turn = b; break;
      }
      return 0;
    case 107: events.versionDialog = o; DestroyVersion(); return 0;
    case 108: {  // a key: its type, the key, alt, ctrl and shift (a byte each), the scan code, wParam
      aEvent ev;
      ev.clear();
      ev.type = a;
      ev.key = uint8_t(b);
      ev.alt = uint8_t(c), ev.ctrl = uint8_t(c >> 8), ev.shift = uint8_t(c >> 16);
      ev.scanCode = int16_t(d);
      ev.wParam = uint32_t(e);
      wgSent = &ev;
      o->handleEvent(&ev);
      wgSent = nullptr;
      return 0;
    }
    case 109:  // the help tip's object: its class, the turn it's seen, its place, its picture's bottom (none: -9999)
      wgThing->objectClass = a;
      wgThing->visible = b;
      wgThing->pos = {float(c), float(d)};
      wgThing->hasLook = e != -9999;
      wgLook->lowerRightY = float(e);
      return 0;
    case 110: static_cast<aTextObject*>(o)->disabled = a; return 0;
    // MC1-74's (test_logistics_panes.py's).
    case 111: o->addChild(obj(a)); return 0;
    case 112: static_cast<lObject*>(o)->FillBox(int16_t(a), int16_t(b), int16_t(c), int16_t(d), uint8_t(e)); return 0;
    case 113: return o->setBackground(static_cast<const char*>(text));
    case 114: {
      float f;
      std::memcpy(&f, &a, 4);
      static_cast<ScrollPane*>(o)->setScrollPos(f);
      return 0;
    }
    case 115: static_cast<ScrollPane*>(o)->setSliderPos(a); return 0;
    case 116: {  // a new content port: none (a 0), a picture (a 1, the text its name), or d by e (a 2)
      lPort* port = nullptr;
      if (a != 0) {
        port = new lPort;
        if (a == 1)
          port->init(static_cast<const char*>(text));
        else
          port->init(d, e, -1);
      }
      static_cast<ScrollPane*>(o)->setDisplayPort(port, b, c);
      return 0;
    }
    case 117: return static_cast<ScrollPane*>(o)->getScrollOffset();
    case 118: return static_cast<ScrollPane*>(o)->getScrollBottom();
    case 119: static_cast<ScrollPane*>(o)->setChildren(); return 0;
    case 120: static_cast<ScrollPane*>(o)->eraseSlider(); return 0;
    case 121: static_cast<ScrollPane*>(o)->setUpSlider(); return 0;
    case 122: {  // which port lport() gives: 0 none, 1 its own (+0x4ac), 2 the content (+0x4f4)
      auto* l = static_cast<lObject*>(o);
      lPort* got = dynamic_cast<ScrollPane*>(o) ? static_cast<ScrollPane*>(o)->lport() : l->lport();
      return !got ? 0 : got == l->lportValue ? 1 : 2;
    }
    // MC1-69's, the start-up animation's own.
    case 123: return static_cast<aStartupWindow*>(o)->setup();
    case 124: o->setState(a); return 0;
    case 125: static_cast<aStartupWindow*>(o)->doStatic(); return 0;
    case 126: static_cast<aStartupWindow*>(o)->endStatic(); return 0;
    // MC1-82's, the ticker's (test_ticker.py's).
    case 127: static_cast<Ticker*>(o)->setString(a ? nullptr : text); return 0;
    case 128: static_cast<Ticker*>(o)->setPos(a, b); return 0;
    case 129: static_cast<Ticker*>(o)->setMaxWidth(a); return 0;
    case 130: {  // a new port b by c wiped to d set as the one it draws into (kept: tkPorts)
      lPort* port = new lPort;
      port->init(b, c, -1);
      VFX_pane_wipe(port->frame(), d);
      tkPorts.push_back(port);
      static_cast<Ticker*>(o)->setPort(port);
      return 0;
    }
    case 131: {  // a background: a new port b by c wiped to d (a 0), or a picture (a 1, the text its name); deleted
      lPort* port = new lPort;
      if (a == 1)
        port->init(static_cast<const char*>(text));
      else {
        port->init(b, c, -1);
        VFX_pane_wipe(port->frame(), d);
      }
      static_cast<Ticker*>(o)->setBackPane(port);
      delete port;
      return 0;
    }
    case 132: static_cast<Ticker*>(o)->setFont(a < 0 ? nullptr : &wgFonts[a]); return 0;
    case 133: {  // the ports op 130 made deleted
      for (lPort* port : tkPorts) delete port;
      tkPorts.clear();
      return 0;
    }
    // MC1-97's (test_camera_windows.py): a camera by its index (probe_cw_camera's; -1 none), a float by its bits.
    // MC1-230's (test_logistics_controls.py).
    case 400: return static_cast<lButton*>(o)->setUpPicture(static_cast<const char*>(text));
    case 401: return static_cast<lButton*>(o)->setOverPicture(static_cast<const char*>(text));
    case 402: return static_cast<lButton*>(o)->setGrayPicture(static_cast<const char*>(text));
    case 403: return static_cast<lButton*>(o)->setDownPicture(static_cast<const char*>(text));
    case 404: o->enter(); return 0;
    case 405: o->leave(); return 0;
    case 406: static_cast<lButton*>(o)->disabled = a; return 0;
    case 407:
      static_cast<lButton*>(o)->clickSound = uint32_t(a);
      static_cast<lButton*>(o)->enterSound = uint32_t(b);
      return 0;
    case 410: static_cast<lTextObject*>(o)->initBuffer(a, b); return 0;
    case 411: return static_cast<lTextObject*>(o)->setStringBuffer(static_cast<const char*>(text));
    case 412: static_cast<lTextObject*>(o)->setCursorPos(a); return 0;
    case 413: return static_cast<lTextObject*>(o)->isValid(char(a));
    case 414:
      static_cast<lTextObject*>(o)->font = a < 0 ? nullptr : &wgFonts[a];
      static_cast<lTextObject*>(o)->clearOnFocus = b;
      return 0;
    case 420: static_cast<lScrollTextObject*>(o)->Print(static_cast<const char*>(text), uint8_t(b)); return 0;
    case 421: static_cast<lScrollTextObject*>(o)->PrintWrapped(static_cast<char*>(text), uint8_t(b), a); return 0;
    case 422: static_cast<lScrollTextObject*>(o)->Clear(); return 0;
    case 423: static_cast<lScrollTextObject*>(o)->ResetPortSize(); return 0;
    case 424: static_cast<lScrollTextObject*>(o)->CalcFirstPixel(a); return 0;
    case 425: static_cast<lScrollTextObject*>(o)->PositionScrollTab(); return 0;
    case 426: static_cast<lScrollTextObject*>(o)->ReceiveClick(a, b); return 0;
    case 427: return static_cast<lScrollTextObject*>(o)->getTextLine(a, static_cast<char*>(text), b);
    case 428:
      static_cast<lScrollTextObject*>(o)->tabColumn = a;
      static_cast<lScrollTextObject*>(o)->fontSize = b;
      return 0;
    case 429:
      static_cast<lScrollTextObject*>(o)->highlightLine[a & 3] = b;
      static_cast<lScrollTextObject*>(o)->highlightColor[a & 3] = uint8_t(c);
      return 0;
    case 430:
      static_cast<GameList*>(o)->numGames = a;
      static_cast<GameList*>(o)->selected = b;
      return 0;
    case 431: {
      auto* g = static_cast<GameList*>(o);
      g->guids[a & 63][0] = uint32_t(b);
      g->guids[a & 63][1] = uint32_t(c);
      g->guids[a & 63][2] = uint32_t(d);
      g->guids[a & 63][3] = uint32_t(e);
      return 0;
    }
    case 432: {
      uint32_t* got = static_cast<GameList*>(o)->getSelectedGame();
      return got ? int32_t(got - &static_cast<GameList*>(o)->guids[0][0]) / 4 : -99;
    }
    case 450: {
      aEvent ev;
      ev.type = 10;
      ev.key = uint8_t(a);
      o->handleEvent(&ev);
      return 0;
    }
    case 500: static_cast<FileScrollPane*>(o)->setStartDirectory(text); return 0;
    case 501: static_cast<FileScrollPane*>(o)->getAllFiles(text, a != 0); return 0;
    case 502: static_cast<FileScrollPane*>(o)->setSelectedFile(a); return 0;
    case 503: static_cast<FileScrollPane*>(o)->setMultiplayer(a); return 0;
    case 504: return static_cast<FileScrollPane*>(o)->getFileAtPosition(a, b);
    case 505: static_cast<FileScrollPane*>(o)->savePane = a; return 0;
    case 506:
      logFields.missionNumber = a;
      ResourcePoints = b;
      events.CurPlanet = c;
      Solo = d;
      LoadingSolo = e;
      return 0;
    case 507:  // the screens the Logistics holds: -1 none
      logFields.mainScreen = obj(a);
      logFields.fileScreenA = obj(b);
      logFields.fileScreenB = obj(c);
      logFields.fileScreenC = obj(d);
      logFields.currentScreen = obj(e);
      return 0;
    case 508: return static_cast<GenericScreen*>(o)->getPaletteFromArt(text) != nullptr;
    case 700: static_cast<MCSplashScreen*>(o)->showBlock(a); return 0;
    case 702: delete o; return 0;
    case 710: {  // a message: eight bytes, the kind byte, then the text
      std::string message(9, '\0');
      message[8] = char(b);
      message += text;
      static_cast<LogChatWindow*>(o)->handleNetworkMessage(uint32_t(a), message.c_str());
      return 0;
    }
    case 711: static_cast<LogChatWindow*>(o)->processChatString(uint32_t(a), text, b); return 0;
    case 712: static_cast<LogChatWindow*>(o)->resize(a); return 0;
    case 713: static_cast<LogChatWindow*>(o)->reset(); return 0;
    case 714: static_cast<LogChatWindow*>(o)->input->text[0] = char(a); return 0;
    case 701:
      logFields.splashA = obj(a);
      logFields.splashB = obj(b);
      return 0;
    case 509: InDemo = a; memoryTotalPhys = uint32_t(b); return 0;
    case 490: {  // a key down: the key a
      aEvent ev;
      ev.type = 9;
      ev.key = uint8_t(a);
      o->handleEvent(&ev);
      return 0;
    }
    case 460: {  // PurchaseDlg::init: the text is the title, \x01, then the body
      std::string all = text;
      const size_t cut = all.find('\x01');
      std::string title = all.substr(0, cut), body = cut == std::string::npos ? "" : all.substr(cut + 1);
      lPort* given = nullptr;
      if (e > 0) {
        given = new lPort;
        given->init(e, e, -1);
        VFX_pane_wipe(given->frame(), 0x37);
      }
      static_cast<PurchaseDlg*>(o)->init(a, b, c, title.empty() ? nullptr : title.c_str(), body.empty() ? nullptr : body.c_str(), given);
      if (given) {
        given->destroy();
        delete given;
      }
      return 0;
    }
    case 461: static_cast<ReusableDialog*>(o)->setText(text); return 0;
    case 462: static_cast<RefitDialog*>(o)->setText(text); return 0;
    case 463: static_cast<ReusableDialog*>(o)->setTwoButton(a); return 0;
    case 464: static_cast<ReusableDialog*>(o)->activate(); return 0;
    case 465: static_cast<ReusableDialog*>(o)->deactivate(a); return 0;
    case 466: static_cast<PurchaseDlg*>(o)->activate(); return 0;
    case 467: static_cast<PurchaseDlg*>(o)->deactivate(a); return 0;
    case 468: static_cast<PurchaseDlg*>(o)->drawBackground(); return 0;
    case 469: static_cast<LogDialogBox*>(o)->activate(); return 0;
    case 470: static_cast<LogDialogBox*>(o)->deactivate(a); return 0;
    case 471: static_cast<LogDialogBox*>(o)->drawBackground(); return 0;
    case 472:
      if (a == 0) static_cast<LogDialogBox*>(o)->setTwoButton(b);
      else static_cast<LogDialogBox*>(o)->setSpinner(b);
      return 0;
    case 473: return static_cast<RefitDialog*>(o)->wrapText(text, a);
    case 474:  // the dialog's routine (a 0: +0x4c8; 1: PurchaseDlg's +0x4ec), id b (0 none)
      if (auto* r = dynamic_cast<ReusableDialog*>(o)) r->callbackRoutine = b ? dlgLogCallback1 : nullptr;
      else if (a == 0) static_cast<LogDialogBox*>(o)->callbackRoutine = b ? dlgLogCallback1 : nullptr;
      else static_cast<PurchaseDlg*>(o)->purchaseCallback = b ? dlgLogCallback2 : nullptr;
      return 0;
    case 475:
      static_cast<ReusableDialog*>(o)->timeout = a;
      static_cast<ReusableDialog*>(o)->timeoutResult = b;
      return 0;
    case 476: {  // button a's (0, 1) exec routine: id b
      auto* d = static_cast<ReusableDialog*>(o);
      (a ? d->button2 : d->button1)->callback()->setExec(b == 0 ? nullptr : b == 1 ? wgLogCallback0 : wgLogCallback1);
      return 0;
    }
    case 477: logLobbyFailedDialog(static_cast<ReusableDialog*>(o), text); return 0;
    case 478: ResourcePoints = a; purchaseUp = b; return 0;
    case 479: static_cast<PurchaseDlg*>(o)->amount = a; return 0;
    case 480: static_cast<ReusableDialog*>(o)->keepCallback = a; return 0;
    case 440: static_cast<lSlider*>(o)->setCurrentValue(a); return 0;
    case 441:
      static_cast<lSlider*>(o)->minValue = a;
      static_cast<lSlider*>(o)->maxValue = b;
      return 0;
    case 134: static_cast<viewWindow*>(o)->setWindowCamera(a < 0 ? nullptr : cwCameras[size_t(a)]); return 0;
    case 135: ToggleZoom(); return 0;
    case 136: static_cast<aMainWindow*>(o)->ZoomActivePane(); return 0;
    case 137: mainHolder = static_cast<aMainWindow*>(obj(a)); return 0;
    case 138: {  // the drag box: from (a, b), to (c, d)
      auto* v = static_cast<viewWindow*>(o);
      std::memcpy(&v->boxFrom.x, &a, 4);
      std::memcpy(&v->boxFrom.y, &b, 4);
      std::memcpy(&v->boxTo.x, &c, 4);
      std::memcpy(&v->boxTo.y, &d, 4);
      return 0;
    }
    case 139:  // the mission (a: none or one) and its time limit b, actualTime (c's bits), scenarioEndTurn d
      events.scenario = a ? &cwScenario : nullptr;
      cwScenario.timeLimit = b;
      std::memcpy(&events.actualTime, &c, 4);
      events.scenarioEndTurn = d;
      return 0;
    case 140: {  // camera b's init from the CamData in the text (land there for it), hasTarget a; its window made
      CamData data;
      std::memcpy(static_cast<void*>(&data), text, sizeof data);
      Camera* cam = cwCameras[size_t(b)];
      land = cwLand;
      const int32_t result = cam->init(&data, a);
      land = nullptr;
      if (cam->window) wgMade.push_back(static_cast<aObject*>(cam->window));
      return result;
    }
    case 141: static_cast<viewWindow*>(o)->leave(); return 0;
    case 142:  // theInterface (a: none or one), displayProfileData b, GetStats' result c
      events.theInterface = a ? &probeInterface : nullptr;
      events.displayProfileData = b;
      cwStats = c;
      testSessionManager().currentSession = c ? nullptr : &cwCurrentSession;
      return 0;
    case 143: {  // camera a's field b set to c (floats: c's bits), or a global (a -1)
      float f;
      std::memcpy(&f, &c, 4);
      if (a < 0) {
        switch (b) {
          case 0: leaveSwoopyOff = c; break;
          case 1: Terrain::forceRedraw = c; break;
          case 2: application->cursorType = c, application->cursor = c, application->fieldae0 = d; break;
          case 4: cwSession = c; break;
          default: mouse.AG_mouseFrame = c; break;
        }
        return 0;
      }
      Camera* cam = cwCameras[size_t(a)];
      switch (b) {
        case 0: cam->id = c; break;
        case 1: cam->cameraScale = c; break;
        case 2: cam->target = c < 0 ? nullptr : &cwTargets[c]; break;
        case 3: cam->position.x = f; break;
        case 4: cam->position.y = f; break;
        case 5: cam->position.z = f; break;
        case 7: cam->window = nullptr; break;  // its window destroyed (as the camera list's removeAll leaves it)
        default: cam->projectionAngle = f; break;
      }
      return 0;
    }
    case 144: static_cast<viewWindow*>(o)->inMainHolder = a; return 0;
    case 145: static_cast<aMainWindow*>(o)->Retile(); return 0;
    case 146: static_cast<aMainWindow*>(o)->SetVertical(a); return 0;
    case 147: static_cast<aMainWindow*>(o)->SetTiled(a); return 0;
    case 148: static_cast<aMainWindow*>(o)->SetActivePane(obj(a)); return 0;
    case 149: static_cast<viewWindow*>(o)->drawBox(uint8_t(a), b, c, d, e); return 0;
    case 150: o->gridSnap = a; return 0;
    // MC1-233: SMUTI::process on the object's port (a width, a row), and the object's state (a field, the line in text).
    case 600: return wgSmutiObject.process(reinterpret_cast<uint8_t*>(text), o ? o->port() : nullptr, a, b);
    case 601: {
      std::memcpy(text, wgSmutiObject.line, sizeof wgSmutiObject.line);
      switch (a) {
        case 0: return wgSmutiObject.x;
        case 1: return wgSmutiObject.y;
        case 2: return wgSmutiObject.baseX;
        case 3: return wgSmutiObject.sizeIndex;
        case 4: return wgSmutiObject.colorIndex;
        case 5: return wgSmutiObject.length;
        case 6: return wgSmutiObject.centered;
        default: return -1;
      }
    }
    default:  // destroyed and deleted (the game's way)
      o->destroy();
      delete o;
      return 0;
  }
}

// MC1-97's: the camera windows' world. The terrain's statics (setPosition's map), the hooks the windows call
// (Scenario::render, SessionManager::GetStats, InterfaceObject::HideTags: logged 7 and the window, 8 and 1 for the session handed on, 6), a session (op 143 -1 4), a terrain
// with no windows (land only during op 140's init), a camera list being destroyed (remove does nothing), scaleTable
// set (never built), no mainHolder, the cursor 7, AG_mouseFrame 3.
PROBE void probe_cw_setup(int32_t verticesBlockSide, int32_t blocksMapSide, int32_t metersPerVertexBits) {
  Terrain::verticesBlockSide = verticesBlockSide;
  Terrain::blocksMapSide = blocksMapSide;
  std::memcpy(&Terrain::metersPerVertex, &metersPerVertexBits, 4);
  cameraHooks.scenarioRender = [](aObject* w) { wgLog.insert(wgLog.end(), {7, wgIndex(w)}); };
  cameraHooks.session = []() -> void* { return cwSession ? &testSessionManager() : nullptr; };
  testSessionManager().serverId = 7;
  interfaceHooks.called = [](uint32_t address, int32_t, int32_t, int32_t, int32_t) {
    if (address == 0x6d2ba0) wgLog.push_back(6);
  };
  cwSession = 1;
  cwLand = ::new (cwLandAt) Terrain;
  cwLand->numberOfWindows = 0;
  land = nullptr;
  cwList = ::new (cwListAt) CameraList;
  cwList->destroying = 1;
  cameraList = cwList;
  scaleTable = cwScaleDummy;
  mainHolder = nullptr;
  viewBoxDrawn = {};
  leaveSwoopyOff = 0;
  Terrain::forceRedraw = 0;
  events.scenarioEndTurn = -1;
  application->cursorType = 7;
  application->cursor = 7;
  application->fieldae0 = 0;
  mouse.AG_mouseFrame = 3;
}

// A new camera (all its fields 0); its index.
PROBE int32_t probe_cw_camera() {
  cwCameras.push_back(new CwCamera);
  return int32_t(cwCameras.size()) - 1;
}

// Each camera's ints (mode, backgroundColor, hazeLevel, target, partNumber, objectClassId, fieldB0, a terrain window,
// id, ready, window, cameraScale, swoopy, settled; 14) and floats (the bits: pixelScalar to halfHeight, position;
// 11), then the globals: forceRedraw, leaveSwoopyOff, viewBoxDrawn's 5, mainHolder, the line font's scale (bits) and
// scaled, the cursor asked for and shown, AG_mouseFrame, globalPane and globalWindow the screen's. How many.
PROBE int32_t probe_cw_state(int32_t* out) {
  std::vector<int32_t> v;
  auto bits = [&v](float f) {
    int32_t b;
    std::memcpy(&b, &f, 4);
    v.push_back(b);
  };
  for (Camera* c : cwCameras) {
    v.insert(v.end(), {c->mode, c->backgroundColor, c->hazeLevel, cwTarget(c->target), c->partNumber, c->objectClassId,
                       c->fieldB0, c->terrainWindow != nullptr, c->id, c->ready,
                       wgIndex(static_cast<aObject*>(c->window)), c->cameraScale, c->swoopy, c->settled});
    for (float f : {c->pixelScalar, c->projectionAngle, c->projSin, c->projCos, c->width, c->height, c->halfWidth,
                    c->halfHeight, c->position.x, c->position.y, c->position.z})
      bits(f);
  }
  const ViewBoxDrawn& b = viewBoxDrawn;
  v.insert(v.end(), {Terrain::forceRedraw, leaveSwoopyOff, b.x0, b.y0, b.x1, b.y1, b.drawn, wgIndex(mainHolder)});
  bits(lineFont->scale);
  v.insert(v.end(), {lineFont->scaled, application->cursorType, application->cursor, mouse.AG_mouseFrame,
                     globalPane == screenPort->frame(), globalWindow == screenPort->frame()->window});
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// View window i's last event: its type, object, place, wParam and lParam.
PROBE void probe_cw_event(int32_t i, int32_t* out) {
  const aEvent& e = static_cast<viewWindow*>(wgObjects[size_t(i)])->lastEvent;
  const int32_t v[6] = {e.type, wgIndex(e.object), e.x, e.y, int32_t(e.wParam), e.lParam};
  std::memcpy(out, v, sizeof v);
}

// MC1-69's: the start-up animation's globals (satPos's 24, noiseSample) and the line font's scale (its bits) and
// scaled; 27.
PROBE int32_t probe_sw_globals(int32_t* out) {
  std::memcpy(out, satPos, sizeof satPos);
  out[24] = noiseSample;
  std::memcpy(&out[25], &lineFont->scale, 4);
  out[26] = lineFont->scaled;
  return 27;
}

// Object i's (an aStartupWindow) shape table k (0 to 2): its first n bytes into out; 0 without one.
PROBE int32_t probe_sw_table(int32_t i, int32_t k, uint8_t* out, int32_t n) {
  auto* t = static_cast<aStartupWindow*>(wgObjects[size_t(i)]);
  const uint8_t* table = k == 0 ? t->bunkerShapes : k == 1 ? t->uplinkShapes : t->staticShapes;
  if (!table) return 0;
  std::memcpy(out, table, size_t(n));
  return 1;
}

// The sound system taken away (0) or given back (1).
PROBE void probe_sw_sound(int32_t on) {
  static SoundSystem* kept = nullptr;
  if (!on && soundSystem) kept = soundSystem, soundSystem = nullptr;
  if (on && kept) soundSystem = kept, kept = nullptr;
}

// MC1-74's: the logistics heap and artPath (the scroll bar's pictures under its logart\).
PROBE void probe_lp_setup(UserHeap* logistics, const char* art) {
  logisticsHeap = logistics;
  std::snprintf(artPath, sizeof artPath, "%s", art);
}

// A new lObject (kind 27: its own port, or a gw by gh lPort given) or scroll pane (28: init through the vtable with
// the background picture named, or with none and no name), as probe_wg_make otherwise. The init's result.
PROBE int32_t probe_lp_make(int32_t kind, int32_t x, int32_t y, int32_t w, int32_t h, const char* name, int32_t given,
                            int32_t gw, int32_t gh, int32_t loose, int32_t logged) {
  aObject* o = nullptr;
  int32_t result = 0;
  if (kind == 30) {  // a Ticker (MC1-82), with a port given or none, as the logistics screens point at it
    auto* t = new Ticker;
    lPort* port = nullptr;
    if (given) {
      port = new lPort;
      port->init(gw, gh, -1);
    }
    t->init(x, y, w, h, port);
    logisticsTicker = t;
    o = t;
  } else if (kind >= 37 && kind <= 41) {  // MC1-230's: lButton, lTextObject, lScrollTextObject, GameList, lSlider
    lObject* l = nullptr;
    if (kind == 37) {
      auto* b = new lButton;
      result = b->init(x, y, w, h, name);
      l = b;
    } else if (kind == 38) {
      auto* t = new lTextObject;
      result = t->lObject::init(x, y, w, h, nullptr, nullptr);
      l = t;
    } else if (kind == 39) {
      auto* t = new lScrollTextObject;
      result = t->init(x, y, w, h, name);
      l = t;
    } else if (kind == 40) {
      auto* t = new GameList;
      result = t->init(x, y, w, h, name);
      l = t;
    } else {
      auto* t = new lSlider;
      result = t->init(x, y, w, h, name);
      l = t;
    }
    o = l;
  } else if (kind >= 42 && kind <= 45) {  // MC1-231's: ReusableDialog, RefitDialog, PurchaseDlg, LogDialogBox
    lObject* l = nullptr;
    if (kind == 42) {
      auto* t = new ReusableDialog;
      result = t->init(x, y, w, h, nullptr);
      l = t;
    } else if (kind == 43) {
      auto* t = new RefitDialog;
      result = t->init(x, y, w, h, nullptr);
      l = t;
    } else if (kind == 44) {
      auto* t = new PurchaseDlg;
      t->LogDialogBox::init(x, y, w, h);
      l = t;
    } else {
      auto* t = new LogDialogBox;
      t->init(x, y, w, h);
      l = t;
    }
    o = l;
  } else if (kind == 47) {  // MC1-232's: FileScrollPane
    auto* t = new FileScrollPane;
    t->init(x, y, w, h);
    o = t;
  } else if (kind == 27) {
    auto* l = new lObject;
    lPort* port = nullptr;
    if (given) {
      port = new lPort;
      port->init(gw, gh, -1);
    }
    result = l->init(x, y, w, h, nullptr, port);
    o = l;
  } else {
    auto* t = new ScrollPane;
    if (name)
      result = static_cast<aObject*>(t)->init(w, h, x, y, name);
    else
      t->init(w, h, x, y, static_cast<lPort*>(nullptr));
    o = t;
  }
  if (!loose) events.screenWindow->addChild(o);
  if (logged) o->setEventRoutine(wgLogEvent);
  wgMade.push_back(o);
  return result;
}

// MC1-238's: object i (an lObject made by probe_lp_make) as the lab screen the briefing boxes take their port from.
PROBE void probe_br_font() {
  guiFonts.greenFont = &wgFonts[0];
  guiFonts.blackFont = &wgFonts[0];
  guiFonts.redFont = &wgFonts[1];
  guiFonts.blueFont = &wgFonts[1];
  guiFonts.yellowDropFont = &wgFonts[0];
  guiFonts.medWhiteFont = &wgFonts[1];
}
// MC1-286's: the fonts the session screen writes in.
PROBE void probe_lb_font() {
  guiFonts.medBlackFont = guiFonts.medRedFont = &wgFonts[0];
  guiFonts.medBlueFont = &wgFonts[1];
  guiFonts.lgBlackFont = &wgFonts[0];
  guiFonts.lgWhiteFont = &wgFonts[1];
  guiFonts.medWhiteFont = &wgFonts[1];
}
PROBE void probe_br_lab(int32_t i) { logFields.labScreen = i < 0 ? nullptr : static_cast<lObject*>(wgMade[size_t(i)]); }
PROBE void probe_pp_screen(int32_t i) { logFields.purchaseScreen = i < 0 ? nullptr : reinterpret_cast<LogInvScreen*>(static_cast<lObject*>(wgMade[size_t(i)])); }

// Object i's logistics pixels: 0 its port (+0x4ac), 1 the port given (not a scroll pane's), 2 its background, 3 a scroll pane's background
// copy, 4 its content, 5 its bar, 6 the bar's clean copy, 7 the thumb. How many (-1: none).
PROBE int32_t probe_lp_pixels(int32_t i, int32_t which, uint8_t* out) {
  auto* l = dynamic_cast<lObject*>(wgObjects[size_t(i)]);
  auto* t = dynamic_cast<ScrollPane*>(l);
  const uint8_t* from = nullptr;
  size_t n = 0;
  if (auto* k = dynamic_cast<Ticker*>(l); k && which >= 3 && which <= 5) {  // MC1-82: background, text, strip
    lPort* p = which == 3 ? k->backPane : which == 4 ? k->textPort : k->stripPort;
    if (!p || !p->bitmap() || !p->bitmap()->buffer) return -1;
    n = size_t(std::max(p->width(), 0)) * size_t(std::max(p->height(), 0));
    std::memcpy(out, p->bitmap()->buffer, n);
    return int32_t(n);
  }
  if (which >= 3 && !t) return -1;
  if (which <= 5) {
    lPort* ports[6] = {l->lportValue, t ? nullptr : l->displayPort, l->lbackground, t ? t->backPort : nullptr,
                       t ? t->fullPort : nullptr, t ? t->barPort : nullptr};
    lPort* p = ports[which];
    if (!p || !p->bitmap() || !p->bitmap()->buffer) return -1;
    from = p->bitmap()->buffer;
    n = size_t(std::max(p->width(), 0)) * size_t(std::max(p->height(), 0));
  } else if (which == 6) {
    if (!t->barPixels || !t->barPort) return -1;
    from = t->barPixels;
    n = size_t(t->barPort->width()) * size_t(t->barPort->height());
  } else {
    if (!t->sliderPixels) return -1;
    from = t->sliderPixels;
    n = t->sliderBytes;
  }
  std::memcpy(out, from, n);
  return int32_t(n);
}

// --- MC1-75: the shell's leftovers (Asystem.cpp): the palette helpers, parseCommandLine, ScrollScreen ---
#include "gui/gdi.h"

namespace {
std::string slMessage;  // the last GeneralMsg's text (Fatal's line without its "FFFFFFFF - ")
UserHeap* slSystemHeap = nullptr;
}  // namespace

// guiHeap, systemHeap, artPath, palettePath and the write folder (Fatal's report files); application the probe's,
// its palette held for the next frame let go; GeneralMsg's Fatal reported and ignored, its text kept.
PROBE void probe_sl_setup(UserHeap* gui, UserHeap* sys, const char* art, const char* palettes, const char* folder) {
  guiHeap = gui;
  systemHeap = sys;
  std::snprintf(artPath, sizeof artPath, "%s", art);
  std::snprintf(palettePath, sizeof palettePath, "%s", palettes);
  setWriteFolder(folder);
  probeApp();
  shell.paletteRgb = nullptr;
  shell.globalEntries = shell.globalFirst = 0;
  assertState.inAssert = false;
  // The report's files (default.1st, default.err) kept out of systemHeap: the original's GeneralMsg is stood in for.
  assertHooks.stopMovies = [] {
    slSystemHeap = systemHeap;
    systemHeap = nullptr;
  };
  assertHooks.symbolFromAddress = [](uint32_t) { return ""; };
  assertHooks.locationFromAddress = [](uint32_t) { return ""; };
  assertHooks.captureAddress = [] { return uint32_t(0); };
  assertHooks.initStackWalk = [] {};
  assertHooks.walkStack = [] { return uint32_t(0); };
  assertHooks.processorDetails = [](FixedLengthString&) {};
  assertHooks.machineDetails = [](FixedLengthString&) {};
  assertHooks.gameDetails = [](FixedLengthString&) {};
  assertHooks.showDialog = [](const char*, uint32_t) {
    const char* t = assertState.exceptionText ? assertState.exceptionText : "";
    slMessage = std::strncmp(t, "FFFFFFFF - ", 11) == 0 ? t + 11 : t;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
    systemHeap = slSystemHeap;
  };
  assertHooks.hideCursor = [] {};
}

// The last GeneralMsg's text into out (256), then forgotten.
PROBE void probe_sl_message(char* out) {
  std::snprintf(out, 256, "%s", slMessage.c_str());
  slMessage.clear();
}

// application->activatePaletteFromTGA(name): the palette held (its address, the count and first) into out.
PROBE void probe_sl_tga(const char* name, uint64_t* out) {
  probeApp()->activatePaletteFromTGA(name);
  out[0] = uint64_t(reinterpret_cast<uintptr_t>(shell.paletteRgb));
  out[1] = uint32_t(shell.globalEntries);
  out[2] = uint32_t(shell.globalFirst);
}

// GetPaletteFromArt(name): the block's address (its colors are in systemHeap's memory).
PROBE uint64_t probe_sl_art(const char* name) {
  return uint64_t(reinterpret_cast<uintptr_t>(GetPaletteFromArt(name)));
}

// kind 0 CreatePaletteFromGIF(name), 1 CreatePaletteFromRAM(colors), 2 CreateSmackPaletteFromRAM(colors): the
// palette's entries into entries (its count of 4 bytes), the count returned (-1: none made). The palette deleted.
PROBE int32_t probe_sl_palette(int32_t kind, const char* name, const uint8_t* colors, uint8_t* entries) {
  gdi::Palette* p = kind == 0 ? CreatePaletteFromGIF(name)
                              : kind == 1 ? CreatePaletteFromRAM(colors) : CreateSmackPaletteFromRAM(colors);
  if (!p) return -1;
  std::memcpy(entries, p->entries.data(), p->entries.size());
  const int32_t n = p->count;
  gdi::DeleteObject(p);
  return n;
}

// createDIBSection(w, h, info, bitmap, bits), info given at *info (0: none): the result; *info the header's block
// after; made 1 when a bitmap was made with its pixels (w by |h|, cleared), then deleted.
PROBE int32_t probe_sl_dib(int32_t w, int32_t h, uint64_t* info, int32_t* made) {
  auto* bmi = reinterpret_cast<gdi::BitmapInfo*>(uintptr_t(*info));
  gdi::Bitmap* bitmap = nullptr;
  uint8_t* bits = reinterpret_cast<uint8_t*>(uintptr_t(1));
  const int32_t r = createDIBSection(w, h, bmi, bitmap, bits);
  *info = uint64_t(reinterpret_cast<uintptr_t>(bmi));
  *made = -1;
  if (r == 0 || r == 2) *made = bitmap && bits == bitmap->pixels.data() ? 1 : (!bitmap && !bits ? 0 : -2);
  if (bitmap) gdi::DeleteObject(bitmap);
  return r;
}

PROBE int32_t probe_sl_parse(const char* line, int32_t index, char* word, int32_t size) {
  return parseCommandLine(line, index, word, size);
}

namespace {
int32_t slHasCamera = 0, slCursorX = 0, slCursorY = 0;
uint32_t slTick = 0;
vector_2d slPoint;
uint8_t slViewWindow;
alignas(TacticalMap) uint8_t slMapStorage[sizeof(TacticalMap)];
}  // namespace

// ScrollScreen with the probe's camera (probe_cam_*) as mainHolder's (or none), its view window and point, and:
// in[0..3] the screen's scroll box; [4] theInterface (0 none); [5] a scenario; [6] the turn; [7..11] the interface's
// view and map directions, view speed, map step and edge wait; [12] the camera; [13] its view window; [14, 15] the
// cursor; [16] the tick; [17] scrollWait; [18] the tactical map; [19] frameLength's bits; [20, 21] the point's bits.
// out: [0] scrollWait, [1, 2] the point's bits, [3, 4] the tactical map's scroll (a 100000-wide map at zoom 1, scrolled
// from 50000, 50000).
PROBE void probe_sl_scroll(const int32_t* in, uint32_t* out) {
  aSystem* a = probeApp();
  a->scrollLeft = in[0];
  a->scrollTop = in[1];
  a->scrollRight = in[2];
  a->scrollBottom = in[3];
  InterfaceObject* const savedInterface = events.theInterface;
  Scenario* const savedScenario = events.scenario;
  events.theInterface = in[4] ? &probeInterface : nullptr;
  events.scenario = in[5] ? &camScenario : nullptr;
  events.turn = in[6];
  probeInterface.viewDirection = in[7];
  probeInterface.mapDirection = in[8];
  probeInterface.scrollSpeed = int16_t(in[9]);
  probeInterface.tacScrollSpeed = int16_t(in[10]);
  probeInterface.scrollStart = int16_t(in[11]);
  slHasCamera = in[12];
  camProbe.window = in[13] ? &slViewWindow : nullptr;
  winput::setCursorPos(in[14], in[15]);
  slTick = uint32_t(in[16]);
  ::display.tickCount = [] { return slTick; };
  shell.scrollWait = uint32_t(in[17]);
  TacticalMap* const savedMap = Terrain::terrainTacticalMap;
  TacticalMap* const slMap = ::new (slMapStorage) TacticalMap;  // (its fields zero; the scroll box as the test's)
  slMap->zoom = 1;
  slMap->mapWidth = slMap->mapHeight = 100000;
  slMap->scrollX = slMap->scrollY = 50000;
  Terrain::terrainTacticalMap = in[18] ? slMap : nullptr;
  std::memcpy(&shell.frameLength, &in[19], 4);
  std::memcpy(&slPoint.x, &in[20], 4);
  std::memcpy(&slPoint.y, &in[21], 4);
  scrollHooks.mainCamera = [] { return slHasCamera ? &camProbe : nullptr; };
  scrollHooks.viewPoint = [](Camera* c) { return c->window ? &slPoint : nullptr; };
  ScrollScreen();
  out[0] = shell.scrollWait;
  std::memcpy(&out[1], &slPoint.x, 4);
  std::memcpy(&out[2], &slPoint.y, 4);
  out[3] = uint32_t(slMap->scrollX);
  out[4] = uint32_t(slMap->scrollY);
  events.theInterface = savedInterface;
  events.scenario = savedScenario;
  Terrain::terrainTacticalMap = savedMap;
  scrollHooks = ScrollHooks{};
}

// --- MC1-82: the ticker (logistics\ticker.cpp) and the campaign calendar (Lib\hbTime.cpp) ---

// medWhiteFont (white10.fnt, copied outside the heaps) as font 2 of the widgets' (wgFont), and no ticker yet.
PROBE void probe_tk_setup(const uint8_t* data, int32_t size) {
  aFont& f = wgFonts[2];
  f.data = static_cast<uint8_t*>(std::calloc(size_t(size) + 0x10000, 1));
  std::memcpy(f.data, data, size_t(size));
  for (int32_t i = 0; i < 0x100; ++i) f.colors[i] = uint8_t(i);
  wgFontCount = 3;
  guiFonts.medWhiteFont = &f;
  logisticsTicker = nullptr;
}

// The ticker the logistics screens point at: its index (-1 none, -2 not listed).
PROBE int32_t probe_tk_ticker() { return wgIndex(logisticsTicker); }

// One HBDate call on `date` (6 bytes, read and written back) with a, b and `other` (6 bytes, a date by value or by
// pointer); a date result into out (6 bytes), a string's first 127 characters into out. The result.
PROBE int32_t probe_hb_call(int32_t op, uint8_t* date, int32_t a, int32_t b, const uint8_t* other, uint8_t* out) {
  static_assert(sizeof(HBDate) == 6, "HBDate is the original's 6 bytes");
  // Field by field (operator= isn't the trivial copy).
  auto load = [](HBDate& h, const uint8_t* b) {
    h.minute = b[0], h.hour = b[1], h.day = b[2], h.month = b[3];
    std::memcpy(&h.year, b + 4, 2);
  };
  auto save = [](const HBDate& h, uint8_t* b) {
    b[0] = h.minute, b[1] = h.hour, b[2] = h.day, b[3] = h.month;
    std::memcpy(b + 4, &h.year, 2);
  };
  HBDate d, o;
  load(d, date);
  load(o, other);
  int32_t r = 0;
  auto str = [out](const char* s) {
    std::strncpy(reinterpret_cast<char*>(out), s, 127);
    out[127] = 0;
  };
  switch (op) {
    case 0: d = HBDate(); break;
    case 1: {
      save(d.LongToHBDate(a), out);
      break;
    }
    case 2: r = d.HBDateToLong(&o); break;
    case 3: r = d.IsLeapYear(int16_t(a)); break;
    case 4: r = d.MonthLength(uint8_t(a), int16_t(b)); break;
    case 5: r = d.GetHour(a); break;
    case 6: str(d.GetShortMonth(uint8_t(a))); break;
    case 7: str(d.GetLongMonth(uint8_t(a))); break;
    case 8: d = o; break;
    case 9: d = a; break;
    case 10: d += o; break;
    case 11: d += a; break;
    case 12: d -= o; break;
    case 13: d -= a; break;
    default: break;
  }
  save(d, date);
  return r;
}

template <int N>
void wgMenu() {
  wgLog.insert(wgLog.end(), {50 + N});
}
template <int... I>
void wgMenuSet(std::integer_sequence<int, I...>) {
  ((splashHooks.menu[I] = wgMenu<I>), ...);
}

// MC1-232's (test_logistics_screens.py): the folders, fonts and callbacks the file list and the generic screen use.
PROBE void probe_ls_setup(const char* save, const char* missions, const char* movies) {
  std::snprintf(savePath, sizeof savePath, "%s", save);
  std::snprintf(missionPath, sizeof missionPath, "%s", missions);
  std::snprintf(CDmoviePath, sizeof CDmoviePath, "%s", movies);
  guiFonts.lgBlackFont = &wgFonts[0];
  guiFonts.lgGreyFont = &wgFonts[0];
  guiFonts.lgWhiteFont = &wgFonts[1];
  GenericScreenCallbacks& c = genericScreenCallbacks;
  c.newCampaign = []() { wgLog.insert(wgLog.end(), {30}); };
  c.saveScreen = []() { wgLog.insert(wgLog.end(), {31}); };
  c.loadScreen = []() { wgLog.insert(wgLog.end(), {32}); };
  c.showPreferences = []() { wgLog.insert(wgLog.end(), {33}); };
  c.connectScreen = []() { wgLog.insert(wgLog.end(), {34}); };
  c.replayCinema = []() { wgLog.insert(wgLog.end(), {35}); };
  c.returnToGame = []() { wgLog.insert(wgLog.end(), {36}); };
  c.gameOverMan = []() { wgLog.insert(wgLog.end(), {37}); };
  c.loadGame = []() { wgLog.insert(wgLog.end(), {38}); };
  c.saveGame = []() { wgLog.insert(wgLog.end(), {39}); };
  c.deleteGame = []() { wgLog.insert(wgLog.end(), {40}); };
  logGenHooks.cancel = []() { wgLog.insert(wgLog.end(), {41}); };
  wgMenuSet(std::make_integer_sequence<int, 0x2a>{});
  splashHooks.imageEvent = [](aObject*, aEvent* e) { wgLog.insert(wgLog.end(), {100, e->type}); };
  splashHooks.slideEvent[0] = [](aObject*, aEvent* e) { wgLog.insert(wgLog.end(), {101, e->type}); };
  splashHooks.slideEvent[1] = [](aObject*, aEvent* e) { wgLog.insert(wgLog.end(), {102, e->type}); };
  splashHooks.slideEvent[2] = [](aObject*, aEvent* e) { wgLog.insert(wgLog.end(), {103, e->type}); };
  splashHooks.slideEvent[3] = [](aObject*, aEvent* e) { wgLog.insert(wgLog.end(), {104, e->type}); };
  splashHooks.easyToggle = []() { wgLog.insert(wgLog.end(), {105}); };
  splashHooks.regularToggle = []() { wgLog.insert(wgLog.end(), {106}); };
  splashHooks.hardToggle = []() { wgLog.insert(wgLog.end(), {107}); };
  logGenHooks.activatePalette = [](const uint8_t* rgb, int32_t first, int32_t count) {
    int32_t hash = 0;
    for (int32_t k = 0; k < 0x300; ++k) hash = (hash + (k + 1) * rgb[k]) & 0x7fffffff;
    wgLog.insert(wgLog.end(), {11, hash, first, count});
  };
  logGenHooks.activateGamePalette = [](int32_t a, int32_t b) { wgLog.insert(wgLog.end(), {12, a, b}); };
}

// The master mission file (OpInfo: ScenarioNOperation and ScenarioNMission) and a save game's packet file (packet 0:
// Planet.Setting, General.MissionNumber and ResourcePoints.numPoints), written by the port's own writers.
PROBE void probe_ls_write_master(const char* path, int32_t n, const int32_t* operations, const int32_t* missions) {
  FitIniFile fit;
  fit.create(path);
  fit.writeBlock("OpInfo");
  for (int32_t k = 0; k < n; ++k) {
    char name[40];
    std::snprintf(name, sizeof name, "Scenario%iOperation", k);
    fit.writeIdLong(name, operations[k]);
    std::snprintf(name, sizeof name, "Scenario%iMission", k);
    fit.writeIdLong(name, missions[k]);
  }
  fit.close();
}

PROBE void probe_ls_write_save(const char* path, int32_t setting, int32_t mission, int32_t points, int32_t withPlanet) {
  std::string temp = std::string(path) + ".tmp";
  FitIniFile fit;
  if (fit.create(temp.c_str()) != 0) return;  // a name the system refuses ("<empty>" on Windows): no save (MC1-323)
  if (withPlanet) {
    fit.writeBlock("Planet");
    fit.writeIdLong("Setting", setting);
  }
  fit.writeBlock("General");
  fit.writeIdLong("MissionNumber", mission);
  fit.writeBlock("ResourcePoints");
  fit.writeIdULong("numPoints", uint32_t(points));
  fit.close();
  File in;
  in.open(temp.c_str(), READ, 0x32);
  const uint32_t size = in.fileSize();
  std::vector<uint8_t> bytes(size);
  in.read(bytes.data(), int32_t(size));
  in.close();
  PacketFile pkk;
  pkk.create(path);
  pkk.reserve(1, 1);
  pkk.writePacket(0, bytes.data(), int32_t(size), 2);
  pkk.close();
  std::remove(temp.c_str());
}

// A FIT file from lines of "B|block", "L|name|long", "S|name|string" and "O|name|boolean".
PROBE void probe_ls_write_script(const char* path, const char* script) {
  FitIniFile fit;
  fit.create(path);
  std::string all = script;
  size_t from = 0;
  while (from <= all.size()) {
    size_t end = all.find('\n', from);
    if (end == std::string::npos) end = all.size();
    const std::string line = all.substr(from, end - from);
    from = end + 1;
    if (line.size() < 3) continue;
    const size_t cut = line.find('|', 2);
    const std::string name = line.substr(2, cut == std::string::npos ? std::string::npos : cut - 2);
    const std::string value = cut == std::string::npos ? "" : line.substr(cut + 1);
    switch (line[0]) {
      case 'B': fit.writeBlock(name.c_str()); break;
      case 'L': fit.writeIdLong(name.c_str(), std::atoi(value.c_str())); break;
      case 'O': fit.writeIdBoolean(name.c_str(), std::atoi(value.c_str())); break;
      case 'S': fit.writeIdString(name.c_str(), value.c_str()); break;
      case 'U': {
        std::vector<uint8_t> bytes;
        for (size_t at = 0; at < value.size();) {
          bytes.push_back(uint8_t(std::atoi(value.c_str() + at)));
          const size_t comma = value.find(',', at);
          if (comma == std::string::npos) break;
          at = comma + 1;
        }
        fit.writeIdUCharArray(name.c_str(), bytes.data(), uint32_t(bytes.size()));
        break;
      }
    }
  }
  fit.close();
}

// The three headers' pictures of file list i set to the bytes a seeded generator gives (the original's hold leftovers).
PROBE void probe_ls_fill_headers(int32_t i, int32_t element, uint32_t seed) {
  auto* t = element < 0 ? static_cast<FileScrollPane*>(wgMade[size_t(i)])
                        : static_cast<FileScrollPane*>(static_cast<GenericScreen*>(wgMade[size_t(i)])->elements[element]);
  uint32_t state = seed;
  for (lObject* h : {t->header1, t->header2, t->header3}) {
    aPort* p = h->lportValue;
    if (p == nullptr || p->bitmap() == nullptr || p->bitmap()->buffer == nullptr) continue;
    const int32_t n = p->width() * p->height();
    for (int32_t k = 0; k < n; ++k) {
      state = state * 1103515245u + 12345u;
      p->bitmap()->buffer[k] = uint8_t(state >> 16);
    }
  }
}

// The own picture of element `element` of generic screen i set to the bytes a seeded generator gives.
PROBE void probe_ls_fill_element(int32_t i, int32_t element, uint32_t seed) {
  auto* e = static_cast<lObject*>(static_cast<GenericScreen*>(wgMade[size_t(i)])->elements[element]);
  aPort* p = e->lportValue;
  if (p == nullptr || p->bitmap() == nullptr || p->bitmap()->buffer == nullptr) return;
  uint32_t state = seed;
  const int32_t n = p->width() * p->height();
  for (int32_t k = 0; k < n; ++k) {
    state = state * 1103515245u + 12345u;
    p->bitmap()->buffer[k] = uint8_t(state >> 16);
  }
}

// The scroll bar's tab picture of element `element` of generic screen i (a scrolling text or a game list) set to the bytes
// a seeded generator gives.
PROBE void probe_ls_fill_tab(int32_t i, int32_t element, uint32_t seed) {
  auto* e = static_cast<lScrollTextObject*>(static_cast<GenericScreen*>(wgMade[size_t(i)])->elements[element]);
  aPort* p = e->tab ? e->tab->lportValue : nullptr;
  if (p == nullptr || p->bitmap() == nullptr || p->bitmap()->buffer == nullptr) return;
  uint32_t state = seed;
  const int32_t n = p->width() * p->height();
  for (int32_t k = 0; k < n; ++k) {
    state = state * 1103515245u + 12345u;
    p->bitmap()->buffer[k] = uint8_t(state >> 16);
  }
}

// A generic screen made from a FIT file: its index among the made objects (-1 if the file did not open).
PROBE int32_t probe_ls_generic(const char* path) {
  FitIniFile fit;
  if (fit.open(path, READ, 0x32) != 0) return -1;
  auto* g = new GenericScreen;
  g->init(&fit);
  fit.close();
  g->setEventRoutine(wgLogEvent);
  wgMade.push_back(g);
  return int32_t(wgMade.size()) - 1;
}

// A chat window made and initialized: its index among the made objects.
PROBE int32_t probe_ch_make(int32_t x, int32_t y, int32_t w, int32_t h, int32_t scrollback) {
  auto* c = new LogChatWindow;
  c->init(x, y, w, h, scrollback);
  events.screenWindow->addChild(c);
  c->setEventRoutine(wgLogEvent);
  wgMade.push_back(c);
  return int32_t(wgMade.size()) - 1;
}

// The font table (fonts[color][size]) filled with the two fonts, as the original's test fills it; the chat's colors.
PROBE void probe_ch_setup(const int32_t* colors) {
  for (int32_t c = 0; c < 10; ++c)
    for (int32_t k = 0; k < 3; ++k)
      guiFonts.fonts[c][k] = (c >= 8 && k == 2) ? nullptr : &wgFonts[(c / 2 + k) % 2];
  for (int32_t k = 0; k < 8; ++k) logFields.chatColor[k] = colors[k];
  testMultiPlayer().sessionManager = &testSessionPlayers({0, 1, 7, 12, 0x1234}, 0x1234);
  events.MPlayer = &testMultiPlayer();
}

// A splash screen made from a FIT file: its index among the made objects (-1 if the file did not open).
PROBE int32_t probe_ls_splash(const char* path) {
  FitIniFile fit;
  if (fit.open(path, READ, 0x32) != 0) return -1;
  auto* g = new MCSplashScreen;
  g->init(&fit);
  fit.close();
  g->setEventRoutine(wgLogEvent);
  wgMade.push_back(g);
  return int32_t(wgMade.size()) - 1;
}

// Which GenericScreenCallbacks entry (0 to 10, 11 Cancel) each of screen i's elements' buttons has installed (-1: none).
PROBE void probe_ls_callbacks(int32_t i, int32_t* out) {
  auto* g = static_cast<GenericScreen*>(wgMade[size_t(i)]);
  GenericScreenCallbacks& c = genericScreenCallbacks;
  void (*all[12])() = {c.newCampaign, c.saveScreen, c.loadScreen, c.showPreferences, c.connectScreen, c.replayCinema,
                       c.returnToGame, c.gameOverMan, c.loadGame, c.saveGame, c.deleteGame, logGenHooks.cancel};
  for (int32_t k = 0; k < g->numElements; ++k) {
    out[k] = -1;
    auto* b = dynamic_cast<lButton*>(g->elements[k]);
    if (!b || !b->callbackValue) continue;
    for (int32_t m = 0; m < 12; ++m)
      if (b->callbackValue->execRoutine == all[m]) out[k] = m;
    for (int32_t m = 0; m < 0x2a; ++m)
      if (splashHooks.menu[m] && b->callbackValue->execRoutine == splashHooks.menu[m]) out[k] = 100 + m;
  }
}

// MC1-248's: the two drop fonts the inventory blocks write in.
PROBE void probe_ivb_fonts() {
  guiFonts.yellowDropFont = &wgFonts[0];
  guiFonts.blueDropFont = &wgFonts[1];
  guiFonts.medWhiteFont = &wgFonts[1];
}

// MC1-230's: the sound and display the controls call, the Cancel key and the caret, logged as (7, bite), (8), (9) and
// the caret's 530 ms; the font table filled with the two fonts; the empty file's text.
// The game list's sessions: MPlayer (on) and its session manager, whose DirectPlay reports n sessions of 8 words
// each (the guid's four, the maximum, the players it says, the players enumerated, the name's index in lcNames); the
// deleted sessions none.
namespace {
const char* const lcNames[] = {"Alpha", "Bravo game", "c", "A session with a long name"};
std::vector<uint32_t> lcSessions;
struct LcDirectPlay : TestDirectPlay {
  int32_t EnumSessions(const DPSESSIONDESC2*, uint32_t, DPENUMSESSIONSCALLBACK2 callback, void* context,
                       uint32_t) override {
    for (size_t k = 0; k + 8 <= lcSessions.size(); k += 8) {
      DPSESSIONDESC2 d;
      d.dwSize = sizeof d;
      std::memcpy(&d.guidInstance, &lcSessions[k], 16);
      d.dwMaxPlayers = lcSessions[k + 4];
      d.dwCurrentPlayers = lcSessions[k + 5];
      d.lpszSessionNameA = lcNames[lcSessions[k + 7] & 3];
      uint32_t timeout = 0;
      if (!callback(&d, &timeout, 0, context)) break;
    }
    return DP_OK;
  }
  int32_t EnumPlayers(const LinkUpGuid* instance, DPENUMPLAYERSCALLBACK2 callback, void* context, uint32_t) override {
    for (size_t k = 0; k + 8 <= lcSessions.size(); k += 8) {
      if (!instance || std::memcmp(instance, &lcSessions[k], 16) != 0) continue;
      DPNAME name;
      for (uint32_t i = 0; i < lcSessions[k + 6]; ++i) callback(i + 1, DPPLAYERTYPE_PLAYER, &name, 0, context);
      break;
    }
    return DP_OK;
  }
};
LcDirectPlay lcDirectPlay;
}  // namespace
PROBE void probe_lc_sessions(int32_t on, int32_t n, const uint32_t* words) {
  lcSessions.assign(words, words + 8 * n);
  SessionManager& manager = testSessionClear();
  manager.directPlay = &lcDirectPlay;
  manager.GetSessions();
  testMultiPlayer().sessionManager = &manager;
  events.MPlayer = on ? &testMultiPlayer() : nullptr;
  nextDeletedSession = 0;
}

PROBE void probe_lc_setup() {
  wgMaskPosted = true;
  logGenHooks.playSample = [](uint32_t bite) {
    wgLog.insert(wgLog.end(), {7, int32_t(bite)});
    return int32_t(-1);
  };
  logGenHooks.updateDisplay = []() {
    wgLog.insert(wgLog.end(), {8});
    return int32_t(0);
  };
  logGenHooks.cancel = []() { wgLog.insert(wgLog.end(), {9}); };
  logGenHooks.caretBlinkTime = []() { return uint32_t(530); };
  for (int32_t k = 0; k < 30; ++k) (&guiFonts.fonts[0][0])[k] = &wgFonts[k % 2];
  EmptyFile = "<empty>";
  logDlgHooks.darken = [](lPort*) { wgLog.insert(wgLog.end(), {20}); };
  logMainHooks.killTheGame = [] { wgLog.insert(wgLog.end(), {2, 1}); };
  guiFonts.medBlackFont = &wgFonts[0];
  guiFonts.medWhiteFont = &wgFonts[1];
  guiFonts.medRedFont = &wgFonts[0];
  guiFonts.medBlueFont = &wgFonts[1];
}
