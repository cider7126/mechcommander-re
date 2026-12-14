// The map units move on (MC1-70) for tests/differential/test_move.py: ScenarioMap's cells, ObjectMap, MoveChunk,
// MovePath and MovePathManager called by number, with stand-in movers and real pilots (MechWarrior, with no vehicle)
// whose 16-byte headers hold the original's copies' addresses (as an object of a heap's would), so the port's records name the original's
// (docs/pathfinding.md).
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <new>
#include <string>
#include <vector>

#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Pqueue.h"
#include "main.h"
#include "Object/gameobj.h"
#include "Object/mech.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/warrior.h"
#include "abl/ablgen.h"
#include "ai/move.h"
#include "gui/events.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

extern const char* ExceptionGameMsg;  // abl\ablxstd

namespace {

float fl(uint64_t w) {
  float f;
  const uint32_t u = uint32_t(w);
  std::memcpy(&f, &u, 4);
  return f;
}
uint64_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
vector_3d vec(const uint64_t* a) { return vector_3d{fl(a[0]), fl(a[1]), fl(a[2])}; }

// A mover: what the hooks answer of it, beside BigGameObject's own fields.
class MvObj : public BattleMech {
 public:
  MechWarrior* pilot = nullptr;
  int32_t weightClass = 0;
  int32_t hasName = 0;
  std::string name;
  int32_t skipsMines = 0, seeksMiddles = 0;  // a vehicle's +0x8d0, and +0x8d8 with its pilot's +0xa3c 1 (MC1-71)
  MechWarrior* getPilot() override { return pilot; }
};


// Each made with a 16-byte header first: the original's address (heapObjectAddress reads it).
void* withHeader(uint32_t address, size_t size) {
  auto* raw = static_cast<uint8_t*>(std::calloc(1, 16 + size));
  std::memcpy(raw, &address, 4);
  return raw + 16;
}
void freeWithHeader(void* p) {
  if (p) std::free(static_cast<uint8_t*>(p) - 16);
}

std::vector<MvObj*> objects;
std::vector<MechWarrior*> pilots;
std::vector<ObjectType*> types;
std::string asserts, dumpName, dumpText;
ObjectQueueNode clanList("clan"), innerSphereList("is");
GlobalMap globalMap;
std::vector<uint8_t> areaSmall;
std::vector<int16_t> areaBig;
ScenarioMap* realMap = nullptr;

UserHeap* reportSystemHeap = nullptr;

}  // namespace

PROBE void probe_mv_setup() {
  MoveHooks& h = moveHooks;
  h = MoveHooks{};
  h.moverName = [](GameObject* m) -> const char* {
    auto* o = static_cast<MvObj*>(m);
    return o->hasName ? o->name.c_str() : nullptr;
  };
  h.overlayWeightClass = [](GameObject* m) { return static_cast<MvObj*>(m)->weightClass; };
  h.writeDebugFile = [](const char* name, const char* text) {
    dumpName = name;
    dumpText = text;
  };
  // The report's files (default.1st, default.err) kept out of systemHeap, from its first hook to the dialog: the
  // original's Assert and Fatal are stood in for, so they make none (their names' blocks reordered the free ring).
  assertHooks.stopMovies = [] {
    reportSystemHeap = systemHeap;
    systemHeap = nullptr;
  };
  assertHooks.symbolFromAddress = [](uint32_t) { return ""; };
  assertHooks.locationFromAddress = [](uint32_t) { return ""; };
  assertHooks.captureAddress = []() -> uint32_t { return 0; };
  assertHooks.initStackWalk = [] {};
  assertHooks.walkStack = []() -> uint32_t { return 0; };
  assertHooks.processorDetails = [](FixedLengthString&) {};
  assertHooks.machineDetails = [](FixedLengthString&) {};
  assertHooks.gameDetails = [](FixedLengthString&) {};
  assertHooks.hideCursor = [] {};
  assertHooks.showDialog = [](const char*, uint32_t flags) {
    asserts += std::to_string(flags) + " " + (assertState.exceptionText ? assertState.exceptionText : "") + "\n";
    assertState.errorReturn = ERROR_RETURN_IGNORE;
    systemHeap = reportSystemHeap;
  };
}

// The world's numbers: meters per world unit and back, the overlay weights.
PROBE void probe_mv_world(float mpwu, float wupm, const int32_t* weightIndex, const int32_t* weightTable) {
  metersPerWorldUnit = mpwu, worldUnitsPerMeter = wupm;
  std::memcpy(OverlayWeightIndex, weightIndex, sizeof OverlayWeightIndex);
  std::memcpy(OverlayWeightTable, weightTable, sizeof OverlayWeightTable);
}

// ---- The stand-ins

