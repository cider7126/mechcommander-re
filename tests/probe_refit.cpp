// The refit, capture and carrier orders' probe (tests/differential/test_refit.py, MC1-108): units of each class
// the orders read (a mech, a vehicle, an elemental, a building, a repair bay) made and set from the original's
// layout, and DoRefit and the movers' refit functions called directly.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <cstring>
#include <new>

#include "netplayer.h"
#include "Lib/Heap.h"
#include "Object/bldng.h"
#include "Object/elemntl.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/tbldng.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "gui/atextbox.h"
#include "gui/events.h"
#include "network/multplyr.h"
#include "abl/ablgame.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "Object/cmponent.h"
#include "tacmap_text.h"
#include "iface/iface.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
constexpr int32_t MOVER_BLOCK = 0x950;  // the original's block for every mover of the test
enum Kind { MECH, VEHICLE, ELEMENTAL, BUILDING, TREE, TREE_TYPE };

template <class T>
T at(const uint8_t* img, int off) {
  T v;
  std::memcpy(&v, img + off, sizeof v);
  return v;
}
template <class T>
void put(uint8_t* img, int off, T v) {
  std::memcpy(img + off, &v, sizeof v);
}
uint64_t w(const void* p) { return reinterpret_cast<uint64_t>(p); }
template <class T>
T* ptr(uint64_t v) {
  return reinterpret_cast<T*>(v);
}
}  // namespace

// One made: a mover in objectCache (the original's 0x950-byte block), a building in ordinary memory, a type.
PROBE void* probe_rf_new(int32_t kind) {
  auto cached = [](size_t size) { return heapObjectNew(objectCache, size, MOVER_BLOCK); };
  switch (kind) {
    case MECH: return ::new (cached(sizeof(BattleMech))) BattleMech;
    case VEHICLE: return ::new (cached(sizeof(GroundVehicle))) GroundVehicle;
    case ELEMENTAL: return ::new (cached(sizeof(Elemental))) Elemental;
    case BUILDING: return ::new (heapObjectNew(objectCache, sizeof(Building), 0x140)) Building;
    case TREE: return ::new (heapObjectNew(objectCache, sizeof(TreeBuilding), 0x140)) TreeBuilding;
    default: return ::new TreeBuildingType;
  }
}
PROBE void probe_rf_type_tree(void* type, uint32_t dmgLevel) { static_cast<TreeBuildingType*>(type)->dmgLevel = dmgLevel; }
// Mover::init, not through the vtable (the original's slot 4 of the plain Mover's).
PROBE void probe_rf_init(Mover* m) { m->Mover::init(); }
// Mover::destroy, not through the vtable (an elemental's own does nothing; the harness gives the parts back).
PROBE void probe_rf_destroy(Mover* m) { m->Mover::destroy(); }

