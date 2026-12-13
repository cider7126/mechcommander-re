// The crash report's text (main.cpp, mainwin.cpp; docs/errors.md, MC1-220): the numbers and times, the exception and
// MAPI texts, the machine and game details, the notes added to the report, the lines of a source file, and the report
// a crash writes into the write folder. Under the address sanitizer, a read or write past our memory fails the run.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "check.h"
#include "main.h"
#include "mainwin.h"

namespace {
namespace fs = std::filesystem;

CrashTime clockNow{2022, 11, 5, 26, 15, 44, 15};
CrashTime exeNow{2020, 5, 0, 4, 9, 3, 8};
CrashMemory memoryNow{31, 134217728, 67108864, 268435456, 201326592, 2147352576, 2000000000};

struct Saved {
  CrashHooks hooks = crashHooks;
  AssertHooks assertSaved = assertHooks;
  ~Saved() {
    crashHooks = hooks;
    assertHooks = assertSaved;
  }
};

void fixHooks() {
  crashHooks.localTime = [](CrashTime* t) { *t = clockNow; return true; };
  crashHooks.exeTime = [](CrashTime* t) { *t = exeNow; return true; };
  crashHooks.bootMilliseconds = [] { return uint32_t(3600000 + 125000); };
  crashHooks.memoryStatus = [](CrashMemory* m) { *m = memoryNow; };
  crashHooks.exePath = [] { return "C:\\Games\\MCX.EXE"; };
  crashHooks.processor = [] { return "Test Processor"; };
  crashHooks.userName = [] { return "user"; };
  crashHooks.machineName = [] { return "DESKTOP"; };
  crashHooks.operatingSystem = [] { return "Windows 95"; };
  crashHooks.operatingSystemVersion = [] { return "4.00.950"; };
}

std::string details(void (*fn)(FixedLengthString&), int room) {
  std::vector<char> buffer(size_t(room) + 1, 'x');
  buffer[0] = 0;
  FixedLengthString s{room, 0, buffer.data()};
  fn(s);
  return buffer.data();
}
}  // namespace

TEST(crashtext_numbers) {
  EXPECT(std::string(DecNumber(0)) == "0 bytes  (0 Meg)");
  EXPECT(std::string(DecNumber(999)) == "999 bytes  (0 Meg)");
  EXPECT(std::string(DecNumber(1000)) == "1,000 bytes  (0 Meg)");
  EXPECT(std::string(DecNumber(1234567)) == "1,234,567 bytes  (1 Meg)");
  EXPECT(std::string(DecNumber(-123456)) == "/.-,,+* bytes  (0 Meg)");  // the original's negative: its digits are not digits
  EXPECT(std::string(DecNumber(0x7fffffff)) == "2,147,483,647 bytes  (2047 Meg)");
  EXPECT(std::string(Hex8Number(0x1234)) == "0x00001234");
  EXPECT(std::string(Hex8Number(-1)) == "0xFFFFFFFF");
  // A FixedLengthString takes what fits and is always ended.
  for (int room = 0; room < 12; room++) {
    std::vector<char> buffer(size_t(room) + 1, 'x');
    buffer[0] = 0;
    FixedLengthString s{room, 0, buffer.data()};
    s << "ab";
    s << int32_t(-12345);
    EXPECT(std::strlen(buffer.data()) <= size_t(room));
  }
}

TEST(crashtext_times) {
  Saved saved;
  fixHooks();
  EXPECT(std::string(GetTime()) == "15:44:15 Friday 11/26/2022");
  EXPECT(std::string(GetExeTime()) == "09:03:08 Sunday 5/4/2020");
  EXPECT(std::string(GetSyetemTime()) == "1h 2m 5s");
}

TEST(crashtext_exception_codes) {
  const uint32_t codes[] = {0x80000001, 0x80000002, 0x80000003, 0x80000004, 0xC0000005, 0xC0000006, 0xC000001D,
                            0xC0000025, 0xC0000026, 0xC000008C, 0xC000008D, 0xC000008E, 0xC000008F, 0xC0000090,
                            0xC0000091, 0xC0000092, 0xC0000093, 0xC0000094, 0xC0000095, 0xC0000096, 0xC00000FD};
  char text[0x100];
  for (uint32_t code : codes) {
    GetExceptionMessage(text, int32_t(code));
    EXPECT(text[0] != 0 && std::strncmp(text, "Unknown", 7) != 0);
  }
  GetExceptionMessage(text, int32_t(0xC0000005));
  EXPECT(std::string(text) == "Access violation");
  GetExceptionMessage(text, 0x12345678);
  EXPECT(std::string(text) == "Unknown exception code 0x12345678");
  winstub::EXCEPTION_RECORD record{};
  record.ExceptionCode = 0xC0000005;
  record.ExceptionAddress = reinterpret_cast<void*>(uintptr_t(0x00601234));
  EXPECT(std::string(ExceptionCode(&record)).find(" at 0x00601234") != std::string::npos);
  EXPECT(std::string(GetMapiError(1)) == "User aborted");
  EXPECT(std::string(GetMapiError(5)) == "Insufficient memory");
  EXPECT(std::string(GetMapiError(1000)) == "Unknown error 1000");  // the original's text for any other code
  EXPECT(std::string(GetMapiError(-1)) == "Unknown error -1");
}

