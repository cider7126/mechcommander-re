// The ground vehicles' collision, mine, crash-avoidance and network probe (tests/differential/test_gvnet.py): each
// function called by number, the dynamics a vehicle's crash avoidance asks, the stand-ins for the network's chunks
// (each call logged), and the lists a vehicle's static collisions walk.
#include "netplayer.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "Object/artlry.h"
#include "Object/gvehctrl.h"
#include "Object/gvehdyn.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/wchunk.h"
#include "ai/move.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<uint64_t> gnLog;
int32_t gnRoster = 0;
uint64_t ptr(const void* p) { return uint64_t(reinterpret_cast<uintptr_t>(p)); }
uint64_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
GroundVehicle* vehicle(Mover* m) { return static_cast<GroundVehicle*>(m); }
// A chunk's compared words (equalTo's), as the original's stand-in for DebugStatusChunk reads them.
void chunkWords(const StatusChunk* c) {
  gnLog.push_back(uint32_t(c->field04));
  gnLog.push_back(c->field08);
  gnLog.push_back(uint32_t(c->field0c));
  gnLog.push_back(uint16_t(c->field1a));
  gnLog.push_back(uint16_t(c->field1c));
  gnLog.push_back(uint32_t(c->field20));
  gnLog.push_back(uint32_t(c->field24));
}
}  // namespace

