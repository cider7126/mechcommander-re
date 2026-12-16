#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

class UserHeap;

using ErrorHandlerFn = void (*)(uint32_t code, const char* message, const char* message2);
extern ErrorHandlerFn ErrorHandler;  // 0x0078def4

extern UserHeap* systemHeap;   // 0x007aaf8c
extern UserHeap* objectCache;  // 0x007e3738

constexpr int32_t HEAP_NO_COMMIT = -0x4522ffff;    // 0xbadd0001
constexpr int32_t HEAP_TOO_BIG = -0x4522fff9;      // 0xbadd0007
constexpr int32_t HEAP_COMMIT_FAILED = -0x4522fff8;// 0xbadd0008
constexpr int32_t HEAP_NO_RESERVE = -0x4522fff7;   // 0xbadd0009
constexpr uint32_t HEAP_CORRUPT = 0xbadd0005;
constexpr uint32_t HEAP_PAGE = 0x1000;  // FIX (A): docs/fixes.md (UserHeap).

// The Windows memory map's records, as the original lays them out (32-bit addresses). FIX (A): docs/fixes.md (HeapManager::VMQuery).
struct MemoryBasicInfo {  // 0x1c bytes, _MEMORY_BASIC_INFORMATION
  uint32_t baseAddress;        // +0x00
  uint32_t allocationBase;     // +0x04
  uint32_t allocationProtect;  // +0x08
  uint32_t regionSize;         // +0x0c
  uint32_t state;              // +0x10
  uint32_t protect;            // +0x14
  uint32_t type;               // +0x18
};
struct VMQUERY {  // 0x2c bytes
  uint32_t rgnBase;        // +0x00
  uint32_t rgnProtect;     // +0x04
  uint32_t rgnSize;        // +0x08
  uint32_t rgnStorage;     // +0x0c
  uint32_t rgnBlocks;      // +0x10
  uint32_t rgnGuardBlks;   // +0x14
  uint32_t rgnIsAStack;    // +0x18
  uint32_t blkBase;        // +0x1c
  uint32_t blkProtect;     // +0x20
  uint32_t blkSize;        // +0x24
  uint32_t blkStorage;     // +0x28
};
struct VMQUERYHELP {  // 0x14 bytes
  uint32_t rgnSize;       // +0x00
  uint32_t rgnStorage;    // +0x04
  uint32_t rgnBlocks;     // +0x08
  uint32_t rgnGuardBlks;  // +0x0c
  uint32_t rgnIsAStack;   // +0x10
};
// The Windows calls the memory report makes (VirtualQuery, GetSystemInfo, GetModuleFileNameA, GetProcessHeap): null is
// the original's "not found" path. FIX (A): docs/fixes.md (HeapManager::VMQuery).
struct HeapVMHooks {
  uint32_t (*virtualQuery)(uint32_t address, MemoryBasicInfo* info, uint32_t length) = nullptr;  // import 0x0077a0d4: the bytes filled
  uint32_t (*allocationGranularity)() = nullptr;                                                 // import 0x0077a0d0
  uint32_t (*moduleFileName)(uint32_t module, char* name, uint32_t size) = nullptr;              // import 0x0077a0dc: the length
  uint32_t (*processHeap)() = nullptr;                                                           // import 0x0077a0d8
};
extern HeapVMHooks heapVMHooks;
extern uint32_t vmQueryGranularity;  // 0x007d8fbc
// MCX.EXE 2.99.7.2601 @ 0x00647330 ?NTBug_VirtualQuery@@YAKPAXPAU_MEMORY_BASIC_INFORMATION@@K@Z (NTBug_VirtualQuery)
uint32_t NTBug_VirtualQuery(uint32_t address, MemoryBasicInfo* info, uint32_t length);

class HeapManager {
 public:
  uint8_t* heap = nullptr;        // +0x04
  int32_t memReserved = 0;        // +0x08
  uint32_t totalSize = 0;         // +0x0c
  uint32_t committedSize = 0;     // +0x10
  uint32_t whoMadeMe = 0;         // +0x14
  HeapManager* nxt = nullptr;     // +0x18
  // FIX (A): docs/fixes.md (HeapManager).
  uint32_t heapAddress = 0;
  static uint32_t nextHeapAddress;

  HeapManager();
  virtual ~HeapManager();
  // MC1-415: docs/testing.md (states)
  static std::vector<HeapManager*>& all();
  // MCX.EXE 2.99.7.2601 @ 0x00646f40 ?heapType@HeapManager@@UAEEXZ (HeapManager::heapType)
  virtual uint8_t heapType() { return 0; }

