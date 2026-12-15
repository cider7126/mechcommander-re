// The original's L:\mcx\main.cpp.
#include "main.h"
#include "crt/fixed.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>
#include <sys/stat.h>
#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#elif defined(_M_X64) || defined(_M_IX86)
#include <intrin.h>
#endif

#include "Lib/File.h"
#include "Lib/writefolder.h"
#include "gui/events.h"
#include "Engine/elements.h"
#include "mission/scenario.h"

extern const char* ExceptionGameMsg;  // 0x0080bb04

int32_t languageOffset = 0;
uint32_t AblSymbolTableHeapSize = 0x19000;
uint32_t AblStackHeapSize = 0xa000;
uint32_t AblCodeHeapSize = 0x19000;
uint32_t AblRunTimeStackSize = 0x5000;
uint32_t AblMaxCodeBlockSize = 0x2800;
uint32_t AblMaxRegisteredModules = 200;
uint32_t AblMaxStaticVariables = 100;

// MCX.EXE 2.99.7.2601 @ 0x00759b30 ?ABLDebuggerPrintCallback@@YAXPAD@Z (ABLDebuggerPrintCallback)
void ABLDebuggerPrintCallback(char*) {}


namespace {

// FIX (A): the exe's string table, as LoadStringA would give it: each id's text in Windows-1252.
std::map<uint32_t, std::string> stringTable;

uint32_t le32(const std::vector<uint8_t>& b, size_t at) {
  return at + 4 <= b.size() ? uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 |
                                  uint32_t(b[at + 3]) << 24
                            : 0;
}
uint16_t le16(const std::vector<uint8_t>& b, size_t at) {
  return at + 2 <= b.size() ? uint16_t(b[at] | b[at + 1] << 8) : 0;
}

char toAnsi(uint16_t u) {
  static const uint16_t high[32] = {0x20ac, 0,      0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
                                    0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017d, 0,
                                    0,      0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
                                    0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0,      0x017e, 0x0178};
  if (u < 0x80 || (u >= 0xa0 && u <= 0xff)) return char(u);
  for (int i = 0; i < 32; i++)
    if (high[i] == u && u) return char(0x80 + i);
  return '?';
}

}

bool loadStringResources(const char* exePath) {
  std::ifstream in(exePath, std::ios::binary);
  if (!in) return false;
  std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (b.size() < 0x40 || b[0] != 'M' || b[1] != 'Z') return false;
  size_t pe = le32(b, 0x3c);
  if (le32(b, pe) != 0x00004550) return false;
  size_t fileHeader = pe + 4;
  uint16_t numSections = le16(b, fileHeader + 2);
  uint16_t optSize = le16(b, fileHeader + 16);
  size_t opt = fileHeader + 20;
  if (le16(b, opt) != 0x10b) return false;
  uint32_t rsrcRva = le32(b, opt + 96 + 2 * 8);
  size_t sections = opt + optSize;
  auto fileAt = [&](uint32_t rva) -> size_t {
    for (uint16_t i = 0; i < numSections; i++) {
      size_t s = sections + 40 * size_t(i);
      uint32_t va = le32(b, s + 12), vsize = le32(b, s + 8), raw = le32(b, s + 20), rawSize = le32(b, s + 16);
      uint32_t span = vsize > rawSize ? vsize : rawSize;
      if (rva >= va && rva < va + span) return raw + (rva - va);
    }
    return 0;
  };
  size_t root = fileAt(rsrcRva);
  if (!rsrcRva || !root) return false;
  auto entries = [&](size_t dir, auto&& each) {
    uint16_t n = uint16_t(le16(b, dir + 12) + le16(b, dir + 14));
    for (uint16_t i = 0; i < n; i++) {
      size_t e = dir + 16 + 8 * size_t(i);
      if (!each(le32(b, e), le32(b, e + 4))) break;
    }
  };
  stringTable.clear();
  entries(root, [&](uint32_t type, uint32_t typeAt) {
    if (type != 6 || !(typeAt & 0x80000000)) return true;
    entries(root + (typeAt & 0x7fffffff), [&](uint32_t block, uint32_t blockAt) {
      if ((block & 0x80000000) || !(blockAt & 0x80000000)) return true;
      entries(root + (blockAt & 0x7fffffff), [&](uint32_t, uint32_t langAt) {
        if (langAt & 0x80000000) return false;
        size_t data = root + langAt;
        size_t at = fileAt(le32(b, data));
        size_t end = at + le32(b, data + 4);
        for (uint32_t i = 0; i < 16 && at + 2 <= end; i++) {
          uint16_t len = le16(b, at);
          at += 2;
          if (len) {
            std::string s;
            for (uint16_t k = 0; k < len && at + 2 <= end; k++, at += 2) s += toAnsi(le16(b, at));
            stringTable[(block - 1) * 16 + i] = s;
          }
        }
        return false;
      });
      return true;
    });
    return false;
  });
  return !stringTable.empty();
}