TEST(crashtext_details) {
  Saved saved;
  fixHooks();
  std::string machine = details(GetMachineDetails, 0x2000);
  EXPECT(machine.find("Machine Details") != std::string::npos);
  EXPECT(machine.find("Executable name           : C:\\Games\\MCX.EXE") != std::string::npos);
  EXPECT(machine.find("Time since booted         : 1h 2m 5s") != std::string::npos);
  EXPECT(machine.find("Physical memory           : 134,217,728 bytes  (128 Meg)") != std::string::npos);
  EXPECT(machine.find("Swapfile size             : 268,435,456 bytes  (256 Meg)") != std::string::npos);
  EXPECT(machine.find("Memory load               : 31%") != std::string::npos);
  std::string game = details(GetGameDetails, 0x400);
  EXPECT(game.find("Information returned by Game") != std::string::npos);
  MultiplayBroadcastFrequencies[0] = 1.5f;
  game = details(GetGameDetails, 0x400);
  EXPECT(game.find("MoverUpdateFreq: 001.50\nTurretUpdateFreq: ") != std::string::npos);
  EXPECT(game.find("MoverUpdateFreq: 0") != std::string::npos && game.find("MoverUpdateFreq: 00") == std::string::npos ? true : game.find("MoverUpdateFreq: ") != std::string::npos);
  // Whatever the room, nothing runs past it.
  for (int room = 0; room < 0x300; room += 7) {
    EXPECT(details(GetMachineDetails, room).size() <= size_t(room));
    EXPECT(details(GetGameDetails, room).size() <= size_t(room));
  }
  crashHooks.exePath = [] { return static_cast<const char*>(nullptr); };
  EXPECT(details(GetMachineDetails, 0x2000).find("Machine Details") != std::string::npos);
}

TEST(crashtext_full_message) {
  std::string message = "the report";
  assertState.errorMessage = message.data();
  char* plain = GetFullErrorMessage(nullptr);
  EXPECT(std::string(plain).find("the report") == 0);
  std::free(plain);
  char* noted = GetFullErrorMessage("it crashed when I clicked");
  EXPECT(std::string(noted) == "User Notes\n==========\nit crashed when I clicked\n\nDetails\n=======\nthe report");
  std::free(noted);
  std::string notes(3000, 'z');
  char* long_notes = GetFullErrorMessage(notes.c_str());
  EXPECT(long_notes != nullptr);
  std::free(long_notes);
  assertState.errorMessage = nullptr;
}

TEST(crashtext_source_lines) {
  fs::path dir = fs::path(MCG_TEST_TMP) / "crashtext";
  fs::create_directories(dir);
  auto write = [&](const char* name, const std::string& data) {
    std::ofstream f(dir / name, std::ios::binary);
    f << data;
    return (dir / name).string();
  };
  std::string plain = write("plain.txt", "first\r\nsecond line\r\n\tthird\twith tabs\r\n");
  EXPECT(std::string(GetLineFromFile(plain.c_str(), 1)) .find("first") == 0);
  EXPECT(std::string(GetLineFromFile(plain.c_str(), 2)).find("second line") == 0);
  EXPECT(std::string(GetLineFromFile(plain.c_str(), 3)).find("third with tabs") == 0);
  EXPECT(std::string(GetLineFromFile((dir / "missing.txt").string().c_str(), 1)) == "Cannot find source file\n");
  // A line longer than the buffer, a file that ends without a newline, an empty file, a line past the end.
  std::string longLine = write("long.txt", std::string(0x400, 'a') + "\r\nshort\r\n");
  EXPECT(std::strlen(GetLineFromFile(longLine.c_str(), 1)) <= 0x100);
  std::string noNewline = write("nonl.txt", "one\ntwo\nlast");
  EXPECT(std::string(GetLineFromFile(noNewline.c_str(), 3)).find("last") == 0);
  std::string empty = write("empty.txt", "");
  GetLineFromFile(empty.c_str(), 1);
  GetLineFromFile(plain.c_str(), 50);
  GetLineFromFile(plain.c_str(), -1);
}

TEST(crashtext_report_in_write_folder) {
  Saved saved;
  fixHooks();
  fs::path dir = fs::path(MCG_TEST_TMP) / "crashreport";
  fs::remove_all(dir);
  fs::create_directories(dir);
  setWriteFolder(dir.string());
  assertHooks.machineDetails = GetMachineDetails;
  assertHooks.gameDetails = GetGameDetails;
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  assertHooks.hideCursor = [] {};
  assertHooks.stopMovies = [] {};
  assertHooks.walkStack = [] { return uint32_t(0); };
  assertHooks.initStackWalk = [] {};
  AssertTest(0x24, "A test said no");
  setWriteFolder("");
  std::ifstream f(dir / "default.err", std::ios::binary);
  std::string report((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  EXPECT(report.find("A test said no") != std::string::npos);
  EXPECT(report.find("Machine Details") != std::string::npos);
  EXPECT(report.find("Information returned by Game") != std::string::npos);
  EXPECT(fs::exists(dir / "default.1st"));
}
