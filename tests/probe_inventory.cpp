#include <cstdio>
#include <cstdlib>
// The inventory list's probe (tests/differential/test_logistics_inventory.py, MC1-234): a component table, lists made on
// the logistics heap, and the calls on them, with the list's state dumped as numbers.
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

#include "Lib/Heap.h"
#include "Object/cmponent.h"
#include "Object/objtype.h"
#include "gui/asystem.h"
#include "logistics/invblock.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/logscenario.h"
#include "logistics/mrblock.h"
#include "HonorB.h"
#include "mission/mission.h"
#include "mission/scenario.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<InventoryList*> invLists;
std::vector<LogInventoryStat*> invStats;
std::vector<MasterComponent> invMasters;
std::vector<uint32_t> invIds;

void put(std::vector<int32_t>& out, int32_t v) { out.push_back(v); }
void putText(std::vector<int32_t>& out, const char* s, size_t max) {
  for (size_t i = 0; i < max && s[i] != 0; ++i) out.push_back(uint8_t(s[i]));
  out.push_back(-1);
}

void dumpList(InventoryList* list, std::vector<int32_t>& out) {
  put(out, list->count);
  put(out, list->statCounter);
  for (LogInventoryItem* item = list->head; item != nullptr; item = item->next) {
    put(out, item->masterId);
    put(out, item->count);
    put(out, item->field04);
    put(out, item->field08);
    put(out, item->field30);
    putText(out, item->name, 0x1d);
    put(out, item->description != nullptr);
    if (item->description != nullptr) putText(out, item->description, 0x400);
    put(out, item->purchase != nullptr ? item->purchase->index : -7);
    put(out, item->inventory != nullptr ? item->inventory->listIndex : -7);
    int32_t stats = 0;
    for (LogInventoryStat* s = item->stats; s != nullptr; s = s->next) ++stats;
    put(out, stats);
    for (LogInventoryStat* s = item->stats; s != nullptr; s = s->next) {
      put(out, s->id);
      put(out, s->hit);
      put(out, s->field04);
      put(out, s->field0c);
      put(out, s->field0e);
      put(out, s->field10);
      put(out, s->location);
      put(out, int32_t(s->field14));
    }
  }
}
int32_t item_position(InventoryList* list, int32_t index) {
  LogInventoryItem* item = list->getItemInfo(index);
  return item != nullptr && item->inventory != nullptr ? item->inventory->index : -7;
}
}  // namespace

// masters: n * 4 ints (masterID, form, type, 0); ranges: n floats (the long range); names: n * 30 bytes.
PROBE void probe_inv_setup(int32_t n, const int32_t* masters, const float* ranges, const char* names, int32_t idCount,
                           const uint32_t* idTable, const int32_t* values, const char* path, const char* desc) {
  invMasters.assign(size_t(n < 0x100 ? 0x100 : n), MasterComponent());
  std::memset(static_cast<void*>(invMasters.data()), 0, invMasters.size() * sizeof(MasterComponent));
  for (int32_t i = 0; i < n; ++i) {
    MasterComponent& mc = invMasters[size_t(i)];
    mc.masterID = masters[i * 4];
    mc.form = masters[i * 4 + 1];
    mc.weapon.type = int16_t(masters[i * 4 + 2]);
    mc.weapon.range[3] = ranges[i];
    std::memcpy(mc.name, names + i * 30, 30);
  }
  MasterComponentList = invMasters.data();
  NumMasterComponents = n;
  invIds.assign(idTable, idTable + idCount);
  logFields.idCount = idCount;
  logFields.idTable = invIds.data();
  for (int32_t i = 0; i < 0x100; ++i) logFields.itemValue[i] = values[i];
  std::strcpy(objectPath, path);
  std::strcpy(objectDesc, desc);
  inventoryHooks.initPurchaseBlock = [](CompPurchaseBlock*, LogInventoryItem*) {};
  inventoryHooks.initInventoryBlock = [](CompInventoryBlock*, LogInventoryItem*) {};
}

PROBE int32_t probe_inv_new() {
  auto* list = new InventoryList;
  invLists.push_back(list);
  return int32_t(invLists.size()) - 1;
}

PROBE int32_t probe_inv_dump(int32_t h, int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  dumpList(invLists[size_t(h)], v);
  if (int32_t(v.size()) > room) return -int32_t(v.size());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// The calls. Returns the result; `out` takes arrays and text (the first int32 the length).
PROBE int32_t probe_inv_op(int32_t h, int32_t op, int32_t a, int32_t b, int32_t c, int32_t d, int32_t e, int32_t f,
                           int32_t g, int32_t* out) {
  InventoryList* list = invLists[size_t(h)];
  switch (op) {
    case 0:
      invStats.push_back(list->createStat(uint8_t(a), uint8_t(b), c, uint8_t(d), int16_t(e), int16_t(f), uint8_t(g)));
      return int32_t(invStats.size()) - 1;
    case 1: return list->addItem(uint8_t(a), invStats[size_t(b)], c);
    case 2: return list->removeItem(uint8_t(a), b);
    case 3: {
      LogInventoryItem* item = list->getItemStatIndex(a);
      return item != nullptr ? item->masterId : -1;
    }
    case 4: return list->getItemStatID(uint8_t(a), b);
    case 5: return list->getIndexFromMasterID(uint8_t(a));
    case 6: return list->getMasterIDFromIndex(a);
    case 7: return list->getMasterID(uint8_t(a));
    case 8: return list->getFacing(uint8_t(a));
    case 9: return list->getAmount(uint8_t(a));
    case 10: {
      char* name = list->getItemName(uint8_t(a));
      if (name == nullptr) return -1;
      int32_t n = 0;
      while (n < 0x1d && name[n] != 0) {
        out[n] = uint8_t(name[n]);
        ++n;
      }
      return n;
    }
    case 11: return list->getItemCount(uint8_t(a));
    case 12: return list->hitItem(uint8_t(a), uint8_t(b));
    case 13: return list->setStatLoc(uint8_t(a), b);
    case 14: list->addCountToItem(a, b); return 0;
    case 15: return list->getBinaryData(nullptr);
    case 16: {
      std::vector<uint8_t> buffer(size_t(a), 0);
      const int32_t r = list->getBinaryData(buffer.data());
      std::memcpy(out, buffer.data(), buffer.size());
      return r;
    }
    case 17:
    case 18: {
      int32_t* sorted = op == 17 ? list->sortRange() : list->sortName();
      for (int32_t i = 0; i < a; ++i) out[i] = sorted[i];
      ::operator delete(sorted);
      return a;
    }
    case 19: list->loadDescription(a, b != 0 ? list->getItemInfo(a) : nullptr); return 0;
    case 20: {
      LogInventoryItem* item = list->getItemInfo(a);
      return item != nullptr ? item->masterId : -1;
    }
    case 21: return item_position(list, a);
    case 30: list->destroy(); return 0;
    case 31: delete list; invLists[size_t(h)] = nullptr; return 0;
    default: return -99;
  }
}

// --- the lab's lists, drawing and drag icon (tests/differential/test_logistics_lab.py) ---
#include <cmath>

#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Object/mover.h"
#include "Vfx/canvas.h"
#include "Vfx/vfx.h"
#include "gui/aport.h"
#include "gui/events.h"
#include "logistics/misslog.h"
#include "mission/mission.h"

namespace {
struct LabWorld {
  std::vector<LogMech*> mechs;
  std::vector<LogVehicle*> vehicles;
  std::vector<LogWarrior*> warriors;
  std::vector<LogInvBlock*> blocks;
  std::vector<int32_t> repairIds;  // a mech's repair block: its number
  std::vector<std::vector<uint8_t>> repairBlocks;
  LogMechList mechList[2] = {};
  LogVehicleList vehicleList[2] = {};
  LogWarriorList warriorList[2] = {};
  std::vector<std::vector<uint8_t>> names;
  std::vector<int32_t> log;
} lab;

int32_t mechNumber(const LogMech* m) {
  for (size_t i = 0; i < lab.mechs.size(); ++i)
    if (lab.mechs[i] == m) return int32_t(i);
  return -1;
}

void freeWorld() {
  for (auto* m : lab.mechs) delete m;
  for (auto* v : lab.vehicles) delete v;
  for (auto* w : lab.warriors) delete w;
  for (auto* b : lab.blocks) std::free(b);
  lab.mechs.clear(), lab.vehicles.clear(), lab.warriors.clear(), lab.blocks.clear();
  lab.repairBlocks.clear();
  lab.names.clear();
  lab.log.clear();
  lab.mechList[0] = lab.mechList[1] = {};
  lab.vehicleList[0] = lab.vehicleList[1] = {};
  lab.warriorList[0] = lab.warriorList[1] = {};
}

int32_t repairNumber(void* repair) {
  for (size_t i = 0; i < lab.repairBlocks.size(); ++i)
    if (lab.repairBlocks[i].data() == repair) return int32_t(i);
  return -1;
}
void labPilotStats(void* repair, lPort*) { lab.log.push_back(1), lab.log.push_back(repairNumber(repair)); }
void labPilotHealth(void* repair, lPort*) { lab.log.push_back(2), lab.log.push_back(repairNumber(repair)); }
void labClearPilot(void* repair) { lab.log.push_back(3), lab.log.push_back(repairNumber(repair)); }
}  // namespace

// The world: nMechs, nVehicles, nWarriors, then each mech (id, type, field30, deployed, field78, required, pilot, sortKey,
// list, block index, 0x50 part bytes), each vehicle (id, type, tonnage bits, field30, deployed, field78, required, list,
// block index, 0x20 part bytes), each warrior (rank, name, field8c, list, block index, 16 skills).
// names: the strings by number (NUL-separated).
PROBE void probe_lab_world(const int32_t* n, const char* names, int32_t nameBytes) {
  freeWorld();
  size_t at = 0;
  lab.names.clear();
  for (int32_t i = 0; i < nameBytes;) {
    const size_t len = std::strlen(names + i) + 1;
    lab.names.emplace_back(reinterpret_cast<const uint8_t*>(names + i), reinterpret_cast<const uint8_t*>(names + i) + len);
    i += int32_t(len);
  }
  const int32_t nm = n[0], nv = n[1], nw = n[2];
  at = 3;
  LogMech* tailMech[2] = {nullptr, nullptr};
  for (int32_t i = 0; i < nm; ++i) {
    auto* m = new LogMech();
    std::memset(m, 0, sizeof *m);
    const int32_t* v = n + at;
    m->curTonnage = float(v[0]), m->nameIndex = v[1], m->chassis = uint32_t(v[2]), m->assigned = v[3], m->deployed = v[4],
    m->required = v[5];
    m->pilot = v[6], m->sortKey = v[7];
    const int32_t list = v[8];
    auto* block = static_cast<LogInvBlock*>(std::calloc(1, sizeof(PilotInventoryBlock)));
    block->index = v[9];
    lab.blocks.push_back(block);
    m->block = block;
    for (int32_t k = 0; k < 0x50; ++k) m->part[k] = uint8_t(v[10 + k]);
    lab.repairBlocks.emplace_back(16, uint8_t(0));
    m->repairBlock = lab.repairBlocks.back().data();
    m->next = nullptr;
    (tailMech[list] != nullptr ? tailMech[list]->next : lab.mechList[list].head) = m;
    tailMech[list] = m;
    ++lab.mechList[list].count;
    lab.mechs.push_back(m);
    at += 10 + 0x50;
  }
  LogVehicle* tailVehicle[2] = {nullptr, nullptr};
  for (int32_t i = 0; i < nv; ++i) {
    auto* m = new LogVehicle();
    std::memset(m, 0, sizeof *m);
    const int32_t* v = n + at;
    std::memcpy(m->fileName + 4, &v[0], 4);
    m->nameIndex = v[1];
    std::memcpy(&m->curTonnage, &v[2], 4);
    m->chassis = uint32_t(v[3]), m->assigned = v[4], m->deployed = v[5], m->required = v[6];
    const int32_t list = v[7];
    auto* block = static_cast<LogInvBlock*>(std::calloc(1, sizeof(PilotInventoryBlock)));
    block->index = v[8];
    lab.blocks.push_back(block);
    m->block = block;
    for (int32_t k = 0; k < 0x20; ++k) m->part[4 + k] = uint8_t(v[9 + k]);
    (tailVehicle[list] != nullptr ? tailVehicle[list]->next : lab.vehicleList[list].head) = m;
    tailVehicle[list] = m;
    ++lab.vehicleList[list].count;
    lab.vehicles.push_back(m);
    at += 9 + 0x20;
  }
  LogWarrior* tailWarrior[2] = {nullptr, nullptr};
  for (int32_t i = 0; i < nw; ++i) {
    auto* w = new LogWarrior();
    std::memset(w, 0, sizeof *w);
    const int32_t* v = n + at;
    w->rank = v[0];
    w->callsign = reinterpret_cast<char*>(lab.names[size_t(v[1])].data());
    w->assigned = v[2];
    const int32_t list = v[3];
    auto* block = static_cast<LogInvBlock*>(std::calloc(1, sizeof(PilotInventoryBlock)));
    block->index = v[4];
    lab.blocks.push_back(block);
    w->block = block;
    for (int32_t k = 0; k < 12; ++k) w->skills[k] = int8_t(v[5 + k]);
    for (int32_t k = 12; k < 16; ++k) reinterpret_cast<int8_t*>(w->skillPoints)[k - 12] = int8_t(v[5 + k]);
    (tailWarrior[list] != nullptr ? tailWarrior[list]->next : lab.warriorList[list].head) = w;
    tailWarrior[list] = w;
    ++lab.warriorList[list].count;
    lab.warriors.push_back(w);
    at += 5 + 16;
  }
  logFields.warriorsA = &lab.warriorList[0];
  logFields.warriorsB = &lab.warriorList[1];
  logFields.mechsA = &lab.mechList[0];
  logFields.mechsB = &lab.mechList[1];
  logFields.vehiclesA = &lab.vehicleList[0];
  logFields.vehiclesB = &lab.vehicleList[1];
  logisticsHooks.setPilotStats = labPilotStats;
  logisticsHooks.setPilotHealth = labPilotHealth;
  logisticsHooks.clearPilot = labClearPilot;
}

// The state: each list's node numbers and counts, each node's changing fields, and the hooks' log.
PROBE int32_t probe_lab_dump(int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  auto warriorNumber = [](const LogWarrior* w) {
    for (size_t i = 0; i < lab.warriors.size(); ++i)
      if (lab.warriors[i] == w) return int32_t(i);
    return int32_t(-1);
  };
  for (int32_t l = 0; l < 2; ++l) {
    v.push_back(lab.mechList[l].count);
    for (LogMech* m = lab.mechList[l].head; m != nullptr && v.size() < 4000; m = m->next) v.push_back(mechNumber(m));
    v.push_back(-1);
    v.push_back(lab.vehicleList[l].count);
    for (LogVehicle* m = lab.vehicleList[l].head; m != nullptr && v.size() < 4000; m = m->next) {
      for (size_t i = 0; i < lab.vehicles.size(); ++i)
        if (lab.vehicles[i] == m) v.push_back(int32_t(i));
    }
    v.push_back(-1);
    v.push_back(lab.warriorList[l].count);
    for (LogWarrior* w = lab.warriorList[l].head; w != nullptr && v.size() < 4000; w = w->next) v.push_back(warriorNumber(w));
    v.push_back(-1);
  }
  for (LogMech* m : lab.mechs) v.push_back(m->pilot), v.push_back(m->block->index), v.push_back(m->pilotModifier);
  for (LogVehicle* m : lab.vehicles) v.push_back(m->block->index);
  for (LogWarrior* w : lab.warriors) {
    v.push_back(w->block->index);
    v.push_back(mechNumber(static_cast<LogMech*>(static_cast<PilotInventoryBlock*>(w->block)->mech)));
  }
  v.push_back(-2);
  v.insert(v.end(), lab.log.begin(), lab.log.end());
  lab.log.clear();
  if (int32_t(v.size()) > room) return -int32_t(v.size());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// The survival check's child crashes on purpose: its fault ends the process quietly (no crash report, no dialog).
#if defined(_WIN32)
#include <windows.h>
PROBE void probe_die_quietly() { SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX); }
#else
#include <csignal>
#include <unistd.h>
static void quietExit(int) { _exit(139); }
PROBE void probe_die_quietly() {
  for (int sig : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP}) std::signal(sig, quietExit);
}
#endif