// MCX.EXE 2.99.7.2601 @ 0x0075aa30 ?cLoadString@@YAJPAUHINSTANCE__@@IPADH@Z (cLoadString)
int cLoadString(void* /*instance*/, uint32_t id, char* buffer, int bufferSize) {
  uint32_t uID = id + uint32_t(languageOffset);
  if (bufferSize > 0) std::memset(buffer, 0, size_t(bufferSize));
  // LoadStringA (FIX (A)): the text cut to fit, always ended.
  auto it = stringTable.find(uID & 0xffff);
  if (it == stringTable.end() || bufferSize <= 0) return 0;
  size_t n = it->second.size();
  if (n > size_t(bufferSize - 1)) n = size_t(bufferSize - 1);
  std::memcpy(buffer, it->second.data(), n);
  buffer[n] = 0;
  return int(n);
}


AssertState assertState;

namespace {
void noMovies() {}
const char* noSymbol(uint32_t) { return ""; }
uint32_t noAddress() { return 0; }
void noDetails(FixedLengthString&) {}
void reportOnStderr(const char* report, uint32_t) {
  std::fputs(report, stderr);
  std::fputc('\n', stderr);
  assertState.errorReturn = 0;
}
void nothing() {}
int quitAgain() { return 1; }
void exitNow(int code) { std::_Exit(code); }
}

AssertHooks assertHooks = {noMovies,  noSymbol,  noSymbol,  noAddress,      nothing, noAddress, noDetails,
                           GetMachineDetails, GetGameDetails, reportOnStderr, nothing, quitAgain, nothing,   exitNow, nothing};

// MCX.EXE 2.99.7.2601 @ 0x0075d740 (FixedLengthString::operator<<)
// FIX (A): docs/fixes.md (FixedLengthString).
FixedLengthString& FixedLengthString::operator<<(const char* s) {
  if (!s || size <= 0) return *this;
  int32_t n = int32_t(std::strlen(s) + 1);
  if (length + n > size) n = size - length;
  std::memcpy(text + length, s, size_t(n));
  length = length + n - 1;
  text[length] = 0;
  return *this;
}

// MCX.EXE 2.99.7.2601 @ 0x0075cb50 ?Hex8Number@@YAPADH@Z (Hex8Number): one shared buffer
const char* Hex8Number(int32_t value) {
  static char text[16];
  std::snprintf(text, sizeof text, "0x%08X", uint32_t(value));
  return text;
}

namespace {
char gameDetailsBuffer[0x400] = "";  // 0x0080b868
}
// MCX.EXE 2.99.7.2601 @ 0x0075e130 (GameDetailsText's constructor: a 0x400-byte buffer, empty)
// MCX.EXE 2.99.7.2601 @ 0x0075e170 (GameDetailsText's exit destructor: frees the buffer)
FixedLengthString GameDetailsText = {0x400, 0, gameDetailsBuffer};  // 0x0080b860

FixedLengthString& FixedLengthString::operator<<(int32_t value) {
  char digits[0x20];
  std::snprintf(digits, sizeof digits, "%d", value);  // 0x007628b3 _itoa
  return *this << digits;
}

float MultiplayBroadcastFrequencies[4] = {};  // 0x007a9e18