PROBE ObjectType* probe_mv_type(int32_t typeNum, float extentRadius) {
  auto* t = ::new ObjectType;
  t->objTypeNum = typeNum;
  t->extentRadius = extentRadius;
  types.push_back(t);
  return t;
}

PROBE MvObj* probe_mv_object(uint32_t address) {
  auto* o = ::new (withHeader(address, sizeof(MvObj))) MvObj;
  o->BigGameObject::init();  // (not BattleMech::init: it makes the mech's body in objectCache)
  objects.push_back(o);
  return o;
}

// An object's fields: ints (class, part id, flags, alignment, weight class, can't run, jumping, has a name), floats
// (position, jump goal), and its type, next in its list and pilot.
PROBE void probe_mv_object_set(MvObj* o, const int32_t* i, const float* f, ObjectType* type, MvObj* next,
                               MechWarrior* pilot, const char* name) {
  o->objectClass = i[0], o->partId = i[1], o->flags = uint8_t(i[2]), o->alignment = i[3];
  o->weightClass = i[4], o->legStatus = int8_t(i[5]), o->jumping = i[6], o->hasName = i[7];
  o->position = {f[0], f[1], f[2]};
  o->jumpGoal = {f[3], f[4], f[5]};
  o->objectType = type;
  o->queueNext = next;
  o->pilot = pilot;
  o->name = name ? name : "";
}

// Its record's block (0 none).
PROBE uint32_t probe_mv_object_record(MvObj* o) { return heapObjectAddress(systemHeap, o->objPosition); }

PROBE MechWarrior* probe_mv_pilot(uint32_t address) {
  auto* p = ::new (withHeader(address, sizeof(MechWarrior))) MechWarrior;
  pilots.push_back(p);
  return p;
}
// Told to run or not (no vehicle: the world's movers aren't Movers, so calcPath never reaches calcMovePath here).
PROBE void probe_mv_pilot_set(MechWarrior* p, int32_t run) { p->moveOrders.running = run; }
// Its waiting request cleared (as calcPath does after taking it out of the queue).
PROBE void probe_mv_pilot_unrequest(MechWarrior* p) { p->queuedRequest = nullptr; }
// Its waiting request, as the original's address in the manager's block (0 none).
PROBE uint32_t probe_mv_pilot_request(MechWarrior* p) {
  const _PathQueueRec* r = p->queuedRequest;
  if (r == nullptr || PathManager == nullptr) return 0;
  return heapObjectAddress(systemHeap, PathManager) + uint32_t(r - PathManager->pool) * 0x24;
}

// The mech lists (heads; nullptr for none made).
PROBE void probe_mv_lists(int32_t made, MvObj* clan, MvObj* innerSphere) {
  clanList.head = clan;
  innerSphereList.head = innerSphere;
  clanMechList = made ? &clanList : nullptr;
  innerSphereMechList = made ? &innerSphereList : nullptr;
}

// The long-range map: none, or its size and areas (small: bytes, else shorts).
PROBE void probe_mv_global(int32_t present, int32_t height, int32_t width, int32_t small, const void* areas) {
  if (!present) {
    GlobalMoveMap = nullptr;
    return;
  }
  globalMap.height = height, globalMap.width = width;
  const size_t n = size_t(height) * size_t(width);
  if (small) {
    areaSmall.assign(static_cast<const uint8_t*>(areas), static_cast<const uint8_t*>(areas) + n);
    globalMap.areaMapSmall = areaSmall.data(), globalMap.areaMap = nullptr;
  } else {
    areaBig.assign(static_cast<const int16_t*>(areas), static_cast<const int16_t*>(areas) + n);
    globalMap.areaMapSmall = nullptr, globalMap.areaMap = areaBig.data();
  }
  GlobalMoveMap = &globalMap;
}

PROBE void probe_mv_clear() {
  for (MvObj* o : objects) freeWithHeader(o);
  for (MechWarrior* p : pilots) freeWithHeader(p);
  for (ObjectType* t : types) ::operator delete(static_cast<void*>(t));
  objects.clear(), pilots.clear(), types.clear();
  clanMechList = innerSphereMechList = nullptr;
  GlobalMoveMap = nullptr;
}

// ---- The scenario map

// A made-up map in GameMap's place (the editor's init), or (cols 0) it destroyed and the loaded one back.
PROBE uint32_t probe_mv_editor_map(int32_t cols, int32_t rows) {
  if (cols == 0) {
    GameMap->destroy();
    delete GameMap;
    GameMap = realMap;
    return 0;
  }
  realMap = GameMap;
  GameMap = new ScenarioMap;
  GameMap->init(cols, rows);
  return heapObjectAddress(systemHeap, GameMap);
}