PROBE int32_t probe_lab_op(int32_t op, int32_t a, int32_t b, int32_t c) {
  Logistics logistics;
  switch (op) {
    case 0: logistics.setPilot(a, b); return 0;
    case 1: logistics.reorderMechs(); return 0;
    case 2: logistics.reorderVehicles(); return 0;
    case 3: logistics.reorderWarriors(); return 0;
    case 4: logistics.shiftPilots(a, b); return 0;
    case 5: return logistics.requiredAssigned();
    case 6: logFields.requiredAssigned = a; return 0;
    case 7: logistics.addReorderPilotIndexes(logFields.mechsA->head); return 0;
    case 8: logistics.removeReorderPilotIndexes(logFields.mechsA->head, a); return 0;
    case 10:
    case 11: {  // CompareLogMechIDs, CompareLogVehicleIDs on two nodes whose ids (fileName + 4) are a and b
      alignas(8) static unsigned char first[sizeof(LogMech) > sizeof(LogVehicle) ? sizeof(LogMech) : sizeof(LogVehicle)];
      alignas(8) static unsigned char second[sizeof first];
      std::memset(first, 0, sizeof first);
      std::memset(second, 0, sizeof second);
      LogMech* x = reinterpret_cast<LogMech*>(first);
      LogMech* y = reinterpret_cast<LogMech*>(second);
      std::memcpy(reinterpret_cast<LogVehicle*>(first)->fileName + 4, &a, 4);
      std::memcpy(reinterpret_cast<LogVehicle*>(second)->fileName + 4, &b, 4);
      LogMech* cells[2] = {x, y};
      return op == 10 ? CompareLogMechIDs(&cells[0], &cells[1]) : CompareLogVehicleIDs(&cells[0], &cells[1]);
    }
    case 9: {  // reIndexInventory: a items, the ones in the bits of b with no copies, the list indexes running the other way round
      LogInventoryItem items[8] = {};
      alignas(8) static unsigned char blocks[8][sizeof(CompInventoryBlock)];
      alignas(8) static unsigned char storage[sizeof(InventoryList)];
      std::memset(blocks, 0, sizeof blocks);
      InventoryList* list = ::new (storage) InventoryList();
      for (int32_t i = 0; i < a; ++i) {
        items[i].count = ((b >> i) & 1) != 0 ? 0 : 3;
        items[i].inventory = reinterpret_cast<CompInventoryBlock*>(blocks[i]);
        items[i].inventory->listIndex = a - 1 - i;
        items[i].inventory->index = 77;
        items[i].next = i + 1 < a ? &items[i + 1] : nullptr;
      }
      list->head = a > 0 ? &items[0] : nullptr;
      list->count = a;
      InventoryList* before = logFields.inventory;
      logFields.inventory = list;
      int32_t result = logistics.reIndexInventory();
      logFields.inventory = before;
      uint32_t hash = uint32_t(result);
      for (int32_t i = 0; i < a; ++i) hash = hash * 31 + uint32_t(items[i].inventory->index);
      return int32_t(hash);
    }
    default: return -99;
  }
}

// The drawing: ports, shape tables, the recolor.
namespace {
std::vector<lPort*> labPorts;
std::vector<std::vector<uint8_t>> labTables(72);
sprites::TableHold labHolds[72];
}  // namespace

PROBE int32_t probe_lab_port(int32_t w, int32_t h, const uint8_t* pixels) {
  auto* port = new lPort;
  port->init(w, h, 1);
  std::memcpy(port->frame()->window->buffer, pixels, size_t(w) * size_t(h));
  labPorts.push_back(port);
  return int32_t(labPorts.size()) - 1;
}
PROBE int32_t probe_lab_port_read(int32_t p, uint8_t* out, int32_t room) {
  lPort* port = labPorts[size_t(p)];
  const int32_t n = port->width() * port->height();
  if (n > room) return -n;
  std::memcpy(out, port->frame()->window->buffer, size_t(n));
  return n;
}
PROBE void probe_lab_shapes(int32_t kind, int32_t index, const uint8_t* data, int32_t size) {
  const size_t slot = size_t(kind * 24 + index);
  labHolds[slot].release();
  labTables[slot].assign(data, data + size);
  labHolds[slot].hold(labTables[slot].data(), labTables[slot].size());
  (kind == 0 ? logFields.mechShapes : kind == 1 ? logFields.vehicleShapes : logFields.shapes510)[index] = labTables[slot].data();
}
PROBE void probe_lab_skill_range(float lo, float hi) {
  MinPilotSkill = lo;
  MaxPilotSkill = hi;
}
PROBE int32_t probe_lab_draw(int32_t op, int32_t port, int32_t a, int32_t b, int32_t c, int32_t d, int32_t e, int32_t f, int32_t g,
                             const uint8_t* table) {
  Logistics logistics;
  lPort* target = labPorts[size_t(port)];
  switch (op) {
    case 0: logistics.darken(a, table, target); return 0;
    case 1: logistics.drawPilotSkillBar(a, b, c, d, e, f, target); return 0;
    case 2: logistics.drawPilotSkillBar(lab.warriors[size_t(a)], b, c, d, e, f, g, target); return 0;
    case 3: logistics.drawMechBodyLoc(lab.mechs[size_t(a)], b, target, c, d); return 0;
    case 4: logistics.drawVehicleBodyLoc(lab.vehicles[size_t(a)], b, target, c, d); return 0;
    default: return -99;
  }
}

// L6: the player's mechs (tests/differential/test_logistics_mechs.py, MC1-235).
extern char objectPakName[0x20];
namespace {
std::vector<LogMechList*> mechLists;
LogMech* mechLimbo = nullptr;
std::vector<LogWarrior> mechWarriors;
LogWarriorList mechWarriorList;

LogMech* mechAt(LogMechList* list, int32_t index) {
  LogMech* m = list->head;
  for (; index > 0 && m != nullptr; --index) m = m->next;
  return m;
}
int32_t bitsOf(float f) {
  if (f != f) return 0x7fc00000;
  int32_t v;
  std::memcpy(&v, &f, 4);
  return v;
}
void putPtr(std::vector<int32_t>& out, const void* p) { out.push_back(p != nullptr); }
void dumpMech(LogMech* m, std::vector<int32_t>& v) {
  v.push_back(m->one);
  for (int32_t i = 0; i < 9; ++i) v.push_back(uint8_t(m->fileName[i]));
  for (const char* text : {m->weightClass, m->armorClass, m->name, m->icon, m->description, m->armorText, m->ammoText,
                           m->nameCopy}) {
    if (text == nullptr) {
      v.push_back(-7);
    } else {
      putText(v, text, 0x400);
    }
  }
  for (int32_t x : {m->nameIndex, m->size, bitsOf(m->curTonnage), int32_t(m->chassis), m->cost, m->baseCost, m->descIndex,
                    bitsOf(m->engineTonnage), int32_t(m->engineRating), bitsOf(m->armorTonnage), m->br, m->assigned,
                    m->deployed, m->required, m->notMineYet, m->field84, bitsOf(m->weight), bitsOf(m->freeTonnage),
                    bitsOf(m->weaponTonnage), m->pilot, m->fieldB8, m->nameVariant, m->sellValue, m->sortKey,
                    m->chassisBR, m->pilotModifier, bitsOf(m->condition)})
    v.push_back(x);
  for (int32_t x : {int32_t(m->status), int32_t(m->armorType), int32_t(m->numOther), int32_t(m->numWeapons),
                    int32_t(m->numAmmo), int32_t(m->field68)})
    v.push_back(x);
  for (int32_t i = 0; i < 0x170; ++i)
    if (i + 0xc8 != 0xdf) v.push_back(m->part[i]);
  putPtr(v, m->inventory), putPtr(v, m->briefingBox), putPtr(v, m->repairBlock), putPtr(v, m->block);
  putPtr(v, m->field24c), putPtr(v, m->warrior);
  if (m->inventory != nullptr) dumpList(m->inventory, v);
}
}  // namespace

