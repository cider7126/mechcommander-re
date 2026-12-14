// The mechs' damage probe (tests/differential/test_mechhits.py, MC1-133): BattleMech's damage functions, the pilot's
// injure and eject and Mover's ammoExplosion called by number, createObject's stand-in (the types asked logged, a
// projectile laser made for the sparks' 0x3f and the ejection's 0x1e4 when asked), and the calls out logged: InterfaceObject::RemoveMech
// (88, the part id), the type's handleDestruction (89, the collidee), ABL's addSalvage (97, the mech) and
// removeSalvage (98, the mech, the flag).
#include <cstdint>
#include <cstring>
#include <vector>

#include "Object/artlry.h"
#include "Object/cmponent.h"
#include "Object/elemntl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/prjlase.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "abl/ablgame.h"
#include "gui/events.h"
#include "iface/iface.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<uint64_t> mhLog;
std::vector<uint64_t> mhTypes;
bool mhOn = false;
int32_t mhKind = 0;
std::vector<ProjectileLaser*> mhMade;
GameObject* (*createBefore)(ObjectType*) = nullptr;
int32_t (*destructionBefore)(ObjectType*, GameObject*, GameObject*) = nullptr;
int32_t (*addSalvageBefore)(GameObject*) = nullptr;
int32_t (*removeSalvageBefore)(GameObject*, int32_t) = nullptr;
ObjectTypeManager* mhManager = nullptr;  // (the three types made plain: the world's smoke type makes a Smoke)
uint64_t ptr(const void* p) { return uint64_t(reinterpret_cast<uintptr_t>(p)); }
uint64_t bitsOf(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fl(uint64_t v) {
  const uint32_t u = uint32_t(v);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
GameObject* create(ObjectType* type) {
  if (!mhOn) return createBefore != nullptr ? createBefore(type) : nullptr;
  mhTypes.push_back(uint32_t(type->objTypeNum));
  if (mhKind == 0 || type->objTypeNum == 0x1c2) return nullptr;
  mhMade.push_back(::new ProjectileLaser);
  return mhMade.back();
}
}  // namespace

PROBE void probe_mh_hooks() {
  if (mhManager == nullptr) {
    mhManager = ::new ObjectTypeManager;
    for (const int32_t number : {0x3f, 0x1c2, 0x1e4, 0x290}) {  // (0x290: BattleMechType::handleCollision's explosion)
      auto* type = ::new ObjectType;
      type->objTypeNum = number;
      mhManager->add(type);
    }
  }
  createBefore = objectTypeHooks.createInstance;
  objectTypeHooks.createInstance = create;
  destructionBefore = objectTypeHooks.handleDestruction;
  objectTypeHooks.handleDestruction = [](ObjectType*, GameObject* collidee, GameObject*) -> int32_t {
    if (!mhOn) return 0;
    mhLog.insert(mhLog.end(), {89, ptr(collidee), 0, 0});
    return 0;
  };
  interfaceHooks.called = [](uint32_t address, int32_t partId, int32_t, int32_t, int32_t) {
    if (address == 0x6d05f0) mhLog.insert(mhLog.end(), {88, uint32_t(partId), 0, 0});
  };
  addSalvageBefore = ablGameHooks.addSalvage;
  ablGameHooks.addSalvage = [](GameObject* m) -> int32_t {
    mhLog.insert(mhLog.end(), {97, ptr(m), 0, 0});
    return 0;
  };
  removeSalvageBefore = ablGameHooks.removeSalvage;
  ablGameHooks.removeSalvage = [](GameObject* m, int32_t flag) -> int32_t {
    mhLog.insert(mhLog.end(), {98, ptr(m), uint32_t(flag), 0});
    return 0;
  };
}
PROBE void probe_mh_unhook() {
  objectTypeHooks.createInstance = createBefore;
  objectTypeHooks.handleDestruction = destructionBefore;
  interfaceHooks.called = nullptr;
  ablGameHooks.addSalvage = addSalvageBefore;
  ablGameHooks.removeSalvage = removeSalvageBefore;
}

// Body location i: its CASE word, the structure left and the most, its state.
PROBE void probe_mh_set_body(BattleMech* m, int32_t i, int32_t caseWord, float cur, int32_t most, int32_t state) {
  MoverBodyLocation& b = m->body[i];
  std::memcpy(b.field00, &caseWord, 4);
  b.curStructure = cur;
  b.maxStructure = uint8_t(most);
  b.state = uint8_t(state);
}

// PilotJumpMod, the CantTouchThis and CantBlowSalvage cheats, MechSalvageChance.
PROBE void probe_mh_globals(int32_t jumpMod, int32_t cantTouch, int32_t cantBlow, int32_t salvageChance) {
  PilotJumpMod = jumpMod;
  events.CantTouchThis = cantTouch;
  events.CantBlowSalvage = cantBlow;
  MechSalvageChance = salvageChance;
}
// n bytes written into master part id's entry at off (the original's layout).
PROBE void probe_mh_master(int32_t id, int32_t off, const uint8_t* bytes, int32_t n) {
  std::memcpy(reinterpret_cast<uint8_t*>(&MasterComponentList[id]) + off, bytes, size_t(n));
}

// BadGuy, friendlyDestroyed, enemyDestroyed: read (out) or set (set != 0, from out).
PROBE void probe_mh_read(int32_t set, uint64_t* out) {
  if (set != 0) {
    BadGuy = reinterpret_cast<GameObject*>(uintptr_t(out[0]));
    friendlyDestroyed = int32_t(out[1]), enemyDestroyed = int32_t(out[2]);
    return;
  }
  out[0] = ptr(BadGuy), out[1] = uint32_t(friendlyDestroyed), out[2] = uint32_t(enemyDestroyed);
}

// fn on m (the other object for a shot's attacker), a's words its arguments, out the answer's words:
// 0 handleWeaponHit(shot {other, a[0], a[1], a[2], a[3]}, a[4]) (out: the shot after); 1 hitInventoryItem(a[0],
// a[1]); 2 destroyBodyLocation(a[0]); 3 calcCriticalHit(a[0]); 4 injureBodyLocation(a[0], a[1]); 5
// handleCriticalHit(a[0], a[1]); 6 transferHitLocation(a[0]); 7 pilotingCheck(a[0], a[1]); 8 handleEjection; 9
// relViewFacingTo(a[0..2]); 10 weaponLocked(a[0], a[1..3]); 11 isWeaponWorking(a[0]); 12 getTotalEffectiveness;
// 13 the pilot's injure(a[0], a[1]); 14 the pilot's eject; 15 ammoExplosion(a[0]); 16 getInventoryDamage(a[0]);
// 17 calcExpectedTargetDamage(other).
// kind 0x1a: createObject makes a projectile laser for 0x3f and 0x1e4 (none for the smoke's 0x1c2).
PROBE int32_t probe_mh_call(BattleMech* m, int32_t fn, GameObject* other, int32_t kind, const uint64_t* a,
                            uint64_t* out) {
  ObjectTypeManager* const types = objectTypeManager;
  objectTypeManager = mhManager;
  mhOn = true;
  mhKind = kind;
  mhMade.clear();
  mhTypes.clear();
  int32_t answer = 0;
  const vector_3d goal{fl(a[0]), fl(a[1]), fl(a[2])};
  switch (fn) {
    case 0: {
      _WeaponShotInfo shot;
      shot.attacker = other, shot.masterId = int32_t(a[0]), shot.damage = fl(a[1]);
      shot.hitLocation = int32_t(a[2]), shot.entryAngle = fl(a[3]);
      answer = m->BattleMech::handleWeaponHit(&shot, int32_t(a[4]));
      out[0] = ptr(shot.attacker), out[1] = uint32_t(shot.masterId), out[2] = bitsOf(shot.damage);
      out[3] = uint32_t(shot.hitLocation), out[4] = bitsOf(shot.entryAngle);
      break;
    }
    case 1: answer = m->BattleMech::hitInventoryItem(int32_t(a[0]), int(a[1])); break;
    case 2: m->BattleMech::destroyBodyLocation(int32_t(a[0])); break;
    case 3: m->BattleMech::calcCriticalHit(int32_t(a[0])); break;
    case 4: answer = m->BattleMech::injureBodyLocation(int32_t(a[0]), fl(a[1])); break;
    case 5: m->BattleMech::handleCriticalHit(int32_t(a[0]), int32_t(a[1])); break;
    case 6: answer = m->BattleMech::transferHitLocation(int32_t(a[0])); break;
    case 7: m->BattleMech::pilotingCheck(uint32_t(a[0]), fl(a[1])); break;
    case 8: answer = m->BattleMech::handleEjection(); break;
    case 9: out[0] = bitsOf(m->BattleMech::relViewFacingTo(goal)); break;
    case 10: out[0] = bitsOf(m->BattleMech::weaponLocked(int32_t(a[3]), goal)); break;
    case 11: answer = m->BattleMech::isWeaponWorking(int32_t(a[0])); break;
    case 12: out[0] = bitsOf(m->BattleMech::getTotalEffectiveness()); break;
    case 13: answer = m->pilot->injure(fl(a[0]), int32_t(a[1])); break;
    case 14: m->pilot->eject(); break;
    case 15: m->Mover::ammoExplosion(int32_t(a[0])); break;
    case 16: answer = m->Mover::getInventoryDamage(int32_t(a[0])); break;
    case 17: out[0] = bitsOf(m->BattleMech::calcExpectedTargetDamage(other)); break;
    case 18: {  // (the type's own: the stand-in the hook gives the other calls set aside)
      auto* saved = objectTypeHooks.handleCollision;
      objectTypeHooks.handleCollision = nullptr;
      answer = m->getObjectType()->handleCollision(m, other);
      objectTypeHooks.handleCollision = saved;
      break;
    }
    case 19: {
      auto* saved = objectTypeHooks.handleDestruction;
      objectTypeHooks.handleDestruction = nullptr;
      answer = m->getObjectType()->handleDestruction(m, other);
      objectTypeHooks.handleDestruction = saved;
      break;
    }
    default: answer = -1;
  }
  mhOn = false;
  objectTypeManager = types;
  return answer;
}

// BattleMechType::handleCollision's globals: mechCollisionThreshold, objectCollisionThreshold,
// tonnageCollisionThreshold, treeDeflection, elmDamageOnImpact.
PROBE void probe_mh_collision_world(const float* v) {
  mechCollisionThreshold = v[0], objectCollisionThreshold = v[1], tonnageCollisionThreshold = v[2];
  treeDeflection = v[3], elmDamageOnImpact = v[4];
}

// Object k made: its owner, owner's hot spot, position (3 words), whether it has a target position and that (3).
PROBE int32_t probe_mh_fx(int32_t k, uint64_t* out) {
  if (k < 0 || k >= int32_t(mhMade.size())) return int32_t(mhMade.size());
  const ProjectileLaser* fx = mhMade[size_t(k)];
  out[0] = ptr(fx->owner), out[1] = fx->ownerHotSpot;
  out[2] = bitsOf(fx->position.x), out[3] = bitsOf(fx->position.y), out[4] = bitsOf(fx->position.z);
  out[5] = fx->targetPosition != nullptr ? 1 : 0;
  if (fx->targetPosition != nullptr)
    out[6] = bitsOf(fx->targetPosition->x), out[7] = bitsOf(fx->targetPosition->y), out[8] = bitsOf(fx->targetPosition->z);
  return int32_t(mhMade.size());
}
PROBE int32_t probe_mh_types(uint64_t* out, int32_t cap) {
  const int32_t n = int32_t(mhTypes.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = mhTypes[size_t(i)];
  return n;
}
PROBE int32_t probe_mh_log(uint64_t* out, int32_t cap) {
  const int32_t n = int32_t(mhLog.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = mhLog[size_t(i)];
  mhLog.clear();
  return n;
}

// objectList's first list: its head and tail now (out), or put back to them (the objects made taken off, kept).
PROBE void probe_mh_first_list(int32_t restore, GameObject** ends) {
  if (objectList == nullptr || objectList->head == nullptr) return;
  ObjectQueueNode* list = objectList->head;
  if (restore == 0) {
    ends[0] = static_cast<GameObject*>(list->head), ends[1] = static_cast<GameObject*>(list->tail);
    return;
  }
  list->head = ends[0], list->tail = ends[1];
  if (ends[1] != nullptr) ends[1]->queueNext = nullptr;
  mhMade.clear();
}
// The first list's tail now.
PROBE GameObject* probe_mh_tail() {
  if (objectList == nullptr || objectList->head == nullptr) return nullptr;
  return static_cast<GameObject*>(objectList->head->tail);
}