// numPreserved, then the first n saved cells' words.
PROBE void probe_mv_preserved(uint32_t* out, int32_t n) {
  out[0] = uint32_t(GameMap->numPreserved);
  std::memcpy(out + 1, GameMap->preserved, size_t(n) * 8);
}

// The free functions and ScenarioMap's, by number; a: the arguments (ints, float bits, objects); out: what came back.
PROBE int32_t probe_mv_map(int32_t op, const uint64_t* a, uint64_t* out) {
  ScenarioMap* m = GameMap;
  auto obj = [&](int k) { return reinterpret_cast<MvObj*>(a[k]); };
  auto i = [&](int k) { return int32_t(a[k]); };
  switch (op) {
    case 0:
      m->spreadState(i(0), i(1), i(2));
      return 0;
    case 1:
      return m->placeObject(vec(a), fl(a[3]));
    case 2:
      return m->placeObjects(i(0) ? innerSphereMechList : clanMechList);
    case 3:
      m->updateMovingObjects();
      return 0;
    case 4:
      m->restorePreservedMap();
      return 0;
    case 5:
      return m->getLOS(vec(a));
    case 6:
      return m->getLOF(vec(a));
    case 7:
      return int32_t(m->getInnerSphereMine(i(0), i(1), i(2), i(3)));
    case 8:
      return int32_t(m->getClanMine(i(0), i(1), i(2), i(3)));
    case 9:
      return m->lineOfSight(vec(a), vec(a + 3));
    case 10:
      return m->lineOfFire(vec(a), vec(a + 3));
    case 11: {
      int32_t t = 0, o = 0;
      m->lineOfSensor(vec(a), vec(a + 3), t, o);
      out[0] = uint64_t(uint32_t(t)), out[1] = uint64_t(uint32_t(o));
      return 0;
    }
    case 12:
      return m->getOverlayWeight(i(0), i(1), i(2), i(3), obj(4));
    case 13:
      return isLRBlocked(&m->map[m->width * i(0) + i(1)]);
    case 14:
      return calcTileTypeFromIndex(i(0));
    case 15:
      return calcOverlayTypeFromIndex(i(0));
    case 16: {
      int32_t r[4];
      worldCoordToMapCoord(vec(a), r[0], r[1], r[2], r[3]);
      for (int k = 0; k < 4; k++) out[k] = uint64_t(uint32_t(r[k]));
      return 0;
    }
    case 17: {
      int32_t r[2];
      worldCoordToMapTile(vec(a), r[0], r[1]);
      out[0] = uint64_t(uint32_t(r[0])), out[1] = uint64_t(uint32_t(r[1]));
      return 0;
    }
    case 18: {
      vector_3d p{};
      mapTileCellToWorldPos(i(0), i(1), i(2), i(3), p);
      out[0] = bits(p.x), out[1] = bits(p.y), out[2] = bits(p.z);
      return 0;
    }
    case 19: {
      vector_3d p{};
      mapCellToWorldPos(i(0), i(1), p);
      out[0] = bits(p.x), out[1] = bits(p.y), out[2] = bits(p.z);
      return 0;
    }
    case 20: {
      const vector_3d p = relativePositionToPoint(vec(a), fl(a[3]), fl(a[4]), uint32_t(a[5]));
      out[0] = bits(p.x), out[1] = bits(p.y), out[2] = bits(p.z);
      return 0;
    }
    case 21:
      return cellFacing(obj(0));
    case 22:
      PreserveMapTiles = i(0);
      return 0;
    default:
      return -1;
  }
}

// ---- The object map

// 0 made and init'd on GameMap (its block back), 1 addObject, 2 updateObject, 3 removeObject, 4 getNumObjects,
// 5 getNumSensorBlockingObjects, 6 destroyed and deleted.
PROBE int32_t probe_mv_objmap(int32_t op, MvObj* o, int32_t row, int32_t col) {
  switch (op) {
    case 0:
      GameObjectMap = new ObjectMap;
      GameObjectMap->init(GameMap);
      return int32_t(heapObjectAddress(systemHeap, GameObjectMap));
    case 1:
      GameObjectMap->addObject(o);
      return 0;
    case 2:
      return GameObjectMap->updateObject(o, row);
    case 3:
      GameObjectMap->removeObject(o);
      return 0;
    case 4:
      return GameObjectMap->getNumObjects(row, col);
    case 5:
      return GameObjectMap->getNumSensorBlockingObjects(row, col);
    case 6:
      GameObjectMap->destroy();
      delete GameObjectMap;
      GameObjectMap = nullptr;
      return 0;
    default:
      return -1;
  }
}

// ---- Paths and chunks: each lives in its systemHeap block, as the original's.

