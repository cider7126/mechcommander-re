// The ground vehicles' weapon fire probe (tests/differential/test_gvfire.py, MC1-122): GroundVehicle::fireWeapon and
// handleWeaponFire called with createObject making an object of a class asked (a bullet, a laser or a projectile
// laser), the types it was asked for logged, the object made, and the group the vehicle tells.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "Object/bullet.h"
#include "Object/gvehicl.h"
#include "Object/group.h"
#include "Object/laser.h"
#include "Object/mover.h"
#include "abl/ablgame.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/prjlase.h"
#include "Object/cmponent.h"
#include "Lib/Heap.h"
#include "Object/elemntl.h"
#include "Object/objwtch.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
GameObject* gfMade = nullptr;
int32_t gfKind = 0;
std::vector<uint64_t> gfTypes;
MoverGroup gfGroup;
float fl(uint64_t v) {
  uint32_t u = uint32_t(v);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

// createObject's types: one object type for each weapon FX number, made an object of the class asked.
void enter() {
  static ObjectTypeManager* types = nullptr;
  if (types == nullptr) {
    types = ::new ObjectTypeManager;
    for (uint32_t number : weaponFXTable) {
      if (number == 0xffffffffu || types->find(int32_t(number)) != nullptr) continue;
      auto* type = ::new ObjectType;
      type->objTypeNum = int32_t(number);
      types->add(type);
    }
  }
  gfMade = nullptr;
  gfTypes.clear();
  objectTypeManager = types;
  objectTypeHooks.createInstance = [](ObjectType* type) -> GameObject* {
    GameObject* made = nullptr;
    if (gfKind == 0x12) made = ::new Bullet;
    else if (gfKind == 0xe) made = ::new Laser;
    else if (gfKind == 0x1a) made = ::new ProjectileLaser;
    gfMade = made;
    gfTypes.push_back(uint64_t(uint32_t(type->objTypeNum)));
    return made;
  };
}
}  // namespace

