// The collision system (MC1-73) for tests/differential/test_collision.py: CollisionSystem, CollisionGrid and
// GlobalCollisionAlert called by number on stand-in objects and types whose 16-byte headers hold the original's
// copies' addresses, so what the port logs and stores names the original's (docs/collision.md).
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#include <vector>

#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Object/collsn.h"
#include "Object/gameobj.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "ai/move.h"
#include "gui/asystem.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {

std::vector<std::array<int64_t, 4>> clog;
void L(int64_t a, int64_t b, int64_t c = 0, int64_t d = 0) { clog.push_back({a, b, c, d}); }
uint32_t addr(const void* p) { return heapObjectAddress(nullptr, p); }
class CoObj;
std::map<const CoObj*, _ObjectPosition*> keptRecords;  // each deleted object's record, for its remaking
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

// An object: its velocity and stop numbers (the hooks' answers); its destructor (ObjectQueueNode::remove deletes)
// logs and lets nothing go (the test makes it again in place).
class CoObj : public BigGameObject {
 public:
  vector_3d velocity{};
  float stopTime = 0, stopDistance = 0;
  static void operator delete(void*) noexcept {}
  ~CoObj() override {
    L(1, addr(this));
    keptRecords[this] = objPosition;
    objPosition = nullptr;  // its record stays on the object map, as the original's stand-in's
  }
  vector_3d getVelocity() override { return velocity; }
  float getExtentRadius() override {  // logged: each pair the grid checks asks it
    L(6, addr(this));
    return BigGameObject::getExtentRadius();
  }
  void handleStaticCollision() override { L(2, addr(this)); }
};

// A type: what its handleCollision and handleDestruction answer.
class CoType : public ObjectType {
 public:
  int32_t hit = 0, destroyed = 0;
  int32_t handleCollision(GameObject* collidee, GameObject* collider) override {
    L(3, addr(this), addr(collidee), addr(collider));
    return hit;
  }
  int32_t handleDestruction(GameObject* collidee, GameObject* collider) override {
    L(4, addr(this), addr(collidee), addr(collider));
    return destroyed;
  }
};

void* withHeader(uint32_t address, size_t size) {
  auto* raw = static_cast<uint8_t*>(std::calloc(1, 16 + size));
  std::memcpy(raw, &address, 4);
  return raw + 16;
}

std::vector<CoObj*> objects;
std::vector<CoType*> types;
std::vector<ObjectQueueNode*> lists;
ObjectQueue queue;

}  // namespace

PROBE void probe_co_setup(float wupm, float frameLength) {
  worldUnitsPerMeter = wupm;
  shell.frameLength = frameLength;
  collisionHooks.getStopInfo = [](GameObject* m, float& stopTime, float& stopDistance) {
    L(5, addr(m));
    stopTime = static_cast<CoObj*>(m)->stopTime;
    stopDistance = static_cast<CoObj*>(m)->stopDistance;
  };
}

// ---- The stand-ins

PROBE CoType* probe_co_type(uint32_t address) {
  auto* t = ::new (withHeader(address, sizeof(CoType))) CoType;
  types.push_back(t);
  return t;
}
PROBE void probe_co_type_set(CoType* t, int32_t num, float extent, int32_t hit, int32_t destroyed) {
  t->objTypeNum = num, t->extentRadius = extent, t->hit = hit, t->destroyed = destroyed;
}

PROBE CoObj* probe_co_object(uint32_t address) {
  auto* o = ::new (withHeader(address, sizeof(CoObj))) CoObj;
  o->init();
  objects.push_back(o);
  return o;
}
// Made again where it was (after a delete), its record kept.
PROBE void probe_co_object_remake(CoObj* o) {
  _ObjectPosition* record = keptRecords[o];
  keptRecords.erase(o);
  ::new (o) CoObj;
  o->init();
  o->objPosition = record;
}
// ints: class, field24, alignment, type index; floats: position, velocity, stop time and distance.
PROBE void probe_co_object_set(CoObj* o, const int32_t* i, const float* f) {
  o->objectClass = i[0], o->field24 = i[1], o->alignment = i[2];
  o->objectType = i[3] >= 0 ? types[size_t(i[3])] : nullptr;
  o->position = {f[0], f[1], f[2]};
  o->velocity = {f[3], f[4], f[5]};
  o->stopTime = f[6], o->stopDistance = f[7];
}
PROBE uint32_t probe_co_object_record_address(CoObj* o) { return heapObjectAddress(systemHeap, o->objPosition); }

// 1 addObject, 2 updateObject, 3 removeObject on GameObjectMap (made by probe_mv_objmap).
PROBE int32_t probe_co_objmap(int32_t op, CoObj* o) {
  switch (op) {
    case 1:
      GameObjectMap->addObject(o);
      return 0;
    case 2:
      return GameObjectMap->updateObject(o, 7);
    case 3:
      GameObjectMap->removeObject(o);
      return 0;
    default:
      return -1;
  }
}