PROBE void* probe_mv_path_new() { return new MovePath; }
PROBE void probe_mv_path_delete(MovePath* p) { delete p; }
PROBE void* probe_mv_chunk_new() { return new MoveChunk; }
PROBE void probe_mv_chunk_delete(MoveChunk* c) { delete c; }
PROBE uint32_t probe_mv_address(const void* p) { return systemHeap->addressOf(p); }

// MovePath's functions by number on path p (q: a second path or a chunk).
PROBE int32_t probe_mv_path(int32_t op, MovePath* p, void* q, const uint64_t* a, uint64_t* out) {
  auto i = [&](int k) { return int32_t(a[k]); };
  switch (op) {
    case 0:
      return p->init(i(0));
    case 1:
      p->clear();
      return 0;
    case 2:
      p->destroy();
      return 0;
    case 3:
      out[0] = bits(float(p->getDistanceLeft(vec(a), i(3))));
      return 0;
    case 4:
      p->mark();
      return 0;
    case 5:
      p->unmark();
      return 0;
    case 6:
      p->lock(i(0), i(1), uint32_t(a[2]));
      return 0;
    case 7:
    case 8: {
      int32_t end = 0x5a5a;
      const int32_t r = op == 7 ? p->isLocked(i(0), i(1), i(2) ? &end : nullptr)
                                : p->isBlocked(i(0), i(1), i(2) ? &end : nullptr);
      out[0] = uint64_t(uint32_t(end));
      return r;
    }
    case 9:
      return p->crossesBridge(i(0), i(1));
    case 10:
      return p->crossesTile(i(0), i(1), i(2), i(3));
    case 11:
      return p->crossesClosedClanGate(i(0), i(1));
    case 12:
      return p->crossesClosedISGate(i(0), i(1));
    case 13:
      return p->crossesClosedGate(i(0), i(1));
    case 14:
      p->setMoveChunk(static_cast<MoveChunk*>(q));
      return 0;
    case 15:
      p->getMoveChunk(static_cast<MoveChunk*>(q), i(0), i(1), i(2));
      return 0;
    case 16:
      p->setDestination(i(0), vec(a + 1));
      return 0;
    default:
      return -1;
  }
}

// MoveChunk's functions by number on chunk c, for a mover (paths p1 and p2, or the other chunk in p1).
PROBE int32_t probe_mv_chunk(int32_t op, MoveChunk* c, MvObj* mover, void* p1, void* p2, const uint64_t* a) {
  switch (op) {
    case 0:
      c->init();
      return 0;
    case 1:
      c->build(mover, static_cast<MovePath*>(p1), static_cast<MovePath*>(p2));
      return 0;
    case 2:
      c->build(mover, vec(a));
      return 0;
    case 3:
      c->pack(mover);
      return 0;
    case 4:
      c->unpack(mover);
      return 0;
    case 5:
      return c->equalTo(mover, static_cast<MoveChunk*>(p1));
    case 6:
      DebugMoveChunk(mover, c, static_cast<MoveChunk*>(p1));
      return 0;
    default:
      return -1;
  }
}

// ---- The path manager

// 0 made and init'd (its block back), 1 request, 2 remove(pilot) (the record's address back), 3 remove the record
// at index, 4 calcPath, 5 update, 6 destroyed and deleted.
PROBE int32_t probe_mv_manager(int32_t op, MechWarrior* pilot, int32_t sel, uint32_t params, float priority,
                               int32_t initPos) {
  MovePathManager* m = PathManager;
  switch (op) {
    case 0:
      PathManager = new MovePathManager;
      return PathManager->init() == 0 ? int32_t(heapObjectAddress(systemHeap, PathManager)) : -1;
    case 1:
      m->request(pilot, sel, params, priority, initPos);
      return 0;
    case 2: {
      const _PathQueueRec* r = m->remove(pilot);
      return r ? int32_t(heapObjectAddress(systemHeap, m) + uint32_t(r - m->pool) * 0x24) : 0;
    }
    case 3:
      m->remove(&m->pool[sel]);
      return 0;
    case 4:
      m->calcPath();
      return 0;
    case 5:
      m->update();
      return 0;
    case 6:
      m->destroy();
      delete m;
      PathManager = nullptr;
      return 0;
    default:
      return -1;
  }
}

// ---- What happened

// MoveChunkUnpackErr, NumPathsInQueue, MaxMovePathSteps, PreserveMapTiles.
PROBE void probe_mv_globals(int32_t* out) {
  out[0] = MoveChunkUnpackErr, out[1] = NumPathsInQueue, out[2] = MaxMovePathSteps, out[3] = PreserveMapTiles;
}
PROBE void probe_mv_set_globals(const int32_t* in) {
  MoveChunkUnpackErr = in[0], NumPathsInQueue = in[1], MaxMovePathSteps = in[2], PreserveMapTiles = in[3];
}