// The class's own fields past the base's (the original's offsets, absolute in img of 0x960 bytes; pointers apart in
// ptrs, by slot).
PROBE void probe_rf_set(int32_t kind, void* obj, const uint8_t* img, const uint64_t* ptrs) {
  switch (kind) {
    case MECH: {
      auto* m = static_cast<BattleMech*>(obj);
      m->legStatus = at<int8_t>(img, 0x8a8), m->torsoStatus = at<int8_t>(img, 0x8a9);
      m->captureable = at<int32_t>(img, 0x940);
      break;
    }
    case VEHICLE: {
      auto* v = static_cast<GroundVehicle*>(obj);
      v->field8c4 = at<int32_t>(img, 0x8c4), v->canRefit = at<int32_t>(img, 0x8c8);
      v->refitting = at<int32_t>(img, 0x8cc), v->canCarry = at<int32_t>(img, 0x8e8);
      for (int i = 0; i < 10; ++i) v->carried[i] = ptr<GameObject>(ptrs[i]);
      for (int i = 0; i < 4; ++i) v->seatPilots[i] = ptr<MechWarrior>(ptrs[10 + i]);
      v->seats = at<uint8_t>(img, 0x924);
      break;
    }
    case ELEMENTAL: static_cast<Elemental*>(obj)->carrier = ptr<GameObject>(ptrs[0]); break;
    case BUILDING: {
      auto* b = static_cast<Building*>(obj);
      b->captureable = at<int32_t>(img, 0xe0), b->commanderId = at<int8_t>(img, 0xe8);
      for (int i = 0; i < 4; ++i) b->prisoners[i] = ptr<MechWarrior>(ptrs[i]);
      break;
    }
    case TREE: {
      auto* b = static_cast<TreeBuilding*>(obj);
      b->captureable = at<int32_t>(img, 0x110), b->commanderId = at<int8_t>(img, 0x114);
      for (int i = 0; i < 4; ++i) b->prisoners[i] = ptr<MechWarrior>(ptrs[i]);
      b->canRefit = at<int32_t>(img, 0x12c), b->mechBay = at<int32_t>(img, 0x130);
      b->refitting = ptr<GameObject>(ptrs[4]);
      break;
    }
    default: break;
  }
}
PROBE void probe_rf_get(int32_t kind, void* obj, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, 0x960);
  std::memset(ptrs, 0, 16 * sizeof(uint64_t));
  switch (kind) {
    case MECH: {
      auto* m = static_cast<BattleMech*>(obj);
      put(img, 0x8a8, m->legStatus), put(img, 0x8a9, m->torsoStatus), put(img, 0x940, m->captureable);
      break;
    }
    case VEHICLE: {
      auto* v = static_cast<GroundVehicle*>(obj);
      put(img, 0x8c4, v->field8c4), put(img, 0x8c8, v->canRefit), put(img, 0x8cc, v->refitting);
      put(img, 0x8e8, v->canCarry);
      for (int i = 0; i < 10; ++i) ptrs[i] = w(v->carried[i]);
      for (int i = 0; i < 4; ++i) ptrs[10 + i] = w(v->seatPilots[i]);
      put(img, 0x924, v->seats);
      break;
    }
    case ELEMENTAL: ptrs[0] = w(static_cast<Elemental*>(obj)->carrier); break;
    case BUILDING: {
      auto* b = static_cast<Building*>(obj);
      put(img, 0xe0, b->captureable), put(img, 0xe8, b->commanderId);
      for (int i = 0; i < 4; ++i) ptrs[i] = w(b->prisoners[i]);
      break;
    }
    case TREE: {
      auto* b = static_cast<TreeBuilding*>(obj);
      put(img, 0x110, b->captureable), put(img, 0x114, b->commanderId);
      for (int i = 0; i < 4; ++i) ptrs[i] = w(b->prisoners[i]);
      put(img, 0x12c, b->canRefit), put(img, 0x130, b->mechBay);
      ptrs[4] = w(b->refitting);
      break;
    }
    default: break;
  }
}

// A body location's (the original's 0x14-byte entry: +0xc structure, +0x11 maximum, +0x12 state).
PROBE void probe_rf_body_set(Mover* m, int32_t i, float cur, int32_t max, int32_t state) {
  m->body[i].curStructure = cur, m->body[i].maxStructure = uint8_t(max), m->body[i].state = uint8_t(state);
}
PROBE void probe_rf_body_get(Mover* m, int32_t i, float* cur, int32_t* max, int32_t* state) {
  *cur = m->body[i].curStructure, *max = m->body[i].maxStructure, *state = m->body[i].state;
}

// The functions called directly.
PROBE int32_t probe_rf_do_refit(Mover* m, float points, float* used, int32_t ammoOnly) {
  return DoRefit(m, points, *used, ammoOnly);
}

// RefitRange, the three RefitCostArray pairs, RefitTime and RefitAmount (a table of 9 floats, in that order).
PROBE void probe_rf_globals(const float* in) {
  RefitRange = in[0];
  std::memcpy(RefitCostArray, in + 1, sizeof RefitCostArray);
  RefitTime = in[7];
  RefitAmount = in[8];
}

// The tactical map the salvage list is on: one, with the two hooks counting their calls. out: 0 the count, 1
// realSalvageCount, 2 the string hook's calls, 3 the window's.
namespace {
TextCounts textCounts;
TacticalMap* ownMap() {
  // The map Terrain::init made, which Terrain::destroy takes down; none (no terrain loaded): one of ours.
  static TacticalMap* own = nullptr;
  if (Terrain::terrainTacticalMap == nullptr) {
    if (own == nullptr) own = ::new TacticalMap;
    Terrain::terrainTacticalMap = own;
  }
  TacticalMap* const map = Terrain::terrainTacticalMap;
  if (map->text == nullptr) map->text = makeCountingText(&textCounts);
  useCountingFonts();
  if (MasterComponentList == nullptr) {  // (the salvage strings read their items' components)
    static MasterComponent components[0x400];  // (static, not the heap: the systemHeap is compared between the two sides)
    MasterComponentList = components;
  }
  return map;
}
}  // namespace
PROBE void* probe_rf_tmap_new() {
  TacticalMap* map = ownMap();
  soundSystem = nullptr;  // (a building's first salvage plays Betty's sample 2: no sound system, none; the original's useSound is 0)
  return map;
}
PROBE void probe_rf_tmap_set(int32_t count, GameObject** list) {
  TacticalMap* map = ownMap();
  map->numSalvage = count;
  for (int i = 0; i < MAX_SALVAGE; ++i) map->salvage[i] = list[i];
  realSalvageCount = 0;
  textCounts = TextCounts{};
}
PROBE void probe_rf_tmap_get(int32_t* out, GameObject** list) {
  TacticalMap* map = ownMap();
  out[0] = map->numSalvage, out[1] = realSalvageCount, out[2] = textCounts.headers, out[3] = textCounts.draws;
  for (int i = 0; i < MAX_SALVAGE; ++i) list[i] = map->salvage[i];
}