// objectList: n lists (made once), list k's objects in order (count[k] of them from `order`); the mech lists the
// second and third.
PROBE void probe_co_lists(int32_t n, const int32_t* count, const int32_t* order) {
  while (int32_t(lists.size()) < n) lists.push_back(::new ObjectQueueNode("coll"));
  for (CoObj* o : objects) o->queueNext = nullptr;
  int32_t at = 0;
  for (int32_t k = 0; k < n; k++) {
    ObjectQueueNode* list = lists[size_t(k)];
    list->next = k + 1 < n ? lists[size_t(k + 1)] : nullptr;
    list->head = list->tail = nullptr;
    for (int32_t j = 0; j < count[k]; j++) {
      CoObj* o = objects[size_t(order[at++])];
      if (list->tail) list->tail->queueNext = o;
      else list->head = o;
      list->tail = o;
    }
  }
  queue.head = n > 0 ? lists[0] : nullptr;
  queue.tail = n > 0 ? lists[size_t(n - 1)] : nullptr;
  objectList = &queue;
  clanMechList = n > 1 ? lists[1] : nullptr;
  innerSphereMechList = n > 2 ? lists[2] : nullptr;
}
PROBE void probe_co_no_lists() { objectList = nullptr, clanMechList = innerSphereMechList = nullptr; }

// Each list's head and tail, then each object's next (the original's addresses).
PROBE int32_t probe_co_lists_get(uint32_t* out) {
  int32_t n = 0;
  for (ObjectQueueNode* l : lists) out[n++] = addr(l->head), out[n++] = addr(l->tail);
  for (CoObj* o : objects) out[n++] = addr(o->queueNext);
  return n;
}

PROBE void probe_co_clear() {
  for (CoObj* o : objects) std::free(reinterpret_cast<uint8_t*>(o) - 16);
  for (CoType* t : types) std::free(reinterpret_cast<uint8_t*>(t) - 16);
  objects.clear(), types.clear(), keptRecords.clear();  // the lists stay for the next map
  objectList = nullptr, clanMechList = innerSphereMechList = nullptr;
}

// ---- The system

// Made (operator new, its block back), its +0x00 and +0x0c cleared as Scenario::init does.
PROBE uint32_t probe_co_new() {
  collisionSystem = new CollisionSystem;
  if (collisionSystem == nullptr) return 0;
  collisionSystem->collisionGrid = nullptr;
  collisionSystem->mainList = nullptr;
  return heapObjectAddress(systemHeap, collisionSystem);
}
PROBE int32_t probe_co_init(FitIniFile* f) { return collisionSystem->init(f); }
PROBE void probe_co_destroy() {
  collisionSystem->destroy();
  delete collisionSystem;
  collisionSystem = nullptr;
}
PROBE UserHeap* probe_co_heap() { return CollisionSystem::collisionHeap; }

// The statics: xGridSize, yGridSize, gridRadius, maxObjects, maxCollisions, numCollisions, alertTime, warningDist.
PROBE void probe_co_statics(uint32_t* out) {
  out[0] = CollisionSystem::xGridSize, out[1] = CollisionSystem::yGridSize, out[2] = CollisionSystem::gridRadius;
  out[3] = CollisionSystem::maxObjects, out[4] = CollisionSystem::maxCollisions;
  out[5] = CollisionSystem::numCollisions, out[6] = bits(CollisionSystem::alertTime);
  out[7] = bits(CollisionSystem::warningDist);
}
PROBE void probe_co_set_num_collisions(uint32_t n) { CollisionSystem::numCollisions = n; }