// The size probe_mv_take's assertsOut needs (a long sweep or a GlobalMap build asserts hundreds of thousands of
// times).
PROBE int32_t probe_mv_asserts_size() { return int32_t(asserts.size() + 1); }

// What was reported since the last call (and cleared): the asserts, the dump's file and text; whether
// ExceptionGameMsg is ChunkDebugMsg.
PROBE int32_t probe_mv_take(char* assertsOut, char* nameOut, char* textOut) {
  std::strcpy(assertsOut, asserts.c_str());
  std::strcpy(nameOut, dumpName.c_str());
  std::strcpy(textOut, dumpText.c_str());
  asserts.clear(), dumpName.clear(), dumpText.clear();
  return ExceptionGameMsg == ChunkDebugMsg;
}

// ---- MoveMap, the short-range search (MC1-71, tests/differential/test_movemap.py)

namespace {
std::vector<int32_t> pathCosts;   // getPathCost's answers, by (from * 7 + to * 13) mod their count
std::vector<int64_t> costCalls;   // getPathCost's calls: from, to
std::vector<uint8_t> doorBytes;
int32_t pathCost(int32_t from, int32_t to) {
  costCalls.insert(costCalls.end(), {from, to});
  if (pathCosts.empty()) return 0;
  return pathCosts[(uint32_t(from) * 7u + uint32_t(to) * 13u) % pathCosts.size()];
}
}  // namespace

// The hooks MoveMap reads, on the stand-ins; getPathCost's answers.
PROBE void probe_mm_setup(const int32_t* costs, int32_t n) {
  pathCosts.assign(costs, costs + n);
  moveHooks.globalPathCost = pathCost;
  moveHooks.vehicleSkipsMines = [](GameObject* m) { return static_cast<MvObj*>(m)->skipsMines; };
  moveHooks.vehicleSeeksMiddles = [](GameObject* m) { return static_cast<MvObj*>(m)->seeksMiddles; };
}
PROBE void probe_mm_vehicle(MvObj* o, int32_t skipsMines, int32_t seeksMiddles, int32_t status) {
  o->skipsMines = skipsMines, o->seeksMiddles = seeksMiddles, o->status = status;
}
// The pilot's paths, both the one given (getMovePath answers it, or clears it when it has no steps).
PROBE void probe_mm_pilot_path(MechWarrior* p, MovePath* path) {
  p->moveOrders.movePath[0] = p->moveOrders.movePath[1] = path;
}
// The long-range map's doors (records of 0x3b bytes).
PROBE void probe_mm_doors(int32_t n, const uint8_t* records) {
  doorBytes.assign(records, records + size_t(n) * 0x3b);
  globalMap.numDoors = n;
  globalMap.doors = n ? reinterpret_cast<GlobalMapDoor*>(doorBytes.data()) : nullptr;
}
// getPathCost's calls since the last (cleared): their count back, the areas into out.
PROBE int32_t probe_mm_cost_calls(int64_t* out, int32_t room) {
  const int32_t n = int32_t(costCalls.size());
  for (int32_t k = 0; k < n && k < room; k++) out[k] = costCalls[size_t(k)];
  costCalls.clear();
  return n;
}

// The module's globals: MovingObject, RamObject (objects), then ClearBridgeTiles, JumpOnBlocked, FindingEscapePath,
// DebugMovePathType, GoalIsDoor, MaxHPrime.
PROBE void probe_mm_set_globals(MvObj* moving, MvObj* ram, const int32_t* in) {
  MovingObject = moving, RamObject = ram;
  ClearBridgeTiles = in[0], JumpOnBlocked = in[1], FindingEscapePath = in[2], DebugMovePathType = in[3];
  GoalIsDoor = in[4], MaxHPrime = in[5];
}
// Those six, cellShiftDistance's 104 floats' bits, doorCellState's 0x400 bytes, the open list's count and size.
PROBE void probe_mm_globals(int32_t* out, uint32_t* distances, uint8_t* doorState) {
  out[0] = ClearBridgeTiles, out[1] = JumpOnBlocked, out[2] = FindingEscapePath, out[3] = DebugMovePathType;
  out[4] = GoalIsDoor, out[5] = MaxHPrime;
  out[6] = openList ? openList->numItems : -1, out[7] = openList ? openList->maxItems : -1;
  std::memcpy(distances, cellShiftDistance, sizeof cellShiftDistance);
  std::memcpy(doorState, doorCellState, sizeof doorCellState);
}

