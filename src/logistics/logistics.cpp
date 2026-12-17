#include "logistics/mrblock.h"
#include "crt/x87cmp.h"
#include "logistics/invblock.h"
#include "logistics/logistics.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "Vfx/vfx3d.h"
#include "crt/ftol.h"
#include "gui/aport.h"
#include "Vfx/sprites.h"
#include "gui/asystem.h"
#include "logistics/loggen.h"

InventoryHooks inventoryHooks;
LogisticsHooks logisticsHooks;
char objectDesc[0x20] = "desc.fit";  // 0x00797804
const uint8_t* logisticDialogFadeTable = AlphaTable + 0x10100;  // 0x00794740 holds 0x00800ad0 (0x007f09d0 + 0x10100)
const uint8_t* logisticFadeTable = AlphaTable + 0x10000;  // 0x00794738 starts as 0x008009d0, AlphaTable's row 256 (0x007f09d0)

namespace {
const int32_t iconFade[][3] = {{242, 241, 240}, {245, 244, 243}, {239, 238, 237}, {19, 19, 19}};  // 0x007965e0 (invblock.obj)

LogInventoryItem* newItem() {
  return static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
}

void freeStat(LogInventoryStat* stat) { heapObjectDelete(logisticsHeap, stat); }

int32_t tableIndexOf(uint8_t masterId) {
  for (int32_t i = 0; i < logFields.idCount; ++i)
    if (masterId == logFields.idTable[i]) return i;
  return 0;
}

void makeBlocks(LogInventoryItem* item) {
  auto* purchase = new CompPurchaseBlock;
  item->purchase = purchase;
  if (inventoryHooks.initPurchaseBlock) inventoryHooks.initPurchaseBlock(purchase, item);
  else purchase->init(item);
  item->purchase->index = item->field08;
  auto* inventory = new CompInventoryBlock;
  item->inventory = inventory;
  if (inventoryHooks.initInventoryBlock) inventoryHooks.initInventoryBlock(inventory, item);
  else inventory->init(item);
}

int32_t nameCompare(const MasterComponent& a, const MasterComponent& b) {
  const auto* x = reinterpret_cast<const uint8_t*>(a.name);
  const auto* y = reinterpret_cast<const uint8_t*>(b.name);
  for (;; ++x, ++y) {
    if (*x != *y) return *x < *y ? -1 : 1;
    if (*x == 0) return 0;
  }
}

MasterComponent& master(int32_t id) { return MasterComponentList[id]; }
}  // namespace