// The components' RP, tonnage, BR, damage and recycle time (the range and form are probe_inv_setup's); the warriors'
// rank, the skill at +0x4f, the value at +0x70.
PROBE void probe_mech_setup(int32_t n, const int32_t* rp, const float* ton, const float* cv, const float* dmg,
                            const float* rec, const char* pak, int32_t warriors, const int32_t* ranks,
                            const int32_t* skills, const float* values) {
  for (int32_t i = 0; i < n; ++i) {
    MasterComponent& mc = invMasters[size_t(i)];
    mc.resourcePoints = rp[i], mc.tonnage = ton[i], mc.CV = cv[i], mc.weapon.damage = dmg[i], mc.weapon.recycleTime = rec[i];
  }
  std::strcpy(objectPakName, pak);
  mechWarriors.assign(size_t(warriors), LogWarrior());
  for (int32_t i = 0; i < warriors; ++i) {
    LogWarrior& w = mechWarriors[size_t(i)];
    std::memset(static_cast<void*>(&w), 0, sizeof w);
    w.rank = ranks[i], w.skills[3] = int8_t(skills[i]), w.wounds = values[i];
    w.next = i + 1 < warriors ? &mechWarriors[size_t(i) + 1] : nullptr;
  }
  mechWarriorList.head = warriors > 0 ? &mechWarriors[0] : nullptr;
  mechWarriorList.count = warriors;
  logFields.warriorsB = &mechWarriorList;
  logMechHooks.newRepairBlock = nullptr, logMechHooks.newInventoryBlock = nullptr;
  logMechHooks.destroyBlock = nullptr, logMechHooks.removeFromInventoryPane = nullptr;
  std::strcpy(profilePath, "");
}

PROBE int32_t probe_mech_new_list() {
  mechLists.push_back(new LogMechList);
  return int32_t(mechLists.size()) - 1;
}