// The open list let go (the game keeps it for good; the test gives systemHeap back before the next map).
PROBE void probe_mm_drop_open_list() {
  if (openList == nullptr) return;
  openList->destroy();
  delete openList;
  openList = nullptr;
}
PROBE const int32_t* probe_mm_weights() { return OverlayWeightTable; }
PROBE MoveMap* probe_mm_new() { return new MoveMap; }
PROBE void probe_mm_delete(MoveMap* m) { delete m; }
// The MoveMap's block (the original's words) and its nodes.
PROBE uint32_t probe_mm_block(MoveMap* m) { return heapObjectAddress(systemHeap, m); }
PROBE const void* probe_mm_nodes(MoveMap* m) { return m->map; }
// The MoveMap's goal read into g, or (set) written from it.
PROBE void probe_mm_goal(MoveMap* m, float* g, int32_t set) {
  if (set) {
    m->goal = vector_3d{g[0], g[1], g[2]};
    // (and in its block in systemHeap, where the port keeps the original's words: +0x48)
    std::memcpy(static_cast<uint8_t*>(systemHeap->at(heapObjectAddress(systemHeap, m))) + 0x48, g, 12);
  } else {
    g[0] = m->goal.x, g[1] = m->goal.y, g[2] = m->goal.z;
  }
}

namespace {
// A weight table argument: -1 none (OverlayWeightTable), else that index of it.
int32_t* weightsArg(uint64_t w) { return int32_t(w) < 0 ? nullptr : OverlayWeightTable + int32_t(w); }
}  // namespace

// MoveMap's functions by number. a: the arguments (ints, float bits); path: the MovePath; out: what came back.
//  0 init(w, h)          1 clear              2 placeMovers        3 setTarget(v)      4 setStart(v or none, r, c)
//  5 setGoal(v, r, c)    6 setGoal(area, door) 7 setUp(vector)     8 setUp(door)       9 markEscapeGoalCells(v)
// 10 markGoalCells(v)   11 calcPath          12 adjacentCellOpen  13 propogateCost    14 calcEscapePath
// 15 writeDebug(file)   16 destroy
PROBE int32_t probe_mm(int32_t op, MoveMap* m, MovePath* path, const uint64_t* a, uint64_t* out, const char* file) {
  auto i = [&](int k) { return int32_t(a[k]); };
  switch (op) {
    case 0:
      m->init(i(0), i(1));
      return 0;
    case 1:
      m->clear();
      return 0;
    case 2:
      m->placeMovers(i(0));
      return 0;
    case 3:
      m->setTarget(vec(a));
      return 0;
    case 4: {
      vector_3d v = vec(a);
      m->setStart(i(3) ? &v : nullptr, i(4), i(5));
      return 0;
    }
    case 5:
      m->setGoal(vec(a), i(3), i(4));
      return 0;
    case 6:
      m->setGoal(i(0), i(1));
      return 0;
    case 7:
    case 8: {
      // ulRow, ulCol, rows, cols, start (3 floats, given), startRow, startCol, then the vector's goal (3 floats, row,
      // col) or the door's (area, door, 3 floats); weights, clearCost, jumpCost, offsets, params.
      vector_3d start = vector_3d{fl(a[4]), fl(a[5]), fl(a[6])};
      vector_3d* sp = i(7) ? &start : nullptr;
      if (op == 7)
        return m->setUp(GameMap, i(0), i(1), i(2), i(3), sp, i(8), i(9), vec(a + 10), i(13), i(14),
                        weightsArg(a[15]), i(16), i(17), i(18), uint32_t(a[19]));
      return m->setUp(GameMap, i(0), i(1), i(2), i(3), sp, i(8), i(9), i(10), i(11), vec(a + 12),
                      weightsArg(a[15]), i(16), i(17), i(18), uint32_t(a[19]));
    }
    case 9:
      return m->markEscapeGoalCells(vec(a));
    case 10:
      return m->markGoalCells(vec(a));
    case 11:
    case 14: {
      vector_3d goal{fl(a[1]), fl(a[2]), fl(a[3])};
      int32_t cell[2] = {i(5), i(6)};
      const int32_t r = op == 11 ? m->calcPath(path, i(0) ? &goal : nullptr, i(4) ? cell : nullptr)
                                 : m->calcEscapePath(path, i(0) ? &goal : nullptr, i(4) ? cell : nullptr);
      out[0] = bits(goal.x), out[1] = bits(goal.y), out[2] = bits(goal.z);
      out[3] = uint32_t(cell[0]), out[4] = uint32_t(cell[1]);
      return r;
    }
    case 12:
      return m->adjacentCellOpen(i(0), i(1), i(2));
    case 13:
      m->propogateCost(i(0), i(1), i(2), i(3));
      return 0;
    case 15: {
      // The file's name and children from the C library, as the original's stand-in File takes nothing of
      // systemHeap (its free blocks stay the original's).
      UserHeap* heap = systemHeap;
      systemHeap = nullptr;
      int32_t r = -1;
      {
        File f;
        if (f.create(file) == 0) {
          systemHeap = heap;
          m->writeDebug(&f);
          systemHeap = nullptr;
          f.close();
          r = 0;
        }
      }
      systemHeap = heap;
      return r;
    }
    case 16:
      m->destroy();
      return 0;
    default:
      return -1;
  }
}

