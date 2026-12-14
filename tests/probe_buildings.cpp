// The probe's buildings and tree buildings (MC1-90): read and set in the original's layout and their functions
// called, the type's fields set, the hooks they reach (marines, alarm, salvage) logged. For
// tests/differential/test_buildings.py (on test_terrobjs.py's world: probe_terrobj.cpp).
#include <cstdint>
#include <cstring>
#include <vector>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Lib/Heap.h"
#include "Object/bldng.h"
#include "Object/objevnt.h"
#include "Object/tbldng.h"
#include "Object/team.h"
#include "Object/wchunk.h"
#include "gui/events.h"
#include "sprite/actor.h"
#include "sprite/bactor.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

// probe_gameobj.cpp's and probe_terrobj.cpp's.
extern "C" void probe_go_get(GameObject* o, uint8_t* img, uint64_t* ptrs);
extern "C" void probe_go_set(GameObject* o, const uint8_t* img, const uint64_t* ptrs);
extern "C" int32_t probe_to_kind(GameObject* o);

namespace {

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
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fl(uint64_t w) {
  float f;
  const uint32_t u = uint32_t(w);
  std::memcpy(&f, &u, 4);
  return f;
}
uint64_t ptr(const void* p) { return reinterpret_cast<uint64_t>(p); }
uint32_t appearanceBlock(const void* p) {
  return p != nullptr ? heapObjectAddress(AppearanceTypeList::appearanceHeap, p) : 0;
}
uint32_t systemBlock(const void* p) { return p != nullptr ? systemHeap->addressOf(p) : 0; }

std::vector<uint64_t> bdLog;
void log(std::initializer_list<uint64_t> words) {
  bdLog.push_back(words.size());
  bdLog.insert(bdLog.end(), words);
}

// +0x84 to +0xcc: the fields Building and TreeBuilding share with a terrain object, into the image and back.
template <class T>
void placeGet(T* t, uint8_t* img, uint64_t* ptrs) {
  put(img, 0x84, t->justCreated);
  put(img, 0x88, appearanceBlock(t->appearance));
  put(img, 0x8c, t->pixelOffsetX), put(img, 0x90, t->pixelOffsetY);
  put(img, 0x94, t->vertexNumber), put(img, 0x98, t->blockNumber);
  put(img, 0x9c, t->field9c), put(img, 0xa0, t->fieldA0), put(img, 0xa4, t->fieldA4), put(img, 0xa8, t->fieldA8);
  put(img, 0xac, t->fieldAc), put(img, 0xb0, t->fieldB0);
  put(img, 0xb4, t->tileCol), put(img, 0xb8, t->tileRow);
  put(img, 0xbc, t->tileX), put(img, 0xc0, t->tileY), put(img, 0xc4, t->tileElevation);
  put(img, 0xc8, t->onFire);
  put(img, 0xd0, t->burnTime);
  ptrs[7] = ptr(t->fire);
  ptrs[8] = ptr(t->sensor);
}
template <class T>
void placeSet(T* t, const uint8_t* img) {
  t->justCreated = at<int32_t>(img, 0x84);
  t->pixelOffsetX = at<int32_t>(img, 0x8c), t->pixelOffsetY = at<int32_t>(img, 0x90);
  t->vertexNumber = at<int32_t>(img, 0x94), t->blockNumber = at<int32_t>(img, 0x98);
  t->field9c = at<int32_t>(img, 0x9c), t->fieldA0 = at<int32_t>(img, 0xa0), t->fieldA4 = at<int32_t>(img, 0xa4);
  t->fieldA8 = at<int32_t>(img, 0xa8), t->fieldAc = at<int32_t>(img, 0xac), t->fieldB0 = at<int32_t>(img, 0xb0);
  t->tileCol = at<int32_t>(img, 0xb4), t->tileRow = at<int32_t>(img, 0xb8);
  t->tileX = at<float>(img, 0xbc), t->tileY = at<float>(img, 0xc0), t->tileElevation = at<float>(img, 0xc4);
  t->onFire = at<int32_t>(img, 0xc8);
  t->burnTime = at<float>(img, 0xd0);
}
// The prisoners: 0 for none, 1 for one (the test never adds any).
uint32_t cell(const MechWarrior* m) { return m != nullptr ? 1u : 0u; }

// The calls both classes have, by number (test_buildings.py's FUNCTIONS).
template <class T>
bool call(T* t, int32_t fn, const uint64_t* a, uint64_t* out) {
  auto G = [&](int k) { return reinterpret_cast<GameObject*>(a[k]); };
  switch (fn) {
    case 0: out[0] = uint32_t(t->update()); return true;
    case 1: t->render(); return true;
    case 2: out[0] = uint32_t(t->isVisible(eye)); return true;
    case 3: out[0] = uint32_t(t->kill()); return true;
    case 5: {
      ObjectEvent event;
      event.type = int32_t(a[0]), event.value = int32_t(a[1]);
      out[0] = uint32_t(t->handleEvent(&event));
      return true;
    }
    case 6: {
      int32_t block = int32_t(a[0]), vertex = int32_t(a[1]);
      t->getBlockAndVertexNumber(block, vertex);
      out[0] = uint32_t(block), out[1] = uint32_t(vertex);
      return true;
    }
    case 7: {
      _WeaponShotInfo shot;
      shot.attacker = G(0), shot.masterId = int32_t(a[1]), shot.damage = fl(a[2]);
      shot.hitLocation = int32_t(a[3]), shot.entryAngle = fl(a[4]);
      out[0] = uint32_t(t->handleWeaponHit(a[5] != 0 ? &shot : nullptr, int32_t(a[6])));
      return true;
    }
    case 8: t->killFireObject(); return true;
    case 9: t->setTerrainPosition(vector_2d{fl(a[0]), fl(a[1])}, vector_2d{fl(a[2]), fl(a[3])}); return true;
    case 10: t->lightOnFire(fl(a[0])); return true;
    case 11: out[0] = appearanceBlock(t->getAppearance()); return true;
    case 12: out[0] = uint32_t(t->objectType->handleCollision(t, G(0))); return true;
    case 13: out[0] = uint32_t(t->objectType->handleDestruction(t, nullptr)); return true;
    case 14: out[0] = uint32_t(t->isRevealed()); return true;
    case 17: t->setDamage(fl(a[0])); return true;
    case 18: out[0] = uint32_t(t->isCaptureable()); return true;
    case 19: t->setAlignment(int32_t(a[0])); return true;
    case 20: t->setSensorData(reinterpret_cast<Team*>(a[0]), fl(a[1]), int32_t(a[2])); return true;
    case 23: out[0] = uint32_t(t->isPrison()); return true;
    case 24: out[0] = uint32_t(t->getCommanderId()); return true;
    case 25: t->setCommanderId(int32_t(a[0])); return true;
    case 26: t->init(); return true;
    default: return false;
  }
}

}  // namespace