namespace {
const char* const kDay[7] = {"Sunday", "Monday", "Tuesday", "Wedensday", "Thursday", "Friday", "Saturday"};  // 0x007a5eb4

bool localClock(CrashTime* t) {
  const std::time_t now = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  if (localtime_s(&tm, &now) != 0) return false;
#else
  if (localtime_r(&now, &tm) == nullptr) return false;
#endif
  *t = {uint16_t(tm.tm_year + 1900), uint16_t(tm.tm_mon + 1), uint16_t(tm.tm_wday), uint16_t(tm.tm_mday),
        uint16_t(tm.tm_hour),        uint16_t(tm.tm_min),     uint16_t(tm.tm_sec)};
  return true;
}

const char* noPath() { return nullptr; }

bool exeClock(CrashTime* t) {
  const char* path = crashHooks.exePath ? crashHooks.exePath() : nullptr;
  if (path == nullptr) return false;
  struct stat info{};
  if (stat(path, &info) != 0) return false;
  const std::time_t modified = info.st_mtime;
  std::tm tm{};
#ifdef _WIN32
  if (localtime_s(&tm, &modified) != 0) return false;
#else
  if (localtime_r(&modified, &tm) == nullptr) return false;
#endif
  *t = {uint16_t(tm.tm_year + 1900), uint16_t(tm.tm_mon + 1), uint16_t(tm.tm_wday), uint16_t(tm.tm_mday),
        uint16_t(tm.tm_hour),        uint16_t(tm.tm_min),     uint16_t(tm.tm_sec)};
  return true;
}

uint32_t sinceBoot() {
  return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch()).count());
}

void noMemory(CrashMemory* m) { *m = CrashMemory{}; }
const char* emptyText() { return ""; }

const char* userNameFromEnvironment() {
  for (const char* key : {"USERNAME", "USER", "LOGNAME"})
    if (const char* v = std::getenv(key)) return v;
  return "";
}
const char* machineNameFromEnvironment() {
  for (const char* key : {"COMPUTERNAME", "HOSTNAME"})
    if (const char* v = std::getenv(key)) return v;
  return "";
}

const char* formatTime(char* out, size_t size, const CrashTime& t) {
  std::snprintf(out, size, "%02d:%02d:%02d %s %d/%d/%d", t.hour, t.minute, t.second, kDay[t.dayOfWeek % 7], t.month,
                t.day, t.year);
  return out;
}
}  // namespace

CrashHooks crashHooks = {localClock, exeClock, sinceBoot, noMemory, noPath, GetProcessor,
                         userNameFromEnvironment, machineNameFromEnvironment, emptyText, emptyText};

// MCX.EXE 2.99.7.2601 @ 0x0075cb80 ?DecNumber@@YAPADH@Z (DecNumber)
const char* DecNumber(int32_t value) {
  static char text[0x40];  // 0x0080b4e4
  char digits[0x20];
  int32_t at = 0, count = 0;
  const int32_t megabytes = value / 0x100000;
  int32_t rest = value;
  do {
    digits[at++] = char(rest % 10 + 0x30);
    ++count;
    if (count % 3 == 0) digits[at++] = ',';
    rest /= 10;
  } while (rest != 0);
  if (digits[at - 1] == ',') --at;
  digits[at] = 0;
  for (int32_t i = 0, j = at - 1; i < j; ++i, --j) std::swap(digits[i], digits[j]);  // 0x007787a0 _strrev
  std::snprintf(text, sizeof text, "%s bytes  (%d Meg)", digits, megabytes);
  return text;
}

// MCX.EXE 2.99.7.2601 @ 0x0075ceb0 ?GetSyetemTime@@YAPADXZ (GetSyetemTime)
const char* GetSyetemTime() {
  static char text[0x40];  // 0x0080aaa0
  const uint32_t ms = crashHooks.bootMilliseconds();
  const uint32_t hours = ms / 3600000u;
  uint32_t rest = ms - hours * 3600000u;
  const uint32_t minutes = rest / 60000u;
  rest -= minutes * 60000u;
  std::snprintf(text, sizeof text, "%dh %dm %ds", int(hours), int(minutes), int(rest / 1000u));
  return text;
}

