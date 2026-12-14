#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#ifdef __APPLE__
#include <unistd.h>
#endif

#include "Lib/win32file.h"
#include "check.h"

namespace fs = std::filesystem;

namespace {
// A folder that tells case apart: on macOS (whose disks don't) a small case-sensitive disk image, made and
// mounted in the system's temporary folder (an image on another disk may not attach) and removed after; elsewhere
// the test's scratch folder (Linux's disks tell case apart).
struct CaseFolder {
  fs::path path;
  fs::path tmp;
  bool mounted = false;
  CaseFolder() {
#ifdef __APPLE__
    tmp = fs::temp_directory_path() / ("mcg-anycase-" + std::to_string(getpid()));
    fs::create_directories(tmp);
    const fs::path image = tmp / "case.dmg";
    path = tmp / "mount";
    fs::create_directories(path);
    const std::string make = "hdiutil create -quiet -size 8m -fs 'Case-sensitive APFS' -volname mcgcase -ov '" +
                             image.string() + "' && hdiutil attach -quiet -nobrowse -mountpoint '" + path.string() +
                             "' '" + image.string() + "'";
    mounted = std::system(make.c_str()) == 0;
#else
    path = fs::path(MCG_TEST_TMP) / "anycase";
    fs::create_directories(path);
    mounted = true;
#endif
  }
  ~CaseFolder() {
#ifdef __APPLE__
    if (mounted) std::system(("hdiutil detach -quiet -force '" + path.string() + "'").c_str());
    std::error_code ec;
    fs::remove_all(tmp, ec);
#endif
  }
};

std::string readAll(win32::HANDLE h) {
  char buf[64] = {};
  uint32_t got = 0;
  win32::ReadFile(h, buf, sizeof buf - 1, &got);
  return std::string(buf, got);
}
}  // namespace

// Decision 29, FIX (A): the game's names ("data\missions\mission01.fit") are found on a disk that tells case
// apart, whatever case the files have there, as Windows finds them; '\' is a folder's end.
TEST(win32file_any_case) {
#if defined(_WIN32)
  return;  // Windows' own disk finds any case (no case-telling folder to check against)
#endif
  CaseFolder dir;
  EXPECT(dir.mounted);
  if (!dir.mounted) return;
  const fs::path real = dir.path / "Data" / "Missions";
  fs::create_directories(real);
  std::ofstream(real / "Mission01.FIT") << "FITini";
  std::ofstream(dir.path / "readme.TXT") << "top";
  // The folder tells case apart (else this test proves nothing).
  EXPECT(!fs::exists(dir.path / "DATA"));

  const std::string root = dir.path.string();
  EXPECT(win32::diskPath((root + "\\data\\missions\\mission01.fit").c_str()) ==
         (real / "Mission01.FIT").string());
  EXPECT(win32::diskPath((root + "/DATA/MISSIONS/MISSION01.FIT").c_str()) == (real / "Mission01.FIT").string());
  EXPECT(win32::diskPath((root + "/README.txt").c_str()) == (dir.path / "readme.TXT").string());
  // As written when it is there; as given (with '/') when it isn't, in any case.
  EXPECT(win32::diskPath((real / "Mission01.FIT").string().c_str()) == (real / "Mission01.FIT").string());
  EXPECT(win32::diskPath((root + "\\data\\nothing.fit").c_str()) == root + "/data/nothing.fit");
  // ".." and "." along the way.
  std::error_code ec;
  EXPECT(fs::equivalent(win32::diskPath((root + "/data/./MISSIONS/../missions/mission01.fit").c_str()),
                        real / "Mission01.FIT", ec));

  // Opened and read through CreateFileA in any case; a missing one fails with file not found.
  win32::HANDLE h = win32::CreateFileA((root + "\\DATA\\missions\\MISSION01.fit").c_str(), win32::GENERIC_READ,
                                       win32::OPEN_EXISTING);
  EXPECT(h != nullptr);
  if (h) {
    EXPECT(readAll(h) == "FITini");
    win32::CloseHandle(h);
  }
  EXPECT(win32::CreateFileA((root + "\\data\\missions\\none.fit").c_str(), win32::GENERIC_READ,
                            win32::OPEN_EXISTING) == nullptr);
  EXPECT(win32::GetLastError() == win32::ERROR_FILE_NOT_FOUND);
  EXPECT(win32::GetFileAttributesA((root + "\\data\\MISSIONS").c_str()) & win32::FILE_ATTRIBUTE_DIRECTORY);
}