// ---- The long-range map (MC1-72)

PROBE GlobalMap* probe_gm_new() { return new GlobalMap; }
PROBE void probe_gm_delete(GlobalMap* g) { delete g; }
// The map's block (the original's words).
PROBE uint32_t probe_gm_block(GlobalMap* g) { return heapObjectAddress(systemHeap, g); }
// GlobalMoveMap: a map probe_gm_new made (the pilots' and bridges' tests), or none.
PROBE void probe_gm_global(GlobalMap* g) { GlobalMoveMap = g; }
// A map whose block the test wrote in the original's layout (the bridges' test's made-up map): its fields read
// from the block, its lists systemHeap's blocks by their 32-bit addresses (0 none).
PROBE void probe_gm_load(GlobalMap* g) {
  const uint8_t* b = systemHeap->at(heapObjectAddress(systemHeap, g));
  auto w = [&](int off) {
    int32_t v;
    std::memcpy(&v, b + off, 4);
    return v;
  };
  auto at = [&](int off) -> void* { return w(off) ? systemHeap->at(uint32_t(w(off))) : nullptr; };
  g->startRow = w(0x00), g->startCol = w(0x04), g->height = w(0x08), g->width = w(0x0c);
  g->sectorDim = w(0x10), g->sectorHeight = w(0x14), g->sectorWidth = w(0x18), g->numAreas = w(0x1c);
  g->numDoors = w(0x20), g->numDoorInfos = w(0x24), g->numDoorLinks = w(0x28);
  g->areaMapSmall = static_cast<uint8_t*>(at(0x2c)), g->areaMap = static_cast<int16_t*>(at(0x30));
  g->areas = static_cast<GlobalMapArea*>(at(0x34)), g->doors = static_cast<GlobalMapDoor*>(at(0x38));
  g->doorInfos = static_cast<DoorInfo*>(at(0x3c)), g->doorLinks = static_cast<DoorLink*>(at(0x40));
  g->doorBuildList = static_cast<GlobalMapDoor*>(at(0x44)), g->pathCostTable = static_cast<uint8_t*>(at(0x48));
  g->costTableCol = w(0x4c), g->goalSectorRow = w(0x50), g->goalSectorCol = w(0x54);
}
// PathFindMap (calcLinkCost's search).
PROBE void probe_gm_path_find(MoveMap* pathFind) { PathFindMap = pathFind; }
// The build's box (minTileR, maxTileR, minTileC, maxTileC), BlockWallTiles and CurPlanet into out, then set from in
// (when given).
PROBE void probe_gm_statics(int32_t* out, const int32_t* in) {
  out[0] = GlobalMap::minTileR, out[1] = GlobalMap::maxTileR, out[2] = GlobalMap::minTileC;
  out[3] = GlobalMap::maxTileC, out[4] = BlockWallTiles, out[5] = events.CurPlanet;
  if (in == nullptr) return;
  GlobalMap::minTileR = in[0], GlobalMap::maxTileR = in[1], GlobalMap::minTileC = in[2];
  GlobalMap::maxTileC = in[3], BlockWallTiles = in[4], events.CurPlanet = in[5];
}

namespace {
// A File on the port for a GlobalMap's read or write: open (or created), the map's function run, closed.
int32_t withFile(const char* name, bool create, const std::function<int32_t(File*)>& fn) {
  File f;
  if ((create ? f.create(const_cast<char*>(name)) : f.open(const_cast<char*>(name))) != 0) return -1000;
  const int32_t r = fn(&f);
  f.close();
  return r;
}
}  // namespace