// The stand-ins, each call logged as (kind, words...): 8 addMineChunk (row, col, state, size, kind), 20
// DebugStatusChunk (the seven words each of its two chunks). The types' handleCollision (+0x10) answers 0, as the
// original side's stub.
namespace {
int32_t (*gnCollisionBefore)(ObjectType*, GameObject*, GameObject*) = nullptr;
}
PROBE void probe_gn_hooks() {
  gnLog.clear();
  gnCollisionBefore = objectTypeHooks.handleCollision;
  objectTypeHooks.handleCollision = [](ObjectType*, GameObject*, GameObject*) -> int32_t { return 0; };
  artilleryHooks.addMineChunk = [](int32_t r, int32_t c, int32_t s, int32_t n, int32_t k) {
    gnLog.insert(gnLog.end(), {8, uint32_t(r), uint32_t(c), uint32_t(s), uint32_t(n), uint32_t(k)});
  };
  statusChunkHooks.debugStatusChunk = [](StatusChunk* a, StatusChunk* b) {
    gnLog.push_back(20);
    chunkWords(a);
    chunkWords(b);
  };
}
PROBE void probe_gn_unhook() {
  objectTypeHooks.handleCollision = gnCollisionBefore;
  artilleryHooks.addMineChunk = networkAddMineChunk;
  statusChunkHooks.debugStatusChunk = statusChunkDebug;
}
PROBE void probe_gn_roster(int32_t n) {
  gnRoster = n;
  testMultiPlayer().numMovers = n;
}
// The log since the last call, cleared: how many words it has, and the first `cap` of them.
PROBE int32_t probe_gn_log(uint64_t* out, int32_t cap) {
  const int32_t n = int32_t(gnLog.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = gnLog[size_t(i)];
  gnLog.clear();
  return n;
}

// A vehicle's dynamics (0x1c bytes of objectCache's, as createInstance makes them), as its crash avoidance asks for
// the speed.
PROBE GroundVehicleDynamics* probe_gn_dynamics_new(float velocity) {
  auto* d = new (0x1c) GroundVehicleDynamics;
  d->velocity = velocity;
  return d;
}
PROBE void probe_gn_dynamics_set(GroundVehicleDynamics* d, float velocity) { d->velocity = velocity; }

// The mines' globals (the explosion type, its splash damage and range, the damage a mine does what sets it off).
PROBE void probe_gn_mines(int32_t type, float splashDamage, float splashRange, float damage) {
  MineExplosion = type;
  MineSplashDamage = splashDamage;
  MineSplashRange = splashRange;
  MineDamage = damage;
}

// The vehicle's field934 (+0x934, whether its tile's mine is set): set to v when `set`, and its value.
PROBE int32_t probe_gn_field934(Mover* m, int32_t set, int32_t v) {
  if (set != 0) vehicle(m)->field934 = v;
  return vehicle(m)->field934;
}

// The first armor location's points (what a mine sweeper spends), or -1 with no armor block.
PROBE float probe_gn_armor(Mover* m, int32_t set, float v) {
  auto* armor = static_cast<MoverArmorLocation*>(m->armor);
  if (armor == nullptr) return -1.0f;
  if (set != 0) armor[0].cur = v;
  return armor[0].cur;
}

// The map cell's diagonal (handleMoveChunk's reach from a path step to the vehicle), set.
PROBE void probe_gn_cell_diagonal(float v) { MapCellDiagonal = v; }

// The block and vertex number the vehicle stands at (handleStaticCollision's list name and match).
PROBE void probe_gn_block(Mover* m, int32_t* out) { vehicle(m)->getBlockAndVertexNumber(out[0], out[1]); }

// A list of objects the vehicle's static collisions walk: made on objectList's tail, an object added, and the last
// list taken off again (its objects' next links cleared).
PROBE void probe_gn_list_drop(ObjectQueueNode* list) {
  for (BaseObject* o = list->head; o != nullptr;) {
    BaseObject* next = o->queueNext;
    o->queueNext = nullptr;
    o = next;
  }
  list->head = list->tail = nullptr;
  ObjectQueueNode* previous = nullptr;
  for (ObjectQueueNode* l = objectList->head; l != nullptr && l != list; l = l->next) previous = l;
  if (previous != nullptr) previous->next = nullptr;
  objectList->tail = previous;
  delete list;
}

// A type for the objects a static collision reaches: its handleCollision logs the pair it is asked about (12: the
// collidee, the collider), as the original's checkExtents is seen going to it.
namespace {
struct CountingType : ObjectType {
  int32_t handleCollision(GameObject* collidee, GameObject* collider) override {
    gnLog.insert(gnLog.end(), {12, ptr(collidee), ptr(collider)});
    return 0;
  }
  int32_t handleDestruction(GameObject*, GameObject*) override { return 0; }
};
}  // namespace
// An object's type changed to it (the radius and explosion of the type it had), the type it had answered; and put back.
PROBE ObjectType* probe_gn_count_type(GameObject* o) {
  alignas(CountingType) static unsigned char storage[sizeof(CountingType)];  // (never destroyed: a type's new is a heap's)
  static CountingType* type = ::new (static_cast<void*>(storage)) CountingType;
  ObjectType* old = o->objectType;
  type->extentRadius = old != nullptr ? old->extentRadius : 0.0f;
  type->explosionObject = old != nullptr ? old->explosionObject : -1;
  o->objectType = type;
  return old;
}
PROBE void probe_gn_restore_type(GameObject* o, ObjectType* old) { o->objectType = old; }

// A mover's class set to a value for one call (the list's objects stand as the classes it looks at).
PROBE void probe_gn_class(Mover* m, int32_t objectClass) { m->objectClass = objectClass; }

// The functions by number: 0 handleStaticCollision, 1 crashAvoidanceSystem, 2 mineCheck, 3 netUpdateMovePath(steer,
// throttle, turn, mode, low, high), 4 netUpdateMovement, 5 buildStatusChunk, 6 handleStatusChunk(a, word),
// 7 buildMoveChunk, 8 handleMoveChunk(word), 9 getBodyState. `bytes` are the char references, `longs` the long ones.
PROBE int32_t probe_gn_call(Mover* m, int32_t fn, int32_t a, uint32_t word, int8_t* bytes, int32_t* longs,
                            float* turn) {
  GroundVehicle* v = vehicle(m);
  switch (fn) {
    case 0: v->handleStaticCollision(); return 0;
    case 1: return v->crashAvoidanceSystem();
    case 2: v->mineCheck(); return 0;
    case 3: return v->netUpdateMovePath(bytes[0], bytes[1], *turn, longs[0], longs[1], longs[2]);
    case 4: v->netUpdateMovement(); return 0;
    case 5: return v->buildStatusChunk();
    case 6: return v->handleStatusChunk(a, word);
    case 7: return v->buildMoveChunk();
    case 8: return v->handleMoveChunk(word);
    case 9: return v->getBodyState();
    default: return -1;
  }
}