void* InventoryList::operator new(size_t size) noexcept { return heapObjectNew(logisticsHeap, size, 0xc); }
void InventoryList::operator delete(void* p) { heapObjectDelete(logisticsHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x006e7980 ?__0InventoryList@@QAE@XZ (InventoryList::InventoryList)
InventoryList::InventoryList() {
  head = nullptr;
  count = 0;
  statCounter = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e7990 ?loadDescription@InventoryList@@QAEXJPAU_LogInventoryItem@@@Z
void InventoryList::loadDescription(int32_t index, LogInventoryItem* item) {
  if (item == nullptr) item = getItemInfo(index);
  if (item->description != nullptr) return;
  FitIniFile file;
  char buffer[1024];
  std::snprintf(buffer, sizeof buffer, "%s%s", objectPath, objectDesc);
  uint32_t result = uint32_t(file.open(buffer, READ, 0x32));
  Assert(result == 0, result, "Could not open description file", nullptr);
  std::snprintf(buffer, sizeof buffer, "Desc%d", int32_t(item->masterId));
  if (file.seekBlock(buffer) != 0) return;
  result = uint32_t(file.readIdString("DescString", buffer, 0x3ff));
  Assert(result == 0 || result == 0xfada0003, result, "Could not read description string", nullptr);
  const size_t length = std::strlen(buffer);
  char* text = static_cast<char*>(logisticsHeap->malloc(uint32_t(length + 5)));
  item->description = text;
  std::snprintf(text, length + 5, "%%fc4%s", buffer);
  text[length + 4] = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e7af0 ?createStat@InventoryList@@QAEPAU_LogInventoryStat@@EEHEFFE@Z
LogInventoryStat* InventoryList::createStat(uint8_t a, uint8_t b, int32_t c, uint8_t d, int16_t e, int16_t f, uint8_t g) {
  auto* stat = static_cast<LogInventoryStat*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryStat), 0x1c));
  Assert(stat != nullptr, 0, " no RAM for Invntory stat ", nullptr);
  stat->id = statCounter;
  stat->hit = b;
  statCounter = uint8_t(statCounter + 1);
  stat->field0e = e;
  stat->field04 = c;
  stat->field0c = d;
  stat->field10 = f;
  stat->location = g;
  stat->next = nullptr;
  stat->field14 = a;
  return stat;
}

// MCX.EXE 2.99.7.2601 @ 0x006e7b80 ?getItemInfo@InventoryList@@QAEPAU_LogInventoryItem@@J@Z
LogInventoryItem* InventoryList::getItemInfo(int32_t index) {
  if (index < count && -1 < index) {
    LogInventoryItem* item = head;
    for (; index > 0; --index) item = item->next;
    return item;
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006e7bb0 ?addCountToItem@InventoryList@@QAEXJJ@Z
void InventoryList::addCountToItem(int32_t amount, int32_t masterId) {
  LogInventoryItem* item = head;
  if (item == nullptr) return;
  while (masterId < int32_t(item->masterId)) {
    item = item->next;
    if (item == nullptr) return;
  }
  if (masterId == int32_t(item->masterId)) {
    const int32_t before = item->count;
    item->count = before + amount;
    if (before + amount < 0) item->count = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e7c40 ?destroy@InventoryList@@QAEXXZ
void InventoryList::destroy() {
  LogInventoryItem* item = head;
  while (item != nullptr) {
    if (item->description != nullptr) {
      logisticsHeap->free(item->description);
      item->description = nullptr;
    }
    if (item->purchase != nullptr) {
      delete item->purchase;
      item->purchase = nullptr;
    }
    if (item->inventory != nullptr) {
      delete item->inventory;
      item->inventory = nullptr;
    }
    LogInventoryStat* stat = item->stats;
    while (stat != nullptr) {
      LogInventoryStat* next = stat->next;
      freeStat(stat);
      stat = next;
    }
    LogInventoryItem* next = item->next;
    heapObjectDelete(logisticsHeap, item);
    item = next;
  }
  head = nullptr;
  count = 0;
  statCounter = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e7ce0 ?addItem@InventoryList@@QAEJEPAU_LogInventoryStat@@J@Z
int32_t InventoryList::addItem(uint8_t masterId, LogInventoryStat* stat, int32_t withBlocks) {
  const int32_t value = logFields.itemValue[masterId];
  LogInventoryItem* cursor = head;
  LogInventoryItem* before = nullptr;
  if (head == nullptr) {
    LogInventoryItem* item = newItem();
    item->masterId = masterId;
    head = item;
    const MasterComponent& mc = master(masterId);
    item->count = mc.form == 10 ? 1 : int32_t(stat->field10);
    item->next = nullptr;
    item->stats = stat;
    std::strncpy(item->name, mc.name, 0x1d);
    item->name[0x1c] = 0;
    ++count;
    item->field04 = mc.masterID;
    const uint8_t id = stat->id;
    item->field30 = 0;
    item->field08 = value;
    item->field30 = tableIndexOf(masterId);
    if (withBlocks != -1) {
      makeBlocks(item);
      item->description = nullptr;
      item->inventory->listIndex = item->field08;
      return id;
    }
    item->purchase = nullptr;
    item->inventory = nullptr;
    item->description = nullptr;
    return id;
  }
  do {
    LogInventoryItem* item = cursor;
    if (item->masterId <= masterId) {
      cursor = item;
      if (item != nullptr && masterId == item->masterId) {
        LogInventoryStat* first = item->stats;
        // FIX (A): docs/fixes.md (InventoryList::addItem): an item whose statistics are gone (0x006e7d91 reads +0x14 of null)
        if (first == nullptr || first->field14 < stat->field14) {
          stat->next = first;
          ++item->count;
          const uint8_t id = stat->id;
          item->stats = stat;
          return id;
        }
        LogInventoryStat* walk = first;
        LogInventoryStat* after = walk->next;
        while (after != nullptr && walk->field14 < stat->field14) {
          walk = after;
          after = after->next;
        }
        stat->next = walk->next;
        walk->next = stat;
        ++item->count;
        return stat->id;
      }
      break;
    }
    cursor = item->next;
    before = item;
  } while (cursor != nullptr);
  LogInventoryItem* item = newItem();
  const MasterComponent& mc = master(masterId);
  item->masterId = masterId;
  std::strncpy(item->name, mc.name, 0x1c);
  item->name[0x1c] = 0;
  item->field04 = mc.masterID;
  item->count = mc.form == 10 ? 1 : int32_t(stat->field10);
  item->stats = stat;
  item->next = cursor;
  item->field30 = 0;
  item->field08 = value;
  item->field30 = tableIndexOf(masterId);
  if (withBlocks == -1) {
    item->purchase = nullptr;
    item->inventory = nullptr;
  } else {
    makeBlocks(item);
    item->inventory->listIndex = item->field08;
  }
  item->description = nullptr;
  loadDescription(0, item);
  if (before != nullptr) {
    before->next = item;
    ++count;
    return stat->id;
  }
  head = item;
  ++count;
  return stat->id;
}

// MCX.EXE 2.99.7.2601 @ 0x006e80a0 ?removeItem@InventoryList@@QAEJEJ@Z
int32_t InventoryList::removeItem(uint8_t masterId, int32_t statId) {
  LogInventoryItem* before = nullptr;
  LogInventoryItem* item = head;
  if (item == nullptr) return -1;
  while (masterId < item->masterId) {
    LogInventoryItem* next = item->next;
    before = item;
    if (next == nullptr) return -1;
    item = next;
  }
  if (item->masterId != masterId) return -1;
  if (item->count == 1) {
    freeStat(item->stats);
    if (before == nullptr)
      head = item->next;
    else
      before->next = item->next;
    if (item->purchase != nullptr) delete item->purchase;
    if (item->inventory != nullptr) delete item->inventory;
    if (item->description != nullptr) logisticsHeap->free(item->description);
    heapObjectDelete(logisticsHeap, item);
    --count;
    return 0;
  }
  LogInventoryStat* stat = item->stats;
  LogInventoryStat* previous = nullptr;
  bool found = false;
  while (stat != nullptr) {
    if (statId < 0 || statId == int32_t(stat->id)) {
      found = stat != nullptr && int32_t(stat->id) == statId;
      break;
    }
    previous = stat;
    stat = stat->next;
  }
  if (found || statId == -1) {
    // FIX (A): docs/fixes.md (InventoryList): the original reads the list's end when the item has no copies.
    if (stat == nullptr) return -1;
    if (previous == nullptr)
      item->stats = stat->next;
    else
      previous->next = stat->next;
    freeStat(stat);
    --item->count;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006e81d0 ?getItemStatIndex@InventoryList@@QAEPAU_LogInventoryItem@@J@Z
LogInventoryItem* InventoryList::getItemStatIndex(int32_t statId) {
  for (LogInventoryItem* item = head; item != nullptr; item = item->next)
    for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next)
      if (int32_t(stat->id) == statId) return item;
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006e8210 ?getItemStatID@InventoryList@@QAEJEJ@Z (never called; preserved)
int32_t InventoryList::getItemStatID(uint8_t masterId, int32_t index) {
  LogInventoryItem* item = head;
  for (;; item = item->next) {
    if (item == nullptr) return -1;
    if (item->masterId <= masterId) break;
  }
  if (item->masterId != masterId) return -1;
  if (item->count <= index) return -1;
  LogInventoryStat* stat = item->stats;
  for (; index > 0; --index) stat = stat->next;
  return stat->id;
}

// MCX.EXE 2.99.7.2601 @ 0x006e8260 ?getIndexFromMasterID@InventoryList@@QAEJE@Z
int32_t InventoryList::getIndexFromMasterID(uint8_t masterId) {
  LogInventoryItem* item = head;
  for (int32_t i = 0; i < count; ++i, item = item->next)
    if (item->masterId == masterId) return i;
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006e8290 ?getMasterIDFromIndex@InventoryList@@QAEJJ@Z
int32_t InventoryList::getMasterIDFromIndex(int32_t index) {
  if (count <= index) return 0xff;
  LogInventoryItem* item = head;
  if (item == nullptr) return 0xff;  // FIX (A): docs/fixes.md (InventoryList): a negative index on an empty list reads +0 of null
  for (; index > 0; --index) item = item->next;
  return item->masterId;
}

namespace {
LogInventoryStat* findStat(InventoryList* list, uint8_t statId) {
  LogInventoryItem* item = list->head;
  if (item == nullptr) return nullptr;  // FIX (A): docs/fixes.md (InventoryList): an empty list; 0x006e8320, 0x006e8380, 0x006e8450 and 0x006e84c0 read +0x38 of the null head
  LogInventoryStat* stat = item->stats;
  for (int32_t i = 0; i < list->count; ++i) {
    for (int32_t k = 0; k < item->count; ++k) {
      if (stat->id == statId) return stat;
      stat = stat->next;
    }
    item = item->next;
    if (item != nullptr) stat = item->stats;
  }
  return nullptr;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006e82c0 ?getMasterID@InventoryList@@QAEEE@Z (never called; preserved)
uint8_t InventoryList::getMasterID(uint8_t statId) {
  LogInventoryItem* item = head;
  if (item == nullptr) return 0xff;  // FIX (A): docs/fixes.md (InventoryList): an empty list; the original reads the null head
  LogInventoryStat* stat = item->stats;
  for (int32_t i = 0; i < count; ++i) {
    for (int32_t k = 0; k < item->count; ++k) {
      if (stat->id == statId) return item->masterId;
      stat = stat->next;
    }
    item = item->next;
    if (item != nullptr) stat = item->stats;
  }
  return 0xff;
}

// MCX.EXE 2.99.7.2601 @ 0x006e8320 ?getFacing@InventoryList@@QAEEE@Z
uint8_t InventoryList::getFacing(uint8_t statId) {
  LogInventoryStat* stat = findStat(this, statId);
  return stat != nullptr ? stat->field0c : 0xff;
}

// MCX.EXE 2.99.7.2601 @ 0x006e8380 ?getAmount@InventoryList@@QAEJE@Z (never called; preserved)
int32_t InventoryList::getAmount(uint8_t statId) {
  LogInventoryStat* stat = findStat(this, statId);
  return stat != nullptr ? int32_t(stat->field10) : 0xff;
}

// MCX.EXE 2.99.7.2601 @ 0x006e83f0 ?getItemName@InventoryList@@QAEPADE@Z (never called; preserved)
char* InventoryList::getItemName(uint8_t index) {
  if (count <= int32_t(index)) return nullptr;
  LogInventoryItem* item = head;
  for (int32_t i = index; i > 0; --i) item = item->next;
  return item->name;
}

// MCX.EXE 2.99.7.2601 @ 0x006e8420 ?getItemCount@InventoryList@@QAEJE@Z
int32_t InventoryList::getItemCount(uint8_t masterId) {
  LogInventoryItem* item = head;
  if (item == nullptr) return 0;
  while (masterId < item->masterId) {
    item = item->next;
    if (item == nullptr) return 0;
  }
  return item->masterId == masterId ? item->count : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e8450 ?hitItem@InventoryList@@QAEJEE@Z
int32_t InventoryList::hitItem(uint8_t statId, uint8_t hit) {
  LogInventoryStat* stat = findStat(this, statId);
  if (stat == nullptr) return -1;
  stat->hit = hit;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e84c0 ?setStatLoc@InventoryList@@QAEJEJ@Z
int32_t InventoryList::setStatLoc(uint8_t statId, int32_t location) {
  LogInventoryStat* stat = findStat(this, statId);
  if (stat == nullptr) return -1;
  stat->location = uint8_t(location);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e8530 ?getBinaryData@InventoryList@@QAEJPAX@Z
int32_t InventoryList::getBinaryData(void* buffer) {
  if (buffer == nullptr) {
    int32_t size = 4;
    for (int32_t i = count; i > 0; --i) size += 5 + head->count * 0x1c;  // 0x006e8546
    return size;
  }
  if (count == 0) return 4;
  auto* out = static_cast<uint8_t*>(buffer);
  std::memcpy(out, &count, 4);
  out += 4;
  LogInventoryItem* item = head;
  // 0x006e85a3: `lea edi, [ebp+8]` (docs/fixes.md, InventoryList::getBinaryData)
  for (int32_t left = count; left > 0; --left, item = item->next) {
    out[0] = item->masterId;
    std::memcpy(out + 1, &item->count, 4);
    out += 5;
    if (item->count > 0 && left > 1) return 4;  // FIX (A): docs/fixes.md (InventoryList::getBinaryData)
  }
  return 4;
}

// MCX.EXE 2.99.7.2601 @ 0x006e85e0 ?sortRange@InventoryList@@QAEPAJXZ
int32_t* InventoryList::sortRange() {
  const size_t bytes = size_t(count) * 4;
  auto* a2 = static_cast<int32_t*>(::operator new(bytes));
  auto* a7 = static_cast<int32_t*>(::operator new(bytes));
  auto* a8 = static_cast<int32_t*>(::operator new(bytes));
  auto* a9 = static_cast<int32_t*>(::operator new(bytes));
  std::memset(a2, 0, bytes);
  std::memset(a7, 0, bytes);
  std::memset(a8, 0, bytes);
  std::memset(a9, 0, bytes);
  int32_t n2 = 0, n7 = 0, n8 = 0, n9 = 0;
  int32_t* result = a7;
  int32_t* p2 = a2;
  int32_t* p7 = a7;
  int32_t* p8 = a8;
  int32_t* p9 = a9;
  if (count != 1 && -1 < count - 1) {
    int32_t i = 0;
    do {
      const int32_t id = getMasterIDFromIndex(i);
      switch (master(id).weapon.type) {
        case 2: ++n2; *p2++ = i; break;
        case 7: ++n7; *p7++ = i; break;
        case 8: ++n8; *p8++ = i; break;
        case 9: *p9++ = i; ++n9; break;
        default: break;
      }
      ++i;
    } while (i < count - 1);
  }
  result = a7;
  const int32_t total = n9 + n8 + n7 + n2;
  if (total != 0) {
    result = static_cast<int32_t*>(::operator new(size_t(total) * 4));
    auto key = [&](int32_t index) { return master(getMasterIDFromIndex(index)).weapon.range[3]; };
    auto pass = [&](int32_t* arr, int32_t outer, int32_t size) {
      int32_t* at = arr;
      int32_t k = 1;
      bool more;
      do {
        if (k < size) {
          int32_t left = size - k;
          int32_t* other = at;
          do {
            ++other;
            const int32_t current = *at;
            const float currentKey = key(current);
            const int32_t next = *other;
            if (x87Below(key(next), currentKey)) {  // 0x6e8757
              *at = next;
              *other = current;
            }
            --left;
          } while (left != 0);
        }
        ++at;
        more = k < outer - 1;
        ++k;
      } while (more);
    };
    if (n7 != 1 && -1 < n7 - 1) {
      pass(a7, n7, n7);
      if (0 < n7 - 1) {
        pass(a9, n7, n9);
        if (0 < n7 - 1) pass(a8, n7, n8);
      }
    }
    if (n2 != 1 && -1 < n2 - 1) pass(a2, n2, n2);
    int32_t at = 0;
    for (int32_t k = 0; k < n7; ++k) result[at++] = a7[k];
    for (int32_t k = 0; k < n9; ++k) result[at++] = a9[k];
    for (int32_t k = 0; k < n8; ++k) result[at++] = a8[k];
    for (int32_t k = 0; k < n2; ++k) result[at++] = a2[k];
  } else {
    // FIX (A): docs/fixes.md (InventoryList): nothing sorted, the original returns the freed second array.
    result = static_cast<int32_t*>(::operator new(bytes > 0 ? bytes : 4));
    std::memset(result, 0, bytes > 0 ? bytes : 4);
  }
  ::operator delete(a2);
  ::operator delete(a7);
  ::operator delete(a8);
  ::operator delete(a9);
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006e8a70 ?sortName@InventoryList@@QAEPAJXZ
int32_t* InventoryList::sortName() {
  const size_t bytes = size_t(count) * 4;
  auto* a2 = static_cast<int32_t*>(::operator new(bytes));
  auto* a7 = static_cast<int32_t*>(::operator new(bytes));
  auto* a8 = static_cast<int32_t*>(::operator new(bytes));
  auto* a9 = static_cast<int32_t*>(::operator new(bytes));
  std::memset(a2, 0, bytes);
  std::memset(a7, 0, bytes);
  std::memset(a8, 0, bytes);
  std::memset(a9, 0, bytes);
  int32_t n2 = 0, n7 = 0, n8 = 0, n9 = 0;
  int32_t* p2 = a2;
  int32_t* p7 = a7;
  int32_t* p8 = a8;
  int32_t* p9 = a9;
  if (count != 1 && -1 < count - 1) {
    int32_t i = 0;
    do {
      const int32_t id = getMasterIDFromIndex(i);
      switch (master(id).form) {
        case 2: ++n2; *p2++ = i; break;
        case 7: ++n7; *p7++ = i; break;
        case 8: ++n8; *p8++ = i; break;
        case 9: *p9++ = i; ++n9; break;
        default: break;
      }
      ++i;
    } while (i < count - 1);
  }
  int32_t* result = nullptr;
  const int32_t total = n9 + n8 + n7 + n2;
  if (total != 0) {
    result = static_cast<int32_t*>(::operator new(size_t(total) * 4));
    auto name = [&](int32_t index) -> const MasterComponent& { return master(getMasterIDFromIndex(index)); };
    auto pass = [&](int32_t* arr, int32_t outer, int32_t size) {
      int32_t* at = arr;
      int32_t k = 1;
      bool more;
      do {
        if (k < size) {
          int32_t left = size - k;
          int32_t* other = at;
          do {
            ++other;
            const int32_t next = *other;
            const int32_t current = *at;
            if (nameCompare(name(current), name(next)) > 0) {
              *at = next;
              *other = current;
            }
            --left;
          } while (left != 0);
        }
        ++at;
        more = k < outer - 1;
        ++k;
      } while (more);
    };
    if (n7 != 1 && -1 < n7 - 1) {
      // 0x006e8b9f..0x006e8c57
      int32_t k = 1;
      bool more;
      do {
        if (k < n7) {
          const int32_t held = a9[k - 1];
          for (int32_t other = k; other < n7; ++other) {
            if (nameCompare(name(held), name(a9[other])) > 0) {
              const int32_t swap = a7[k - 1];
              a7[k - 1] = a7[other];
              a7[other] = swap;
            }
          }
        }
        more = k < n7 - 1;
        ++k;
      } while (more);
      if (0 < n7 - 1) {
        pass(a9, n7, n9);
        if (0 < n7 - 1) pass(a8, n7, n8);
      }
    }
    if (n2 != 1 && -1 < n2 - 1) pass(a2, n2, n2);
    int32_t at = 0;
    for (int32_t k = 0; k < n7; ++k) result[at++] = a7[k];
    for (int32_t k = 0; k < n9; ++k) result[at++] = a9[k];
    for (int32_t k = 0; k < n8; ++k) result[at++] = a8[k];
    for (int32_t k = 0; k < n2; ++k) result[at++] = a2[k];
  } else {
    // FIX (A): docs/fixes.md (InventoryList): nothing sorted, the original returns its uninitialized result pointer.
    result = static_cast<int32_t*>(::operator new(bytes > 0 ? bytes : 4));
    std::memset(result, 0, bytes > 0 ? bytes : 4);
  }
  ::operator delete(a2);
  ::operator delete(a7);
  ::operator delete(a8);
  ::operator delete(a9);
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006e7910 ?logisticsCallback@@YAXXZ
void logisticsCallback() {}

// MCX.EXE 2.99.7.2601 @ 0x006e7920 ?CompareLogMechIDs@@YAHPBX0@Z (CompareLogMechIDs)
int32_t CompareLogMechIDs(const void* a, const void* b) {
  const LogMech* x = *static_cast<LogMech* const*>(a);
  const LogMech* y = *static_cast<LogMech* const*>(b);
  int32_t xId, yId;
  std::memcpy(&xId, x->fileName + 4, 4);
  std::memcpy(&yId, y->fileName + 4, 4);
  if (xId < yId) return -1;
  return yId < xId;
}

// MCX.EXE 2.99.7.2601 @ 0x006e7950 ?CompareLogVehicleIDs@@YAHPBX0@Z (CompareLogVehicleIDs)
int32_t CompareLogVehicleIDs(const void* a, const void* b) {
  const LogVehicle* x = *static_cast<LogVehicle* const*>(a);
  const LogVehicle* y = *static_cast<LogVehicle* const*>(b);
  int32_t xId, yId;
  std::memcpy(&xId, x->fileName + 4, 4);
  std::memcpy(&yId, y->fileName + 4, 4);
  if (xId < yId) return -1;
  return yId < xId;
}

// MCX.EXE 2.99.7.2601 @ 0x006fc7d0 ?display@DragIcon@@UAEXXZ (DragIcon::display)
void DragIcon::display() {
  if (IsShowing() != 0) VFX_pane_copy(lport()->frame(), 0, 0, frameValue, 0, 0, -1);
}

// MCX.EXE 2.99.7.2601 @ 0x006ffa10 ??2DropSlot@@SAPAXI@Z (DropSlot::operator new)
void* DropSlot::operator new(size_t size) noexcept { return heapObjectNew(logisticsHeap, size, 0xc); }
// MCX.EXE 2.99.7.2601 @ 0x006ffa30 ??3DropSlot@@SAXPAX@Z (DropSlot::operator delete)
void DropSlot::operator delete(void* p) { heapObjectDelete(logisticsHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x006fae20 ?setPilot@Logistics@@QAEXJJ@Z
void Logistics::setPilot(int32_t mechIndex, int32_t pilotIndex) {
  LogMechList* list = logFields.mechsB;
  const int32_t mechs = list->getMechCount();
  if (mechIndex >= mechs) return;
  LogMech* mech = nullptr;
  list->getMechInfo(mechIndex, &mech);
  LogWarrior* warrior = nullptr;
  if (pilotIndex >= 0) {
    logFields.warriorsB->getWarriorInfo(pilotIndex, warrior);
    static_cast<PilotInventoryBlock*>(warrior->block)->mech = mech;
    mech->pilot = pilotIndex;
    if (logisticsHooks.setPilotStats != nullptr) logisticsHooks.setPilotStats(mech->repairBlock, nullptr);
    else static_cast<MechRepairBlock*>(mech->repairBlock)->setPilotStats(nullptr);
    if (logisticsHooks.setPilotHealth != nullptr) logisticsHooks.setPilotHealth(mech->repairBlock, nullptr);
    else static_cast<MechRepairBlock*>(mech->repairBlock)->setPilotHealth(nullptr);
    mech->calcPilotModifier();
    return;
  }
  logFields.warriorsB->getWarriorInfo(mech->pilot, warrior);
  static_cast<PilotInventoryBlock*>(warrior->block)->mech = nullptr;
  if (logisticsHooks.clearPilot != nullptr) logisticsHooks.clearPilot(mech->repairBlock);
  else static_cast<MechRepairBlock*>(mech->repairBlock)->clearPilot();
  mech->pilot = pilotIndex;
  mech->calcPilotModifier();
}

// MCX.EXE 2.99.7.2601 @ 0x006faf10 ?reorderMechs@Logistics@@QAEXXZ
void Logistics::reorderMechs() {
  LogMechList* a = logFields.mechsA;
  LogMech* previous = nullptr;
  LogMech* next = a->head;
  LogMech* current;
  LogMech* before;
  while (current = next, before = previous, current != nullptr) {
    next = current->next;
    previous = current;
    if (current->assigned != 0) {
      if (before == nullptr)
        a->head = next;
      else
        before->next = next;
      LogMechList* b = logFields.mechsB;
      LogMech* oldHead = b->head;
      b->head = current;
      current->next = oldHead;
      --a->count;
      ++b->count;
    }
  }
  LogMechList* b = logFields.mechsB;
  LogMech* walk = a->head;
  LogMech* tail = nullptr;
  LogMech* last = nullptr;
  next = b->head;
  while (current = next, before = last, current != nullptr) {
    next = current->next;
    last = current;
    LogMech* at = walk;
    if (current->assigned == 0) {
      while (walk = at, walk != nullptr && walk->sortKey < current->sortKey) {
        tail = walk;
        at = walk->next;
      }
      if (tail == nullptr) {
        if (before == nullptr)
          b->head = b->head->next;
        else
          before->next = next;
        LogMech* oldHead = a->head;
        a->head = current;
        current->next = oldHead;
      } else if (before == nullptr) {
        LogMech* second = b->head->next;
        current->next = walk;
        b->head = second;
        tail->next = current;
      } else {
        before->next = next;
        current->next = walk;
        tail->next = current;
      }
      ++a->count;
      --b->count;
    }
  }
  int32_t index = 0;
  for (LogMech* m = a->head; m != nullptr; m = m->next) m->block->index = index++;
  index = 0;
  for (LogMech* m = b->head; m != nullptr; m = m->next) m->block->index = index++;
}

// MCX.EXE 2.99.7.2601 @ 0x006fb080 ?reorderVehicles@Logistics@@QAEXXZ
void Logistics::reorderVehicles() {
  LogVehicleList* a = logFields.vehiclesA;
  LogVehicle* previous = nullptr;
  LogVehicle* next = a->head;
  LogVehicle* current;
  LogVehicle* before;
  while (current = next, before = previous, current != nullptr) {
    next = current->next;
    previous = current;
    if (current->assigned != 0) {
      if (before == nullptr)
        a->head = next;
      else
        before->next = next;
      LogVehicleList* b = logFields.vehiclesB;
      LogVehicle* oldHead = b->head;
      b->head = current;
      current->next = oldHead;
      --a->count;
      ++b->count;
    }
  }
  LogVehicleList* b = logFields.vehiclesB;
  LogVehicle* walk = a->head;
  LogVehicle* tail = nullptr;
  LogVehicle* last = nullptr;
  next = b->head;
  while (current = next, before = last, current != nullptr) {
    next = current->next;
    last = current;
    if (current->assigned == 0) {
      for (; walk != nullptr && x87Below(walk->curTonnage, current->curTonnage); walk = walk->next) tail = walk;  // 0x6fb109
      if (tail == nullptr) {
        if (before == nullptr)
          b->head = b->head->next;
        else
          before->next = next;
        LogVehicle* oldHead = a->head;
        a->head = current;
        current->next = oldHead;
      } else if (before == nullptr) {
        LogVehicle* second = b->head->next;
        current->next = walk;
        b->head = second;
        tail->next = current;
      } else {
        before->next = next;
        current->next = walk;
        tail->next = current;
      }
      ++a->count;
      --b->count;
    }
  }
  int32_t index = 0;
  for (LogVehicle* v = a->head; v != nullptr; v = v->next) v->block->index = index++;
  index = 0;
  for (LogVehicle* v = b->head; v != nullptr; v = v->next) v->block->index = index++;
}

// MCX.EXE 2.99.7.2601 @ 0x006fb1f0 ?reorderWarriors@Logistics@@QAEXXZ
void Logistics::reorderWarriors() {
  LogWarriorList* a = logFields.warriorsA;
  LogWarriorList* b = logFields.warriorsB;
  LogWarrior* tail = nullptr;       // iVar10
  LogWarrior* walkB = b->head;      // iVar7
  LogWarrior* next = a->head;       // iVar9
  LogWarrior* current = nullptr;    // iVar8
  LogWarrior* previous;             // iVar5
  while (previous = current, current = next, current != nullptr) {
    next = current->next;
    if (current->assigned != 0) {
      if (walkB != nullptr) {
        do {
          LogWarrior* at = walkB;
          walkB = at;
          if (current->rank <= at->rank) break;
          walkB = at->next;
          tail = at;
        } while (walkB != nullptr);
      }
      if (tail == nullptr) {
        if (previous == nullptr)
          a->head = a->head->next;
        else
          previous->next = next;
        current->next = b->head;
        b->head = current;
      } else if (previous == nullptr) {
        LogWarrior* second = a->head->next;
        current->next = walkB;
        a->head = second;
        tail->next = current;
      } else {
        previous->next = next;
        current->next = walkB;
        tail->next = current;
      }
      --a->count;
      ++b->count;
    }
  }
  LogWarrior* walkA = a->head;      // iVar9
  LogWarrior* tailA = nullptr;      // iVar8
  LogWarrior* beforeB = nullptr;    // local_18
  LogWarrior* nextB = b->head;      // iVar7
  for (;;) {
    LogWarrior* prevB;              // iVar10
    LogWarrior* moving;             // local_18
    do {
      prevB = beforeB;
      beforeB = nextB;
      moving = beforeB;
      if (moving == nullptr) {
        int32_t index = 0;
        for (LogWarrior* w = a->head; w != nullptr; w = w->next) w->block->index = index++;
        index = 0;
        for (LogWarrior* w = b->head; w != nullptr; w = w->next) w->block->index = index++;
        return;
      }
      nextB = moving->next;
    } while (moving->assigned != 0);
    LogWarrior* beforeA = tailA;    // iVar5
    bool placed = false;
    if (walkA != nullptr) {
      do {
        tailA = walkA;
        if (moving->rank <= tailA->rank) {
          // 0x006fb2da
          tailA = beforeA;
          for (;;) {
            if (walkA == nullptr) break;
            const auto* x = walkA->callsign;
            const auto* y = moving->callsign;
            int32_t cmp = 0;
            for (;; ++x, ++y) {
              if (*x != *y) {
                cmp = *x < *y ? -1 : 1;
                break;
              }
              if (*x == 0) break;
            }
            if (-1 < cmp || walkA->rank != moving->rank) break;
            beforeA = walkA;
            walkA = walkA->next;
            tailA = beforeA;
          }
          placed = true;
          break;
        }
        walkA = tailA->next;
        beforeA = tailA;
      } while (walkA != nullptr);
    }
    (void)placed;
    if (tailA == nullptr) {
      if (prevB == nullptr)
        b->head = b->head->next;
      else
        prevB->next = nextB;
      LogWarrior* oldHead = a->head;
      a->head = moving;
      moving->next = oldHead;
    } else if (prevB == nullptr) {
      LogWarrior* second = b->head->next;
      moving->next = walkA;
      b->head = second;
      tailA->next = moving;
    } else {
      prevB->next = nextB;
      moving->next = walkA;
      tailA->next = moving;
    }
    ++a->count;
    --b->count;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006fb3e0 ?shiftPilots@Logistics@@QAEXJJ@Z
void Logistics::shiftPilots(int32_t from, int32_t by) {
  for (LogMech* m = logFields.mechsB->head; m != nullptr; m = m->next)
    if (from <= m->pilot) m->pilot += by;
}

// MCX.EXE 2.99.7.2601 @ 0x006fb420 ?requiredAssigned@Logistics@@QAEHXZ
int32_t Logistics::requiredAssigned() {
  if (logFields.requiredAssigned != 0) return 1;
  int32_t result = 1;
  for (LogMech* m = logFields.mechsA->head; m != nullptr; m = m->next) {
    if (m->required == 0) continue;
    bool found = false;
    for (LogMech* n = logFields.mechsB->head; n != nullptr; n = n->next)
      if (m->chassis == n->chassis && n->deployed != 0) {
        found = true;
        break;
      }
    if (!found) result = 0;
  }
  for (LogMech* n = logFields.mechsB->head; n != nullptr; n = n->next)
    if (n->required != 0 && n->deployed == 0) result = 0;
  if (result == 0) return 0;
  for (LogVehicle* v = logFields.vehiclesA->head; v != nullptr; v = v->next) {
    if (v->required == 0) continue;
    bool found = false;
    for (LogVehicle* w = logFields.vehiclesB->head; w != nullptr; w = w->next)
      if (v->chassis == w->chassis) {
        found = true;
        break;
      }
    if (!found) result = 0;
  }
  for (LogVehicle* w = logFields.vehiclesB->head; w != nullptr; w = w->next)
    if (w->required != 0 && w->deployed == 0) result = 0;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006fd090 ?darken@Logistics@@QAEXJPADPAVlPort@@@Z
void Logistics::darken(int32_t row, const uint8_t* table, lPort* port) {
  int32_t width, height;
  if (port == nullptr) {
    static_cast<LogInvScreen*>(logFields.labScreen)->pane->getDisplayPort(port);  // 0x006fd090: labScreen +0x4c8
    width = 0x19d;
    height = 0x70;
  } else {
    height = port->height();
    width = port->width();
  }
  auto* shade = new lPort;
  shade->init(width, height, 1);
  const int32_t top = height * row;
  VFX_pane_copy(port->frame(), 0, top, shade->frame(), 0, 0, -1);
  SCRNVERTEX corners[4] = {};
  corners[1].vx = uint32_t(width - 1);
  corners[2].vx = uint32_t(width - 1);
  corners[2].vy = uint32_t(height - 1);
  corners[3].vy = uint32_t(height - 1);
  VFX_translate_polygon(shade->frame(), 4, corners, table);
  VFX_pane_copy(shade->frame(), 0, 0, port->frame(), 0, top, -1);
  shade->destroy();
  delete shade;
}

// MCX.EXE 2.99.7.2601 @ 0x006fd200 ?reIndexInventory@Logistics@@QAEJXZ
int32_t Logistics::reIndexInventory() {
  InventoryList* list = logFields.inventory;
  int32_t assigned = 0;
  const int32_t items = list->count;
  if (items < 1) return 0;
  LogInventoryItem* first = list->head;
  for (int32_t index = 0; index < items; ++index) {
    LogInventoryItem* item = first;
    // FIX (A): docs/fixes.md (InventoryList): an item with no inventory block is passed over, not read.
    while (item != nullptr && (item->inventory == nullptr || item->inventory->listIndex != index)) item = item->next;
    Assert(item != nullptr, 0, "Could not reindex player inventory. Probably an old savegame", nullptr);
    if (item->count == 0) {
      item->inventory->index = -1;
    } else {
      item->inventory->index = assigned++;
    }
  }
  return assigned;
}

// MCX.EXE 2.99.7.2601 @ 0x006fd8d0 ?addReorderPilotIndexes@Logistics@@QAEXPAVLogMech@@@Z
void Logistics::addReorderPilotIndexes(LogMech* first) {
  for (; first != nullptr; first = first->next)
    if (-1 < first->pilot) ++first->pilot;
}

// MCX.EXE 2.99.7.2601 @ 0x006fd900 ?removeReorderPilotIndexes@Logistics@@QAEXPAVLogMech@@J@Z
void Logistics::removeReorderPilotIndexes(LogMech* first, int32_t removed) {
  for (; first != nullptr; first = first->next)
    if (removed < first->pilot) --first->pilot;
}

// MCX.EXE 2.99.7.2601 @ 0x006fd930 ?addReorderPilotIndexes@Logistics@@QAEXPAVLogVehicle@@@Z (never called; preserved)
void Logistics::addReorderPilotIndexes(LogVehicle*) {}

// MCX.EXE 2.99.7.2601 @ 0x006fd940 ?removeReorderPilotIndexes@Logistics@@QAEXPAVLogVehicle@@0@Z (never called; preserved)
void Logistics::removeReorderPilotIndexes(LogVehicle*, LogVehicle*) {}

// MCX.EXE 2.99.7.2601 @ 0x0071b6d0 ?drawPilotSkillBar@Logistics@@QAEXPAVLogWarrior@@JJJJJJPAVlPort@@@Z
void Logistics::drawPilotSkillBar(LogWarrior* pilot, int32_t skill, int32_t x, int32_t y, int32_t row, int32_t length,
                                  int32_t rowHeight, lPort* port) {
  drawPilotSkillBar(int32_t(pilot->skills[skill]), x, y, row, length, rowHeight, port);
}

// MCX.EXE 2.99.7.2601 @ 0x0071b700 ?drawPilotSkillBar@Logistics@@QAEXJJJJJJPAVlPort@@@Z
void Logistics::drawPilotSkillBar(int32_t value, int32_t x, int32_t y, int32_t row, int32_t length, int32_t rowHeight,
                                  lPort* port) {
  const int32_t top = row * rowHeight + y;
  const int32_t right = x + length;
  const int32_t last = right - 1;
  PANE* pane = port->frame();
  VFX_line_draw(pane, x, top, last, top, 0, 0x32);
  const int32_t top2 = top + 2;
  const int32_t top1 = top + 1;
  VFX_line_draw(pane, x, top1, x, top2, 0, 0x32);
  const int32_t top3 = top + 3;
  const int32_t x1 = x + 1;
  VFX_line_draw(pane, x1, top3, last, top3, 0, 0x14);
  VFX_line_draw(pane, right, top1, right, top2, 0, 0x14);
  VFX_line_draw(pane, x1, top1, last, top1, 0, 0x33);
  VFX_line_draw(pane, x1, top2, last, top2, 0, 0x33);
  if (value != 0) {
    const int32_t fill =
        crt_ftol(double(length) / (double(MaxPilotSkill) - double(MinPilotSkill)) * (double(value) - double(MinPilotSkill))) + x;
    VFX_line_draw(pane, x1, top, fill - 1, top, 0, 0xe3);
    VFX_line_draw(pane, x, top1, x, top2, 0, 0xe3);
    VFX_line_draw(pane, x1, top3, fill - 1, top3, 0, 0xe5);
    VFX_line_draw(pane, fill, top1, fill, top2, 0, 0xe5);
    VFX_line_draw(pane, x1, top1, fill - 1, top1, 0, 0xe4);
    VFX_line_draw(pane, x1, top2, fill - 1, top2, 0, 0xe4);
    VFX_line_draw(pane, fill + 1, top1, fill + 1, top2, 0, 0x10);
    VFX_pixel_write(pane, fill, top, 0x10);
    VFX_pixel_write(pane, fill, top3, 0x10);
  }
}

namespace {
// 0x006d4ac0..0x006d4b8d and 0x006d8830..0x006d890c
void drawBodyLoc(lPort* picture, void* shapes, int32_t location, lPort* target, int32_t x, int32_t y, int32_t fade) {
  picture->init(0x19, 0x1e, 1);
  VFX_pane_wipe(picture->frame(), 0xff);
  AG_shape_draw(picture->frame(), shapes, location, 0, 0);
  if (-1 < fade) {
    uint8_t* pixel = picture->frame()->window->buffer;
    for (int32_t k = 0x2ee; k != 0; --k, ++pixel) {
      const uint8_t c = *pixel;
      if (c == 0xff) continue;
      if (c == 0xe7)
        *pixel = uint8_t(iconFade[fade][2]);
      else if (c == 0xe8)
        *pixel = uint8_t(iconFade[fade][1]);
      else if (c == 0xea)
        *pixel = uint8_t(iconFade[fade][0]);
    }
  }
  picture->copyTo(target->frame(), x, y, 1);
  picture->destroy();
  delete picture;
}

int32_t fadeOf(int32_t percent, bool whole) {
  if (percent == 0) return whole ? 3 : 2;
  if (percent < 0x1a) return 2;
  if (percent < 0x33) return 1;
  return (percent < 0x4c) - 1;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006d49e0 ?drawMechBodyLoc@Logistics@@QAEXPAVLogMech@@JPAVlPort@@JJ@Z
void Logistics::drawMechBodyLoc(LogMech* mech, int32_t location, lPort* port, int32_t x, int32_t y) {
  // FIX (A): docs/fixes.md (Logistics::drawMechBodyLoc): the original reads past the mech for a location past 11.
  if (location < 0 || location > 11) return;
  const uint8_t* part = mech->part - 0xc8;
  int32_t percent = crt_ftol(double(part[0xca + 2 * location]) / double(part[0xc9 + 2 * location]) * 100.0);
  if (0 < location && location < 4) {
    const int32_t other =
        crt_ftol(double(part[0xd8 + 2 * location]) / double(part[0xd7 + 2 * location]) * 100.0);
    if (other < percent) percent = other;
  }
  const int32_t fade = fadeOf(percent, percent == 0 && part[0x101 + 2 * location] == 0);
  drawBodyLoc(new lPort, logFields.mechShapes[mech->nameIndex], location, port, x, y, fade);
}

// MCX.EXE 2.99.7.2601 @ 0x006d8780 ?drawVehicleBodyLoc@Logistics@@QAEXPAVLogVehicle@@JPAVlPort@@JJ@Z
void Logistics::drawVehicleBodyLoc(LogVehicle* vehicle, int32_t location, lPort* port, int32_t x, int32_t y) {
  auto* picture = new lPort;  // 0x006d8789, left at 0x006d87c9
  // FIX (A): docs/fixes.md (Logistics::drawMechBodyLoc): the original reads past the vehicle for a location past 15.
  if (location < 0 || location > 15) return;
  const uint8_t* part = vehicle->part - 0x9c;
  if (part[location + 0xab] == 0) return;
  const int32_t percent = crt_ftol(double(part[location + 0xb0]) / double(part[location + 0xab]) * 100.0);
  const int32_t fade = fadeOf(percent, part[location + 0xa6] == 0);
  drawBodyLoc(picture, logFields.vehicleShapes[vehicle->nameIndex], location, port, x, y, fade);
}