// MCX.EXE 2.99.7.2601 @ 0x0075cf40 ?GetTime@@YAPADXZ (GetTime)
const char* GetTime() {
  static char text[0x80];  // 0x0080b81c
  CrashTime t;
  if (!crashHooks.localTime(&t)) t = CrashTime{};
  return formatTime(text, sizeof text, t);
}

// MCX.EXE 2.99.7.2601 @ 0x0075cfc0 ?GetExeTime@@YAPADXZ (GetExeTime)
const char* GetExeTime() {
  static char text[0x80];  // 0x0080b524
  CrashTime t;
  if (!crashHooks.exeTime(&t)) t = CrashTime{};
  return formatTime(text, sizeof text, t);
}

// MCX.EXE 2.99.7.2601 @ 0x0075cc20 ?GetProcessor@@YAPADXZ (GetProcessor)
// FIX (A): docs/fixes.md (GetProcessor).
const char* ProcessorText(const ProcessorId& id) {
  static char text[0x80];  // 0x0080ba88
  if (id.cpuid == 0) {
    if (id.noCpuidClass == 0) return "No CPUID - not a 486 or above processor";   // 0x007a6690
    if (id.noCpuidClass == 1) return "No CPUID - At least a 486 or better processor";  // 0x007a6660
    if (id.noCpuidClass == 2) return "No CPUID - Cyrix 6x86 processor";           // 0x007a6640
  }
  std::snprintf(text, sizeof text, "%s", id.vendor);
  const int32_t model = int32_t(int8_t(id.signature & 0xff)) >> 4;  // 0x0075cd45
  const uint32_t family = ((id.signature >> 8) & 0x3f) & 0xf;
  const char* parts[4] = {};
  if (family == 5) parts[0] = " Pentium";               // 0x007a6634
  if (family == 6) parts[0] = model == 1 ? " Pentium Pro" : " Pentium II";  // 0x007a6624, 0x007a6618
  parts[1] = (id.features & 0x800000) ? " MMX" : " NON-MMX";               // 0x007a6610, 0x007a6604
  switch (id.cacheWord & 0xff) {
    case 0x40: parts[2] = " NO L2 cache"; break;  // 0x007a65f4
    case 0x41: parts[2] = " 128K cache"; break;   // 0x007a65e8
    case 0x42: parts[2] = " 256K cache"; break;   // 0x007a65dc
    case 0x43: parts[2] = " 512K cache"; break;   // 0x007a65d0
    case 0x44: parts[2] = " 1024K cache"; break;  // 0x007a65c0
    case 0x45: parts[2] = " 2048K cache"; break;  // 0x007a65b0
    default: break;
  }
  for (const char* part : parts)
    if (part != nullptr) std::strncat(text, part, sizeof text - std::strlen(text) - 1);
  return text;
}

const char* GetProcessor() {
  ProcessorId id;
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
  uint32_t r[4];
  auto cpuid = [&](uint32_t leaf) {
#if defined(_MSC_VER)
    int v[4];
    __cpuid(v, int(leaf));
    for (int i = 0; i < 4; ++i) r[i] = uint32_t(v[i]);
#else
    __cpuid(leaf, r[0], r[1], r[2], r[3]);
#endif
  };
  cpuid(0);
  std::memcpy(id.vendor, &r[1], 4);
  std::memcpy(id.vendor + 4, &r[3], 4);
  std::memcpy(id.vendor + 8, &r[2], 4);
  id.cpuid = 1;
  cpuid(1);
  id.signature = r[0];
  id.features = r[3];
  cpuid(2);
  id.cacheWord = r[3];
#else
  return "No CPUID - not an x86 processor";
#endif
  return ProcessorText(id);
}

