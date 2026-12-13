// The library's last functions (docs/heap.md, docs/fixes.md): where the original reads or writes through address 0 or
// past its memory, the port's guards (FIX (A)). Under the address sanitizer, a read or write past our memory fails the run.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/ffile.h"
#include "check.h"
#include "logistics/loggen.h"
#include "main.h"

// With no Windows, the memory report finds nothing: VirtualQuery isn't there, so the query is zeroed and answers 0.
TEST(libtail_vm_without_windows) {
  const HeapVMHooks saved = heapVMHooks;
  heapVMHooks = HeapVMHooks{};
  HeapManager manager;
  MemoryBasicInfo mbi;
  std::memset(&mbi, 0x5a, sizeof mbi);
  EXPECT(NTBug_VirtualQuery(0x1000, &mbi, 0x1c) == 0);
  VMQUERY q;
  std::memset(&q, 0x5a, sizeof q);
  EXPECT(manager.VMQuery(0x1000, &q) == 0);
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&q);
  for (size_t i = 0; i < sizeof q; i++) EXPECT(bytes[i] == 0);
  heapVMHooks = saved;
}

// A line is cut to its buffer; with no GetModuleFileNameA or GetProcessHeap no module or heap is named.
TEST(libtail_lines_cut_to_the_buffer) {
  const HeapVMHooks saved = heapVMHooks;
  heapVMHooks = HeapVMHooks{};
  HeapManager manager;
  VMQUERY q;
  std::memset(&q, 0, sizeof q);
  q.rgnBase = 0x00340000;
  q.rgnStorage = 0x20000;
  q.rgnSize = 0x1000;
  q.rgnBlocks = 3;
  q.rgnProtect = 4;
  q.rgnIsAStack = 1;
  q.blkBase = 0x00341000;
  q.blkStorage = 0x1000000;
  q.blkSize = 0x2000;
  q.blkProtect = 0x104;
  char full[0x200];
  manager.ConstructRgnInfoLine(&q, full, sizeof full);
  EXPECT(std::strstr(full, "Thread Stack") != nullptr);
  EXPECT(std::strstr(full, "Default Process Heap") == nullptr);
  for (int32_t size : {0, 1, 2, 9, 40, 71}) {
    std::vector<char> room(size_t(size) + 8, 'x');  // (8 guard bytes)
    manager.ConstructRgnInfoLine(&q, room.data(), size);
    for (int32_t k = 0; k < 8; k++) EXPECT(room[size_t(size) + size_t(k)] == 'x');
    if (size > 0) EXPECT(std::strncmp(room.data(), full, size_t(size) - 1) == 0);
    std::fill(room.begin(), room.end(), 'x');
    manager.ConstructBlkInfoLine(&q, room.data(), size);
    for (int32_t k = 0; k < 8; k++) EXPECT(room[size_t(size) + size_t(k)] == 'x');
  }
  heapVMHooks = saved;
}

// With no registry the key doesn't open: the check answers no and the write does nothing.
TEST(libtail_registry_without_registry) {
  const LogRegistryHooks saved = logRegistryHooks;
  logRegistryHooks = LogRegistryHooks{};
  EXPECT(!CheckRegistryVersionNumber());
  WriteRegistryVersionNumber();
  // A registry that opens but has no values to read or set, and nothing to close.
  logRegistryHooks.openKey = [](const char*, uint32_t* handle) -> int32_t {
    *handle = 1;
    return 0;
  };
  EXPECT(!CheckRegistryVersionNumber());
  WriteRegistryVersionNumber();
  logRegistryHooks = saved;
}

// With the system heap full, the traffic log's file isn't made (the original calls create on 0).
TEST(libtail_traffic_log_without_memory) {
  UserHeap sys;
  UserHeap* const savedHeap = systemHeap;
  File* const savedLog = fileTrafficLog;
  EXPECT(sys.init(0x2000, "libtail bounds") == 0);
  systemHeap = &sys;
  std::vector<void*> taken;
  while (void* p = sys.malloc(0x40)) taken.push_back(p);
  fileTrafficLog = nullptr;
  createTrafficLog();
  EXPECT(fileTrafficLog == nullptr);
  for (void* p : taken) sys.free(p);
  systemHeap = savedHeap;
  fileTrafficLog = savedLog;
  sys.destroy();
}

