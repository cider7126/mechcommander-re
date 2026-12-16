#include "Lib/Heap.h"
#include "crt/fixed.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_set>

#include "Lib/File.h"
#include "Lib/aError.h"
#include "crt/strnicmp.h"

ErrorHandlerFn ErrorHandler = Fatal;
UserHeap* systemHeap = nullptr;
UserHeap* objectCache = nullptr;
uint32_t HeapManager::nextHeapAddress = 0x01000000;
void (*heapDebugOutput)(const char* line) = nullptr;


// MCX.EXE 2.99.7.2601 @ 0x00646ff0 ??0HeapManager@@QAE@XZ (HeapManager::HeapManager)
HeapManager::HeapManager() {
  init();
  all().push_back(this);  // MC1-415: docs/testing.md
}

std::vector<HeapManager*>& HeapManager::all() {
  static std::vector<HeapManager*> heaps;
  return heaps;
}

// MCX.EXE 2.99.7.2601 @ 0x00646f20 ??1HeapManager@@QAE@XZ (HeapManager::~HeapManager)
HeapManager::~HeapManager() {
  destroy();
  std::vector<HeapManager*>& heaps = all();  // MC1-415: docs/testing.md
  for (size_t i = 0; i < heaps.size(); ++i)
    if (heaps[i] == this) {
      heaps.erase(heaps.begin() + std::ptrdiff_t(i));
      break;
    }
}

// MCX.EXE 2.99.7.2601 @ 0x00646f50 ?destroy@HeapManager@@QAEXXZ (HeapManager::destroy)
// FIX (A): docs/fixes.md (HeapManager::destroy).
void HeapManager::destroy() {
  if (totalSize != 0 && memReserved != 0 && heap != nullptr) std::free(heap);
  init();
}