// MCX.EXE 2.99.7.2601 @ 0x0075d7b0 ?GetMachineDetails@@YAXAAVFixedLengthString@@@Z (GetMachineDetails)
// FIX (A): docs/fixes.md (GetMachineDetails).
void GetMachineDetails(FixedLengthString& out) {
  CrashMemory m;
  crashHooks.memoryStatus(&m);
  out << "\nMachine Details\n===============";
  out << "\nExecutable name           : ";
  out << (crashHooks.exePath ? crashHooks.exePath() : nullptr);
  out << "\nCurrent time, date        : ";
  out << GetTime();
  out << "\nExecutable time, date     : ";
  out << GetExeTime();
  out << "\nUser name                 : " << crashHooks.userName();
  out << "\nMachine name              : " << crashHooks.machineName();
  out << "\nProcessor                 : " << crashHooks.processor();
  out << "\nOperating system          : " << crashHooks.operatingSystem();
  out << "\nVersion                   : " << crashHooks.operatingSystemVersion();
  out << "\nTime since booted         : " << GetSyetemTime();
  out << "\nPhysical memory           : " << DecNumber(int32_t(m.totalPhys));
  out << "\nAvailable physical memory : " << DecNumber(int32_t(m.availPhys));
  out << "\nSwapfile size             : " << DecNumber(int32_t(m.totalPageFile));
  out << "\nSwapfile available        : " << DecNumber(int32_t(m.availPageFile));
  out << "\nVirtual memory            : " << DecNumber(int32_t(m.totalVirtual));
  out << "\nAvailable virtual memory  : " << DecNumber(int32_t(m.availVirtual));
  out << "\nMemory load               : ";
  out << int32_t(m.load) << "%\n";
}

// MCX.EXE 2.99.7.2601 @ 0x0075e180 ?GetGameDetails@@YAXAAVFixedLengthString@@@Z (GetGameDetails)
void GetGameDetails(FixedLengthString& out) {
  char line[0x100];
  out << "\nInformation returned by Game\n============================\n";
  out << "\n";
  std::snprintf(line, sizeof line, "ScenarioTime: %s\nScenarioTurn: %d\n",
                crtFixedZeroPad(double(events.scenarioTime), 6, 2).c_str(), events.turn);
  out << line;
  std::snprintf(line, sizeof line,
                "MoverUpdateFreq: %s\nTurretUpdateFreq: %s\nWorldStateUpdateFreq: %s\nWeaponFireUpdateFreq: %s\n",
                crtFixedZeroPad(double(MultiplayBroadcastFrequencies[0]), 6, 2).c_str(),
                crtFixedZeroPad(double(MultiplayBroadcastFrequencies[1]), 6, 2).c_str(),
                crtFixedZeroPad(double(MultiplayBroadcastFrequencies[2]), 6, 2).c_str(),
                crtFixedZeroPad(double(MultiplayBroadcastFrequencies[3]), 6, 2).c_str());
  out << line;
  out << "MissionAppName : ";
  out << missionAppName;
  out << "\n";
  out << "DrawingVFXElement : " << CurrentVFX() << "\n";
  out << "VFXType : " << CurrentVFX2() << "\n";
  out << GameDetailsText.text;
  out << ExceptionGameMsg;
}

// MCX.EXE 2.99.7.2601 @ 0x0075ca00 ?GetFullErrorMessage@@YAPADPAUHWND__@@@Z (GetFullErrorMessage)
// FIX (A): docs/fixes.md (GetFullErrorMessage).
char* GetFullErrorMessage(const char* notes) {
  const char* message = assertState.errorMessage;
  const char* const head = "User Notes\n==========\n";    // 0x007a6568
  const char* const details = "\n\nDetails\n=======\n";  // 0x007a6580
  const size_t size = (notes ? std::strlen(notes) : 0) + std::strlen(message) + std::strlen(head) + std::strlen(details) + 0x10;
  char* full = static_cast<char*>(std::malloc(size));
  if (notes == nullptr) {
    std::strcpy(full, message);
    return full;
  }
  std::strcpy(full, head);
  std::strcat(full, notes);
  std::strcat(full, details);
  std::strcat(full, message);
  return full;
}