namespace {
std::string slurp(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
bool put(win32::HANDLE h, const char* text) {
  uint32_t n = 0;
  const bool ok = h != nullptr && win32::WriteFile(h, text, uint32_t(std::strlen(text)), &n);
  if (h) win32::CloseHandle(h);
  return ok;
}
}  // namespace

// MC1-263, FIX (B): with a write folder set, the game's folder (the working folder) is never written: a relative name
// is read from the write folder when it is there, else from the game's; a create goes to the write folder; a write to
// a game file copies it up first; a delete takes the write folder's file and hides the game's; a scan merges both.
TEST(win32file_write_redirect) {
  const fs::path base = fs::path(MCG_TEST_TMP) / "redirect";
  const fs::path game = base / "game", write = base / "write";
  std::error_code ec;
  fs::remove_all(base, ec);
  fs::create_directories(game / "data" / "savegame");
  fs::create_directories(write);
  std::ofstream(game / "data" / "savegame" / "shipped.pkk") << "shipped";
  std::ofstream(game / "data" / "savegame" / "both.pkk") << "game's";
  std::ofstream(game / "data" / "savegame" / "gone.pkk") << "gone";
  const fs::path before = fs::current_path();
  fs::current_path(game);
  win32::setWriteRedirect(write.string());
  using namespace win32;

  // Create: the write folder gets the file and its folders; the game's folder gets nothing.
  EXPECT(put(CreateFileA("data\\savegame\\start1.pkk", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS), "one"));
  EXPECT(slurp(write / "data" / "savegame" / "start1.pkk") == "one");
  EXPECT(!fs::exists(game / "data" / "savegame" / "start1.pkk"));
  EXPECT(put(CreateFileA("data\\new\\deeper\\a.fit", GENERIC_WRITE, CREATE_ALWAYS), "deep"));
  EXPECT(fs::exists(write / "data" / "new" / "deeper" / "a.fit") && !fs::exists(game / "data" / "new"));

  // Read through: the game's file when the write folder has none, the write folder's when it has.
  HANDLE h = CreateFileA("data\\savegame\\shipped.pkk", GENERIC_READ, OPEN_EXISTING);
  EXPECT(h != nullptr);
  if (h) {
    EXPECT(readAll(h) == "shipped");
    CloseHandle(h);
  }
  EXPECT(put(CreateFileA("data\\savegame\\both.pkk", GENERIC_WRITE, CREATE_ALWAYS), "mine"));
  h = CreateFileA("DATA\\savegame\\both.pkk", GENERIC_READ, OPEN_EXISTING);
  EXPECT(h != nullptr);
  if (h) {
    EXPECT(readAll(h) == "mine");
    CloseHandle(h);
  }
  EXPECT(slurp(game / "data" / "savegame" / "both.pkk") == "game's");
  EXPECT(GetFileAttributesA("data\\savegame\\shipped.pkk") != INVALID_FILE_ATTRIBUTES);
  EXPECT(GetFileAttributesA("data\\savegame\\none.pkk") == INVALID_FILE_ATTRIBUTES);

  // A write to a game file: copied up, then changed there; the game's copy stays.
  h = CreateFileA("data\\savegame\\shipped.pkk", GENERIC_READ | GENERIC_WRITE, OPEN_EXISTING);
  EXPECT(h != nullptr);
  EXPECT(put(h, "S"));
  EXPECT(slurp(write / "data" / "savegame" / "shipped.pkk") == "Shipped");
  EXPECT(slurp(game / "data" / "savegame" / "shipped.pkk") == "shipped");
  EXPECT(CreateFileA("data\\savegame\\nowhere.pkk", GENERIC_READ | GENERIC_WRITE, OPEN_EXISTING) == nullptr);

  // Delete: the write folder's file goes; a game-only file stays on disk but is gone for the game.
  EXPECT(DeleteFileA("data\\savegame\\start1.pkk") && !fs::exists(write / "data" / "savegame" / "start1.pkk"));
  EXPECT(!DeleteFileA("data\\savegame\\start1.pkk") && GetLastError() == ERROR_FILE_NOT_FOUND);
  EXPECT(DeleteFileA("data\\savegame\\gone.pkk"));
  EXPECT(fs::exists(game / "data" / "savegame" / "gone.pkk"));
  EXPECT(GetFileAttributesA("data\\savegame\\gone.pkk") == INVALID_FILE_ATTRIBUTES);
  EXPECT(CreateFileA("data\\savegame\\gone.pkk", GENERIC_READ, OPEN_EXISTING) == nullptr);
  EXPECT(!DeleteFileA("data\\savegame\\gone.pkk"));
  // Created again, it is back.
  EXPECT(put(CreateFileA("data\\savegame\\gone.pkk", GENERIC_WRITE, CREATE_ALWAYS), "back"));
  EXPECT(GetFileAttributesA("data\\savegame\\gone.pkk") != INVALID_FILE_ATTRIBUTES);

  // Copy: from the game's folder to the write folder; fail-if-exists sees both folders.
  EXPECT(CopyFileA("data\\savegame\\both.pkk", "data\\savegame\\copy.pkk", true));
  EXPECT(slurp(write / "data" / "savegame" / "copy.pkk") == "mine" && !fs::exists(game / "data" / "savegame" / "copy.pkk"));
  EXPECT(!CopyFileA("data\\savegame\\both.pkk", "data\\savegame\\copy.pkk", true) && GetLastError() == ERROR_FILE_EXISTS);
  EXPECT(CopyFileA("data\\savegame\\both.pkk", "data\\savegame\\unlisted.pkk", true));
  EXPECT(!CopyFileA("data\\savegame\\shipped.pkk", "data\\savegame\\both.pkk", true));
  EXPECT(CopyFileA("data\\savegame\\shipped.pkk", "data\\savegame\\both.pkk", false));
  EXPECT(slurp(write / "data" / "savegame" / "both.pkk") == "Shipped");
  EXPECT(!CopyFileA("data\\savegame\\none.pkk", "data\\savegame\\x.pkk", false));

  // A scan: the two folders merged, a name in both once, a hidden one left out.
  EXPECT(DeleteFileA("data\\savegame\\shipped.pkk"));
  EXPECT(DeleteFileA("data\\savegame\\unlisted.pkk"));
  std::vector<std::string> names = listDirectory("data\\savegame\\");
  std::sort(names.begin(), names.end());
  EXPECT((names == std::vector<std::string>{"both.pkk", "copy.pkk", "gone.pkk"}));
  EXPECT(listDirectory("data\\nothing\\").empty());

  // An absolute name is never redirected.
  const std::string absolute = (game / "data" / "abs.fit").string();
  EXPECT(put(CreateFileA(absolute.c_str(), GENERIC_WRITE, CREATE_ALWAYS), "abs"));
  EXPECT(slurp(game / "data" / "abs.fit") == "abs" && !fs::exists(write / "data" / "abs.fit"));

  // No write folder: everything in the working folder, as before.
  win32::setWriteRedirect("");
  EXPECT(put(CreateFileA("plain.fit", GENERIC_WRITE, CREATE_ALWAYS), "plain"));
  EXPECT(slurp(game / "plain.fit") == "plain");
  EXPECT(DeleteFileA("plain.fit") && !fs::exists(game / "plain.fit"));
  EXPECT(DeleteFileA("data\\savegame\\both.pkk") && !fs::exists(game / "data" / "savegame" / "both.pkk"));

  fs::current_path(before);
  fs::remove_all(base, ec);
}