// File::open's four traffic lines (0x0064558f, 0x006455e8, 0x0064568c, 0x006457e0), with the flag set: each logs, the log is made
// when there is none, and with the flag off nothing is written.
namespace {
std::string readText(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
}  // namespace

TEST(libtail_file_open_traffic_lines) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::path(MCG_TEST_TMP_ROOT) / "test-tmp" / "libtail-traffic";
  fs::remove_all(dir);
  fs::create_directories(dir);
  const std::string data = (dir / "data.bin").string();
  const std::string logPath = (dir / "traffic.log").string();
  {
    std::ofstream out(data, std::ios::binary);
    out << "12345";
  }
  File* const savedLog = fileTrafficLog;
  const int savedFlag = File::logFileTraffic;
  const fs::path savedDir = fs::current_path();
  FastFile** const savedFast = fastFiles;
  const int32_t savedNum = numFastFiles, savedMax = maxFastFiles;

  // A fast file from the game's own ART.FST, for the FASTF line.
  auto** grown = static_cast<FastFile**>(std::calloc(size_t(maxFastFiles + 1), sizeof(FastFile*)));
  for (int32_t i = 0; i < maxFastFiles; i++) grown[i] = fastFiles[i];
  fastFiles = grown;
  maxFastFiles++;
  EXPECT(FastFileInit((std::string(MCG_GAME_DIR) + "/install/ART.FST").c_str()) != 0);
  FastFile* art = fastFiles[numFastFiles - 1];
  const std::string inside = art->files[0].entry->name;

  fileTrafficLog = new File;
  EXPECT(fileTrafficLog->create(logPath.c_str()) == 0);
  File::logFileTraffic = 1;
  {
    File missing;
    EXPECT(missing.open("no-such-file.libtail", READ, 0) == 2);
    File real;
    EXPECT(real.open(data.c_str(), READ, 2) == 0);
    File child;
    EXPECT(child.open(&real, 3, 0) == 0);
    child.close();
    real.close();
    File fast;
    EXPECT(fast.open(inside.c_str(), READ, 0) == 0);
    fast.close();
  }
  fileTrafficLog->close();
  delete fileTrafficLog;
  fileTrafficLog = nullptr;
  const std::string text = readText(logPath);
  EXPECT(text.find("FNF       Length: 0000000000    File: (null)\r\n") != std::string::npos);
  EXPECT(text.find("CFHandle  Length: 0000000005    File: " + data + "\r\n") != std::string::npos);
  EXPECT(text.find("CHILD     Length: 0000000003    File: " + data + "\r\n") != std::string::npos);
  const size_t fastAt = text.find("FASTF     Length: ");
  EXPECT(fastAt != std::string::npos);
  EXPECT(text.find("    File: " + inside + "\r\n", fastAt) != std::string::npos);

  // No log yet: the first line makes filetraffic.log where the program runs.
  fs::current_path(dir);
  {
    File missing;
    EXPECT(missing.open("no-such-file.libtail", READ, 0) == 2);
  }
  EXPECT(fileTrafficLog != nullptr);
  fileTrafficLog->close();
  delete fileTrafficLog;
  fileTrafficLog = nullptr;
  EXPECT(readText((dir / "filetraffic.log").string()) == "FNF       Length: 0000000000    File: (null)\r\n");

  // The flag off: nothing is made or written.
  File::logFileTraffic = 0;
  {
    File missing;
    EXPECT(missing.open("no-such-file.libtail", READ, 0) == 2);
  }
  EXPECT(fileTrafficLog == nullptr);

  art->close();
  fastFiles = savedFast, numFastFiles = savedNum, maxFastFiles = savedMax;
  fs::current_path(savedDir);
  File::logFileTraffic = savedFlag;
  fileTrafficLog = savedLog;
  fs::remove_all(dir);
}