// fireWeapon(target, range a[0], weapon a[1], attack type a[2], aim a[6], point (a[3..5]) if a[7]), kind 0x12, 0xe, 0x1a.
PROBE int32_t probe_gf_fire(Mover* m, GameObject* target, int32_t kind, const uint64_t* a) {
  ObjectTypeManager* savedTypes = objectTypeManager;
  auto* savedHook = objectTypeHooks.createInstance;
  gfKind = kind;
  enter();
  vector_3d point{fl(a[3]), fl(a[4]), fl(a[5])};
  const int32_t answer =
      m->fireWeapon(target, fl(a[0]), int32_t(a[1]), int32_t(a[2]), int32_t(a[6]), a[7] != 0 ? &point : nullptr);
  objectTypeManager = savedTypes;
  objectTypeHooks.createInstance = savedHook;
  return answer;
}
// handleWeaponFire(weapon a[0], target, point (a[1..3]) if a[4], hit a[5], entry angle a[6], missiles a[7], missiles hit a[8],
// anti-missiles a[9], hit location a[10]).
PROBE int32_t probe_gf_handle(Mover* m, GameObject* target, int32_t kind, const uint64_t* a) {
  ObjectTypeManager* savedTypes = objectTypeManager;
  auto* savedHook = objectTypeHooks.createInstance;
  gfKind = kind;
  enter();
  vector_3d point{fl(a[1]), fl(a[2]), fl(a[3])};
  const int32_t answer = m->handleWeaponFire(int32_t(a[0]), target, a[4] != 0 ? &point : nullptr, int32_t(a[5]),
                                             fl(a[6]), int32_t(a[7]), int32_t(a[8]), int32_t(a[9]), int32_t(a[10]));
  objectTypeManager = savedTypes;
  objectTypeHooks.createInstance = savedHook;
  return answer;
}
PROBE GameObject* probe_gf_made() { return gfMade; }
PROBE int32_t probe_gf_types(uint64_t* out, int32_t cap) {
  const int32_t n = int32_t(gfTypes.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = gfTypes[size_t(i)];
  return n;
}
// What was made let go (a laser's watchers).
PROBE void probe_gf_clear() {
  if (auto* laser = dynamic_cast<Laser*>(gfMade)) {
    laser->owner.setWatcher(nullptr);
    laser->target.setWatcher(nullptr);
  }
  gfMade = nullptr;
  if (weaponList != nullptr) weaponList->head = weaponList->tail = nullptr;
}
// The weapon list's objects: how many, the first.
PROBE int32_t probe_gf_listed(GameObject** first) {
  int32_t n = 0;
  *first = nullptr;
  if (weaponList == nullptr) return 0;
  for (BaseObject* o = weaponList->head; o != nullptr; o = o->queueNext, ++n)
    if (n == 0) *first = static_cast<GameObject*>(o);
  return n;
}
// The clan and Inner Sphere mech lists (their members' queueNext chained), or none.
PROBE void probe_gf_lists(int32_t clanCount, Mover** clan, int32_t innerCount, Mover** inner) {
  auto link = [](ObjectQueueNode* node, int32_t count, Mover** list) {
    node->head = node->tail = nullptr;
    for (int32_t k = 0; k < count; k++) {
      list[k]->queueNext = nullptr;
      if (node->tail != nullptr) node->tail->queueNext = list[k];
      else node->head = list[k];
      node->tail = list[k];
    }
  };
  link(clanMechList, clanCount, clan);
  link(innerSphereMechList, innerCount, inner);
}
PROBE void probe_gf_unlink(Mover* m) { m->queueNext = nullptr; }
// A group of `count` movers the vehicle tells (the group it had put back with a count under 0).
PROBE void probe_gf_group(Mover* m, int32_t count, Mover** list) {
  static MoverGroup* saved = nullptr;
  if (count < 0) {
    m->group = saved;
    return;
  }
  saved = m->group;
  gfGroup = MoverGroup{};
  gfGroup.numMovers = count;
  for (int32_t k = 0; k < count && k < MAX_MOVERGROUP_COUNT; k++) gfGroup.movers[k] = list[k];
  m->group = &gfGroup;
}
// The object watchers a laser's owner and target are put in: a list of 200 (on), or what the world had (off).
PROBE void probe_gf_watchers(int32_t on) {
  static ObjectWatcherList list;
  static BaseObject** slots[200];
  static ObjectWatcherList* saved = nullptr;
  if (on != 0) {
    saved = objectWatchers;
    list = ObjectWatcherList{};
    list.maxWatchers = 200;
    list.watchers = slots;
    std::memset(slots, 0, sizeof slots);
    objectWatchers = &list;
  } else {
    objectWatchers = saved;
  }
}
// The vehicle's +0x8b4 (the crew's word fireWeapon reads: 0 answers 5).
PROBE void probe_gf_crew(Mover* m, int32_t value) { static_cast<GroundVehicle*>(m)->field8b4 = value; }
// The master component list let go (the list initMasterComponentListEXCEL made in systemHeap).
PROBE void probe_gf_free_parts() {
  if (MasterComponentList != nullptr) systemHeap->free(MasterComponentList);
  MasterComponentList = nullptr;
}

// ---- Turret weapon fire (tests/differential/test_turretfire.py, MC1-185).
#include "Object/turret.h"
#include "Object/wchunk.h"
#include "mission/scenario.h"

// A bare turret with a type of the weapon and the pilot's skill (no appearance); the fields are set by probe_tu_set.
PROBE Turret* probe_tf_make(int32_t weaponType, int32_t pilotSkill) {
  auto* type = ::new TurretType;
  type->weaponType = weaponType;
  type->pilotSkill = pilotSkill;
  auto* t = ::new Turret;
  t->objectType = type;
  return t;
}
PROBE void probe_tf_visual(float radius) { MaxVisualRadius = radius; }
// fireWeapon(target), kind 0x12, 0xe, 0x1a.
PROBE void probe_tf_fire(Turret* t, GameObject* target, int32_t kind) {
  ObjectTypeManager* savedTypes = objectTypeManager;
  auto* savedHook = objectTypeHooks.createInstance;
  gfKind = kind;
  const std::vector<uint64_t> keptTypes = gfTypes;
  GameObject* keptMade = gfMade;
  enter();
  gfTypes = keptTypes;
  gfMade = keptMade;
  t->fireWeapon(target);
  objectTypeManager = savedTypes;
  objectTypeHooks.createInstance = savedHook;
}
// handleWeaponFire(0, target, point (a[0..2]) if a[3], hit a[4], entry angle a[5], missiles a[6], missiles hit a[7],
// anti-missiles a[8], hit location a[9]).
PROBE int32_t probe_tf_handle(Turret* t, GameObject* target, int32_t kind, const uint64_t* a) {
  ObjectTypeManager* savedTypes = objectTypeManager;
  auto* savedHook = objectTypeHooks.createInstance;
  gfKind = kind;
  enter();
  vector_3d point{fl(a[0]), fl(a[1]), fl(a[2])};
  const int32_t answer = t->handleWeaponFire(0, target, a[3] != 0 ? &point : nullptr, int32_t(a[4]), fl(a[5]),
                                             int32_t(a[6]), int32_t(a[7]), int32_t(a[8]), int32_t(a[9]));
  objectTypeManager = savedTypes;
  objectTypeHooks.createInstance = savedHook;
  return answer;
}
// The small functions: 0 isWeaponReady, 1 isWeaponMissile, 2 isWeaponStreak, 3 lineOfFire(target), 4 recordWeaponFireTime,
// 5 startWeaponRecycle, 6 clearWeaponFireChunks(a[0]), 7 grabWeaponFireChunks(a[0]; words into out+1), 8 addWeaponFireChunks
// (a[0], a[1] words from a+2), 9 updateWeaponFireChunks(a[0]; kind a[1]).
PROBE int32_t probe_tf_call(Turret* t, int32_t fn, GameObject* target, const uint64_t* a, uint32_t* out) {
  switch (fn) {
    case 0: return t->isWeaponReady();
    case 1: return t->isWeaponMissile();
    case 2: return t->isWeaponStreak();
    case 3: return t->lineOfFire(target);
    case 4: t->recordWeaponFireTime(); return 0;
    case 5: t->startWeaponRecycle(); return 0;
    case 6: return t->clearWeaponFireChunks(int32_t(a[0]));
    case 7: return t->grabWeaponFireChunks(int32_t(a[0]), out);
    case 8: {
      uint32_t words[8];
      for (int k = 0; k < int32_t(a[1]) && k < 8; k++) words[k] = uint32_t(a[2 + k]);
      return t->addWeaponFireChunks(int32_t(a[0]), words, int32_t(a[1]));
    }
    case 9: {
      ObjectTypeManager* savedTypes = objectTypeManager;
      auto* savedHook = objectTypeHooks.createInstance;
      gfKind = int32_t(a[1]);
      const std::vector<uint64_t> keptTypes = gfTypes;
      GameObject* keptMade = gfMade;
      enter();
      gfTypes = keptTypes;
      gfMade = keptMade;
      const int32_t answer = t->updateWeaponFireChunks(int32_t(a[0]));
      objectTypeManager = savedTypes;
      objectTypeHooks.createInstance = savedHook;
      return answer;
    }
  }
  return 0;
}
// A round's start: nothing made yet.
PROBE void probe_tf_begin() {
  gfTypes.clear();
  gfMade = nullptr;
}
// The attack chance against the target (what calcAttackChance answers; the range class in *rangeClass).
PROBE float probe_tf_chance(Turret* t, GameObject* target, int32_t* rangeClass) { return t->calcAttackChance(target, rangeClass); }

// Turret::calcAttackChance's world: WeaponRange (3) and the fire modifiers (30).
PROBE void probe_tf_world(const float* ranges, const float* modifiers) {
  for (int k = 0; k < 3; k++) WeaponRange[k] = ranges[k];
  for (int k = 0; k < 30; k++) WeaponFireModifiers[k] = modifiers[k];
}

// A master part's missile count (the fire tests vary it for the weapon's clamps).
PROBE void probe_tf_missiles(int32_t id, int32_t count) { MasterComponentList[id].weapon.numMissiles = count; }
