#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Object/cmponent.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "logistics/invblock.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/misslog.h"
#include "logistics/mrblock.h"
#include "main.h"
#include "mission/scenario.h"

LogMechHooks logMechHooks;

void logMechDestroyBlock(void* block) { delete static_cast<aObject*>(block); }
char objectPakName[0x20] = "object2.pak";  // 0x007a54fc

namespace {
// 0x007977a4
const int32_t mechSort[24] = {23, 19, 13, 10, 0, 3, 2, 6, 9, 8, 15, 14, 18, 20, 4, 16, 1, 12, 5, 11, 21, 7, 17, 22};

inline uint8_t& at(LogMech* m, int32_t offset) { return m->part[offset - 0xc8]; }

char* copyText(const char* text) {
  const size_t length = std::strlen(text) + 1;
  char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(length)));
  std::memcpy(copy, text, length);
  return copy;
}

void freeText(char*& text) {
  if (text != nullptr) {
    logisticsHeap->free(text);
    text = nullptr;
  }
}

const MasterComponent& master(uint8_t id) { return MasterComponentList[id]; }

// FIX (A): docs/fixes.md (LogMech)
struct Slot {
  size_t offset;
  size_t at;
  size_t size;
};
#define SLOT(field, original) {offsetof(LogMech, field), original, sizeof(LogMech::field)}
const Slot slots[] = {
    SLOT(one, 0x00),         SLOT(fileName, 0x04),    SLOT(nameIndex, 0x1c),   SLOT(size, 0x20),
    SLOT(curTonnage, 0x24),  SLOT(status, 0x2c),      SLOT(chassis, 0x30),     SLOT(cost, 0x34),
    SLOT(baseCost, 0x38),    SLOT(descIndex, 0x40),   SLOT(engineTonnage, 0x48), SLOT(engineRating, 0x4c),
    SLOT(armorType, 0x50),   SLOT(armorTonnage, 0x54), SLOT(numOther, 0x58),   SLOT(numWeapons, 0x59),
    SLOT(numAmmo, 0x5a),     SLOT(field68, 0x68),     SLOT(br, 0x6c),          SLOT(assigned, 0x74),
    SLOT(deployed, 0x78),    SLOT(required, 0x7c),    SLOT(notMineYet, 0x80),  SLOT(field84, 0x84),
    SLOT(weight, 0xa8),      SLOT(freeTonnage, 0xac), SLOT(weaponTonnage, 0xb0), SLOT(pilot, 0xb4),
    SLOT(fieldB8, 0xb8),     SLOT(nameVariant, 0xbc), SLOT(sellValue, 0xc0),   SLOT(sortKey, 0xc4),
    SLOT(part, 0xc8),        SLOT(chassisBR, 0x238),  SLOT(pilotModifier, 0x23c), SLOT(condition, 0x240),
};
#undef SLOT

void unpackMech(LogMech* mech, const uint8_t* raw) {
  for (const Slot& s : slots) std::memcpy(reinterpret_cast<uint8_t*>(mech) + s.offset, raw + s.at, s.size);
}

