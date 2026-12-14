// The ground vehicles' hits probe (tests/differential/test_gvhits.py): each function of the hits and damage group
// called by number, the stand-ins for what it reaches (the network's hit chunk, a crew member's injury,
// its type's handleDestruction; each call logged), and the setters of the parts it reads.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "netplayer.h"
#include "network/multplyr.h"
#include "Lib/cvmath.h"
#include "Object/artlry.h"
#include "Object/gvehdyn.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "crt/rand.h"
#include "gui/events.h"
#include "iface/iface.h"
#include "Sound/soundsys.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<uint64_t> ghLog;
int32_t ghNetwork = 0, ghServer = 0, ghDisables = 0;
uint64_t ptr(const void* p) { return uint64_t(reinterpret_cast<uintptr_t>(p)); }
uint64_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
GroundVehicle* vehicle(Mover* m) { return static_cast<GroundVehicle*>(m); }

// A type whose handleDestruction logs the call (the vehicle's own type, its fields copied).
struct LogType : GroundVehicleType {
  int32_t handleDestruction(GameObject* collidee, GameObject* collider) override {
    ghLog.insert(ghLog.end(), {13, ptr(collidee), ptr(collider)});
    if (ghDisables && collidee != nullptr) collidee->status = ghDisables;
    return 0;
  }
};
// A vehicle whose hits do nothing: the older differential worlds' vehicles have no armor or body for the original's
// hit (their vtable's slot is a bare return); the port's swapped vptr is this class's.
struct NoHitVehicle : GroundVehicle {
  int32_t handleWeaponHit(_WeaponShotInfo*, int32_t) override { return 0; }
};
std::vector<std::pair<Mover*, void*>> swappedVptrs;
}  // namespace