// GlobalMap's functions by number. a: the arguments (ints, float bits); buf: a list's or a record's bytes (in and
// out); out: what came back besides the answer; file: a file's name.
//  0 init(rows, cols)    1 init(File: open)  2 write(File: created) 3 init(GameMap, row, col, rows, cols)
//  4 setTempArea         5-8 the four bridge fills (GameMap, row, col, area: NS, EW, NS rail, EW rail)
//  9 fillArea           10 calcSectorAreas   11 calcAreas          12 calcBridges        13 beginDoorProcessing
// 14 addDoor (8)        15 endDoorProcessing 16 numAreaDoors       17 getAreaDoors (a[1]: a heap address, or 0 buf)
// 18 calcGlobalDoors    19 calcAreaDoors     20 calcLinkCost       21 calcDoorLinks      22 calcSectorPaths
// 23 calcPathCostTable  24 exitDirection     25 getDoorTiles (buf, or none for a[2] 0)
// 26 getDoorWorldPos (area, door, cell row and column or none for a[2] 0; out the vector's bits)
// 27 setStartDoor       28 resetStartDoor    29 setGoalDoor        30 resetGoalDoor      31 calcHPrime
// 32 calcPath(areas; buf the steps, or none for a[2] 0)          33 propogateCost
// 34 calcPath(the two vectors; buf the steps, or none for a[6] 0) 35 getPathCost        36 openDoor
// 37 closeDoor          38 closeArea         39 print(file, row, col, rows, cols)      40 destroy
// 41 calcArea
PROBE int32_t probe_gm(int32_t op, GlobalMap* g, const uint64_t* a, uint8_t* buf, uint64_t* out, const char* file) {
  auto i = [&](int k) { return int32_t(a[k]); };
  using Fill = int32_t (GlobalMap::*)(ScenarioMap*, int32_t, int32_t, int32_t);
  static const Fill fills[5] = {&GlobalMap::fillNorthSouthBridgeArea, &GlobalMap::fillEastWestBridgeArea,
                                &GlobalMap::fillNorthSouthRailroadBridgeArea,
                                &GlobalMap::fillEastWestRailroadBridgeArea, &GlobalMap::fillArea};
  switch (op) {
    case 0:
      g->init(i(0), i(1));
      return 0;
    case 1:
      return withFile(file, false, [&](File* f) { return g->init(f); });
    case 2:
      return withFile(file, true, [&](File* f) { return g->write(f); });
    case 3:
      return g->init(GameMap, i(0), i(1), i(2), i(3));
    case 4:
      return g->setTempArea(i(0), i(1), i(2));
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
      return (g->*fills[op - 5])(GameMap, i(0), i(1), i(2));
    case 10:
      g->calcSectorAreas(GameMap, i(0), i(1));
      return 0;
    case 11:
      g->calcAreas(GameMap);
      return 0;
    case 12:
      g->calcBridges(GameMap);
      return 0;
    case 13:
      g->beginDoorProcessing();
      return 0;
    case 14:
      g->addDoor(i(0), i(1), i(2), i(3), i(4), i(5), i(6), i(7));
      return 0;
    case 15:
      g->endDoorProcessing();
      return 0;
    case 16:
      return g->numAreaDoors(i(0));
    case 17:
      g->getAreaDoors(i(0), reinterpret_cast<DoorInfo*>(i(1) ? systemHeap->at(uint32_t(a[1])) : buf));
      return 0;
    case 18:
      g->calcGlobalDoors(GameMap);
      return 0;
    case 19:
      g->calcAreaDoors();
      return 0;
    case 20:
      return g->calcLinkCost(i(0), i(1), i(2));
    case 21:
      g->calcDoorLinks();
      return 0;
    case 22:
      g->calcSectorPaths(GameMap, i(0), i(1));
      return 0;
    case 23:
      g->calcPathCostTable();
      return 0;
    case 24:
      return g->exitDirection(i(0), i(1));
    case 25:
      g->getDoorTiles(i(0), i(1), i(2) ? reinterpret_cast<GlobalMapDoor*>(buf) : nullptr);
      return 0;
    case 26: {
      int32_t cell[2] = {i(3), i(4)};
      const vector_3d v = g->getDoorWorldPos(i(0), i(1), i(2) ? cell : nullptr);
      out[0] = bits(v.x), out[1] = bits(v.y), out[2] = bits(v.z);
      return 0;
    }
    case 27:
      g->setStartDoor(i(0));
      return 0;
    case 28:
      g->resetStartDoor(i(0));
      return 0;
    case 29:
      g->setGoalDoor(i(0));
      return 0;
    case 30:
      g->resetGoalDoor(i(0));
      return 0;
    case 31:
      return g->calcHPrime(i(0));
    case 32:
      return g->calcPath(i(0), i(1), i(2) ? reinterpret_cast<GlobalPathStep*>(buf) : nullptr);
    case 33:
      g->propogateCost(i(0), i(1), i(2), i(3));
      return 0;
    case 34:
      return g->calcPath(vec(a), vec(a + 3), i(6) ? reinterpret_cast<GlobalPathStep*>(buf) : nullptr);
    case 35:
      return g->getPathCost(i(0), i(1));
    case 36:
      g->openDoor(i(0));
      return 0;
    case 37:
      g->closeDoor(i(0));
      return 0;
    case 38:
      g->closeArea(i(0));
      return 0;
    case 39:
      g->print(const_cast<char*>(file), i(0), i(1), i(2), i(3));
      return 0;
    case 40:
      g->destroy();
      return 0;
    case 41:
      return g->calcArea(i(0), i(1));
    default:
      return -1;
  }
}
