// The shell where the port leaves the original (FIX (A), docs/shell.md): the command line's words past the frame,
// the single-copy lock and the error report's folder. Run under the address sanitizer too.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Lib/writefolder.h"
#include "check.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/instance.h"
#include "main.h"
#include "mission/scenario.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define WinMain WinMainOfWindowsH  // asystem.h declares the port's WinMain(char*)
#include <windows.h>
#undef WinMain
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace {

struct Parsed {
  std::vector<char> line;
  bool network = false;
  std::string address;
};

Parsed parse(const std::string& text) {
  static Parsed* current = nullptr;
  Parsed p;
  p.line.assign(text.begin(), text.end());
  p.line.push_back('\0');
  current = &p;
  shell.globalGameSegment = 0;
  const auto savedStart = gameHooks.startMultiplayerGame;
  gameHooks.startMultiplayerGame = [](char* a) {
    current->network = true;
    const char* b = current->line.data();
    current->address = a >= b && a <= b + current->line.size() ? a : "<not a word>";
    return int32_t(0);
  };
  ParseCommandLine(p.line.data());
  gameHooks.startMultiplayerGame = savedStart;
  delete[] shell.startupPakFile;
  shell.startupPakFile = nullptr;
  return p;
}

std::string words(int n, const char* last = nullptr) {
  std::string s;
  for (int i = 1; i <= n; ++i) {
    if (i > 1) s += ' ';
    s += (last && i == n) ? last : "w" + std::to_string(i);
  }
  return s;
}

}  // namespace

// 32 words and more: the 31st to 33rd fill the frame's three locals (32 start a network game at the 31st word, as in
// the original); from the 33rd the original read a number as a word, and from the 34th wrote over its return address.
// The port splits every word and stops there.
TEST(shell_command_line_frame) {
  for (int n : {29, 30, 31}) {
    Parsed p = parse(words(n));
    EXPECT(!p.network);
  }
  for (int n : {32, 33, 34, 40, 200}) {
    Parsed p = parse(words(n));
    EXPECT(p.network);
    EXPECT(p.address == "w31");
    for (char c : p.line) EXPECT(c != ' ');  // every word split
  }
  // -mission's number in range, past the frame's words.
  Parsed m = parse(words(40) + " -mission 7");
  EXPECT(shell.globalGameSegment == 0);  // never reached: the port stopped at the 33rd
  // -network early: the flag (-1) sits in the 32nd word's slot, which the original then read as a word.
  Parsed n = parse("-network 1.2.3.4 " + words(30));
  EXPECT(n.network);
  EXPECT(n.address == "1.2.3.4");
  // A leading space: an empty first word.
  Parsed e = parse(" -mission 12");
  EXPECT(shell.globalGameSegment == 12);
  (void)m;
  (void)e;
}

// A second copy on the same write folder is refused (start returns -1, RealWinMain -4); a copy with another folder
// isn't; the lock goes with stop.
TEST(shell_second_copy_refused) {
  const std::string dir = std::string(MCG_TEST_TMP) + "/shell_lock";
  std::filesystem::create_directories(dir);
  setWriteFolder(dir);
  const std::string lockName = dir + "/mcx.lock";
#ifdef _WIN32
  HANDLE other = CreateFileA(lockName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
  EXPECT(other != INVALID_HANDLE_VALUE);
#else
  const int other = open(lockName.c_str(), O_RDWR | O_CREAT, 0644);
  EXPECT(other >= 0);
  EXPECT(flock(other, LOCK_EX | LOCK_NB) == 0);
#endif
  char line[] = "";
  EXPECT(RealWinMain(nullptr, nullptr, line, 1) == -4);
  delete application;
  application = nullptr;
#ifdef _WIN32
  CloseHandle(other);
#else
  close(other);
#endif
  EXPECT(claimSingleInstance());
  releaseSingleInstance();
  setWriteFolder(std::string(MCG_TEST_TMP) + "/shell_lock_other");
  std::filesystem::create_directories(std::string(MCG_TEST_TMP) + "/shell_lock_other");
  EXPECT(claimSingleInstance());
  releaseSingleInstance();
  setWriteFolder("");
}

// The error report's files (default.1st, default.err) go to the write folder, never the folder the program runs in
// (the game's, since the shell starts there). FIX (A).
TEST(shell_error_report_in_write_folder) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MCG_TEST_TMP) + "/shell_report";
  const std::string run = std::string(MCG_TEST_TMP) + "/shell_report_run";
  fs::create_directories(dir);
  fs::create_directories(run);
  const fs::path before = fs::current_path();
  fs::current_path(run);
  setWriteFolder(dir);
  const AssertHooks saved = assertHooks;
  assertHooks.stopMovies = [] {};
  assertHooks.symbolFromAddress = [](uint32_t) { return ""; };
  assertHooks.locationFromAddress = [](uint32_t) { return ""; };
  assertHooks.initStackWalk = [] {};
  assertHooks.walkStack = [] { return uint32_t(0); };
  assertHooks.processorDetails = [](FixedLengthString&) {};
  assertHooks.machineDetails = [](FixedLengthString&) {};
  assertHooks.gameDetails = [](FixedLengthString&) {};
  assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_CONTINUE; };
  EXPECT(AssertTest(ERR_ASSERT, "report test") == 1);
  assertHooks = saved;
  setWriteFolder("");
  fs::current_path(before);
  EXPECT(fs::exists(dir + "/default.1st"));
  EXPECT(fs::exists(dir + "/default.err"));
  EXPECT(!fs::exists(run + "/default.1st"));
  EXPECT(!fs::exists(run + "/default.err"));
}

// MC1-279: the command line's -network start (StartMultiplayerGame 0x006106a0) with no such file, or a file with no
// [Multiplayer] block: 0, and no MultiPlayer made.
TEST(shell_network_start_without_a_multiplayer_file) {
  namespace fs = std::filesystem;
  const std::string dir = std::string(MCG_TEST_TMP) + "/shell_network/";
  fs::create_directories(dir);
  {
    std::ofstream fit(dir + "nomp.fit", std::ios::binary);
    fit << "FITini\r\n[General]\r\nl MissionNumber = 1\r\nFITend\r\n";
  }
  char saved[sizeof missionPath];
  std::memcpy(saved, missionPath, sizeof missionPath);
  std::snprintf(missionPath, sizeof missionPath, "%s", dir.c_str());
  void* const savedPlayer = events.MPlayer;
  events.MPlayer = nullptr;
  char nosuch[] = "nosuch.fit", nomp[] = "nomp.fit";
  EXPECT(StartMultiplayerGame(nosuch) == 0);
  EXPECT(events.MPlayer == nullptr);
  EXPECT(StartMultiplayerGame(nomp) == 0);
  EXPECT(events.MPlayer == nullptr);
  events.MPlayer = savedPlayer;
  std::memcpy(missionPath, saved, sizeof missionPath);
}