// The object's kind: 11 a building, 12 a tree building; else probe_to_kind's.
PROBE int32_t probe_bd_kind(GameObject* o) {
  if (dynamic_cast<Building*>(o) != nullptr) return 11;
  if (dynamic_cast<TreeBuilding*>(o) != nullptr) return 12;
  return probe_to_kind(o);
}

// The object in the original's layout (0x140 bytes room). The pointers apart: BigGameObject's 7, then [7] its fire
// (an object), [8] its sensor, [9] a tree building's own team, [10] a tree building's unit refitting. Heap blocks'
// addresses go in the image (the appearance's, the name's in systemHeap).
PROBE void probe_bd_get(GameObject* o, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, 0x140);
  std::memset(ptrs, 0, 12 * sizeof(uint64_t));
  probe_go_get(o, img, ptrs);
  if (auto* b = dynamic_cast<Building*>(o)) {
    placeGet(b, img, ptrs);
    img[0xd4] = b->tile;
    put(img, 0xd8, b->sound);
    put(img, 0xe0, b->captureable), put(img, 0xe4, b->fieldE4);
    img[0xe8] = uint8_t(b->commanderId);
    put(img, 0xec, systemBlock(b->name));
    for (int k = 0; k < 4; k++) put(img, 0xf0 + 4 * k, cell(b->prisoners[k]));
  } else if (auto* t = dynamic_cast<TreeBuilding*>(o)) {
    placeGet(t, img, ptrs);
    ptrs[9] = ptr(t->ownTeam);
    put(img, 0xd8, t->falling), put(img, 0xdc, t->fallen), put(img, 0xe0, t->hit);
    const float* f = &t->frame.i.x;
    for (int k = 0; k < 9; k++) put(img, 0xe4 + 4 * k, f[k]);
    put(img, 0x108, t->sound);
    put(img, 0x110, t->captureable);
    img[0x114] = uint8_t(t->commanderId);
    put(img, 0x118, systemBlock(t->name));
    for (int k = 0; k < 4; k++) put(img, 0x11c + 4 * k, cell(t->prisoners[k]));
    put(img, 0x12c, t->canRefit), put(img, 0x130, t->mechBay);
    ptrs[10] = ptr(t->refitting);
  }
}