// InterfaceObject::ActivateMech (hooked: the interface is not ported): the calls and their part ids.
namespace {
int32_t activations = 0, activatedSum = 0, activatedLast = 0;
}
PROBE void probe_rf_activate_hook() {
  activations = activatedSum = activatedLast = 0;
  interfaceHooks.called = [](uint32_t address, int32_t partId, int32_t, int32_t, int32_t) {
    if (address != 0x6d05a0) return;
    ++activations;
    activatedSum += partId;
    activatedLast = partId;
  };
}
PROBE void probe_rf_activated(int32_t* out) { out[0] = activations, out[1] = activatedLast, out[2] = activatedSum; }

// TacticalMap::AddSalvage(object) on the probe's map (the list as probe_rf_tmap_set left it).
namespace {
uint8_t itemHealth[0x100];  // each inventory slot's health while the salvage strings run (probe_rf_health)
// A mech made without an inventory gets an empty one while the salvage strings run (they read its sensor's slot).
struct InventoryScope {
  std::vector<std::pair<Mover*, MoverInventoryItem*>> saved;
  std::vector<std::pair<MoverInventoryItem*, uint8_t>> healths;
  std::vector<MoverInventoryItem> items = std::vector<MoverInventoryItem>(0x100);
  void give(GameObject* object) {
    if (object == nullptr || object->objectClass != 2) return;
    Mover* const mover = static_cast<Mover*>(object);
    if (mover->inventory != nullptr) {  // (its own items' health given the round's, put back after)
      for (int32_t i = 0; i < mover->numOther + mover->numWeapons + mover->numAmmos; ++i) {
        healths.emplace_back(&mover->inventory[i], mover->inventory[i].health);
        mover->inventory[i].health = itemHealth[i];
      }
      return;
    }
    saved.emplace_back(mover, nullptr);
    mover->inventory = items.data();
    for (int32_t i = 0; i < 0x100; ++i) items[size_t(i)].health = itemHealth[i];
  }
  explicit InventoryScope(GameObject* object) {
    give(object);
    TacticalMap* const map = ownMap();
    for (int32_t i = 0; i < MAX_SALVAGE; ++i) give(map->salvage[i]);
  }
  ~InventoryScope() {
    for (auto& entry : saved) entry.first->inventory = entry.second;
    for (auto& entry : healths) entry.first->health = entry.second;
  }
};
}  // namespace
PROBE void probe_rf_health(int32_t slot, int32_t health) { itemHealth[slot & 0xff] = uint8_t(health); }
PROBE int32_t probe_rf_tmap_add(GameObject* object) {
  TextHeapScope heap;
  InventoryScope inventory(object);
  return ownMap()->AddSalvage(object);
}
PROBE int32_t probe_rf_tmap_remove(GameObject* object, int32_t refresh) {
  TextHeapScope heap;
  InventoryScope inventory(object);
  return ownMap()->RemoveSalvage(object, refresh);
}
PROBE int32_t probe_rf_tmap_refreshes() { return textCounts.clears; }
// AddSalvageString on one object, UpdateSalvage and RefreshSalvage on the probe's map (MC1-412), and what the text window
// was given: "color,text" a line, the clears, the window's first pixel (+0x4ac).
PROBE void probe_rf_tmap_string(GameObject* object) {
  TextHeapScope heap;
  InventoryScope inventory(object);
  ownMap()->AddSalvageString(object);
}
PROBE void probe_rf_tmap_update() {
  TextHeapScope heap;
  InventoryScope inventory(nullptr);
  ownMap()->UpdateSalvage();
}
PROBE void probe_rf_tmap_refresh() {
  TextHeapScope heap;
  InventoryScope inventory(nullptr);
  ownMap()->RefreshSalvage();
}
// The name the salvage string prints for a unit (the original's pointer at +0x938 for a mech, +0xc4 a vehicle, +0xec a building,
// +0x118 a tree): a copy of text, kept.
PROBE void probe_rf_name(int32_t kind, void* obj, const char* text) {
  static char kept[64][64];  // (static, not the heap: the systemHeap is compared between the two sides)
  static size_t next = 0;
  char* copy = nullptr;
  if (text != nullptr) {
    copy = kept[next++ % 64];
    std::snprintf(copy, 64, "%s", text);
  }
  switch (kind) {
    case MECH: static_cast<BattleMech*>(obj)->ifaceString = copy; break;
    case VEHICLE: static_cast<GroundVehicle*>(obj)->ifaceName = copy; break;
    case BUILDING: static_cast<Building*>(obj)->name = copy; break;
    case TREE: static_cast<TreeBuilding*>(obj)->name = copy; break;
    default: break;
  }
}
PROBE int32_t probe_rf_tmap_prints(char* buffer, int32_t size) {
  size_t n = 0;  // (written straight into the caller's buffer: no allocation in the systemHeap the tests compare)
  for (const auto& line : textCounts.prints) {
    const int w = std::snprintf(buffer + n, n < size_t(size) ? size_t(size) - n : 0, "%d,%s\n", line.first, line.second.c_str());
    if (w > 0) n += size_t(w);
  }
  return int32_t(n);
}
PROBE int32_t probe_rf_tmap_first(int32_t set, int32_t value) {
  TacticalMap* const map = ownMap();
  if (set) map->text->firstPixel = value;
  return map->text->firstPixel;
}
// The salvage window's lines since probe_rf_tmap_set in that color, with text (a part's line, not the closing one).
PROBE int32_t probe_rf_tmap_lines(int32_t color) {
  int32_t n = 0;
  for (const auto& line : textCounts.prints) n += line.first == color && !line.second.empty();
  return n;
}