// MCX.EXE 2.99.7.2601 @ 0x0075e4d0 ?GetLineFromFile@@YAPADPADH@Z (GetLineFromFile)
// FIX (A): docs/fixes.md (GetLineFromFile).
const char* GetLineFromFile(const char* path, int32_t line) {
  static char text[0x100];  // 0x0080aa44
  std::ifstream in(path, std::ios::binary);
  if (!in) return "Cannot find source file\n";  // 0x007a6cbc
  std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  data.push_back(0);
  const char* p = data.data();
  const char* const end = p + data.size() - 1;
  while (p < end && line > 1) {
    if (*p != '\n') {
      while (p < end) {
        const char next = p[1];
        ++p;
        if (next == '\n') break;
      }
    }
    ++p;
    --line;
  }
  while ((*p == ' ' || *p == '\t') && p < end) ++p;
  char* at = text;
  while (*p != '\n' && *p != '\r' && p < end) {
    *at++ = *p == '\t' ? ' ' : *p;
    ++p;
    if (at > text + 0xfc) break;
    if (*p == '\n') break;
  }
  *at++ = '\n';
  *at = 0;
  return text;
}

// MCX.EXE 2.99.7.2601 @ 0x0075e5f0 ?GetLogFile@@YAPADXZ (GetLogFile)
const char* GetLogFile() { return nullptr; }

// MCX.EXE 2.99.7.2601 @ 0x0075f340 ?GetExceptionMessage@@YAXPADH@Z (GetExceptionMessage)
void GetExceptionMessage(char* out, int32_t code) {
  const char* text = nullptr;
  switch (uint32_t(code)) {
    case 0x80000001: text = "Attempt to Access Guard Page"; break;  // 0x007a7008
    case 0x80000002: text = "Data Misaligned"; break;              // 0x007a7028
    case 0x80000003: text = "Hit Breakpoint"; break;               // 0x007a6ff8
    case 0x80000004: text = "Processor in Single Step Mode"; break;  // 0x007a6fc4
    case 0xc0000005: text = "Access violation"; break;             // 0x007a6fe4
    case 0xc0000006: text = "Page Fault"; break;                   // 0x007a6fb8
    case 0xc000001d: text = "Attempt to Exceute Illegal Instruction"; break;  // 0x007a6f70
    case 0xc0000025: text = "Exceptioned During an Exception."; break;  // 0x007a6f34
    case 0xc0000026: text = "Badly Handled Exception"; break;      // 0x007a6f58
    case 0xc000008c: text = "Accessed Array Out of Bounds"; break;  // 0x007a6f98
    case 0xc000008d: text = "FPU Denormal Operand"; break;         // 0x007a6f1c
    case 0xc000008e: text = "FPU Div By Zero"; break;              // 0x007a6f0c
    case 0xc000008f: text = "FPU Inexact Result"; break;           // 0x007a6ef8
    case 0xc0000090: text = "FPU Invalid Operation"; break;        // 0x007a6ee0
    case 0xc0000091: text = "FPU Overflow"; break;                 // 0x007a6ed0
    case 0xc0000092: text = "FPU Stack Fault"; break;              // 0x007a6ec0
    case 0xc0000093: text = "FPU Underflow"; break;                // 0x007a6eb0
    case 0xc0000094: text = "Integer Div By Zero"; break;          // 0x007a6e9c
    case 0xc0000095: text = "Integer Overflow"; break;             // 0x007a6e88
    case 0xc0000096: text = "Attempt to Execute Instruction in Wrong Ring"; break;  // 0x007a6e58
    case 0xc00000fd: text = "Stack Overflow"; break;               // 0x007a6e48
    default: break;
  }
  if (text != nullptr) std::strcpy(out, text);
  else std::sprintf(out, "Unknown exception code 0x%08X", uint32_t(code));  // 0x007a6e28
}

// MCX.EXE 2.99.7.2601 @ 0x0075e750 ?FatalShutDown@@YAXXZ (FatalShutDown)
// FIX (A): docs/fixes.md (FatalShutDown).
void FatalShutDown() {
  // 0x0075e754 to 0x0075e792: the screen saver, low power and power off timeouts back (SystemParametersInfoA): userInit
  // never changed them.
  // 0x0075e794: DestroyImageHlp 0x0075c040. 0x0075e799 to 0x0075e7ed: the registry's NoDriveTypeAutoRun back (RegOpenKeyExA,
  // RegSetValueExA, RegFlushKey, RegCloseKey): neither was set.
}