// Fields set from the original's layout (the pointers, the heap blocks and the prisoners kept).
PROBE void probe_bd_set(GameObject* o, const uint8_t* img) {
  uint64_t ptrs[7];
  uint8_t base[0x84];
  probe_go_get(o, base, ptrs);
  std::memcpy(base, img, 0x84);
  probe_go_set(o, base, ptrs);
  if (auto* b = dynamic_cast<Building*>(o)) {
    placeSet(b, img);
    b->tile = img[0xd4];
    b->sound = at<int32_t>(img, 0xd8);
    b->captureable = at<int32_t>(img, 0xe0), b->fieldE4 = at<int32_t>(img, 0xe4);
    b->commanderId = int8_t(img[0xe8]);
  } else if (auto* t = dynamic_cast<TreeBuilding*>(o)) {
    placeSet(t, img);
    t->falling = at<int32_t>(img, 0xd8), t->fallen = at<int32_t>(img, 0xdc), t->hit = at<int32_t>(img, 0xe0);
    float* f = &t->frame.i.x;
    for (int k = 0; k < 9; k++) f[k] = at<float>(img, 0xe4 + 4 * k);
    t->sound = at<int32_t>(img, 0x108);
    t->captureable = at<int32_t>(img, 0x110);
    t->commanderId = int8_t(img[0x114]);
    t->canRefit = at<int32_t>(img, 0x12c), t->mechBay = at<int32_t>(img, 0x130);
  }
}

// The functions, by number (test_buildings.py's): both classes' shared ones (call above), then a tree building's
// 15 getFrame, 16 setFrame, 21 getRefitPoints, 22 burnRefitPoints. Arguments: words (pointers as the port's); the
// answer in out[0..8]. Returns 0 for a number the class hasn't.
PROBE int32_t probe_bd_call(GameObject* o, int32_t fn, const uint64_t* a, uint64_t* out) {
  for (int k = 0; k < 9; k++) out[k] = 0;
  if (auto* b = dynamic_cast<Building*>(o)) return call(b, fn, a, out) ? 1 : 0;
  auto* t = dynamic_cast<TreeBuilding*>(o);
  if (t == nullptr) return 0;
  if (call(t, fn, a, out)) return 1;
  switch (fn) {
    case 15: {
      const frame_of_ref f = t->getFrame();
      const float* w = &f.i.x;
      for (int k = 0; k < 9; k++) out[k] = bits(w[k]);
      return 1;
    }
    case 16: {
      frame_of_ref f;
      float* w = &f.i.x;
      for (int k = 0; k < 9; k++) w[k] = fl(a[k]);
      t->setFrame(f);
      return 1;
    }
    case 21: out[0] = bits(t->getRefitPoints()); return 1;
    case 22: out[0] = uint32_t(t->burnRefitPoints(fl(a[0]))); return 1;
    default: return 0;
  }
}