// The system's fields (+0x00 to +0x1c as the original's words), the grid's 0x12 words, the alerts' three.
PROBE void probe_co_fields(uint32_t* sys, uint32_t* grid, uint32_t* alert) {
  CollisionSystem* s = collisionSystem;
  UserHeap* heap = CollisionSystem::collisionHeap;
  const uint32_t records = heapObjectAddress(heap, s->collisionList);
  sys[0] = heapObjectAddress(heap, s->collisionGrid), sys[1] = records, sys[2] = uint32_t(s->field08);
  sys[3] = s->mainList ? records + uint32_t(s->mainList - s->collisionList) * 16 : 0;
  sys[4] = uint32_t(s->field10), sys[5] = uint32_t(s->field14), sys[6] = s->maxPending;
  CollisionGrid* g = s->collisionGrid;
  std::memset(grid, 0, 0x12 * 4);
  if (g != nullptr) {
    const uint32_t nodes = heapObjectAddress(heap, g->nodes);
    grid[0] = g->xSize, grid[1] = g->ySize, grid[2] = g->gridRadius, grid[3] = g->maxObjects;
    grid[4] = g->giantObjects ? nodes + uint32_t(g->giantObjects - g->nodes) * 8 : 0;
    grid[5] = heapObjectAddress(heap, g->grid), grid[6] = nodes, grid[7] = g->nextAvailableNode;
    grid[8] = bits(g->gridOrigin.x), grid[9] = bits(g->gridOrigin.y), grid[10] = bits(g->gridOrigin.z);
    grid[11] = uint32_t(g->gridIsGo), grid[12] = g->gridSize, grid[13] = g->nodeSize;
    grid[14] = bits(g->gridXOffset), grid[15] = bits(g->gridYOffset), grid[16] = bits(g->gridXCheck);
    grid[17] = bits(g->gridYCheck);
  }
  GlobalCollisionAlert* a = globalCollisionAlert;
  alert[0] = a ? heapObjectAddress(systemHeap, a->alerts) : 0, alert[1] = a ? a->maxAlerts : 0;
  alert[2] = a ? a->numAlerts : 0;
}
// The alerts' records, four words each (maxAlerts of them).
PROBE int32_t probe_co_alerts(uint32_t* out) {
  GlobalCollisionAlert* a = globalCollisionAlert;
  if (a == nullptr || a->alerts == nullptr) return 0;
  for (uint32_t k = 0; k < a->maxAlerts; k++) {
    const CollisionAlertRecord& r = a->alerts[k];
    out[4 * k] = addr(r.object1), out[4 * k + 1] = addr(r.object2);
    out[4 * k + 2] = bits(r.distance), out[4 * k + 3] = bits(r.time);
  }
  return int32_t(a->maxAlerts);
}
// A pending record set (next: an index, -1 none), and mainList (-1 none).
PROBE void probe_co_record(int32_t k, CoObj* o1, CoObj* o2, float time, int32_t next) {
  CollisionSystem* s = collisionSystem;
  CollisionRecord& r = s->collisionList[k];
  r.object1 = o1, r.object2 = o2, r.time = time;
  r.next = next >= 0 ? &s->collisionList[next] : nullptr;
  s->storeRecord(&r);
}
PROBE void probe_co_main_list(int32_t k) {
  collisionSystem->mainList = k >= 0 ? &collisionSystem->collisionList[k] : nullptr;
}
// The grid's maxObjects (fewer nodes than it has).
PROBE void probe_co_grid_max(uint32_t n) { collisionSystem->collisionGrid->maxObjects = n; }

// The functions by number; f: float answers back (bits).
PROBE int32_t probe_co_call(int32_t op, CoObj* a, CoObj* b, int32_t i, float x, float y, uint32_t* f) {
  CollisionSystem* s = collisionSystem;
  switch (op) {
    case 0:
      s->checkObjects();
      return 0;
    case 1:
      s->detectCollision(a, b);
      return 0;
    case 2:
      s->detectStaticCollision(a, b);
      return 0;
    case 3:
      f[0] = bits(s->checkCollisionAlerts(a, b, i));
      return 0;
    case 4:
      f[0] = bits(s->timeToImpact(a, b));
      return 0;
    case 5:
      s->checkExtents(a, b, x);
      return 0;
    case 6:
      s->checkAlarums();
      return 0;
    case 7:
      s->processCollisions();
      return 0;
    case 8:
      s->removeCollisions(a, &s->collisionList[i]);
      return 0;
    case 9:
      return int32_t(reinterpret_cast<uintptr_t>(s->findNextPending()));
    case 10:
      return s->addPendingCollision(a, b, x);
    case 11:
      return globalCollisionAlert->addRecord(a, b, x, y);
    case 12: {
      CollisionAlertRecord* start = i >= 0 ? &globalCollisionAlert->alerts[i] : nullptr;
      const CollisionAlertRecord* r = globalCollisionAlert->findAlert(a, start);
      return r ? int32_t(r - globalCollisionAlert->alerts) : -1;
    }
    case 13:
      globalCollisionAlert->purgeRecords();
      return 0;
    case 14:
      return s->collisionGrid->add(uint32_t(i), a);
    case 15:
      return s->collisionGrid->add(a);
    case 16:
      s->collisionGrid->createGrid();
      return 0;
    case 17: {
      vector_3d origin{x, y, float(i)};
      return s->collisionGrid->init(origin);
    }
    case 18: {
      // checkGrid against square i's list
      CollisionGrid* g = s->collisionGrid;
      g->checkGrid(a, g->grid[i]);
      return 0;
    }
    default:
      return -1;
  }
}

// What was logged since the last call (and cleared), four numbers an entry.
PROBE int32_t probe_co_log(int64_t* out, int32_t max) {
  const int32_t n = int32_t(clog.size());
  for (int32_t k = 0; k < n && k < max; k++) std::memcpy(out + 4 * k, clog[size_t(k)].data(), 32);
  clog.clear();
  return n;
}