// The stand-ins, each call logged as (kind, words...): 13 the type's handleDestruction (collidee, collider).
PROBE void probe_gh_hooks() { ghLog.clear(); }
PROBE void probe_gh_network(int32_t on, int32_t server) {
  ghNetwork = on, ghServer = server;
  setTestNetwork(on, server);
}
// What the stand-in handleDestruction does to the vehicle's status (0 nothing, 1 disables it, 2 destroys it).
PROBE void probe_gh_disables(int32_t status) { ghDisables = status; }
PROBE void probe_gh_unhook() {}
PROBE int32_t probe_gh_log(uint64_t* out, int32_t cap) {
  const int32_t n = int32_t(ghLog.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = ghLog[size_t(i)];
  ghLog.clear();
  return n;
}
PROBE uint32_t probe_gh_seed() { return crt::randSeed(); }

// The world a call reads: the time, the random seed, the invulnerability flag, 
PROBE void probe_gh_env(float time, uint32_t seed, int32_t cantTouch) {
  events.scenarioTime = time;
  crt_srand(seed);
  events.CantTouchThis = cantTouch;
}

// The vehicle's parts, set: 0 an armor location's points, 1 a body location (structure a, state b, most c), 2 the
// vehicle's own words (+0x8a4 c, +0x8a8 idx, +0x8d0 b, +0x178 a), 3 an inventory item (ready time a, broken b, health c),
// 4 an inventory item's part (c).
PROBE void probe_gh_set(Mover* m, int32_t kind, int32_t idx, float a, float b, int32_t c) {
  switch (kind) {
    case 0: static_cast<MoverArmorLocation*>(m->armor)[idx].cur = a; break;
    case 1:
      m->body[idx].curStructure = a;
      m->body[idx].state = uint8_t(b);
      m->body[idx].maxStructure = uint8_t(c);
      break;
    case 2:
      vehicle(m)->field8a4 = c;
      vehicle(m)->field8a8 = idx;
      vehicle(m)->mineSweeper = int32_t(b);
      m->maxMoveSpeed = a;
      break;
    case 3:
      m->inventory[idx].readyTime = a;
      m->inventory[idx].broken = int32_t(b);
      m->inventory[idx].health = uint8_t(c);
      break;
    case 4: m->inventory[idx].masterId = uint8_t(c); break;
    case 5: vehicle(m)->battleRating = c; break;
    default: break;
  }
}

// The vehicle's type swapped for one that logs handleDestruction, the one it had answered; and put back.
PROBE ObjectType* probe_gh_log_type(GameObject* o) {
  alignas(LogType) static unsigned char storage[sizeof(LogType)];  // (never destroyed: a type's new is a heap's)
  static LogType* type = ::new (static_cast<void*>(storage)) LogType;
  ObjectType* old = o->objectType;
  if (old != nullptr) static_cast<GroundVehicleType&>(*type) = *static_cast<GroundVehicleType*>(old);
  o->objectType = type;
  return old;
}
PROBE void probe_gh_restore_type(GameObject* o, ObjectType* old) { o->objectType = old; }

// The functions by number: f holds the point (x, y, z), then range and modifiers; i the integers (a, b, c, d); the
// answer an int in i[8] and the float answered. 0 relFacingTo(goal, a), 1 relViewFacingTo(goal), 2 weaponLocked(a, goal),
// 3 calcAttackChance(target, b, range, a, modifiers), 4 calcHitLocation(attacker, a, b, c), 6 hitInventoryItem(a, b),
// 7 destroyBodyLocation(a), 8 injureBodyLocation(a, f[3]), 9 calcCriticalHitV(&a), 10 pilotingCheck,
// 11 the type's handleCollision(vehicle, object).
PROBE float probe_gh_call(Mover* m, int32_t fn, GameObject* object, const float* f, int32_t* i) {
  GroundVehicle* v = vehicle(m);
  const vector_3d goal{f[0], f[1], f[2]};
  i[8] = 0;
  switch (fn) {
    case 0: return v->relFacingTo(goal, i[0]);
    case 1: return v->relViewFacingTo(goal);
    case 2: return v->weaponLocked(i[0], goal);
    case 3: {
      int32_t rangeClass = 0;
      vector_3d point{};
      return v->calcAttackChance(object, i[1], f[3], i[0], f[4], &rangeClass, &point);
    }
    case 4: i[8] = v->calcHitLocation(object, i[0], i[1], i[2]); return 0.0f;
    case 6: i[8] = v->hitInventoryItem(i[0], i[1]); return 0.0f;
    case 7: v->destroyBodyLocation(i[0]); return 0.0f;
    case 8: i[8] = v->injureBodyLocation(i[0], f[3]); return 0.0f;
    case 9: i[8] = v->calcCriticalHitV(i[0]); return 0.0f;
    case 10: v->pilotingCheck(); return 0.0f;
    case 11: {  // (the type's own, the hook set aside, on the logging copy: a ram's destruction is logged)
      auto* saved = objectTypeHooks.handleCollision;
      objectTypeHooks.handleCollision = nullptr;
      ObjectType* old = probe_gh_log_type(v);
      i[8] = v->getObjectType()->handleCollision(v, object);
      probe_gh_restore_type(v, old);
      objectTypeHooks.handleCollision = saved;
      return 0.0f;
    }
    default: return 0.0f;
  }
}

// handleWeaponHit on a shot (attacker, part, damage, location, angle); the shot's fields after in out (part, damage,
// location, angle).
PROBE int32_t probe_gh_hit(Mover* m, GameObject* attacker, int32_t part, float damage, int32_t location, float angle,
                           int32_t addChunk, uint32_t* out) {
  _WeaponShotInfo shot;
  shot.attacker = attacker;
  shot.masterId = part;
  shot.damage = damage;
  shot.hitLocation = location;
  shot.entryAngle = angle;
  const int32_t answer = vehicle(m)->handleWeaponHit(&shot, addChunk);
  out[0] = uint32_t(shot.masterId);
  out[1] = uint32_t(bits(shot.damage));
  out[2] = uint32_t(shot.hitLocation);
  out[3] = uint32_t(bits(shot.entryAngle));
  return answer;
}

// handleCollision's world: gvObjectCollisionThreshold, gvTonnageCollisionThreshold, gvTreeDeflection; the vehicle's
// type's tonnage class (+0x3c), its dynamics' maxVelocity (+0x5c +0x14) and the collider's type's extentRadius (+0x20).
PROBE void probe_gh_collision_world(Mover* m, Mover* collider, const float* v) {
  gvObjectCollisionThreshold = v[0], gvTonnageCollisionThreshold = v[1], gvTreeDeflection = v[2];
  auto* type = static_cast<GroundVehicleType*>(m->getObjectType());
  type->tonnageClass = v[3];
  static_cast<GroundVehicleDynamicsType*>(type->dynamics)->maxVelocity = v[4];
  collider->getObjectType()->extentRadius = v[5];
}

// The critical hit table put on one entry (a roll lands there), or put back with -1.
PROBE void probe_gh_table(int32_t entry) {
  static int32_t saved[11];
  static bool kept = false;
  if (entry >= 0) {
    if (!kept) std::memcpy(saved, GroundVehicleCriticalHitTable, sizeof saved), kept = true;
    for (int32_t i = 0; i < 11; ++i) GroundVehicleCriticalHitTable[i] = i == entry ? 100 : 0;
  } else if (kept) {
    std::memcpy(GroundVehicleCriticalHitTable, saved, sizeof saved);
    kept = false;
  }
}
// The vehicle's words (+0x8a4, +0x8a8, +0x8d0) and its speed.
PROBE void probe_gh_words(Mover* m, uint32_t* out) {
  out[0] = uint32_t(vehicle(m)->field8a4);
  out[1] = uint32_t(vehicle(m)->field8a8);
  out[2] = uint32_t(vehicle(m)->mineSweeper);
}
// The inventory's items (ready time, broken, health) as words, count of them.
PROBE void probe_gh_items(Mover* m, int32_t count, uint32_t* out) {
  for (int32_t i = 0; i < count; ++i) {
    out[3 * i] = uint32_t(bits(m->inventory[i].readyTime));
    out[3 * i + 1] = uint32_t(m->inventory[i].broken);
    out[3 * i + 2] = uint32_t(m->inventory[i].health);
  }
}

// A vehicle's hits made no-ops (its vptr the do-nothing class's, which adds no member), or put back.
PROBE void probe_gh_nohit(Mover* m, int32_t on) {
  alignas(NoHitVehicle) static unsigned char storage[sizeof(NoHitVehicle)];  // (never destroyed: its destroy is the game's)
  static NoHitVehicle* sample = ::new (static_cast<void*>(storage)) NoHitVehicle;
  void** vptr = reinterpret_cast<void**>(m);
  if (on) {
    swappedVptrs.emplace_back(m, *vptr);
    *vptr = *reinterpret_cast<void**>(sample);
    return;
  }
  for (size_t i = 0; i < swappedVptrs.size(); ++i)
    if (swappedVptrs[i].first == m) {
      *vptr = swappedVptrs[i].second;
      swappedVptrs.erase(swappedVptrs.begin() + long(i));
      return;
    }
}

// GroundVehicleType::handleDestruction (tests/differential/test_gvdestroy.py): the interface's calls logged as (71 part,
// group) and (73 part), the type called on a vehicle, and the side cues.
PROBE void probe_gd_hooks(int32_t on) {
  static void (*saved)(uint32_t, int32_t, int32_t, int32_t, int32_t) = nullptr;
  if (on) {
    saved = interfaceHooks.called;
    interfaceHooks.called = [](uint32_t address, int32_t partId, int32_t groupId, int32_t, int32_t) {
      if (address == 0x6d3180) ghLog.insert(ghLog.end(), {71, uint64_t(uint32_t(partId)), uint64_t(uint32_t(groupId))});
      if (address == 0x6d05f0) ghLog.insert(ghLog.end(), {73, uint64_t(uint32_t(partId))});
    };
  } else {
    interfaceHooks.called = saved;
  }
  ghLog.clear();
}
PROBE int32_t probe_gd_destroy(Mover* m, GameObject* collider) {
  static GroundVehicleType type;
  return type.GroundVehicleType::handleDestruction(m, collider);
}
PROBE void probe_gd_cues(int32_t set, int32_t* out) {
  if (set) {
    friendlyDestroyed = out[0];
    enemyDestroyed = out[1];
  } else {
    out[0] = friendlyDestroyed;
    out[1] = enemyDestroyed;
  }
}
PROBE void probe_gd_words(Mover* m, uint32_t* out) {
  out[0] = uint32_t(m->status);
  out[1] = uint32_t(bits(m->field794));
  std::memcpy(&out[2], m->field798, 4);
}