// A field of the object's type set, by its offset in the original's (BuildingType's or TreeBuildingType's): its
// DmgLevel, BlownEffectId, NormalEffectId, DamageEffectId, SensorRange, TeamID, the burn's time and damage, CanRefit.
PROBE int32_t probe_bd_type_field(GameObject* o, int32_t off, uint32_t w) {
  if (auto* b = dynamic_cast<Building*>(o)) {
    auto* t = static_cast<BuildingType*>(b->objectType);
    switch (off) {
      case 0x30: t->dmgLevel = w; return 1;
      case 0x34: t->blownEffectId = w; return 1;
      case 0x38: t->normalEffectId = w; return 1;
      case 0x3c: t->damageEffectId = w; return 1;
      case 0x50: t->sensorRange = fl(w); return 1;
      case 0x54: t->teamId = int32_t(w); return 1;
      case 0x64: t->timeToBurnDamage = fl(w); return 1;
      case 0x68: t->burnDamagePerTime = fl(w); return 1;
      case 0x78: t->numMarines = int32_t(w); return 1;
      default: return 0;
    }
  }
  if (auto* tb = dynamic_cast<TreeBuilding*>(o)) {
    auto* t = static_cast<TreeBuildingType*>(tb->objectType);
    switch (off) {
      case 0x30: t->dmgLevel = w; return 1;
      case 0x34: t->blownEffectId = w; return 1;
      case 0x38: t->normalEffectId = w; return 1;
      case 0x3c: t->damageEffectId = w; return 1;
      case 0x48: t->sensorRange = fl(w); return 1;
      case 0x4c: t->teamId = int32_t(w); return 1;
      case 0x5c: t->timeToBurnDamage = fl(w); return 1;
      case 0x60: t->burnDamagePerTime = fl(w); return 1;
      case 0x70: t->numMarines = int32_t(w); return 1;
      case 0x74: t->canRefit = int32_t(w); return 1;
      default: return 0;
    }
  }
  return 0;
}

// A tree building's unit refitting (+0x134), an object of the test's or none.
PROBE void probe_bd_set_refitting(GameObject* o, GameObject* unit) {
  if (auto* t = dynamic_cast<TreeBuilding*>(o)) t->refitting = unit;
}
// The building's name's text.
PROBE const char* probe_bd_name(GameObject* o) {
  if (auto* b = dynamic_cast<Building*>(o)) return b->name;
  if (auto* t = dynamic_cast<TreeBuilding*>(o)) return t->name;
  return nullptr;
}
// The home team (the world's stand-in, test_effects.py's), to pair with the original's.
PROBE Team* probe_bd_home() { return homeTeam; }

// The hooks the buildings reach, logged as test_buildings.py's stand-ins log the original's calls: 40
// createBuildingMarines (the building), 41 MechWarrior::triggerAlarm (the pilot, the alarm, the part id), 42
// TacticalMap::RemoveSalvage (the object, its argument).
PROBE void probe_bd_hooks() {
  bdLog.clear();
  buildingHooks = BuildingHooks{};
  buildingHooks.createBuildingMarines = [](GameObject* b) { log({40, ptr(b)}); };
  buildingHooks.triggerAlarm = [](MechWarrior* m, int32_t alarm, uint32_t part) {
    log({41, ptr(m), uint32_t(alarm), part});
  };
  buildingHooks.removeSalvage = [](GameObject* o, int32_t arg) {
    log({42, ptr(o), uint32_t(arg)});
    return int32_t(0);
  };
}
PROBE void probe_bd_unhook() { buildingHooks = BuildingHooks{}; }
// The log since last read: each entry its length, then its words. Returns the words.
PROBE int32_t probe_bd_log(uint64_t* out, int32_t n) {
  const int32_t size = int32_t(bdLog.size());
  for (int32_t k = 0; k < size && k < n; k++) out[k] = bdLog[size_t(k)];
  bdLog.clear();
  return size;
}

// The building's appearance (the image's +0x88).
PROBE Appearance* probe_bd_appearance(GameObject* o) {
  if (auto* b = dynamic_cast<Building*>(o)) return b->appearance;
  if (auto* t = dynamic_cast<TreeBuilding*>(o)) return t->appearance;
  return nullptr;
}
// The mission's clock (BuildingType::handleCollision's).
PROBE void probe_bd_scenario_time(float time) { events.scenarioTime = time; }