// MCX.EXE 2.99.7.2601 @ 0x0075e800 ?AssertTest@@YAHHPAD@Z (AssertTest)
int AssertTest(uint32_t flags, const char* text) {
  AssertState& s = assertState;
  if (s.inAssert) {
    if (assertHooks.reentered() == 1) assertHooks.exitGame(1);
    assertHooks.debugBreak();
    return 0;
  }
  s.errorFlags = flags;
  s.inAssert = true;
  s.exceptionText = text;
  assertHooks.stopMovies();
  const char* symbol = assertHooks.symbolFromAddress(s.savedEip);
  const char* location = assertHooks.locationFromAddress(s.savedEip);
  {
    File first;
    first.create(inWriteFolder("default.1st").c_str());  // FIX (A): the write folder, not the game's (docs/fixes.md)
    first.writeLine(symbol);
    first.writeLine(location);
    if (text) first.writeLine(text);
    first.close();
  }
  if (flags & ERR_CAPTURE) s.savedEip = assertHooks.captureAddress();
  assertHooks.initStackWalk();
  assertHooks.walkStack();
  if (flags & ERR_WALK_ONCE) s.savedEip = assertHooks.walkStack();
  if (flags & ERR_WALK_TWICE) s.savedEip = assertHooks.walkStack();

  FixedLengthString report{0x2000, 0, new char[0x2000]};
  report.text[0] = 0;
  if (flags & ERR_TITLED) report << s.errorTitle << " : " << text << "\n";
  else s.errorTitle = "ERROR";
  if (flags & ERR_ASSERT) {
    s.errorTitle = "ASSERT";
    report << "ASSERT" << " (" << text << ")\n";
  }
  if (flags & ERR_VERIFY) {
    s.errorTitle = "VERIFY";
    report << "VERIFY" << " (" << text << ")\n";
  }
  if (flags & ERR_EXCEPTION) {
    s.errorTitle = "EXCEPTION";
    report << "EXCEPTION" << " (" << text << ")\n";
  }
  if (flags & ERR_USER_BREAK) {
    s.errorTitle = "USER BREAK";
    report << "USER BREAK" << "\n";
  } else {
    FixedLengthString summary{0x100, 0, new char[0x100]};
    summary.text[0] = 0;
    if (flags & ERR_EXCEPTION)
      summary << "\n" << location << " : " << s.errorTitle << " : " << text << "'\n\n";
    else
      summary << "\n" << location << " : (" << Hex8Number(int32_t(s.savedEip)) << ") - " << s.errorTitle << " : " << text
              << "'\n\n";
    report << "Address  : " << Hex8Number(int32_t(s.savedEip));
    if (symbol && location && *symbol && *location)
      report << "\nLocation : " << symbol << "\nFile     : " << location << "\n\n";
    else
      report << "\nLocation : No .PDB file found\nFile     : No .PDB file found\n\n";
    assertHooks.processorDetails(report);
    delete[] summary.text;
  }
  assertHooks.machineDetails(report);
  assertHooks.gameDetails(report);
  {
    File err;
    err.create(inWriteFolder("default.err").c_str());  // FIX (A), as default.1st
    err.writeLine(report.text);
    err.close();
  }
  s.errorMessage = report.text;
  assertHooks.showDialog(report.text, flags);
  if (s.errorReturn == ERROR_RETURN_CONTINUE) {
    s.inAssert = false;
    s.errorMessage = nullptr;
    delete[] report.text;
    return 1;
  }
  if (s.errorReturn == ERROR_RETURN_IGNORE) {
    assertHooks.hideCursor();
    s.inAssert = false;
    s.errorMessage = nullptr;
    delete[] report.text;
    return 0;
  }
  assertHooks.shutdown();
  assertHooks.exitGame(1);
  delete[] report.text;
  s.errorMessage = nullptr;
  s.inAssert = false;
  return 0;
}