void packMech(const LogMech* mech, uint8_t* raw) {
  std::memset(raw, 0, 600);
  for (const Slot& s : slots) std::memcpy(raw + s.at, reinterpret_cast<const uint8_t*>(mech) + s.offset, s.size);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006eae40 ??2LogMechList@@SAPAXI@Z (LogMechList::operator new)
void* LogMechList::operator new(size_t size) noexcept { return heapObjectNew(logisticsHeap, size, 0xc); }
// MCX.EXE 2.99.7.2601 @ 0x006eae60 ??3LogMechList@@SAXPAX@Z (LogMechList::operator delete)
void LogMechList::operator delete(void* p) { heapObjectDelete(logisticsHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x006eae80 ?destroy@LogMechList@@QAEXXZ
void LogMechList::destroy() {
  while (count != 0) removeMech(uint8_t(0));
  head = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006eaeb0 ?getMechIndex@LogMechList@@QAEJPAVLogMech@@@Z
int32_t LogMechList::getMechIndex(LogMech* mech) {
  LogMech* node = head;
  for (int32_t i = 0; i < count; ++i) {
    if (mech == node) return i;
    node = node->next;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006eaee0 ?calcPilotModifier@LogMech@@QAEJXZ
int32_t LogMech::calcPilotModifier() {
  if (-1 < pilot && pilot < logFields.warriorsB->count) {
    LogWarrior* warrior = nullptr;
    logFields.warriorsB->getWarriorInfo(pilot, warrior);
    int32_t tier;
    if (40.0 <= double(curTonnage)) {
      if (60.0 <= double(curTonnage)) {
        tier = 2;
        if (80.0 <= double(curTonnage)) tier = 3;
      } else {
        tier = 1;
      }
    } else {
      tier = 0;
    }
    pilotModifier = (warrior->rank - tier) * 0x400;
    if (0 < pilotModifier) pilotModifier = 0;
    return pilotModifier;
  }
  pilotModifier = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006eafe0 ?calcMechCost@LogMech@@QAEXH@Z
void LogMech::calcMechCost(int32_t all) {
  cost = baseCost;
  for (LogInventoryItem* item = inventory->head; item != nullptr; item = item->next) {
    const int32_t form = master(item->masterId).form;
    if (all != 0 || (form != 7 && form != 8 && form != 9 && form != 10 && form != 2 && form != 0x10 && form != 0x11 &&
                     form != 0x12)) {
      for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next)
        if (stat->hit == 0) cost += master(item->masterId).resourcePoints;
    }
  }
  cost += (at(this, 0x10f) + at(this, 0x10d) + at(this, 0x10b) + at(this, 0x109) + at(this, 0x107) + at(this, 0x105) +
           at(this, 0x103) + at(this, 0x101)) * 0x32 +
          (at(this, 0xde) + at(this, 0xdc) + at(this, 0xda) + at(this, 0xd8) + at(this, 0xd6) + at(this, 0xd4) +
           at(this, 0xd2) + at(this, 0xd0) + at(this, 0xce) + at(this, 0xcc) + at(this, 0xca)) * 0x28;
}

// MCX.EXE 2.99.7.2601 @ 0x006eb140 ?calcBR@LogMech@@QAEJXZ
int32_t LogMech::calcBR() {
  double sum = 0.0;
  for (LogInventoryItem* item = inventory->head; item != nullptr; item = item->next)
    for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next)
      if (stat->hit == 0) sum += double(master(item->masterId).CV);
  br = crt_ftol(double(chassisBR) + sum);
  return br;
}

// MCX.EXE 2.99.7.2601 @ 0x006eb5b0 ?getWeaponLarge@LogMech@@QAEJE@Z
int32_t LogMech::getWeaponLarge(uint8_t item) {
  if ((item < 100 || 0x68 < item) && (item < 0x6e || 0x71 < item) && item != 0x79 && item != 0x7a && item != 0x83 &&
      item != 0x84 && item != 0x8d && item != 0x8e && item != 0x91 && item != 0x92 && item != 0x96 && item != 0x97 &&
      item != 0x9a)
    return 0;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006eb610 ?getLargeWeaponCount@LogMech@@QAEJJ@Z
int32_t LogMech::getLargeWeaponCount(int32_t location) {
  int32_t total = 0;
  for (int32_t slot = 0; slot < 12; ++slot) total += getWeaponLarge(at(this, 0x112 + location * 0x24 + slot * 3));
  return total;
}

// MCX.EXE 2.99.7.2601 @ 0x006eb650 ?getSmallWeaponCount@LogMech@@QAEJJ@Z
int32_t LogMech::getSmallWeaponCount(int32_t location) {
  int32_t total = 0;
  for (int32_t slot = 0; slot < 12; ++slot) {
    const uint8_t id = at(this, 0x112 + location * 0x24 + slot * 3);
    // FIX (A): docs/fixes.md (LogMech)
    if (id >= NumMasterComponents) continue;
    const int32_t form = master(id).form;
    if (form == 7 || form == 8 || form == 9 || form == 10)
      if (getWeaponLarge(id) == 0) ++total;
  }
  return total;
}

// MCX.EXE 2.99.7.2601 @ 0x006eb1a0 ?placeItem@LogMech@@QAEXEJJ@Z
void LogMech::placeItem(uint8_t item, int32_t a, int32_t b) {
  if (item < 100) {
    switch (master(item).form) {
      case 1:
      case 2:
      case 0xd:
      case 0x10:
      case 0x11:
        for (int32_t i = 0; i < 6; ++i) {
          if (at(this, 0x110 + i * 3) == 0xff) {
            at(this, 0x110 + i * 3) = uint8_t(a);
            at(this, 0x111 + i * 3) = uint8_t(b);
            return;
          }
        }
        return;
      case 3:
        if (item != 4 && item != 0x21) {
          for (int32_t i = 0; i < 6; ++i) {
            if (at(this, 0x1ea + i * 3) == item) {
              for (int32_t j = 0; j < 6; ++j) {
                if (at(this, 0x20c + j * 3) == 0xff) {
                  at(this, 0x20c + j * 3) = uint8_t(a);
                  at(this, 0x20d + j * 3) = uint8_t(b);
                  at(this, 0x20e + j * 3) = item;
                  return;
                }
              }
              return;
            }
          }
          for (int32_t i = 0; i < 6; ++i) {
            if (at(this, 0x1e8 + i * 3) == 0xff) {
              at(this, 0x1e8 + i * 3) = uint8_t(a);
              at(this, 0x1e9 + i * 3) = uint8_t(b);
              at(this, 0x1ea + i * 3) = item;
              return;
            }
          }
          return;
        }
        for (int32_t i = 0; i < 12; ++i) {
          if (at(this, 0x1a2 + i * 3) == item) {
            for (int32_t j = 0; j < 12; ++j) {
              if (at(this, 0x1c4 + j * 3) == 0xff) {
                at(this, 0x1c4 + j * 3) = uint8_t(a);
                at(this, 0x1c5 + j * 3) = uint8_t(b);
                at(this, 0x1c6 + j * 3) = item;
                return;
              }
            }
            return;
          }
        }
        for (int32_t i = 0; i < 12; ++i) {
          if (at(this, 0x1a0 + i * 3) == 0xff) {
            at(this, 0x1a0 + i * 3) = uint8_t(a);
            at(this, 0x1a1 + i * 3) = uint8_t(b);
            at(this, 0x1a2 + i * 3) = item;
            return;
          }
        }
        return;
      case 4:
      case 0xe:
        for (int32_t i = 0; i < 12; ++i) {
          if (at(this, 0x134 + i * 3) == 0xff) {
            at(this, 0x134 + i * 3) = uint8_t(a);
            at(this, 0x135 + i * 3) = uint8_t(b);
            return;
          }
        }
        return;
      case 0xb: {
        int32_t second = 0;
        int32_t first = 0;
        int32_t where = 0x20e;
        for (int32_t k = 0; k < 6; ++k) {
          const uint8_t value = at(this, where - 0x24);
          if (9 < value && value < 0xe) {
            ++first;
            where += 3;
          }
          const uint8_t other = at(this, where);
          if (9 < other && other < 0xe) ++second;
        }
        const int32_t location = (second < first) + 6;
        for (int32_t i = 0; i < 6; ++i) {
          const int32_t base = 0x110 + location * 0x24 + i * 3;
          if (at(this, base) == 0xff) {
            at(this, base) = uint8_t(a);
            at(this, base + 1) = uint8_t(b);
            at(this, base + 2) = item;
          }
        }
        return;
      }
    }
    return;
  }
  const int32_t order[4] = {4, 5, 2, 3};
  int32_t location;
  int32_t slot = 0;
  if (getWeaponLarge(item) == 0) {
    const int32_t first = getSmallWeaponCount(4);
    const int32_t second = getSmallWeaponCount(5);
    int32_t least = first;
    if (second < first) least = second;
    uint32_t pick = uint32_t(second < first);
    int32_t count = getSmallWeaponCount(2);
    if (count < least) {
      pick = 2;
      least = count;
    }
    count = getSmallWeaponCount(3);
    if (count < least) pick = 3;
    location = order[pick];
    for (slot = 0; slot < 12; ++slot)
      if (at(this, 0x110 + location * 0x24 + slot * 3) == 0xff) break;
  } else {
    int32_t pick = 0;
    int32_t least = getLargeWeaponCount(2);
    int32_t count = getLargeWeaponCount(3);
    if (count < least) {
      pick = 3;
      least = count;
    }
    count = getLargeWeaponCount(4);
    if (count < least) {
      pick = 0;
      least = count;
    }
    count = getLargeWeaponCount(5);
    if (count < least) pick = 1;
    location = order[pick];
    for (slot = 0; slot < 12; ++slot)
      if (at(this, 0x110 + location * 0x24 + slot * 3) == 0xff) break;
  }
  const int32_t entry = slot + location * 0xc;
  at(this, 0x110 + entry * 3) = uint8_t(a);
  at(this, 0x111 + entry * 3) = uint8_t(b);
  at(this, 0x112 + entry * 3) = item;
}

// MCX.EXE 2.99.7.2601 @ 0x006ed790 ?loadDescription@LogMech@@QAEXJ@Z
void LogMech::loadDescription(int32_t index) {
  if (-1 < index && description == nullptr) {
    auto* file = new FitIniFile;
    char buffer[1024];
    std::snprintf(buffer, sizeof buffer, "%s%s", objectPath, objectDesc);
    uint32_t result = uint32_t(file->open(buffer, READ, 0x32));
    Assert(result == 0, result, "Could not open description file", nullptr);
    std::snprintf(buffer, sizeof buffer, "Desc%d", descIndex);
    if (file->seekBlock(buffer) == 0) {
      result = uint32_t(file->readIdString("DescString", buffer, 0x3ff));
      Assert(result == 0 || result == 0xfada0003, result, "Could not read description string", nullptr);
      const size_t length = std::strlen(buffer);
      char* text = static_cast<char*>(logisticsHeap->malloc(uint32_t(length + 5)));
      description = text;
      std::snprintf(text, length + 5, "%%fc4%s", buffer);
      text[length + 4] = 0;
    }
    delete file;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0071aa20 ?calcStatus@LogMech@@QAEMXZ
float LogMech::calcStatus() {
  condition = 0;
  if (pilot < 0 && warrior == nullptr) return 0.0f;
  LogInventoryItem* item = inventory->head;
  float skill = 0.0f;
  double sumUnhit = 0.0;
  double sumAll = 0.0;
  LogWarrior* pilotWarrior;
  if (field84 == 0) {
    pilotWarrior = warrior;
  } else {
    pilotWarrior = nullptr;
    logFields.warriorsB->getWarriorInfo(pilot, pilotWarrior);
  }
  if (pilotWarrior != nullptr) skill = float(double(int32_t(pilotWarrior->skills[3])) * 0.02);
  for (; item != nullptr; item = item->next) {
    const MasterComponent& component = master(item->masterId);
    if ((component.form == 7 || component.form == 8 || component.form == 9) && item->stats != nullptr) {
      const int16_t damage = int16_t(crt_ftol(double(component.weapon.damage) * 10.0 / double(component.weapon.recycleTime)));
      const int16_t shots = int16_t(crt_ftol(double(damage) * double(component.weapon.range[3]) * double(0.041666668f)));
      for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
        if (stat->hit == 0) sumUnhit += double(shots) * double(skill);
        sumAll += double(shots) * double(skill);
      }
    }
  }
  const float ratio = float(sumUnhit / sumAll);
  if (ratio == 0.0f || std::isnan(ratio)) return condition;
  const float headFactor = float(double(at(this, 0xca)) / double(at(this, 0xc9)) * 0.6 + 0.4);
  double cur = double(at(this, 0xcc));
  double max = double(at(this, 0xcb));
  const float rear = float(double(at(this, 0xda)));
  if (!(double(float(cur)) <= double(rear))) {
    max = double(at(this, 0xd9));
    cur = double(rear);
  }
  const float armFactor =
      float(double(at(this, 0xd4) + at(this, 0xd2)) / double(at(this, 0xd3) + at(this, 0xd1)) * 0.25 + 0.75);
  const double torsoSides =
      double(at(this, 0xde) + at(this, 0xdc) + at(this, 0xd0) + at(this, 0xce)) /
          double(at(this, 0xdd) + at(this, 0xdb) + at(this, 0xcf) + at(this, 0xcd)) * 0.25 + 0.75;
  double value = torsoSides * ((cur / max + 1.0) * 0.5);
  value = value * double(armFactor) * double(armFactor) * double(headFactor);
  if (value == 0.0 || std::isnan(value)) return condition;
  const float table[8] = {1.0f, 0.95f, 0.85f, 0.75f, 0.5f, 0.3f, 0.0f, headFactor};
  float multiplier;
  if (pilotWarrior != nullptr) {
    // FIX (A): docs/fixes.md (LogMech)
    const int32_t index = crt_ftol(double(pilotWarrior->wounds));
    multiplier = (0 <= index && index < 8) ? table[index] : 0.0f;
  } else {
    multiplier = headFactor;
  }
  condition = float(double(multiplier) * value * double(ratio));
  return condition;
}

// MCX.EXE 2.99.7.2601 @ 0x006eb6c0 ?addMech@LogMechList@@QAEPAVLogMech@@PADHHH@Z
LogMech* LogMechList::addMech(const char* name, int32_t required, int32_t sorted, int32_t blocks) {
  FitIniFile file;
  FullPathFileName path;
  path.init(profilePath, name, ".fit");
  const uint32_t result = uint32_t(file.open(path.fullName, READ, 0x32));
  Assert(result == 0, 0, "(addMech) Could not open file", nullptr);
  LogMech* mech = addMech(&file, required, sorted, blocks);
  std::strncpy(mech->fileName, name, 9);
  file.close();
  return mech;
}

// MCX.EXE 2.99.7.2601 @ 0x006eb760 ?replaceMech@LogMechList@@QAEJPAVPacketFile@@J@Z
int32_t LogMechList::replaceMech(PacketFile* packets, int32_t packet) {
  FitIniFile file;
  uint32_t result = uint32_t(packets->seekPacket(packet));
  Assert(result == 0, 0, " Unable to find Mech file ", nullptr);
  const uint32_t size = uint32_t(packets->getPacketSize());
  result = uint32_t(file.open(packets, size, 0x32));
  Assert(result == 0, 0, " Unable to open mech file ", nullptr);
  result = uint32_t(file.seekBlock("General"));
  Assert(result == 0, result, " Bad Saved Mech file ", nullptr);
  int32_t pilotIndex;
  result = uint32_t(file.readIdLong("Pilot", pilotIndex));
  Assert(result == 0, result, " No Pilot in Saved Mech file ", nullptr);
  file.close();
  LogMech* previous = nullptr;
  for (LogMech* node = head; node != nullptr; previous = node, node = node->next) {
    if (node->pilot != pilotIndex) continue;
    freeText(node->name);
    freeText(node->icon);
    if (node->inventory != nullptr) {
      node->inventory->destroy();
      delete node->inventory;
      node->inventory = nullptr;
    }
    if (previous == nullptr)
      head = node->next;
    else
      previous->next = node->next;
    heapObjectDelete(logisticsHeap, node);
    --count;
    addMech(packets, packet);
    return 0;
  }
  return 5;
}

// MCX.EXE 2.99.7.2601 @ 0x006eb920 ?addMech@LogMechList@@QAEPAVLogMech@@PAVPacketFile@@J@Z
LogMech* LogMechList::addMech(PacketFile* packets, int32_t packet) {
  FitIniFile file;
  uint32_t result = uint32_t(packets->seekPacket(packet));
  Assert(result == 0, result, "Campaign file cannot find packet for mech. #1", nullptr);
  const uint32_t size = uint32_t(packets->getPacketSize());
  result = uint32_t(file.open(packets, size, 0x32));
  Assert(result == 0, result, "Campaign file cannot find packet for mech. #2", nullptr);
  LogMech* mech = addMech(&file, 0, 1, 1);
  file.close();
  return mech;
}

// MCX.EXE 2.99.7.2601 @ 0x006eb9b0 ?addMech@LogMechList@@QAEPAVLogMech@@PAVFitIniFile@@HHH@Z
LogMech* LogMechList::addMech(FitIniFile* file, int32_t required, int32_t sorted, int32_t blocks) {
  auto* mech = static_cast<LogMech*>(heapObjectNew(logisticsHeap, sizeof(LogMech), 600));
  Assert(mech != nullptr, 0, "Not enough memory for LogMech", nullptr);
  // FIX (A): docs/fixes.md (LogMech)
  std::memset(static_cast<void*>(mech), 0, sizeof(LogMech));
  std::memset(&at(mech, 0x110), 0xff, 0x120);
  mech->field24c = nullptr;
  mech->warrior = nullptr;
  mech->field84 = 1;
  mech->one = 1;
  if (file->seekBlock("General") != 0) {
    // 0x006eb9f8 (saved mechs; never called; preserved)
    file->seek(0, 0);
    int32_t left = file->readLong();
    if (left < 1) return mech;
    for (;;) {
      uint8_t raw[600];
      file->read(raw, 600);
      unpackMech(mech, raw);
      char text[256];
      uint32_t length = 0;
      do {
        text[length] = char(file->readByte());
        if (text[length] == 0) break;
        ++length;
      } while (int32_t(length) < 0x100);
      // FIX (A): docs/fixes.md (LogMech)
      mech->name = static_cast<char*>(logisticsHeap->malloc(length + 1));
      Assert(mech->name != nullptr, 0, "Not enough memory for LogMech name", nullptr);
      std::memcpy(mech->name, text, length + 1);
      length = 0;
      do {
        text[length] = char(file->readByte());
        if (text[length] == 0) break;
        ++length;
      } while (int32_t(length) < 0x100);
      mech->icon = static_cast<char*>(logisticsHeap->malloc(length + 1));
      Assert(mech->icon != nullptr, 0, "Not enough memory for LogMech icon", nullptr);
      std::memcpy(mech->icon, text, length + 1);
      --left;
      if (left == 0) return mech;
    }
  }
  mech->inventory = new InventoryList;
  Assert(mech != nullptr, 0, "Not enough memory for InventoryList", nullptr);
  static const char* const locations[8] = {"Head", "CenterTorso", "LeftTorso", "RightTorso",
                                           "LeftArm", "RightArm", "LeftLeg", "RightLeg"};
  mech->pilot = -1;
  mech->fieldB8 = 0;
  int32_t found = file->seekBlock("Header");
  Assert(found == 0, 0, "(AddMech) could not find Header in profile. 0", nullptr);
  char fileType[0x14];
  found = file->readIdString("FileType", fileType, 0x14);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 1", nullptr);
  if (std::strcmp(fileType, "MechProfile") != 0) Assert(found == 0, 0, "(AddMech) could not find key in profile 2", nullptr);
  found = file->seekBlock("General");
  Assert(found == 0, 0, "(AddMech) could not find key in profile 3", nullptr);
  char text[256];
  char name[128];
  file->readIdString("Name", name, 0x7f);
  mech->nameCopy = copyText(name);
  found = file->readIdFloat("CurTonnage", mech->curTonnage);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 4", nullptr);
  found = file->readIdChar("Status", mech->status);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 5", nullptr);
  if (mech->status == 1 || mech->status == 2) mech->status = 0;
  if (file->readIdLong("ResourcePoints", mech->cost) != 0) mech->cost = 100;
  uint32_t result = uint32_t(file->readIdLong("NameIndex", mech->nameIndex));
  Assert(result == 0, result, "(AddMech) could not find NameIndex", nullptr);
  result = uint32_t(file->readIdLong("NameVariant", mech->nameVariant));
  Assert(result == 0, result, "(AddMech) could not fine NameVariant", nullptr);
  mech->baseCost = mech->cost;
  mech->description = nullptr;
  mech->descIndex = -1;
  file->readIdLong("DescIndex", mech->descIndex);
  mech->loadDescription(mech->descIndex);
  cLoadString(thisInstance, uint32_t(mech->descIndex + 300), text, 0xfe);
  mech->name = copyText(text);
  found = file->readIdString("icon", name, 0x7f);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 6", nullptr);
  mech->icon = copyText(name);
  found = file->readIdULong("Chassis", mech->chassis);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 7", nullptr);
  if (file->readIdLong("ChassisBR", mech->chassisBR) != 0) mech->chassisBR = 100;
  auto* pak = new PacketFile;
  std::snprintf(text, sizeof text, "%s%s", objectPath, objectPakName);
  found = pak->open(text, READ, 0x32);
  Assert(found == 0, 0, "(AddMech) could not open file 8", nullptr);
  if (pak->seekPacket(int32_t(mech->chassis)) == 0) {
    FitIniFile structure;
    if (structure.open(pak, uint32_t(pak->getPacketSize()), 0x32) != 0) Fatal(0xbeef0006, nullptr, nullptr);
    if (structure.seekBlock("InternalStructure") != 0) Fatal(0xbeef0006, nullptr, nullptr);
    for (int32_t i = 0; i < 8; ++i)
      if (structure.readIdUChar(locations[i], at(mech, 0x100 + 2 * i)) != 0) Fatal(0xbeef0006, nullptr, nullptr);
  }
  delete pak;
  if (file->readIdBoolean("Assigned", mech->assigned) != 0) mech->assigned = 0;
  if (file->readIdBoolean("Deployed", mech->deployed) != 0) mech->deployed = 0;
  if (file->readIdBoolean("Required", mech->required) != 0) mech->required = 0;
  if (file->readIdBoolean("NotMineYet", mech->notMineYet) != 0) mech->notMineYet = 0;
  if (file->readIdLong("Pilot", mech->pilot) != 0) mech->pilot = -1;
  found = file->readIdString("MechType", text, 0x28);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 9", nullptr);
  // FIX (A): docs/fixes.md (LogMech)
  const int32_t sortBase = (0 <= mech->nameIndex && mech->nameIndex < 24) ? mechSort[mech->nameIndex] : 0;
  mech->sortKey = sortBase * 3;
  if (mech->nameVariant == 1) {
    mech->sortKey = sortBase * 3 + 1;
    mech->sortKey += 1;
  } else if (mech->nameVariant == 2) {
    mech->sortKey += 1;
  }
  mech->size = int32_t(std::strlen(mech->icon)) + 1 + int32_t(std::strlen(mech->name)) + 1 + 600;
  found = file->seekBlock("Engine");
  Assert(found == 0, 0, "(AddMech) could not find key in profile 14", nullptr);
  found = file->readIdFloat("Tonnage", mech->engineTonnage);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 15", nullptr);
  found = file->readIdULong("Rating", mech->engineRating);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 16", nullptr);
  found = file->readIdUChar("MaxRunSpeed", at(mech, 0xc8));
  Assert(found == 0, 0, "(AddMech) could not find key in profile 17", nullptr);
  found = file->seekBlock("Armor");
  Assert(found == 0, 0, "(AddMech) could not find key in profile 18", nullptr);
  found = file->readIdUChar("Type", mech->armorType);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 19", nullptr);
  found = file->readIdFloat("Tonnage", mech->armorTonnage);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 20", nullptr);
  found = file->seekBlock("MaxArmorPoints");
  Assert(found == 0, 0, "(AddMech) could not find key in profile 21", nullptr);
  if (file->readIdLong("SellValue", mech->sellValue) != 0) mech->sellValue = 0x32;
  static const char* const armorNames[11] = {"Head", "CenterTorso", "LeftTorso", "RightTorso", "LeftArm", "RightArm",
                                              "LeftLeg", "RightLeg", "RearCenterTorso", "RearLeftTorso", "RearRightTorso"};
  for (int32_t i = 0; i < 11; ++i) {
    found = file->readIdUChar(armorNames[i], at(mech, 0xc9 + 2 * i));
    const char* const profile[11] = {"22", "23", "24", "25", "26", "27", "28", "29", "30", "31", "32"};
    char message[64];
    std::snprintf(message, sizeof message, "(AddMech) could not find key in profile %s", profile[i]);
    Assert(found == 0, 0, message, nullptr);
  }
  found = file->seekBlock("CurArmorPoints");
  Assert(found == 0, 0, "(AddMech) could not find key in profile 33", nullptr);
  for (int32_t i = 0; i < 11; ++i) {
    uint8_t value = 0;
    found = file->readIdUChar(armorNames[i], value);
    char message[64];
    std::snprintf(message, sizeof message, "(AddMech) could not find key in profile %d", 34 + i);
    Assert(found == 0, 0, message, nullptr);
    at(mech, 0xca + 2 * i) = value;
  }
  found = file->seekBlock("InventoryInfo");
  Assert(found == 0, 0, "(AddMech) could not find key in profile 45", nullptr);
  found = file->readIdUChar("NumOther", mech->numOther);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 46", nullptr);
  found = file->readIdUChar("NumWeapons", mech->numWeapons);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 47", nullptr);
  found = file->readIdUChar("NumAmmo", mech->numAmmo);
  Assert(found == 0, 0, "(AddMech) could not find key in profile 48", nullptr);
  std::memset(&at(mech, 0x110), 0xff, 0xc0);
  mech->freeTonnage = 0;
  mech->weaponTonnage = 0;
  const int32_t others = mech->numOther;
  mech->weight = float(double(mech->curTonnage) * 0.1 + double(mech->armorTonnage) + double(mech->engineTonnage));
  int32_t item = 0;
  InventoryList* list = mech->inventory;
  uint32_t masterId = 0;
  for (; item < others; ++item) {
    std::snprintf(text, sizeof text, "Item:%d", item);
    found = file->seekBlock(text);
    Assert(found == 0, 0, "(AddMech) could not find key in profile 49", nullptr);
    uint8_t id = 0;
    found = file->readIdUChar("MasterID", id);
    masterId = id;
    Assert(found == 0, 0, "(AddMech) could not find key in profile 50", nullptr);
    LogInventoryStat* stat = list->createStat(uint8_t(item), 0, 0, 0, 0, 1, 0xff);
    list->addItem(uint8_t(masterId), stat, -1);
    const float tonnage = master(uint8_t(masterId)).tonnage;
    mech->weight = float(double(tonnage) + double(mech->weight));
    const int32_t form = master(uint8_t(masterId)).form;
    if (form == 2 || form == 0x10 || form == 0x11 || form == 0x12)
      mech->weaponTonnage = float(double(tonnage) + double(mech->weaponTonnage));
    mech->cost += master(uint8_t(masterId)).resourcePoints;
  }
  const int32_t weaponsEnd = others + mech->numWeapons;
  for (; item < weaponsEnd; ++item) {
    std::snprintf(text, sizeof text, "Item:%d", item);
    found = file->seekBlock(text);
    Assert(found == 0, 0, "(AddMech) could not find key in profile 51", nullptr);
    uint8_t id = 0;
    found = file->readIdUChar("MasterID", id);
    masterId = id;
    Assert(found == 0, 0, "(AddMech) could not find key in profile 52", nullptr);
    uint8_t faces = 0;
    found = file->readIdUChar("FacesForward", faces);
    Assert(found == 0, 0, "(AddMech) could not find key in profile 53", nullptr);
    LogInventoryStat* stat = mech->inventory->createStat(uint8_t(item), 0, 0, faces, 0, 1, 0xff);
    mech->inventory->addItem(uint8_t(masterId), stat, -1);
    const float tonnage = master(uint8_t(masterId)).tonnage;
    mech->weight = float(double(tonnage) + double(mech->weight));
    mech->weaponTonnage = float(double(tonnage) + double(mech->weaponTonnage));
    mech->cost += master(uint8_t(masterId)).resourcePoints;
  }
  const int32_t ammoEnd = others + mech->numAmmo + mech->numWeapons;
  for (; item < ammoEnd; ++item) {
    std::snprintf(text, sizeof text, "Item:%d", item);
    found = file->seekBlock(text);
    Assert(found == 0, 0, "(AddMech) could not find key in profile 54", nullptr);
    uint8_t id = 0;
    found = file->readIdUChar("MasterID", id);
    masterId = id;
    Assert(found == 0, 0, "(AddMech) could not find key in profile 55", nullptr);
    int32_t amount;
    if (file->readIdLong("Amount", amount) != 0) {
      uint8_t byteAmount;
      found = file->readIdUChar("Amount", byteAmount);
      Assert(found == 0, 0, "(AddMech) could not find key in profile 56", nullptr);
    }
    LogInventoryStat* stat = mech->inventory->createStat(uint8_t(item), 0, 0, 0, 0, -1, 0xff);
    mech->inventory->addItem(uint8_t(masterId), stat, -1);
    const float tonnage = master(uint8_t(masterId)).tonnage;
    mech->weight = float(double(tonnage) + double(mech->weight));
    mech->weaponTonnage = float(double(tonnage) + double(mech->weaponTonnage));
    mech->cost += master(uint8_t(masterId)).resourcePoints;
  }
  mech->freeTonnage = float((double(mech->curTonnage) - double(mech->weight)) + double(mech->weaponTonnage));
  for (int32_t loc = 0; loc < 8; ++loc) {
    found = file->seekBlock(locations[loc]);
    Assert(found == 0, 0, "(AddMech) could not find key in profile 57", nullptr);
    uint8_t flag = 0;
    found = file->readIdUChar("CASE", flag);
    Assert(found == 0, 0, "(AddMech) could not find key in profile 58", nullptr);
    const int32_t caseFlag = flag != 0;
    std::memcpy(&at(mech, 0xe0 + 4 * loc), &caseFlag, 4);
    found = file->readIdUChar("CurInternalStructure", at(mech, 0x101 + 2 * loc));
    Assert(found == 0, 0, "(AddMech) could not find key in profile 59", nullptr);
    found = file->readIdUChar("HotSpotNumber", at(mech, 0x230 + loc));
    Assert(found == 0, 0, "(AddMech) could not find key in profile 60", nullptr);
    for (int32_t component = 0; component < NumLocationCriticalSpaces[loc]; ++component) {
      std::snprintf(text, sizeof text, "Component:%d", component);
      uint8_t pair[2];
      found = file->readIdUCharArray(text, pair, 2);
      Assert(found == 0, 0, "(AddMech) could not find key in profile 61", nullptr);
      if (pair[0] < mech->inventory->statCounter && pair[1] != 0) {
        LogInventoryItem* owner = mech->inventory->getItemStatIndex(pair[0]);
        // FIX (A): docs/fixes.md (LogMech)
        if (owner == nullptr) continue;
        const int32_t form = master(owner->masterId).form;
        if (form == 6 || form == 7 || form == 9 || form == 8 || form == 2 || form == 4 || form == 0x10 || form == 0x11)
          mech->inventory->hitItem(pair[0], pair[1]);
      }
    }
  }
  mech->field68 = 0;
  mech->deployed = 0;
  if (mech->required == 0) mech->required = required;
  LogMech* walk = head;
  LogMech* previous = nullptr;
  if (sorted != 0 && walk != nullptr) {
    do {
      if (mech->sortKey <= walk->sortKey) break;
      previous = walk;
      walk = walk->next;
    } while (walk != nullptr);
  }
  if (previous == nullptr)
    head = mech;
  else
    previous->next = mech;
  mech->next = walk;
  ++count;
  if (blocks == 0) {
    mech->repairBlock = nullptr;
    mech->block = nullptr;
    mech->briefingBox = nullptr;
  } else {
    // FIX (A): docs/fixes.md (LogMechHooks)
    if (logMechHooks.newRepairBlock != nullptr) {
      mech->repairBlock = logMechHooks.newRepairBlock(mech);
    } else {
      auto* repair = new MechRepairBlock;
      mech->repairBlock = repair;
      repair->init(mech);
    }
    mech->block = logMechHooks.newInventoryBlock != nullptr ? logMechHooks.newInventoryBlock(mech) : newMechInventoryBlock(mech);
    auto* box = new BriefingBox;
    mech->briefingBox = box;
    Assert(box != nullptr, 0, " Not enough memory for briefing block ", nullptr);
    box->init(mech, nullptr);
  }
  mech->calcBR();
  mech->calcPilotModifier();
  uint32_t textId;
  if (40.0 <= double(mech->curTonnage)) {
    if (60.0 <= double(mech->curTonnage))
      textId = 80.0 <= double(mech->curTonnage) ? 0x52 : 0x51;
    else
      textId = 0x50;
  } else {
    textId = 0x4f;
  }
  cLoadString(thisInstance, textId, text, 0xfe);
  mech->weightClass = copyText(text);
  if (2.0 < double(mech->armorTonnage)) {
    if (7.0 < double(mech->armorTonnage)) {
      if (12.0 < double(mech->armorTonnage))
        textId = 17.0 < double(mech->armorTonnage) ? 0x66 : 0x51;
      else
        textId = 0x65;
    } else {
      textId = 0x4f;
    }
  } else {
    textId = 100;
  }
  cLoadString(thisInstance, textId, text, 0xfe);
  mech->armorClass = copyText(text);
  int32_t structure = 0;
  for (int32_t i = 0; i < 8; ++i) structure += at(mech, 0x100 + 2 * i);
  if (structure < 0x24)
    textId = 100;
  else if (structure < 0x38)
    textId = 0x4f;
  else if (structure < 0x51)
    textId = 0x65;
  else if (structure < 0x79)
    textId = 0x51;
  else
    textId = 0x66;
  cLoadString(thisInstance, textId, text, 0xfe);
  mech->armorText = copyText(text);
  int32_t jumpJets = 0;
  textId = 0x6c;
  for (LogInventoryItem* owned = mech->inventory->head; owned != nullptr; owned = owned->next)
    if (master(owned->masterId).form == 0xb) jumpJets = owned->count;
  if (mech->inventory->head != nullptr && jumpJets != 0) {
    jumpJets = (jumpJets * 2) / 3;
    if (jumpJets < 2)
      textId = 0x56;
    else if (jumpJets < 4)
      textId = 0x55;
    else
      textId = 0x50;
  }
  cLoadString(thisInstance, textId, text, 0xfe);
  mech->ammoText = copyText(text);
  return mech;
}

// MCX.EXE 2.99.7.2601 @ 0x006ed460 ?addMech@LogMechList@@QAEJPAVLogMech@@H@Z
int32_t LogMechList::addMech(LogMech* mech, int32_t sorted) {
  LogMech* walk = head;
  LogMech* previous = nullptr;
  if (sorted != 0 && walk != nullptr) {
    do {
      if (double(mech->curTonnage) <= double(walk->curTonnage)) break;
      previous = walk;
      walk = walk->next;
    } while (walk != nullptr);
  }
  if (previous == nullptr)
    head = mech;
  else
    previous->next = mech;
  mech->next = walk;
  ++count;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ed4c0 ?extractMech@LogMechList@@QAEJJPAPAVLogMech@@@Z
int32_t LogMechList::extractMech(int32_t index, LogMech** out) {
  if (count <= index) return -1;
  LogMech* node = head;
  if (0 < index) {
    LogMech* previous;
    do {
      previous = node;
      node = previous->next;
      --index;
    } while (index != 0);
    if (previous != nullptr) {
      previous->next = node->next;
      --count;
      *out = node;
      return 0;
    }
  }
  head = node->next;
  --count;
  *out = node;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ed530 ?removeMech@LogMechList@@QAEJE@Z
int32_t LogMechList::removeMech(uint8_t index) {
  if (count <= int32_t(index)) return -1;
  LogMech* node = head;
  LogMech* previous = nullptr;
  for (uint32_t i = index; i != 0; --i) {
    previous = node;
    node = previous->next;
  }
  return deleteMech(node, previous);
}

// MCX.EXE 2.99.7.2601 @ 0x006ed570 ?removeMech@LogMechList@@QAEJPAVLogMech@@@Z
int32_t LogMechList::removeMech(LogMech* mech) {
  LogMech* node = head;
  LogMech* previous = nullptr;
  while (node != mech) {
    if (node == nullptr) return -1;
    previous = node;
    node = node->next;
  }
  if (node == nullptr) return -1;
  return deleteMech(mech, previous);
}

// MCX.EXE 2.99.7.2601 @ 0x006ed5b0 ?deleteMech@LogMechList@@QAEJPAVLogMech@@0@Z
int32_t LogMechList::deleteMech(LogMech* mech, LogMech* previous) {
  freeText(mech->weightClass);
  freeText(mech->armorClass);
  freeText(mech->armorText);
  freeText(mech->ammoText);
  // FIX (A): docs/fixes.md (LogMechHooks)
  if (logMechHooks.removeFromInventoryPane != nullptr) {
    if (logFields.labScreen != nullptr) logMechHooks.removeFromInventoryPane(mech->repairBlock);
  } else if (logFields.labScreen != nullptr && mech->repairBlock != nullptr) {
    aObject* labPane = static_cast<LogInvScreen*>(logFields.labScreen)->pane;
    if (labPane != nullptr) labPane->removeChild(static_cast<aObject*>(mech->repairBlock));
  }
  freeText(mech->name);
  freeText(mech->icon);
  freeText(mech->description);
  if (mech->inventory != nullptr) {
    mech->inventory->destroy();
    delete mech->inventory;
    mech->inventory = nullptr;
  }
  if (mech->briefingBox != nullptr) {
    delete static_cast<BriefingBox*>(mech->briefingBox);
    mech->briefingBox = nullptr;
  }
  freeText(mech->nameCopy);
  if (mech->repairBlock != nullptr) {
    if (logMechHooks.destroyBlock != nullptr) logMechHooks.destroyBlock(mech->repairBlock);
    mech->repairBlock = nullptr;
  }
  if (mech->block != nullptr) {
    if (logMechHooks.destroyBlock != nullptr)
      logMechHooks.destroyBlock(mech->block);
    else
      delete mech->block;
    mech->block = nullptr;
  }
  if (mech->field24c != nullptr) {
    delete static_cast<MechBriefBlock*>(mech->field24c);
    mech->field24c = nullptr;
  }
  if (previous == nullptr)
    head = mech->next;
  else
    previous->next = mech->next;
  heapObjectDelete(logisticsHeap, mech);
  --count;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ed900 ?getMechCount@LogMechList@@QAEJXZ
int32_t LogMechList::getMechCount() { return count; }

// MCX.EXE 2.99.7.2601 @ 0x006ed910 ?getMechSize@LogMechList@@QAEJK@Z (never called; preserved)
int32_t LogMechList::getMechSize(uint32_t index) {
  if (uint32_t(count) <= index) return 0;
  int32_t size = 0;
  LogMech* node = head;
  for (int32_t i = int32_t(index); 0 < i; --i) node = node->next;
  if (node != nullptr) size = node->inventory->getBinaryData(nullptr) + node->size;
  return size;
}

// MCX.EXE 2.99.7.2601 @ 0x006ed950 ?getMechPilotIndex@LogMechList@@QAEJJ@Z
int32_t LogMechList::getMechPilotIndex(int32_t index) {
  if (index < count) {
    LogMech* node = head;
    for (; 0 < index; --index) node = node->next;
    if (node != nullptr) return node->pilot;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006ed990 ?getMechInfo@LogMechList@@QAEJJPAPAVLogMech@@@Z
int32_t LogMechList::getMechInfo(int32_t index, LogMech** out) {
  *out = nullptr;
  if (index < count) {
    LogMech* node = head;
    for (; 0 < index; --index) node = node->next;
    if (node != nullptr) {
      *out = node;
      return 0;
    }
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006ed9d0 ?getBinaryData@LogMechList@@QAEJKPAX@Z (never called; preserved)
int32_t LogMechList::getBinaryData(uint32_t index, void* buffer) {
  if (index < uint32_t(count)) {
    LogMech* node = head;
    for (int32_t i = int32_t(index); 0 < i; --i) node = node->next;
    if (node != nullptr) {
      auto* out = static_cast<uint8_t*>(buffer);
      // FIX (A): docs/fixes.md (LogMech)
      uint8_t raw[600];
      packMech(node, raw);
      const size_t size = size_t(node->size);
      std::memcpy(out, raw, size < 600 ? size : 600);
      if (size > 600) std::memset(out + 600, 0, size - 600);
      char* cursor = reinterpret_cast<char*>(out) + size;
      const size_t nameLength = std::strlen(node->name) + 1;
      std::memcpy(cursor, node->name, nameLength);
      cursor += nameLength;
      const size_t iconLength = std::strlen(node->icon) + 1;
      std::memcpy(cursor, node->icon, iconLength);
      cursor += iconLength;
      node->inventory->getBinaryData(cursor);
      return 0;
    }
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006eda80 ?saveMechText@LogMechList@@QAEJPADJ@Z
int32_t LogMechList::saveMechText(const char* name, int32_t index) {
  if (count <= index) return -1;
  LogMech* node = head;
  for (int32_t i = index; 0 < i; --i) node = node->next;
  MissionLogisticsBridge bridge;
  return bridge.logisticsMechProfileWriter(name, node, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006edac0 ?saveMechBinary@LogMechList@@QAEJPADJ@Z (never called; preserved)
int32_t LogMechList::saveMechBinary(const char* name, int32_t index) {
  File file;
  char path[256];
  std::snprintf(path, sizeof path, "%s%s.fit", saveTempPath, name);
  file.create(path);
  // FIX (A): docs/fixes.md (LogMech)
  auto bufferExtra = [&](int32_t i) {
    LogMech* node = nullptr;
    getMechInfo(i, &node);
    return std::strlen(node->name) + 1 + std::strlen(node->icon) + 1;
  };
  const int32_t mechs = count;
  file.writeLong(mechs);
  if (index == -1) {
    for (int32_t i = 0; i < count; ++i) {
      const int32_t size = getMechSize(uint32_t(i));
      auto* data = static_cast<uint8_t*>(std::malloc(size_t(size) + bufferExtra(i)));
      // FIX (A): docs/fixes.md (LogMech)
      getBinaryData(uint32_t(i), data);
      file.write(data, size);
      std::free(data);
    }
    file.close();
    return count;
  }
  if (mechs <= index) return -1;
  const int32_t size = getMechSize(uint32_t(index));
  auto* data = static_cast<uint8_t*>(std::malloc(size_t(size) + bufferExtra(index)));
  getBinaryData(uint32_t(index), data);
  file.write(data, size);
  std::free(data);
  file.close();
  return 0;
}