  void destroy();
  void init();
  operator uint8_t*();
  uint8_t* getHeapPtr();
  int32_t createHeap(uint32_t size);
  int32_t commitHeap(uint32_t size = 0);
  int32_t decommitHeap(uint32_t size = 0);
  void MemoryDump();
  // The report's pieces (protected in the original); MemoryDump stands where it was.
  // MCX.EXE 2.99.7.2601 @ 0x006473d0 ?VMQuery@HeapManager@@IAEHPAXPAUVMQUERY@@@Z (HeapManager::VMQuery)
  int32_t VMQuery(uint32_t address, VMQUERY* query);
  // MCX.EXE 2.99.7.2601 @ 0x00647770 ?GetMemStorageText@HeapManager@@IAEPBDK@Z (HeapManager::GetMemStorageText)
  const char* GetMemStorageText(uint32_t storage);
  // MCX.EXE 2.99.7.2601 @ 0x00647800 ?GetProtectText@HeapManager@@IAEPADKPADH@Z (HeapManager::GetProtectText)
  char* GetProtectText(uint32_t protect, char* text, int32_t flags);
  // MCX.EXE 2.99.7.2601 @ 0x006479b0 ?ConstructRgnInfoLine@HeapManager@@IAEXPAUVMQUERY@@PADH@Z (HeapManager::ConstructRgnInfoLine)
  void ConstructRgnInfoLine(VMQUERY* query, char* line, int32_t size);
  // MCX.EXE 2.99.7.2601 @ 0x00647ad0 ?ConstructBlkInfoLine@HeapManager@@IAEXPAUVMQUERY@@PADH@Z (HeapManager::ConstructBlkInfoLine)
  void ConstructBlkInfoLine(VMQUERY* query, char* line, int32_t size);
  // MCX.EXE 2.99.7.2601 @ 0x00649050 ?owner@HeapManager@@QAEKXZ (HeapManager::owner)
  uint32_t owner() { return whoMadeMe; }
  // MCX.EXE 2.99.7.2601 @ 0x00649070 ?tSize@HeapManager@@QAEKXZ (HeapManager::tSize)
  uint32_t tSize() { return committedSize; }

  uint8_t* at(uint32_t address) { return heap + (address - heapAddress); }
  uint32_t addressOf(const void* p) { return heapAddress + uint32_t(static_cast<const uint8_t*>(p) - heap); }
};

// FIX (A): docs/fixes.md (HeapBlock).
struct HeapBlock {
  uint32_t blockSize;   // +0x0
  uint32_t upperBlock;  // +0x4
  uint32_t previous;    // +0x8
  uint32_t next;        // +0xc
};

class UserHeap : public HeapManager {
 public:
  uint32_t heapStart = 0;        // +0x1c
  uint32_t heapEnd = 0;          // +0x20
  uint32_t firstNearBlock = 0;   // +0x24
  uint32_t heapSize = 0;         // +0x28
  int32_t mallocFatals = 0;      // +0x2c
  uint32_t heapState = 0;        // +0x30
  char* heapName = nullptr;      // +0x34

  UserHeap();
  ~UserHeap() override;
  // MCX.EXE 2.99.7.2601 @ 0x00647d30 ?heapType@UserHeap@@UAEEXZ (UserHeap::heapType)
  uint8_t heapType() override { return 1; }

  int32_t init(uint32_t memSize, const char* heapId = nullptr);
  void destroy();
  uint32_t totalCoreLeft();
  uint32_t coreLeft();
  void* malloc(uint32_t memSize);
  int32_t free(void* memBlock);
  void* calloc(uint32_t memSize);
  void walkHeap(int32_t printIt = 0, int32_t skipAllocated = 0, const char* errorText = nullptr);
  int32_t getLastError();

  HeapBlock* block(uint32_t address) { return reinterpret_cast<HeapBlock*>(at(address)); }

 // MCX.EXE 2.99.7.2601 @ 0x00648760 ?sort@UserHeap@@IAEXAAPAUHeapBlock@@@Z (UserHeap::sort): never called; preserved.
  // Protected in the original, public for the probe. The argument is never read: docs/heaps.md.
  void sort(uint32_t& unusedArgument, uint32_t ebx);

 protected:
  void relink(uint32_t newBlock);
  void unlink(uint32_t oldBlock);
  int32_t mergeWithLower(uint32_t block);
  void unlinkFrom(uint32_t b, uint32_t& head);
  void resort(uint32_t b, uint32_t& head);
};

// 0x00648020 (UserHeap::malloc): zeroes what it hands out when set (docs/elementals.md, "Tests").
extern bool heapZeroAllocations;

// FIX (A): docs/fixes.md (UserHeap).
void* heapObjectNew(UserHeap* heap, size_t size, uint32_t originalSize) noexcept;
void heapObjectDelete(UserHeap* heap, void* p) noexcept;
extern void (*heapObjectMade)(const void* p, uint32_t address, uint32_t originalSize);
extern void (*heapObjectFreed)(const void* p);
void heapObjectAbandon(void* p) noexcept;
uint32_t heapObjectAddress(UserHeap* heap, const void* p) noexcept;

bool systemHeapRunning() noexcept;
void* runningHeapMalloc(uint32_t size) noexcept;
void runningHeapFree(void* p) noexcept;
// FIX (A): docs/fixes.md (UserHeap).
void* systemHeapMalloc(uint32_t size) noexcept;
void systemHeapFree(void* p) noexcept;
void* fileObjectNew(size_t size, uint32_t originalSize) noexcept;
void fileObjectDelete(void* p) noexcept;
uint32_t fileObjectBlock(const void* p) noexcept;

// FIX (A): docs/fixes.md (UserHeap).
extern void (*heapDebugOutput)(const char* line);

class HeapList {
 public:
  HeapManager* heapRecords[256] = {};

  void addHeap(HeapManager* newHeap);
  void removeHeap(HeapManager* oldHeap);
  // MCX.EXE 2.99.7.2601 @ 0x00648c80 ?dumpLog@HeapList@@QAEXXZ (HeapList::dumpLog): never called; preserved
  void dumpLog();
};

class File;
// MCX.EXE 2.99.7.2601 @ 0x00648b00 ?getStringFromMap@@YAJAAVFile@@KPAD@Z (getStringFromMap): never called but by
int32_t getStringFromMap(File& map, uint32_t address, char* name);

uint32_t textToLong(const char* hexString);
int32_t longToText(char* result, int32_t num, uint32_t bufLen);