PROBE int32_t probe_mech_dump(int32_t h, int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  LogMechList* list = mechLists[size_t(h)];
  v.push_back(list->count);
  for (LogMech* m = list->head; m != nullptr; m = m->next) dumpMech(m, v);
  v.push_back(-99);
  if (int32_t(v.size()) > room) return -int32_t(v.size());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

PROBE void probe_ps_hooks();
// The calls (see the test). Returns the result; `out` takes what a call hands back besides it.
PROBE int32_t probe_mech_op(int32_t h, int32_t op, int32_t a, int32_t b, int32_t c, int32_t d, const char* name) {
  LogMechList* list = mechLists[size_t(h)];
  LogMech* mech = op >= 10 && op != 20 && op != 26 && op != 29 && op != 30 && op != 31 ? mechAt(list, a) : nullptr;
  switch (op) {
    case 0: return list->addMech(name, a, b, 0) != nullptr;
    case 1: return list->removeMech(uint8_t(a));
    case 2: return list->removeMech(mechAt(list, a));
    case 3: return list->extractMech(a, &mechLimbo);
    case 4: return mechLimbo != nullptr ? list->addMech(mechLimbo, a) : -5;
    case 5: return list->getMechIndex(mechAt(list, a));
    case 6: return list->getMechCount();
    case 7: return list->getMechPilotIndex(a);
    case 8: {
      LogMech* m = nullptr;
      const int32_t r = list->getMechInfo(a, &m);
      return r != 0 ? -1 : list->getMechIndex(m);
    }
    case 9: return list->saveMechText(name, a);
    case 10: return mech != nullptr ? mech->calcPilotModifier() : -9;
    case 11: return mech != nullptr ? (mech->calcMechCost(b), mech->cost) : -9;
    case 12: return mech != nullptr ? mech->calcBR() : -9;
    case 13: return mech != nullptr ? mech->getLargeWeaponCount(b) : -9;
    case 14: return mech != nullptr ? mech->getSmallWeaponCount(b) : -9;
    case 15: return mech != nullptr ? (mech->placeItem(uint8_t(b), c, d), 0) : -9;
    case 16: return mech != nullptr ? (mech->loadDescription(b), 0) : -9;
    case 17: return mech != nullptr ? bitsOf(mech->calcStatus()) : -9;
    case 18: return mech != nullptr ? (mech->pilot = b, 0) : -9;
    case 19: {
      if (mech == nullptr) return -9;
      mech->field84 = b;
      mech->warrior = c >= 0 && c < int32_t(mechWarriors.size()) ? &mechWarriors[size_t(c)] : nullptr;
      return 0;
    }
    case 20: {
      LogMech* m = mechAt(list, a);
      if (m == nullptr) return -9;
      m->part[b - 0xc8] = uint8_t(c);
      return 0;
    }
    case 21: return mech != nullptr ? mech->inventory->hitItem(uint8_t(b), uint8_t(c)) : -9;
    case 22: return LogMech().getWeaponLarge(uint8_t(a));
    case 23: list->destroy(); return 0;
    case 24: delete list; return 0;
    case 25: return mech != nullptr ? (mech->curTonnage = float(b), 0) : -9;
    case 26: return list->getMechSize(uint32_t(a));
    case 30:
    case 31: {  // replaceMech / addMech from the packet file mechs.pak, packet a (the blocks made are cleared again, as op 29's pointers)
      PacketFile pf;
      probe_ps_hooks();  // the stand-ins for the blocks (the setup before each round clears them)
      if (pf.open("mechs.pak", READ, 0x32) != 0) return -7;
      const int32_t result = op == 30 ? list->replaceMech(&pf, a) : list->addMech(&pf, a) != nullptr;
      pf.close();
      for (LogMech* m = list->head; m != nullptr; m = m->next)
        if (m->repairBlock != nullptr) m->repairBlock = nullptr, m->block = nullptr, m->briefingBox = nullptr;
      return result;
    }
    case 29: {
      LogMech* m = mechAt(list, a);
      if (m == nullptr) return -9;
      switch (b) {
        case 0: m->weightClass = nullptr; break;
        case 1: m->armorClass = nullptr; break;
        case 2: m->armorText = nullptr; break;
        case 3: m->ammoText = nullptr; break;
        case 4: m->name = nullptr; break;
        case 5: m->icon = nullptr; break;
        case 6: m->description = nullptr; break;
        case 7: m->inventory = nullptr; break;
        case 8: m->nameCopy = nullptr; break;
        default: return -1;
      }
      return 0;
    }
    case 27: {
      LogMech* m = mechAt(list, a);
      if (m == nullptr) return -9;
      for (int32_t pass = 0; pass < 12; ++pass)
        for (int32_t id = 0; id < b; ++id) m->inventory->removeItem(uint8_t(id), -1);
      return 0;
    }
    default: return -1000;
  }
}

// L23: the purchase mech list (tests/differential/test_logistics_purmechs.py, MC1-254).
#include "logistics/purchase.h"
namespace {
std::vector<PurMechList*> pmLists;
LogInvScreen* pmScreen = nullptr;

PurMechNode* pmNode(PurMechList* list, int32_t index) {
  PurMechNode* node = list->head;
  for (; index > 0 && node != nullptr; --index) node = node->next;
  return node;
}
void dumpPurMech(const PurMechData* d, std::vector<int32_t>& v) {
  if (d == nullptr) {
    v.push_back(-7);
    return;
  }
  for (int32_t i = 0; i < 0xb; ++i) v.push_back(uint8_t(d->file[i]));
  for (int32_t i = 0; i < 0x29; ++i) v.push_back(uint8_t(d->name[i]));
  for (int32_t x : {bitsOf(d->tonnage), d->nameIndex, d->cost, int32_t(d->maxRunSpeed), bitsOf(d->armorTonnage)}) v.push_back(x);
  for (int32_t i = 0; i < 22; ++i) v.push_back(d->armor[i]);
  for (int32_t x : {int32_t(d->numOther), int32_t(d->numWeapons), int32_t(d->numAmmo)}) v.push_back(x);
  for (int32_t i = 0; i < 8; ++i) v.push_back(d->internal[i]);
  for (int32_t l = 0; l < 8; ++l)
    for (int32_t k = 0; k < 12; ++k) v.push_back(d->slots[l][k][0]), v.push_back(d->slots[l][k][1]);
  for (int32_t x : {d->stock, d->battleValue, d->chassisBR, d->descIndex}) v.push_back(x);
  if (d->description == nullptr) {
    v.push_back(-7);
  } else {
    putText(v, d->description, 0x400);
  }
  putPtr(v, d->inventory);
  if (d->inventory != nullptr) dumpList(d->inventory, v);
}
}  // namespace

// The stand-in for the purchase screen (a bare lObject with a port): what MechPurchaseBlock::init asks of it.
PROBE void probe_pm_setup() {
  pmScreen = new LogInvScreen;
  pmScreen->lObject::init(0, 0, 0x20, 0x20, nullptr, nullptr);
  logFields.purchaseScreen = pmScreen;
}

PROBE int32_t probe_pm_new_list() {
  pmLists.push_back(new PurMechList);
  return int32_t(pmLists.size()) - 1;
}

PROBE int32_t probe_pm_dump(int32_t h, int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  PurMechList* list = pmLists[size_t(h)];
  v.push_back(list->count);
  for (PurMechNode* node = list->head; node != nullptr; node = node->next) {
    for (const PurMechData* d : node->variant) dumpPurMech(d, v);
    putPtr(v, node->block);
    if (node->block != nullptr) {
      auto* block = static_cast<MechPurchaseBlock*>(node->block);
      v.push_back(block->state), v.push_back(block->nameIndex), v.push_back(block->mech == node);
      v.push_back(block->picture != nullptr), v.push_back(block->mask != nullptr);
    }
  }
  v.push_back(-99);
  if (int32_t(v.size()) > room) return -int32_t(v.size());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// 0 addMech(name, a, j, w; counts in a b c), 1 modMech(name; a, b, c), 2 getMechInfo(index a), 3 getMechCount, 4 destroy,
// 5 destroy again, 10 delete, 6 calcBR (node a, variant b), 7 loadDescription (node a, variant b, index c), 8 the stock (node a, variant b) set
// to c, 9 removeMech.
PROBE int32_t probe_pm_op(int32_t h, int32_t op, int32_t a, int32_t b, int32_t c, int32_t, const char* n1, const char* n2,
                          const char* n3) {
  PurMechList* list = pmLists[size_t(h)];
  PurMechNode* node = op >= 6 && op <= 8 ? pmNode(list, a) : nullptr;
  switch (op) {
    case 0: return list->addMech(n1, a, n2, b, n3, c);
    case 1: return list->modMech(n1, a, b, c);
    case 2: {
      PurMechNode* found = nullptr;
      const int32_t r = list->getMechInfo(a, found);
      if (r != 0) return -1;
      int32_t index = 0;
      for (PurMechNode* n = list->head; n != nullptr && n != found; n = n->next) ++index;
      return index;
    }
    case 3: return list->getMechCount();
    case 4: list->destroy(); return 0;
    case 5: list->destroy(); return 0;
    case 10: delete list; pmLists[size_t(h)] = nullptr; return 0;
    case 6: return node != nullptr ? node->variant[b]->calcBR() : -9;
    case 7: return node != nullptr ? (node->variant[b]->loadDescription(c), 0) : -9;
    case 8: return node != nullptr ? (node->variant[b]->stock = c, 0) : -9;
    case 9: return list->removeMech(uint8_t(a));
    default: return -1000;
  }
}

// L24: the purchase vehicle list (tests/differential/test_logistics_purvehicles.py, MC1-255).
namespace {
std::vector<PurVehicleList*> pvLists;

PurVehicleNode* pvNode(PurVehicleList* list, int32_t index) {
  PurVehicleNode* node = list->head;
  for (; index > 0 && node != nullptr; --index) node = node->next;
  return node;
}
}  // namespace

PROBE int32_t probe_pv_new_list() {
  pvLists.push_back(new PurVehicleList);
  return int32_t(pvLists.size()) - 1;
}

PROBE int32_t probe_pv_dump(int32_t h, int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  PurVehicleList* list = pvLists[size_t(h)];
  v.push_back(list->count);
  for (PurVehicleNode* node = list->head; node != nullptr; node = node->next) {
    const PurVehicleData* d = node->data;
    for (int32_t i = 0; i < 0xc; ++i) v.push_back(uint8_t(d->file[i]));
    if (d->name == nullptr) v.push_back(-7);
    else putText(v, d->name, 0x80);
    for (int32_t x : {bitsOf(d->tonnage), d->nameIndex, d->points, d->cost, d->descIndex, int32_t(d->maxMoveSpeed),
                      bitsOf(d->armorTonnage), int32_t(d->numOther), int32_t(d->numWeapons), int32_t(d->numAmmo), d->stock})
      v.push_back(x);
    if (d->description == nullptr) v.push_back(-7);
    else putText(v, d->description, 0x400);
    putPtr(v, d->inventory);
    if (d->inventory != nullptr) dumpList(d->inventory, v);
    putPtr(v, node->block);
    if (node->block != nullptr) {
      auto* block = static_cast<VehiclePurchaseBlock*>(node->block);
      v.push_back(block->nameIndex), v.push_back(block->vehicle == node), v.push_back(block->picture != nullptr);
      v.push_back(block->weightClass != nullptr), v.push_back(block->armorClass != nullptr);
      if (block->weightClass != nullptr) putText(v, block->weightClass, 0x20);
      if (block->armorClass != nullptr) putText(v, block->armorClass, 0x20);
    }
  }
  v.push_back(-99);
  if (int32_t(v.size()) > room) return -int32_t(v.size());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// 0 addVehicle(name n1, stock a), 1 modVehicle(name n1, delta a), 2 getVehicleInfo(index a), 3 getVehicleCount, 4 destroy,
// 10 delete, 6 calcVehicleCost (node a), 7 loadDescription (node a, index c), 8 the stock (node a) set to c, 9 removeVehicle,
// 11 the node's descIndex set to c and its description cleared (node a).
PROBE int32_t probe_pv_op(int32_t h, int32_t op, int32_t a, int32_t b, int32_t c, int32_t, const char* n1) {
  PurVehicleList* list = pvLists[size_t(h)];
  PurVehicleNode* node = op >= 6 && op != 10 ? pvNode(list, a) : nullptr;
  switch (op) {
    case 0: return list->addVehicle(n1, a);
    case 1: return list->modVehicle(n1, a);
    case 2: {
      PurVehicleNode* found = nullptr;
      if (list->getVehicleInfo(a, found) != 0) return -1;
      int32_t index = 0;
      for (PurVehicleNode* n = list->head; n != nullptr && n != found; n = n->next) ++index;
      return index;
    }
    case 3: return list->getVehicleCount();
    case 4: list->destroy(); return 0;
    case 10: delete list; pvLists[size_t(h)] = nullptr; return 0;
    case 6: return node != nullptr ? (node->calcVehicleCost(), node->data->cost) : -9;
    case 7: return node != nullptr ? (node->data->loadDescription(c), 0) : -9;
    case 8: return node != nullptr ? (node->data->stock = c, 0) : -9;
    case 9: return list->removeVehicle(uint8_t(a));
    case 11: return node != nullptr ? (node->data->descIndex = c, 0) : -9;
    default: return -1000;
  }
}

// L7: the player's pilots and vehicles (tests/differential/test_logistics_pilots.py, MC1-236).
namespace {
std::vector<LogWarriorList*> pilWarriorLists;
std::vector<LogVehicleList*> pilVehicleLists;
std::vector<PacketFile*> pilPaks;
std::vector<int32_t> pilLog;
int32_t pilBlockCounter = 0;
LogWarrior* pilWarriorLimbo = nullptr;
LogMechList pilMechList;
std::vector<LogMech*> pilMechs;

LogInvBlock* pilBlock(size_t originalSize) {
  auto* block = static_cast<LogInvBlock*>(heapObjectNew(logisticsHeap, sizeof(PilotInventoryBlock), uint32_t(originalSize)));
  block->index = pilBlockCounter++;
  static_cast<PilotInventoryBlock*>(block)->mech = nullptr;
  return block;
}
LogInvBlock* pilNewPilotBlock(LogWarrior* w) {
  pilLog.push_back(1), pilLog.push_back(w->id);
  return pilBlock(0x4d8);
}
LogInvBlock* pilNewInventoryBlock(LogVehicle* v) {
  pilLog.push_back(2), pilLog.push_back(v->nameIndex);
  return pilBlock(0x4d4);
}
void* pilNewRepairBlock(LogVehicle* v) {
  pilLog.push_back(3), pilLog.push_back(v->nameIndex);
  return heapObjectNew(logisticsHeap, 16, 0x4e0);
}
void pilDestroyBlock(void* block) {
  pilLog.push_back(100);
  heapObjectDelete(logisticsHeap, block);
}

LogWarrior* warriorAt(LogWarriorList* list, int32_t index) {
  LogWarrior* w = list->head;
  for (; index > 0 && w != nullptr; --index) w = w->next;
  return w;
}
LogVehicle* vehicleAt(LogVehicleList* list, int32_t index) {
  LogVehicle* v = list->head;
  for (; index > 0 && v != nullptr; --index) v = v->next;
  return v;
}

void dumpWarrior(LogWarrior* w, std::vector<int32_t>& v) {
  for (int32_t i = 0; i < 12; ++i) v.push_back(uint8_t(w->fileName[i]));
  v.push_back(w->size), v.push_back(w->id);
  for (const char* text : {w->name, w->callsign, w->picture, w->video, w->audio, w->brain, w->description}) {
    if (text == nullptr) {
      v.push_back(-7);
    } else {
      putText(v, text, 0x400);
    }
  }
  for (int32_t x : {w->paintScheme, w->rank, w->nameIndex, w->descIndex, w->field44}) v.push_back(x);
  for (int32_t i = 0; i < 4; ++i) v.push_back(w->personality[i]);
  for (int32_t i = 0; i < 12; ++i) v.push_back(w->skills[i]);
  for (int32_t i = 0; i < 4; ++i) v.push_back(bitsOf(w->skillPoints[i]));
  for (int32_t x : {int32_t(w->mechClass), int32_t(w->mechType), int32_t(w->weaponClass), int32_t(w->weaponTypes[0]),
                    int32_t(w->weaponTypes[1]), bitsOf(w->wounds), bitsOf(w->health), w->status, w->field7c, w->field80,
                    w->field84, int32_t(w->field88), w->assigned, w->deployed, w->sold, w->notMineYet, w->ejected})
    v.push_back(x);
  putPtr(v, w->block);
  if (w->block != nullptr) v.push_back(w->block->index);
}

void dumpVehicle(LogVehicle* x, std::vector<int32_t>& v) {
  v.push_back(x->two);
  for (int32_t i = 0; i < 9; ++i) v.push_back(uint8_t(x->fileName[i]));
  for (const char* text : {x->name, x->icon, x->description}) {
    if (text == nullptr) {
      v.push_back(-7);
    } else {
      putText(v, text, 0x400);
    }
  }
  for (int32_t y : {x->nameIndex, x->size, bitsOf(x->curTonnage), int32_t(x->status), int32_t(x->chassis), x->descIndex,
                    bitsOf(x->engineTonnage), int32_t(x->engineRating), int32_t(x->armorType), bitsOf(x->armorTonnage),
                    int32_t(x->numOther), int32_t(x->numWeapons), int32_t(x->numAmmo), int32_t(x->field68), x->assigned,
                    x->deployed, x->required, x->field80, x->field84})
    v.push_back(y);
  putText(v, x->crew, 9);
  v.push_back(x->maxMoveSpeed);
  for (int32_t i = 0; i < 5; ++i) v.push_back(x->internalStructure[i]);
  for (int32_t i = 0; i < 5; ++i) v.push_back(x->maxArmor[i]);
  for (int32_t i = 0; i < 5; ++i) v.push_back(x->curArmor[i]);
  v.push_back(x->cost), v.push_back(x->baseCost);
  putPtr(v, x->briefingBox), putPtr(v, x->repairBlock), putPtr(v, x->block), putPtr(v, x->field0c8);
  if (x->block != nullptr) v.push_back(x->block->index);
  putPtr(v, x->inventory);
  if (x->inventory != nullptr) dumpList(x->inventory, v);
}
}  // namespace

// The components' resource points; the file names of the packet files; the mechs' pilots (reorder's).
PROBE void probe_pil_mech_count(int32_t n) { pilMechList.count = n; }

PROBE void probe_pil_setup(int32_t n, const int32_t* rp, const char* pak, int32_t mechCount, const int32_t* pilots) {
  for (int32_t i = 0; i < n; ++i) invMasters[size_t(i)].resourcePoints = rp[i];
  std::strcpy(objectPakName, pak);
  std::strcpy(profilePath, "");
  std::strcpy(warriorPath, "");
  logFields.warriorIdCounter = 0;
  pilBlockCounter = 0;
  pilLog.clear();
  pilWarriorLimbo = nullptr;
  for (auto* m : pilMechs) delete m;
  pilMechs.clear();
  pilMechList = LogMechList();
  LogMech* tail = nullptr;
  for (int32_t i = 0; i < mechCount; ++i) {
    auto* m = new LogMech();
    std::memset(static_cast<void*>(m), 0, sizeof *m);
    m->pilot = pilots[i];
    (tail != nullptr ? tail->next : pilMechList.head) = m;
    tail = m;
    ++pilMechList.count;
    pilMechs.push_back(m);
  }
  logFields.mechsA = &pilMechList;
  logWarriorHooks.newPilotBlock = pilNewPilotBlock;
  logWarriorHooks.destroyBlock = pilDestroyBlock;
  logVehicleHooks.newInventoryBlock = pilNewInventoryBlock;
  logVehicleHooks.newRepairBlock = pilNewRepairBlock;
  logVehicleHooks.destroyBlock = pilDestroyBlock;
}

PROBE int32_t probe_pil_new_list(int32_t kind) {
  if (kind == 0) {
    pilWarriorLists.push_back(new LogWarriorList);
    return int32_t(pilWarriorLists.size()) - 1;
  }
  pilVehicleLists.push_back(new LogVehicleList);
  return int32_t(pilVehicleLists.size()) - 1;
}

PROBE int32_t probe_pil_open_pak(const char* name) {
  auto* pak = new PacketFile;
  if (pak->open(name, FileMode::READ, 0x32) != 0) return -1;
  pilPaks.push_back(pak);
  return int32_t(pilPaks.size()) - 1;
}

PROBE void probe_pil_clear() {
  for (auto* p : pilPaks) {
    p->close();
    delete p;
  }
  pilPaks.clear();
  pilWarriorLists.clear();
  pilVehicleLists.clear();
}

PROBE int32_t probe_pil_dump(int32_t kind, int32_t h, int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  if (kind == 0) {
    LogWarriorList* list = pilWarriorLists[size_t(h)];
    v.push_back(list->count);
    for (LogWarrior* w = list->head; w != nullptr && v.size() < 300000; w = w->next) dumpWarrior(w, v);
  } else {
    LogVehicleList* list = pilVehicleLists[size_t(h)];
    v.push_back(list->count);
    for (LogVehicle* x = list->head; x != nullptr && v.size() < 300000; x = x->next) dumpVehicle(x, v);
  }
  v.push_back(-98);
  for (LogMech* m : pilMechs) v.push_back(m->pilot);
  v.push_back(-99);
  for (int32_t x : pilLog) v.push_back(x);
  if (int32_t(v.size()) > room) return -int32_t(v.size());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// The calls on a warrior list (see the test). `io` takes a name in and a string out.
PROBE int32_t probe_pil_warrior_op(int32_t h, int32_t op, int32_t a, int32_t b, int32_t c, char* io) {
  LogWarriorList* list = pilWarriorLists[size_t(h)];
  LogWarrior* w = warriorAt(list, a);
  switch (op) {
    case 0: return list->addWarrior(io, b);
    case 1: return list->addWarrior(pilPaks[size_t(c)], a, b);
    case 2: return list->replaceWarrior(pilPaks[size_t(c)], a);
    case 3: return pilWarriorLimbo != nullptr ? list->addWarrior(pilWarriorLimbo, a) : -5;
    case 4: return list->extractWarrior(a, pilWarriorLimbo);
    case 5: list->heal(a); return 0;
    case 6: return list->removeWarriorAtIndex(a);
    case 7: return list->removeWarrior(uint8_t(a));
    case 8: return list->getWarriorCount();
    case 9: return list->getWarriorSize(uint32_t(a));
    case 10: return list->getWarriorProfile(uint32_t(a), io);
    case 11: return list->getWarriorBrain(uint32_t(a), io);
    case 12: return list->getID(a);
    case 14: return list->saveWarriorText(io, a);
    case 15: {
      LogWarrior* found = nullptr;
      return list->getWarriorInfo(a, found) != 0 ? -1 : list->getWarriorIndex(found);
    }
    case 16: return list->getWarriorIndex(w);
    case 17: return list->exists(io);
    case 18: list->setDeployed(a, b); return 0;
    case 19: list->reorder(); return 0;
    case 20: list->destroy(); return 0;
    case 21: return w != nullptr ? (w->loadDescription(b), 0) : -9;
    case 22: {
      if (w == nullptr) return -9;
      w->skills[0] = int8_t(b), w->skills[1] = int8_t(c), w->skills[2] = int8_t(b + c), w->skills[3] = int8_t(b - c);
      w->calcRank();
      return w->rank;
    }
    case 23: {
      if (w == nullptr) return -9;
      switch (b) {
        case 0x34: w->rank = c; break;
        case 0x8c: w->assigned = c; break;
        case 0x94: w->sold = c; break;
        case 0x78: w->status = c; break;
        case 0x70: w->wounds = float(c); break;
        case 0x14: if (c != 0) return -8; w->name = nullptr; break;  // deleteWarrior's null tests (0x006ea690)
        case 0x1c: if (c != 0) return -8; w->callsign = nullptr; break;
        case 0x20: if (c != 0) return -8; w->picture = nullptr; break;
        case 0x24: if (c != 0) return -8; w->video = nullptr; break;
        case 0x28: if (c != 0) return -8; w->audio = nullptr; break;
        case 0x2c: if (c != 0) return -8; w->brain = nullptr; break;
        case 0x40: if (c != 0) return -8; w->description = nullptr; break;
        case 0x128: if (c != 0) return -8; w->block = nullptr; break;
        default: return -8;
      }
      return 0;
    }
    default: return -1000;
  }
}

// The calls on a vehicle list.
PROBE int32_t probe_pil_vehicle_op(int32_t h, int32_t op, int32_t a, int32_t b, int32_t c, int32_t d, char* io) {
  LogVehicleList* list = pilVehicleLists[size_t(h)];
  LogVehicle* x = vehicleAt(list, a);
  switch (op) {
    case 0: return list->addVehicle(io, a, b, c) != nullptr;
    case 1: return list->addVehicle(pilPaks[size_t(d)], a) != nullptr;
    case 2: return list->removeVehicle(uint8_t(a));
    case 3: return list->removeVehicle(x);
    case 4: {
      LogVehicle* found = nullptr;
      return list->getVehicleInfo(a, found) != 0 ? -1 : list->getVehicleIndex(found);
    }
    case 5: return list->getVehicleCount();
    case 6: return list->getVehicleIndex(x);
    case 7: return list->getVehicleSize(uint32_t(a));
    case 8: return list->saveVehicleText(io, a);
    case 9: return x != nullptr ? (x->calcVehicleCost(), x->cost) : -9;
    case 10: return x != nullptr ? (x->loadDescription(b), 0) : -9;
    case 11: list->destroy(); return 0;
    case 12: delete list; return 0;
    case 13: return x != nullptr ? (x->curTonnage = float(b), 0) : -9;
    case 14: return list->replaceVehicle(nullptr, 0);
    case 15: return x != nullptr ? (x->baseCost = b, 0) : -9;
    case 19:
      if (x == nullptr) return -9;
      if (x->inventory != nullptr) x->inventory->count = 0;
      return 0;
    case 18: {
      std::vector<uint8_t> buffer(4096, 0);
      const int32_t result = list->getBinaryData(uint32_t(a), buffer.data());
      uint32_t hash = 0x811c9dc5;
      for (uint8_t byte : buffer) hash = (hash ^ byte) * 0x01000193;
      return int32_t((uint32_t(result) & 0xff) ^ hash);
    }
    case 17:
      if (x == nullptr) return -9;
      switch (b) {
        case 0x18: x->name = nullptr; break;  // deleteVehicle's null tests (0x006fc400)
        case 0x28: x->icon = nullptr; break;
        case 0x44: x->description = nullptr; break;
        case 0x8c: x->inventory = nullptr; break;
        case 0x90: x->briefingBox = nullptr; break;
        case 0xc0: x->repairBlock = nullptr; break;
        case 0xc4: x->block = nullptr; break;
        default: return -8;
      }
      return 0;
    case 16: {
      FitIniFile file;
      if (file.open(io, FileMode::READ, 0x32) != 0) return -1;
      const int32_t made = list->addVehicle(&file, a, b, c) != nullptr;
      file.close();
      return made;
    }
    default: return -1000;
  }
}

// L9: the force written into the next mission (tests/differential/test_logistics_bridge.py, MC1-237).
#include <deque>
#include <string>
namespace {
std::vector<PurMechRow> brMechs;
std::vector<PurVehicleRow> brVehicles;
std::vector<PurPilotRow> brPilots;
std::deque<std::string> brText;

int32_t brMechCount() { return int32_t(brMechs.size()); }
void brMechInfo(int32_t i, PurMechRow* row) { *row = brMechs[size_t(i)]; }
int32_t brVehicleCount() { return int32_t(brVehicles.size()); }
void brVehicleInfo(int32_t i, PurVehicleRow* row) { *row = brVehicles[size_t(i)]; }
int32_t brPilotCount() { return int32_t(brPilots.size()); }
void brPilotInfo(int32_t i, PurPilotRow* row) { *row = brPilots[size_t(i)]; }
const char* brKeep(const char* text) {
  brText.emplace_back(text);
  return brText.back().c_str();
}
template <typename Node>
Node* brNodeAt(Node* head, int32_t index) {
  for (; 0 < index && head != nullptr; --index) head = head->next;
  return head;
}
}  // namespace

// The purchase lists' rows: three mech files and amounts each, a vehicle's, a pilot's (64-byte name slots).
PROBE void probe_br_rows(int32_t nm, const int32_t* mechAvail, const char* mechFiles, int32_t nv, const int32_t* vAvail,
                         const char* vFiles, int32_t np, const char* pFiles, const int32_t* pDesc, const int32_t* pStatus) {
  brMechs.clear(), brVehicles.clear(), brPilots.clear(), brText.clear();
  for (int32_t i = 0; i < nm; ++i) {
    PurMechRow row = {};
    for (int32_t k = 0; k < 3; ++k) row.available[k] = mechAvail[i * 3 + k], row.file[k] = brKeep(mechFiles + (i * 3 + k) * 64);
    brMechs.push_back(row);
  }
  for (int32_t i = 0; i < nv; ++i) brVehicles.push_back({brKeep(vFiles + i * 64), vAvail[i]});
  for (int32_t i = 0; i < np; ++i) brPilots.push_back({brKeep(pFiles + i * 64), pDesc[i], pStatus[i]});
}

// The six lists (warriors A and B, mechs A and B, vehicles A and B), the inventory and the purchase components, the
// purchase file's name, CurPlanet and the resource points; the writers are the port's own (no stand-ins).
PROBE void probe_br_bind(int32_t wa, int32_t wb, int32_t ma, int32_t mb, int32_t va, int32_t vb, int32_t inv, int32_t comp,
                         const char* purchaseFile, int32_t planet, int32_t points) {
  logFields.warriorsA = pilWarriorLists[size_t(wa)];
  logFields.warriorsB = pilWarriorLists[size_t(wb)];
  logFields.mechsA = mechLists[size_t(ma)];
  logFields.mechsB = mechLists[size_t(mb)];
  logFields.vehiclesA = pilVehicleLists[size_t(va)];
  logFields.vehiclesB = pilVehicleLists[size_t(vb)];
  logFields.inventory = invLists[size_t(inv)];
  logFields.purchaseComponents = invLists[size_t(comp)];
  std::strncpy(logFields.purchaseFile, purchaseFile, sizeof logFields.purchaseFile - 1);
  logBridgeHooks.mechCount = brMechCount, logBridgeHooks.mechInfo = brMechInfo;
  logBridgeHooks.vehicleCount = brVehicleCount, logBridgeHooks.vehicleInfo = brVehicleInfo;
  logBridgeHooks.pilotCount = brPilotCount, logBridgeHooks.pilotInfo = brPilotInfo;
  events.CurPlanet = planet;
  ResourcePoints = points;
}

// op 0 the starting FIT (flag: skipDeployed), 1 a mech's profile (list h of mechs, node index; flag: required), 2 a
// vehicle's (list h), 3 a pilot's, 4 the save (logisticsSaveGame).
PROBE int32_t probe_br_write(int32_t op, const char* name, int32_t h, int32_t index, int32_t flag) {
  MissionLogisticsBridge bridge;
  switch (op) {
    case 0: return bridge.logisticsStartingFitWriter(name, flag);
    case 1: return bridge.logisticsMechProfileWriter(name, brNodeAt(mechLists[size_t(h)]->head, index), flag);
    case 2: return bridge.logisticsVehicleProfileWriter(name, brNodeAt(pilVehicleLists[size_t(h)]->head, index), flag);
    case 3: return bridge.logisticsWarriorProfileWriter(name, brNodeAt(pilWarriorLists[size_t(h)]->head, index));
    case 4: return bridge.logisticsSaveGame(name);
    default: return -1000;
  }
}

PROBE void probe_br_save_state(int32_t missionNumber, int32_t scenarioBits, int32_t logisticsBits) {
  logFields.missionNumber = missionNumber;
  std::memcpy(&totalScenarioTime, &scenarioBits, 4);
  std::memcpy(&totalLogisticsTime, &logisticsBits, 4);
}

// kind 0 a pilot (field 0 assigned, 1 sold, 2 health (the float's bits), 3 descIndex), 1 a vehicle (0 assigned,
// 1 deployed, 2 the +0x80 flag), 2 a mech (0 assigned, 1 deployed, 2 notMineYet, 3 pilot).
PROBE void probe_br_poke(int32_t kind, int32_t h, int32_t index, int32_t field, int32_t value) {
  if (kind == 0) {
    LogWarrior* w = brNodeAt(pilWarriorLists[size_t(h)]->head, index);
    if (field == 0) w->assigned = value;
    if (field == 1) w->sold = value;
    if (field == 2) std::memcpy(&w->health, &value, 4);
    if (field == 3) w->descIndex = value;
  } else if (kind == 1) {
    LogVehicle* v = brNodeAt(pilVehicleLists[size_t(h)]->head, index);
    if (field == 0) v->assigned = value;
    if (field == 1) v->deployed = value;
    if (field == 2) v->field80 = value;
  } else {
    LogMech* m = brNodeAt(mechLists[size_t(h)]->head, index);
    if (field == 0) m->assigned = value;
    if (field == 1) m->deployed = value;
    if (field == 2) m->notMineYet = value;
    if (field == 3) m->pilot = value;
  }
}


// L14: the inventory (0) or the purchase components (1) loadCampaign made, as the lists are dumped.
PROBE int32_t probe_c14_inv(int32_t which, int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  InventoryList* list = which == 0 ? logFields.inventory : logFields.purchaseComponents;
  if (list == nullptr) v.push_back(-99);
  else dumpList(list, v);
  if (int32_t(v.size()) > room) return -int32_t(v.size());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// L14: the blocks addMech makes with `blocks` set, as stand-ins (the same heap blocks the original's lObject::operator new makes).
PROBE void probe_c14_blocks() {
  logMechHooks.newRepairBlock = [](LogMech*) -> void* {
    void* block = heapObjectNew(logisticsHeap, 0x584, 0x584);
    std::memset(block, 0, 0x584);
    return block;
  };
  logMechHooks.newInventoryBlock = [](LogMech*) -> LogInvBlock* { return pilBlock(0x4cc); };
  // (no log of the destroys: the original's destructor stand-in cannot tell a block's from the briefing boxes' children's)
  auto destroy = [](void* block) { heapObjectDelete(logisticsHeap, block); };
  logMechHooks.destroyBlock = destroy;
  logWarriorHooks.destroyBlock = destroy;
  logVehicleHooks.destroyBlock = destroy;
  logVehicleHooks.newRepairBlock = [](LogVehicle* v) -> void* {
    pilLog.push_back(3), pilLog.push_back(v->nameIndex);
    void* block = heapObjectNew(logisticsHeap, 0x4e0, 0x4e0);
    std::memset(block, 0, 0x4e0);
    return block;
  };
}

// Logistics::prepareScenario's first half (tests/differential/test_logistics_scenario.py, MC1-243): the sections one at
// a time on a ScenarioPrep of the probe's, on the lists probe_br_bind binds.
namespace {
ScenarioPrep* psPrep = nullptr;
std::vector<std::string> psSaved;
}  // namespace
PROBE void probe_ps_paths(const char* mission, const char* name) {
  std::strncpy(missionPath, mission, sizeof missionPath - 1);
  std::strncpy(::missionName, name, sizeof ::missionName - 1);
}
// The 12 slots' mech and vehicle indexes (-1: none), the mission number, Solo, and the multiplayer flag.
PROBE void probe_ps_setup(const int32_t* deployed, int32_t missionNumber, int32_t solo, int32_t required, int32_t planet) {
  for (int32_t i = 0; i < 12; ++i) {
    logFields.deployedMech[i][0] = deployed[2 * i];
    logFields.deployedMech[i][1] = deployed[2 * i + 1];
  }
  logFields.missionNumber = missionNumber;
  logFields.requiredAssigned = required;
  Solo = solo;
  events.CurPlanet = planet;
  psSaved.clear();
  campaignHooks.saveCampaign = [](const char* text) { psSaved.emplace_back(text); };
}
// Section 0 begins a new ScenarioPrep (and returns 1 for a multiplayer game); 1 the forces, 2 the files, 3 the blocks, 4
// the parts, 5 the objectives, 6 the teams.
PROBE int32_t probe_ps_run(int32_t section, const char* name, const char* bridge) {
  Logistics log;
  switch (section) {
    case 0:
      delete psPrep;
      psPrep = new ScenarioPrep;
      return log.prepareScenarioBegin(*psPrep);
    case 1: log.prepareScenarioForces(*psPrep); break;
    case 2: log.prepareScenarioFiles(*psPrep, name, bridge); break;
    case 3: log.prepareScenarioBlocks(*psPrep); break;
    case 4: log.prepareScenarioParts(*psPrep); break;
    case 5: log.prepareScenarioObjectives(*psPrep); break;
    case 6: log.prepareScenarioTeams(*psPrep); break;
    case 7: log.prepareScenarioInactive(*psPrep); break;
    case 8: log.prepareScenarioLance(*psPrep); break;
    case 9: log.prepareScenarioWarriors(*psPrep); break;
    case 10: log.prepareScenarioPartsOut(*psPrep); break;
    case 11: log.prepareScenarioHeads(*psPrep); break;
    case 12: log.prepareScenarioGroups(*psPrep); break;
    case 13: log.prepareScenarioTrains(*psPrep); break;
    case 14: return log.prepareScenarioEnd(*psPrep);
    default: break;
  }
  return 0;
}
// The drop zones' positions (+0x270, six floats' bits).
PROBE void probe_ps_positions(const int32_t* bits) {
  for (int32_t i = 0; i < 4; ++i) std::memcpy(&logFields.deploySlot[12 + i], &bits[i], 4);
  for (int32_t i = 0; i < 2; ++i) std::memcpy(&logFields.mpPositionTail[i], &bits[4 + i], 4);
}
// The slots' drop offsets (+0x300, 12 slots of three floats' bits).
PROBE void probe_ps_offsets(const int32_t* bits) {
  for (int32_t i = 0; i < 12; ++i)
    for (int32_t k = 0; k < 3; ++k) std::memcpy(&logFields.dropOffset[i][k], &bits[3 * i + k], 4);
}
// The blocks addMech makes with `blocks` set, as stand-ins (the mechs test runs with none).
PROBE void probe_ps_hooks() {
  briefingBoxHooks.setInventory = [](void*, ScrollPane*) {};  // BriefingBox::init's call 0x0071c8b0, stubbed to nothing on the original's side
  logMechHooks.newRepairBlock = [](LogMech*) -> void* {
    void* block = heapObjectNew(logisticsHeap, 0x584, 0x584);
    std::memset(block, 0, 0x584);
    return block;
  };
  logMechHooks.newInventoryBlock = [](LogMech*) -> LogInvBlock* { return pilBlock(0x4cc); };
}
// The second half's locals: inactiveParts, inactiveMechs, inactiveVehicles, openLance, writeWarrior, writePart, writtenParts,
// firstLance, the four part numbers and flags, then the mech and vehicle positions (4 each, 3 floats' bits), then the 24
// deployed indexes.
PROBE void probe_ps_state2(int32_t* out) {
  int32_t k = 0;
  out[k++] = int32_t(psPrep->inactiveParts), out[k++] = int32_t(psPrep->inactiveMechs), out[k++] = int32_t(psPrep->inactiveVehicles);
  out[k++] = psPrep->openLance, out[k++] = int32_t(psPrep->writeWarrior), out[k++] = int32_t(psPrep->writePart);
  out[k++] = int32_t(psPrep->writtenParts), out[k++] = psPrep->firstLance;
  for (int32_t i = 0; i < 4; ++i) out[k++] = psPrep->inactivePart[i];
  for (int32_t i = 0; i < 4; ++i) out[k++] = psPrep->inactiveIsMech[i];
  for (int32_t i = 0; i < 4; ++i) std::memcpy(&out[k], psPrep->mechPos[i], 12), k += 3;
  for (int32_t i = 0; i < 4; ++i) std::memcpy(&out[k], psPrep->vehPos[i], 12), k += 3;
  for (int32_t i = 0; i < 12; ++i) out[k++] = logFields.deployedMech[i][0], out[k++] = logFields.deployedMech[i][1];
}
// Every open output stream flushed (the port's files are stdio's).
PROBE void probe_ps_flush() { std::fflush(nullptr); }
// Closes the files and drops the ScenarioPrep.
PROBE void probe_ps_end() {
  if (psPrep == nullptr) return;
  if (psPrep->in != nullptr) {
    psPrep->in->close();
    delete psPrep->in;
  }
  if (psPrep->out != nullptr) {
    psPrep->out->close();
    delete psPrep->out;
  }
  delete psPrep;
  psPrep = nullptr;
}
// savedForces, nextWarrior, nextPart, operation, missionNumber, LastLogisticsMissionState, v8, v14, f1c's bits, u78, c4c,
// the first 64 of partOf; the string buffer in `text`.
PROBE void probe_ps_state(int32_t* out, char* text) {
  int32_t k = 0;
  out[k++] = int32_t(psPrep->savedForces), out[k++] = int32_t(psPrep->nextWarrior), out[k++] = int32_t(psPrep->nextPart);
  out[k++] = psPrep->operation, out[k++] = psPrep->missionNumber, out[k++] = LastLogisticsMissionState;
  out[k++] = int32_t(psPrep->v8), out[k++] = psPrep->v14;
  std::memcpy(&out[k++], &psPrep->f1c, 4);
  out[k++] = psPrep->u78, out[k++] = psPrep->c4c;
  for (int32_t i = 0; i < 64; ++i) out[k++] = psPrep->partOf[i];
  std::strncpy(text, psPrep->buf, 255);
  text[255] = 0;
}
// The text saveCampaign was given the k-th time since probe_ps_setup; its length, or -1.
PROBE int32_t probe_ps_saved(int32_t k, char* text, int32_t size) {
  if (k < 0 || size_t(k) >= psSaved.size()) return -1;
  std::snprintf(text, size_t(size), "%s", psSaved[size_t(k)].c_str());
  return int32_t(psSaved[size_t(k)].size());
}

// MC1-245's (test_logistics_init.py): Logistics::init section by section, and a dump of what it builds.
#include <typeinfo>

#include "Object/warrior.h"
#include "Sound/soundsys.h"

#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loginit.h"
#include "logistics/ticker.h"

namespace {
InitPrep* liPrep = nullptr;
UserHeap* liHeap = nullptr;
int32_t liNameMode = 0;
template <int N>
void liHandler(aObject*, aEvent*) {}
using LiHandler = void (*)(aObject*, aEvent*);
const LiHandler liHandlers[14] = {liHandler<1>, liHandler<2>, liHandler<3>,  liHandler<4>,  liHandler<5>,  liHandler<6>,  liHandler<7>,
                                  liHandler<8>, liHandler<9>, liHandler<10>, liHandler<11>, liHandler<12>, liHandler<13>, liHandler<14>};

struct LiSession : lObject {
  int32_t init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char*) override {
    return lObject::init(atX, atY, w, h, nullptr, nullptr);
  }
  using lObject::init;
};

bool liRealNet = false;  // probe_nm_real: the network screens' own event routines (MC1-288) in place of the stand-ins

int32_t liHandlerId(LiHandler fn) {
  if (fn == nullptr) return 0;
  const LiHandler real[] = {LanScreenHandleEvent, PlayerListHandleEvent, ModemScreenHandleEvent, ModemListHandleEvent,
                            SerialScreenHandleEvent, ComPortTextHandleEvent, ReadyRoomPlayerListHandleEvent};
  for (int32_t k = 0; k < 7; ++k)
    if (fn == real[k]) return k + 1;
  if (fn == ImageHandleEvent) return 10;
  if (fn == LoadSaveScreenHandleEvent) return 8;
  if (fn == PrefScreenHandleEvent) return 9;
  if (fn == SlideScreenBrightness) return 11;
  if (fn == SlideMusicVolume) return 12;
  if (fn == SlideRadioVolume) return 13;
  if (fn == SlideFXVolume) return 14;
  for (int32_t k = 0; k < 14; ++k)
    if (fn == liHandlers[k]) return k + 1;
  if (fn == lToolButtonEventHandler) return 15;
  return -1;
}

int32_t liKind(aObject* p) {
  if (p == nullptr) return 0;
  const std::type_info& t = typeid(*p);
  if (t == typeid(MCSplashScreen)) return 2;
  if (t == typeid(LogChatWindow)) return 3;
  if (t == typeid(Ticker)) return 4;
  if (t == typeid(PurchaseDlg)) return 5;
  if (t == typeid(ReusableDialog)) return 6;
  if (t == typeid(RefitDialog)) return 7;
  if (t == typeid(BriefingScreen)) return 8;
  if (t == typeid(lButton) || t == typeid(lToolButton)) return 9;
  if (t == typeid(lTextObject)) return 10;
  if (t == typeid(lScrollTextObject)) return 11;
  return 12;
}

int32_t liHash(const uint8_t* b, size_t n) {
  int32_t h = 0;
  for (size_t k = 0; k < n; ++k) h = (h + int32_t(k + 1) * b[k]) & 0x7fffffff;
  return h;
}

void liText(std::vector<int32_t>& v, const char* s, size_t limit) {
  if (s == nullptr) {
    v.push_back(-1);
    return;
  }
  for (size_t k = 0; k < limit && s[k] != 0; ++k) v.push_back(uint8_t(s[k]));
  v.push_back(-2);
}

void liPort(std::vector<int32_t>& v, lPort* p) {
  if (p == nullptr) {
    v.push_back(-9);
    return;
  }
  v.push_back(p->width());
  v.push_back(p->height());
  WINDOW* w = p->bitmap();
  v.push_back(w != nullptr && w->buffer != nullptr ? liHash(w->buffer, size_t(w->x_max + 1) * size_t(w->y_max + 1)) : -1);
}

void liObject(std::vector<int32_t>& v, aObject* p) {
  v.push_back(liKind(p));
  if (p == nullptr) return;
  v.push_back(liHandlerId(p->eventRoutine));
  v.push_back(p->backColor());
}

void liElement(std::vector<int32_t>& v, aObject* e) {
  liObject(v, e);
  switch (liKind(e)) {
    case 9: v.push_back(static_cast<lButton*>(e)->disabled); break;
    case 10: {
      auto* t = static_cast<lTextObject*>(e);
      v.push_back(t->bufferSize);
      v.push_back(t->font == guiFonts.medWhiteFont ? 1 : 0);
      v.push_back(t->type);
      liText(v, t->buffer, 80);
      break;
    }
    case 11: {
      auto* t = static_cast<lScrollTextObject*>(e);
      v.push_back(t->fontSize);
      v.push_back(t->highlightColor[0]);
      v.push_back(t->highlightLine[0]);
      break;
    }
    default: break;
  }
}

void liScreen(std::vector<int32_t>& v, aObject* s) {
  liObject(v, s);
  if (s == nullptr || liKind(s) != 2) return;
  auto* g = static_cast<MCSplashScreen*>(s);
  v.push_back(g->numElements);
  for (int32_t k = 0; k < g->numElements && g->elements != nullptr; ++k) liElement(v, g->elements[k]);
}
}  // namespace

PROBE void probe_li_setup(UserHeap* heap, int32_t demo, int32_t nameMode, const char* art, const char* objects,
                          const char* missions, const char* save, int32_t lobby, int32_t player, int32_t turn) {
  liHeap = heap;
  liNameMode = nameMode;
  InDemo = demo;
  std::snprintf(artPath, sizeof artPath, "%s", art);
  std::snprintf(objectPath, sizeof objectPath, "%s", objects);
  std::snprintf(missionPath, sizeof missionPath, "%s", missions);
  std::snprintf(savePath, sizeof savePath, "%s", save);
  logFields = LogisticsFields();
  EmptyFile = nullptr;
  launchedFromLobby = lobby;
  events.MPlayer = player != 0 ? static_cast<void*>(&liNameMode) : nullptr;
  events.turn = turn;
  logInitHooks = LogInitHooks();
  if (nameMode == 1)
    logInitHooks.registryPlayerName = [](char* name, uint32_t*) {
      std::strcpy(name, "Pilot");
      return 0;
    };
  logInitHooks.makeHeap = []() { return liHeap; };
  logInitHooks.newRepairScreen = []() -> aObject* { return ::new (heapObjectNew(logisticsHeap, sizeof(lObject), 0x4d4)) lObject; };
  logInitHooks.newPurchaseScreen = []() -> aObject* { return ::new (heapObjectNew(logisticsHeap, sizeof(lObject), 0x4ec)) lObject; };
  logInitHooks.newSessionScreen = []() -> aObject* { return ::new (heapObjectNew(logisticsHeap, sizeof(LiSession), 0x554)) LiSession; };
  logInitHooks.lanScreen = liHandlers[0];
  logInitHooks.playerList = liHandlers[1];
  logInitHooks.modemScreen = liHandlers[2];
  logInitHooks.modemList = liHandlers[3];
  logInitHooks.serialScreen = liHandlers[4];
  logInitHooks.comPortText = liHandlers[5];
  logInitHooks.readyRoomPlayerList = liHandlers[6];
  logInitHooks.loadSaveScreen = liHandlers[7];
  logInitHooks.prefScreen = liHandlers[8];
  splashHooks.imageEvent = liHandlers[9];
  for (int32_t k = 0; k < 4; ++k) splashHooks.slideEvent[k] = liHandlers[10 + k];
  if (liRealNet) {
    logInitHooks.lanScreen = LanScreenHandleEvent;
    logInitHooks.playerList = PlayerListHandleEvent;
    logInitHooks.modemScreen = ModemScreenHandleEvent;
    logInitHooks.modemList = ModemListHandleEvent;
    logInitHooks.serialScreen = SerialScreenHandleEvent;
    logInitHooks.comPortText = ComPortTextHandleEvent;
    logInitHooks.readyRoomPlayerList = ReadyRoomPlayerListHandleEvent;
    splashHooks.imageEvent = ImageHandleEvent;
    logInitHooks.loadSaveScreen = LoadSaveScreenHandleEvent;
    logInitHooks.prefScreen = PrefScreenHandleEvent;
    splashHooks.slideEvent[0] = SlideScreenBrightness;
    splashHooks.slideEvent[1] = SlideMusicVolume;
    splashHooks.slideEvent[2] = SlideRadioVolume;
    splashHooks.slideEvent[3] = SlideFXVolume;
  }
  delete liPrep;
  liPrep = new InitPrep;
}

PROBE void probe_li_preset_empty(const char* text) {  // EmptyFile already set when init starts (0x006edce6)
  static char kept[16];
  std::snprintf(kept, sizeof kept, "%s", text);
  EmptyFile = kept;
}

PROBE void probe_nm_real(int32_t on) { liRealNet = on != 0; }

// Section 0 to 14, as Logistics::init runs them.
PROBE void probe_li_run(int32_t section) {
  Logistics log;
  InitPrep& p = *liPrep;
  switch (section) {
    case -1: log.init(); break;
    case 0: log.initBegin(p); break;
    case 1: log.initLists(p); break;
    case 2: log.initArt(p); break;
    case 3: log.initScreens(p); break;
    case 4: log.initMainScreen(p); break;
    case 5: log.initLan(p); break;
    case 6: log.initModem(p); break;
    case 7: log.initSerial(p); break;
    case 8: log.initFileScreens(p); break;
    case 9: log.initFiles(p); break;
    case 10: log.initInventory(p); break;
    case 11: log.initShapes(p); break;
    case 12: log.initTables(p); break;
    case 13: log.initPictures(p); break;
    default: log.initGameSys(p); break;
  }
}

PROBE int32_t probe_li_dump(int32_t* out) {
  std::vector<int32_t> v;
  LogisticsFields& f = logFields;
  for (int32_t x : {f.field008, f.missionNumber, f.warriorIdCounter, f.noTonnageLimit, f.movieRequested, f.requiredAssigned,
                    int32_t(f.field18f8 != nullptr), int32_t(f.defaultPlanningTime), int32_t(f.planningTime), int32_t(f.mpWarriors != nullptr), f.field238,
                    f.screenState, f.idCount, f.inventoryMode, ResourcePoints, numReadyRoomTimerTicks})
    v.push_back(x);
  v.push_back(f.networkWindow != nullptr ? 1 : 0);
  v.push_back(f.dragIcon != nullptr ? 1 : 0);
  for (int32_t k = 0; k < 12; ++k) {
    v.push_back(f.deployedMech[k][0]);
    v.push_back(f.deployedMech[k][1]);
    for (int32_t i = 0; i < 3; ++i) {
      int32_t bits;
      std::memcpy(&bits, &f.dropOffset[k][i], 4);
      v.push_back(bits);
    }
    v.push_back(f.deploySlot[k]);
    v.push_back(f.mpLists[k] != nullptr);
  }
  for (int32_t k = 0; k < 6; ++k) v.push_back(f.chatColor[k]);
  for (int32_t k = 0; k < 6; ++k) v.push_back(multiPlayerColors[k]);
  for (float x : {MaxPilotSkill, MinPilotSkill}) {
    int32_t bits;
    std::memcpy(&bits, &x, 4);
    v.push_back(bits);
  }
  for (int32_t k = 0; k < 4; ++k) {
    int32_t a, b;
    std::memcpy(&a, &SkillWeightings[k], 4);
    std::memcpy(&b, &WarriorRankScale[k], 4);
    v.push_back(a);
    v.push_back(b);
  }
  liText(v, WindowTitle, 80);
  liText(v, missionAppName, 100);
  liText(v, EmptyFile, 80);
  v.push_back(f.mechsA != nullptr);
  v.push_back(f.warriorsA != nullptr);
  v.push_back(f.warriorsB != nullptr);
  v.push_back(f.vehiclesA != nullptr);
  v.push_back(f.mechsB != nullptr);
  v.push_back(f.vehiclesB != nullptr);
  v.push_back(f.inventory != nullptr);
  v.push_back(f.purchaseComponents != nullptr);
  v.push_back(f.networkMission != nullptr);
  v.push_back(f.campaignBriefing != nullptr);
  v.push_back(f.movieName != nullptr);
  v.push_back(f.missionName != nullptr);
  for (int32_t k = 0; f.idTable != nullptr && k < f.idCount; ++k) v.push_back(int32_t(f.idTable[k]));
  if (f.idTable != nullptr) {
    for (int32_t k = 0; k < 0x100; ++k) v.push_back(f.itemValue[k]);
  }
  for (aObject* a : {static_cast<aObject*>(f.ticker), f.currentScreen, f.sessionScreen, f.screen4bc, f.splashA, f.screen4c4, f.splashB,
                     f.mainScreen, f.screen4d0, f.fileScreenA, f.fileScreenB, f.fileScreenC,
                     static_cast<aObject*>(f.briefingScreen), static_cast<aObject*>(f.purchaseScreen), static_cast<aObject*>(f.labScreen),
                     static_cast<aObject*>(f.chatWindow), f.lobbyScreen, static_cast<aObject*>(f.reusableDialog), f.dialog18ac, f.dialog18b0})
    liScreen(v, a);
  {
    auto* splash = static_cast<MCSplashScreen*>(f.splashA);
    bool kill = false;
    if (splash != nullptr && liKind(splash) == 2 && splash->numElements > 1 && liKind(splash->elements[1]) == 9) {
      lCallback* callback = static_cast<lButton*>(splash->elements[1])->callback();
      kill = callback != nullptr && callback->execRoutine == killTheGame;
    }
    v.push_back(kill ? 1 : 0);
  }
  for (lPort* port : {f.transitionFrom, f.transitionTo, f.mainPicture, f.mainHover, f.mainPictureMP, f.mainHoverMP, f.briefingPicture,
                      f.briefingCurrent, f.purchasePicture, f.purchaseHover, f.purchaseCurrent, f.repairPicture, f.repairHover,
                      f.repairCurrent, f.inventoryPicture, f.blankInfo[0], f.blankInfo[1], f.blankInfo[2], f.blankInfo[3],
                      f.inventoryPort[0], f.inventoryPort[1], f.inventoryPort[2], f.inventoryPort[3]})
    liPort(v, port);
  for (lPort* port : f.unnamedPorts) liPort(v, port);
  for (int32_t t = 0; t < 10; ++t) v.push_back(liHash(f.colorTable[t], 0x100));
  for (void** table : {f.shapes510, f.shapes570, f.mechShapes, f.vehicleShapes}) {
    const int32_t n = table == f.shapes570 || table == f.vehicleShapes ? 35 : 24;
    for (int32_t k = 0; k < n; ++k) v.push_back(table[k] != nullptr ? liHash(static_cast<const uint8_t*>(table[k]), 32) : -1);
  }
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// MC1-284's (test_logistics_multi.py): the network game around Logistics' M2 functions, on the bridge test's lists.
#include "LinkUp/linkup.h"
#include "netplayer.h"
#include "netsession.h"
#include "network/multplyr.h"

namespace {
uint32_t lmIds[2][8] = {};
int32_t lmCount[2] = {};
char lmTech[2] = {};
void lmChat(FIDPMessage*, void*) {}
void lmAppChat(FIDPMessage*, void*) {}
}  // namespace
// The session: n players (ids, numbers, 1 a Clan player), the local one's index; words: the Inner Sphere's group, the Clans',
// teamTarget, enemyGroup, isServer, localPlayer, localTeam, NumLANPlayers.
PROBE void probe_lm_net(const uint32_t* ids, const int32_t* numbers, const int32_t* clan, int32_t n, int32_t local,
                        const uint32_t* words) {
  SessionManager& m = testSessionClear();
  for (int32_t i = 0; i < n; ++i) {
    char name[16];
    std::snprintf(name, sizeof name, "P%u", ids[i]);
    FIDPPlayer* player = testSessionAdd(ids[i], numbers[i], name, i == local);
    auto* group = static_cast<uint32_t*>(linkUpHeap->malloc(4));
    *group = clan[i] != 0 ? words[1] : words[0];
    player->groups.Add(group);
  }
  while (m.groups.head) {
    FIDPGroup* g = m.groups.head->data;
    m.groups.Del(g);
    delete g;
  }
  for (int32_t side = 0; side < 2; ++side) {
    auto* group = new FIDPGroup;
    group->id = words[side];
    for (int32_t i = 0; i < n; ++i) {
      if ((clan[i] != 0) != (side == 1)) continue;
      uint32_t id = ids[i];
      group->AddPlayer(id);
    }
    m.groups.Add(group);
  }
  m.localId = 1;
  MultiPlayer& mp = testMultiPlayer();
  mp.sessionManager = &m;
  mp.innerSphereGroup = words[0];
  mp.clanGroup = words[1];
  mp.teamTarget = int32_t(words[2]);
  mp.enemyGroup = words[3];
  mp.isServer = int32_t(words[4]);
  mp.localPlayer = int32_t(words[5]);
  mp.localTeam = int32_t(words[6]);
  NumLANPlayers = int32_t(words[7]);
  mp.inMission = 0;
  mp.chatCallback = nullptr;
  for (int32_t& c : mp.sessionCheckedIn) c = 1;
  events.MPlayer = &mp;
  missionHooks.logisticsChat = lmChat;
  multiPlayerHooks.handleAppChat = lmAppChat;
}
// fillDPIDArray's answer for a team (1 this machine's), the session screen's two techbase bytes, the profile path.
PROBE void probe_lm_dpid(int32_t team, const uint32_t* ids, int32_t count) {
  for (int32_t i = 0; i < count && i < 8; ++i) lmIds[team][i] = ids[i];
  lmCount[team] = count;
  logMultiHooks.fillDPIDArray = [](aObject*, uint32_t* out, int32_t* count, int32_t which) {
    *count = lmCount[which];
    for (int32_t i = 0; i < lmCount[which] && i < 6; ++i) out[i] = lmIds[which][i];
  };
}
PROBE void probe_lm_tech(int32_t a, int32_t b, const char* profiles) {
  lmTech[0] = char(a), lmTech[1] = char(b);
  logMultiHooks.sessionTechbase = [](aObject*, int32_t team) { return lmTech[team == 0 ? 0 : 1]; };
  std::strncpy(profilePath, profiles, sizeof profilePath - 1);
}
// The Logistics fields M2 starts from: the flag, the lists, the drop slots (none), the buffers.
PROBE void probe_lm_fresh(int32_t ready) {
  logFields.requiredAssigned = ready;
  for (void*& l : logFields.mpLists) l = nullptr;
  logFields.mpWarriors = nullptr;
  logFields.field18f8 = nullptr;
  logFields.networkMission = nullptr;
  for (auto& team : logFields.dropSlots)
    for (DropSlot*& s : team) s = nullptr;
  for (FLinkedList<char>* l : {&logFields.netMechs, &logFields.netWarriors, &logFields.netVehicles}) *l = FLinkedList<char>{};
}
// A drop slot's unit: kind 1 node `index` of vehicle list h, 2 of mech list h, else none (a slot made when there is none).
PROBE void probe_lm_slot(int32_t team, int32_t i, int32_t zone, int32_t place, int32_t kind, int32_t h, int32_t index) {
  DropSlot*& slot = logFields.dropSlots[team][i];
  if (slot == nullptr) slot = new DropSlot;
  slot->zone = zone, slot->slot = place;
  slot->unit = kind == 1 ? static_cast<void*>(brNodeAt(pilVehicleLists[size_t(h)]->head, index))
               : kind == 2 ? static_cast<void*>(brNodeAt(mechLists[size_t(h)]->head, index)) : nullptr;
}
// A unit's commander and player-part flag; a mech's warrior node `windex` of warrior list wh (-1: none).
PROBE void probe_lm_unit(int32_t kind, int32_t h, int32_t index, int32_t commander, int32_t playerPart, int32_t wh, int32_t windex) {
  if (kind == 1) {
    LogVehicle* v = brNodeAt(pilVehicleLists[size_t(h)]->head, index);
    v->commanderId = commander, v->field84 = playerPart;
  } else {
    LogMech* m = brNodeAt(mechLists[size_t(h)]->head, index);
    m->commanderId = commander, m->field84 = playerPart;
    m->warrior = wh >= 0 ? brNodeAt(pilWarriorLists[size_t(wh)]->head, windex) : nullptr;
  }
}
PROBE void probe_lm_mpwarriors(int32_t h) { logFields.mpWarriors = h >= 0 ? pilWarriorLists[size_t(h)] : nullptr; }
// The positions (+0x270, 12 floats' bits) and offsets (+0x300, 72).
PROBE void probe_lm_places(const int32_t* positions, const int32_t* offsets) {
  for (int32_t i = 0; i < 12; ++i) {
    float f;
    std::memcpy(&f, &positions[i], 4);
    logFields.setMpPosition(i, f);
  }
  for (int32_t i = 0; i < 24; ++i)
    for (int32_t k = 0; k < 3; ++k) std::memcpy(&logFields.dropOffset[i][k], &offsets[3 * i + k], 4);
}
// op 0 initializeMultiplayer, 1 destroyMultiplayer, 2 prepareMultiplayerScenario, 3 SetupSlotsForMultiplayer(a, b).
PROBE int32_t probe_lm_call(int32_t op, char* name, const char* bridge, int32_t a, int32_t b) {
  Logistics log;
  switch (op) {
    case 0: log.initializeMultiplayer(); return 0;
    case 1: log.destroyMultiplayer(); return 0;
    case 2: return log.prepareMultiplayerScenario(name, bridge);
    case 3: log.SetupSlotsForMultiplayer(a, b); return 0;
    default: return -1;
  }
}
// The state: the flag, the buffers' presence, mpWarriors', the 12 lists' (0 none, else 1 + its kind's place: a mech list
// 1, a vehicle list 2) and owners, the 24 drop slots' (zone, slot, 1 if a unit), deploySlot 0..15, the three name lists'
// counts, MPlayer's checked-in six, inMission and chat callback (1 the logistics', 2 the application's); the names
// (each list's lines, '|' after each) and purchaseFile in `text`.
PROBE int32_t probe_lm_dump(int32_t* out, char* text, int32_t size) {
  std::vector<int32_t> v;
  LogisticsFields& f = logFields;
  v.push_back(f.requiredAssigned);
  v.push_back(f.field18f8 != nullptr);
  v.push_back(f.networkMission != nullptr);
  v.push_back(f.mpWarriors != nullptr);
  for (int32_t i = 0; i < 12; ++i) {
    v.push_back(f.mpLists[i] != nullptr);
    v.push_back(f.mpLists[i] != nullptr ? int32_t(static_cast<LogMechList*>(f.mpLists[i])->owner) : 0);
    v.push_back(f.mpLists[i] != nullptr ? static_cast<LogMechList*>(f.mpLists[i])->count : 0);
  }
  for (auto& team : f.dropSlots)
    for (DropSlot* s : team) {
      v.push_back(s != nullptr);
      v.push_back(s != nullptr ? s->zone : 0);
      v.push_back(s != nullptr ? s->slot : 0);
      v.push_back(s != nullptr && s->unit != nullptr);
    }
  for (int32_t i = 0; i < 12; ++i) v.push_back(f.deploySlot[i]);
  std::string names;
  for (FLinkedList<char>* l : {&f.netMechs, &f.netWarriors, &f.netVehicles}) {
    v.push_back(l->count);
    for (FLink<char>* link = l->head; link != nullptr; link = link->next) names += std::string(link->data) + "|";
    names += "#";
  }
  names += f.purchaseFile;
  MultiPlayer& mp = testMultiPlayer();
  for (int32_t c : mp.sessionCheckedIn) v.push_back(c);
  v.push_back(mp.inMission);
  v.push_back(mp.chatCallback == lmChat ? 1 : mp.chatCallback == lmAppChat ? 2 : mp.chatCallback == nullptr ? 0 : 3);
  std::snprintf(text, size_t(size), "%s", names.c_str());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}
// A unit's commander (+0x88) after prepareMultiplayerScenario: kind 1 a vehicle of list h, 2 a mech.
PROBE int32_t probe_lm_commander(int32_t kind, int32_t h, int32_t index) {
  if (kind == 1) return brNodeAt(pilVehicleLists[size_t(h)]->head, index)->commanderId;
  return brNodeAt(mechLists[size_t(h)]->head, index)->commanderId;
}

// MC1-285's (test_logistics_force.py): Logistics' force messages (M2b) on MC1-284's network game.
namespace {
std::vector<int32_t> lfSent;
LogMech* lfMech(int32_t h, int32_t index) { return brNodeAt(mechLists[size_t(h)]->head, index); }
}  // namespace
// The sends caught: group, size and the bytes of each.
PROBE void probe_lf_hooks() {
  lfSent.clear();
  briefingHooks = BriefingHooks{};
}
// artPath, short: RemoveForceAtDropSlot's picture name fits the original's 64 bytes only with the game's short paths.
PROBE void probe_lf_art(const char* art) { std::snprintf(artPath, sizeof artPath, "%s", art); }
// Each round, after the world's set-up clears them: the stood-in blocks freed and logged as the pilots test's.
PROBE void probe_lf_blocks() {
  logMechHooks.destroyBlock = pilDestroyBlock;
  logVehicleHooks.destroyBlock = pilDestroyBlock;
  logMultiHooks.sendToGroup = [](void*, uint32_t group, void* message, uint32_t size) {
    lfSent.push_back(int32_t(group));
    lfSent.push_back(int32_t(size));
    for (uint32_t i = 0; i < size; ++i) lfSent.push_back(static_cast<uint8_t*>(message)[i]);
  };
}
PROBE int32_t probe_lf_sent(int32_t* out, int32_t cap) {
  const int32_t n = int32_t(lfSent.size());
  if (n > cap) return -n;
  std::memcpy(out, lfSent.data(), lfSent.size() * 4);
  lfSent.clear();
  return n;
}
// Logistics' list `which` (0..5 mechs, 6..11 vehicles, 12 mpWarriors) as a handle of the mech or pilot tests' kind.
// kind 0 a mech list, 1 a vehicle list (a fourth enemy's mech list lies at 6..: docs/logistics.md, M2), 2 mpWarriors
PROBE int32_t probe_lf_adopt(int32_t which, int32_t kind) {
  if (kind == 0) {
    mechLists.push_back(static_cast<LogMechList*>(logFields.mpLists[which]));
    return int32_t(mechLists.size()) - 1;
  }
  if (kind == 1) {
    pilVehicleLists.push_back(static_cast<LogVehicleList*>(logFields.mpLists[which]));
    return int32_t(pilVehicleLists.size()) - 1;
  }
  pilWarriorLists.push_back(logFields.mpWarriors);
  return int32_t(pilWarriorLists.size()) - 1;
}
PROBE void probe_lf_mech(int32_t h, int32_t index, int32_t pilot, int32_t variant, int32_t nameIndex) {
  LogMech* m = lfMech(h, index);
  m->pilot = pilot, m->nameVariant = variant, m->nameIndex = nameIndex;
}
PROBE void probe_lf_vehicle(int32_t h, int32_t index, int32_t nameIndex) {
  brNodeAt(pilVehicleLists[size_t(h)]->head, index)->nameIndex = nameIndex;
}
// op 0 SendAddMechMessage (mech list h's index), 1 SendAddVehicleMessage (vehicle list h's), 2 SendRemoveForceMessage,
// 3 HandleDeployForceMessage, 4 HandleRemoveForceMessage, 5 FindMPMechList, 6 FindMPVehicleList (the list's place in
// mpLists, -1 none; FindMPMechList's index in *found).
PROBE int32_t probe_lf_call(int32_t op, int32_t h, int32_t index, int32_t row, int32_t column, uint32_t from,
                            const uint8_t* message, int32_t teammate, int32_t* found) {
  Logistics log;
  auto place = [](void* list) {
    for (int32_t i = 0; i < 12; ++i)
      if (list != nullptr && logFields.mpLists[i] == list) return i;
    return -1;
  };
  switch (op) {
    case 0: log.SendAddMechMessage(lfMech(h, index), row, column); return 0;
    case 1: log.SendAddVehicleMessage(brNodeAt(pilVehicleLists[size_t(h)]->head, index), row, column); return 0;
    case 2: log.SendRemoveForceMessage(row, column); return 0;
    case 3: log.HandleDeployForceMessage(from, message); return 0;
    case 4: log.HandleRemoveForceMessage(from, message); return 0;
    case 5: return place(log.FindMPMechList(from, teammate, found));
    case 6: return place(log.FindMPVehicleList(from, teammate));
    default: return -2;
  }
}
// Each network list's units: commander, part flag, drop row and column, and a mech's warrior's id (-1 none); then the
// drop slots' units by list place and index (-1 none).
// A mech's pilot's id, -2 once it has left mpWarriors (a remove from another player frees it: docs/discoveries.md).
static int32_t lfWarriorId(LogWarrior* w) {
  if (w == nullptr) return -1;
  for (LogWarrior* x = logFields.mpWarriors != nullptr ? logFields.mpWarriors->head : nullptr; x != nullptr; x = x->next)
    if (x == w) return w->id;
  return -2;
}
PROBE int32_t probe_lf_units(int32_t* out) {
  std::vector<int32_t> v;
  for (int32_t i = 0; i < 12; ++i) {
    if (logFields.mpLists[i] == nullptr) continue;
    if (i < 6) {
      for (LogMech* m = static_cast<LogMechList*>(logFields.mpLists[i])->head; m != nullptr; m = m->next)
        v.insert(v.end(), {m->commanderId, m->field84, m->dropRow, m->dropColumn, lfWarriorId(m->warrior)});
    } else {
      for (LogVehicle* x = static_cast<LogVehicleList*>(logFields.mpLists[i])->head; x != nullptr; x = x->next)
        v.insert(v.end(), {x->commanderId, x->field84, x->dropRow, x->dropColumn});
    }
    v.push_back(-5);
  }
  for (auto& team : logFields.dropSlots)
    for (DropSlot* s : team) {
      int32_t where = -1, at = -1;
      if (s != nullptr && s->unit != nullptr) {
        for (int32_t i = 0; i < 12 && where < 0; ++i) {
          if (logFields.mpLists[i] == nullptr) continue;
          int32_t k = 0;
          if (i < 6) {
            for (LogMech* m = static_cast<LogMechList*>(logFields.mpLists[i])->head; m != nullptr; m = m->next, ++k)
              if (m == s->unit) where = i, at = k;
          } else {
            for (LogVehicle* x = static_cast<LogVehicleList*>(logFields.mpLists[i])->head; x != nullptr; x = x->next, ++k)
              if (x == s->unit) where = i, at = k;
          }
        }
        if (where < 0) where = 99;
      }
      v.push_back(where);
      v.push_back(at);
    }
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}
// deleteMech's call to the lab screen's pane (removeFromInventoryPane), logged: 1 a repair block, 0 none.
namespace {
std::vector<int32_t> lfPane;
}  // namespace
PROBE int32_t probe_lf_pane(int32_t* out) {
  logMechHooks.removeFromInventoryPane = [](void* block) { lfPane.push_back(block != nullptr); };
  const int32_t n = int32_t(lfPane.size());
  std::memcpy(out, lfPane.data(), lfPane.size() * 4);
  lfPane.clear();
  return n;
}