// MCX.EXE 2.99.7.2601 @ 0x00647010 ?init@HeapManager@@QAEXXZ (HeapManager::init)
void HeapManager::init() {
  heap = nullptr;
  memReserved = 0;
  totalSize = 0;
  committedSize = 0;
  nxt = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00647050 ??BHeapManager@@QAEPAEXZ (HeapManager::operator unsigned char *)
HeapManager::operator uint8_t*() { return getHeapPtr(); }

// MCX.EXE 2.99.7.2601 @ 0x00647070 ?getHeapPtr@HeapManager@@QAEPAEXZ (HeapManager::getHeapPtr)
uint8_t* HeapManager::getHeapPtr() {
  if (memReserved == 0 || totalSize == 0 || committedSize == 0 || heap == nullptr) return nullptr;
  return heap;
}

// MCX.EXE 2.99.7.2601 @ 0x006470b0 ?createHeap@HeapManager@@QAEJK@Z (HeapManager::createHeap)
// FIX (A): docs/fixes.md (HeapManager::createHeap).
int32_t HeapManager::createHeap(uint32_t size) {
  heap = static_cast<uint8_t*>(std::calloc(size ? size : 1, 1));
  if (heap == nullptr) return HEAP_NO_RESERVE;
  memReserved = 1;
  totalSize = size;
  heapAddress = nextHeapAddress;
  nextHeapAddress += (size + 0xffff) & ~0xffffu;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00647130 ?commitHeap@HeapManager@@QAEJK@Z (HeapManager::commitHeap)
// FIX (A): docs/fixes.md (HeapManager::commitHeap).
int32_t HeapManager::commitHeap(uint32_t size) {
  if (size == 0) size = totalSize;
  if (size > totalSize) return HEAP_TOO_BIG;
  uint32_t left = totalSize - committedSize;
  if (left == 0) return HEAP_NO_COMMIT;
  if (left < size) size = left;
  committedSize += (size / HEAP_PAGE + 1) * HEAP_PAGE;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00647290 ?decommitHeap@HeapManager@@QAEJK@Z (HeapManager::decommitHeap)
int32_t HeapManager::decommitHeap(uint32_t size) {
  if (size == 0) size = totalSize;
  if (committedSize < size) size = committedSize;
  committedSize -= (size / HEAP_PAGE) * HEAP_PAGE;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00647b50 ?MemoryDump@HeapManager@@QAEXXZ (HeapManager::MemoryDump)
// FIX (A): docs/fixes.md (HeapManager::MemoryDump).
void HeapManager::MemoryDump() {}

HeapVMHooks heapVMHooks;
uint32_t vmQueryGranularity = 0;  // 0x007d8fbc

namespace {
constexpr uint32_t MEM_COMMIT_ = 0x1000, MEM_RESERVE_ = 0x2000, MEM_FREE_ = 0x10000, MEM_PRIVATE_ = 0x20000;

uint32_t queryOne(uint32_t address, MemoryBasicInfo* info) {
  return heapVMHooks.virtualQuery != nullptr ? NTBug_VirtualQuery(address, info, 0x1c) : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006475e0 (VMQuery's helper): the blocks of the region holding `address`, counted.
// FIX (A): docs/fixes.md (HeapManager::VMQuery): no VirtualQuery: nothing counted, 0.
int32_t vmQueryHelper(uint32_t address, VMQUERYHELP* help) {
  uint32_t protectBlock[4] = {0, 0, 0, 0};
  std::memset(help, 0, sizeof *help);
  MemoryBasicInfo mbi;
  std::memset(&mbi, 0, sizeof mbi);
  if (queryOne(address, &mbi) != 0x1c) return 0;
  const uint32_t regionBase = mbi.allocationBase;
  uint32_t at = regionBase;
  help->rgnStorage = mbi.type;
  for (;;) {
    if (queryOne(at, &mbi) == 0) break;
    if (mbi.allocationBase != regionBase) break;
    const uint32_t blockProtect = mbi.state != MEM_RESERVE_ ? mbi.protect : 0;
    if (help->rgnBlocks < 4) {
      protectBlock[help->rgnBlocks] = blockProtect;
    } else {
      std::memmove(&protectBlock[0], &protectBlock[1], 12);
      protectBlock[3] = blockProtect;
    }
    help->rgnBlocks++;
    help->rgnSize += mbi.regionSize;
    if ((mbi.protect & 0x100) != 0) help->rgnGuardBlks++;
    if (help->rgnStorage == MEM_PRIVATE_) help->rgnStorage = mbi.type;
    at += mbi.regionSize;
  }
  help->rgnIsAStack = help->rgnGuardBlks > 0 || (help->rgnBlocks >= 4 && protectBlock[0] == 0 && protectBlock[1] == 1 &&
                                                 protectBlock[2] == 4 && protectBlock[3] == 0)
                          ? 1
                          : 0;
  return 1;
}
}

// MCX.EXE 2.99.7.2601 @ 0x00647330 ?NTBug_VirtualQuery@@YAKPAXPAU_MEMORY_BASIC_INFORMATION@@K@Z (NTBug_VirtualQuery)
uint32_t NTBug_VirtualQuery(uint32_t address, MemoryBasicInfo* info, uint32_t length) {
  // FIX (A): docs/fixes.md (HeapManager::VMQuery): no VirtualQuery: 0.
  const uint32_t got = heapVMHooks.virtualQuery != nullptr ? heapVMHooks.virtualQuery(address, info, length) : 0;
  if (got == length) {
    if (info->allocationBase % 0x1000 == 0xfff) info->allocationBase += 1;
    if (info->regionSize % 0x1000 == 0xfff) info->regionSize += 1;
    if (info->state != MEM_FREE_ && info->allocationProtect == 0) info->allocationProtect = 2;
  }
  return got;
}

// MCX.EXE 2.99.7.2601 @ 0x006473d0 ?VMQuery@HeapManager@@IAEHPAXPAUVMQUERY@@@Z (HeapManager::VMQuery)
int32_t HeapManager::VMQuery(uint32_t address, VMQUERY* query) {
  if (vmQueryGranularity == 0 && heapVMHooks.allocationGranularity != nullptr)
    vmQueryGranularity = heapVMHooks.allocationGranularity();
  std::memset(query, 0, sizeof *query);
  MemoryBasicInfo mbi;
  std::memset(&mbi, 0, sizeof mbi);
  const int32_t found = queryOne(address, &mbi) == 0x1c ? 1 : 0;
  if (!found) return found;
  switch (mbi.state) {
    case MEM_FREE_:
      query->blkBase = 0;
      query->blkSize = 0;
      query->blkProtect = 0;
      query->blkStorage = MEM_FREE_;
      break;
    case MEM_RESERVE_:
      query->blkBase = mbi.baseAddress;
      query->blkSize = mbi.regionSize;
      query->blkProtect = mbi.allocationProtect;
      query->blkStorage = MEM_RESERVE_;
      break;
    case MEM_COMMIT_:
      query->blkBase = mbi.baseAddress;
      query->blkSize = mbi.regionSize;
      query->blkProtect = mbi.protect;
      query->blkStorage = mbi.type;
      break;
    default: break;
  }
  VMQUERYHELP help;
  switch (mbi.state) {
    case MEM_FREE_:
      query->rgnBase = mbi.baseAddress;
      query->rgnProtect = mbi.allocationProtect;
      query->rgnSize = mbi.regionSize;
      query->rgnStorage = MEM_FREE_;
      query->rgnBlocks = 0;
      query->rgnGuardBlks = 0;
      query->rgnIsAStack = 0;
      break;
    case MEM_RESERVE_:
    case MEM_COMMIT_:
      query->rgnBase = mbi.allocationBase;
      query->rgnProtect = mbi.allocationProtect;
      vmQueryHelper(address, &help);
      query->rgnSize = help.rgnSize;
      query->rgnStorage = help.rgnStorage;
      query->rgnBlocks = help.rgnBlocks;
      query->rgnGuardBlks = help.rgnGuardBlks;
      query->rgnIsAStack = help.rgnIsAStack;
      break;
    default: break;
  }
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x00647770 ?GetMemStorageText@HeapManager@@IAEPBDK@Z (HeapManager::GetMemStorageText)
const char* HeapManager::GetMemStorageText(uint32_t storage) {
  switch (storage) {
    case MEM_FREE_: return "Free   ";
    case MEM_RESERVE_: return "Reserve";
    case 0x1000000: return "Image  ";
    case 0x40000: return "Mapped ";
    case MEM_PRIVATE_: return "Private";
    default: return "Unknown";
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00647800 ?GetProtectText@HeapManager@@IAEPADKPADH@Z (HeapManager::GetProtectText)
char* HeapManager::GetProtectText(uint32_t protect, char* text, int32_t flags) {
  const char* access = "Unknown";
  switch (protect & ~0x300u) {
    case 0x01: access = "----"; break;
    case 0x02: access = "-R--"; break;
    case 0x04: access = "-RW-"; break;
    case 0x08: access = "-RWC"; break;
    case 0x10: access = "E---"; break;
    case 0x20: access = "ER--"; break;
    case 0x40: access = "ERW-"; break;
    case 0x80: access = "ERWC"; break;
    default: break;
  }
  std::strcpy(text, access);
  if (flags != 0) {
    std::strcat(text, " ");
    std::strcat(text, (protect & 0x100) != 0 ? "G" : "-");
    std::strcat(text, (protect & 0x200) != 0 ? "N" : "-");
  }
  return text;
}

// MCX.EXE 2.99.7.2601 @ 0x006479b0 ?ConstructRgnInfoLine@HeapManager@@IAEXPAUVMQUERY@@PADH@Z (HeapManager::ConstructRgnInfoLine)
// FIX (A): docs/fixes.md (HeapManager::VMQuery): a line is cut to `size`; with no GetModuleFileNameA no module name, with no GetProcessHeap no heap named.
void HeapManager::ConstructRgnInfoLine(VMQUERY* query, char* line, int32_t size) {
  char part[64];
  std::snprintf(part, sizeof part, "%08X     %s  %10u  ", query->rgnBase, GetMemStorageText(query->rgnStorage), query->rgnSize);
  std::string text = part;
  if (query->rgnStorage != MEM_FREE_) {
    std::snprintf(part, sizeof part, "%5u  ", query->rgnBlocks);
    text += part;
    char protect[16];
    text += GetProtectText(query->rgnProtect, protect, 0);
  }
  text += "     ";
  if (query->rgnBase != 0 && heapVMHooks.moduleFileName != nullptr && size > int32_t(text.size())) {
    const uint32_t room = std::min<uint32_t>(uint32_t(size) - uint32_t(text.size()), 0x10000);
    std::string name(room + 1, '\0');
    heapVMHooks.moduleFileName(query->rgnBase, name.data(), room);
    name[room] = 0;
    text += name.c_str();
  }
  if (heapVMHooks.processHeap != nullptr && query->rgnBase == heapVMHooks.processHeap()) text += "Default Process Heap";
  if (query->rgnIsAStack != 0) text += "Thread Stack";
  text += "\n";
  if (size > 0) {
    std::snprintf(line, size_t(size), "%s", text.c_str());
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00647ad0 ?ConstructBlkInfoLine@HeapManager@@IAEXPAUVMQUERY@@PADH@Z (HeapManager::ConstructBlkInfoLine)
// FIX (A): docs/fixes.md (HeapManager::VMQuery): a line is cut to `size`.
void HeapManager::ConstructBlkInfoLine(VMQUERY* query, char* line, int32_t size) {
  char part[64];
  std::snprintf(part, sizeof part, "   %08X  %s  %10u         ", query->blkBase, GetMemStorageText(query->blkStorage), query->blkSize);
  std::string text = part;
  if (query->blkStorage != MEM_FREE_) {
    char protect[16];
    text += GetProtectText(query->blkProtect, protect, 1);
  }
  text += "\n";
  if (size > 0) std::snprintf(line, size_t(size), "%s", text.c_str());
}


// MCX.EXE 2.99.7.2601 @ 0x00647cd0 ??0UserHeap@@QAE@XZ (UserHeap::UserHeap)
UserHeap::UserHeap() {}

// MCX.EXE 2.99.7.2601 @ 0x00647ed0 ??1UserHeap@@QAE@XZ (UserHeap::~UserHeap)
UserHeap::~UserHeap() { destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x00647d40 ?init@UserHeap@@QAEJKPAD@Z (UserHeap::init)
int32_t UserHeap::init(uint32_t memSize, const char* heapId) {
  if (heapId == nullptr) {
    heapName = nullptr;
  } else {
    heapName = static_cast<char*>(std::malloc(std::strlen(heapId) + 1));
    std::strcpy(heapName, heapId);
  }
  int32_t result = createHeap(memSize);
  if (result == 0) result = commitHeap(memSize);
  if (result != 0) return result;
  uint32_t end = (heapAddress + memSize - 0x10) & ~3u;
  heapStart = heapAddress;
  heapEnd = end;
  block(heapStart)->blockSize = end - heapStart;
  block(heapStart)->upperBlock = 0;
  block(heapEnd)->blockSize = 1;
  block(heapEnd)->previous = 0x1572;
  block(heapEnd)->upperBlock = heapStart;
  std::memset(at(heapStart + 0x10), 0xff, end - heapStart - 0x10);
  firstNearBlock = 0;
  relink(heapStart);
  heapSize = memSize;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00647f00 ?destroy@UserHeap@@QAEXXZ (UserHeap::destroy)
void UserHeap::destroy() {
  HeapManager::destroy();
  heapStart = 0;
  heapEnd = 0;
  firstNearBlock = 0;
  heapSize = 0;
  if (heapName != nullptr) {
    std::free(heapName);
    heapName = nullptr;
  }
  heapState = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00647f70 ?totalCoreLeft@UserHeap@@QAEKXZ (UserHeap::totalCoreLeft)
uint32_t UserHeap::totalCoreLeft() {
  if (heapState != 0) return 0;
  // FIX (bug): docs/fixes.md (UserHeap::totalCoreLeft).
  if (firstNearBlock == 0) return 0;
  uint32_t total = 0;
  int32_t count = 10000;
  uint32_t b = firstNearBlock;
  do {
    b = block(b)->next;
    total += block(b)->blockSize - 8;
    if (--count == 0) return 0;
  } while (b != firstNearBlock);
  return total;
}

// MCX.EXE 2.99.7.2601 @ 0x00647fd0 ?coreLeft@UserHeap@@QAEKXZ (UserHeap::coreLeft)
uint32_t UserHeap::coreLeft() {
  if (heapState != 0 || firstNearBlock == 0) return 0;
  return block(block(firstNearBlock)->previous)->blockSize - 8;
}

// MCX.EXE 2.99.7.2601 @ 0x00648760 ?sort@UserHeap@@IAEXAAPAUHeapBlock@@@Z (UserHeap::sort): the unlink half; resort is the other
void UserHeap::unlinkFrom(uint32_t b, uint32_t& head) {
  HeapBlock* p = block(b);
  if (p->next == b) {
    head = 0;
    return;
  }
  if (b == head) head = p->next;
  block(p->next)->previous = p->previous;
  block(p->previous)->next = p->next;
}

// MCX.EXE 2.99.7.2601 @ 0x00648760 ?sort@UserHeap@@IAEXAAPAUHeapBlock@@@Z (UserHeap::sort): never called; preserved. docs/heaps.md:
// the block is EBX, which the original never loads from its argument, so `ebx` stands for the register; the head is this+0x24.
void UserHeap::sort(uint32_t& unusedArgument, uint32_t ebx) {
  (void)unusedArgument;
  uint32_t head = firstNearBlock;
  resort(ebx, head);
  firstNearBlock = head;
}

void UserHeap::resort(uint32_t b, uint32_t& head) {
  HeapBlock* p = block(b);
  uint32_t size = p->blockSize;
  uint32_t edi = p->next;
  if (edi == p->previous) {
    if (edi == b) return;
    head = b;
    if (size > block(edi)->blockSize) head = edi;
    return;
  }
  if (!(size > block(edi)->blockSize && edi != head)) {
    edi = p->previous;
    if (size >= block(edi)->blockSize) return;
    if (b == head) return;
  }
  unlinkFrom(b, head);
  uint32_t esi;
  if (p->previous == edi) {
    for (;;) {
      esi = edi;
      edi = block(edi)->previous;
      if (esi == head || !(block(edi)->blockSize > size)) break;
    }
    uint32_t t = esi;
    esi = edi;
    edi = t;
  } else {
    for (;;) {
      esi = edi;
      edi = block(edi)->next;
      if (edi == head || block(edi)->blockSize >= size) break;
    }
  }
  p->previous = esi;
  p->next = edi;
  block(esi)->next = b;
  block(edi)->previous = b;
  if (size < block(head)->blockSize) head = b;
}

bool heapZeroAllocations = false;

// MCX.EXE 2.99.7.2601 @ 0x00648020 ?malloc@UserHeap@@QAEPAXK@Z (UserHeap::malloc)
void* UserHeap::malloc(uint32_t memSize) {
  uint32_t head = firstNearBlock;
  uint32_t result = 0;
  uint32_t size = (memSize + 0xb) & ~3u;
  if (size < 0x10) size = 0x10;
  if (memSize != 0 && size >= memSize && head != 0) {
    uint32_t b = head;
    for (;;) {
      HeapBlock* p = block(b);
      if (p->blockSize >= size) {
        uint32_t rest = p->blockSize - size;
        if (rest < 0x10) {
          p->blockSize |= 1;
          unlinkFrom(b, head);
          result = b;
        } else {
          block(b + p->blockSize)->upperBlock += rest;
          p->blockSize = rest;
          uint32_t top = b + rest;
          block(top)->blockSize = size | 1;
          block(top)->upperBlock = b;
          uint32_t h = firstNearBlock;
          resort(b, h);
          firstNearBlock = h;
          result = top;
        }
        break;
      }
      b = p->next;
      if (b == head) break;
    }
  }
  firstNearBlock = head;
  if (result != 0 && heapZeroAllocations) std::memset(at(result + 8), 0, (block(result)->blockSize & ~1u) - 8);
  return result ? at(result + 8) : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00648230 ?free@UserHeap@@QAEJPAX@Z (UserHeap::free)
int32_t UserHeap::free(void* memBlock) {
  if (memBlock == nullptr) return 0;
  uintptr_t p = reinterpret_cast<uintptr_t>(memBlock);
  if (p < reinterpret_cast<uintptr_t>(getHeapPtr()) || p > reinterpret_cast<uintptr_t>(getHeapPtr()) + totalSize)
    return 0;
  uint32_t b = addressOf(memBlock) - 8;
  if (mergeWithLower(b) == 0) return 0;
  uint32_t up = block(b)->upperBlock;
  if (up != 0 && (block(up)->blockSize & 1) == 0) {
    uint32_t size = block(b)->blockSize & ~1u;
    block(up)->blockSize += size;
    block(up + block(up)->blockSize)->upperBlock = up;
    uint32_t h = firstNearBlock;
    resort(up, h);
    firstNearBlock = h;
    return int32_t(size);
  }
  block(b)->blockSize &= ~1u;
  relink(b);
  return int32_t(firstNearBlock);
}

// MCX.EXE 2.99.7.2601 @ 0x006483b0 ?calloc@UserHeap@@QAEPAXK@Z (UserHeap::calloc)
void* UserHeap::calloc(uint32_t) { return nullptr; }

// MCX.EXE 2.99.7.2601 @ 0x006483c0 ?walkHeap@UserHeap@@QAEXHHPAD@Z (UserHeap::walkHeap)
void UserHeap::walkHeap(int32_t printIt, int32_t skipAllocated, const char*) {
  uint32_t b = heapStart;
  if (b == 0 || heapState != 0) return;
  for (; block(b)->blockSize != 1; b += block(b)->blockSize & ~1u) {
    HeapBlock* p = block(b);
    bool ok = true;
    if (p->upperBlock != 0) ok = (block(p->upperBlock)->blockSize & ~1u) + p->upperBlock == b;
    if (ok) {
      ok = block(b + (p->blockSize & ~1u))->upperBlock == b;
      if (ok && (p->blockSize & 1) == 0) ok = block(p->previous)->next == b && block(p->next)->previous == b;
    }
    if (!ok) {
      heapState = HEAP_CORRUPT;
      if (ErrorHandler == nullptr) return;
      std::string text = std::string("Heap check failed.\n") + " " + (heapName ? heapName : "(null)") + "\n";
      ErrorHandler(HEAP_CORRUPT, text.c_str(), nullptr);
      return;
    }
    uint32_t inUse = p->blockSize & 1;
    if ((printIt != 0 && inUse == 0) || (printIt != 0 && skipAllocated == 0)) {
      char line[256];
      std::snprintf(line, sizeof line, "%s block at DS:%08X, size = %u \n", inUse ? "Allocated" : "Free", b,
                    p->blockSize & ~1u);
      if (heapDebugOutput != nullptr) heapDebugOutput(line);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00648670 ?getLastError@UserHeap@@QAEJXZ (UserHeap::getLastError)
int32_t UserHeap::getLastError() { return int32_t(heapState); }

// MCX.EXE 2.99.7.2601 @ 0x00648690 ?relink@UserHeap@@IAEXPAUHeapBlock@@@Z (UserHeap::relink)
void UserHeap::relink(uint32_t newBlock) {
  uint32_t head = firstNearBlock;
  HeapBlock* p = block(newBlock);
  if (head == 0) {
    head = newBlock;
    p->previous = newBlock;
    p->next = newBlock;
  } else {
    uint32_t e = head;
    if (p->blockSize < block(e)->blockSize) {
      head = newBlock;
    } else {
      do {
        e = block(e)->next;
      } while (e != firstNearBlock && p->blockSize > block(e)->blockSize);
    }
    e = block(e)->previous;
    p->next = block(e)->next;
    p->previous = e;
    block(e)->next = newBlock;
    block(p->next)->previous = newBlock;
  }
  firstNearBlock = head;
}

// MCX.EXE 2.99.7.2601 @ 0x00648700 ?unlink@UserHeap@@IAEXPAUHeapBlock@@@Z (UserHeap::unlink)
void UserHeap::unlink(uint32_t oldBlock) {
  uint32_t head = firstNearBlock;
  unlinkFrom(oldBlock, head);
  firstNearBlock = head;
}

// MCX.EXE 2.99.7.2601 @ 0x00648830 ?mergeWithLower@UserHeap@@IAEHPAUHeapBlock@@@Z (UserHeap::mergeWithLower)
int32_t UserHeap::mergeWithLower(uint32_t b) {
  uint32_t head = firstNearBlock;
  HeapBlock* p = block(b);
  uint32_t size = p->blockSize;
  bool ok = (size & 1) != 0 && block(b + size - 1)->upperBlock == b;
  if (ok && p->upperBlock != 0) ok = ((p->upperBlock + block(p->upperBlock)->blockSize) & ~1u) == b;
  if (!ok) {
    walkHeap(0, 0, " mergeFailed ");
    firstNearBlock = head;
    return 0;
  }
  size &= ~1u;
  uint32_t above = b + size;
  uint32_t aboveSize = block(above)->blockSize;
  if ((aboveSize & 1) == 0) {
    p->blockSize = (size + aboveSize) | 1;
    block(b + size + aboveSize)->upperBlock = b;
    unlinkFrom(above, head);
  }
  firstNearBlock = head;
  return 1;
}


// MCX.EXE 2.99.7.2601 @ 0x006488f0 ?addHeap@HeapList@@QAEXPAVHeapManager@@@Z (HeapList::addHeap)
void HeapList::addHeap(HeapManager* newHeap) {
  for (int i = 0; i < 256; i++) {
    if (heapRecords[i] == nullptr) {
      heapRecords[i] = newHeap;
      return;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00648940 ?removeHeap@HeapList@@QAEXPAVHeapManager@@@Z (HeapList::removeHeap)
void HeapList::removeHeap(HeapManager* oldHeap) {
  for (int i = 0; i < 256; i++) {
    if (heapRecords[i] == oldHeap) {
      heapRecords[i] = nullptr;
      return;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00648990 ?textToLong@@YAKPAD@Z (textToLong)
uint32_t textToLong(const char* hexString) {
  uint32_t result = 0;
  int32_t i = int32_t(std::strlen(hexString + 2));
  for (int32_t digit = 0; --i >= 0; digit++) {
    int c = static_cast<signed char>(hexString[2 + i]);
    if (c >= 'a' && c <= 'z') c -= 0x20;
    uint32_t u = uint32_t(c) & 0xff;
    uint32_t value;
    if (u >= 'A' && u <= 'F') value = u - 0x37;
    else if (u >= '0' && u <= '9') value = u - 0x30;
    else return 0;
    result += value << ((digit * 4) & 0x1f);
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x00648a90 ?longToText@@YAJPADJK@Z (longToText)
int32_t longToText(char* result, int32_t num, uint32_t bufLen) {
  char text[256];
  std::snprintf(text, sizeof text, "%08X", uint32_t(num));
  size_t length = std::strlen(text);
  if (length < bufLen) {
    std::memcpy(result, text, length);
    result[length] = '\0';
  }
  return 0;
}


namespace {

std::string vc6Fixed(double v) {
  return crtFixed(v, 6);
}

}

// MCX.EXE 2.99.7.2601 @ 0x00648b00 ?getStringFromMap@@YAJAAVFile@@KPAD@Z (getStringFromMap)
int32_t getStringFromMap(File& map, uint32_t address, char* name) {
  char key[12];
  longToText(key, int32_t(address - 0x601000), 9);
  // FIX (A): docs/fixes.md (getStringFromMap).
  uint8_t line[0x200] = {};
  char last[0x200] = {};
  const char* text = reinterpret_cast<const char*>(line);
  map.seek(0, 0);
  int32_t got = map.readLine(line, 0x1ff);
  while (!std::strstr(text, "  Address")) {
    if (got <= 0 || map.eof()) return 0;
    got = map.readLine(line, 0x1ff);
  }
  map.readLine(line, 0x1ff);
  map.readLine(line, 0x1ff);
  std::strncpy(last, text + 6, 0x1fe);
  while (std::strstr(text, "0001:")) {
    if (crt_strnicmp(text + 6, key, 8) > 0) {
      std::strncpy(name, last, 0x1fe);
      return int32_t(std::strlen(name));
    }
    std::strncpy(last, text + 6, 0x1fe);
    map.readLine(line, 0x1ff);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00648c80 ?dumpLog@HeapList@@QAEXXZ (HeapList::dumpLog)
void HeapList::dumpLog() {
  File log;
  log.create("heap.dump.log");
  File map;
  char line[1024];
  char function[0x204];
  int32_t heapNumber = 1;
  uint32_t committed = 0, freeInCommit = 0;
  for (int32_t i = 0; i < 0x100; i++) {
    HeapManager* h = heapRecords[i];
    if (!h) {
      std::snprintf(line, sizeof line, "ListNo: %d  is Freed", i);
      log.writeLine(line);
    } else {
      std::snprintf(line, sizeof line, "ListNo: %d     Heap: %d     Type: %d     Made by: %08X", i, heapNumber,
                    h->heapType(), h->owner());
      log.writeLine(line);
      if (getStringFromMap(map, h->owner(), function) != 0) {
        std::snprintf(line, sizeof line, "Made in Function : %s", function);
        log.writeLine(line);
      }
      uint8_t* start = h->getHeapPtr();
      std::snprintf(line, sizeof line, "HeapSize: %d     HeapStart: %08X", int32_t(h->tSize()),
                    start ? h->addressOf(start) : 0u);
      log.writeLine(line);
      committed += h->tSize();
      if (h->heapType() == 1) {
        auto* u = static_cast<UserHeap*>(h);
        std::snprintf(line, sizeof line, "TotalCoreLeft: %d     CoreLeft: %d", int32_t(u->totalCoreLeft()),
                      int32_t(u->coreLeft()));
        log.writeLine(line);
        const double percentFree = 1.0 - double(float(h->tSize() - u->coreLeft())) / double(h->tSize());
        const double fragLevel = double(float(u->coreLeft())) / double(u->totalCoreLeft());
        std::snprintf(line, sizeof line, "Frag Level: %s       PercentFree: %s", vc6Fixed(fragLevel).c_str(),
                      vc6Fixed(percentFree).c_str());
        log.writeLine(line);
        freeInCommit += u->coreLeft();
      }
      heapNumber++;
    }
    log.writeLine("---------------------------");
  }
  std::snprintf(line, sizeof line, "Total Committed Memory: %d      Total Free in Commit: %d", int32_t(committed),
                int32_t(freeInCommit));
  log.writeLine(line);
  log.writeLine("---------------------------");
  log.close();
}

namespace {
constexpr size_t OBJECT_HEADER = 16;
}

void* heapObjectNew(UserHeap* heap, size_t size, uint32_t originalSize) noexcept {
  void* block = heap->malloc(originalSize);
  if (block == nullptr) return nullptr;
  auto* raw = static_cast<uint8_t*>(std::calloc(1, OBJECT_HEADER + size));
  if (raw == nullptr) {
    heap->free(block);
    return nullptr;
  }
  const uint32_t address = heap->addressOf(block);
  std::memcpy(raw, &address, 4);
  if (heapObjectMade != nullptr) heapObjectMade(raw + OBJECT_HEADER, address, originalSize);
  return raw + OBJECT_HEADER;
}

void (*heapObjectMade)(const void* p, uint32_t address, uint32_t originalSize) = nullptr;
void (*heapObjectFreed)(const void* p) = nullptr;

void heapObjectDelete(UserHeap* heap, void* p) noexcept {
  if (p == nullptr) return;
  if (heapObjectFreed != nullptr) heapObjectFreed(p);
  uint8_t* raw = static_cast<uint8_t*>(p) - OBJECT_HEADER;
  uint32_t address;
  std::memcpy(&address, raw, 4);
  heap->free(heap->at(address));
  std::free(raw);
}

void heapObjectAbandon(void* p) noexcept {
  if (p != nullptr && heapObjectFreed != nullptr) heapObjectFreed(p);
  if (p != nullptr) std::free(static_cast<uint8_t*>(p) - OBJECT_HEADER);
}

uint32_t heapObjectAddress(UserHeap*, const void* p) noexcept {
  if (p == nullptr) return 0;
  uint32_t address;
  std::memcpy(&address, static_cast<const uint8_t*>(p) - OBJECT_HEADER, 4);
  return address;
}


namespace {
// FIX (A): docs/fixes.md (File::open).
void* crtMalloc(uint32_t size) { return std::malloc(size ? size : 1); }
bool inSystemHeap(const void* p) {
  if (systemHeap == nullptr || systemHeap->heap == nullptr || p == nullptr) return false;
  const auto* b = static_cast<const uint8_t*>(p);
  return b >= systemHeap->heap && b < systemHeap->heap + systemHeap->totalSize;
}
void crtFree(void* p) {
  if (!inSystemHeap(p)) std::free(p);
}
}

bool systemHeapRunning() noexcept { return systemHeap != nullptr && systemHeap->heapSize != 0; }

void* runningHeapMalloc(uint32_t size) noexcept {
  return systemHeapRunning() ? systemHeap->malloc(size) : crtMalloc(size);
}

void runningHeapFree(void* p) noexcept {
  if (systemHeapRunning())
    systemHeap->free(p);
  else
    crtFree(p);
}

void* systemHeapMalloc(uint32_t size) noexcept {
  return systemHeap != nullptr ? systemHeap->malloc(size) : crtMalloc(size);
}

void systemHeapFree(void* p) noexcept {
  if (systemHeap != nullptr)
    systemHeap->free(p);
  else
    crtFree(p);
}

namespace {
std::unordered_set<const void*>& heapFiles() {
  static std::unordered_set<const void*> made;
  return made;
}
}

void* fileObjectNew(size_t size, uint32_t originalSize) noexcept {
  if (systemHeapRunning()) {
    void* p = heapObjectNew(systemHeap, size, originalSize);
    if (p) heapFiles().insert(p);
    return p;
  }
  auto* raw = static_cast<uint8_t*>(std::calloc(1, OBJECT_HEADER + size));
  return raw == nullptr ? nullptr : raw + OBJECT_HEADER;
}

void fileObjectDelete(void* p) noexcept {
  if (p == nullptr) return;
  if (heapObjectFreed != nullptr) heapObjectFreed(p);
  uint8_t* raw = static_cast<uint8_t*>(p) - OBJECT_HEADER;
  uint32_t address;
  std::memcpy(&address, raw, 4);
  // FIX (A): docs/fixes.md (fileObjectDelete).
  if (address != 0 && systemHeapRunning()) systemHeap->free(systemHeap->at(address));
  heapFiles().erase(p);
  std::free(raw);
}

uint32_t fileObjectBlock(const void* p) noexcept {
  if (p == nullptr || heapFiles().count(p) == 0) return 0;
  return heapObjectAddress(systemHeap, p);
}