// BattleMech::calcLegStatus and calcTorsoStatus (which: 0 legs, 1 torso) on a mech made by probe_rf_new.
PROBE int32_t probe_rf_status(BattleMech* m, int32_t which) { return which == 0 ? m->calcLegStatus() : m->calcTorsoStatus(); }

// The virtual slots the refit reads: 0 isCaptureable, 1 getRefitPoints (the float's bits), 2 burnRefitPoints(points).
PROBE int32_t probe_rf_slot(GameObject* g, int32_t which, float points) {
  if (which == 0) return g->isCaptureable();
  if (which == 1) {
    const float f = g->getRefitPoints();
    int32_t bits;
    std::memcpy(&bits, &f, 4);
    return bits;
  }
  if (which == 2) return g->burnRefitPoints(points);
  return static_cast<Mover*>(g)->needsRefit(int32_t(points));  // 3: needsRefit(ammoOnly)
}

// Mover::calcOptimalRange(target) (target none: the pilot's last).
PROBE int32_t probe_rf_range(Mover* m, GameObject* target) { return m->calcOptimalRange(target); }

// ---- A network game's server (sendRefitChunks, MC1-108): events.MPlayer a block of the probe's, its hit-chunk queue
// read back; the chunks' roster index of a mover is its +0x1dc, as the original reads it.
namespace {
MultiPlayer& network() {
  // (in static storage: a game's heaps are compared between the two sides, and this block is the probe's own)
  alignas(MultiPlayer) static unsigned char storage[sizeof(MultiPlayer)];
  static MultiPlayer* mp = ::new (storage) MultiPlayer;
  return *mp;
}
}  // namespace
PROBE void probe_rf_network(int32_t on) {
  network().numWeaponHitChunks = 0;
  std::memset(network().weaponHitChunks, 0, sizeof network().weaponHitChunks);
  // (the hooks are the network game's while it is on, and none after: a building asks whether it is a network game)
  weaponChunkHooks = WeaponChunkHooks{};
  network().numMovers = on ? 32 : 0;
  network().isServer = 1;
  events.MPlayer = on ? static_cast<void*>(&network()) : nullptr;
}
// The queue: how many, and the words.
PROBE int32_t probe_rf_queue(uint32_t* words) {
  const int32_t n = network().numWeaponHitChunks;
  std::memcpy(words, network().weaponHitChunks, size_t(n) * 4);
  return n;
}
